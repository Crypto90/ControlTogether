
// Use the native entry point instead of SDL's WinMain wrapper.
#ifdef CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#endif
#ifdef main
#undef main
#endif

// ugly workaround because Windows does weird things and ENOTIME
int real_main(int argc, char *argv[]);
int main(int argc, char *argv[]) { return real_main(argc, argv); }

#include "startupmarks.h"
#include "pcinput.h"
#include <streamsession.h>
#include <settings.h>
#include <host.h>
#include <controllermanager.h>
#include <discoverymanager.h>
#include <qmlmainwindow.h>
#include <qmlbackend.h>
#include <tray.h>
#include <autostart.h>
#include <pinoverlay.h>
#include <QSettings>
#include <QTimer>
#include <QApplication>
#include <QtTypes>

#ifdef CHIAKI_ENABLE_CLI
#include <chiaki-cli.h>
#endif

#include <chiaki/session.h>
#include <chiaki/regist.h>
#include <chiaki/base64.h>

#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#include <unistd.h>
#ifdef __linux__
#include <cerrno>
#include <sched.h>
#include <sys/wait.h>
#endif
#include <climits>
#include <cstdlib>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <string>
#include <vector>

#ifdef CHIAKI_HAVE_WEBENGINE
#include <QtWebEngineQuick>
#endif

#include <QCommandLineParser>
#include <QMap>
#include <QSurfaceFormat>

Q_DECLARE_METATYPE(ChiakiLogLevel)
Q_DECLARE_METATYPE(ChiakiRegistEventType)

#if defined(CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE) && defined(Q_OS_LINUX)
#include <QtPlugin>
Q_IMPORT_PLUGIN(SDInputContextPlugin)
#endif

#ifdef CHIAKI_ENABLE_CLI
struct CLICommand
{
	int (*cmd)(ChiakiLog *log, int argc, char *argv[]);
};

static const QMap<QString, CLICommand> cli_commands = {
	{ "discover", { chiaki_cli_cmd_discover } },
	{ "wakeup", { chiaki_cli_cmd_wakeup } }
};
#endif

int RunShare(QGuiApplication &app, Settings *settings, bool exit_app_on_stream_exit, const QString &what)
{
	QmlMainWindow main_window(settings, exit_app_on_stream_exit);
	// This start shares this computer: no console is connected to
	main_window.cancelAutoConnect();
	main_window.show();
	auto timer = new QTimer(&main_window);
	timer->setInterval(50);
	QObject::connect(timer, &QTimer::timeout, &main_window, [&main_window, timer, what]() {
		if(!main_window.isExposed())
			return;
		timer->stop();
		timer->deleteLater();
		main_window.shareThisComputer(what);
	});
	timer->start();
	return app.exec();
}

int RunStream(QGuiApplication &app, const StreamSessionConnectInfo &connect_info);
/** How a plain start opens: with its window, in the tray, or (a Mac login item, which carries no --tray) in the tray if the system opened it at login. */
enum class TrayStart { No, Yes, IfAtLogin };
int RunMain(QGuiApplication &app, Settings *settings, bool exit_app_on_stream_exit, TrayStart tray_start);
int RunJoin(QGuiApplication &app, Settings *settings, bool exit_app_on_stream_exit, const QString &invite, const QString &name, bool controller_only);
int RunShare(QGuiApplication &app, Settings *settings, bool exit_app_on_stream_exit, const QString &what);

static void CopySettings(QSettings &from, QSettings &to)
{
	const QStringList keys = from.allKeys();
	for(const QString &key : keys)
		to.setValue(key, from.value(key));
}

/**
 * On the very first start: takes over the settings of a chiaki-ng (or Chiaki)
 * on this computer, registered consoles and profiles included, so that nobody
 * has to pair their console again. chiaki-ng's own settings stay as they are.
 */
static void ImportChiakiSettings()
{
	const QString org = QCoreApplication::organizationName();
	const QString app = QCoreApplication::applicationName();
	QSettings own(org, app);
	own.setFallbacksEnabled(false);
	if(!own.allKeys().isEmpty())
		return;
	QSettings theirs(QStringLiteral("Chiaki"), QStringLiteral("Chiaki"));
	theirs.setFallbacksEnabled(false);
	if(theirs.allKeys().isEmpty())
		return;
	CopySettings(theirs, own);

	int count = theirs.beginReadArray("profiles");
	QStringList profiles;
	for(int i = 0; i < count; i++)
	{
		theirs.setArrayIndex(i);
		profiles.append(theirs.value("settings/profile_name").toString());
	}
	theirs.endArray();
	for(const QString &profile : std::as_const(profiles))
	{
		if(profile.isEmpty())
			continue;
		QSettings from(QStringLiteral("Chiaki"), QStringLiteral("Chiaki-%1").arg(profile));
		QSettings to(org, QStringLiteral("%1-%2").arg(app, profile));
		from.setFallbacksEnabled(false);
		CopySettings(from, to);
	}

	QSettings render_from(QStringLiteral("Chiaki"), QStringLiteral("pl_render_params"));
	QSettings render_to(org, QStringLiteral("pl_render_params"));
	render_from.setFallbacksEnabled(false);
	CopySettings(render_from, render_to);
	own.sync();
}

#ifndef _WIN32
/**
 * A game computer (docs/game-computer.md): "ControlTogether controltogether-host ..." runs the
 * controltogether-host program that sits next to this one: inside an AppImage nothing else can
 * reach it. Its file keeps the name psrpt-host of before 0.9.0, and "ControlTogether psrpt-host
 * ..." works as before: the game computer's units written by 0.8.x say it, and so does the
 * step after an update of an app of 0.8.x (appupdate::AppImageSwapScript).
 * (On Windows psrpt-host.exe is started directly, from the app's folder.)
 */
static int RunGameComputerService(int argc, char *argv[])
{
	std::string own;
#if defined(__APPLE__)
	char buf[PATH_MAX] = {};
	uint32_t size = sizeof(buf);
	if(_NSGetExecutablePath(buf, &size) == 0)
		own = buf;
#else
	char buf[PATH_MAX] = {};
	const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
	if(n > 0)
		own.assign(buf, static_cast<size_t>(n));
#endif
	if(own.empty())
		own = argv[0];
	const std::string path = own.substr(0, own.find_last_of('/') + 1) + "psrpt-host";
	std::vector<char *> args;
	args.push_back(const_cast<char *>(path.c_str()));
	for(int i = 2; i < argc; i++)
		args.push_back(argv[i]);
	args.push_back(nullptr);
	execv(path.c_str(), args.data());
	fprintf(stderr, "controltogether-host is not next to this program (%s)\n", path.c_str());
	return 1;
}
#endif

#if defined(Q_OS_LINUX) && defined(CHIAKI_HAVE_WEBENGINE)
/**
 * Ubuntu 23.10 and newer let a program make a user namespace and then refuse everything in it (AppArmor). Chromium only
 * asks for the first, takes its sandbox for given and ends the whole app as its first page starts: a browser source, or
 * PlayStation's sign-in. This asks for what it really needs, in a process of its own. Where it is refused, Chromium is
 * told to leave the namespaces out, as it does by itself where there are none at all; its filter for system calls stays.
 * Only while the app has one thread (fork()).
 */
static bool WebNamespacesRefused()
{
	const pid_t child = fork();
	if(child < 0)
		return false;
	if(child == 0)
	{
		if(unshare(CLONE_NEWUSER) != 0)
			_exit(0); // none at all: Chromium sees that itself
		_exit(unshare(CLONE_NEWPID | CLONE_NEWNET) == 0 && chroot("/") == 0 ? 0 : 1);
	}
	int status = 0;
	while(waitpid(child, &status, 0) < 0)
	{
		if(errno != EINTR)
			return false;
	}
	return WIFEXITED(status) && WEXITSTATUS(status) == 1;
}
#endif

int real_main(int argc, char *argv[])
{
#ifndef _WIN32
	if(argc >= 2 && (strcmp(argv[1], "controltogether-host") == 0 || strcmp(argv[1], "psrpt-host") == 0))
		return RunGameComputerService(argc, argv);
#endif
	// A game computer's PIN over Steam's Game Mode, for controltogether-host (pinoverlay.h)
	if(argc >= 2 && strcmp(argv[1], kPinOverlayArgument) == 0)
		return RunPinOverlay(argc, argv);
#ifndef _WIN32
	// A send on a connection that is gone or that a firewall (LuLu) blocks raises SIGPIPE,
	// which would end the app; ignored, the send just fails with EPIPE and says so
	signal(SIGPIPE, SIG_IGN);
#endif
	qRegisterMetaType<DiscoveryHost>();
	qRegisterMetaType<RegisteredHost>();
	qRegisterMetaType<HostMAC>();
	qRegisterMetaType<ChiakiQuitReason>();
	qRegisterMetaType<ChiakiRegistEventType>();
	qRegisterMetaType<ChiakiLogLevel>();

	// Our own settings, apart from a chiaki-ng on the same computer
	QGuiApplication::setOrganizationName("GamerNova");
	QGuiApplication::setApplicationName("PSRemotePlayTogether");
	ImportChiakiSettings();
	QGuiApplication::setApplicationVersion(PSRPT_VERSION);
	QGuiApplication::setApplicationDisplayName("ControlTogether");
#if defined(Q_OS_MACOS)
	// Use a plain CAMetalLayer for Vulkan windows. Qt's own layer presents in step with each
	// live resize, but our swapchain presents from the render thread, so every resize step
	// stalled and resizing the window became very slow.
	qputenv("QT_MTL_NO_TRANSACTION", "1");
	// The Vulkan loader also reads Homebrew's driver folder, so with Homebrew's molten-vk installed
	// the app loaded a second MoltenVK beside its own and listed every GPU twice. Use only the
	// bundled one. Setting any of these variables yourself keeps your choice.
	const QString moltenvk_icd = QFileInfo(QString::fromLocal8Bit(argv[0])).canonicalPath()
		+ "/../Resources/vulkan/icd.d/MoltenVK_icd.json";
	if(QFileInfo::exists(moltenvk_icd) && !qEnvironmentVariableIsSet("VK_DRIVER_FILES")
		&& !qEnvironmentVariableIsSet("VK_ICD_FILENAMES") && !qEnvironmentVariableIsSet("VK_LOADER_DRIVERS_SELECT")
		&& !qEnvironmentVariableIsSet("VK_LOADER_DRIVERS_DISABLE"))
		qputenv("VK_DRIVER_FILES", QFileInfo(moltenvk_icd).canonicalFilePath().toUtf8());
#endif
#if defined(Q_OS_LINUX)
	if(qEnvironmentVariableIsSet("FLATPAK_ID"))
		QGuiApplication::setDesktopFileName(qEnvironmentVariable("FLATPAK_ID"));
	else
#endif
		// The desktop entry's name (gui/net.gamernova.controltogether.desktop): Wayland finds the icon by it
		QGuiApplication::setDesktopFileName("net.gamernova.controltogether");

	QByteArray web_flags("--disable-gpu");
#if defined(Q_OS_LINUX) && defined(CHIAKI_HAVE_WEBENGINE)
	if(WebNamespacesRefused())
		web_flags += " --disable-namespace-sandbox";
#endif
	qputenv("QTWEBENGINE_CHROMIUM_FLAGS", web_flags);
#if defined(Q_OS_WIN)
	const size_t cSize = strlen(argv[0])+1;
	wchar_t wc[cSize];
	mbstowcs (wc, argv[0], cSize);
	QString import_path = QFileInfo(QString::fromWCharArray(wc)).dir().absolutePath() + "/qml";
	qputenv("QML_IMPORT_PATH", import_path.toUtf8());
	// Microsoft's OpenCL, OpenGL and Vulkan Compatibility Pack adds the Dozen driver (Vulkan on
	// D3D12) beside the GPU's own, and loading it can crash the app even when it isn't used. Where
	// Dozen is the only Vulkan driver, Vulkan then finds no device and chiaki-ng uses OpenGL,
	// which the pack also provides. Setting either variable yourself keeps your choice.
	if(!qEnvironmentVariableIsSet("VK_LOADER_DRIVERS_DISABLE") && !qEnvironmentVariableIsSet("VK_LOADER_DRIVERS_SELECT"))
		qputenv("VK_LOADER_DRIVERS_DISABLE", "*dzn*");
#endif
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
	qputenv("ANV_VIDEO_DECODE", "1");
	qputenv("RADV_PERFTEST", "video_decode");
#endif
#ifdef CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	if (qEnvironmentVariableIsSet("SteamDeck"))
		qputenv("QT_IM_MODULE", "sdinput");
#endif

	ChiakiErrorCode err = chiaki_lib_init();
	if(err != CHIAKI_ERR_SUCCESS)
	{
		fprintf(stderr, "Chiaki lib init failed: %s\n", chiaki_error_string(err));
		return 1;
	}

    SDL_SetHint(SDL_HINT_APP_NAME, "ControlTogether");

	if(SDL_Init(SDL_INIT_AUDIO) < 0)
	{
		fprintf(stderr, "SDL Audio init failed: %s\n", SDL_GetError());
		return 1;
	}

	QGuiApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
#ifdef CHIAKI_HAVE_WEBENGINE
	QtWebEngineQuick::initialize();
#endif
	startupmarks::Clock();
	QApplication app(argc, argv);
	startupmarks::Mark("the app");
	// Guests' mouse and keyboard reach a game on this computer only while none of our windows is in front (Linux)
	PcInput::SetAppInFront([] { return QGuiApplication::applicationState() == Qt::ApplicationActive; });

#ifdef Q_OS_MACOS
	QGuiApplication::setWindowIcon(QIcon(":/icons/chiaking_macos.svg"));
#else
	QGuiApplication::setWindowIcon(QIcon(":/icons/chiaking.svg"));
#endif

	QCommandLineParser parser;
	parser.setOptionsAfterPositionalArgumentsMode(QCommandLineParser::ParseAsPositionalArguments);
	parser.addHelpOption();
	
	QStringList cmds;
	cmds.append("stream");
	cmds.append("list");
	cmds.append("join");
	cmds.append("share");
#ifdef CHIAKI_ENABLE_CLI
	cmds.append(cli_commands.keys());
#endif

	parser.addPositionalArgument("command", cmds.join(", "));
	parser.addPositionalArgument("nickname", "Needed for stream command to get credentials for connecting. "
			"Use 'list' to get the nickname.");
	parser.addPositionalArgument("host", "Address to connect to (when using the stream command).");
	parser.addPositionalArgument("invite", "With the join command (join <invite>): the Play Together invite of the session to join.");
	parser.addPositionalArgument("what", "With the share command (share [what]): host a game on this computer, as set up on "
			"the Host page. What to share: part of a window's title, \"screen\" for the main screen, or nothing for the first game.");

	QCommandLineOption coplay_name_option("name", "Your player name when joining a shared session (join command).", "name");
	parser.addOption(coplay_name_option);

	QCommandLineOption coplay_controller_only_option("controller-only", "Join a shared session without picture and sound (join command).");
	parser.addOption(coplay_controller_only_option);

	QCommandLineOption profile_option("profile", "", "profile", "Configuration profile");
	parser.addOption(profile_option);

	QCommandLineOption stream_exit_option("exit-app-on-stream-exit", "Exit the GUI application when the stream session ends.");
	parser.addOption(stream_exit_option);

	QCommandLineOption regist_key_option("registkey", "", "registkey");
	parser.addOption(regist_key_option);

	QCommandLineOption morning_option("morning", "", "morning");
	parser.addOption(morning_option);

	QCommandLineOption fullscreen_option("fullscreen", "Start window in fullscreen mode [maintains aspect ratio, adds black bars to fill unsused parts of screen if applicable] (only for use with stream command).");
	parser.addOption(fullscreen_option);

	QCommandLineOption dualsense_option("dualsense", "Enable DualSense haptics and adaptive triggers (PS5 and DualSense connected via USB only).");
	parser.addOption(dualsense_option);

	QCommandLineOption zoom_option("zoom", "Start window in fullscreen zoomed in to fit screen [maintains aspect ratio, cutting off edges of image to fill screen] (only for use with stream command)");
	parser.addOption(zoom_option);

	QCommandLineOption stretch_option("stretch", "Start window in fullscreen stretched to fit screen [distorts aspect ratio to fill screen] (only for use with stream command).");
	parser.addOption(stretch_option);

	QCommandLineOption passcode_option("passcode", "Automatically send your PlayStation login passcode (only affects users with a login passcode set on their PlayStation console).", "passcode");
	parser.addOption(passcode_option);

	QCommandLineOption tray_option = autostart::TrayOption();
	parser.addOption(tray_option);

	QCommandLineOption opengl_option("opengl", "Switch the renderer to OpenGL from now on, for systems where Vulkan shows a blank window or crashes (switch back under Settings > Picture > Renderer).");
	parser.addOption(opengl_option);

	parser.process(app);
	QStringList args = parser.positionalArguments();

	Settings settings(parser.isSet(profile_option) ? parser.value(profile_option) : QString());
	bool exit_app_on_stream_exit = parser.isSet(stream_exit_option);
	if(parser.isSet(profile_option))
		settings.SetCurrentProfile(parser.value(profile_option));
	Settings alt_settings(parser.isSet(profile_option) ? "" : settings.GetCurrentProfile());
	startupmarks::Mark("the settings");
	if(!settings.GetCurrentProfile().isEmpty())
		QGuiApplication::setApplicationDisplayName(QString("ControlTogether:%1").arg(settings.GetCurrentProfile()));
	bool use_alt_settings = false;
	if(!parser.isSet(profile_option))
		use_alt_settings = true;

	if(parser.isSet(opengl_option))
	{
		Settings *active_settings = use_alt_settings ? &alt_settings : &settings;
		active_settings->SetRenderBackend(RenderBackend::OpenGL);
		active_settings->SetVulkanStartupPending(false);
		active_settings->Sync();
	}

	if(args.length() == 0)
	{
		Settings *active_settings = use_alt_settings ? &alt_settings : &settings;
		// Starting with the computer points at this program, wherever the installer or an update put it
		autostart::Refresh(active_settings->GetStartInTray());
		TrayStart tray_start = parser.isSet(tray_option) ? TrayStart::Yes : TrayStart::No;
		// After an update the game computer service asked for while the app sat in the tray
		// (QmlBackend::RunUnattendedUpdate): back in the tray, as it was
		if(QSettings().value(QStringLiteral("app_update/restart_in_tray")).toBool())
		{
			QSettings().remove(QStringLiteral("app_update/restart_in_tray"));
			tray_start = TrayStart::Yes;
		}
#ifdef Q_OS_MACOS
		if(tray_start == TrayStart::No && active_settings->GetStartInTray() && autostart::IsOn())
			tray_start = TrayStart::IfAtLogin;
#endif
		return RunMain(app, active_settings, exit_app_on_stream_exit, tray_start);
	}

	if(args[0] == "join")
	{
		if(args.length() < 2)
			parser.showHelp(1);
		Settings *active_settings = use_alt_settings ? &alt_settings : &settings;
		QString name = parser.isSet(coplay_name_option) ? parser.value(coplay_name_option) : active_settings->GetCoPlayName();
		return RunJoin(app, active_settings, exit_app_on_stream_exit, args[1], name, parser.isSet(coplay_controller_only_option));
	}
	if(args[0] == "share")
	{
		Settings *active_settings = use_alt_settings ? &alt_settings : &settings;
		return RunShare(app, active_settings, exit_app_on_stream_exit, args.length() >= 2 ? args.mid(1).join(QLatin1Char(' ')) : QString());
	}
	if(args[0] == "list")
	{
		for(const auto &host : settings.GetRegisteredHosts())
			printf("Host: %s \n", host.GetServerNickname().toLocal8Bit().constData());
		return 0;
	}
	if(args[0] == "stream")
	{
		if(args.length() < 2)
			parser.showHelp(1);

		//QString host = args[sizeof(args) -1]; //the ip is always the last param for stream
		QString host = args[args.size()-1];
		QByteArray morning;
		QByteArray regist_key;
		QString initial_login_passcode;
		ChiakiTarget target = CHIAKI_TARGET_PS4_10;

		if(parser.value(regist_key_option).isEmpty() && parser.value(morning_option).isEmpty())
		{
			if(args.length() < 3)
				parser.showHelp(1);

			bool found = false;
			for(const auto &temphost : settings.GetRegisteredHosts())
			{
				if(temphost.GetServerNickname() == args[1])
				{
					found = true;
					morning = temphost.GetRPKey();
					regist_key = temphost.GetRPRegistKey();
					target = temphost.GetTarget();
					break;
				}
			}
			if(!found)
			{
				printf("No configuration found for '%s'\n", args[1].toLocal8Bit().constData());
				return 1;
			}
		}
		else
		{
			// TODO: explicit option for target
			regist_key = parser.value(regist_key_option).toUtf8();
			if(regist_key.length() > sizeof(ChiakiConnectInfo::regist_key))
			{
				printf("Given regist key is too long (expected size <=%llu, got %" PRIdQSIZETYPE")\n",
					(unsigned long long)sizeof(ChiakiConnectInfo::regist_key),
					regist_key.length());
				return 1;
			}
			regist_key += QByteArray(sizeof(ChiakiConnectInfo::regist_key) - regist_key.length(), 0);
			morning = QByteArray::fromBase64(parser.value(morning_option).toUtf8());
			if(morning.length() != sizeof(ChiakiConnectInfo::morning))
			{
				printf("Given morning has invalid size (expected %llu, got %" PRIdQSIZETYPE")\n",
					(unsigned long long)sizeof(ChiakiConnectInfo::morning),
					morning.length());
				printf("Given morning has invalid size (expected %llu)", (unsigned long long)sizeof(ChiakiConnectInfo::morning));
				return 1;
			}
		}
		if ((parser.isSet(stretch_option) && (parser.isSet(zoom_option) || parser.isSet(fullscreen_option))) || (parser.isSet(zoom_option) && parser.isSet(fullscreen_option)))
		{
			printf("Must choose between fullscreen, zoom or stretch option.");
			return 1;
		}
		if(parser.value(passcode_option).isEmpty())
		{
			//Set to empty if it wasn't given by user.
			initial_login_passcode = QString("");
		}
		else
		{
			initial_login_passcode = parser.value(passcode_option);
			if(initial_login_passcode.length() != 4)
			{
				printf("Login passcode must be 4 digits. You entered %" PRIdQSIZETYPE "digits)\n", initial_login_passcode.length());
				return 1;
			}
		}
		
		StreamSessionConnectInfo connect_info(
				use_alt_settings ? &alt_settings : &settings,
				target,
				std::move(host),
				QString(),
				std::move(regist_key),
				std::move(morning),
				std::move(initial_login_passcode),
				QString(),
				false,
				parser.isSet(fullscreen_option),
				parser.isSet(zoom_option),
				parser.isSet(stretch_option));

		return RunStream(app, connect_info);
	}
#ifdef CHIAKI_ENABLE_CLI
	else if(cli_commands.contains(args[0]))
	{
		ChiakiLog log;
		// TODO: add verbose arg
		chiaki_log_init(&log, CHIAKI_LOG_ALL & ~CHIAKI_LOG_VERBOSE, chiaki_log_cb_print, nullptr);

		const auto &cmd = cli_commands[args[0]];
		int sub_argc = args.count();
		QVector<QByteArray> sub_argv_b(sub_argc);
		QVector<char *> sub_argv(sub_argc);
		for(size_t i=0; i<sub_argc; i++)
		{
			sub_argv_b[i] = args[i].toLocal8Bit();
			sub_argv[i] = sub_argv_b[i].data();
		}
		return cmd.cmd(&log, sub_argc, sub_argv.data());
	}
#endif
	else
	{
		parser.showHelp(1);
	}
}

int RunMain(QGuiApplication &app, Settings *settings, bool exit_app_on_stream_exit, TrayStart tray_start)
{
	// The app sits in the tray already: it opens its window, and this second start ends
	if(TrayIcon::HandOver(tray_start == TrayStart::Yes))
		return 0;
	QmlMainWindow main_window(settings, exit_app_on_stream_exit);
	TrayIcon *tray = qobject_cast<TrayIcon *>(main_window.getBackend()->trayObject());
	auto start_in_tray = [&main_window, settings, tray]() {
		// Nobody sits at the window: no console is connected to by itself
		main_window.cancelAutoConnect();
		tray->StartHidden();
		// Nothing is drawn in the tray, so no Vulkan frame clears the mark of a start that did
		// not get that far (QmlMainWindow). Getting here is far enough; otherwise switching the
		// computer off with the app in the tray would put the next start on OpenGL.
		settings->SetVulkanStartupPending(false);
		settings->Sync();
	};
	if(tray && tray_start == TrayStart::Yes)
		start_in_tray();
#ifdef Q_OS_MACOS
	else if(tray && tray_start == TrayStart::IfAtLogin)
	{
		autostart::WhenLaunched(&main_window, [&main_window, start_in_tray](bool at_login) {
			if(at_login)
				start_in_tray();
			else
				main_window.show();
		});
	}
#endif
	else
		main_window.show();
	return app.exec();
}

int RunJoin(QGuiApplication &app, Settings *settings, bool exit_app_on_stream_exit, const QString &invite, const QString &name, bool controller_only)
{
	QmlMainWindow main_window(settings, exit_app_on_stream_exit);
	// This start is for a friend's session. Without this, a console that is set to be connected
	// to at start and happens to be awake gets a session first, and the join is refused.
	main_window.cancelAutoConnect();
	main_window.show();
	// Only once the window is on screen: a session that starts before that never gets shown
	auto timer = new QTimer(&main_window);
	timer->setInterval(50);
	QObject::connect(timer, &QTimer::timeout, &main_window, [&main_window, timer, invite, name, controller_only]() {
		if(!main_window.isExposed())
			return;
		timer->stop();
		timer->deleteLater();
		main_window.joinCoPlay(invite, name, controller_only);
	});
	timer->start();
	return app.exec();
}

int RunStream(QGuiApplication &app, const StreamSessionConnectInfo &connect_info)
{
	QmlMainWindow main_window(connect_info);
	main_window.show();
	return app.exec();
}
