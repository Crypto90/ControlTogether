#!/bin/bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The emulator test's check of Settings › Picture's renderer (mobile.yml): three screenshots of the
# same still picture (SMPTE bars), joined with the Fast preset (the picture as the system shows it),
# with High quality (drawn by libplacebo) and with Fast and Your screen's brightness curve on Linear
# (drawn by libplacebo for a screen it is told is linear). The middle of the game picture in each,
# its mean brightness (0 to 255) by ffmpeg: High quality keeps it, Linear darkens it.
#
#   render-check.sh fast.png high-quality.png linear.png
set -euo pipefail

mean() {
	ffmpeg -loglevel error -i "$1" \
		-vf "crop=iw/2:ih/8:iw/4:ih*7/16,format=gray,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=-" -f null - \
		| sed -nE 's/.*YAVG=([0-9.]+).*/\1/p' | head -1
}

fast="$(mean "$1")"
hq="$(mean "$2")"
linear="$(mean "$3")"
echo "The middle of the picture, its mean brightness: Fast $fast, High quality $hq, Fast for a linear screen $linear"
awk -v f="$fast" -v h="$hq" -v l="$linear" 'BEGIN {
	if (f == "" || h == "" || l == "") { print "A screenshot could not be read"; exit 1 }
	if (f < 20) { print "The picture is (nearly) black with Fast"; exit 1 }
	d = h - f; if (d < 0) d = -d
	if (d > 10) { print "High quality changed the brightness by " d " (at most 10)"; exit 1 }
	if (l > f - 15) { print "Linear did not darken the picture (by at least 15)"; exit 1 }
	print "As on the desktop: High quality keeps the brightness, a linear screen darkens the picture."
}'
