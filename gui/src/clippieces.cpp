// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "clippieces.h"

coplay::ClipBuffer &ClipPieces()
{
	static coplay::ClipBuffer buffer;
	return buffer;
}
