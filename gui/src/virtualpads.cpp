// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "virtualpads.h"

#include <coplay/gamecomputer_pads.h>

#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>

#if PSRPT_VIGEM
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <ViGEm/Client.h>
#include <string>
#endif

#if defined(__linux__)
// Linux: uinput, the kernel's own way to add input devices (docs/pc-source.md); uhid for a
// DualSense, which the kernel's hid-playstation then drives as the real one
#define PSRPT_UINPUT 1
#include <linux/uhid.h>
#include <linux/uinput.h>
#include <random>
#include <condition_variable>
#include <mutex>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
#else
#define PSRPT_UINPUT 0
#endif

using namespace coplay;

bool VirtualPads::Built()
{
#if PSRPT_VIGEM || PSRPT_UINPUT
	return true;
#else
	return false;
#endif
}

QString VirtualPads::DriverSetup()
{
#if PSRPT_VIGEM
	// Put there by scripts/ci/build-windows.sh: ViGEmBus' own setup, signed by its makers, as
	// released (its name says its version)
	const QDir drivers(QCoreApplication::applicationDirPath() + QStringLiteral("/drivers"));
	const QStringList found = drivers.entryList({ QStringLiteral("ViGEmBus_*.exe") }, QDir::Files, QDir::Name);
	return found.isEmpty() ? QString() : QDir::toNativeSeparators(drivers.filePath(found.last()));
#else
	return QString();
#endif
}

#if PSRPT_UINPUT
// The rule Steam's controller support installs too: the person at the computer may add input devices
static const char *const kUinputRule = "KERNEL==\"uinput\", SUBSYSTEM==\"misc\", OPTIONS+=\"static_node=uinput\", TAG+=\"uaccess\"";
// From 1.0.0, for a game computer's DualSense: the same for uhid, as Sunshine's rule has it
static const char *const kUhidRule = "KERNEL==\"uhid\", SUBSYSTEM==\"misc\", OPTIONS+=\"static_node=uhid\", TAG+=\"uaccess\"";
// (the file keeps the name of before 0.9.0: a second one would do the same)
static const char *const kUinputRuleFile = "/etc/udev/rules.d/60-psremoteplaytogether-uinput.rules";
#endif

QString VirtualPads::FixCommand()
{
#if PSRPT_UINPUT
	// uhid may be built into the kernel: its modprobe may say nothing and fail
	return QStringLiteral("printf '%s\\n' '%1' '%2' | sudo tee %3 && sudo modprobe uinput && { sudo modprobe uhid || true; } "
		"&& sudo udevadm control --reload-rules && sudo udevadm trigger")
		.arg(QLatin1String(kUinputRule), QLatin1String(kUhidRule), QLatin1String(kUinputRuleFile));
#else
	return QString();
#endif
}

bool VirtualPads::PlayStationBuilt()
{
#if PSRPT_VIGEM || PSRPT_UINPUT
	return true;
#else
	return false;
#endif
}

QString VirtualPads::PlayStationProblem()
{
#if PSRPT_UINPUT
	const int fd = open("/dev/uhid", O_RDWR | O_CLOEXEC);
	if(fd >= 0)
	{
		close(fd);
		return QString();
	}
	return QCoreApplication::translate("VirtualPads", "A DualSense for a player needs the kernel's uhid, which this computer does not let programs use yet: "
		"they get an Xbox controller. Allow it once with \"Set up controllers\" (controltogether-host controllers), as for the Xbox controllers.");
#else
	return QString();
#endif
}

uint8_t VirtualPads::NearestKind(uint8_t wanted)
{
#if PSRPT_VIGEM
	// ViGEmBus has a DualShock 4, no DualSense
	return wanted == coplay::kGcPadDualSense || wanted == coplay::kGcPadDualShock4 ? coplay::kGcPadDualShock4 : coplay::kGcPadXbox360;
#elif PSRPT_UINPUT
	// uhid takes the DualSense, which hid-playstation knows best: a DualShock 4's player gets one too
	return wanted == coplay::kGcPadDualSense || wanted == coplay::kGcPadDualShock4 ? coplay::kGcPadDualSense : coplay::kGcPadXbox360;
#else
	(void)wanted;
	return coplay::kGcPadXbox360;
#endif
}

#if PSRPT_UINPUT
static QString Pkexec()
{
	return QStandardPaths::findExecutable(QStringLiteral("pkexec"));
}
#endif

bool VirtualPads::CanSetUp()
{
#if PSRPT_VIGEM
	return !DriverSetup().isEmpty();
#elif PSRPT_UINPUT
	return !Pkexec().isEmpty();
#else
	return false;
#endif
}

VirtualPads::SetUpResult VirtualPads::SetUp(quintptr window, QString *why)
{
	QString unused;
	QString &out = why ? *why : unused;
	out.clear();
#if PSRPT_VIGEM
	const QString setup = DriverSetup();
	if(setup.isEmpty())
	{
		out = QCoreApplication::translate("VirtualPads", "The controller driver's setup is missing from the app's folder. Install the app again.");
		return SetUpResult::Failed;
	}
	// The shell's "run as administrator" wants COM on the thread that asks
	const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	const std::wstring file = setup.toStdWString();
	// Its own setup (Advanced Installer) without its windows, and without restarting by itself:
	// Windows' question whether it may change this computer is the one thing the person sees
	const std::wstring args = L"/exenoui /qn /norestart";
	SHELLEXECUTEINFOW info = {};
	info.cbSize = sizeof(info);
	info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
	info.hwnd = reinterpret_cast<HWND>(window);
	info.lpVerb = L"runas";
	info.lpFile = file.c_str();
	info.lpParameters = args.c_str();
	info.nShow = SW_HIDE;
	const bool started = ShellExecuteExW(&info);
	const DWORD start_error = started ? 0 : GetLastError();
	if(SUCCEEDED(com))
		CoUninitialize();
	if(!started)
	{
		if(start_error == ERROR_CANCELLED)
			return SetUpResult::Cancelled;
		out = QCoreApplication::translate("VirtualPads", "The controller driver's setup did not start (error %1).").arg(start_error);
		return SetUpResult::Failed;
	}
	DWORD code = 0;
	if(info.hProcess)
	{
		WaitForSingleObject(info.hProcess, INFINITE);
		GetExitCodeProcess(info.hProcess, &code);
		CloseHandle(info.hProcess);
	}
	// What Windows Installer says: 1602 the person cancelled, 3010 and 1641 restart first
	if(code == 1602)
		return SetUpResult::Cancelled;
	// Asked again: the driver may answer at once, or only after a restart
	if(Problem().isEmpty())
		return SetUpResult::Done;
	if(code == 3010 || code == 1641)
		return SetUpResult::Restart;
	if(code != 0)
	{
		out = QCoreApplication::translate("VirtualPads", "The controller driver's setup ended with error %1.").arg(code);
		return SetUpResult::Failed;
	}
	// Set up, but not answering yet: a moment later it does, or after a restart
	QThread::msleep(1500);
	return Problem().isEmpty() ? SetUpResult::Done : SetUpResult::Restart;
#elif PSRPT_UINPUT
	const QString pkexec = Pkexec();
	if(pkexec.isEmpty())
	{
		out = QCoreApplication::translate("VirtualPads", "This system has no pkexec to ask for the password. Run the command below in a terminal instead.");
		return SetUpResult::Failed;
	}
	// FixCommand() as root, in one go: one question for the password
	const QString script = QStringLiteral("printf '%s\\n' '%1' '%2' > %3 && modprobe uinput && { modprobe uhid || true; } "
		"&& udevadm control --reload-rules && udevadm trigger")
		.arg(QLatin1String(kUinputRule), QLatin1String(kUhidRule), QLatin1String(kUinputRuleFile));
	QProcess process;
	process.setProcessChannelMode(QProcess::MergedChannels);
	process.start(pkexec, { QStringLiteral("/bin/sh"), QStringLiteral("-c"), script });
	if(!process.waitForStarted(10000))
	{
		out = QCoreApplication::translate("VirtualPads", "pkexec did not start. Run the command below in a terminal instead.");
		return SetUpResult::Failed;
	}
	// As long as the person takes to type the password
	process.waitForFinished(-1);
	const int code = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
	const QString said = QString::fromLocal8Bit(process.readAll()).trimmed();
	// pkexec: 126 the question was dismissed, 127 not allowed (or no one to ask, as in a Steam Deck's Game Mode)
	if(code == 126)
		return SetUpResult::Cancelled;
	if(code != 0)
	{
		out = said.isEmpty()
			? QCoreApplication::translate("VirtualPads", "It did not work (pkexec ended with %1). Run the command below in a terminal instead.").arg(code)
			: QCoreApplication::translate("VirtualPads", "It did not work: %1. Run the command below in a terminal instead.").arg(said.section(QLatin1Char('\n'), -1));
		return SetUpResult::Failed;
	}
	// The rule gives the person at the computer the devices a moment later
	for(int i = 0; i < 10 && (!Problem().isEmpty() || !PlayStationProblem().isEmpty()); i++)
		QThread::msleep(300);
	if(Problem().isEmpty())
		return SetUpResult::Done;
	out = QCoreApplication::translate("VirtualPads", "Allowed, but the controllers cannot be added yet. Log out and in again, or restart the computer.");
	return SetUpResult::Failed;
#else
	Q_UNUSED(window);
	out = Problem();
	return SetUpResult::Failed;
#endif
}

#if PSRPT_UINPUT
/** A controller as the kernel's xpad driver shows an Xbox 360 controller, so every game knows it. */
class UinputPad
{
	public:
		~UinputPad() { Close(); }

		bool Open(int number, std::function<void(uint8_t, uint8_t)> rumble, std::string *error)
		{
			on_rumble = std::move(rumble);
			fd = open("/dev/uinput", O_RDWR | O_NONBLOCK | O_CLOEXEC);
			if(fd < 0)
			{
				*error = std::string("/dev/uinput: ") + strerror(errno);
				return false;
			}
			bool ok = ioctl(fd, UI_SET_EVBIT, EV_KEY) == 0 && ioctl(fd, UI_SET_EVBIT, EV_ABS) == 0
				&& ioctl(fd, UI_SET_EVBIT, EV_FF) == 0 && ioctl(fd, UI_SET_FFBIT, FF_RUMBLE) == 0;
			for(int key : { BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR })
				ok = ok && ioctl(fd, UI_SET_KEYBIT, key) == 0;
			struct { int code, min, max, fuzz, flat; } const axes[] = {
				{ ABS_X, -32768, 32767, 16, 128 }, { ABS_Y, -32768, 32767, 16, 128 },
				{ ABS_RX, -32768, 32767, 16, 128 }, { ABS_RY, -32768, 32767, 16, 128 },
				{ ABS_Z, 0, 255, 0, 0 }, { ABS_RZ, 0, 255, 0, 0 },
				{ ABS_HAT0X, -1, 1, 0, 0 }, { ABS_HAT0Y, -1, 1, 0, 0 },
			};
			for(const auto &a : axes)
			{
				uinput_abs_setup abs;
				memset(&abs, 0, sizeof(abs));
				abs.code = static_cast<__u16>(a.code);
				abs.absinfo.minimum = a.min;
				abs.absinfo.maximum = a.max;
				abs.absinfo.fuzz = a.fuzz;
				abs.absinfo.flat = a.flat;
				ok = ok && ioctl(fd, UI_SET_EVBIT, EV_ABS) == 0 && ioctl(fd, UI_SET_ABSBIT, a.code) == 0
					&& ioctl(fd, UI_ABS_SETUP, &abs) == 0;
			}
			uinput_setup setup;
			memset(&setup, 0, sizeof(setup));
			setup.id.bustype = BUS_USB;
			setup.id.vendor = 0x045e;  // Microsoft
			setup.id.product = 0x028e; // Xbox 360 controller
			setup.id.version = 0x0114;
			// The app's own controller list leaves these out by this name (controllermanager.cpp)
			snprintf(setup.name, sizeof(setup.name), "Xbox 360 Controller (ControlTogether %d)", number);
			setup.ff_effects_max = kEffects;
			ok = ok && ioctl(fd, UI_DEV_SETUP, &setup) == 0 && ioctl(fd, UI_DEV_CREATE) == 0;
			if(!ok)
			{
				*error = std::string("the controller could not be added: ") + strerror(errno);
				close(fd);
				fd = -1;
				return false;
			}
			running = true;
			reader = std::thread([this] { Read(); });
			return true;
		}

		void Close()
		{
			running = false;
			if(reader.joinable())
				reader.join();
			if(fd >= 0)
			{
				ioctl(fd, UI_DEV_DESTROY);
				close(fd);
				fd = -1;
			}
		}

		void Set(const coplay::PadState &p)
		{
			if(fd < 0)
				return;
			input_event events[24];
			int n = 0;
			auto add = [&](int type, int code, int value) {
				memset(&events[n], 0, sizeof(events[n]));
				events[n].type = static_cast<__u16>(type);
				events[n].code = static_cast<__u16>(code);
				events[n].value = value;
				n++;
			};
			using namespace coplay;
			// By where the buttons are: Cross is A, Square is X
			const struct { uint32_t from; int to; } map[] = {
				{ kButtonCross, BTN_A }, { kButtonCircle, BTN_B }, { kButtonSquare, BTN_X }, { kButtonTriangle, BTN_Y },
				{ kButtonL1, BTN_TL }, { kButtonR1, BTN_TR }, { kButtonOptions, BTN_START }, { kButtonPs, BTN_MODE },
				{ kButtonL3, BTN_THUMBL }, { kButtonR3, BTN_THUMBR },
			};
			for(const auto &m : map)
				add(EV_KEY, m.to, (p.buttons & m.from) ? 1 : 0);
			// The touchpad's click is the closest a DualSense has to "Back"
			add(EV_KEY, BTN_SELECT, (p.buttons & (kButtonShare | kButtonTouchpad)) ? 1 : 0);
			add(EV_ABS, ABS_X, p.left_x);
			// Up is negative here too, as on a PlayStation controller
			add(EV_ABS, ABS_Y, p.left_y);
			add(EV_ABS, ABS_RX, p.right_x);
			add(EV_ABS, ABS_RY, p.right_y);
			add(EV_ABS, ABS_Z, p.l2);
			add(EV_ABS, ABS_RZ, p.r2);
			add(EV_ABS, ABS_HAT0X, (p.buttons & kButtonDpadRight) ? 1 : (p.buttons & kButtonDpadLeft) ? -1 : 0);
			add(EV_ABS, ABS_HAT0Y, (p.buttons & kButtonDpadDown) ? 1 : (p.buttons & kButtonDpadUp) ? -1 : 0);
			add(EV_SYN, SYN_REPORT, 0);
			const ssize_t written = write(fd, events, sizeof(events[0]) * static_cast<size_t>(n));
			(void)written;
		}

	private:
		static constexpr int kEffects = 16;

		/** The game's rumble: effects it uploads, then plays and stops. */
		void Read()
		{
			struct Effect { uint16_t strong = 0, weak = 0, length = 0; };
			Effect effects[kEffects];
			std::chrono::steady_clock::time_point stop_at;
			bool rumbling = false;
			while(running)
			{
				pollfd pfd = { fd, POLLIN, 0 };
				poll(&pfd, 1, 50);
				if(rumbling && std::chrono::steady_clock::now() >= stop_at)
				{
					rumbling = false;
					if(on_rumble)
						on_rumble(0, 0);
				}
				input_event ev;
				while(read(fd, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev)))
				{
					if(ev.type == EV_UINPUT && ev.code == UI_FF_UPLOAD)
					{
						uinput_ff_upload up;
						memset(&up, 0, sizeof(up));
						up.request_id = static_cast<__u32>(ev.value);
						if(ioctl(fd, UI_BEGIN_FF_UPLOAD, &up) == 0)
						{
							if(up.effect.id >= 0 && up.effect.id < kEffects && up.effect.type == FF_RUMBLE)
							{
								effects[up.effect.id].strong = up.effect.u.rumble.strong_magnitude;
								effects[up.effect.id].weak = up.effect.u.rumble.weak_magnitude;
								effects[up.effect.id].length = up.effect.replay.length;
							}
							up.retval = 0;
							ioctl(fd, UI_END_FF_UPLOAD, &up);
						}
					}
					else if(ev.type == EV_UINPUT && ev.code == UI_FF_ERASE)
					{
						uinput_ff_erase erase;
						memset(&erase, 0, sizeof(erase));
						erase.request_id = static_cast<__u32>(ev.value);
						if(ioctl(fd, UI_BEGIN_FF_ERASE, &erase) == 0)
						{
							if(erase.effect_id < static_cast<__u32>(kEffects))
								effects[erase.effect_id] = Effect();
							erase.retval = 0;
							ioctl(fd, UI_END_FF_ERASE, &erase);
						}
					}
					else if(ev.type == EV_FF && ev.code < kEffects)
					{
						const Effect &e = effects[ev.code];
						const bool on = ev.value > 0 && (e.strong || e.weak);
						if(on_rumble)
							on_rumble(on ? static_cast<uint8_t>(e.strong >> 8) : 0, on ? static_cast<uint8_t>(e.weak >> 8) : 0);
						rumbling = on && e.length > 0 && e.length < 0xffff;
						if(rumbling)
							stop_at = std::chrono::steady_clock::now() + std::chrono::milliseconds(e.length);
					}
				}
			}
		}

		int fd = -1;
		std::atomic<bool> running{false};
		std::thread reader;
		std::function<void(uint8_t, uint8_t)> on_rumble;
};

/**
 * A DualSense through uhid (from 1.0.0, a game computer's player who holds one): the kernel's
 * hid-playstation takes it as a wired DualSense, with its motion sensors and touchpad, and Steam
 * and SDL read it as one. The reports are coplay/gamecomputer_pads.h's; this answers the feature
 * reports the driver asks for while it starts, and reads what the game sets (motors, adaptive
 * triggers, light bar, player lights).
 */
class UhidDualSense
{
	public:
		~UhidDualSense() { Close(); }

		bool Open(int number, std::function<void(uint8_t, uint8_t)> rumble,
			std::function<void(const coplay::GcPadFeedback &)> feedback, std::string *error)
		{
			on_rumble = std::move(rumble);
			on_feedback = std::move(feedback);
			fd = open("/dev/uhid", O_RDWR | O_CLOEXEC);
			if(fd < 0)
			{
				*error = std::string("/dev/uhid: ") + strerror(errno);
				return false;
			}
			// An address of its own (locally administered): hid-playstation takes one controller per address
			std::random_device entropy;
			for(uint8_t &b : mac)
				b = static_cast<uint8_t>(entropy());
			mac[0] = static_cast<uint8_t>((mac[0] & 0xfc) | 0x02);
			uhid_event ev;
			memset(&ev, 0, sizeof(ev));
			ev.type = UHID_CREATE2;
			// The app's own controller list leaves these out by this name (controllermanager.cpp)
			snprintf(reinterpret_cast<char *>(ev.u.create2.name), sizeof(ev.u.create2.name),
				"DualSense Wireless Controller (ControlTogether %d)", number);
			snprintf(reinterpret_cast<char *>(ev.u.create2.uniq), sizeof(ev.u.create2.uniq),
				"%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
			const std::vector<uint8_t> &descriptor = coplay::DualSenseReportDescriptor();
			memcpy(ev.u.create2.rd_data, descriptor.data(), descriptor.size());
			ev.u.create2.rd_size = static_cast<__u16>(descriptor.size());
			ev.u.create2.bus = BUS_USB;
			ev.u.create2.vendor = coplay::kDualSenseVendorId;
			ev.u.create2.product = coplay::kDualSenseProductId;
			ev.u.create2.version = 0x0100;
			if(!Write(ev))
			{
				*error = std::string("the DualSense could not be added: ") + strerror(errno);
				close(fd);
				fd = -1;
				return false;
			}
			kept = coplay::GcPadFeedback();
			kept.kind = coplay::kGcPadDualSense;
			start = std::chrono::steady_clock::now();
			running = true;
			// At once: the driver asks for its feature reports while it starts
			reader = std::thread([this] { Read(); });
			Set(coplay::PadState());
			ticker = std::thread([this] { Tick(); });
			return true;
		}

		void Close()
		{
			{
				std::lock_guard<std::mutex> lock(state_mutex);
				running = false;
			}
			state_changed.notify_all();
			if(ticker.joinable())
				ticker.join();
			if(reader.joinable())
				reader.join();
			if(fd >= 0)
			{
				uhid_event ev;
				memset(&ev, 0, sizeof(ev));
				ev.type = UHID_DESTROY;
				Write(ev);
				close(fd);
				fd = -1;
			}
		}

		/**
		 * The player's controller as it is now. A real DualSense reports at a steady rate (1000 a second
		 * over USB, about 250 over Bluetooth); this one reports a change of a button, stick, trigger or
		 * the touchpad at once (at most once a millisecond), and otherwise 250 times a second with the
		 * newest motion (Tick()): before, every state the app sent became a report, about 1,250 a second.
		 */
		void Set(const coplay::PadState &p)
		{
			if(fd < 0)
				return;
			std::lock_guard<std::mutex> lock(state_mutex);
			latest = p;
			const auto now = std::chrono::steady_clock::now();
			if(!SameControls(p, sent) && now - last_report >= std::chrono::milliseconds(1))
				Report(now);
		}

		/** The steady reports (kReportInterval), from a thread of its own. */
		void Tick()
		{
			std::unique_lock<std::mutex> lock(state_mutex);
			while(running)
			{
				const auto due = last_report + kReportInterval;
				if(std::chrono::steady_clock::now() < due)
				{
					state_changed.wait_until(lock, due);
					continue;
				}
				Report(std::chrono::steady_clock::now());
			}
		}

		/** Whether two states differ only in their motion (which a steady report carries). */
		static bool SameControls(const coplay::PadState &a, const coplay::PadState &b)
		{
			return a.buttons == b.buttons && a.l2 == b.l2 && a.r2 == b.r2 && a.left_x == b.left_x && a.left_y == b.left_y
				&& a.right_x == b.right_x && a.right_y == b.right_y && a.touches[0] == b.touches[0] && a.touches[1] == b.touches[1];
		}

		coplay::GcPadFeedback Feedback() const
		{
			std::lock_guard<std::mutex> lock(feedback_mutex);
			return kept;
		}

	private:
		/** 250 reports a second, as a DualSense over Bluetooth: motion stays smooth. */
		static constexpr std::chrono::microseconds kReportInterval{4000};

		/** One input report of the newest state; with state_mutex held. */
		void Report(std::chrono::steady_clock::time_point now)
		{
			std::array<uint8_t, coplay::kDualSenseInputReportSize> report;
			// The controller's clock: a third of a microsecond a step
			const auto us = std::chrono::duration_cast<std::chrono::microseconds>(now - start).count();
			coplay::BuildDualSenseInputReport(latest, seq++, static_cast<uint32_t>(us * 3), report);
			uhid_event ev;
			memset(&ev, 0, sizeof(ev));
			ev.type = UHID_INPUT2;
			ev.u.input2.size = static_cast<__u16>(report.size());
			memcpy(ev.u.input2.data, report.data(), report.size());
			Write(ev);
			sent = latest;
			last_report = now;
		}

		bool Write(const uhid_event &ev)
		{
			std::lock_guard<std::mutex> lock(write_mutex);
			return write(fd, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev));
		}

		void Read()
		{
			// What it is, first and from this thread: what the game sets later can only come after it
			if(on_feedback)
				on_feedback(Feedback());
			while(running)
			{
				pollfd pfd = { fd, POLLIN, 0 };
				if(poll(&pfd, 1, 100) <= 0)
					continue;
				uhid_event ev;
				memset(&ev, 0, sizeof(ev));
				if(read(fd, &ev, sizeof(ev)) <= 0)
					continue;
				switch(ev.type)
				{
					case UHID_GET_REPORT:
					{
						// Calibration, its address, its firmware: what the driver and Steam ask for
						uhid_event reply;
						memset(&reply, 0, sizeof(reply));
						reply.type = UHID_GET_REPORT_REPLY;
						reply.u.get_report_reply.id = ev.u.get_report.id;
						std::vector<uint8_t> data;
						if(ev.u.get_report.rtype == UHID_FEATURE_REPORT && coplay::DualSenseFeatureReport(ev.u.get_report.rnum, mac, data))
						{
							reply.u.get_report_reply.err = 0;
							reply.u.get_report_reply.size = static_cast<__u16>(data.size());
							memcpy(reply.u.get_report_reply.data, data.data(), data.size());
						}
						else
							reply.u.get_report_reply.err = EIO;
						Write(reply);
						break;
					}
					case UHID_SET_REPORT:
					{
						uhid_event reply;
						memset(&reply, 0, sizeof(reply));
						reply.type = UHID_SET_REPORT_REPLY;
						reply.u.set_report_reply.id = ev.u.set_report.id;
						reply.u.set_report_reply.err = 0;
						Write(reply);
						break;
					}
					case UHID_OUTPUT:
					{
						coplay::DualSenseOutput out;
						if(!coplay::ParseDualSenseOutputReport(ev.u.output.data, std::min<size_t>(ev.u.output.size, sizeof(ev.u.output.data)), out))
							break;
						if(out.rumble && on_rumble)
							on_rumble(out.rumble_left, out.rumble_right);
						coplay::GcPadFeedback now;
						{
							std::lock_guard<std::mutex> lock(feedback_mutex);
							const coplay::GcPadFeedback before = kept;
							coplay::ApplyDualSenseOutput(out, kept);
							if(kept == before)
								break;
							now = kept;
						}
						if(on_feedback)
							on_feedback(now);
						break;
					}
					default:
						break;
				}
			}
		}

		int fd = -1;
		std::array<uint8_t, 6> mac{};
		std::chrono::steady_clock::time_point start;
		std::atomic<bool> running{false};
		std::thread reader;
		std::thread ticker;
		std::mutex write_mutex;
		// With state_mutex: the newest state, the last one reported and when, the report's counter
		std::mutex state_mutex;
		std::condition_variable state_changed;
		coplay::PadState latest;
		coplay::PadState sent;
		std::chrono::steady_clock::time_point last_report;
		uint8_t seq = 0;
		mutable std::mutex feedback_mutex;
		coplay::GcPadFeedback kept;
		std::function<void(uint8_t, uint8_t)> on_rumble;
		std::function<void(const coplay::GcPadFeedback &)> on_feedback;
};
#endif

#if PSRPT_VIGEM
/** XInput's buttons from a PlayStation controller's, by where they are on the controller. */
static XUSB_REPORT ToXusb(const PadState &p)
{
	XUSB_REPORT r;
	XUSB_REPORT_INIT(&r);
	struct { uint32_t from; USHORT to; } const map[] = {
		{ kButtonCross, XUSB_GAMEPAD_A },
		{ kButtonCircle, XUSB_GAMEPAD_B },
		{ kButtonSquare, XUSB_GAMEPAD_X },
		{ kButtonTriangle, XUSB_GAMEPAD_Y },
		{ kButtonDpadUp, XUSB_GAMEPAD_DPAD_UP },
		{ kButtonDpadDown, XUSB_GAMEPAD_DPAD_DOWN },
		{ kButtonDpadLeft, XUSB_GAMEPAD_DPAD_LEFT },
		{ kButtonDpadRight, XUSB_GAMEPAD_DPAD_RIGHT },
		{ kButtonL1, XUSB_GAMEPAD_LEFT_SHOULDER },
		{ kButtonR1, XUSB_GAMEPAD_RIGHT_SHOULDER },
		{ kButtonL3, XUSB_GAMEPAD_LEFT_THUMB },
		{ kButtonR3, XUSB_GAMEPAD_RIGHT_THUMB },
		{ kButtonOptions, XUSB_GAMEPAD_START },
		{ kButtonShare, XUSB_GAMEPAD_BACK },
		// The touchpad's click is the closest a DualSense has to "View" on an Xbox controller
		{ kButtonTouchpad, XUSB_GAMEPAD_BACK },
		{ kButtonPs, XUSB_GAMEPAD_GUIDE },
	};
	for(const auto &m : map)
	{
		if(p.buttons & m.from)
			r.wButtons |= m.to;
	}
	r.bLeftTrigger = p.l2;
	r.bRightTrigger = p.r2;
	// Up is negative on a PlayStation controller, positive for XInput
	auto up = [](int16_t v) { return static_cast<SHORT>(std::clamp(-static_cast<int>(v), -32768, 32767)); };
	r.sThumbLX = p.left_x;
	r.sThumbLY = up(p.left_y);
	r.sThumbRX = p.right_x;
	r.sThumbRY = up(p.right_y);
	return r;
}

/**
 * A new Xbox 360 controller at rest, as games read it. Until the bus is given a report that differs
 * from its own empty one, XInput reads the new controller with its sticks off centre (-3356 and
 * -1869 on a Windows 11 PC, ViGEmBus 1.22), and the empty report a resting player sends is not
 * passed on, as it is no change. Games that add up all controllers' sticks (the N64 recomps do)
 * then walk by themselves, more with each controller nobody holds. A report with a stick a hair
 * off and then the empty one make it read centred.
 */
static void SettleXusb(PVIGEM_CLIENT client, PVIGEM_TARGET pad)
{
	XUSB_REPORT r;
	XUSB_REPORT_INIT(&r);
	r.sThumbLX = 1;
	vigem_target_x360_update(client, pad, r);
	XUSB_REPORT_INIT(&r);
	vigem_target_x360_update(client, pad, r);
}

/** A DualShock 4's whole report (motion, touchpad) for ViGEm, from coplay's bytes. */
static DS4_REPORT_EX ToDs4(const PadState &p, uint8_t touch_packet)
{
	std::array<uint8_t, coplay::kDualShock4ReportSize> bytes;
	// Its clock: 5.33 µs a step
	static const auto start = std::chrono::steady_clock::now();
	const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
	coplay::BuildDualShock4Report(p, static_cast<uint16_t>(us * 3 / 16), touch_packet, bytes);
	DS4_REPORT_EX r;
	memset(&r, 0, sizeof(r));
	memcpy(r.ReportBuffer, bytes.data(), std::min(sizeof(r.ReportBuffer), bytes.size()));
	return r;
}
#endif

namespace {
/** Every VirtualPads alive, for IsOwnSlot() and AnyPlugged(). */
std::mutex registry_mutex;
std::vector<VirtualPads *> registry;
std::atomic<int> plug_generation{0};
}

struct VirtualPads::Private
{
	mutable std::mutex mutex;
	/** Why the last PlayStation controller asked for became an Xbox 360 controller (with mutex). */
	QString kind_problem;
#if PSRPT_UINPUT
	bool open = false;
	/** One player's controller: an Xbox 360 controller (uinput) or a DualSense (uhid). */
	struct Pad
	{
		uint8_t kind = coplay::kGcPadXbox360;
		std::unique_ptr<UinputPad> xbox;
		std::unique_ptr<UhidDualSense> dualsense;
	};
	std::vector<Pad> pads;
#endif
#if PSRPT_VIGEM
	PVIGEM_CLIENT client = nullptr;
	std::vector<PVIGEM_TARGET> pads;
	/** Each one's kind, and for a DualShock 4 its touch counter, last touches and what the game set. */
	std::vector<uint8_t> kinds;
	std::vector<uint8_t> touch_packets;
	std::vector<std::array<coplay::PadTouch, 2>> touches;
	std::vector<coplay::GcPadFeedback> feedback;
	VirtualPads *owner = nullptr;

	// Deprecated in ViGEmClient for the raw output reports, still there: the motors and the light bar
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
	static void CALLBACK OnDs4Notification(PVIGEM_CLIENT, PVIGEM_TARGET target, UCHAR large_motor, UCHAR small_motor,
		DS4_LIGHTBAR_COLOR light_bar, LPVOID user)
	{
		auto self = static_cast<Private *>(user);
		int index = -1;
		coplay::GcPadFeedback now;
		bool changed = false;
		{
			std::lock_guard<std::mutex> lock(self->mutex);
			auto it = std::find(self->pads.begin(), self->pads.end(), target);
			if(it != self->pads.end())
			{
				index = static_cast<int>(it - self->pads.begin());
				coplay::GcPadFeedback &f = self->feedback[static_cast<size_t>(index)];
				const std::array<uint8_t, 3> rgb = { light_bar.Red, light_bar.Green, light_bar.Blue };
				changed = !(f.set & coplay::kGcFeedbackLightBar) || f.light_bar != rgb;
				f.set |= coplay::kGcFeedbackLightBar;
				f.light_bar = rgb;
				now = f;
			}
		}
		if(index < 0)
			return;
		if(self->owner->on_rumble)
			self->owner->on_rumble(index, large_motor, small_motor);
		if(changed && self->owner->on_feedback)
			self->owner->on_feedback(index, now);
	}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

	static void CALLBACK OnNotification(PVIGEM_CLIENT, PVIGEM_TARGET target, UCHAR large, UCHAR small, UCHAR, LPVOID user)
	{
		auto self = static_cast<Private *>(user);
		int index = -1;
		{
			std::lock_guard<std::mutex> lock(self->mutex);
			auto it = std::find(self->pads.begin(), self->pads.end(), target);
			if(it != self->pads.end())
				index = static_cast<int>(it - self->pads.begin());
		}
		if(index >= 0 && self->owner->on_rumble)
			self->owner->on_rumble(index, large, small);
	}
#endif
};

QString VirtualPads::Problem()
{
#if PSRPT_VIGEM
	PVIGEM_CLIENT client = vigem_alloc();
	if(!client)
		return QCoreApplication::translate("VirtualPads", "Out of memory.");
	const VIGEM_ERROR err = vigem_connect(client);
	vigem_free(client);
	if(VIGEM_SUCCESS(err))
		return QString();
	if(err == VIGEM_ERROR_BUS_NOT_FOUND)
		return QCoreApplication::translate("VirtualPads", "Your friends play through game controllers on this computer, which need a small controller driver. Set it up once (Windows asks for permission), then share again.");
	if(err == VIGEM_ERROR_BUS_VERSION_MISMATCH)
		return QCoreApplication::translate("VirtualPads", "The controller driver on this computer is too old. Set up the new one (Windows asks for permission), then share again.");
	return QCoreApplication::translate("VirtualPads", "The controller driver does not answer (error 0x%1). Restarting the computer may help.")
		.arg(static_cast<unsigned>(err), 8, 16, QLatin1Char('0'));
#elif PSRPT_UINPUT
	const int fd = open("/dev/uinput", O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if(fd >= 0)
	{
		close(fd);
		return QString();
	}
	if(errno == ENOENT || errno == ENODEV)
		return QCoreApplication::translate("VirtualPads", "Your friends play through game controllers on this computer, which need the kernel's uinput. Allow it once (it asks for your password), then share again.");
	return QCoreApplication::translate("VirtualPads", "Your friends play through game controllers on this computer, which this app may not add yet. Allow it once (it asks for your password; Steam's controller support sets up the same), then share again.");
#elif defined(__APPLE__)
	return QCoreApplication::translate("VirtualPads", "On a Mac your friends watch: macOS lets apps add game controllers only with a permission Apple gives out itself. You play on your own controller or keyboard.");
#else
	return QCoreApplication::translate("VirtualPads", "On this system your friends cannot play a game on this computer yet: they can watch.");
#endif
}

VirtualPads::VirtualPads() : d(std::make_unique<Private>())
{
#if PSRPT_VIGEM
	d->owner = this;
#endif
	std::lock_guard<std::mutex> lock(registry_mutex);
	registry.push_back(this);
}

VirtualPads::~VirtualPads()
{
	{
		std::lock_guard<std::mutex> lock(registry_mutex);
		registry.erase(std::remove(registry.begin(), registry.end(), this), registry.end());
	}
	Close();
}

bool VirtualPads::IsOwnSlot(int slot)
{
#if PSRPT_VIGEM
	std::lock_guard<std::mutex> registry_lock(registry_mutex);
	for(VirtualPads *pads : registry)
	{
		std::lock_guard<std::mutex> lock(pads->d->mutex);
		if(!pads->d->client)
			continue;
		for(PVIGEM_TARGET pad : pads->d->pads)
		{
			ULONG index = 0;
			if(VIGEM_SUCCESS(vigem_target_x360_get_user_index(pads->d->client, pad, &index)) && static_cast<int>(index) == slot)
				return true;
		}
	}
#else
	(void)slot;
#endif
	return false;
}

int VirtualPads::PlugGeneration()
{
	return plug_generation;
}

bool VirtualPads::AnyPlugged()
{
	std::lock_guard<std::mutex> registry_lock(registry_mutex);
	for(VirtualPads *pads : registry)
	{
		if(pads->Count() > 0)
			return true;
	}
	return false;
}

bool VirtualPads::Open(std::string *error)
{
#if PSRPT_VIGEM
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->client)
		return true;
	d->client = vigem_alloc();
	if(!d->client)
	{
		*error = "out of memory";
		return false;
	}
	const VIGEM_ERROR err = vigem_connect(d->client);
	if(!VIGEM_SUCCESS(err))
	{
		vigem_free(d->client);
		d->client = nullptr;
		*error = Problem().toStdString();
		return false;
	}
	return true;
#elif PSRPT_UINPUT
	const QString problem = Problem();
	if(!problem.isEmpty())
	{
		*error = problem.toStdString();
		return false;
	}
	std::lock_guard<std::mutex> lock(d->mutex);
	d->open = true;
	return true;
#else
	*error = Problem().toStdString();
	return false;
#endif
}

void VirtualPads::Close()
{
#if PSRPT_VIGEM
	SetCount(0);
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->client)
	{
		vigem_disconnect(d->client);
		vigem_free(d->client);
		d->client = nullptr;
	}
#elif PSRPT_UINPUT
	SetCount(0);
	std::lock_guard<std::mutex> lock(d->mutex);
	d->open = false;
#endif
}

bool VirtualPads::IsOpen() const
{
#if PSRPT_VIGEM
	std::lock_guard<std::mutex> lock(d->mutex);
	return d->client != nullptr;
#elif PSRPT_UINPUT
	std::lock_guard<std::mutex> lock(d->mutex);
	return d->open;
#else
	return false;
#endif
}

void VirtualPads::SetCount(int count)
{
	// The ones there keep their kind; new ones are Xbox 360 controllers
	count = std::clamp(count, 0, kMaxPads);
	std::vector<uint8_t> kinds;
	for(int i = 0; i < count; i++)
		kinds.push_back(i < Count() ? Kind(i) : coplay::kGcPadXbox360);
	SetKinds(kinds);
}

void VirtualPads::SetKinds(const std::vector<uint8_t> &asked)
{
	std::vector<uint8_t> wanted;
	for(size_t i = 0; i < asked.size() && i < static_cast<size_t>(kMaxPads); i++)
		wanted.push_back(NearestKind(asked[i]));
	// What was plugged in: its kind, told once it is
	std::vector<std::pair<int, coplay::GcPadFeedback>> plugged;
#if PSRPT_VIGEM
	std::vector<std::pair<PVIGEM_TARGET, uint8_t>> added, gone;
	PVIGEM_CLIENT client = nullptr;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		client = d->client;
		if(!client)
			return;
		if(d->pads.empty() && !wanted.empty())
			plug_generation++;
		// From the first player whose kind changes on, all are plugged in again: games number them as they come
		size_t keep = 0;
		while(keep < d->pads.size() && keep < wanted.size() && d->kinds[keep] == wanted[keep])
			keep++;
		while(d->pads.size() > keep)
		{
			gone.emplace_back(d->pads.back(), d->kinds.back());
			d->pads.pop_back();
			d->kinds.pop_back();
			d->touch_packets.pop_back();
			d->touches.pop_back();
			d->feedback.pop_back();
		}
		while(d->pads.size() < wanted.size())
		{
			uint8_t kind = wanted[d->pads.size()];
			PVIGEM_TARGET pad = kind == coplay::kGcPadDualShock4 ? vigem_target_ds4_alloc() : vigem_target_x360_alloc();
			VIGEM_ERROR err = pad ? vigem_target_add(client, pad) : VIGEM_ERROR_NO_FREE_SLOT;
			if(pad && !VIGEM_SUCCESS(err))
			{
				vigem_target_free(pad);
				pad = nullptr;
			}
			if(!pad && kind != coplay::kGcPadXbox360)
			{
				// No DualShock 4 (an older driver?): the Xbox controller every game takes
				d->kind_problem = QCoreApplication::translate("VirtualPads", "The controller driver did not add a DualShock 4 (error 0x%1): "
					"an Xbox controller instead.").arg(static_cast<unsigned>(err), 8, 16, QLatin1Char('0'));
				kind = coplay::kGcPadXbox360;
				pad = vigem_target_x360_alloc();
				if(pad && !VIGEM_SUCCESS(vigem_target_add(client, pad)))
				{
					vigem_target_free(pad);
					pad = nullptr;
				}
			}
			if(!pad)
				break;
			// At rest from the start, before anybody can send it a state (Set() waits for the lock)
			if(kind == coplay::kGcPadXbox360)
				SettleXusb(client, pad);
			coplay::GcPadFeedback f;
			f.kind = kind;
			plugged.emplace_back(static_cast<int>(d->pads.size()), f);
			d->pads.push_back(pad);
			d->kinds.push_back(kind);
			d->touch_packets.push_back(0);
			d->touches.push_back({});
			d->feedback.push_back(f);
			added.emplace_back(pad, kind);
		}
	}
	// Outside the lock: the driver may call back right away, and the callback takes it
	for(const auto &e : gone)
	{
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
		if(e.second == coplay::kGcPadDualShock4)
			vigem_target_ds4_unregister_notification(e.first);
		else
			vigem_target_x360_unregister_notification(e.first);
		vigem_target_remove(client, e.first);
		vigem_target_free(e.first);
	}
	for(const auto &e : added)
	{
		if(e.second == coplay::kGcPadDualShock4)
			vigem_target_ds4_register_notification(client, e.first, &Private::OnDs4Notification, d.get());
		else
			vigem_target_x360_register_notification(client, e.first, &Private::OnNotification, d.get());
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
	}
#elif PSRPT_UINPUT
	std::vector<Private::Pad> gone;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		if(!d->open)
			return;
		if(d->pads.empty() && !wanted.empty())
			plug_generation++;
		// From the first player whose kind changes on, all are plugged in again: games number them as they come
		size_t keep = 0;
		while(keep < d->pads.size() && keep < wanted.size() && d->pads[keep].kind == wanted[keep])
			keep++;
		while(d->pads.size() > keep)
		{
			gone.push_back(std::move(d->pads.back()));
			d->pads.pop_back();
		}
		while(d->pads.size() < wanted.size())
		{
			const int index = static_cast<int>(d->pads.size());
			// On the pad's own thread; the owner forwards it
			auto rumble = [this, index](uint8_t left, uint8_t right) {
				if(on_rumble)
					on_rumble(index, left, right);
			};
			Private::Pad pad;
			std::string error;
			if(wanted[static_cast<size_t>(index)] == coplay::kGcPadDualSense)
			{
				auto feedback = [this, index](const coplay::GcPadFeedback &f) {
					if(on_feedback)
						on_feedback(index, f);
				};
				auto dualsense = std::make_unique<UhidDualSense>();
				if(dualsense->Open(index + 1, rumble, feedback, &error))
				{
					pad.kind = coplay::kGcPadDualSense;
					pad.dualsense = std::move(dualsense);
				}
				else
				{
					const QString problem = PlayStationProblem();
					d->kind_problem = problem.isEmpty() ? QString::fromStdString(error) : problem;
				}
			}
			if(!pad.dualsense)
			{
				auto xbox = std::make_unique<UinputPad>();
				if(!xbox->Open(index + 1, rumble, &error))
					break;
				pad.kind = coplay::kGcPadXbox360;
				pad.xbox = std::move(xbox);
			}
			// A DualSense says what it is from its own thread (UhidDualSense::Read())
			if(!pad.dualsense)
			{
				coplay::GcPadFeedback f;
				f.kind = pad.kind;
				plugged.emplace_back(index, f);
			}
			d->pads.push_back(std::move(pad));
		}
	}
	// Outside the lock: their threads end first
	gone.clear();
#else
	(void)wanted;
#endif
	for(const auto &e : plugged)
	{
		if(on_feedback)
			on_feedback(e.first, e.second);
	}
}

uint8_t VirtualPads::Kind(int index) const
{
	std::lock_guard<std::mutex> lock(d->mutex);
#if PSRPT_VIGEM
	if(index >= 0 && index < static_cast<int>(d->kinds.size()))
		return d->kinds[static_cast<size_t>(index)];
#elif PSRPT_UINPUT
	if(index >= 0 && index < static_cast<int>(d->pads.size()))
		return d->pads[static_cast<size_t>(index)].kind;
#else
	(void)index;
#endif
	return coplay::kGcPadXbox360;
}

QString VirtualPads::KindProblem() const
{
	std::lock_guard<std::mutex> lock(d->mutex);
	return d->kind_problem;
}

int VirtualPads::Count() const
{
#if PSRPT_VIGEM || PSRPT_UINPUT
	std::lock_guard<std::mutex> lock(d->mutex);
	return static_cast<int>(d->pads.size());
#else
	return 0;
#endif
}

void VirtualPads::Set(int index, const PadState &state)
{
#if PSRPT_VIGEM
	std::lock_guard<std::mutex> lock(d->mutex);
	if(!d->client || index < 0 || index >= static_cast<int>(d->pads.size()))
		return;
	const size_t i = static_cast<size_t>(index);
	if(d->kinds[i] == coplay::kGcPadDualShock4)
	{
		// Its touch reports count up when what is touched changes
		if(!(d->touches[i][0] == state.touches[0]) || !(d->touches[i][1] == state.touches[1]))
		{
			d->touch_packets[i]++;
			d->touches[i] = { state.touches[0], state.touches[1] };
		}
		vigem_target_ds4_update_ex(d->client, d->pads[i], ToDs4(state, d->touch_packets[i]));
	}
	else
		vigem_target_x360_update(d->client, d->pads[i], ToXusb(state));
#elif PSRPT_UINPUT
	std::lock_guard<std::mutex> lock(d->mutex);
	if(index < 0 || index >= static_cast<int>(d->pads.size()))
		return;
	Private::Pad &pad = d->pads[static_cast<size_t>(index)];
	if(pad.dualsense)
		pad.dualsense->Set(state);
	else if(pad.xbox)
		pad.xbox->Set(state);
#else
	(void)index;
	(void)state;
#endif
}
