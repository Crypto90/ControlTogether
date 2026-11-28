# The offscreen renderer of the app's own pages, for the README's and the website's pictures:
# the intro film's renderer (scripts/intro/filmshot.cpp) with the app's console and button drawings
# (gui/src/qmlsvgprovider.cpp), stand-in webcam pictures and the scenes' QR code (third-party/qrcodegen).
# See README.md next to this file.
cmake_minimum_required(VERSION 3.16)
project(appshot CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Quick Gui GuiPrivate Svg)
add_executable(appshot ../intro/filmshot.cpp providers.cpp ../../gui/src/qmlsvgprovider.cpp ../../third-party/qrcodegen/qrcodegen.cpp)
target_compile_definitions(appshot PRIVATE FILMSHOT_HOOK)
target_include_directories(appshot PRIVATE ../../gui/include ../../third-party/qrcodegen)
target_link_libraries(appshot Qt6::Quick Qt6::Gui Qt6::GuiPrivate Qt6::Svg)
