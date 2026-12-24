# The offscreen renderer of the app's own pages, for the README's and the website's pictures:
# the intro film's renderer (scripts/intro/filmshot.cpp) with the app's console and button drawings
# (gui/src/qmlsvgprovider.cpp), stand-in webcam pictures and the scenes' QR code (third-party/qrcodegen).
# See README.md next to this file.
cmake_minimum_required(VERSION 3.16)
project(appshot CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Quick Qml Gui GuiPrivate Svg Network)
find_package(OpenSSL REQUIRED)
# The controller skins as the app draws them (gui/src/skins.cpp, its image provider), from real
# skin files: APPSHOT_SKINS, a folder of .psrptskin files signed with APPSHOT_SKIN_PUBKEY's key.
add_executable(appshot ../intro/filmshot.cpp providers.cpp ../../gui/src/qmlsvgprovider.cpp ../../third-party/qrcodegen/qrcodegen.cpp
	../../gui/src/skins.cpp ../../gui/src/skinprovider.cpp ../../coplay/src/skin.cpp ../../coplay/src/blob.cpp ../../coplay/src/supporter.cpp ../../coplay/src/crypto.cpp
	# the browser sources' list; the pages themselves are drawings (qml/QtWebEngine), without Qt WebEngine (qtwebenginecoreglobal.h)
	../../gui/src/websources.cpp ../../gui/include/websources.h
	# the viewers' chat, with chat.js as in the app
	../../gui/src/streamchat.cpp ../../gui/include/streamchat.h ../../gui/src/chatvoice.cpp ../../gui/include/chatvoice.h ../../gui/src/streamchatjs.qrc)
set_target_properties(appshot PROPERTIES AUTOMOC ON AUTORCC ON)
# QT_QML_DEBUG: the QML profiler may attach (qmlprofiler, only when asked with -qmljsdebugger; bench.sh PROFILE=)
target_compile_definitions(appshot PRIVATE FILMSHOT_HOOK QT_QML_DEBUG CHIAKI_HAVE_WEBENGINE)
target_include_directories(appshot PRIVATE . ../../gui/include ../../coplay/include ../../third-party/qrcodegen)
target_link_libraries(appshot Qt6::Quick Qt6::Qml Qt6::Gui Qt6::GuiPrivate Qt6::Svg Qt6::Network OpenSSL::Crypto)
