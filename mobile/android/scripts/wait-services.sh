#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Google Play Services update their modules and restart a few times after a fresh boot of the emulator, and
# Android then ends every app with a web view (ours too): waits until they have stayed up for 50 s (at most
# 3 minutes). For mobile.yml's emulator jobs.
last=""; same=0
for _ in $(seq 1 90); do
	p=$(adb shell "pidof com.google.android.gms.persistent; pidof com.google.android.gms" | tr -d '\r' | tr '\n' ' ')
	if [ -n "$p" ] && [ "$p" = "$last" ]; then same=$((same + 1)); else same=0; fi
	last=$p
	[ $same -ge 25 ] && break
	sleep 2
done
echo "Play Services settled ($same)"
