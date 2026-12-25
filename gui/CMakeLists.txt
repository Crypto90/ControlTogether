
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(APPLE)
	enable_language(OBJCXX)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Concurrent Network Svg Qml Quick Widgets)
if(Qt6_VERSION VERSION_GREATER_EQUAL "6.10.0")
	find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()

find_package(Qt6 COMPONENTS WebEngineQuick)
# Webcams in Play Together. Without it the app still shows the other players' webcams.
find_package(Qt6 COMPONENTS Multimedia)
find_package(Qt6 COMPONENTS DBus)

if(WIN32)
	add_definitions(-DWIN32_LEAN_AND_MEAN)
endif()

set(SOURCE_FILES
	include/exception.h
	src/main.cpp
	include/discoverymanager.h
	src/discoverymanager.cpp
	include/streamsession.h
	src/streamsession.cpp
	src/streamsession_coplay.cpp
	src/streamsession_pc.cpp
	src/streamsession_gc.cpp
	include/gcdecodeprobe.h
	src/gcdecodeprobe.cpp
	include/streamstats.h
	src/streamstats.cpp
	include/globalhotkey.h
	src/globalhotkey.cpp
	include/sessionlog.h
	src/sessionlog.cpp
	include/settings.h
	src/settings.cpp
	include/host.h
	src/host.cpp
	res/resources.qrc
	res/overlay/overlay.qrc
	src/clipjs.qrc
	src/streamchatjs.qrc
	include/streamchat.h
	src/streamchat.cpp
	include/chatvoice.h
	src/chatvoice.cpp
	include/outsideenvironment.h
	include/localhttp.h
	include/overlayserver.h
	src/overlayserver.cpp
	include/streampeople.h
	src/streampeople.cpp
	include/controllermanager.h
	src/controllermanager.cpp
	include/psnaccountid.h
	src/psnaccountid.cpp
	include/psntoken.h
	src/psntoken.cpp
	include/jsonrequester.h
	src/jsonrequester.cpp
	src/qml/qml.qrc
	include/qmlmainwindow.h
	src/qmlmainwindow.cpp
	include/framegen.h
	src/framegen.cpp
	include/qmlbackend.h
	src/qmlbackend.cpp
	include/automation.h
	src/automation.cpp
	include/sessionautomation.h
	src/sessionautomation.cpp
	include/companionhost.h
	src/companionhost.cpp
	include/appcompanion.h
	src/appcompanion.cpp
	include/supporterlinks.h
	src/supporterlinks.cpp
	include/viewerqueuehost.h
	src/viewerqueuehost.cpp
	include/skins.h
	src/skins.cpp
	include/liveskins.h
	include/looksfetch.h
	include/liveemotes.h
	include/liveplateart.h
	include/liveentrances.h
	src/liveskins.cpp
	src/looksfetch.cpp
	src/liveemotes.cpp
	src/liveplateart.cpp
	src/liveentrances.cpp
	include/gamenight.h
	src/gamenight.cpp
	include/clips.h
	src/clips.cpp
	include/clippieces.h
	src/clippieces.cpp
	src/streamsession_clips.cpp
	include/skinprovider.h
	src/skinprovider.cpp
	include/scenepacks.h
	src/scenepacks.cpp
	include/qmlcontroller.h
	src/qmlcontroller.cpp
	include/qmlsettings.h
	src/qmlsettings.cpp
	src/qmlsettings_coplay.cpp
	src/qmlbackend_coplay.cpp
	src/qmlbackend_gc.cpp
	src/qmlbackend_display.cpp
	src/qmlbackend_update.cpp
	include/presetsettings.h
	src/presetsettings.cpp
	include/audiodevices.h
	src/audiodevices.cpp
	include/voicechat.h
	src/voicechat.cpp
	include/roommusic.h
	src/roommusic.cpp
	include/pressrules.h
	include/presssounds.h
	src/presssounds.cpp
	include/roommusicfiles.h
	src/roommusicfiles.cpp
	include/safeimage.h
	include/camdecoder.h
	src/camdecoder.cpp
	include/devicecheck.h
	src/devicecheck.cpp
	include/gamecomputersetup.h
	src/gamecomputersetup.cpp
	include/appupdate.h
	src/appupdate.cpp
	include/appupdater.h
	src/appupdater.cpp
	include/keymousepad.h
	src/keymousepad.cpp
	include/keymouse.h
	src/keymouse.cpp
	include/introsound.h
	src/introsound.cpp
	include/h264encoder.h
	src/h264encoder.cpp
	src/clipart.cpp
	include/clipcanvas.h
	src/clipcanvas.cpp
	include/cliprender.h
	src/cliprender.cpp
	include/livestream.h
	src/livestream.cpp
	include/livepreview.h
	src/livepreview.cpp
	include/uprightpicture.h
	src/uprightpicture.cpp
	include/smallerpicture.h
	src/smallerpicture.cpp
	src/qmlmainwindow_smaller.cpp
	src/streamsession_picture.cpp
	include/livecontroller.h
	src/livecontroller.cpp
	include/keystore.h
	src/keystore.cpp
	include/friends.h
	include/friendgift.h
	src/friends.cpp
	src/friendgift.cpp
	include/padfield.h
	src/padfield.cpp
	include/tray.h
	src/tray.cpp
	include/autostart.h
	src/autostart.cpp
	include/chattext.h
	src/chattext.cpp
	include/livescenes.h
	src/livescenes.cpp
	include/weeklylook.h
	src/weeklylook.cpp
	include/releaseday.h
	include/websocketclient.h
	src/websocketclient.cpp
	include/twitch.h
	src/twitch.cpp
	include/livealerts.h
	src/livealerts.cpp
	include/websources.h
	src/websources.cpp
	include/pagesounds.h
	src/pagesounds.cpp
	include/twitchelements.h
	include/vieweractions.h
	src/twitchelements.cpp
	src/vieweractions.cpp
	include/sounddecoder.h
	src/sounddecoder.cpp
	include/scenemusic.h
	src/scenemusic.cpp
	${CMAKE_SOURCE_DIR}/third-party/qrcodegen/qrcodegen.cpp
	include/coplaycamera.h
	src/coplaycamera.cpp
	include/coplayaddress.h
	include/coplaymeet.h
	include/coplayrooms.h
	include/coplayrecent.h
	include/coplaylinkpreview.h
	src/coplaylinkpreview.cpp
	src/streamsession_chat.cpp
	src/streamsession_emotes.cpp
	src/coplayaddress.cpp
	src/coplaymeet.cpp
	src/coplayrooms.cpp
	src/coplayrecent.cpp
	include/coplayupnp.h
	src/coplayupnp.cpp
	include/qmlsvgprovider.h
	src/qmlsvgprovider.cpp
	include/systemdinhibit.h
	src/systemdinhibit.cpp
	include/pinoverlay.h
	src/pinoverlay.cpp
	src/pcdevice.cpp
	)
set(RESOURCE_FILES "")

if(APPLE)
	list(APPEND RESOURCE_FILES "chiaking.icns")
elseif(WIN32)
	configure_file(
		${CMAKE_CURRENT_SOURCE_DIR}/chiaking.rc.in
		${CMAKE_CURRENT_SOURCE_DIR}/chiaking.rc
		@ONLY)
	list(APPEND RESOURCE_FILES "chiaking.rc")
endif()

if(CHIAKI_ENABLE_STEAMDECK_NATIVE AND LINUX)
	list(APPEND SOURCE_FILES
		include/sdinputcontext.h
		src/sdinputcontext.cpp
	)
endif()

if(APPLE)
	list(APPEND SOURCE_FILES
		include/macMicPermission.h
		src/macMicPermission.m
		include/macWakeSleep.h
		src/macWakeSleep.cpp
		include/macpermissions.h
		src/macpermissions.mm
		include/macmouse.h
		src/macmouse.mm
	)
	set_source_files_properties(src/macpermissions.mm src/macmouse.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
else()
	list(APPEND SOURCE_FILES include/macpermissions.h src/macpermissions.cpp)
endif()

if(APPLE)
elseif(WIN32)
	list(APPEND SOURCE_FILES
		include/windowsWakeSleep.h
		src/windowsWakeSleep.cpp
	)
endif()

add_executable(chiaki WIN32
		${RESOURCE_FILES}
		${SOURCE_FILES}
)
target_include_directories(chiaki PRIVATE include)
# The app's id at Twitch (a public client: no secret). Registered by the project on dev.twitch.tv;
# without one, logging in to Twitch is off. Builds of your own can set theirs.
# The project's app at Twitch (a public client: the id is not a secret, every copy carries it).
# Forks may register their own at dev.twitch.tv and set it here or with -DPSRPT_TWITCH_CLIENT_ID=...
set(PSRPT_TWITCH_CLIENT_ID "r6c2otmrwul0sevqxk9nb9fzmnlkwk" CACHE STRING "Client id of the app at Twitch (dev.twitch.tv), for logging in")
target_compile_definitions(chiaki PRIVATE PSRPT_TWITCH_CLIENT_ID="${PSRPT_TWITCH_CLIENT_ID}")
# The project's relay for supporters (docs/relay-operator.md): where it is, and its identity, the
# public half of its key pair, which "controltogether-relay link" prints at the end of its link. The Host page
# offers it only with both; forks leave the address empty, or set their own.
set(PSRPT_RELAY_ADDRESS "relay.gamernova.net:9410" CACHE STRING "host:port of the project's relay for supporters; empty: not offered")
set(PSRPT_RELAY_IDENTITY "FoLgF8nv4XGv1fZpf1NjW_EbN1ERLuo9bD20F1NO3D0" CACHE STRING "The identity of the project's relay (the last part of its link); empty: not offered")
target_compile_definitions(chiaki PRIVATE PSRPT_RELAY_ADDRESS="${PSRPT_RELAY_ADDRESS}" PSRPT_RELAY_IDENTITY="${PSRPT_RELAY_IDENTITY}")
# Nayuki's QR code generator (MIT): the code to the room on the Play with us scene
target_include_directories(chiaki PRIVATE ${CMAKE_SOURCE_DIR}/third-party/qrcodegen)

add_library(placebo-libav-impl src/libav_impl.c)
target_link_libraries(placebo-libav-impl PkgConfig::LIBPLACEBO FFMPEG::avcodec FFMPEG::avutil FFMPEG::avformat)
target_link_libraries(chiaki PkgConfig::LIBPLACEBO placebo-libav-impl)

target_link_libraries(chiaki chiaki-lib)
target_link_libraries(chiaki coplay)
# Opening the ports on the router while sharing (coplayupnp.h) uses miniupnpc, which chiaki-lib
# links already; the headers of one built here (CHIAKI_LIB_MINIUPNPC_EXTERNAL_PROJECT) are only its own
if(CHIAKI_LIB_MINIUPNPC_EXTERNAL_PROJECT)
	target_include_directories(chiaki PRIVATE "${MINIUPNPC_PREFIX_INCLUDE_DIR}")
endif()

# This computer as the game source (docs/pc-source.md): capture, encoding and the virtual
# controllers, in a library of their own that the app and controltogether-host share (a game
# computer, docs/game-computer.md). Capture devices (pcdevice.cpp) need Qt Multimedia: each
# program builds that file itself, controltogether-host without them.
find_package(Opus REQUIRED)
add_library(psrpt-pc STATIC
	include/pcsource.h
	include/pcsource_p.h
	src/pcsource.cpp
	include/pcscale.h
	src/pcscale.cpp
	include/pccursor.h
	src/pccursor.cpp
	include/virtualpads.h
	src/virtualpads.cpp
	include/keymap.h
	src/keymap.cpp
	include/pcinput.h
	src/pcinput.cpp
	include/shareframe.h
	src/shareframe.cpp
)
target_include_directories(psrpt-pc PUBLIC include ${Opus_INCLUDE_DIRS})
target_link_libraries(psrpt-pc PUBLIC coplay Qt::Core FFMPEG::avcodec FFMPEG::avutil ${Opus_LIBRARIES})
if(WIN32)
	# A window or a screen through FFmpeg's capture filters (Windows Graphics Capture)
	find_package(FFMPEG COMPONENTS avfilter)
	if(TARGET FFMPEG::avfilter)
		target_link_libraries(psrpt-pc PUBLIC FFMPEG::avfilter)
		target_compile_definitions(psrpt-pc PRIVATE PSRPT_PC_CAPTURE_FILTERS=1)
		message(STATUS "Sharing a game on this computer: capture through FFmpeg ${FFMPEG_VERSION}")
	else()
		message(WARNING "FFmpeg has no libavfilter: sharing a game on this computer is off")
	endif()
	# Windows, the program's name and its sound
	# (shell32: the controller driver's setup, run with administrator rights)
	target_link_libraries(psrpt-pc PUBLIC dwmapi ole32 version shell32)
	# The players' controllers as Xbox 360 controllers of the ViGEmBus driver: ViGEmClient
	# (MIT), the library that talks to it, at a fixed commit (the project is archived)
	include(FetchContent)
	FetchContent_Declare(vigemclient
		URL https://github.com/nefarius/ViGEmClient/archive/b66d02d57e32cc8595369c53418b843e958649b4.tar.gz
		URL_HASH SHA256=c2bc824cc96ed18cf0620b734ae552474f107e7e680485e5c0cb63e675d9f72a)
	FetchContent_GetProperties(vigemclient)
	if(NOT vigemclient_POPULATED)
		# Only its sources: its own CMakeLists.txt builds a resource file and installs
		FetchContent_Populate(vigemclient)
	endif()
	add_library(vigemclient STATIC ${vigemclient_SOURCE_DIR}/src/ViGEmClient.cpp)
	target_include_directories(vigemclient PUBLIC ${vigemclient_SOURCE_DIR}/include PRIVATE ${vigemclient_SOURCE_DIR}/src)
	# It names Windows' headers as the Windows SDK spells them; mingw-w64's are lower case,
	# which only matters on a case-sensitive file system (cross-compiling on Linux)
	if(NOT CMAKE_HOST_WIN32)
		target_include_directories(vigemclient PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/vigem-compat)
	endif()
	target_compile_definitions(vigemclient PRIVATE WIN32_LEAN_AND_MEAN)
	set_target_properties(vigemclient PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
	if(NOT MSVC)
		target_compile_options(vigemclient PRIVATE -Wno-pragma-pack)
	endif()
	target_link_libraries(vigemclient PUBLIC setupapi)
	target_link_libraries(psrpt-pc PUBLIC vigemclient)
	target_compile_definitions(psrpt-pc PRIVATE PSRPT_VIGEM=1)
	# The charge of Xbox controllers over Bluetooth, which XInput does not give
	target_sources(chiaki PRIVATE src/padbattery_win.cpp)
	target_link_libraries(chiaki cfgmgr32)
elseif(APPLE)
	# A window or a screen and its sound through ScreenCaptureKit (macOS 13 and later)
	target_sources(psrpt-pc PRIVATE src/pcsource_mac.mm)
	target_sources(psrpt-pc PRIVATE src/pcinput_mac.mm)
	set_source_files_properties(src/pcsource_mac.mm src/pcinput_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
	target_link_libraries(psrpt-pc PUBLIC "-framework ScreenCaptureKit" "-framework CoreMedia" "-framework CoreVideo"
		"-framework CoreGraphics" "-framework AppKit" "-framework ApplicationServices" "-framework VideoToolbox")
	target_compile_definitions(psrpt-pc PRIVATE PSRPT_PC_SCREENCAPTUREKIT=1)
	message(STATUS "Sharing a game on this computer: ScreenCaptureKit")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	# The system's screen sharing (xdg-desktop-portal over D-Bus) and PipeWire, which is opened
	# when needed (only its headers here); the pictures are scaled by pcscale.cpp
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(PIPEWIRE libpipewire-0.3)
	if(PIPEWIRE_FOUND AND Qt6DBus_FOUND)
		target_sources(psrpt-pc PRIVATE src/pcsource_linux.cpp include/pckwin.h src/pckwin.cpp include/pcmutter.h src/pcmutter.cpp)
		target_include_directories(psrpt-pc PRIVATE ${PIPEWIRE_INCLUDE_DIRS})
		target_link_libraries(psrpt-pc PUBLIC Qt::DBus ${CMAKE_DL_LIBS})
		# Public: controltogether-host asks whether Steam's Game Mode runs (PcLinux::GamescopeRunning())
		target_compile_definitions(psrpt-pc PUBLIC PSRPT_PC_PIPEWIRE=1)
		message(STATUS "Sharing a game on this computer: PipeWire ${PIPEWIRE_VERSION} headers")
		# KDE Plasma's own screen sharing, without a question on the screen (include/pckwin.h): a small
		# program of its own with nothing but libwayland-client, next to the app and controltogether-host
		pkg_check_modules(WAYLAND_CLIENT wayland-client)
		find_program(WAYLAND_SCANNER wayland-scanner)
		if(WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER)
			set(capture_generated "${CMAKE_CURRENT_BINARY_DIR}/capture")
			file(MAKE_DIRECTORY "${capture_generated}")
			set(capture_sources capture/controltogether-capture.c)
			foreach(protocol zkde-screencast-unstable-v1 plasma-window-management kde-output-order-v1)
				set(xml "${CMAKE_CURRENT_SOURCE_DIR}/capture/${protocol}.xml")
				add_custom_command(
					OUTPUT "${capture_generated}/${protocol}-client-protocol.h" "${capture_generated}/${protocol}-protocol.c"
					COMMAND ${WAYLAND_SCANNER} client-header "${xml}" "${capture_generated}/${protocol}-client-protocol.h"
					COMMAND ${WAYLAND_SCANNER} private-code "${xml}" "${capture_generated}/${protocol}-protocol.c"
					DEPENDS "${xml}" VERBATIM)
				list(APPEND capture_sources "${capture_generated}/${protocol}-client-protocol.h" "${capture_generated}/${protocol}-protocol.c")
			endforeach()
			add_executable(controltogether-capture ${capture_sources})
			target_include_directories(controltogether-capture PRIVATE "${capture_generated}" ${WAYLAND_CLIENT_INCLUDE_DIRS})
			target_link_libraries(controltogether-capture ${WAYLAND_CLIENT_LIBRARIES})
			install(TARGETS controltogether-capture RUNTIME DESTINATION bin)
			# Built with whatever builds the programs that run it
			add_dependencies(psrpt-pc controltogether-capture)
			message(STATUS "KDE's own screen sharing: controltogether-capture (wayland-client ${WAYLAND_CLIENT_VERSION})")
		else()
			message(WARNING "No wayland-client headers or wayland-scanner (libwayland-dev): KDE Plasma's desktop asks on its screen what to share")
		endif()
	else()
		message(WARNING "No PipeWire headers (libpipewire-0.3-dev) or Qt D-Bus: sharing a game on this computer is off")
	endif()
endif()
target_link_libraries(chiaki psrpt-pc)

# A game computer (docs/game-computer.md): controltogether-host, the service that lets a paired
# app play on this computer as on a console. No window of its own: on Windows a program without a
# console (it borrows the one it is started from, for its commands). Its file keeps the name
# psrpt-host of before 0.9.0: apps of 0.8.x stop and start psrpt-host.exe when they update
# themselves on Windows, the Windows Run entry and the Mac's LaunchAgent of game computers of
# then name it, and the app looks for it next to its program (gamecomputersetup.cpp, main.cpp)
add_executable(psrpt-host WIN32
	host/main.cpp
	host/hostservice.h
	host/hostservice.cpp
	host/hoststore.h
	host/hoststore.cpp
	host/hostsystem.h
	host/hostsystem.cpp
	host/hostwake.h
	host/hostwake.cpp
	host/hostupdate.h
	host/hostupdate.cpp
	host/hostdisplay.h
	host/hostdisplay.cpp
	include/appupdate.h
	src/appupdate.cpp
	src/pcdevice.cpp
)
target_include_directories(psrpt-host PRIVATE host)
# Qt Network: its own download on Linux and SteamOS updates itself (host/hostupdate.h)
target_link_libraries(psrpt-host psrpt-pc Qt::Core Qt::Network)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND Qt6DBus_FOUND)
	# The PIN as a notification on the desktop (org.freedesktop.Notifications), and the app's
	# logind inhibitor that keeps the computer awake while an app plays
	target_sources(psrpt-host PRIVATE include/systemdinhibit.h src/systemdinhibit.cpp)
	target_link_libraries(psrpt-host Qt::DBus)
	target_compile_definitions(psrpt-host PRIVATE PSRPT_HOST_DBUS=1 CHIAKI_HAVE_DBUS)
endif()
if(APPLE)
	# Next to the app in its bundle (Contents/MacOS), with the bundle's frameworks
	set_target_properties(psrpt-host PROPERTIES INSTALL_RPATH "@executable_path/../Frameworks")
	# Staying awake while an app plays
	target_link_libraries(psrpt-host "-framework IOKit" "-framework CoreFoundation")
elseif(WIN32)
	# powrprof: sleep when a paired app asks (SetSuspendState); shell32: Steam's addresses
	target_link_libraries(psrpt-host advapi32 user32 powrprof shell32)
endif()
install(TARGETS psrpt-host RUNTIME DESTINATION bin)

# The PIN over Steam's Game Mode for controltogether-host's own AppImage, which has no app to draw
# it (pinoverlay.h): the app's own code, with its icon and font, and nothing else of the app.
# scripts/build-host-appimage.sh puts it next to psrpt-host; the app's packages leave it out.
if(NOT WIN32)
	add_executable(psrpt-pin-overlay host/pinoverlay_main.cpp include/pinoverlay.h src/pinoverlay.cpp host/pinoverlay.qrc)
	target_include_directories(psrpt-pin-overlay PRIVATE include)
	target_link_libraries(psrpt-pin-overlay Qt::Gui Qt::Svg ${CMAKE_DL_LIBS})
endif()

if(CHIAKI_ENABLE_CLI)
	add_definitions(-DCHIAKI_ENABLE_CLI)
	target_link_libraries(chiaki chiaki-cli-lib)
endif()

target_link_libraries(chiaki Qt::Core Qt::Gui Qt::GuiPrivate Qt::Concurrent Qt::Network Qt::Svg Qt::Qml Qt::Quick Qt::Widgets)
if (${Qt6DBus_FOUND} AND NOT WIN32)
	target_link_libraries(chiaki Qt::DBus)
if (NOT APPLE)
	target_compile_definitions(chiaki PRIVATE CHIAKI_HAVE_DBUS)
endif()
endif()
if (${Qt6Multimedia_FOUND})
	target_link_libraries(chiaki Qt::Multimedia)
	target_compile_definitions(chiaki PRIVATE CHIAKI_GUI_ENABLE_CAMERA=1 CHIAKI_HAVE_MULTIMEDIA=1)
	message(STATUS "Play Together webcam capture enabled")
else()
	message(STATUS "Play Together webcam capture disabled (Qt Multimedia not found)")
endif()
# The players' voice chat encodes and decodes Opus itself
find_package(Opus REQUIRED)
target_include_directories(chiaki PRIVATE ${Opus_INCLUDE_DIRS})
target_link_libraries(chiaki ${Opus_LIBRARIES})
if (${Qt6WebEngineQuick_FOUND})
	target_link_libraries(chiaki Qt::WebEngineQuick)
	target_compile_definitions(chiaki PRIVATE CHIAKI_HAVE_WEBENGINE)
elseif(WIN32)
	# Browser sources on Windows: Microsoft Edge WebView2, which Windows has. WebView2Loader.dll goes next to the app
	# (scripts/ci/deploy-windows.py) and is loaded when the first page is, not linked
	find_path(WEBVIEW2_INCLUDE_DIR WebView2.h)
	if(WEBVIEW2_INCLUDE_DIR)
		target_sources(chiaki PRIVATE include/webpageview.h src/webpageview_win.cpp)
		target_include_directories(chiaki PRIVATE src/webview2-compat)
		target_link_libraries(chiaki d3d11 dxguid uuid runtimeobject)
		target_compile_definitions(chiaki PRIVATE CHIAKI_HAVE_WEBVIEW2)
	else()
		message(WARNING "WebView2.h not found: no web pages in the stream (browser sources)")
	endif()
endif()
target_link_libraries(chiaki SDL2::SDL2)
if(CHIAKI_ENABLE_SPEEX)
  target_link_libraries(chiaki PkgConfig::SpeexDSP)
  target_compile_definitions(chiaki PRIVATE CHIAKI_GUI_ENABLE_SPEEX)
endif()
if(CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER)
	target_compile_definitions(chiaki PRIVATE CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER)
endif()
if(CHIAKI_ENABLE_SETSU)
	target_link_libraries(chiaki setsu)
	target_compile_definitions(chiaki PRIVATE CHIAKI_GUI_ENABLE_SETSU)
endif()
if(CHIAKI_ENABLE_STEAMDECK_NATIVE)
	target_link_libraries(chiaki sdeck)
	target_compile_definitions(chiaki PRIVATE QT_STATICPLUGIN CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE)
endif()
if(CHIAKI_ENABLE_STEAM_SHORTCUT)
	target_link_libraries(chiaki cpp-steam-tools)
	target_compile_definitions(chiaki PRIVATE CHIAKI_GUI_ENABLE_STEAM_SHORTCUT)
endif()
if(NOT CHIAKI_ENABLE_FFMPEG_DECODER)
	message(FATAL_ERROR "Chiaki GUI requires CHIAKI_ENABLE_FFMPEG_DECODER=ON")
endif()
if(APPLE)
	# Security: the stream key in the keychain (keystore.cpp)
	# Carbon: the statistics' key while a game on this computer is in front (globalhotkey.cpp)
	target_link_libraries(chiaki "-framework AVFoundation" "-framework IOKit" "-framework Security" "-framework CoreFoundation"
		"-framework Carbon")
elseif(WIN32)
	# advapi32: the stream key in the Credential Manager (keystore.cpp)
	target_link_libraries(chiaki advapi32)
else()
	# libsecret is opened when needed (keystore.cpp)
	target_link_libraries(chiaki ${CMAKE_DL_LIBS})
endif()
# Starting with the computer on a Mac: the login item (ServiceManagement, macOS 13 and later),
# how the app was opened, and its Dock icon while it sits in the menu bar (autostart_mac.mm)
if(APPLE)
	target_sources(chiaki PRIVATE src/autostart_mac.mm)
	set_source_files_properties(src/autostart_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
	target_link_libraries(chiaki "-framework ServiceManagement")
endif()

# Friends end to end: clients of the app against a friends server (test/friends-client.sh
# starts one with php -S; ctest runs that and skips it without PHP). The password store is the test's own
if(COPLAY_ENABLE_TESTS)
	add_executable(friends-client-test "${CMAKE_SOURCE_DIR}/test/friends-client.cpp" include/friends.h src/friends.cpp include/padfield.h src/padfield.cpp include/friendgift.h src/friendgift.cpp
		include/chattext.h src/chattext.cpp include/coplaylinkpreview.h src/coplaylinkpreview.cpp)
	target_include_directories(friends-client-test PRIVATE include)
	target_compile_definitions(friends-client-test PRIVATE GIFT_VECTORS="${CMAKE_SOURCE_DIR}/test/web/gift-vectors.json")
	target_link_libraries(friends-client-test coplay Qt::Core Qt::Gui Qt::Network)
	if(APPLE)
		target_link_libraries(friends-client-test "-framework Security" "-framework CoreFoundation")
	elseif(WIN32)
		target_link_libraries(friends-client-test advapi32)
	else()
		target_link_libraries(friends-client-test ${CMAKE_DL_LIBS})
	endif()
	# The local automation interface over real sockets, with a stand-in session (test/automation.cpp)
	add_executable(automation-test "${CMAKE_SOURCE_DIR}/test/automation.cpp" include/automation.h src/automation.cpp)
	target_include_directories(automation-test PRIVATE include)
	target_link_libraries(automation-test Qt::Core Qt::Network)
	# The players as a stream may show them, and who the last scene names (test/streampeople.cpp)
	add_executable(streampeople-test "${CMAKE_SOURCE_DIR}/test/streampeople.cpp" include/streampeople.h src/streampeople.cpp)
	target_include_directories(streampeople-test PRIVATE include)
	target_link_libraries(streampeople-test Qt::Core)
	# The OBS overlay's server over real sockets, with stand-ins for the session and the rest (test/overlayserver.cpp)
	add_executable(overlayserver-test "${CMAKE_SOURCE_DIR}/test/overlayserver.cpp" "${CMAKE_SOURCE_DIR}/test/overlay/streamsession.h"
		include/overlayserver.h src/overlayserver.cpp include/skins.h src/skins.cpp res/overlay/overlay.qrc
		"${CMAKE_SOURCE_DIR}/test/overlaypages.qrc")
	target_include_directories(overlayserver-test BEFORE PRIVATE "${CMAKE_SOURCE_DIR}/test/overlay" include)
	target_link_libraries(overlayserver-test coplay Qt::Core Qt::Gui Qt::Network Qt::Svg)
	set_target_properties(overlayserver-test PROPERTIES AUTOMOC ON AUTORCC ON)
	# The Twitch login and its events against a stand-in for Twitch in the same process (test/twitch.cpp)
	add_executable(twitch-test "${CMAKE_SOURCE_DIR}/test/twitch.cpp" "${CMAKE_SOURCE_DIR}/test/twitch/settings.h"
		include/twitch.h src/twitch.cpp include/websocketclient.h src/websocketclient.cpp)
	target_include_directories(twitch-test BEFORE PRIVATE "${CMAKE_SOURCE_DIR}/test/twitch" include)
	target_link_libraries(twitch-test Qt::Core Qt::Gui Qt::Network)
	set_target_properties(twitch-test PROPERTIES AUTOMOC ON)
	# Keys from the system while another program is in front (test/globalhotkey.cpp)
	add_executable(globalhotkey-test "${CMAKE_SOURCE_DIR}/test/globalhotkey.cpp" include/globalhotkey.h src/globalhotkey.cpp)
	target_include_directories(globalhotkey-test PRIVATE include)
	target_link_libraries(globalhotkey-test Qt::Core Qt::Gui)
	if(APPLE)
		target_link_libraries(globalhotkey-test "-framework Carbon")
	endif()
	# What a game computer's service keeps: its PIN, its paired apps (test/hoststore.cpp)
	# The PC source sends at most its frame rate, whatever the capture delivers (issue #4)
	add_executable(pcsource-rate-test "${CMAKE_SOURCE_DIR}/test/pcsource-rate.cpp" src/pcdevice.cpp)
	target_link_libraries(pcsource-rate-test psrpt-pc)
	# A game computer's encoder takes another bit rate while it runs, at up to 120 fps (test/pcsource-retarget.cpp);
	# it needs an encoder that makes that many: run build/gui/pcsource-retarget-test
	add_executable(pcsource-retarget-test "${CMAKE_SOURCE_DIR}/test/pcsource-retarget.cpp" src/pcdevice.cpp)
	target_link_libraries(pcsource-retarget-test psrpt-pc)
	# A game computer's picture in H.264, HEVC and AV1, and in HDR10, decoded again (test/pcsource-codec.cpp);
	# those this computer has an encoder for
	add_executable(pcsource-codec-test "${CMAKE_SOURCE_DIR}/test/pcsource-codec.cpp" src/pcdevice.cpp)
	target_link_libraries(pcsource-codec-test psrpt-pc)
	# The room's music: one program's sound alone, as the host shares it (test/program-sound.cpp);
	# it needs a program that plays: run build/gui/program-sound-test
	add_executable(program-sound-test "${CMAKE_SOURCE_DIR}/test/program-sound.cpp" src/pcdevice.cpp)
	target_link_libraries(program-sound-test psrpt-pc)
	# The voice chat's devices and the game sound open and close on a thread of their own, and the
	# voice chat can go while they open (test/voicechat-devices.cpp), on SDL's dummy sound driver.
	# -DPSRPT_TEST_ASAN=ON builds it with ASan.
	add_executable(voicechat-devices-test "${CMAKE_SOURCE_DIR}/test/voicechat-devices.cpp"
		include/audiodevices.h src/audiodevices.cpp include/voicechat.h src/voicechat.cpp include/clippieces.h src/clippieces.cpp)
	target_include_directories(voicechat-devices-test PRIVATE include ${Opus_INCLUDE_DIRS})
	target_link_libraries(voicechat-devices-test coplay Qt::Core SDL2::SDL2 chiaki-lib ${Opus_LIBRARIES})
	option(PSRPT_TEST_ASAN "Build voicechat-devices-test with AddressSanitizer" OFF)
	if(PSRPT_TEST_ASAN)
		target_compile_options(voicechat-devices-test PRIVATE -fsanitize=address -fno-omit-frame-pointer)
		target_link_options(voicechat-devices-test PRIVATE -fsanitize=address)
	endif()
	add_executable(hoststore-test "${CMAKE_SOURCE_DIR}/test/hoststore.cpp" host/hoststore.h host/hoststore.cpp)
	target_include_directories(hoststore-test PRIVATE host)
	target_link_libraries(hoststore-test coplay Qt::Core)
	# Show a PIN in Settings › Game computer, with controltogether-host itself (test/gamecomputersetup.cpp)
	add_executable(gamecomputersetup-test "${CMAKE_SOURCE_DIR}/test/gamecomputersetup.cpp" include/gamecomputersetup.h src/gamecomputersetup.cpp
		host/hoststore.h host/hoststore.cpp)
	target_include_directories(gamecomputersetup-test PRIVATE include host)
	target_link_libraries(gamecomputersetup-test coplay Qt::Core Qt::Gui)
	add_dependencies(gamecomputersetup-test psrpt-host)
	# What Windows and macOS say about waking a game computer from afar, read from their commands (test/hostwake.cpp)
	add_executable(hostwake-test "${CMAKE_SOURCE_DIR}/test/hostwake.cpp" host/hostwake.h host/hostwake.cpp)
	target_include_directories(hostwake-test PRIVATE host)
	target_link_libraries(hostwake-test Qt::Core)
	# What KDE Plasma's own screen sharing lists, read from controltogether-capture's lines, and the
	# desktop file that lets KWin trust it (test/pckwin.cpp); every system builds the reading part
	add_executable(pckwin-test "${CMAKE_SOURCE_DIR}/test/pckwin.cpp" include/pckwin.h src/pckwin.cpp)
	target_include_directories(pckwin-test PRIVATE include)
	target_link_libraries(pckwin-test Qt::Core)
	# Control the game computer on or off by the game computer's mode, and the choice kept for each
	# mode (test/gcdesktop.cpp)
	add_executable(gcdesktop-test "${CMAKE_SOURCE_DIR}/test/gcdesktop.cpp" include/gcdesktop.h)
	target_include_directories(gcdesktop-test PRIVATE include)
	target_link_libraries(gcdesktop-test coplay Qt::Core)
	# The lists QML reads element by element, built once while they cannot have changed (test/listcache.cpp,
	# gui/include/listcache.h): the start page froze without it in 1.3.0 to 1.3.4
	add_executable(listcache-test "${CMAKE_SOURCE_DIR}/test/listcache.cpp" include/listcache.h)
	target_include_directories(listcache-test PRIVATE include)
	target_link_libraries(listcache-test Qt::Core)
	# The looks server's requests a few at a time, the turned-away ones asked again (test/looksfetch.cpp,
	# gui/include/looksfetch.h): a new installation's eighty at once were turned away in 1.3.0 to 1.3.6
	add_executable(looksfetch-test "${CMAKE_SOURCE_DIR}/test/looksfetch.cpp" include/looksfetch.h src/looksfetch.cpp)
	target_include_directories(looksfetch-test PRIVATE include)
	target_link_libraries(looksfetch-test Qt::Core Qt::Network)
	# The mouse pointer drawn into a shared picture: its tip, the edges, the byte orders (test/pccursor.cpp)
	add_executable(pccursor-test "${CMAKE_SOURCE_DIR}/test/pccursor.cpp" include/pccursor.h src/pccursor.cpp)
	target_include_directories(pccursor-test PRIVATE include)
	target_link_libraries(pccursor-test FFMPEG::avutil)
	# Whether HEVC and AV1 decode on this computer's graphics card: the key frames it tries (test/gcdecodeprobe.cpp)
	add_executable(gcdecodeprobe-test "${CMAKE_SOURCE_DIR}/test/gcdecodeprobe.cpp" include/gcdecodeprobe.h src/gcdecodeprobe.cpp)
	target_include_directories(gcdecodeprobe-test PRIVATE include)
	target_link_libraries(gcdecodeprobe-test FFMPEG::avcodec FFMPEG::avutil)
	# The stream statistics' compact line and levels (test/streamstats.cpp)
	add_executable(streamstats-test "${CMAKE_SOURCE_DIR}/test/streamstats.cpp" include/streamstats.h src/streamstats.cpp)
	target_include_directories(streamstats-test PRIVATE include)
	target_link_libraries(streamstats-test Qt::Core)
	# A game computer's screen matched to the picture: the mode chosen, Linux's tools read, putting back
	# (test/hostdisplay.cpp); nothing changes a screen. Run build/gui/hostdisplay-test
	add_executable(hostdisplay-test "${CMAKE_SOURCE_DIR}/test/hostdisplay.cpp" host/hostdisplay.h host/hostdisplay.cpp src/pcdevice.cpp)
	target_include_directories(hostdisplay-test PRIVATE host)
	target_link_libraries(hostdisplay-test psrpt-pc Qt::Core)
	# Look packs for the stream scenes and the look of the week (test/scenepacks.cpp)
	add_executable(scenepacks-test "${CMAKE_SOURCE_DIR}/test/scenepacks.cpp" include/scenepacks.h src/scenepacks.cpp
		include/weeklylook.h src/weeklylook.cpp)
	target_include_directories(scenepacks-test PRIVATE include)
	# coplay: supporter keys of the test's own, for the looks of a membership
	target_link_libraries(scenepacks-test coplay Qt::Core Qt::Gui)
	# Supporters' room links: the address the app writes, the names and spellings it takes (test/supporterlinks.cpp);
	# chiaki-lib's headers only, which settings.h includes
	add_executable(supporterlinks-test "${CMAKE_SOURCE_DIR}/test/supporterlinks.cpp" include/supporterlinks.h src/supporterlinks.cpp)
	target_include_directories(supporterlinks-test PRIVATE include $<TARGET_PROPERTY:chiaki-lib,INTERFACE_INCLUDE_DIRECTORIES>)
	target_link_libraries(supporterlinks-test coplay Qt::Core Qt::Network)
	# Pictures from other people (test/safeimage.cpp): what is read of them, and the picture of a link preview
	add_executable(safeimage-test "${CMAKE_SOURCE_DIR}/test/safeimage.cpp" include/safeimage.h include/coplaylinkpreview.h src/coplaylinkpreview.cpp)
	target_include_directories(safeimage-test PRIVATE include)
	target_link_libraries(safeimage-test coplay Qt::Core Qt::Gui Qt::Network)
	# The players' webcam pictures (test/camdecoder.cpp): decoded beside the interface's thread, the newest one wins
	add_executable(camdecoder-test "${CMAKE_SOURCE_DIR}/test/camdecoder.cpp" include/camdecoder.h src/camdecoder.cpp include/safeimage.h)
	target_include_directories(camdecoder-test PRIVATE include)
	target_link_libraries(camdecoder-test coplay Qt::Core Qt::Gui)
	# The room's music player (test/roommusicfiles.cpp): a folder, its tags and cover, playing, the next track, shuffle
	add_executable(musicfiles-test "${CMAKE_SOURCE_DIR}/test/roommusicfiles.cpp" include/roommusicfiles.h src/roommusicfiles.cpp
		include/sounddecoder.h src/sounddecoder.cpp)
	target_include_directories(musicfiles-test PRIVATE include)
	target_link_libraries(musicfiles-test psrpt-pc FFMPEG::avformat Qt::Core Qt::Gui Qt::Quick Qt::Concurrent)
	# Clips (test/cliprender.cpp): a clip made up here, drawn in each format and layout, made a video of, and that
	# video decoded again; CLIP_TEST_OUT=<folder> keeps the pictures and the videos to look at
	set(CLIP_RENDER include/cliprender.h src/cliprender.cpp include/clipcanvas.h src/clipcanvas.cpp src/clipjs.qrc include/skins.h src/skins.cpp
		include/sounddecoder.h src/sounddecoder.cpp "${CMAKE_SOURCE_DIR}/test/clips.qrc")
	add_executable(cliprender-test "${CMAKE_SOURCE_DIR}/test/cliprender.cpp" include/h264encoder.h src/h264encoder.cpp
		${CLIP_RENDER})
	target_include_directories(cliprender-test PRIVATE include)
	target_compile_definitions(cliprender-test PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/test/fixtures")
	target_link_libraries(cliprender-test coplay FFMPEG::avcodec FFMPEG::avformat FFMPEG::avutil Qt::Core Qt::Gui Qt::Qml Qt::Svg)
	set_target_properties(cliprender-test PROPERTIES AUTORCC ON)
	# Going live to several places (test/livestream.cpp), against RTMP servers of its own in the same process
	add_executable(livestream-test "${CMAKE_SOURCE_DIR}/test/livestream.cpp" include/livestream.h src/livestream.cpp
		include/h264encoder.h src/h264encoder.cpp)
	target_include_directories(livestream-test PRIVATE include)
	target_link_libraries(livestream-test FFMPEG::avcodec FFMPEG::avformat FFMPEG::avutil Qt::Core)
	# The game in the stream's upright picture (test/uprightpicture.cpp), drawn on a graphics card; skipped without one
	add_executable(uprightpicture-test "${CMAKE_SOURCE_DIR}/test/uprightpicture.cpp" include/uprightpicture.h src/uprightpicture.cpp)
	target_include_directories(uprightpicture-test PRIVATE include)
	target_link_libraries(uprightpicture-test PkgConfig::LIBPLACEBO)
	set_target_properties(uprightpicture-test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
	# The merged chat (test/streamchat.cpp): the phones' chat.js in Qt's engine, and TikNova's feed from a server of its own
	add_executable(streamchat-test "${CMAKE_SOURCE_DIR}/test/streamchat.cpp" include/streamchat.h src/streamchat.cpp
		include/chatvoice.h src/chatvoice.cpp src/streamchatjs.qrc)
	target_include_directories(streamchat-test PRIVATE include)
	target_link_libraries(streamchat-test Qt::Core Qt::Network Qt::Qml)
	set_target_properties(streamchat-test PROPERTIES AUTOMOC ON AUTORCC ON)
	# The companion (test/companionhost.cpp): who gets in, what they are told and may press, with a stand-in app and gateway
	add_executable(companionhost-test "${CMAKE_SOURCE_DIR}/test/companionhost.cpp" include/companionhost.h src/companionhost.cpp)
	target_include_directories(companionhost-test PRIVATE include)
	target_link_libraries(companionhost-test coplay Qt::Core)
	set_target_properties(companionhost-test PROPERTIES AUTOMOC ON)
	# Browser sources (test/websources.cpp): the list, whose sound goes where, TikNova's overlays from a server of its own
	add_executable(websources-test "${CMAKE_SOURCE_DIR}/test/websources.cpp" include/websources.h src/websources.cpp)
	target_include_directories(websources-test PRIVATE include)
	target_link_libraries(websources-test Qt::Core Qt::Gui Qt::Network)
	# The same as the app draws them (test/webpages.cpp): its QML, Qt WebEngine and pages from a server of its own
	if (${Qt6WebEngineQuick_FOUND})
		add_executable(webpages-test "${CMAKE_SOURCE_DIR}/test/webpages.cpp" include/websources.h src/websources.cpp "${CMAKE_SOURCE_DIR}/test/webpages.qrc")
		target_include_directories(webpages-test PRIVATE include)
		target_compile_definitions(webpages-test PRIVATE CHIAKI_HAVE_WEBENGINE SCENES="${CMAKE_CURRENT_SOURCE_DIR}/src/qml/scenes")
		target_link_libraries(webpages-test Qt::Core Qt::Gui Qt::Network Qt::Quick Qt::WebEngineQuick)
		set_target_properties(webpages-test PROPERTIES AUTOMOC ON AUTORCC ON)
	elseif(WEBVIEW2_INCLUDE_DIR)
		add_executable(webpages-test "${CMAKE_SOURCE_DIR}/test/webpages.cpp" include/websources.h src/websources.cpp
			include/webpageview.h src/webpageview_win.cpp "${CMAKE_SOURCE_DIR}/test/webpages.qrc" "${CMAKE_SOURCE_DIR}/test/webpages-scenes.qrc")
		target_include_directories(webpages-test PRIVATE include src/webview2-compat)
		target_compile_definitions(webpages-test PRIVATE CHIAKI_HAVE_WEBVIEW2 SCENES="qrc:/scenes")
		target_link_libraries(webpages-test Qt::Core Qt::Gui Qt::Network Qt::Quick d3d11 dxguid uuid runtimeobject)
		set_target_properties(webpages-test PROPERTIES AUTOMOC ON AUTORCC ON)
	endif()
	# What the preview windows show of it (test/livepreview.cpp)
	add_executable(livepreview-test "${CMAKE_SOURCE_DIR}/test/livepreview.cpp" include/livepreview.h src/livepreview.cpp)
	target_include_directories(livepreview-test PRIVATE include)
	target_link_libraries(livepreview-test Qt::Core Qt::Gui Qt::Quick)
	# Clips in the app (test/clips.cpp), with stand-ins for the settings and the session (test/clips/): keeping one,
	# the kept ones, cutting, its choices, its video, in Qt's own test folders
	add_executable(clips-test "${CMAKE_SOURCE_DIR}/test/clips.cpp" "${CMAKE_SOURCE_DIR}/test/clips/streamsession.h"
		include/clips.h src/clips.cpp include/clippieces.h src/clippieces.cpp include/h264encoder.h src/h264encoder.cpp
		include/audiodevices.h src/audiodevices.cpp ${CLIP_RENDER})
	target_include_directories(clips-test BEFORE PRIVATE "${CMAKE_SOURCE_DIR}/test/clips" "${CMAKE_SOURCE_DIR}/test" include)
	target_link_libraries(clips-test coplay FFMPEG::avcodec FFMPEG::avformat FFMPEG::avutil SDL2::SDL2 Qt::Core Qt::Gui Qt::Qml Qt::Quick Qt::Svg)
	set_target_properties(clips-test PROPERTIES AUTORCC ON)
	# The controller press sounds without an output (test/presssounds.cpp): the real recordings decoded, a friend's
	# press from their side, our own silent, the level, mashing quieter, the live stream's tap
	add_executable(presssounds-test "${CMAKE_SOURCE_DIR}/test/presssounds.cpp" "${CMAKE_SOURCE_DIR}/test/presssounds.qrc"
		include/pressrules.h include/presssounds.h src/presssounds.cpp include/audiodevices.h src/audiodevices.cpp
		include/sounddecoder.h src/sounddecoder.cpp)
	target_include_directories(presssounds-test PRIVATE include)
	target_link_libraries(presssounds-test psrpt-pc FFMPEG::avformat Qt::Core SDL2::SDL2 chiaki-lib)
	set_target_properties(presssounds-test PROPERTIES AUTORCC ON)
	# Room codes (test/coplayroomcode.cpp): a host's code kept, looked up and taken back, against a stand-in list
	add_executable(roomcode-test "${CMAKE_SOURCE_DIR}/test/coplayroomcode.cpp" include/coplayrooms.h src/coplayrooms.cpp include/padfield.h src/padfield.cpp
		include/supporterlinks.h src/supporterlinks.cpp)
	target_include_directories(roomcode-test PRIVATE include $<TARGET_PROPERTY:chiaki-lib,INTERFACE_INCLUDE_DIRECTORIES>)
	target_link_libraries(roomcode-test coplay Qt::Core Qt::Network Qt::Concurrent)
	# Requests to the meeting point end with the app, whoever waits for one (test/coplaymeet.cpp)
	add_executable(coplaymeet-test "${CMAKE_SOURCE_DIR}/test/coplaymeet.cpp" include/coplaymeet.h src/coplaymeet.cpp
		include/coplayaddress.h src/coplayaddress.cpp)
	target_include_directories(coplaymeet-test PRIVATE include)
	target_link_libraries(coplaymeet-test coplay Qt::Core Qt::Network Qt::Concurrent)
	# Opening the ports on the router (test/coplayupnp.cpp); with test/upnp/fake_igd.py as the router
	add_executable(coplayupnp-test "${CMAKE_SOURCE_DIR}/test/coplayupnp.cpp" include/coplayupnp.h src/coplayupnp.cpp)
	target_include_directories(coplayupnp-test PRIVATE include)
	# miniupnpc as chiaki-lib finds it
	target_link_libraries(coplayupnp-test chiaki-lib)
	if(CHIAKI_LIB_MINIUPNPC_EXTERNAL_PROJECT)
		target_include_directories(coplayupnp-test PRIVATE "${MINIUPNPC_PREFIX_INCLUDE_DIR}")
	endif()
	# Which OpenSSL runs: the app's own and the one Qt's TLS opens are the same, a version 3 (test/tlslibrary.cpp)
	add_executable(tlslibrary-test "${CMAKE_SOURCE_DIR}/test/tlslibrary.cpp")
	target_link_libraries(tlslibrary-test coplay Qt::Core Qt::Network)
	# Pictures of the friends panel with the app's QML, without the app (test/friends-shot.sh)
	add_executable(friends-shot "${CMAKE_SOURCE_DIR}/test/friends-shot.cpp" include/friends.h src/friends.cpp include/padfield.h src/padfield.cpp include/friendgift.h src/friendgift.cpp include/keystore.h src/keystore.cpp
		include/chattext.h src/chattext.cpp include/coplaylinkpreview.h src/coplaylinkpreview.cpp src/qml/qml.qrc res/resources.qrc)
	target_include_directories(friends-shot PRIVATE include)
	target_link_libraries(friends-shot coplay Qt::Core Qt::Gui Qt::GuiPrivate Qt::Network Qt::Qml Qt::Quick)
	if(APPLE)
		target_link_libraries(friends-shot "-framework Security" "-framework CoreFoundation")
	elseif(WIN32)
		target_link_libraries(friends-shot advapi32)
	else()
		target_link_libraries(friends-shot ${CMAKE_DL_LIBS})
	endif()

	# ctest: every *-test program above, also one that is added later. What a build machine has nothing for is
	# labelled "hardware" (ctest -LE hardware leaves it out): pcsource-retarget needs an encoder that makes 120 pictures
	# a second, program-sound a program that plays, webpages a display with OpenGL
	get_property(PSRPT_GUI_TARGETS DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
	foreach(program IN LISTS PSRPT_GUI_TARGETS)
		if(program MATCHES "^(.+)-test$" AND NOT program STREQUAL "friends-client-test")
			set(name "${CMAKE_MATCH_1}")
			add_test(NAME ${name} COMMAND ${program})
			if(name MATCHES "^(pcsource-retarget|program-sound|webpages)$")
				set_tests_properties(${name} PROPERTIES LABELS hardware)
			else()
				set_tests_properties(${name} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
			endif()
		endif()
	endforeach()
	# These encode in real time: alone, also with ctest -j
	set_tests_properties(cliprender clips livestream pcsource-rate PROPERTIES RUN_SERIAL ON)
	set_tests_properties(uprightpicture PROPERTIES SKIP_REGULAR_EXPRESSION "skipped: no graphics card")
	if(NOT WIN32)
		add_test(NAME friends-client COMMAND "${CMAKE_SOURCE_DIR}/test/friends-client.sh" "${CMAKE_BINARY_DIR}")
		set_tests_properties(friends-client PROPERTIES SKIP_RETURN_CODE 2)
	endif()
endif()

# set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fanalyzer")
# The CMake target keeps upstream's name; the program people start is ControlTogether
# (PSRemotePlayTogether.exe, ControlTogether.app, usr/bin/PSRemotePlayTogether)
set_target_properties(chiaki PROPERTIES
		OUTPUT_NAME PSRemotePlayTogether
		MACOSX_BUNDLE TRUE
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/MacOSXBundleInfo.plist.in"
		MACOSX_BUNDLE_BUNDLE_NAME ControlTogether
		MACOSX_BUNDLE_BUNDLE_VERSION ${PSRPT_VERSION}
		MACOSX_BUNDLE_COPYRIGHT "GamerNova.net, Street Pea, thestr4ng3r (AGPLv3)"
		MACOSX_BUNDLE_GUI_IDENTIFIER "net.gamernova.psremoteplaytogether"
		MACOSX_BUNDLE_ICON_FILE chiaking.icns
		RESOURCE "${RESOURCE_FILES}")

install(TARGETS chiaki
		RUNTIME DESTINATION bin
		BUNDLE DESTINATION bin)
# Linux: the desktop entry, its icon and the AppStream metadata, all named after the app's id
# (net.gamernova.controltogether, as the Android and iPhone apps), which main.cpp also gives Wayland
install(FILES net.gamernova.controltogether.desktop DESTINATION share/applications)
install(FILES net.gamernova.controltogether.png DESTINATION share/icons/hicolor/512x512/apps)
install(FILES net.gamernova.controltogether.appdata.xml DESTINATION share/metainfo)
