#!/bin/bash
# Checks psrpt_meet.php against the rules the app relies on.
#
#   server/meeting-point/selftest.sh                  starts PHP's built-in server and tests the file next to this script
#   server/meeting-point/selftest.sh https://...      tests a meeting point that is already installed
#
# Needs curl, and php for the first form. Leaves nothing behind on an installed
# meeting point but notes in rooms with random names, which expire in half a minute, and their
# files, which are swept after ten.

set -u
here="$(cd "$(dirname "$0")" && pwd)"
url="${1:-}"
server_pid=""
store=""

cleanup() {
	[ -n "$server_pid" ] && kill "$server_pid" 2>/dev/null
	[ -n "$store" ] && rm -rf "$store"
}
trap cleanup EXIT

if [ -z "$url" ]; then
	port=$((20000 + RANDOM % 20000))
	store="$(mktemp -d)"
	PSRPT_MEET_DIR="$store" php -S "127.0.0.1:$port" -t "$here" >/dev/null 2>&1 &
	server_pid=$!
	url="http://127.0.0.1:$port/psrpt_meet.php"
	for _ in $(seq 1 50); do
		curl -s -o /dev/null "$url" && break
		sleep 0.1
	done
fi

failed=0
checks=0
check() { # description, expected, actual
	checks=$((checks + 1))
	if [ "$2" != "$3" ]; then
		failed=$((failed + 1))
		printf 'FAILED: %s\n  expected: %s\n  got:      %s\n' "$1" "$2" "$3"
	fi
}

# What an app would send. Prints the status and the answer's lines, joined by "|".
post() { # room id role note [version] [token]
	curl -s -m 10 -w '\n%{http_code}' --data "v=${5:-1}&room=$1&id=$2&role=$3&note=$4${6:+&token=$6}" "$url" \
		| awk 'NF { if (n++) printf "|"; printf "%s", $0 }'
}
room() { head -c 16 /dev/urandom | base64 | tr '+/' '-_' | tr -d '=\n'; }

a="$(room)"
b="$(room)"
host=00000000000000a1
guest=00000000000000b1
guest2=00000000000000b2
# Notes as long as the shortest sealed one: nothing shorter opens a room
long() { printf '%-48s' "$1" | tr ' ' _; }
h1="$(long HOSTNOTE1)"
h2="$(long HOSTNOTE2)"
g1="$(long GUESTNOTE1)"
g2="$(long GUESTNOTE2)"
answers="$(long ANSWERS)"

# Somebody looking with a browser gets a friendly 200, not an error a proxy would count
check "GET is answered with 200" "200" "$(curl -s -m 10 -o /dev/null -w '%{http_code}' "$url")"
check "GET says what this is" "psrpt-meet 1" "$(curl -s -m 10 "$url" | head -1)"

# The host leaves its note; nobody else is there yet
check "host alone" "psrpt-meet 1|poll 3000|200" "$(post "$a" $host h $h1)"
# The guest finds it, and the host finds the guest's
check "guest sees the host" "psrpt-meet 1|poll 3000|note $h1|200" "$(post "$a" $guest g $g1)"
check "host sees the guest" "psrpt-meet 1|poll 3000|note $g1|200" "$(post "$a" $host h $h1)"
# Guests do not get each other's notes
check "guests do not see each other" "psrpt-meet 1|poll 3000|note $h1|200" "$(post "$a" $guest2 g $g2)"
check "host sees both guests" "psrpt-meet 1|poll 3000|note $g1|note $g2|200" "$(post "$a" $host h $h1)"
# A new note replaces the sender's old one
check "a note is replaced" "psrpt-meet 1|poll 3000|note $h2|200" "$(post "$a" $host h $h2 >/dev/null; post "$a" $guest g $g1)"
# An empty note removes it
check "a note is removed" "psrpt-meet 1|poll 3000|note $g2|200" "$(post "$a" $guest g '' >/dev/null; post "$a" $host h $h2)"
# Another room knows nothing of this
check "rooms are apart" "psrpt-meet 1|poll 3000|200" "$(post "$b" $guest g $g1)"
check "an empty room stays empty" "psrpt-meet 1|poll 3000|200" "$(post "$(room)" $guest g '')"

# Never more than ten guests' notes in a room: the oldest go
c="$(room)"
for i in 01 02 03 04 05 06 07 08 09 10 11 12; do post "$c" "00000000000000$i" g "$(long "G$i")" >/dev/null; done
check "at most ten guests per room" "10" "$(post "$c" $host h $h1 | tr '|' '\n' | grep -c '^note ')"
check "the oldest guests made room" "0" "$(post "$c" $host h $h1 | tr '|' '\n' | grep -c -e '^note G01_' -e '^note G02_')"

# A host that shows a token has its room to itself: no other host is let in, pushes its note out,
# takes it away or sees who wants to join
t1=0123456789abcdef0123456789abcdef
t2=fedcba9876543210fedcba9876543210
other=00000000000000c1
e="$(room)"
check "a host with a token" "psrpt-meet 1|poll 3000|200" "$(post "$e" $host h $h1 1 $t1)"
post "$e" $guest g $g1 >/dev/null
check "another host is told the room is taken" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$e" $other h $h2 1 $t2)"
check "one without a token too" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$e" $other h $h2)"
check "knowing the host's id does not help" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$e" $host h $h2)"
check "nor does looking without a note" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$e" $other h '')"
check "nor taking the note away" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$e" $host h '')"
post "$e" $host g '' >/dev/null
check "guests find the host that was there" "psrpt-meet 1|poll 3000|note $h1|200" "$(post "$e" $guest g $g1)"
check "the host sees its guest" "psrpt-meet 1|poll 3000|note $g1|200" "$(post "$e" $host h $h1 1 $t1)"
check "the host restarted, with its token" "psrpt-meet 1|poll 3000|note $g1|200" "$(post "$e" $other h $h2 1 $t1)"
check "a token that is none" "psrpt-meet 1|error malformed request|400" "$(post "$e" $host h $h1 1 nonsense)"
# An app from before the tokens keeps its place, with its second note under the next id
e="$(room)"
post "$e" $host h $h1 >/dev/null
post "$e" 00000000000000a2 h $answers >/dev/null
post "$e" $other h $h2 1 $t1 >/dev/null
check "a third host finds no place" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$e" 00000000000000d1 h $h2 1 $t2)"
check "an older app's host is not pushed out" "psrpt-meet 1|poll 3000|note $h1|note $answers|note $h2|200" "$(post "$e" $guest g $g1)"
check "and is not locked out" "psrpt-meet 1|poll 3000|note $g1|200" "$(post "$e" $host h $h1)"
check "looking without a note shows nobody" "psrpt-meet 1|poll 3000|200" "$(post "$e" 00000000000000d1 h '')"

# What is not a request of the app
check "a room that is too short" "psrpt-meet 1|error malformed request|400" "$(post short $host h $h1)"
check "an id that is no hex number" "psrpt-meet 1|error malformed request|400" "$(post "$a" 'zzzzzzzzzzzzzzzz' h $h1)"
check "a role that does not exist" "psrpt-meet 1|error malformed request|400" "$(post "$a" $host x $h1)"
check "a note with other characters" "psrpt-meet 1|error malformed request|400" "$(post "$a" $host h 'a.b')"
check "a note too short for a sealed one opens no room" "psrpt-meet 1|error malformed request|400" "$(post "$(room)" $host h HOSTNOTE)"
check "a note that is too long" "psrpt-meet 1|error malformed request|400" "$(post "$a" $host h "$(head -c 1025 /dev/zero | tr '\0' 'A')")"
check "the longest note is fine" "200" "$(post "$b" $host h "$(head -c 1024 /dev/zero | tr '\0' 'A')" | tr '|' '\n' | tail -1)"
check "a room name cannot leave the folder" "psrpt-meet 1|error malformed request|400" "$(post '../../../../etc/passwd/x' $host h $h1)"
check "a later version is told so, without an error status" "200" "$(post "$a" $host h $h1 2 | tr '|' '\n' | tail -1)"
check "a later version gets an error line" "1" "$(post "$a" $host h $h1 2 | tr '|' '\n' | grep -c '^error ')"

if [ -n "$store" ]; then
	# Nothing of what was sent became a file name, and nothing lies outside the folder
	check "files are named after a hash" "0" "$(ls "$store" | grep -v '^limits$' | grep -vc -E '^[0-9a-f]{64}\.room$')"
	# Notes expire: with a lifetime of 12 s (the shortest, four visits of a host) a
	# note that is 20 s old is gone. The file's content is aged by hand to avoid waiting.
	older() { # room, seconds, and how much longer its host was there
		php -r '$f = $argv[1] . "/" . hash("sha256", $argv[2]) . ".room"; $e = json_decode(file_get_contents($f), true);
			foreach ($e as $i => $_) { $e[$i]["t"] -= $argv[3]; if (isset($e[$i]["since"])) { $e[$i]["since"] -= $argv[3] + $argv[4]; } }
			file_put_contents($f, json_encode($e));' "$store" "$1" "$2" "${3:-0}"
	}
	d="$(room)"
	post "$d" $host h "$(long OLDNOTE)" 1 $t1 >/dev/null
	older "$d" 60 900
	check "an old note is forgotten" "psrpt-meet 1|poll 3000|200" "$(post "$d" $guest g $g1)"
	check "the room is still the host's" "psrpt-meet 1|poll 3000|taken 1|200" "$(post "$d" $other h $h2 1 $t2)"
	older "$d" 600
	check "but not for ever" "psrpt-meet 1|poll 3000|200" "$(post "$d" $other h $h2 1 $t2)"
fi

# Not a check, but good to know: can a web page use this meeting point? It can if
# an answer carries exactly one "Access-Control-Allow-Origin" (see README.md).
cors="$(curl -s -m 10 -D - -o /dev/null -H 'Origin: https://example.org' --data "v=1&room=$(room)&id=$guest&role=g&note=" "$url" \
	| tr -d '\r' | grep -i -c '^access-control-allow-origin:')"
case "$cors" in
	1) echo "Friends in a web browser can use this meeting point." ;;
	0) echo "Note: friends in a web browser cannot use this meeting point: its answers carry no Access-Control-Allow-Origin header (set PSRPT_MEET_CORS, see README.md). The app is not affected." ;;
	*) echo "Note: friends in a web browser cannot use this meeting point: its answers carry $cors Access-Control-Allow-Origin headers, and more than one counts as none. Leave PSRPT_MEET_CORS empty if the web server adds the header. The app is not affected." ;;
esac

echo "$checks checks, $failed failed ($url)"
[ "$failed" -eq 0 ]
