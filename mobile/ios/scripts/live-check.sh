#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Going live on the iPhone, as far as any Mac can try it without a simulator (live-check.swift): the places' rules and
# words (LivePlaces.swift), the browser sources' (LiveSources.swift), and the game decoded and drawn into the wide and
# the upright picture (LiveGame.swift, with the core's own cut).
#
#   live-check.sh [OUT [GAME]]    OUT: a folder for the drawn pictures (PNG); GAME: a file of H.264 (Annex B) to decode too
#   SWIFTC: another compiler (default: xcrun swiftc)
set -euo pipefail
cd "$(dirname "$0")"
core=$(cd ../../core && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/CTCore"
printf 'module CTCore {\n    header "%s/include/ctmobile.h"\n    header "%s/include/ctlive.h"\n    export *\n}\n' "$core" "$core" > "$work/CTCore/module.modulemap"
# What the rest of the core does there: nothing here asks a session for a picture
echo 'extern "C" void ct_live_want_game_keyframe(void) {}' > "$work/rest.cpp"
xcrun clang++ -std=c++17 -O1 ${CXXFLAGS:-} -I "$core/include" -c "$core/src/ctlive_game.cpp" -o "$work/game.o"
xcrun clang++ -std=c++17 -c "$work/rest.cpp" -o "$work/rest.o"
cp live-check.swift "$work/main.swift"
${SWIFTC:-xcrun swiftc} -swift-version 5 -O -I "$work/CTCore" -o "$work/live-check" "$work/main.swift" \
  ../ControlTogether/LivePlaces.swift ../ControlTogether/LiveSources.swift ../ControlTogether/LiveGame.swift "$work/game.o" "$work/rest.o" -lc++
"$work/live-check" "$@"
