# The lab for frame generation (gui/src/framegen.cpp): makes the picture in between of every other pair of a
# 60 fps clip and scores it against the real one in between. See framegen-lab.cpp.
cmake_minimum_required(VERSION 3.16)
project(framegen-lab CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Gui)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBPLACEBO REQUIRED IMPORTED_TARGET libplacebo)
set(GUI ${CMAKE_CURRENT_SOURCE_DIR}/../../gui)
add_executable(framegen-lab framegen-lab.cpp ${GUI}/src/framegen.cpp)
target_include_directories(framegen-lab PRIVATE ${GUI}/include)
target_link_libraries(framegen-lab Qt6::Gui PkgConfig::LIBPLACEBO)
