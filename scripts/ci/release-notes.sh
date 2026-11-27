#!/bin/bash
# Prints the notes of a release as Markdown: what is new (the version's section
# of CHANGELOG.md), which file is for which system, and how to support the project.
#
#   scripts/ci/release-notes.sh 1.2.3 [FILE...]
#
# With files given, only those are listed under Downloads.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

VERSION="${1:?usage: $0 VERSION [FILE...]}"
shift || true
REPO="${GITHUB_REPOSITORY:-Crypto90/PSRemotePlayTogether}"
SERVER="${GITHUB_SERVER_URL:-https://github.com}"
BASE="$SERVER/$REPO/releases/download/v$VERSION"

# The lines between "## <version>" and the next "## "
changes="$(awk -v v="## ${VERSION%%-*}" '
	$0 == v { found = 1; next }
	found && /^## / { exit }
	found { print }
' CHANGELOG.md | sed -e '/./,$!d')"

have() {
	[ "$#" -eq 1 ] && return 0  # no file list given: list everything
	local wanted="$1" f
	shift
	for f in "$@"; do
		[ "$(basename "$f")" = "$wanted" ] && return 0
	done
	return 1
}

row() {
	local system="$1" file="$2" how="$3"
	shift 3
	if have "$file" "$@"; then
		echo "| $system | [\`$file\`]($BASE/$file) | $how |"
	fi
}

echo "**Play your games together, from anywhere.** On a PS5 or PS4, a game on your PC or Mac, or an Xbox through its app: everybody plays with a controller of their own, together as one player or, for a game on a PC, each as a player of their own, with voice chat, webcams and an overlay for OBS."
echo
if [ -n "$changes" ]; then
	echo "## What's new"
	echo
	echo "$changes"
	echo
fi
echo "## Downloads"
echo
echo "| System | File | How to start |"
echo "| --- | --- | --- |"
row "Windows 10 / 11 (64-bit)" "PSRemotePlayTogether-$VERSION-windows-x64-setup.exe" "Run it: installs for you alone, with an entry in the Start menu" "$@"
row "Windows 10 / 11 (64-bit), without installing" "PSRemotePlayTogether-$VERSION-windows-x64.zip" "Unzip, run \`PSRemotePlayTogether.exe\`" "$@"
row "macOS 15 or newer (Apple silicon)" "PSRemotePlayTogether-$VERSION-macos-arm64.dmg" "Open, drag the app to Applications" "$@"
row "Linux x86_64" "PSRemotePlayTogether-$VERSION-linux-x86_64.AppImage" "\`chmod +x\`, then run it" "$@"
row "Linux arm64" "PSRemotePlayTogether-$VERSION-linux-aarch64.AppImage" "\`chmod +x\`, then run it" "$@"

# The game computer alone, for a Steam Deck or another Linux computer: only when this release has it
host_rows="$(
	row "SteamOS, Linux x86_64 (Steam Deck, Steam Machine, PCs)" "psrpt-host-$VERSION-linux-x86_64.AppImage" "\`chmod +x\`, then \`./psrpt-host-$VERSION-linux-x86_64.AppImage install\`" "$@"
	row "Linux arm64" "psrpt-host-$VERSION-linux-aarch64.AppImage" "\`chmod +x\`, then \`./psrpt-host-$VERSION-linux-aarch64.AppImage install\`" "$@"
)"
if [ -n "$host_rows" ]; then
	echo
	echo "### A game computer: psrpt-host alone, for SteamOS and Linux"
	echo
	echo "To play on a Steam Deck, a Steam Machine or a Linux PC from another computer, as on a console, it runs \`psrpt-host\`. It comes with every download of the app; on SteamOS and Linux it also comes on its own, much smaller than the app, and then updates itself. In Desktop Mode, in Konsole (or any terminal), for you alone and without sudo:"
	echo
	if have "install-psrpt-host.sh" "$@"; then
		echo '```bash'
		echo "curl -fsSL $SERVER/$REPO/releases/latest/download/install-psrpt-host.sh | bash"
		echo '```'
		echo
		echo "It downloads the file below for your processor, checks its sum, keeps it at \`~/.local/share/psrpt-host/psrpt-host.AppImage\` and starts it with your login. Or by hand:"
		echo
	fi
	echo "| System | File | How to start |"
	echo "| --- | --- | --- |"
	echo "$host_rows"
	echo
	echo "Then pair your app with it: [docs/game-computer.md]($SERVER/$REPO/blob/v$VERSION/docs/game-computer.md)."
fi

# The relay for a server of one's own: only when this release has it
relay_rows="$(
	row "Linux x86_64 (any distribution)" "psrpt-relay-$VERSION-linux-x86_64" "\`chmod +x\`, then run it" "$@"
	row "Linux arm64 (Raspberry Pi 4/5, ARM servers)" "psrpt-relay-$VERSION-linux-arm64" "\`chmod +x\`, then run it" "$@"
	row "Windows 10 / 11 (64-bit)" "psrpt-relay-$VERSION-windows-x64.exe" "Run it in a terminal" "$@"
	row "macOS 15 or newer (Apple silicon)" "psrpt-relay-$VERSION-macos-arm64" "\`chmod +x\`, then run it in Terminal" "$@"
)"
if [ -n "$relay_rows" ]; then
	echo
	echo "### The relay, for a server of your own"
	echo
	echo "For a host whose upload is too small for everybody: the host sends the game once to a server of theirs, which serves every friend. One file, nothing to install; it prints a link that the host pastes into the app, and takes only hosts with its access keys. Or with Docker: \`docker run -d --name psrpt-relay --restart unless-stopped --network host -v psrpt-relay:/data ghcr.io/$(echo "${REPO%%/*}" | tr "[:upper:]" "[:lower:]")/psrpt-relay:$VERSION\`. How to set it up: [docs/relay.md]($SERVER/$REPO/blob/v$VERSION/docs/relay.md)."
	echo
	echo "| System | File | How to start |"
	echo "| --- | --- | --- |"
	echo "$relay_rows"
fi
cat <<'NOTES'

New here? ▶ **[See how it works in under a minute](https://www.youtube.com/watch?v=wh1ecZi3z2U)** (YouTube, with sound).

Every file has a `.sha256` next to it. Everybody who uses the app needs the same version. A friend who only wants to join needs no download: the host can send a link that opens in a web browser, and anybody can join a public room at **[play.gamernova.net](https://play.gamernova.net/)**.

The builds are not signed with a paid developer certificate. On macOS the first start is blocked: open **System Settings → Privacy & Security** and choose **Open Anyway**. On Windows, choose **More info → Run anyway** if SmartScreen asks.

**Hosting for friends over the internet:** with most routers there is nothing to set up, host and friends find each other by themselves. If a friend cannot connect, forward UDP port **9410** to your computer in your router (and **9411** for friends who join from a web browser). Friends in the same network or VPN need nothing, and guests open no ports.

---

## ☕ Support the project

If PSRemotePlayTogether gives you and your friends a good evening, please consider buying me a coffee:

[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-Donate-orange?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/crypto90)

**[psremoteplaytogether.gamernova.net](https://psremoteplaytogether.gamernova.net/)**, the project's website · powered by [GamerNova.net](https://gamernova.net/) · built on [chiaki-ng](https://github.com/streetpea/chiaki-ng)
NOTES
