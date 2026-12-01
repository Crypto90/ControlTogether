# controltogether-pad: a PS5 or PS4 over Remote Play, or a ControlTogether game computer, with
# the controller only, for a program that starts it and talks to it through stdin and stdout,
# such as CryptoPad (docs/pad-helper.md).
#
# A project of its own, like the relay's: it builds the library's sources (lib/) without what
# Remote Play over the internet needs (curl, json-c, miniupnpc, libevent; src/lanonly.c stands
# in for it) and without Opus and FFmpeg, and of co-play (coplay/) only its game computer
# protocol, so it needs nothing but OpenSSL's libcrypto, and a static build links that in. No Qt.
#
#   cmake -S pad -B build-pad -G Ninja && cmake --build build-pad
#   scripts/ci/build-pad.sh linux|macos|windows        as the CI builds and packs it
#
# Needs: a C and a C++17 compiler, OpenSSL, protoc and Python 3 with the protobuf module (nanopb's generator),
# and the submodules third-party/nanopb, third-party/jerasure, third-party/gf-complete and
# test/munit (for the tests). curl's headers: from third-party/curl, or the system's.

cmake_minimum_required(VERSION 3.16)
project(controltogether-pad C CXX)

option(PAD_ENABLE_TESTS "Build pad-tests (test/pad.c) and pad-gc-tests (test/pad_gc.cpp)" ON)
option(PAD_STATIC "Link controltogether-pad statically, so that it is one file without libraries next to it" OFF)
set(PSRPT_PAD_VERSION "" CACHE STRING "What --version says (default: the app's version, from the top-level CMakeLists.txt)")

get_filename_component(CT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT PSRPT_PAD_VERSION)
	file(STRINGS "${CT_ROOT}/CMakeLists.txt" PAD_VERSION_LINES REGEX "^set\\(PSRPT_VERSION_(MAJOR|MINOR|PATCH) [0-9]+\\)")
	set(PAD_VERSION_PARTS "")
	foreach(line IN LISTS PAD_VERSION_LINES)
		string(REGEX REPLACE "^set\\(PSRPT_VERSION_[A-Z]+ ([0-9]+)\\).*" "\\1" part "${line}")
		list(APPEND PAD_VERSION_PARTS "${part}")
	endforeach()
	list(JOIN PAD_VERSION_PARTS "." PSRPT_PAD_VERSION)
endif()
message(STATUS "controltogether-pad ${PSRPT_PAD_VERSION}")

##### What the library needs of third-party/ (as third-party/CMakeLists.txt builds it) ########

# nanopb's generator, run for lib/protobuf, needs Python with the protobuf module
if(NOT PYTHON_EXECUTABLE)
	find_package(Python3 REQUIRED COMPONENTS Interpreter)
	set(PYTHON_EXECUTABLE "${Python3_EXECUTABLE}")
endif()
set(NANOPB_GENERATOR_PY "${CT_ROOT}/third-party/nanopb/generator/nanopb_generator.py")

add_definitions(-DPB_C99_STATIC_ASSERT)
set(BUILD_SHARED_LIBS OFF)
set(nanopb_BUILD_GENERATOR OFF CACHE BOOL "" FORCE)
add_subdirectory("${CT_ROOT}/third-party/nanopb" nanopb EXCLUDE_FROM_ALL)

add_library(pad-jerasure STATIC
	"${CT_ROOT}/third-party/gf-complete/src/gf.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_wgen.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_w4.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_w8.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_w16.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_w32.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_w64.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_w128.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_rand.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_general.c"
	"${CT_ROOT}/third-party/gf-complete/src/gf_cpu.c"
	"${CT_ROOT}/third-party/jerasure/src/galois.c"
	"${CT_ROOT}/third-party/jerasure/src/jerasure.c"
	"${CT_ROOT}/third-party/jerasure/src/reed_sol.c"
	"${CT_ROOT}/third-party/jerasure/src/cauchy.c"
	"${CT_ROOT}/third-party/jerasure/src/liberation.c")
target_include_directories(pad-jerasure PUBLIC
	"${CT_ROOT}/third-party/gf-complete/include"
	"${CT_ROOT}/third-party/jerasure/include")
# Old code that newer compilers would stop on
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
	target_compile_options(pad-jerasure PRIVATE -w)
endif()

##### The library, for the same network only ###################################################

add_subdirectory("${CT_ROOT}/lib/protobuf" protobuf)
set_source_files_properties(${CHIAKI_LIB_PROTO_SOURCE_FILES} ${CHIAKI_LIB_PROTO_HEADER_FILES} PROPERTIES GENERATED TRUE)

# Every source of the library but these: Remote Play over the internet (holepunch: curl, json-c,
# miniupnpc, libevent) and curl's certificate help (aia), sound (Opus) and video decoding
file(GLOB PAD_LIB_SOURCES "${CT_ROOT}/lib/src/*.c" "${CT_ROOT}/lib/src/remote/*.c")
list(FILTER PAD_LIB_SOURCES EXCLUDE REGEX "/(holepunch|holepunch-test|aia|aia_openssl|opusdecoder|opusencoder|ffmpegdecoder|pidecoder)\\.c$")

set(CHIAKI_LIB_ENABLE_OPUS OFF)
set(CHIAKI_LIB_ENABLE_PI_DECODER OFF)
set(CHIAKI_LIB_ENABLE_FFMPEG_DECODER OFF)
configure_file("${CT_ROOT}/lib/config.h.in" "${CMAKE_CURRENT_BINARY_DIR}/include/chiaki/config.h")

add_library(pad-chiaki STATIC ${PAD_LIB_SOURCES} src/lanonly.c ${CHIAKI_LIB_PROTO_SOURCE_FILES} ${CHIAKI_LIB_PROTO_HEADER_FILES})
add_dependencies(pad-chiaki chiaki-pb)
target_include_directories(pad-chiaki PUBLIC
	"${CMAKE_CURRENT_BINARY_DIR}/include"
	"${CT_ROOT}/lib/include")
target_include_directories(pad-chiaki PRIVATE "${CHIAKI_LIB_PROTO_INCLUDE_DIR}")

# lib/src/common.c includes lib/src/aia.h, which includes curl's header for its types; nothing of
# curl is called or linked. Its own copy when the submodule is there, else the system's.
if(EXISTS "${CT_ROOT}/third-party/curl/include/curl/curl.h")
	set(PAD_CURL_INCLUDE_DIR "${CT_ROOT}/third-party/curl/include")
else()
	find_path(PAD_CURL_INCLUDE_DIR curl/curl.h)
	if(NOT PAD_CURL_INCLUDE_DIR)
		message(FATAL_ERROR "curl's headers were not found: fetch the submodule third-party/curl, or install curl's development package")
	endif()
endif()
target_include_directories(pad-chiaki PRIVATE "${PAD_CURL_INCLUDE_DIR}")
target_compile_definitions(pad-chiaki PRIVATE CURL_STATICLIB)

# The library as it is: what it is known to warn about in a release build (variables only an
# assert() reads, OpenSSL's older calls) would only hide new warnings in this build's log
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
	target_compile_options(pad-chiaki PRIVATE -Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-deprecated-declarations)
endif()

find_package(OpenSSL REQUIRED)
# For the licence notes of a package (scripts/ci/build-pad.sh): linked in, its source goes with it
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/openssl-version.txt" "${OPENSSL_VERSION}")
find_package(Threads REQUIRED)
target_link_libraries(pad-chiaki PUBLIC OpenSSL::Crypto Threads::Threads protobuf-nanopb-static pad-jerasure)
if(WIN32)
	# The library's, and what a static OpenSSL needs of Windows itself
	target_link_libraries(pad-chiaki PUBLIC ws2_32 wsock32 bcrypt iphlpapi crypt32 user32 advapi32)
endif()
if(APPLE)
	target_link_libraries(pad-chiaki PUBLIC "-framework CoreServices")
endif()
if(NOT WIN32)
	target_link_libraries(pad-chiaki PUBLIC m)
endif()

##### Co-play's game computer protocol ########################################################

# Only what finding, pairing, waking and playing with a game computer need (coplay/gamecomputer.h,
# as the app uses it), in C++17 with nothing but libcrypto: X25519, ChaCha20-Poly1305, HKDF,
# HMAC, SHA-256 and the big numbers of Elligator 2 are all OpenSSL's. Not the rest of co-play: no
# WebRTC, relay, Opus or STUN. src/gcrelaykeys.cpp stands in for the two X25519 functions of the
# relay's file. The game computer's own side (gamecomputer_server.cpp) is for the tests: nothing
# of it is linked into the program.
add_library(pad-coplay STATIC
	"${CT_ROOT}/coplay/src/crypto.cpp"
	"${CT_ROOT}/coplay/src/gamecomputer.cpp"
	"${CT_ROOT}/coplay/src/gamecomputer_client.cpp"
	"${CT_ROOT}/coplay/src/gamecomputer_rate.cpp"
	"${CT_ROOT}/coplay/src/gamecomputer_server.cpp"
	"${CT_ROOT}/coplay/src/protocol.cpp"
	"${CT_ROOT}/coplay/src/socket.cpp"
	"${CT_ROOT}/coplay/src/video.cpp"
	src/gcrelaykeys.cpp)
target_include_directories(pad-coplay PUBLIC "${CT_ROOT}/coplay/include")
target_link_libraries(pad-coplay PUBLIC OpenSSL::Crypto Threads::Threads)
if(WIN32)
	target_link_libraries(pad-coplay PUBLIC ws2_32 iphlpapi)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
	target_compile_options(pad-coplay PRIVATE -Wall -Wextra)
endif()

##### The program ##############################################################################

add_library(pad-proto STATIC src/padproto.c src/padproto.h)
target_include_directories(pad-proto PUBLIC src)
target_link_libraries(pad-proto PUBLIC pad-chiaki)

# A game computer (C++, with a C interface for main.c)
add_library(pad-gc STATIC src/padgc.cpp src/padgc.h)
target_link_libraries(pad-gc PUBLIC pad-proto pad-coplay)

add_executable(controltogether-pad src/main.c)
target_link_libraries(controltogether-pad pad-gc)
target_compile_definitions(controltogether-pad PRIVATE PSRPT_PAD_VERSION="${PSRPT_PAD_VERSION}")
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
	target_compile_options(controltogether-pad PRIVATE -Wall -Wextra)
	target_compile_options(pad-proto PRIVATE -Wall -Wextra)
	target_compile_options(pad-gc PRIVATE -Wall -Wextra)
endif()
# One file with everything in it. macOS has no static system libraries: there OpenSSL is linked
# in when OPENSSL_USE_STATIC_LIBS is set, and the rest comes with every Mac.
if(PAD_STATIC AND NOT APPLE)
	target_link_options(controltogether-pad PRIVATE -static)
endif()
install(TARGETS controltogether-pad)

if(PAD_ENABLE_TESTS)
	add_library(pad-munit STATIC "${CT_ROOT}/test/munit/munit.c")
	target_include_directories(pad-munit PUBLIC "${CT_ROOT}/test/munit")
	if(WIN32)
		target_compile_definitions(pad-munit PRIVATE MUNIT_NO_BUFFER)
	endif()
	add_executable(pad-tests "${CT_ROOT}/test/pad.c")
	target_compile_definitions(pad-tests PRIVATE PAD_TESTS_MAIN)
	target_link_libraries(pad-tests pad-proto pad-munit)
	if(PAD_STATIC AND NOT APPLE)
		target_link_options(pad-tests PRIVATE -static)
	endif()
	# A game computer: what the session sends and prints, and pairing and playing on 127.0.0.1
	# with co-play's own game computer side, in this process
	add_executable(pad-gc-tests "${CT_ROOT}/test/pad_gc.cpp")
	target_link_libraries(pad-gc-tests pad-gc pad-munit)
	if(PAD_STATIC AND NOT APPLE)
		target_link_options(pad-gc-tests PRIVATE -static)
	endif()
	enable_testing()
	add_test(NAME pad COMMAND pad-tests)
	add_test(NAME pad-gc COMMAND pad-gc-tests)
endif()
