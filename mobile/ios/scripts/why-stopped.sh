#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# After a failed simulator job (mobile.yml): the app's last crash reports and what the simulator's log says of it.
for f in $(ls -t ~/Library/Logs/DiagnosticReports/ControlTogether* 2>/dev/null | head -2); do echo "== $f"; head -c 12000 "$f"; echo; done
xcrun simctl spawn booted log show --last 15m --style compact \
	--predicate 'process == "ControlTogether" AND (messageType == fault OR messageType == error OR eventMessage CONTAINS[c] "exception" OR eventMessage CONTAINS[c] "assert")' | tail -60 || true
