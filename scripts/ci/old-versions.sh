#!/bin/bash
# CI entry point: does what is built here still play together with the versions people have?
# Released versions of coplay-sim (coplay/tools/sim.cpp) host and join against the new one:
# directly, at the door, through a meeting point and through the relays that were released.
#
#   scripts/ci/old-versions.sh list              the versions it tests with, one line (for a cache's key)
#   scripts/ci/old-versions.sh get DIR           puts them into DIR, what is there already stays: each
#                                                version's coplay-sim, built from its tag (no release
#                                                carries it), and the relays as they were released
#   scripts/ci/old-versions.sh test DIR BUILD    runs them against BUILD/coplay-sim and
#                                                BUILD/controltogether-relay
#
# For the new ones: cmake -S coplay -B BUILD -G Ninja && cmake --build BUILD --target coplay-sim controltogether-relay
#
# Needs cmake, ninja, OpenSSL's headers, git, curl and php (the meeting point). A test that fails runs once
# more by itself: they go by real clocks, and a loaded build machine can miss one. AT_ONCE says how many
# run at the same time (6); all of them take about a minute and a half then.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
ROOT="$PWD"

# The oldest one it is held to, the first with a relay, and the first whose meeting point keeps a room for its
# host; the last release comes by itself. A release that changes how hosts and guests talk is added here
SIMS="0.5.0 0.7.0 1.4.6"
RELAYS="0.7.0 1.4.6"
# The first version whose coplay-sim can host through a relay
FIRST_RELAY_HOST=0.7.0
RELEASES=https://github.com/Crypto90/ControlTogether
AT_ONCE="${AT_ONCE:-6}"

# The last release that is not what is being built here
last_release() {
	local own
	own="$(git tag --points-at HEAD 2>/dev/null | sed 's/^v//')"
	git ls-remote --tags --refs "$RELEASES" 'v*' | sed 's,.*refs/tags/v,,' | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' \
		| grep -vxF "${own:-none}" | sort -t. -k1,1n -k2,2n -k3,3n | tail -1
}

# Every version once, the last release at the end
sims() {
	local last
	last="$(last_release)"
	[ -n "$last" ] || { echo "error: the releases of $RELEASES could not be listed" >&2; return 1; }
	case " $SIMS " in
		*" $last "*) echo "$SIMS" ;;
		*) echo "$SIMS $last" ;;
	esac
}

# older A B: whether version A came before B
older() {
	[ "$1" != "$2" ] && [ "$(printf '%s\n' "$1" "$2" | sort -t. -k1,1n -k2,2n -k3,3n | head -1)" = "$1" ]
}

get() {
	local dir v src name system arch
	mkdir -p "$1"
	dir="$(cd "$1" && pwd)"
	for v in $(sims); do
		[ -x "$dir/sim-$v" ] && continue
		echo "== coplay-sim $v"
		src="$(mktemp -d)"
		curl -fsSL --retry 3 "$RELEASES/archive/refs/tags/v$v.tar.gz" | tar xz -C "$src" --strip-components 1
		# Without guests in a web browser: the page is always the newest one, and it builds in a minute
		cmake -S "$src/coplay" -B "$src/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCOPLAY_ENABLE_WEB=OFF \
			-DCOPLAY_ENABLE_TESTS=OFF -DCOPLAY_ENABLE_RELAY=OFF > "$src/log" 2>&1 \
			&& cmake --build "$src/build" --target coplay-sim >> "$src/log" 2>&1 || { tail -40 "$src/log" >&2; exit 1; }
		cp "$src/build/coplay-sim" "$dir/sim-$v"
		rm -rf "$src"
	done
	case "$(uname -s)" in Darwin) system=macos ;; *) system=linux ;; esac
	case "$(uname -m)" in aarch64|arm64) arch=arm64 ;; *) arch=x86_64 ;; esac
	for v in $RELAYS; do
		[ -x "$dir/relay-$v" ] && continue
		echo "== the relay $v"
		name="controltogether-relay-$v-$system-$arch"
		older "$v" 0.9.0 && name="psrpt-relay-$v-$system-$arch"
		curl -fsSL --retry 3 -o "$dir/$name" "$RELEASES/releases/download/v$v/$name"
		curl -fsSL --retry 3 -o "$dir/$name.sha256" "$RELEASES/releases/download/v$v/$name.sha256"
		(cd "$dir" && shasum -a 256 -c "$name.sha256")
		chmod 755 "$dir/$name"
		mv "$dir/$name" "$dir/relay-$v"
		rm "$dir/$name.sha256"
	done
}

# ------------------------------------------------------------------ one test

# wait_for FILE PATTERN SECONDS: the first match in a file that somebody is still writing
wait_for() {
	local i found
	for i in $(seq 1 $(($3 * 10))); do
		found="$(grep -oE -e "$2" "$1" 2>/dev/null | head -1 || true)"
		if [ -n "$found" ]; then
			echo "$found"
			return 0
		fi
		sleep 0.1
	done
	return 1
}

# one WAY HOST GUEST RELAY NUMBER: host and guest are the versions ("new": what was built), the way is
# direct, ask (the host lets each one in), refuse, meet (no address in the invite, the meeting point
# finds the host) or relay; named-direct, named-meet and named-relay are the same with an invite that
# names its host (docs/host-proof.md)
one() {
	local way="${1#named-}" host="$2" guest="$3" relay="$4" port=$((PORTS + $5 * 4)) log="$OUT/$5" invite link frames pids="" ok=0 why="" checked=""
	local -a hargs gargs
	rm -rf "$log" && mkdir -p "$log/relay"
	# Longer than a guest tries, a request to the meeting point that hung included; it is stopped once the guest is done
	hargs=(--port "$port" --seconds 40 --stun off --name Mika)
	gargs=(--press --seconds 4 --name Ann --stun off)
	if [ "$way" != "$1" ]; then
		hargs+=(--named)
		checked="The host: checked; the session's keys: its own"
		[ "$way" != relay ] || checked="The host: checked, over an older relay; the session's keys: the invite's"
	fi
	case "$way" in
		ask) hargs+=(--policy ask --admit-after 1) ;;
		refuse) hargs+=(--policy ask --admit-after 1 --refuse) ;;
		meet) hargs+=(--meet "$MEET" --no-address); gargs+=(--meet "$MEET") ;;
		relay)
			"$(bin relay "$relay")" --port $((port + 1)) --web-port 0 --address 127.0.0.1 --data "$log/relay" --open --stun off > "$log/relay.log" 2>&1 &
			pids="$!"
			# Its link under the scheme every version reads
			link="$(wait_for "$log/relay.log" '(psrpt|controltogether)-relay://[^ ]+' 10 | sed 's/^controltogether-relay/psrpt-relay/')" || why="the relay did not start"
			hargs+=(--relay "$link")
			;;
	esac
	if [ -z "$why" ]; then
		"$(bin sim "$host")" host "$ROOT/test/web/clip-sample.h264" "${hargs[@]}" > "$log/host.log" 2>&1 &
		pids="$pids $!"
		invite="$(wait_for "$log/host.log" 'psrpt://[^ ]+' 10)" || why="the host gave no invite"
	fi
	if [ -z "$why" ]; then
		"$(bin sim "$guest")" guest "$invite" "${gargs[@]}" > "$log/guest.log" 2>&1 && ok=1
		if [ "$way" = refuse ]; then
			[ "$ok" = 0 ] && grep -q 'did not let you in' "$log/guest.log" || why="the guest was not told that it was refused"
		else
			# A picture from the first second on, and what the guest presses arrives at the console
			frames="$(grep -oE 'frames [0-9]+' "$log/guest.log" | tail -1 | tr -dc 0-9 || true)"
			if [ "$ok" = 0 ]; then
				why="the guest did not get in"
			elif [ "${frames:-0}" -lt 60 ]; then
				why="only ${frames:-0} pictures"
			elif ! grep -q 'console sees. Cross' "$log/host.log"; then
				why="the guest's controller did not reach the console"
			elif [ -n "$checked" ] && [ "$guest" = new ] && ! grep -qxF "$checked" "$log/guest.log"; then
				why="the guest did not check its host"
			fi
		fi
	fi
	[ -z "$pids" ] || kill $pids 2>/dev/null || true
	wait 2>/dev/null || true
	[ -z "$why" ] || { echo "$why" > "$log/why"; return 1; }
}

# bin sim|relay VERSION
bin() {
	case "$1-$2" in
		sim-new) echo "$NEW/coplay-sim" ;;
		relay-new) echo "$NEW/controltogether-relay" ;;
		*) echo "$OLD/$1-$2" ;;
	esac
}

# slow LOG: says so if it took a guest more than five seconds to get in
slow() {
	local ms
	ms="$(grep -oE 'Connected after [0-9]+' "$1" | tr -dc 0-9 || true)"
	[ "${ms:-0}" -le 5000 ] || echo " (slow: in after $((ms / 1000)) seconds)"
}

# case WAY HOST GUEST RELAY NUMBER: one test, once more if it fails; a line about it
run_case() {
	local text="host $2, guest $3" first
	[ "${1#named-}" = relay ] && text="$text, relay $4"
	if one "$@"; then
		printf 'ok      %-12s %s%s\n' "$1" "$text" "$(slow "$OUT/$5/guest.log")"
		return
	fi
	first="$(cat "$OUT/$5/why")"
	if one "$@"; then
		printf 'ok      %-12s %s (the second time; first: %s)\n' "$1" "$text" "$first"
	else
		# In one piece, however many run at once
		{
			printf 'FAILED  %-12s %s: %s\n' "$1" "$text" "$(cat "$OUT/$5/why")"
			for f in relay host guest; do
				[ -s "$OUT/$5/$f.log" ] && tail -15 "$OUT/$5/$f.log" | sed "s/^/          $f: /"
			done
			true
		} > "$OUT/$5/said"
		cat "$OUT/$5/said"
		touch "$OUT/failed"
	fi
}

test_all() {
	local v r n=0 way
	OLD="$(cd "$1" && pwd)"
	NEW="$(cd "$2" && pwd)"
	OUT="$(mktemp -d)"
	PORTS=$((20000 + RANDOM % 20000))
	export OLD NEW OUT PORTS
	# The meeting point as it goes onto a server
	mkdir "$OUT/meet"
	PSRPT_MEET_DIR="$OUT/meet" php -S "127.0.0.1:$PORTS" -t server/meeting-point > "$OUT/meet.log" 2>&1 &
	local php=$!
	trap "kill $php 2>/dev/null; wait $php 2>/dev/null || true; rm -rf '$OUT'" EXIT
	export MEET="http://127.0.0.1:$PORTS/psrpt_meet.php"
	for v in $(seq 1 50); do
		curl -s -o /dev/null "$MEET" && break
		sleep 0.1
	done
	local tested
	tested="$(cd "$OLD" && ls -d sim-* | sed 's/^sim-//' | sort -t. -k1,1n -k2,2n -k3,3n)"
	echo "New against: $(echo $tested); relays: $RELAYS"
	{
		for v in $tested; do
			for way in direct ask refuse meet; do
				echo "$way new $v -"
				echo "$way $v new -"
			done
		done
		for r in $RELAYS new; do
			[ "$r" = new ] || echo "relay new new $r"
			for v in $tested; do
				echo "relay new $v $r"
				older "$v" "$FIRST_RELAY_HOST" || echo "relay $v new $r"
			done
		done
		for v in new $tested; do
			echo "named-direct new $v -"
			echo "named-meet new $v -"
			for r in $RELAYS new; do
				echo "named-relay new $v $r"
			done
		done
	} | while read -r line; do
		n=$((n + 1))
		echo "$line $n"
	done > "$OUT/cases"
	xargs -P "$AT_ONCE" -L 1 "$ROOT/scripts/ci/old-versions.sh" case < "$OUT/cases"
	if [ -e "$OUT/failed" ]; then
		echo "error: what is built here does not get along with a released version" >&2
		exit 1
	fi
	echo "$(wc -l < "$OUT/cases" | tr -d ' ') tests, all passed"
}

case "${1:-}" in
	list) echo "sims $(sims) relays $RELAYS" ;;
	get) get "${2:?a folder}" ;;
	test) test_all "${2:?the folder with the released versions}" "${3:?the new build}" ;;
	case) shift; run_case "$@" ;;
	*) sed -n '2,17p' "$0"; exit 1 ;;
esac
