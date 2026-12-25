# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# ctmobile: the co-play guest for the phone, tablet and TV apps (include/ctmobile.h).
# Used by mobile/android (through its CMake) and mobile/ios; on a desktop it builds a test that
# joins a co-play host in the same process (CTMOBILE_TESTS).

cmake_minimum_required(VERSION 3.20)
project(ctmobile CXX C)

option(CTMOBILE_TESTS "Build the test that joins a host in this process" OFF)
option(CTMOBILE_SYSTEM_OPUS "Use the system's libopus instead of building one" OFF)

get_filename_component(CTMOBILE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# The libraries fetched further down, already here (mobile/scripts/fetch-sources.sh): nothing is downloaded then
set(CTMOBILE_SOURCES "" CACHE PATH "Folder of mobile/scripts/fetch-sources.sh with the core's libraries")
if(CTMOBILE_SOURCES)
	foreach(_lib libdatachannel opus json-c miniupnpc)
		if(NOT IS_DIRECTORY "${CTMOBILE_SOURCES}/${_lib}")
			message(FATAL_ERROR "No ${_lib} in ${CTMOBILE_SOURCES}: run mobile/scripts/fetch-sources.sh")
		endif()
		string(TOUPPER "${_lib}" _LIB)
		set(FETCHCONTENT_SOURCE_DIR_${_LIB} "${CTMOBILE_SOURCES}/${_lib}" CACHE PATH "" FORCE)
	endforeach()
endif()

# The app's version, from the top CMakeLists.txt (PSRPT_VERSION_MAJOR/MINOR/PATCH)
file(STRINGS "${CTMOBILE_ROOT}/CMakeLists.txt" _ct_version_lines REGEX "set\\(PSRPT_VERSION_(MAJOR|MINOR|PATCH) [0-9]+\\)")
set(_ct_v "")
foreach(_l ${_ct_version_lines})
	string(REGEX MATCH "[0-9]+\\)" _n "${_l}")
	string(REPLACE ")" "" _n "${_n}")
	list(APPEND _ct_v ${_n})
endforeach()
string(REPLACE ";" "." CTMOBILE_VERSION "${_ct_v}")
if(NOT CTMOBILE_VERSION)
	set(CTMOBILE_VERSION "dev")
endif()

# The project's public keys, from the top CMakeLists.txt as the desktop app has them: supporter keys,
# controller skins, ownership proofs (docs/supporters.md, docs/controller-skins.md)
foreach(_key SUPPORTER SKIN PROOF)
	file(STRINGS "${CTMOBILE_ROOT}/CMakeLists.txt" _ct_key_line REGEX "set\\(PSRPT_${_key}_PUBKEY \"[^\"]*\"")
	string(REGEX MATCH "\"[^\"]*\"" _ct_key "${_ct_key_line}")
	string(REPLACE "\"" "" _ct_key "${_ct_key}")
	set(CTMOBILE_${_key}_PUBKEY "${_ct_key}")
endforeach()

# The project's relay for supporters, as the desktop app knows it (gui/CMakeLists.txt): hosting through it
foreach(_relay ADDRESS IDENTITY)
	file(STRINGS "${CTMOBILE_ROOT}/gui/CMakeLists.txt" _ct_relay_line REGEX "set\\(PSRPT_RELAY_${_relay} \"[^\"]*\"")
	string(REGEX MATCH "\"[^\"]*\"" _ct_relay "${_ct_relay_line}")
	string(REPLACE "\"" "" _ct_relay "${_ct_relay}")
	set(CTMOBILE_RELAY_${_relay} "${_ct_relay}")
endforeach()

# The co-play library: no tests, no simulator, no relay of one's own; the WebRTC side for friends in
# a web browser while hosting (libdatachannel, fetched and built in, with OpenSSL for its encryption)
option(CTMOBILE_WEB "Friends in a web browser while hosting (libdatachannel)" ON)
set(COPLAY_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(COPLAY_ENABLE_SIM OFF CACHE BOOL "" FORCE)
set(COPLAY_ENABLE_WEB ${CTMOBILE_WEB} CACHE BOOL "" FORCE)
set(COPLAY_ENABLE_RELAY OFF CACHE BOOL "" FORCE)
if(CTMOBILE_WEB)
	find_package(OpenSSL REQUIRED) # libdatachannel's DTLS
endif()
if(NOT TARGET coplay)
	add_subdirectory("${CTMOBILE_ROOT}/coplay" "${CMAKE_CURRENT_BINARY_DIR}/coplay")
endif()

# Opus (BSD), for the game's sound
if(CTMOBILE_SYSTEM_OPUS)
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(OPUS REQUIRED IMPORTED_TARGET opus)
	set(CTMOBILE_OPUS PkgConfig::OPUS)
else()
	include(FetchContent)
	set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
	set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
	set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
	set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(opus
		URL https://downloads.xiph.org/releases/opus/opus-1.5.2.tar.gz
		URL_HASH SHA256=65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1)
	FetchContent_MakeAvailable(opus)
	set(CTMOBILE_OPUS opus)
endif()

# One's own PS5 or PS4 (the console library, lib/, as the desktop app builds it): needs protoc and
# Python's protobuf on the building machine, the submodules third-party/curl, nanopb, jerasure and
# gf-complete, and fetches json-c and miniupnpc
option(CTMOBILE_CONSOLE "One's own PS5 and PS4 too (lib/)" ON)
if(CTMOBILE_CONSOLE)
	foreach(_off CHIAKI_ENABLE_TESTS CHIAKI_ENABLE_CLI CHIAKI_ENABLE_GUI CHIAKI_ENABLE_ANDROID CHIAKI_ENABLE_BOREALIS
			CHIAKI_ENABLE_FFMPEG_DECODER CHIAKI_ENABLE_PI_DECODER CHIAKI_LIB_ENABLE_OPUS CHIAKI_ENABLE_SETSU
			CHIAKI_ENABLE_STEAMDECK_NATIVE CHIAKI_ENABLE_STEAM_SHORTCUT CHIAKI_ENABLE_SPEEX CHIAKI_LIB_ENABLE_MBEDTLS
			CHIAKI_USE_SYSTEM_JERASURE CHIAKI_USE_SYSTEM_NANOPB CHIAKI_USE_SYSTEM_CURL CHIAKI_LIB_OPENSSL_EXTERNAL_PROJECT)
		set(${_off} OFF CACHE STRING "" FORCE)
	endforeach()
	set(CHIAKI_LIB_NO_LIBEVENT ON CACHE BOOL "" FORCE) # hole punching with select(), as on Android
	# PSN's servers (away from home) checked against OpenSSL's default certificates, which the app
	# points at a file of its own (ct_psn_ca_file: SSL_CERT_FILE): a phone has none where curl looks
	set(CURL_CA_BUNDLE "none" CACHE STRING "" FORCE)
	set(CURL_CA_PATH "none" CACHE STRING "" FORCE)
	set(CURL_CA_FALLBACK ON CACHE BOOL "" FORCE)
	set(CHIAKI_LIB_JSONC_EXTERNAL_PROJECT ON CACHE BOOL "" FORCE)
	set(CHIAKI_LIB_MINIUPNPC_EXTERNAL_PROJECT ON CACHE BOOL "" FORCE)
	list(APPEND CMAKE_MODULE_PATH "${CTMOBILE_ROOT}/cmake")
	find_package(PythonInterp 3 REQUIRED) # nanopb's generator
	find_package(OpenSSL REQUIRED)
	include(JsoncExternalProject)
	include(MiniupnpcExternalProject)
	# The library's version, from the top CMakeLists.txt
	file(STRINGS "${CTMOBILE_ROOT}/CMakeLists.txt" _ct_chiaki_lines REGEX "set\\(CHIAKI_VERSION_(MAJOR|MINOR|PATCH) [0-9]+\\)")
	set(_ct_cv "")
	foreach(_l ${_ct_chiaki_lines})
		string(REGEX MATCH "[0-9]+\\)" _n "${_l}")
		string(REPLACE ")" "" _n "${_n}")
		list(APPEND _ct_cv ${_n})
	endforeach()
	list(GET _ct_cv 0 CHIAKI_VERSION_MAJOR)
	list(GET _ct_cv 1 CHIAKI_VERSION_MINOR)
	list(GET _ct_cv 2 CHIAKI_VERSION_PATCH)
	set(CHIAKI_VERSION "${CHIAKI_VERSION_MAJOR}.${CHIAKI_VERSION_MINOR}.${CHIAKI_VERSION_PATCH}")
	add_definitions(-DCHIAKI_VERSION_MAJOR=${CHIAKI_VERSION_MAJOR} -DCHIAKI_VERSION_MINOR=${CHIAKI_VERSION_MINOR}
		-DCHIAKI_VERSION_PATCH=${CHIAKI_VERSION_PATCH} -DCHIAKI_VERSION=\"${CHIAKI_VERSION}\")
	add_subdirectory("${CTMOBILE_ROOT}/third-party" "${CMAKE_CURRENT_BINARY_DIR}/third-party" EXCLUDE_FROM_ALL)
	add_subdirectory("${CTMOBILE_ROOT}/lib" "${CMAKE_CURRENT_BINARY_DIR}/chiaki" EXCLUDE_FROM_ALL)
endif()

# The keyboard and the mouse as a controller: the desktop app's converter, plain C++
add_library(ctmobile STATIC include/ctmobile.h src/ctmobile.cpp src/ctemotes.cpp src/ctemotes.h src/ctgc.cpp src/ctsearch.h src/ctsearch.cpp src/ctkeypad.cpp src/cthost.cpp src/ctinternal.h
	"${CTMOBILE_ROOT}/gui/src/keymousepad.cpp")
# The DualSense's effects and haptics, and the picture's colours (HDR)
target_sources(ctmobile PRIVATE src/ctfeedback.cpp src/ctvideo.cpp)
# A guest's choices and extras (include/ctguest.h): the touchpad and motion, the controller's extras, sounds
target_sources(ctmobile PRIVATE include/ctguest.h src/ctguest_internal.h src/ctguest.cpp)
# Your game night (ct_night_*): the evening's best moments, coplay's rule (coplay/highlights.h)
target_sources(ctmobile PRIVATE src/ctnight_internal.h src/ctnight.cpp)
# Clips (include/ctclip.h): the last 30 seconds kept, coplay's buffer, file, mix and MP4 (coplay/clip.h)
target_sources(ctmobile PRIVATE include/ctclip.h src/ctclip_internal.h src/ctclip.cpp)
# A streamer's viewer queue while hosting (ctroom.h): coplay's ViewerQueue synced with the queue server
target_sources(ctmobile PRIVATE src/ctqueue_internal.h src/ctqueue.cpp)
target_include_directories(ctmobile PRIVATE "${CTMOBILE_ROOT}/gui/include")

# The companion (include/ctcompanion.h): a phone, a tablet or a second window beside this app (docs/companion.md)
target_sources(ctmobile PRIVATE include/ctcompanion.h src/ctcompanion_internal.h src/ctjson.h src/ctcompanion.cpp src/ctcompanion_state.cpp)

# The room's extras (include/ctroom.h): one's own music to the room, the chat's emoji and link
# previews, the statistics' compact line. The chat's :shortcodes: are the page's own list
# (web/js/friends/chattext.js), so that the apps, the page and the desktop say the same
set(_ct_chat_js "${CTMOBILE_ROOT}/web/js/friends/chattext.js")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_ct_chat_js}")
file(READ "${_ct_chat_js}" _ct_chat)
string(REGEX MATCH "SHORTCODES = {[^}]*}" _ct_codes_block "${_ct_chat}")
string(REGEX MATCHALL "'[^']+': '[^']+'" _ct_codes "${_ct_codes_block}")
list(LENGTH _ct_codes _ct_codes_count)
if(_ct_codes_count LESS 10)
	message(FATAL_ERROR "No :shortcodes: found in ${_ct_chat_js} (SHORTCODES = { ':smile:': '…', … })")
endif()
set(_ct_codes_inc "// Made from web/js/friends/chattext.js when the core is built (mobile/core/CMakeLists.txt)\n")
foreach(_c ${_ct_codes})
	string(REGEX REPLACE "^'([^']+)': '([^']+)'$" "{ \"\\1\", \"\\2\" },\n" _line "${_c}")
	string(APPEND _ct_codes_inc "${_line}")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/ct_shortcodes.inc" CONTENT "${_ct_codes_inc}" @ONLY)
target_sources(ctmobile PRIVATE include/ctroom.h src/ctroom_internal.h src/ctroom_music.cpp src/ctroom_chat.cpp)
# The settings' servers, Recent sessions' look, the Spotify Jam
target_sources(ctmobile PRIVATE src/ctsettings.cpp)
target_include_directories(ctmobile PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
# Going live (include/ctlive.h: the stream's mix and its RTMP or RTMPS sender, OpenSSL) and the stream
# scenes' looks (include/ctlooks.h); the QR code is the desktop's generator (third-party/qrcodegen)
find_package(OpenSSL REQUIRED)
file(GLOB _ct_live_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ctlive*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/ctlooks*.cpp")
target_sources(ctmobile PRIVATE include/ctlive.h ${_ct_live_sources} "${CTMOBILE_ROOT}/third-party/qrcodegen/qrcodegen.cpp")
target_include_directories(ctmobile PRIVATE "${CTMOBILE_ROOT}/third-party/qrcodegen")
target_link_libraries(ctmobile PRIVATE OpenSSL::SSL OpenSSL::Crypto)
if(CTMOBILE_CONSOLE)
	target_sources(ctmobile PRIVATE src/ctconsole.cpp src/ctpsn.cpp src/ctconsole_internal.h src/ctguest_console.cpp)
	target_link_libraries(ctmobile PRIVATE chiaki-lib)
	# Sharing: the router forwards the ports while it runs (UPnP), as the desktop's Network page has it,
	# with the miniupnpc built for the console library
	target_sources(ctmobile PRIVATE "${CTMOBILE_ROOT}/gui/src/coplayupnp.cpp")
	target_include_directories(ctmobile PRIVATE "${MINIUPNPC_PREFIX_INCLUDE_DIR}")
	target_link_libraries(ctmobile PRIVATE libminiupnpc-static)
	target_compile_definitions(ctmobile PRIVATE CTMOBILE_CONSOLE=1)
else()
	target_sources(ctmobile PRIVATE src/ctconsole_none.cpp)
endif()
# The picture's own colours (the desktop's Colour settings), and a decoder on the processor where
# FFmpeg's libavcodec is given: CTMOBILE_FFMPEG, a directory with include/ and lib/ of a build with
# only the H.264 and H.265 decoders (mobile/ios/scripts/build-core.sh makes it for the iOS app)
target_sources(ctmobile PRIVATE src/ctpicture.cpp)
set(CTMOBILE_FFMPEG "" CACHE PATH "FFmpeg (libavcodec, libavutil) for the decoder on the processor")
if(CTMOBILE_FFMPEG)
	target_compile_definitions(ctmobile PRIVATE CTMOBILE_SOFTDEC=1)
	target_include_directories(ctmobile PRIVATE "${CTMOBILE_FFMPEG}/include")
	target_link_libraries(ctmobile PRIVATE "${CTMOBILE_FFMPEG}/lib/libavcodec.a" "${CTMOBILE_FFMPEG}/lib/libavutil.a")
	if(NOT APPLE)
		target_link_libraries(ctmobile PRIVATE m)
	endif()
endif()
if(CTMOBILE_TESTS)
	add_executable(ctpicture-test test/ctpicture_test.cpp)
	target_link_libraries(ctpicture-test PRIVATE ctmobile)
endif()

# Settings › Picture › Rendering and Your screen (include/ctrender.h): the desktop's renderer,
# libplacebo, where CTMOBILE_PLACEBO is a directory with include/ and lib/libplacebo.a of a static
# build (mobile/android/scripts/build-placebo.sh, mobile/ios/scripts/build-core.sh), with the
# desktop's own pictures in between (gui/src/framegen.cpp) and its FSR and FSRCNNX shaders
# (gui/res/shaders) built in. CTMOBILE_PLACEBO_BACKEND: opengl (Android, and the core's test on
# Linux with Mesa), vulkan (iOS: MoltenVK, merged in by build-core.sh). Without it the apps show the
# picture as the system does, whatever the settings say.
target_sources(ctmobile PRIVATE include/ctrender.h src/ctrender.cpp src/ctrender_options.cpp)
set(CTMOBILE_PLACEBO "" CACHE PATH "libplacebo (include/, lib/libplacebo.a) for the renderer")
set(CTMOBILE_PLACEBO_BACKEND "opengl" CACHE STRING "opengl or vulkan")
if(CTMOBILE_PLACEBO)
	target_sources(ctmobile PRIVATE "${CTMOBILE_ROOT}/gui/src/framegen.cpp")
	target_compile_definitions(ctmobile PRIVATE CTMOBILE_PLACEBO=1)
	if(CTMOBILE_PLACEBO_BACKEND STREQUAL "opengl")
		target_compile_definitions(ctmobile PRIVATE CTMOBILE_PLACEBO_GL=1)
	elseif(CTMOBILE_PLACEBO_BACKEND STREQUAL "vulkan")
		target_compile_definitions(ctmobile PRIVATE CTMOBILE_PLACEBO_VULKAN=1)
	endif()
	target_include_directories(ctmobile PRIVATE "${CTMOBILE_PLACEBO}/include")
	target_link_libraries(ctmobile PRIVATE "${CTMOBILE_PLACEBO}/lib/libplacebo.a")
	if(NOT APPLE)
		target_link_libraries(ctmobile PRIVATE m ${CMAKE_DL_LIBS})
		if(NOT ANDROID)
			find_package(Threads REQUIRED)
			target_link_libraries(ctmobile PRIVATE Threads::Threads)
		endif()
	endif()
	# The desktop's spatial shaders as strings: kShaderFsr, kShaderFsrcnnx8, kShaderFsrcnnx16
	set(_ct_shaders_inc "${CMAKE_CURRENT_BINARY_DIR}/generated/ct_render_shaders.inc")
	file(WRITE "${_ct_shaders_inc}" "// Made from gui/res/shaders when the core is built (mobile/core/CMakeLists.txt)\n")
	foreach(_pair "kShaderFsr:FSR.glsl" "kShaderFsrcnnx8:FSRCNNX_x2_8-0-4-1.glsl" "kShaderFsrcnnx16:FSRCNNX_x2_16-0-4-1.glsl")
		string(REPLACE ":" ";" _pair "${_pair}")
		list(GET _pair 0 _name)
		list(GET _pair 1 _file)
		set(_path "${CTMOBILE_ROOT}/gui/res/shaders/${_file}")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_path}")
		file(READ "${_path}" _text)
		file(APPEND "${_ct_shaders_inc}" "static const char ${_name}[] = R\"ctshader(")
		file(APPEND "${_ct_shaders_inc}" "${_text}")
		file(APPEND "${_ct_shaders_inc}" ")ctshader\";\n")
	endforeach()
endif()

target_compile_features(ctmobile PUBLIC cxx_std_17)
set_target_properties(ctmobile PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ctmobile PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(ctmobile PRIVATE CTMOBILE_VERSION="${CTMOBILE_VERSION}"
	CTMOBILE_SUPPORTER_PUBKEY="${CTMOBILE_SUPPORTER_PUBKEY}" CTMOBILE_SKIN_PUBKEY="${CTMOBILE_SKIN_PUBKEY}"
	CTMOBILE_PROOF_PUBKEY="${CTMOBILE_PROOF_PUBKEY}"
	CTMOBILE_RELAY_ADDRESS="${CTMOBILE_RELAY_ADDRESS}" CTMOBILE_RELAY_IDENTITY="${CTMOBILE_RELAY_IDENTITY}")
target_link_libraries(ctmobile PUBLIC coplay PRIVATE ${CTMOBILE_OPUS})

if(CTMOBILE_TESTS)
	add_executable(ctmobile-test test/ctmobile_test.cpp)
	target_link_libraries(ctmobile-test PRIVATE ctmobile coplay ${CTMOBILE_OPUS} ${CMAKE_DL_LIBS}) # dl: Mesa's EGL for the renderer's test
	target_include_directories(ctmobile-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src") # the viewer queue's scanner (ctqueue_internal.h)
	# Going live (an RTMP and RTMPS server in the test), the stream scenes' looks, your game night, clips and the
	# companion: ctlive-test, ctlooks-test, ctnight-test, ctclip-test, ctcompanion-test
	foreach(_t live looks night clip companion)
		if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test/ct${_t}_test.cpp")
			add_executable(ct${_t}-test test/ct${_t}_test.cpp)
			target_link_libraries(ct${_t}-test PRIVATE ctmobile coplay ${CTMOBILE_OPUS} OpenSSL::SSL OpenSSL::Crypto)
			target_include_directories(ct${_t}-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
		endif()
	endforeach()
endif()
