#!/bin/bash
# Makes the Android app's signing key once and hands it to GitHub Actions, so that every APK the
# Mobile and Build workflows make is signed with it (mobile/README.md, "Updates and signing").
# Android installs a new version over the one there only when both are signed with the same key:
# with it the app updates itself, without it every user has to uninstall first.
#
#   scripts/android-signing-key.sh [KEYSTORE]
#
# KEYSTORE is where the key is kept, ~/ControlTogether-android.jks unless given. If the file is there
# already, it is uploaded again (for example after the secrets were removed), not replaced.
#
# Run it yourself, in a terminal: it asks for the keystore's password (twice, nothing is shown) and
# never prints the password or the key. It needs:
#   - keytool, from a JDK (Android Studio's own works, or: brew install openjdk@17)
#   - gh, signed in to an account that may change the repository's secrets (gh auth login)
#
# It sets these secrets of the repository (REPO, Crypto90/ControlTogether unless given):
#   CT_ANDROID_KEYSTORE_BASE64    the keystore, base64
#   CT_ANDROID_KEYSTORE_PASSWORD  its password
#   CT_ANDROID_KEY_ALIAS          the key's name in it
#   CT_ANDROID_KEY_PASSWORD       the key's password (the same: a PKCS12 keystore has one)
set -euo pipefail

REPO="${REPO:-Crypto90/ControlTogether}"
ALIAS="${CT_ANDROID_KEY_ALIAS:-controltogether}"
DEFAULT="$HOME/ControlTogether-android.jks"

say() { printf '%s\n' "$*"; }
fail() { printf 'Stopped: %s\n' "$*" >&2; exit 1; }

# keytool: from JAVA_HOME, Android Studio, macOS' java_home, or the PATH (macOS has a stand-in
# /usr/bin/keytool that only says no Java is installed, so each is tried once)
find_keytool() {
	local candidates=()
	[ -n "${JAVA_HOME:-}" ] && candidates+=("$JAVA_HOME/bin/keytool")
	candidates+=("/Applications/Android Studio.app/Contents/jbr/Contents/Home/bin/keytool")
	if [ -x /usr/libexec/java_home ]; then
		local home
		home="$(/usr/libexec/java_home 2>/dev/null || true)"
		[ -n "$home" ] && candidates+=("$home/bin/keytool")
	fi
	command -v keytool >/dev/null 2>&1 && candidates+=("$(command -v keytool)")
	local k
	for k in "${candidates[@]}"; do
		if [ -x "$k" ] && "$k" -help >/dev/null 2>&1; then
			printf '%s' "$k"
			return 0
		fi
	done
	return 1
}

KEYTOOL="$(find_keytool)" || fail "no keytool found. Install a JDK (brew install openjdk@17, or Android Studio) and run this again."
command -v gh >/dev/null 2>&1 || fail "gh is not installed (brew install gh)."
gh auth status >/dev/null 2>&1 || fail "gh is not signed in: run gh auth login, then this again."
gh secret list -R "$REPO" >/dev/null 2>&1 || fail "gh cannot read the secrets of $REPO: sign in with an account that may change them."

KEYSTORE="${1:-}"
if [ -z "$KEYSTORE" ]; then
	read -r -p "Where to keep the key [$DEFAULT]: " KEYSTORE
	KEYSTORE="${KEYSTORE:-$DEFAULT}"
fi
case "$KEYSTORE" in "~/"*) KEYSTORE="$HOME/${KEYSTORE#"~/"}" ;; esac

# The password, read without showing it, kept in this script's environment only for keytool's
# -storepass:env (never on a command line, where other programs could see it)
ask_password() {
	local again
	while true; do
		read -r -s -p "$1: " CT_PW; printf '\n'
		if [ "${#CT_PW}" -lt 6 ]; then say "At least 6 characters, please."; continue; fi
		[ "${2:-}" = "once" ] && break
		read -r -s -p "The same once more: " again; printf '\n'
		[ "$CT_PW" = "$again" ] && break
		say "They differ, once more."
	done
	export CT_PW
}

if [ -e "$KEYSTORE" ]; then
	say "$KEYSTORE is there already: it is uploaded again, not replaced."
	ask_password "Its password" once
	"$KEYTOOL" -list -keystore "$KEYSTORE" -storepass:env CT_PW -alias "$ALIAS" >/dev/null 2>&1 \
		|| fail "that password does not open $KEYSTORE, or it has no key named $ALIAS (CT_ANDROID_KEY_ALIAS=<name> to name another)."
else
	mkdir -p "$(dirname "$KEYSTORE")"
	say "A new key for the Android app, kept in $KEYSTORE."
	say "Choose a strong password and keep it with the file: both are needed for every release."
	ask_password "Password for the keystore"
	# RSA 4096, valid for about 80 years: an app's key cannot be changed later without every user reinstalling
	(umask 077 && "$KEYTOOL" -genkeypair -keystore "$KEYSTORE" -storetype PKCS12 -alias "$ALIAS" \
		-keyalg RSA -keysize 4096 -validity 29200 -dname "CN=ControlTogether, O=ControlTogether" \
		-storepass:env CT_PW -keypass:env CT_PW >/dev/null 2>&1) \
		|| { rm -f "$KEYSTORE"; fail "keytool could not make the key."; }
	chmod 600 "$KEYSTORE"
fi

say "Uploading to the secrets of $REPO..."
base64 < "$KEYSTORE" | tr -d '\n' | gh secret set CT_ANDROID_KEYSTORE_BASE64 -R "$REPO" >/dev/null
printf '%s' "$CT_PW" | gh secret set CT_ANDROID_KEYSTORE_PASSWORD -R "$REPO" >/dev/null
printf '%s' "$CT_PW" | gh secret set CT_ANDROID_KEY_PASSWORD -R "$REPO" >/dev/null
printf '%s' "$ALIAS" | gh secret set CT_ANDROID_KEY_ALIAS -R "$REPO" >/dev/null

# The certificate's fingerprint is public (every APK shows it), handy to compare with a build's log
FINGERPRINT="$("$KEYTOOL" -list -v -keystore "$KEYSTORE" -alias "$ALIAS" -storepass:env CT_PW 2>/dev/null | grep -m1 "SHA256:" || true)"
unset CT_PW

say ""
say "Done. The next Mobile or Build run signs the APK with this key."
[ -n "$FINGERPRINT" ] && say "Its certificate:$FINGERPRINT"
say ""
say "BACK IT UP NOW: copy $KEYSTORE and its password somewhere safe besides this Mac"
say "(a password manager, an encrypted USB stick). GitHub never gives the secrets back."
say "If the file or the password is lost, no new version can install over the app any more:"
say "everybody would have to uninstall ControlTogether and install it again."
