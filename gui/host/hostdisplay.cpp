// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "hostdisplay.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#elif defined(__linux__) && PSRPT_PC_PIPEWIRE
#include "pcsource_p.h"
#endif

namespace HostDisplay {

// ------------------------------------------------------------------ modes

bool Mode::Same(const Mode &o) const
{
	return width == o.width && height == o.height && std::fabs(refresh - o.refresh) < 0.5;
}

QString Mode::Text() const
{
	return refresh > 0 ? QStringLiteral("%1 × %2 at %3 Hz").arg(width).arg(height).arg(qRound(refresh))
		: QStringLiteral("%1 × %2").arg(width).arg(height);
}

QJsonObject Mode::ToJson() const
{
	QJsonObject o;
	o[QStringLiteral("width")] = width;
	o[QStringLiteral("height")] = height;
	o[QStringLiteral("refresh")] = refresh;
	if(!id.isEmpty())
		o[QStringLiteral("id")] = id;
	return o;
}

Mode Mode::FromJson(const QJsonObject &o)
{
	Mode m;
	m.width = o.value(QStringLiteral("width")).toInt();
	m.height = o.value(QStringLiteral("height")).toInt();
	m.refresh = o.value(QStringLiteral("refresh")).toDouble();
	m.id = o.value(QStringLiteral("id")).toString();
	return m;
}

int ChooseMode(const QList<Mode> &modes, const Mode &current, int height, int fps)
{
	if(modes.isEmpty() || height <= 0)
		return -1;
	// The screen's shape first (a 16:10 screen in 16:9 would stretch or get bars): the modes
	// closest to the shape it has now
	const double shape = current.Valid() ? static_cast<double>(current.width) / current.height : 16.0 / 9.0;
	auto off = [shape](const Mode &m) { return std::fabs(static_cast<double>(m.width) / m.height - shape); };
	double closest = -1;
	for(const Mode &m : modes)
	{
		if(closest < 0 || off(m) < closest)
			closest = off(m);
	}
	// Of those, the fewest lines that are at least as many as asked, else the most there are
	int at_least = 0, most = 0;
	for(const Mode &m : modes)
	{
		if(off(m) > closest + 0.02)
			continue;
		if(m.height >= height && (at_least == 0 || m.height < at_least))
			at_least = m.height;
		most = std::max(most, m.height);
	}
	const int lines = at_least ? at_least : most;
	// Of those, the frame rate closest to the one asked, the higher one of two as close; a rate not
	// given (0, as a Mac's own screen says) counts as 60
	int best = -1;
	double best_rate = 0, best_r = 0, best_off = 0;
	for(int i = 0; i < modes.size(); i++)
	{
		const Mode &m = modes[i];
		if(m.height != lines || off(m) > closest + 0.02)
			continue;
		const double r = m.refresh > 0 ? m.refresh : 60.0;
		const double rate = std::fabs(r - fps);
		const bool better = best < 0 || rate < best_rate - 0.01
			|| (std::fabs(rate - best_rate) <= 0.01 && (r > best_r + 0.01 || (std::fabs(r - best_r) <= 0.01 && off(m) < best_off)));
		if(better)
		{
			best = i;
			best_rate = rate;
			best_r = r;
			best_off = off(m);
		}
	}
	return best;
}

QJsonObject Change::ToJson() const
{
	QJsonObject o;
	o[QStringLiteral("system")] = system;
	o[QStringLiteral("output")] = output;
	o[QStringLiteral("before")] = before.ToJson();
	o[QStringLiteral("now")] = now.ToJson();
	return o;
}

Change Change::FromJson(const QJsonObject &o)
{
	Change c;
	c.system = o.value(QStringLiteral("system")).toString();
	c.output = o.value(QStringLiteral("output")).toString();
	c.before = Mode::FromJson(o.value(QStringLiteral("before")).toObject());
	c.now = Mode::FromJson(o.value(QStringLiteral("now")).toObject());
	return c;
}

bool ShouldRestore(const Change &change, const Mode &current)
{
	return change.Valid() && current.Same(change.now) && !current.Same(change.before);
}

// ------------------------------------------------------------------ Linux's tools, read

QList<Output> ParseKscreen(const QByteArray &json)
{
	QList<Output> outputs;
	const QJsonObject root = QJsonDocument::fromJson(json).object();
	for(const QJsonValue &v : root.value(QStringLiteral("outputs")).toArray())
	{
		const QJsonObject o = v.toObject();
		if(o.contains(QStringLiteral("connected")) && !o.value(QStringLiteral("connected")).toBool())
			continue;
		Output out;
		out.name = o.value(QStringLiteral("name")).toString();
		out.enabled = o.value(QStringLiteral("enabled")).toBool();
		// Plasma 6 says priority 1 for the main screen; Plasma 5 said primary
		out.primary = o.value(QStringLiteral("primary")).toBool() || o.value(QStringLiteral("priority")).toInt() == 1;
		const QString current = o.value(QStringLiteral("currentModeId")).toVariant().toString();
		for(const QJsonValue &mv : o.value(QStringLiteral("modes")).toArray())
		{
			const QJsonObject mo = mv.toObject();
			Mode m;
			m.id = mo.value(QStringLiteral("id")).toVariant().toString();
			const QJsonObject size = mo.value(QStringLiteral("size")).toObject();
			m.width = size.value(QStringLiteral("width")).toInt();
			m.height = size.value(QStringLiteral("height")).toInt();
			m.refresh = mo.value(QStringLiteral("refreshRate")).toDouble();
			if(!m.Valid())
				continue;
			out.modes.append(m);
			if(m.id == current)
				out.current = m;
		}
		if(!out.name.isEmpty())
			outputs.append(out);
	}
	return outputs;
}

QList<Output> ParseWlrRandr(const QByteArray &json)
{
	QList<Output> outputs;
	for(const QJsonValue &v : QJsonDocument::fromJson(json).array())
	{
		const QJsonObject o = v.toObject();
		Output out;
		out.name = o.value(QStringLiteral("name")).toString();
		out.enabled = o.value(QStringLiteral("enabled")).toBool();
		for(const QJsonValue &mv : o.value(QStringLiteral("modes")).toArray())
		{
			const QJsonObject mo = mv.toObject();
			Mode m;
			m.width = mo.value(QStringLiteral("width")).toInt();
			m.height = mo.value(QStringLiteral("height")).toInt();
			m.refresh = mo.value(QStringLiteral("refresh")).toDouble();
			if(!m.Valid())
				continue;
			out.modes.append(m);
			if(mo.value(QStringLiteral("current")).toBool())
				out.current = m;
		}
		if(!out.name.isEmpty())
			outputs.append(out);
	}
	return outputs;
}

QList<Output> ParseXrandr(const QByteArray &text)
{
	QList<Output> outputs;
	static const QRegularExpression output_line(QStringLiteral("^(\\S+) connected( primary)?( (\\d+)x(\\d+)\\+\\d+\\+\\d+)?"));
	static const QRegularExpression mode_line(QStringLiteral("^\\s+(\\d+)x(\\d+)(i?)\\S*\\s+(.*)$"));
	static const QRegularExpression rate(QStringLiteral("(\\d+(?:\\.\\d+)?)([ *+]*)"));
	Output *out = nullptr;
	for(const QString &line : QString::fromUtf8(text).split(QLatin1Char('\n')))
	{
		if(!line.startsWith(QLatin1Char(' ')))
		{
			out = nullptr;
			const QRegularExpressionMatch m = output_line.match(line);
			if(!m.hasMatch())
				continue;
			Output o;
			o.name = m.captured(1);
			o.primary = !m.captured(2).isEmpty();
			o.enabled = !m.captured(3).isEmpty();
			outputs.append(o);
			out = &outputs.last();
			continue;
		}
		const QRegularExpressionMatch m = mode_line.match(line);
		if(!out || !m.hasMatch() || !m.captured(3).isEmpty())
			continue; // interlaced modes are left out
		auto it = rate.globalMatch(m.captured(4));
		while(it.hasNext())
		{
			const QRegularExpressionMatch r = it.next();
			Mode mode;
			mode.width = m.captured(1).toInt();
			mode.height = m.captured(2).toInt();
			mode.refresh = r.captured(1).toDouble();
			out->modes.append(mode);
			if(r.captured(2).contains(QLatin1Char('*')))
				out->current = mode;
		}
	}
	return outputs;
}

int MainOutput(const QList<Output> &outputs)
{
	int first = -1;
	for(int i = 0; i < outputs.size(); i++)
	{
		if(!outputs[i].enabled || !outputs[i].current.Valid())
			continue;
		if(outputs[i].primary)
			return i;
		if(first < 0)
			first = i;
	}
	return first;
}

// ------------------------------------------------------------------ whether its screens are on

Screens KscreenScreens(const QByteArray &json)
{
	QJsonParseError error;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
	if(error.error != QJsonParseError::NoError || !doc.isObject() || !doc.object().value(QStringLiteral("outputs")).isArray())
		return Screens::Unknown;
	for(const QJsonValue &v : doc.object().value(QStringLiteral("outputs")).toArray())
	{
		const QJsonObject o = v.toObject();
		const bool connected = !o.contains(QStringLiteral("connected")) || o.value(QStringLiteral("connected")).toBool();
		if(connected && o.value(QStringLiteral("enabled")).toBool())
			return Screens::On;
	}
	return Screens::Off;
}

Screens WlrRandrScreens(const QByteArray &json)
{
	QJsonParseError error;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
	if(error.error != QJsonParseError::NoError || !doc.isArray())
		return Screens::Unknown;
	for(const QJsonValue &v : doc.array())
	{
		if(v.toObject().value(QStringLiteral("enabled")).toBool())
			return Screens::On;
	}
	return Screens::Off;
}

Screens XrandrMonitors(const QByteArray &text)
{
	static const QRegularExpression monitors(QStringLiteral("^Monitors:\\s*(\\d+)"), QRegularExpression::MultilineOption);
	const QRegularExpressionMatch m = monitors.match(QString::fromUtf8(text));
	if(!m.hasMatch())
		return Screens::Unknown;
	return m.captured(1).toInt() > 0 ? Screens::On : Screens::Off;
}

Screens DrmConnectors(const QList<QPair<QString, QString>> &connectors)
{
	int counted = 0;
	for(const auto &c : connectors)
	{
		// A writeback connector is no screen: it writes a picture back into memory
		if(c.first.contains(QLatin1String("writeback"), Qt::CaseInsensitive))
			continue;
		counted++;
		// "unknown" may well be a screen
		if(c.second.trimmed() != QLatin1String("disconnected"))
			return Screens::On;
	}
	return counted ? Screens::Off : Screens::Unknown;
}

QString ScreenOffText(const QString &name)
{
	const QString whose = name.trimmed().isEmpty() ? QStringLiteral("The game computer's") : name.trimmed() + QStringLiteral("'s");
	return QStringLiteral("%1 screen is off: turn on its TV or monitor (or plug one in), then play again.").arg(whose);
}

// ------------------------------------------------------------------ each system

namespace {

/** The screen to change: its modes, the one it shows, and how the system names it. */
struct Screen
{
	QString system;
	QString output;
	Mode current;
	QList<Mode> modes;
};

/** Adds a mode once (the same size and rate may come several times). */
void AddMode(QList<Mode> &modes, const Mode &m)
{
	for(const Mode &o : modes)
	{
		if(o.Same(m))
			return;
	}
	modes.append(m);
}

#if defined(__linux__)
bool Run(const QString &program, const QStringList &args, QByteArray *out, QString *why, int timeout_ms = 8000)
{
	QProcess p;
	p.setProcessChannelMode(QProcess::SeparateChannels);
	p.start(program, args);
	if(!p.waitForFinished(timeout_ms))
	{
		p.kill();
		p.waitForFinished(1000);
		*why = QStringLiteral("%1 did not answer").arg(program);
		return false;
	}
	if(p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
	{
		const QString said = QString::fromLocal8Bit(p.readAllStandardError()).trimmed().section(QLatin1Char('\n'), -1);
		*why = QStringLiteral("%1 said %2").arg(program, said.isEmpty() ? QString::number(p.exitCode()) : said);
		return false;
	}
	if(out)
		*out = p.readAllStandardOutput();
	return true;
}

/** The tool for this desktop: "kscreen", "wlr-randr", "xrandr"; empty with why there is none. */
QString LinuxTool(QString *why)
{
#if PSRPT_PC_PIPEWIRE
	if(PcLinux::GamescopeRunning())
	{
		*why = QStringLiteral("in Steam's Game Mode, Steam sets the screen itself (Settings, Display on the game computer)");
		return QString();
	}
#endif
	const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const QString desktop = env.value(QStringLiteral("XDG_CURRENT_DESKTOP")).toUpper();
	const bool wayland = !env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty()
		|| env.value(QStringLiteral("XDG_SESSION_TYPE")) == QLatin1String("wayland");
	if(!QStandardPaths::findExecutable(QStringLiteral("kscreen-doctor")).isEmpty() && (desktop.contains(QLatin1String("KDE")) || desktop.isEmpty()))
		return QStringLiteral("kscreen");
	if(wayland && !QStandardPaths::findExecutable(QStringLiteral("wlr-randr")).isEmpty())
		return QStringLiteral("wlr-randr");
	if(!wayland && !env.value(QStringLiteral("DISPLAY")).isEmpty() && !QStandardPaths::findExecutable(QStringLiteral("xrandr")).isEmpty())
		return QStringLiteral("xrandr");
	*why = desktop.contains(QLatin1String("GNOME")) ? QStringLiteral("GNOME has no tool for it that this version knows")
		: QStringLiteral("no tool for it here (kscreen-doctor, wlr-randr or xrandr)");
	return QString();
}

bool LinuxOutputs(const QString &tool, QList<Output> *outputs, QString *why)
{
	QByteArray out;
	if(tool == QLatin1String("kscreen"))
	{
		if(!Run(QStringLiteral("kscreen-doctor"), { QStringLiteral("--json") }, &out, why))
			return false;
		*outputs = ParseKscreen(out);
	}
	else if(tool == QLatin1String("wlr-randr"))
	{
		if(!Run(QStringLiteral("wlr-randr"), { QStringLiteral("--json") }, &out, why))
			return false;
		*outputs = ParseWlrRandr(out);
	}
	else
	{
		if(!Run(QStringLiteral("xrandr"), { QStringLiteral("--query") }, &out, why))
			return false;
		*outputs = ParseXrandr(out);
	}
	if(outputs->isEmpty())
	{
		*why = QStringLiteral("%1 lists no screens").arg(tool);
		return false;
	}
	return true;
}
#endif

#if defined(_WIN32)
QString WindowsDevice(const PcSource::Target &target)
{
	HMONITOR monitor = nullptr;
	if(target.kind == QLatin1String("screen"))
		monitor = reinterpret_cast<HMONITOR>(static_cast<uintptr_t>(target.handle));
	else if(target.kind == QLatin1String("window"))
		monitor = MonitorFromWindow(reinterpret_cast<HWND>(static_cast<uintptr_t>(target.handle)), MONITOR_DEFAULTTONEAREST);
	if(!monitor)
	{
		const POINT origin = { 0, 0 };
		monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
	}
	MONITORINFOEXW info = {};
	info.cbSize = sizeof(info);
	if(!monitor || !GetMonitorInfoW(monitor, reinterpret_cast<MONITORINFO *>(&info)))
		return QString();
	return QString::fromWCharArray(info.szDevice);
}

bool WindowsCurrent(const QString &device, Mode *mode)
{
	const std::wstring name = device.toStdWString();
	DEVMODEW dm = {};
	dm.dmSize = sizeof(dm);
	if(!EnumDisplaySettingsExW(name.c_str(), ENUM_CURRENT_SETTINGS, &dm, 0))
		return false;
	mode->width = static_cast<int>(dm.dmPelsWidth);
	mode->height = static_cast<int>(dm.dmPelsHeight);
	mode->refresh = dm.dmDisplayFrequency > 1 ? dm.dmDisplayFrequency : 0;
	return true;
}
#endif

#if defined(__APPLE__)
CGDirectDisplayID MacDisplay(const PcSource::Target &target)
{
	if(target.kind == QLatin1String("screen"))
		return static_cast<CGDirectDisplayID>(target.handle);
	CGDirectDisplayID display = CGMainDisplayID();
	if(target.kind == QLatin1String("window"))
	{
		CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionIncludingWindow, static_cast<CGWindowID>(target.handle));
		if(list && CFArrayGetCount(list) > 0)
		{
			auto info = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, 0));
			auto bounds = static_cast<CFDictionaryRef>(CFDictionaryGetValue(info, kCGWindowBounds));
			CGRect frame = CGRectZero;
			if(bounds && CGRectMakeWithDictionaryRepresentation(bounds, &frame))
			{
				uint32_t count = 0;
				CGDirectDisplayID found = 0;
				if(CGGetDisplaysWithPoint(CGPointMake(CGRectGetMidX(frame), CGRectGetMidY(frame)), 1, &found, &count) == kCGErrorSuccess && count)
					display = found;
			}
		}
		if(list)
			CFRelease(list);
	}
	return display;
}

Mode MacMode(CGDisplayModeRef m)
{
	Mode mode;
	mode.width = static_cast<int>(CGDisplayModeGetPixelWidth(m));
	mode.height = static_cast<int>(CGDisplayModeGetPixelHeight(m));
	mode.refresh = CGDisplayModeGetRefreshRate(m);
	mode.id = QString::number(CGDisplayModeGetIODisplayModeID(m));
	return mode;
}

/** The display's modes for the desktop, one per pixel size and rate (the one that is not scaled first). */
CFArrayRef MacModes(CGDirectDisplayID display)
{
	const void *keys[] = { kCGDisplayShowDuplicateLowResolutionModes };
	const void *values[] = { kCFBooleanTrue };
	CFDictionaryRef options = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
		&kCFTypeDictionaryValueCallBacks);
	CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, options);
	CFRelease(options);
	return modes;
}
#endif

bool FindScreen(const PcSource::Target &target, Screen *screen, QString *why)
{
#if defined(_WIN32)
	screen->system = QStringLiteral("windows");
	screen->output = WindowsDevice(target);
	if(screen->output.isEmpty() || !WindowsCurrent(screen->output, &screen->current))
	{
		*why = QStringLiteral("Windows does not say which screen it is");
		return false;
	}
	const std::wstring name = screen->output.toStdWString();
	DEVMODEW dm = {};
	dm.dmSize = sizeof(dm);
	for(DWORD i = 0; EnumDisplaySettingsExW(name.c_str(), i, &dm, 0); i++)
	{
		if(dm.dmBitsPerPel != 32 || ((dm.dmFields & DM_DISPLAYFLAGS) && (dm.dmDisplayFlags & DM_INTERLACED)))
			continue;
		Mode m;
		m.width = static_cast<int>(dm.dmPelsWidth);
		m.height = static_cast<int>(dm.dmPelsHeight);
		m.refresh = dm.dmDisplayFrequency > 1 ? dm.dmDisplayFrequency : 0;
		AddMode(screen->modes, m);
	}
	return !screen->modes.isEmpty();
#elif defined(__APPLE__)
	const CGDirectDisplayID display = MacDisplay(target);
	screen->system = QStringLiteral("macos");
	screen->output = QString::number(display);
	CGDisplayModeRef now = CGDisplayCopyDisplayMode(display);
	if(!now)
	{
		*why = QStringLiteral("macOS does not say what the screen shows");
		return false;
	}
	screen->current = MacMode(now);
	CGDisplayModeRelease(now);
	CFArrayRef modes = MacModes(display);
	const CFIndex count = modes ? CFArrayGetCount(modes) : 0;
	for(CFIndex i = 0; i < count; i++)
	{
		auto m = static_cast<CGDisplayModeRef>(const_cast<void *>(CFArrayGetValueAtIndex(modes, i)));
		// Scaled ones (a Retina screen's "looks like") come after the one of the same pixels that is not
		if(CGDisplayModeIsUsableForDesktopGUI(m) && CGDisplayModeGetWidth(m) == CGDisplayModeGetPixelWidth(m))
			AddMode(screen->modes, MacMode(m));
	}
	for(CFIndex i = 0; i < count; i++)
	{
		auto m = static_cast<CGDisplayModeRef>(const_cast<void *>(CFArrayGetValueAtIndex(modes, i)));
		if(CGDisplayModeIsUsableForDesktopGUI(m))
			AddMode(screen->modes, MacMode(m));
	}
	if(modes)
		CFRelease(modes);
	return !screen->modes.isEmpty();
#elif defined(__linux__)
	(void)target; // the main screen: the desktop's screen sharing does not say which one it shares
	const QString tool = LinuxTool(why);
	if(tool.isEmpty())
		return false;
	QList<Output> outputs;
	if(!LinuxOutputs(tool, &outputs, why))
		return false;
	const int main = MainOutput(outputs);
	if(main < 0)
	{
		*why = QStringLiteral("no screen is on");
		return false;
	}
	screen->system = tool;
	screen->output = outputs[main].name;
	screen->current = outputs[main].current;
	for(const Mode &m : outputs[main].modes)
		AddMode(screen->modes, m);
	return true;
#else
	(void)target;
	(void)screen;
	*why = QStringLiteral("not on this system");
	return false;
#endif
}

bool CurrentMode(const Change &change, Mode *mode, QString *why)
{
#if defined(_WIN32)
	if(!WindowsCurrent(change.output, mode))
	{
		*why = QStringLiteral("the screen %1 is not there").arg(change.output);
		return false;
	}
	return true;
#elif defined(__APPLE__)
	CGDisplayModeRef now = CGDisplayCopyDisplayMode(static_cast<CGDirectDisplayID>(change.output.toUInt()));
	if(!now)
	{
		*why = QStringLiteral("the screen is not there");
		return false;
	}
	*mode = MacMode(now);
	CGDisplayModeRelease(now);
	return true;
#elif defined(__linux__)
	QString tool_why;
	const QString tool = LinuxTool(&tool_why);
	if(tool != change.system)
	{
		*why = tool.isEmpty() ? tool_why : QStringLiteral("another desktop runs now");
		return false;
	}
	QList<Output> outputs;
	if(!LinuxOutputs(tool, &outputs, why))
		return false;
	for(const Output &o : outputs)
	{
		if(o.name == change.output && o.current.Valid())
		{
			*mode = o.current;
			return true;
		}
	}
	*why = QStringLiteral("the screen %1 is not there").arg(change.output);
	return false;
#else
	(void)change;
	(void)mode;
	*why = QStringLiteral("not on this system");
	return false;
#endif
}

bool SetMode(const Change &change, const Mode &mode, bool back, QString *why)
{
#if defined(_WIN32)
	const std::wstring name = change.output.toStdWString();
	LONG result;
	if(back)
	{
		// Back to what Windows keeps for the screen, which is what it showed before (only a
		// change of this kind is not kept); and if not, to that mode itself
		result = ChangeDisplaySettingsExW(name.c_str(), nullptr, nullptr, 0, nullptr);
		Mode now;
		if(result == DISP_CHANGE_SUCCESSFUL && WindowsCurrent(change.output, &now) && now.Same(mode))
			return true;
	}
	DEVMODEW dm = {};
	dm.dmSize = sizeof(dm);
	dm.dmPelsWidth = static_cast<DWORD>(mode.width);
	dm.dmPelsHeight = static_cast<DWORD>(mode.height);
	dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
	if(mode.refresh > 1)
	{
		dm.dmDisplayFrequency = static_cast<DWORD>(std::lround(mode.refresh));
		dm.dmFields |= DM_DISPLAYFREQUENCY;
	}
	// CDS_FULLSCREEN: only for now, as a game's; Windows puts it back itself when this program ends
	result = ChangeDisplaySettingsExW(name.c_str(), &dm, nullptr, back ? 0 : CDS_FULLSCREEN, nullptr);
	if(result != DISP_CHANGE_SUCCESSFUL)
	{
		*why = QStringLiteral("Windows said no (%1)").arg(result);
		return false;
	}
	return true;
#elif defined(__APPLE__)
	const auto display = static_cast<CGDirectDisplayID>(change.output.toUInt());
	if(back)
	{
		// What this program changed goes back (its changes were only for itself anyway)
		CGRestorePermanentDisplayConfiguration();
		Mode now;
		CGDisplayModeRef current = CGDisplayCopyDisplayMode(display);
		if(current)
		{
			now = MacMode(current);
			CGDisplayModeRelease(current);
		}
		if(now.Same(mode))
			return true;
	}
	CFArrayRef modes = MacModes(display);
	CGDisplayModeRef found = nullptr;
	const CFIndex count = modes ? CFArrayGetCount(modes) : 0;
	for(CFIndex i = 0; i < count && !found; i++)
	{
		auto m = static_cast<CGDisplayModeRef>(const_cast<void *>(CFArrayGetValueAtIndex(modes, i)));
		if(MacMode(m).id == mode.id)
			found = m;
	}
	CGError err = kCGErrorFailure;
	if(found)
	{
		CGDisplayConfigRef config = nullptr;
		if(CGBeginDisplayConfiguration(&config) == kCGErrorSuccess)
		{
			CGConfigureDisplayWithDisplayMode(config, display, found, nullptr);
			// Only for this program: macOS puts it back itself when it ends
			err = CGCompleteDisplayConfiguration(config, kCGConfigureForAppOnly);
		}
	}
	if(modes)
		CFRelease(modes);
	if(err != kCGErrorSuccess)
	{
		*why = found ? QStringLiteral("macOS said no (%1)").arg(static_cast<int>(err)) : QStringLiteral("the mode is gone");
		return false;
	}
	return true;
#elif defined(__linux__)
	(void)back;
	const QString size = QStringLiteral("%1x%2").arg(mode.width).arg(mode.height);
	if(change.system == QLatin1String("kscreen"))
	{
		// By its id where it has one, else by its name ("1920x1080@60")
		const QString which = !mode.id.isEmpty() ? mode.id : QStringLiteral("%1@%2").arg(size).arg(qRound(mode.refresh));
		return Run(QStringLiteral("kscreen-doctor"), { QStringLiteral("output.%1.mode.%2").arg(change.output, which) }, nullptr, why);
	}
	if(change.system == QLatin1String("wlr-randr"))
		return Run(QStringLiteral("wlr-randr"), { QStringLiteral("--output"), change.output, QStringLiteral("--mode"),
			QStringLiteral("%1@%2Hz").arg(size, QString::number(mode.refresh, 'f', 3)) }, nullptr, why);
	return Run(QStringLiteral("xrandr"), { QStringLiteral("--output"), change.output, QStringLiteral("--mode"), size,
		QStringLiteral("--rate"), QString::number(mode.refresh, 'f', 2) }, nullptr, why);
#else
	(void)change;
	(void)mode;
	(void)back;
	*why = QStringLiteral("not on this system");
	return false;
#endif
}

} // namespace

Screens ScreensNow(QString *how)
{
	QString said;
	Screens screens = Screens::Unknown;
#if defined(__linux__)
	// The desktop's own list first (KDE, wlroots, X11): it knows a screen that is plugged in but
	// switched off there, and a screen on a card whose connectors the kernel does not list
	QString why;
	const QString tool = LinuxTool(&why);
	QByteArray out;
	if(tool == QLatin1String("kscreen") && Run(QStringLiteral("kscreen-doctor"), { QStringLiteral("--json") }, &out, &why, 4000))
		screens = KscreenScreens(out);
	else if(tool == QLatin1String("wlr-randr") && Run(QStringLiteral("wlr-randr"), { QStringLiteral("--json") }, &out, &why, 4000))
		screens = WlrRandrScreens(out);
	else if(tool == QLatin1String("xrandr") && Run(QStringLiteral("xrandr"), { QStringLiteral("--listmonitors") }, &out, &why, 4000))
		screens = XrandrMonitors(out);
	if(screens != Screens::Unknown)
		said = screens == Screens::Off ? QStringLiteral("%1 lists no screen that is on").arg(tool)
			: QStringLiteral("%1 lists a screen that is on").arg(tool);
	else
	{
		// Steam's Game Mode (gamescope), GNOME, no tool: the kernel's connectors
		QList<QPair<QString, QString>> connectors;
		const QDir drm(QStringLiteral("/sys/class/drm"));
		for(const QString &name : drm.entryList({ QStringLiteral("card*-*") }, QDir::Dirs | QDir::System | QDir::NoDotAndDotDot))
		{
			QFile status(drm.filePath(name + QStringLiteral("/status")));
			if(status.open(QIODevice::ReadOnly))
				connectors.append({ name, QString::fromLatin1(status.readAll()).trimmed() });
		}
		screens = DrmConnectors(connectors);
		said = screens == Screens::Off ? QStringLiteral("the kernel has no display connected")
			: screens == Screens::On ? QStringLiteral("the kernel has a display connected") : QStringLiteral("nothing says");
	}
#elif defined(_WIN32)
	int adapters = 0, attached = 0;
	DISPLAY_DEVICEW device = {};
	device.cb = sizeof(device);
	for(DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); i++)
	{
		if(!(device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER))
		{
			adapters++;
			if(device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)
				attached++;
		}
		device = {};
		device.cb = sizeof(device);
	}
	screens = adapters == 0 ? Screens::Unknown : attached ? Screens::On : Screens::Off;
	said = screens == Screens::Off ? QStringLiteral("no display is attached to the desktop")
		: screens == Screens::On ? QStringLiteral("a display is attached to the desktop") : QStringLiteral("Windows lists no display adapter");
#elif defined(__APPLE__)
	uint32_t active = 0;
	if(CGGetActiveDisplayList(0, nullptr, &active) != kCGErrorSuccess)
		said = QStringLiteral("macOS does not say");
	else if(active == 0)
	{
		screens = Screens::Off;
		said = QStringLiteral("no display is active");
	}
	else if(CGDisplayIsAsleep(CGMainDisplayID()))
	{
		screens = Screens::Off;
		said = QStringLiteral("its display sleeps");
	}
	else
	{
		screens = Screens::On;
		said = QStringLiteral("a display is active and awake");
	}
#endif
	if(how)
		*how = said;
	return screens;
}

// ------------------------------------------------------------------ the matcher

Matcher::Matcher(const QString &marker) : marker(marker)
{
}

bool Matcher::Possible(QString *why)
{
#if defined(_WIN32) || defined(__APPLE__)
	(void)why;
	return true;
#elif defined(__linux__)
	return !LinuxTool(why).isEmpty();
#else
	*why = QStringLiteral("not on this system");
	return false;
#endif
}

bool Matcher::Changed() const
{
	return QFile::exists(marker);
}

bool Matcher::Match(const PcSource::Target &target, int height, int fps, QString *what)
{
	QString why;
	// What an earlier session left goes back first: else "before" would be that one's mode
	if(Changed() && !Restore(&why))
	{
		*what = QStringLiteral("an earlier change is not put back yet: %1").arg(why);
		return false;
	}
	Screen screen;
	if(!FindScreen(target, &screen, &why))
	{
		*what = why;
		return false;
	}
	const int chosen = ChooseMode(screen.modes, screen.current, height, fps);
	if(chosen < 0)
	{
		*what = QStringLiteral("the screen lists no modes");
		return false;
	}
	Change change;
	change.system = screen.system;
	change.output = screen.output;
	change.before = screen.current;
	change.now = screen.modes[chosen];
	if(change.now.Same(change.before))
	{
		*what = QStringLiteral("it shows %1 already").arg(change.before.Text());
		return false;
	}
	// Written down first: whatever happens next, it goes back
	QSaveFile file(marker);
	if(!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(change.ToJson()).toJson()) < 0 || !file.commit())
	{
		*what = QStringLiteral("what it was could not be written down (%1)").arg(marker);
		return false;
	}
	if(!SetMode(change, change.now, false, &why))
	{
		QFile::remove(marker);
		*what = why;
		return false;
	}
	*what = QStringLiteral("%1 instead of %2").arg(change.now.Text(), change.before.Text());
	return true;
}

bool Matcher::Restore(QString *what)
{
	QFile file(marker);
	if(!file.exists())
		return true;
	if(!file.open(QIODevice::ReadOnly))
	{
		*what = QStringLiteral("%1 cannot be read").arg(marker);
		return false;
	}
	const Change change = Change::FromJson(QJsonDocument::fromJson(file.readAll()).object());
	file.close();
	if(!change.Valid())
	{
		QFile::remove(marker);
		*what = QStringLiteral("nothing to put back");
		return true;
	}
	Mode current;
	QString why;
	if(!CurrentMode(change, &current, &why))
	{
		*what = why;
		return false;
	}
	if(!ShouldRestore(change, current))
	{
		// Back already (the program that changed it ended), or somebody chose another since: kept
		QFile::remove(marker);
		*what = current.Same(change.before) ? QStringLiteral("it shows %1 again").arg(change.before.Text())
			: QStringLiteral("it was set to %1 since: kept").arg(current.Text());
		return true;
	}
	if(!SetMode(change, change.before, true, &why))
	{
		*what = why;
		return false;
	}
	QFile::remove(marker);
	*what = QStringLiteral("back to %1").arg(change.before.Text());
	return true;
}

} // namespace HostDisplay
