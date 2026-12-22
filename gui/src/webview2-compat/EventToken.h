// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// WebView2.h asks for "EventToken.h", which mingw-w64 calls eventtoken.h: the same file on Windows, another on Linux
#include <eventtoken.h>
