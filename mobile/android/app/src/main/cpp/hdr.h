// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The HDR picture on Android (hdr.cpp): what the decoder is told about the picture's colours.

#ifndef CT_ANDROID_HDR_H
#define CT_ANDROID_HDR_H

#include <media/NdkMediaFormat.h>

#include <cstdint>
#include <vector>

/**
 * An HDR picture (PQ or HLG, as its parameter sets or the codec say) gets its colours, range and
 * profile into the decoder's format, so that the decoder marks its frames as HDR and the screen
 * shows them as such (Android maps them to SDR on a screen without HDR). True when it is HDR; an SDR
 * picture's format stays as it was.
 */
bool HdrFormat(AMediaFormat *format, int codec, const std::vector<uint8_t> &config);

#endif
