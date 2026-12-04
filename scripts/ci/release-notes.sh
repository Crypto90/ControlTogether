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
REPO="${GITHUB_REPOSITORY:-Crypto90/ControlTogether}"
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
row "Windows 10 / 11 (64-bit)" "ControlTogether-$VERSION-windows-x64-setup.exe" "Run it: installs for you alone, with an entry in the Start menu" "$@"
row "Windows 10 / 11 (64-bit), without installing" "ControlTogether-$VERSION-windows-x64.zip" "Unzip, run \`PSRemotePlayTogether.exe\`" "$@"
row "macOS 15 or newer (Apple silicon)" "ControlTogether-$VERSION-macos-arm64.dmg" "Open, drag the app to Applications" "$@"
row "Linux x86_64" "ControlTogether-$VERSION-linux-x86_64.AppImage" "\`chmod +x\`, then run it" "$@"
row "Linux arm64" "ControlTogether-$VERSION-linux-aarch64.AppImage" "\`chmod +x\`, then run it" "$@"
if ls "$@" 2>/dev/null | grep -q '/PSRemotePlayTogether-'; then
	echo
	echo "The files named \`PSRemotePlayTogether-$VERSION-…\` are the same ones under the project's name before 0.9.0: apps from then find their update by it."
fi

# The apps for phones, tablets and TVs: only when this release has them (the APK only when the
# repository has the Android signing key, mobile/README.md "Updates and signing")
APK="ControlTogether-$VERSION-android.apk"
IPA="ControlTogether-$VERSION-ios-unsigned.ipa"
if have "$APK" "$@" || have "$IPA" "$@"; then
	echo
	echo "### Phones, tablets and TVs"
	echo
	echo "ControlTogether as an app of its own on Android and on iPhone and iPad: join a friend's session, play your own PS5, PS4 or game computer, and host from the phone, with friends, chat, voice and webcams. Not in a store yet. The apps keep in step with the one for computers: everybody in a session needs the same version, on a phone too."
	echo
	echo "| System | File | How to install |"
	echo "| --- | --- | --- |"
	if have "$APK" "$@"; then
		echo "| Android 7 or newer: phones and tablets | [\`$APK\`]($BASE/$APK) | Download it on the device and open it. Android asks once to let your browser or files app install apps: allow it. Later updates come in the app, under **Settings › Updates** |"
		echo "| Fire TV and Android TV | the same APK | Install the **Downloader** app (Amazon Appstore, Google Play), allow it to install apps, and enter the address \`controltogether.com/tv\` |"
		echo "| AYN Thor | the same APK | As on a phone, with its second screen: the game on one, the chat on the other |"
	fi
	if have "$IPA" "$@"; then
		echo "| iPhone and iPad, iOS 16 or newer | [\`$IPA\`]($BASE/$IPA) | The IPA is unsigned: install it with **AltStore** or **Sideloadly** and a free Apple ID. It has to be signed again every 7 days; the App Store comes later |"
	fi
	echo
	echo "Step by step, for each kind of device: [mobile/README.md]($SERVER/$REPO/blob/v$VERSION/mobile/README.md#installing-them)."
fi

# The game computer alone, for a Steam Deck or another Linux computer: only when this release has it
host_rows="$(
	row "SteamOS, Linux x86_64 (Steam Deck, Steam Machine, PCs)" "controltogether-host-$VERSION-linux-x86_64.AppImage" "\`chmod +x\`, then \`./controltogether-host-$VERSION-linux-x86_64.AppImage install\`" "$@"
	row "Linux arm64" "controltogether-host-$VERSION-linux-aarch64.AppImage" "\`chmod +x\`, then \`./controltogether-host-$VERSION-linux-aarch64.AppImage install\`" "$@"
)"
if [ -n "$host_rows" ]; then
	echo
	echo "### A game computer: controltogether-host alone, for SteamOS and Linux"
	echo
	echo "To play on a Steam Deck, a Steam Machine or a Linux PC from another computer, as on a console, it runs \`controltogether-host\`. It comes with every download of the app; on SteamOS and Linux it also comes on its own, much smaller than the app, and then updates itself. In Desktop Mode, in Konsole (or any terminal), for you alone and without sudo:"
	echo
	if have "install-controltogether-host.sh" "$@"; then
		echo '```bash'
		echo "curl -fsSL $SERVER/$REPO/releases/latest/download/install-controltogether-host.sh | bash"
		echo '```'
		echo
		echo "It downloads the file below for your processor, checks its sum, keeps it at \`~/.local/share/psrpt-host/psrpt-host.AppImage\` and starts it with your login. Or by hand:"
		echo
	fi
	echo "| System | File | How to start |"
	echo "| --- | --- | --- |"
	echo "$host_rows"
	echo
	if ls "$@" 2>/dev/null | grep -q -e '/psrpt-host-' -e '/install-psrpt-host\.sh$'; then
		echo "It was called \`psrpt-host\` before 0.9.0. The files named \`psrpt-host-$VERSION-…\` and \`install-psrpt-host.sh\` are the same ones under that name: game computers of then find their update by it, and the install command of then still works."
		echo
	fi
	echo "Then pair your app with it: [docs/game-computer.md]($SERVER/$REPO/blob/v$VERSION/docs/game-computer.md)."
fi

# The relay for a server of one's own: only when this release has it
relay_rows="$(
	row "Linux x86_64 (any distribution)" "controltogether-relay-$VERSION-linux-x86_64" "\`chmod +x\`, then run it" "$@"
	row "Linux arm64 (Raspberry Pi 4/5, ARM servers)" "controltogether-relay-$VERSION-linux-arm64" "\`chmod +x\`, then run it" "$@"
	row "Windows 10 / 11 (64-bit)" "controltogether-relay-$VERSION-windows-x64.exe" "Run it in a terminal" "$@"
	row "macOS 15 or newer (Apple silicon)" "controltogether-relay-$VERSION-macos-arm64" "\`chmod +x\`, then run it in Terminal" "$@"
)"
if [ -n "$relay_rows" ]; then
	IMAGE="ghcr.io/$(echo "${REPO%%/*}" | tr "[:upper:]" "[:lower:]")/controltogether-relay"
	echo
	echo "### The relay, for a server of your own"
	echo
	echo "For a host whose upload is too small for everybody: the host sends the game once to a server of theirs, which serves every friend. One file, nothing to install; it prints a link that the host pastes into the app, and takes only hosts with its access keys. Or with Docker: \`docker run -d --name controltogether-relay --restart unless-stopped --network host -v controltogether-relay:/data $IMAGE:$VERSION\`. How to set it up: [docs/relay.md]($SERVER/$REPO/blob/v$VERSION/docs/relay.md)."
	echo
	echo "It was called \`psrpt-relay\` before 0.9.0. A relay set up then stays as it is: put the new file in the place of the old one (its service, user and folder keep their names), or, with Docker, take \`$IMAGE\` (the image under the old name gets no new versions) with the volume you have."
	echo
	echo "| System | File | How to start |"
	echo "| --- | --- | --- |"
	echo "$relay_rows"
fi

# controltogether-pad for CryptoPad: only when this release has it
pad_rows="$(
	row "Windows 10 / 11 (64-bit)" "controltogether-pad-windows.zip" "Unzip next to CryptoPad" "$@"
	row "macOS 15 or newer (Apple silicon)" "controltogether-pad-macos.zip" "Unzip next to CryptoPad" "$@"
	row "Linux x86_64 (any distribution)" "controltogether-pad-linux.zip" "Unzip next to CryptoPad" "$@"
)"
if [ -n "$pad_rows" ]; then
	echo
	echo "### controltogether-pad, for CryptoPad"
	echo
	echo "Plays on a PS5 or PS4, or on a ControlTogether game computer (a Steam Deck, Steam Machine or PC with controltogether-host), in your network with the controller only: [CryptoPad](https://github.com/Crypto90/CryptoPad) starts it to pass a controller of your computer through while it still draws it for OBS. Nothing to start by hand; the files keep their names from release to release. For developers: [docs/pad-helper.md]($SERVER/$REPO/blob/v$VERSION/docs/pad-helper.md)."
	echo
	echo "| System | File | How to start |"
	echo "| --- | --- | --- |"
	echo "$pad_rows"
fi
cat <<'NOTES'

New here? ▶ **[See how it works in under a minute](https://www.youtube.com/watch?v=LBGrxeFblS8)** (YouTube, with sound).

Every file has a `.sha256` next to it. Everybody who uses the app needs the same version. A friend who only wants to join needs no download: the host can send a link that opens in a web browser, and anybody can join a public room at **[play.controltogether.com](https://play.controltogether.com/)**.

The builds are not signed with a paid developer certificate. On macOS the first start is blocked: open **System Settings → Privacy & Security** and choose **Open Anyway**. On Windows, choose **More info → Run anyway** if SmartScreen asks.

**Hosting for friends over the internet:** with most routers there is nothing to set up, host and friends find each other by themselves. If a friend cannot connect, forward UDP port **9410** to your computer in your router (and **9411** for friends who join from a web browser). Friends in the same network or VPN need nothing, and guests open no ports.

---

## ☕ Support the project

If ControlTogether gives you and your friends a good evening, please consider buying me a coffee:

[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-Donate-orange?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/crypto90)

**[controltogether.com](https://controltogether.com/)**, the project's website · powered by [GamerNova.net](https://gamernova.net/) · built on [chiaki-ng](https://github.com/streetpea/chiaki-ng)
NOTES
