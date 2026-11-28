// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_SHAREFRAME_H
#define PSRPT_SHAREFRAME_H

#include "pcsource.h"

/**
 * The frame around what this computer shares, in the app's colours (Windows). Windows' own yellow
 * border is off since 0.9.4 (border-free capture, issue #3); this one glows for a moment when
 * sharing starts and fades, or stays while sharing goes on (the Host page's switch). The others
 * never see it: Windows keeps it out of every capture. Clicks go through it.
 *
 * On macOS and Linux the system shows its own sign that the screen is shared: nothing here.
 */
class ShareFrame
{
	public:
		/** Around the window or the screen of `target`; `keep`: stays until Hide(), else fades after a moment. */
		static void Show(const PcSource::Target &target, bool keep);
		static void Hide();
};

#endif // PSRPT_SHAREFRAME_H
