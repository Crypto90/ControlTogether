
add_library(munit "${CMAKE_CURRENT_SOURCE_DIR}/munit/munit.c")
target_include_directories(munit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/munit")

# MinGW's tmpfile() fails in some Windows/MSYS environments. MUnit uses it
# only to buffer test stderr, so disable that optional capture on Windows.
if(WIN32)
	target_compile_definitions(munit PRIVATE MUNIT_NO_BUFFER)
endif()

set(CHIAKI_UNIT_SOURCES
				main.c
				http.c
				discovery.c
				rpcrypt.c
				gkcrypt.c
				takion.c
				seqnum.c
				keystate.c
				feedback.c
				reorderqueue.c
				fec.c
				test_log.c
				test_log.h
				bitstream.c
				regist.c)

if(NOT CHIAKI_LIB_ENABLE_MBEDTLS)
	list(APPEND CHIAKI_UNIT_SOURCES aia.c)
endif()

if(CHIAKI_ENABLE_FFMPEG_DECODER)
	list(APPEND CHIAKI_UNIT_SOURCES ffmpegdecoder.c)
endif()

add_executable(chiaki-unit ${CHIAKI_UNIT_SOURCES})
add_test(NAME unit COMMAND chiaki-unit)

# Mouse and keyboard as a controller: the part of the app that works it out, tried on its own
# (it needs neither Qt nor the stream library)
add_executable(keymouse-unit keymousepad.cpp "${CMAKE_SOURCE_DIR}/gui/src/keymousepad.cpp")
target_include_directories(keymouse-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
set_target_properties(keymouse-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME keymouse COMMAND keymouse-unit)

# controltogether-pad (pad/, docs/pad-helper.md): its command line and the lines it reads and
# writes, without a console. Its own build (cmake -S pad) has the same as pad-tests.
add_executable(pad-unit pad.c "${CMAKE_SOURCE_DIR}/pad/src/padproto.c")
target_include_directories(pad-unit PRIVATE "${CMAKE_SOURCE_DIR}/pad/src")
target_link_libraries(pad-unit chiaki-lib munit)
add_test(NAME pad COMMAND pad-unit)

# The app updating itself: which file, which addresses, the sum, the script for Windows, and
# the changelog taken apart (plain C++ as well)
add_executable(appupdate-unit appupdate.cpp "${CMAKE_SOURCE_DIR}/gui/src/appupdate.cpp")
target_include_directories(appupdate-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
set_target_properties(appupdate-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME appupdate COMMAND appupdate-unit)

# Starting with the computer: the .desktop file, the Run value and the --tray flag they carry,
# read back as the desktop, Windows and the app read them (gui/src/autostart.cpp, with Qt Core)
find_package(Qt6 QUIET COMPONENTS Core)
if(Qt6Core_FOUND)
	add_executable(autostart-unit autostart.cpp "${CMAKE_SOURCE_DIR}/gui/src/autostart.cpp")
	target_include_directories(autostart-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
	target_link_libraries(autostart-unit Qt6::Core)
	set_target_properties(autostart-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
	add_test(NAME autostart COMMAND autostart-unit)
endif()

# The setting sets (gui/src/settings.cpp): a set renamed keeps everything in it, also by upper and lower case alone
find_package(Qt6 QUIET COMPONENTS Gui)
if(TARGET coplay AND TARGET SDL2::SDL2 AND Qt6Gui_FOUND)
	add_executable(settings-unit settings.cpp "${CMAKE_SOURCE_DIR}/gui/src/settings.cpp" "${CMAKE_SOURCE_DIR}/gui/include/settings.h"
		"${CMAKE_SOURCE_DIR}/gui/src/host.cpp")
	target_include_directories(settings-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
	target_link_libraries(settings-unit coplay chiaki-lib SDL2::SDL2 Qt6::Core Qt6::Gui)
	set_target_properties(settings-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
	add_test(NAME settings COMMAND settings-unit)
endif()

# Waiting in a streamer's viewer queue (gui/src/viewerqueuehost.cpp, docs/viewer-queue.md), against a stand-in for its server
find_package(Qt6 QUIET COMPONENTS Gui Network)
if(TARGET coplay AND TARGET SDL2::SDL2 AND Qt6Gui_FOUND AND Qt6Network_FOUND)
	add_executable(viewerqueue-unit viewerqueue.cpp "${CMAKE_SOURCE_DIR}/gui/include/viewerqueuehost.h"
		"${CMAKE_SOURCE_DIR}/gui/src/settings.cpp" "${CMAKE_SOURCE_DIR}/gui/include/settings.h" "${CMAKE_SOURCE_DIR}/gui/src/host.cpp")
	target_include_directories(viewerqueue-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
	target_link_libraries(viewerqueue-unit coplay chiaki-lib SDL2::SDL2 Qt6::Core Qt6::Gui Qt6::Network)
	set_target_properties(viewerqueue-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
	add_test(NAME viewerqueue COMMAND viewerqueue-unit)
endif()

# Controller skins: a file read and checked, and its pictures, the same as the page's (gui/src/skins.cpp,
# web/js/skinrender.js) and drawn with QtSvg; the fixtures in test/fixtures are shared with the page's test
find_package(Qt6 QUIET COMPONENTS Gui Svg)
if(TARGET coplay AND Qt6Svg_FOUND)
	add_executable(skins-unit skins.cpp "${CMAKE_SOURCE_DIR}/gui/src/skins.cpp")
	target_include_directories(skins-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
	target_link_libraries(skins-unit coplay Qt6::Core Qt6::Gui Qt6::Svg)
	set_target_properties(skins-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
	add_test(NAME skins COMMAND skins-unit "${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
endif()

# Premium emote packs: a kept file the project signed gives its pictures and sounds, nothing else does
# (gui/src/liveemotes.cpp, docs/emotes.md)
find_package(Qt6 QUIET COMPONENTS Network)
if(TARGET coplay AND Qt6Network_FOUND)
	add_executable(emotepacks-unit emotepacks.cpp "${CMAKE_SOURCE_DIR}/gui/src/liveemotes.cpp"
		"${CMAKE_SOURCE_DIR}/gui/include/liveemotes.h" "${CMAKE_SOURCE_DIR}/gui/src/looksfetch.cpp")
	target_include_directories(emotepacks-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
	target_link_libraries(emotepacks-unit coplay Qt6::Core Qt6::Network)
	set_target_properties(emotepacks-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
	add_test(NAME emotepacks COMMAND emotepacks-unit)
	# a look's entrance brings its typeface (QFontDatabase): Qt Gui too
	if(TARGET Qt6::Gui)
		add_executable(entrances-unit entrances.cpp "${CMAKE_SOURCE_DIR}/gui/src/liveentrances.cpp"
			"${CMAKE_SOURCE_DIR}/gui/include/liveentrances.h" "${CMAKE_SOURCE_DIR}/gui/src/looksfetch.cpp")
		target_include_directories(entrances-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
		target_link_libraries(entrances-unit coplay Qt6::Core Qt6::Gui Qt6::Network)
		set_target_properties(entrances-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
		add_test(NAME entrances COMMAND entrances-unit)
	endif()
endif()

# The app's own lists in its own scripts: the nameplates, emote packs and entrances the looks server lists reach
# QML from C++, and Qt hands them to JavaScript as sequences, not arrays; 1.3.0 threw them all away (test/qmllists.cpp)
find_package(Qt6 QUIET COMPONENTS Qml)
if(Qt6Qml_FOUND)
	add_executable(qmllists-unit qmllists.cpp)
	target_link_libraries(qmllists-unit Qt6::Core Qt6::Qml)
	set_target_properties(qmllists-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
	add_test(NAME qmllists COMMAND qmllists-unit "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/qmllists")
endif()

# Nameplate pictures: a file the project signed gives its pictures, decoded from WebP with FFmpeg as the
# browsers decode them; nothing else does (gui/src/liveplateart.cpp, docs/controller-skins.md "Nameplates")
find_package(Qt6 QUIET COMPONENTS Quick)
if(TARGET coplay AND Qt6Network_FOUND AND Qt6Quick_FOUND AND TARGET FFMPEG::avcodec)
	add_executable(plateart-unit plateart.cpp "${CMAKE_SOURCE_DIR}/gui/src/liveplateart.cpp"
		"${CMAKE_SOURCE_DIR}/gui/include/liveplateart.h" "${CMAKE_SOURCE_DIR}/gui/src/looksfetch.cpp")
	target_include_directories(plateart-unit PRIVATE "${CMAKE_SOURCE_DIR}/gui/include")
	target_link_libraries(plateart-unit coplay Qt6::Core Qt6::Network Qt6::Quick FFMPEG::avcodec FFMPEG::avutil)
	set_target_properties(plateart-unit PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
	add_test(NAME plateart COMMAND plateart-unit)
endif()

# The app's QML with the stand-ins of scripts/appshot for its own objects, in Qt's test program (test/qml)
if(Qt6Quick_FOUND)
	find_program(PSRPT_QMLTESTRUNNER qmltestrunner HINTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
	file(GLOB PSRPT_QML_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_*.qml")
	if(PSRPT_QMLTESTRUNNER)
		foreach(file IN LISTS PSRPT_QML_TESTS)
			get_filename_component(name "${file}" NAME_WE)
			string(REPLACE "tst_" "qml-" name "${name}")
			add_test(NAME ${name} COMMAND "${PSRPT_QMLTESTRUNNER}" -maxwarnings 0 -import "${CMAKE_SOURCE_DIR}/scripts/appshot/qml" -input "${file}")
			set_tests_properties(${name} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
		endforeach()
	else()
		message(STATUS "Qt's qmltestrunner not found: the QML tests are not part of ctest")
	endif()
endif()

target_link_libraries(chiaki-unit chiaki-lib munit)

if(CHIAKI_ENABLE_FFMPEG_DECODER)
	target_link_libraries(chiaki-unit FFMPEG::avcodec FFMPEG::avutil)
endif()
