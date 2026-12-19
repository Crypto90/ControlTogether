# Co-play: several people share one Remote Play session.
#
# This library has no dependency on the rest of the project (no Qt, no chiaki
# lib), only on a C++17 compiler and OpenSSL's libcrypto. It can also be built
# on its own:   cmake -S coplay -B build-coplay && cmake --build build-coplay

cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	project(coplay CXX)
	set(COPLAY_STANDALONE ON)
else()
	set(COPLAY_STANDALONE OFF)
endif()

option(COPLAY_ENABLE_TESTS "Build the co-play tests" ON)
option(COPLAY_ENABLE_SIM "Build coplay-sim, a simulated console for testing without a PlayStation" ON)
option(COPLAY_ENABLE_WEB "Let friends join from a web browser (downloads and builds libdatachannel)" ON)
# Built on its own (scripts/ci/build-relay.sh); the app's build has no use for it
option(COPLAY_ENABLE_RELAY "Build controltogether-relay, the relay a host can run on a server of its own" ${COPLAY_STANDALONE})
option(COPLAY_RELAY_STATIC "Link controltogether-relay statically, so that it is one file without libraries next to it" OFF)
set(COPLAY_LIBDATACHANNEL_DIR "" CACHE PATH "A libdatachannel source tree to build instead of downloading one")

add_library(coplay STATIC
	include/coplay/blob.h
	include/coplay/bytes.h
	include/coplay/client.h
	include/coplay/clip.h
	include/coplay/crypto.h
	include/coplay/desktop.h
	include/coplay/gamecomputer.h
	include/coplay/gamecomputer_pads.h
	include/coplay/gamecomputer_steam.h
	include/coplay/host.h
	include/coplay/invite.h
	include/coplay/media.h
	include/coplay/meet.h
	include/coplay/mixer.h
	include/coplay/picture.h
	include/coplay/protocol.h
	include/coplay/relay.h
	include/coplay/reachhelp.h
	include/coplay/roomcode.h
	include/coplay/socket.h
	include/coplay/stun.h
	include/coplay/skin.h
	include/coplay/supporter.h
	include/coplay/tryroom.h
	include/coplay/ownership.h
	include/coplay/video.h
	include/coplay/web.h
	src/blob.cpp
	src/client.cpp
	src/clip.cpp
	src/crypto.cpp
	src/desktop.cpp
	src/friends_crypto.cpp
	src/gamecomputer.cpp
	src/gamecomputer_client.cpp
	src/gamecomputer_rate.cpp
	src/gamecomputer_server.cpp
	src/gamecomputer_pads.cpp
	src/gamecomputer_steam.cpp
	src/skin.cpp
	src/emotepack.cpp
	src/nameplateart.cpp
	src/supporter.cpp
	src/ownership.cpp
	src/host.cpp
	src/host_relay.cpp
	src/invite.cpp
	src/media.cpp
	src/meet.cpp
	src/mixer.cpp
	src/picture.cpp
	src/protocol.cpp
	src/reachhelp.cpp
	src/roomcode.cpp
	src/relay.cpp
	src/socket.cpp
	src/stun.cpp
	src/tryroom.cpp
	src/video.cpp
	src/web.cpp
	src/webrtc.cpp
)
# The picture and sound of "Try it with your phone" (coplay/tryroom.h, scripts/tryclip/make.py), as a
# source file: every system builds it in the same way, and no app has to find a file
set(COPLAY_TRY_CLIP "${CMAKE_CURRENT_SOURCE_DIR}/assets/try.bin")
set(COPLAY_TRY_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/tryclip.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${COPLAY_TRY_CLIP}")
file(READ "${COPLAY_TRY_CLIP}" COPLAY_TRY_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," COPLAY_TRY_HEX "${COPLAY_TRY_HEX}")
file(WRITE "${COPLAY_TRY_SOURCE}.new" "#include <cstddef>\nnamespace coplay {\nextern const unsigned char kTryClipData[];\nextern const size_t kTryClipSize;\nconst unsigned char kTryClipData[] = {${COPLAY_TRY_HEX}};\nconst size_t kTryClipSize = sizeof(kTryClipData);\n} // namespace coplay\n")
configure_file("${COPLAY_TRY_SOURCE}.new" "${COPLAY_TRY_SOURCE}" COPYONLY)
target_sources(coplay PRIVATE "${COPLAY_TRY_SOURCE}")
target_compile_features(coplay PUBLIC cxx_std_17)
set_target_properties(coplay PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
target_include_directories(coplay PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
if(MSVC)
	target_compile_options(coplay PRIVATE /W3)
else()
	target_compile_options(coplay PRIVATE -Wall -Wextra)
endif()

if(TARGET OpenSSL_Crypto)
	# OpenSSL built as part of the project (CHIAKI_LIB_OPENSSL_EXTERNAL_PROJECT)
	target_link_libraries(coplay PUBLIC OpenSSL_Crypto)
else()
	find_package(OpenSSL REQUIRED)
	target_link_libraries(coplay PUBLIC OpenSSL::Crypto)
endif()

find_package(Threads REQUIRED)
target_link_libraries(coplay PUBLIC Threads::Threads)
if(WIN32)
	target_link_libraries(coplay PUBLIC ws2_32)
endif()

# Guests in a web browser reach the host over WebRTC. The library for that is
# libdatachannel (MPL 2.0) with its own copies of libjuice and usrsctp, built
# into the app; nothing of it has to be installed. The commit is pinned, and
# only what data channels need is built (no media transport, no WebSocket).
if(COPLAY_ENABLE_WEB)
	include(FetchContent)
	if(COPLAY_LIBDATACHANNEL_DIR)
		set(FETCHCONTENT_SOURCE_DIR_LIBDATACHANNEL "${COPLAY_LIBDATACHANNEL_DIR}" CACHE PATH "" FORCE)
	endif()
	set(NO_MEDIA ON CACHE BOOL "" FORCE)
	set(NO_WEBSOCKET ON CACHE BOOL "" FORCE)
	set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
	set(NO_TESTS ON CACHE BOOL "" FORCE)
	set(COPLAY_LIBDATACHANNEL_SOURCE
		GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
		GIT_TAG 6b1e2e620f1e37f0eafeee702eaea0043cb305fd # v0.24.6
		GIT_SUBMODULES deps/plog deps/usrsctp deps/libjuice
		GIT_SUBMODULES_RECURSE OFF)
	# Static, and out of "all" and "install": only what the app links is built
	set(COPLAY_SAVED_BUILD_SHARED_LIBS "${BUILD_SHARED_LIBS}")
	set(BUILD_SHARED_LIBS OFF)
	if(CMAKE_VERSION VERSION_LESS 3.28)
		FetchContent_Declare(libdatachannel ${COPLAY_LIBDATACHANNEL_SOURCE})
		FetchContent_GetProperties(libdatachannel)
		if(NOT libdatachannel_POPULATED)
			FetchContent_Populate(libdatachannel)
			add_subdirectory("${libdatachannel_SOURCE_DIR}" "${libdatachannel_BINARY_DIR}" EXCLUDE_FROM_ALL)
		endif()
	else()
		FetchContent_Declare(libdatachannel ${COPLAY_LIBDATACHANNEL_SOURCE} EXCLUDE_FROM_ALL)
		FetchContent_MakeAvailable(libdatachannel)
	endif()
	set(BUILD_SHARED_LIBS "${COPLAY_SAVED_BUILD_SHARED_LIBS}")
	# This version of libdatachannel uses std::transform in a file that does not include
	# <algorithm>, which newer standard libraries (llvm-mingw's libc++) no longer bring along
	if(MSVC)
		target_compile_options(datachannel-static PRIVATE /FIalgorithm)
	else()
		target_compile_options(datachannel-static PRIVATE -include algorithm)
	endif()
	target_link_libraries(coplay PRIVATE LibDataChannel::LibDataChannelStatic)
	target_compile_definitions(coplay PRIVATE COPLAY_WEB)
	message(STATUS "Co-play: guests can join from a web browser (libdatachannel)")
else()
	message(STATUS "Co-play: built without support for guests in a web browser")
endif()

if(COPLAY_ENABLE_TESTS)
	add_executable(coplay-tests test/tests.cpp)
	target_link_libraries(coplay-tests coplay)
	# The test vectors of friends' cryptography for the browser's side (test/web/friends-vectors.json)
	add_executable(friends-vectors tools/friends-vectors.cpp)
	target_link_libraries(friends-vectors coplay)
	# For whoever runs the project: its supporter key pair and the keys it hands out (docs/supporters.md)
	add_executable(supporter-keys tools/supporter-keys.cpp)
	target_link_libraries(supporter-keys coplay)
	if(COPLAY_STANDALONE)
		enable_testing()
	endif()
	add_test(NAME coplay COMMAND coplay-tests)
endif()

if(COPLAY_ENABLE_RELAY)
	add_executable(controltogether-relay tools/relay.cpp)
	target_link_libraries(controltogether-relay coplay)
	# What the relay says it is: the app's version from the project's CMakeLists.txt, unless
	# a build names another (a build between releases, say)
	if(NOT PSRPT_RELAY_VERSION)
		set(PSRPT_RELAY_VERSION "${PSRPT_VERSION}")
	endif()
	if(NOT PSRPT_RELAY_VERSION AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../CMakeLists.txt")
		file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../CMakeLists.txt" COPLAY_VERSION_LINES
			REGEX "^set\\(PSRPT_VERSION_(MAJOR|MINOR|PATCH) [0-9]+\\)")
		set(COPLAY_VERSION_PARTS "")
		foreach(line IN LISTS COPLAY_VERSION_LINES)
			string(REGEX REPLACE "^set\\(PSRPT_VERSION_[A-Z]+ ([0-9]+)\\).*" "\\1" part "${line}")
			list(APPEND COPLAY_VERSION_PARTS "${part}")
		endforeach()
		list(JOIN COPLAY_VERSION_PARTS "." PSRPT_RELAY_VERSION)
	endif()
	target_compile_definitions(controltogether-relay PRIVATE PSRPT_RELAY_VERSION="${PSRPT_RELAY_VERSION}")
	# One file with everything in it. macOS has no static system libraries; its C++ runtime comes
	# with every Mac, and OpenSSL is linked in when OPENSSL_USE_STATIC_LIBS is set.
	if(COPLAY_RELAY_STATIC AND NOT APPLE)
		target_link_options(controltogether-relay PRIVATE -static)
	endif()
	# What a static OpenSSL needs of Windows itself
	if(COPLAY_RELAY_STATIC AND WIN32)
		target_link_libraries(controltogether-relay crypt32 ws2_32 bcrypt user32 advapi32)
	endif()
endif()

if(COPLAY_ENABLE_SIM)
	add_executable(coplay-sim tools/sim.cpp)
	target_link_libraries(coplay-sim coplay)
	# With Opus the simulated console also sends sound
	find_package(Opus QUIET)
	if(Opus_FOUND)
		target_include_directories(coplay-sim PRIVATE ${Opus_INCLUDE_DIRS})
		target_link_libraries(coplay-sim ${Opus_LIBRARIES})
		target_compile_definitions(coplay-sim PRIVATE COPLAY_SIM_OPUS)
	endif()
endif()
