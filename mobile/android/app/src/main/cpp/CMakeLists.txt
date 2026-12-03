# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The app's native part: the co-play guest (mobile/core) behind JNI, and the picture decoded
# with the system's MediaCodec straight onto the screen.

cmake_minimum_required(VERSION 3.22)
project(controltogether CXX C)

# OpenSSL's libcrypto for this ABI, from scripts/build-openssl.sh
if(NOT CT_OPENSSL_ANDROID)
	message(FATAL_ERROR "CT_OPENSSL_ANDROID: run scripts/build-openssl.sh first (see mobile/README.md)")
endif()
set(_ssl "${CT_OPENSSL_ANDROID}/${ANDROID_ABI}")
set(OPENSSL_ROOT_DIR "${_ssl}" CACHE PATH "" FORCE)
set(OPENSSL_INCLUDE_DIR "${_ssl}/include" CACHE PATH "" FORCE)
set(OPENSSL_CRYPTO_LIBRARY "${_ssl}/lib/libcrypto.a" CACHE FILEPATH "" FORCE)
set(OPENSSL_SSL_LIBRARY "${_ssl}/lib/libssl.a" CACHE FILEPATH "" FORCE)
set(OPENSSL_USE_STATIC_LIBS TRUE)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../../../core" ctmobile)

# picture.cpp: the decoder chosen and the picture's own colours (OpenGL ES, the system's EGL and GLESv2);
# jni_settings.cpp: the settings' servers, Recent sessions' look, the Jam, an app's sound as music;
# jni_play.cpp: the session settings (Touchpad from the D-pad, the voice tests, leaving with Rest mode)
# jni_host.cpp: hosting's turns, each their own, chat marks, guests' statistics, the room link
# jni_own.cpp: one's own console and game computer's quality, microphone, waking and Steam
# going live and the stream scenes' looks: live_*.cpp, looks_*.cpp
file(GLOB _ct_live_jni CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/live_*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/looks_*.cpp")
add_library(controltogether SHARED jni.cpp jni_room.cpp jni_settings.cpp jni_play.cpp jni_host.cpp jni_own.cpp hdr.cpp picture.cpp ${_ct_live_jni})
target_link_libraries(controltogether PRIVATE ctmobile android log mediandk dl EGL GLESv2)
