# Building and releasing ControlTogether

GitHub Actions builds the app for every platform. This page says what gets
built, how to publish a release, and how to reproduce a build on your own
machine.

## What is built

| Platform | Job in `.github/workflows/build.yml` | Result |
| --- | --- | --- |
| Linux x86_64 | "Linux AppImage (x86_64)" | `ControlTogether-<version>-linux-x86_64.AppImage` |
| Linux arm64 | "Linux AppImage (aarch64)", on an arm64 runner | `ControlTogether-<version>-linux-aarch64.AppImage` |
| A game computer alone ([game-computer.md](game-computer.md)), Linux and SteamOS | the same two jobs, after the app's AppImage (`scripts/build-host-appimage.sh`) | `controltogether-host-<version>-linux-x86_64.AppImage`, `controltogether-host-<version>-linux-aarch64.AppImage`: controltogether-host and the PIN's card for Game Mode, without the app |
| The install command for those | "Publish the release", for a tag only (`scripts/ci/host-installer.sh`) | `install-controltogether-host.sh`, with the release's version and the two AppImages' sums written into it, for `curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh \| bash` |
| Windows x64 | "Windows (cross-compiled)" | `ControlTogether-<version>-windows-x64-setup.exe` (an installer, for the user alone) and `ControlTogether-<version>-windows-x64.zip` (the same folder, unzip and run `PSRemotePlayTogether.exe`) |
| macOS (Apple silicon) | "macOS dmg (arm64)", on a macOS 15 runner | `ControlTogether-<version>-macos-arm64.dmg` |
| The relay ([relay.md](relay.md)), Linux | "Relay for Linux (x86_64)" and "(arm64)", in Alpine on a runner of that type | `controltogether-relay-<version>-linux-x86_64`, `controltogether-relay-<version>-linux-arm64`: static, for any distribution |
| The relay, Windows and macOS | a step of the Windows and of the macOS job | `controltogether-relay-<version>-windows-x64.exe`, `controltogether-relay-<version>-macos-arm64`: OpenSSL and the C++ runtime linked in |
| The relay's container image | "Publish the relay's container image", for a tag only, after the release | `ghcr.io/crypto90/controltogether-relay:<version>` and `:latest`, for amd64 and arm64, made of the two Linux files |
| Android: phones, tablets, Android TV, Fire TV, the AYN Thor ([mobile/README.md](../mobile/README.md)) | "Android APK and iOS IPA", for a tag only: `.github/workflows/mobile.yml`'s Android job, called with `release: true` (every push to `mobile` and `main` builds it in the Mobile workflow) | `ControlTogether-<version>-android.apk`, signed with the project's key from the repository's secrets |
| iPhone and iPad | the same job: `mobile.yml`'s iOS job, on a macOS 15 runner | `ControlTogether-<version>-ios-unsigned.ipa`, signed ad hoc only, to carry its entitlements (AltStore or Sideloadly sign it with the user's Apple ID) |

Every file comes with a `.sha256` next to it. The install command's script has a fixed name, so
that `releases/latest/download/install-controltogether-host.sh` is always the latest release's; it only
installs the AppImages of its own release, whose sums it carries. The Linux jobs build controltogether-host's
own AppImage and check it in the container (it starts, with and without `controltogether-host` or
`psrpt-host` in front, `install --print` points the unit at
`~/.local/share/psrpt-host/psrpt-host.AppImage`, the PIN's card draws, no library is missing,
the TLS plugin for its update is there; the app's AppImage takes both words and its
`install --print` starts it with `controltogether-host run`), and check that the install script
made with their own sum is valid `sh`. `scripts/ci/build-relay.sh linux|macos|windows`
builds the relay as the jobs do and runs its tests on the way; its header says how
to run the Linux one in Docker on your own machine.

The relay's container image goes to the GitHub packages of the repository's owner. A new
package there is private: after the first release with the relay under its name of 0.9.0, open
it under **Your profile → Packages → controltogether-relay → Package settings** and make it
public once, so that `docker run ghcr.io/crypto90/controltogether-relay` works for everybody.
(The package `psrpt-relay` of the releases before stays as it is and gets no new versions.) The relay has to speak the
app's protocol: a relay of an older version turns a newer app away with a message saying so
(and the other way round), so its files and image are part of every release.

- **Every push to `main`** builds all four. The results can be downloaded for
  14 days from the run's page (Actions → the run → Artifacts). They are named
  `...-dev-<commit>-...`. A push that only changes documentation builds nothing.
- **Pushing a tag `v<version>`** builds the same and then publishes the release
  of that tag with all files attached, once every platform has built.

## Publishing a release

1. Set the version: `PSRPT_VERSION_*` in the top-level `CMakeLists.txt`, and the same number
   in `web/js/version.js`, which the page for web browsers shows in its stream menu
   (`test/web/version.test.mjs` fails until both say the same).
2. Describe it: add a `## <version>` section at the top of `CHANGELOG.md`. That
   section becomes the "What's new" part of the release notes. Add the version on top of the
   `<releases>` in `gui/net.gamernova.controltogether.appdata.xml` too, with the day and a few
   short lines: Linux software centres (Discover, GNOME Software) and the
   [AppImage catalog](https://appimage.github.io/ControlTogether/) show it. The Linux build
   stops until its newest `<release>` is the version of `CMakeLists.txt`.
3. If QML changed, it has to compile with the Qt of the Windows and Linux builds: those
   builds do not start the app's window. Since 0.9.8 the Linux jobs check it on every build
   ("Checking the QML" in their log, `scripts/ci/build-linux.sh`), so a green run is enough;
   "Checking the QML" below does the same on your own machine.
4. Commit, and make sure the "Build" run of `main` is green.
5. Tag that commit and push the tag:

   ```bash
   git tag v1.0.0
   git push origin v1.0.0
   ```

6. Wait for the "Build" run of the tag. Its last job, "Publish the release",
   creates the release with the notes and every file. The Android APK is among them only
   when the repository has the app's signing key in its secrets (`scripts/android-signing-key.sh`,
   once; see "The apps in a release" below): without it the release goes out without the
   APK, and the "Android APK and iOS IPA" job says so in a warning. The IPA needs no key.
7. Give the apps from before 0.9.0 their update: `scripts/bridge-release.sh <version>`
   publishes copies of the release's files under the old names in the repository under the
   old name ("The repository under the old name" below). It needs `gh` signed in to the
   project's account and about 2.6 GB free while it runs.
8. Post it on [r/ControlTogether](https://www.reddit.com/r/ControlTogether/),
   with the flair **Release**: every release is announced there.

The first release with the apps for phones has more steps on its day: "The apps in a release"
below, and the checklist [mobile/RELEASE-DAY.md](../mobile/RELEASE-DAY.md).

A tag with a hyphen, such as `v1.0.0-rc1`, is published as a pre-release. The
app's update check only offers plain versions, so a pre-release is not
announced to users.

The version in the file names is the tag, and it has to be the version the app
shows in its corner. A tag that says something else than `CMakeLists.txt`
stops the build right away with a message saying so. (`CHIAKI_VERSION_*` next
to it is the version of the chiaki-ng the app is built on and only changes
when a newer chiaki-ng is merged in.)

If a job failed for a reason outside the code (a download that timed out, for
example), re-run it from the run's page. "Publish the release" can be re-run
too: files that are already attached are replaced, not duplicated.

### Checking the QML

A Mac with Homebrew builds against a newer Qt than the Windows and Linux builds (Qt 6.9.3,
`scripts/ci`). QML that only the newer one understands builds everywhere and then fails to
load on Windows and Linux: 0.4.0 to 0.4.2 closed right after starting for that reason.
`scripts/qmlcheck` compiles every QML file of the app with whatever Qt it is built against
and lists what does not compile:

```bash
QT=/path/to/Qt/6.9.3/macos   # for example from: aqt install-qt mac desktop 6.9.3 clang_64 --archives qtbase qtdeclarative qtsvg qtshadertools
cmake -S scripts/qmlcheck -B build/qmlcheck -G Ninja -DCMAKE_PREFIX_PATH=$QT && cmake --build build/qmlcheck
$QT/libexec/rcc -binary gui/src/qml/qml.qrc -o build/qmlcheck/qml.rcc
(cd gui/res && $QT/libexec/rcc -binary resources.qrc -o ../../build/qmlcheck/resources.rcc)
$QT/libexec/rcc -binary gui/src/clipjs.qrc -o build/qmlcheck/clipjs.rcc
DYLD_FRAMEWORK_PATH=$QT/lib QT_PLUGIN_PATH=$QT/plugins QML_IMPORT_PATH=$QT/qml \
  build/qmlcheck/qmlcheck build/qmlcheck/qml.rcc build/qmlcheck/resources.rcc build/qmlcheck/clipjs.rcc
```

It compiles and does not run: what a page reads from the app at run time is not checked.

`scripts/qmlcheck/plaintext.py` reads the same files (it needs Python alone) and names every
`Text` and `Label` whose text is not only words of ours and that does not say how it is read
(`textFormat`). Names, titles and messages come from other people: they are `Text.PlainText`. A text
that needs a bold name or a link is `Text.StyledText` and escapes what goes in
(`gui/include/chattext.h`). Qt's own `Button` or `MenuItem` with such words needs a `contentItem`, as
`C.PillButton` and `C.MenuEntry` have.

### The release notes

`scripts/ci/release-notes.sh <version>` prints them: the version's section of
`CHANGELOG.md`, a table saying which file is for which system, the part "Phones, tablets and
TVs" when the release has the APK or the IPA, the first-start hints, the port a host has to
forward, the Ko-fi link and "Powered by GamerNova.net". Run it locally to see what a release
will say (`scripts/ci/release-notes.sh <version> <files…>` lists only those files).

### What users of older versions see

A moment after it starts, the app asks GitHub for the latest release
(`gui/src/qmlbackend_update.cpp`). If that is newer than the running version,
the start page shows "Update available" and asks whether to look at what is new.
Nothing is downloaded by itself, and **Settings → Updates & logs → Check for updates**
switches the check off. So a new release reaches existing users as soon as its
"Publish the release" job is done.

### Together with released versions

Hosts, guests and relays that people already have go on working with a new version. The job
"Together with released versions" tries it on every build, and a release waits for it: released
versions of `coplay-sim` host and join against the new one, directly, at the door, through a meeting
point, and through released relays and the new one (`scripts/ci/old-versions.sh`, whose head says how
to run it on your own machine). It takes the last release by itself; a version that changed how hosts
and guests talk is added to the list in the script. It does not try browsers and the apps' windows.

### The app updating itself

From 0.5.1 on, **Update and restart** on that page installs the release
(`gui/src/appupdater.cpp`; what can be tried without a network or another
system is in `gui/src/appupdate.cpp` and `test/appupdate.cpp`). For that a
release has to be what the build jobs make it:

- its files named as in the table above, each with its `.sha256` next to it.
  The app takes the file for its system, downloads it and the `.sha256`, and
  installs nothing whose SHA-256 is not the published one (GitHub's own
  `digest` of the file has to agree too, where the release's list has one);
- the Windows zip holding one folder with `PSRemotePlayTogether.exe` in it,
  the dmg holding `ControlTogether.app`.

The app only follows addresses under
`https://github.com/Crypto90/ControlTogether/releases/download/` (and, from
0.9.0 on, the same under the project's old name, see below). The sum
comes from the same release as the file: it catches a download that is broken
or cut short, not a release that was replaced by someone with access to the
repository. Signing releases with a key of the project's own would be the step
after this one.

How a version takes the old one's place:

| System | What happens |
| --- | --- |
| macOS | The app is copied out of the dmg next to the running bundle, the two are swapped by renaming, and the new one is opened once the old one has closed. Not possible while macOS runs the app from a protected copy (never moved since the download) or where the bundle cannot be changed. |
| Windows | The zip is unpacked next to the app's folder with Windows' own `tar.exe`. A script for `cmd` in the temp folder waits for the app to close, swaps the two folders, starts the app and removes the old folder; if the swap fails, the old folder comes back and is started. |
| Linux | The new AppImage replaces the one the app was started from (`$APPIMAGE`), under the new version's name if the old file's name said its version, and is started once the old one has closed. Builds that are no AppImage are not updated this way. |

Where the app cannot replace itself, the page says why and offers the download
page instead.

**A game computer.** controltogether-host's own AppImage (Linux, SteamOS) updates itself
by the same rules (`gui/host/hostupdate.cpp`): it takes
`controltogether-host-<version>-linux-<cpu>.AppImage` of the latest release and its `.sha256`
(one of 0.8.x `psrpt-host-<version>-linux-<cpu>.AppImage`, which every release has too), so a
release without those files leaves game computers on their version. A controltogether-host that
came with the app is updated with the app: on Linux the app's step after the swap moves the
game computer's systemd unit to the new AppImage (`appupdate::AppImageSwapScript()`), on a
Mac controltogether-host starts anew from the new bundle once nobody plays on it, and on Windows the
swap script and the installer stop and start it.

**The Android app** updates itself by the same rules (`mobile/android/app/src/main/java/net/gamernova/controltogether/Updater.kt`):
it takes `ControlTogether-<version>-android.apk` of the latest release and its `.sha256` (GitHub's
digest has to agree too), from the same addresses only, downloads it into its cache and hands it
to Android's PackageInstaller, which asks the user to confirm and replaces the app. A release
without the APK leaves the Android apps on their version (they say a newer version is out for
computers). Android installs it only over a copy signed with the same key, so the release's APK
has to be signed with the project's key (below and `mobile/README.md`, "Updates and signing").

**The iPhone and iPad app** cannot replace itself: iOS installs only what the App Store or a
signing tool puts there. At its start it asks GitHub for the latest release, and when that has a
newer `ControlTogether-<version>-ios-unsigned.ipa` it says so with a link to the release
(`mobile/ios/ControlTogether/SettingsPages.swift`); the user installs it with AltStore or
Sideloadly as the first time.

**Trying it without a release.** `PSRPT_UPDATE_CHECK_URL` makes the app (and controltogether-host)
ask another address than GitHub's for the latest release. If that address is on
this computer (`127.0.0.1`, `localhost` or `::1`), files it names there are followed
too. Serve a JSON file like GitHub's answer (`tag_name`, `body`, and `assets`
with `name` and `browser_download_url` for the file and its `.sha256`) from a
local web server, and start a copy of the app with the variable set: a copy,
because the update replaces the app it runs from. `PSRPT_UPDATE_CHECK_EVERY` (seconds,
at least 10) asks again that often instead of every six hours, to see what a release
found during a session does (the note over the stream, the question after it).

### The apps in a release

What a release carries for phones, tablets and TVs:

| File | For | Made by |
| --- | --- | --- |
| `ControlTogether-<version>-android.apk` and its `.sha256` | Android 7 or newer: phones, tablets, Android TV, Fire TV, the AYN Thor | `mobile.yml`'s Android job, signed with the project's key |
| `ControlTogether-<version>-ios-unsigned.ipa` and its `.sha256` | iPhone and iPad, iOS 16 or newer | `mobile.yml`'s iOS job, signed ad hoc only |

For a tag, `build.yml`'s "Android APK and iOS IPA" job calls `.github/workflows/mobile.yml` with
`release: true`: of that workflow only the Android and the iOS jobs run (not the core's test, the
simulator's pictures or the emulator). Their artifacts, `android-apk` and `ios-ipa`, hold nothing
but the files above, since "Publish the release" attaches every artifact of the run;
`scripts/ci/release-notes.sh` lists them in the part "Phones, tablets and TVs". The release waits
for that job like for every platform. To try the release's part without a tag, run the Mobile
workflow by hand with **release** ticked (`gh workflow run Mobile --ref <branch> -f release=true`).
Both builds take the version from the top `CMakeLists.txt`, the IPA its build number too
(`major × 10000 + minor × 100 + patch`, the APK's `versionCode`).

The Android job signs with the key in the repository's secrets `CT_ANDROID_KEYSTORE_BASE64`,
`CT_ANDROID_KEYSTORE_PASSWORD`, `CT_ANDROID_KEY_ALIAS` and `CT_ANDROID_KEY_PASSWORD`, which
`scripts/android-signing-key.sh` makes and uploads once (run it yourself; it never prints the
password or the key). Without them it still builds, but leaves the APK out of the release (a
warning in the run), since an APK signed with a build machine's key could never be updated by
the next one; the IPA and everything else go out all the same. Keep the keystore and its password
backed up outside GitHub: a new key would mean every user uninstalls the app once. The log of
"Name the APK" shows the certificate's SHA-256, which is the same for every release.
`scripts/bridge-release.sh` leaves the APK and the IPA out of the repository under the old name:
nothing from before the rename looks for them.

**Short addresses.** The website gives the apps addresses of their own, which the README, the
release notes and the app's Settings › Updates & logs use: `https://controltogether.com/app`, the
apps' page; `/android` and `/tv` lead to the latest release's APK, `/ios` to its IPA. A TV types
`controltogether.com/tv` into the Downloader app. They are the website's (`website/` and
`scripts/website/`, kept next to the repository, not in it) and go live with its upload.

**The page for web browsers** offers the apps only on a phone or tablet (`web/js/applink.js`): an
invite or room link opened there gets **Open in the app**, with the same invite as
`controltogether://…`, under Join, and the foot's **Get the app** leads to
`https://controltogether.com/app` instead of the download for computers. The Pages workflow
publishes the page as soon as `web/` changes on `main`, so merging the apps into `main` shows
both at once: merge on the release's day, with the website's apps part, not before.

**On the release's day,** in this order (the checklist to tick off: [mobile/RELEASE-DAY.md](../mobile/RELEASE-DAY.md)):

1. Merge `mobile` into `main` and tag, as in "Publishing a release" above.
2. Check the release: `ControlTogether-<version>-android.apk` and
   `ControlTogether-<version>-ios-unsigned.ipa` with their `.sha256`, and the notes' part
   "Phones, tablets and TVs". No APK means the signing key is missing from the secrets.
3. Upload the website with its apps part switched on: the switch in `website/js/release.js`, then
   `scripts/website/pack.py` and `scripts/website/upload.py`, as for every release.
4. Open `https://controltogether.com/app`, `/tv`, `/android` and `/ios`: each leads to the
   apps' page or to the release's file.
5. Merge CryptoPad's branch `apps-release` (its README's "Play together" names the apps).
6. The Reddit post and the Ko-fi texts.

### The rename to ControlTogether (0.9.0)

Until 0.9.0 the project was called PSRemotePlayTogether. What people see says
ControlTogether since; what older apps and stored data depend on kept the old
name (the whole list: `promo/naming/RENAME-INVENTORY.md`, kept outside the repository):

- **Kept:** the program file (`PSRemotePlayTogether.exe`,
  `Contents/MacOS/PSRemotePlayTogether`, `usr/bin/PSRemotePlayTogether`), which
  apps before 0.9.0 check for when they update themselves; the settings and
  keychain names (`QCoreApplication::applicationName`, `gui/src/keystore.cpp`);
  the bundle id `net.gamernova.psremoteplaytogether`; the Windows registry entries
  (the uninstall key and the starts with the login); `psrpt://` invites where they go to
  servers and other apps (people see and copy `controltogether://`, `gui/include/shownlink.h`),
  `.psrptpack`, `.psrptskin`, the `psrpt_*.php` servers and every `PSRPT_*`
  variable.
- **The game computer and the relay** are called `controltogether-host` and
  `controltogether-relay` since 0.9.0 (`psrpt-host` and `psrpt-relay` before) in
  what people read and type, and in the release files: `controltogether-host-<version>-…`,
  `install-controltogether-host.sh`, `controltogether-relay-<version>-…` and the image
  `ghcr.io/crypto90/controltogether-relay`. Kept: the game computer's program file
  (`psrpt-host`, `psrpt-host.exe`, which apps of 0.8.x stop and start on Windows), its
  systemd unit `psrpt-host.service`, LaunchAgent `net.gamernova.psrpt-host`, log, folders
  (`~/.config/psrpt-host`, `~/.local/share/psrpt-host/psrpt-host.AppImage`) and Windows Run
  entry, the word `psrpt-host` in front of its commands (`….AppImage psrpt-host install`,
  which units and update steps of 0.8.x say), the relay's link scheme `psrpt-relay://` where apps hand links on (the relay prints
  `controltogether-relay://`), and
  the relay's folder `psrpt-relay` where one is there already (`coplay/tools/relay.cpp`).
- **The repository under the old name:** apps before 0.9.0 look for
  `PSRemotePlayTogether-<version>-…` under
  `https://github.com/Crypto90/PSRemotePlayTogether/releases/download/` and
  nothing else, game computers of 0.8.x for `psrpt-host-<version>-…` there, and the install
  command of then fetches `install-psrpt-host.sh` from it. That repository (the bridge, below)
  gets a release of each version with copies of the files under those names:
  `scripts/bridge-release.sh <version>` after the release, step 7 of "Publishing a release".
  From 0.9.8 on, ControlTogether's own releases carry the new names alone (0.9.0 to 0.9.7
  had the copies too, from `scripts/ci/old-name-copies.sh` in the release job): every app from
  0.9.0 on asks this repository for `ControlTogether-…` and `controltogether-host-…` only.
- **The update check:** 0.9.0 asks the repository under the new name first and,
  while that one has no release (it answers 404), the one under the old name
  (`gui/src/qmlbackend_update.cpp`, `gui/host/hostupdate.cpp`). It trusts files
  under both addresses and accepts a program under either name, so a later
  version may give the program file the new name.

The order on the day of 0.9.0, so that no app is left without its update:

1. Tag and publish 0.9.0 in the repository as it is (still named
   PSRemotePlayTogether): old apps find it under the old names at once.
2. Make the new package `controltogether-relay` public (see above), and update the
   project's relay with `controltogether-relay-0.9.0-linux-x86_64`: a script on its
   server that looks for `psrpt-relay-<version>-…` files has to take the new name
   ([relay-operator.md](relay-operator.md#updating)).
3. Website, page, Ko-fi, Reddit, the announcement.
4. Last: delete the empty placeholder repository `Crypto90/ControlTogether`,
   rename `Crypto90/PSRemotePlayTogether` to `ControlTogether` (stars, issues and
   releases move; GitHub sends git, web and API addresses on), and change the
   BunkerWeb service of play.gamernova.net from `/PSRemotePlayTogether/` to
   `/ControlTogether/` at the same moment (GitHub Pages does not send the old
   address on).
5. Then a **bridge**: a new repository under the old name
   `Crypto90/PSRemotePlayTogether` with a README that points to the new one, a
   release `v0.9.0` holding the `PSRemotePlayTogether-0.9.0-…` files and
   the `psrpt-host-0.9.0-…` files with their `.sha256`, and `install-psrpt-host.sh`, and a
   GitHub Pages page that forwards `crypto90.github.io/PSRemotePlayTogether/` to
   `https://play.gamernova.net/`. A repository of the old name ends GitHub's
   forwarding, which is the point: apps before 0.9.0 that update only later
   ask the old address, and only files under it are trusted by them, which a
   forwarded answer (with links under the new name) never is. Their update is
   0.9.0 from the bridge; from there they follow the new repository.

## macOS

`scripts/release-macos.sh` builds the dmg, in CI and on your own Mac (its
header lists the Homebrew packages it needs). What it does:

- builds the app against Homebrew's Qt, FFmpeg, libplacebo and SDL
- copies every library the app needs into the bundle with `macdeployqt`, adds
  MoltenVK (Vulkan on macOS) and checks that nothing still points into Homebrew
- signs the bundle (with the project's own identity if there is one, see below,
  otherwise ad hoc), starts it once (`list`) to see that every library loads,
  and packs the dmg

The app bundles Homebrew's libraries, which only run on the macOS version they
were built for or newer. The CI runner is macOS 15, so the dmg needs macOS 15.
The app is not notarised: on the first start macOS blocks it, and the user
allows it under System Settings → Privacy & Security → Open Anyway.

### One identity for every version

macOS recognises an app by its signature. Signed ad hoc, every build is a new
app to it: after each update it asks again for screen recording and
accessibility, and System Settings lists the app once more under Local Network.
Signed by the same certificate every time, an update stays the same app.

A certificate of the project's own is enough for that (it does not need to come
from Apple; it does not remove the Open Anyway step, which only Apple's
notarisation does). Make it once, keep `sign.p12` and its password somewhere
safe, and never commit them:

```bash
openssl req -x509 -newkey rsa:3072 -sha256 -days 3650 -nodes \
  -keyout key.pem -out cert.pem -subj "/CN=ControlTogether" \
  -addext "keyUsage=critical,digitalSignature" -addext "extendedKeyUsage=critical,codeSigning"
# -legacy: macOS' security tool cannot read OpenSSL 3's default encryption of a .p12
openssl pkcs12 -export -legacy -inkey key.pem -in cert.pem -name ControlTogether -out sign.p12
base64 -i sign.p12 | pbcopy
```

Then, in the repository on GitHub, Settings → Secrets and variables → Actions:
`PSRPT_MAC_SIGN_P12` gets what was copied, `PSRPT_MAC_SIGN_PASSWORD` the
password given to `pkcs12`. The macOS job then signs with it and prints the
requirement macOS recognises the app by. The first version signed this way is
a new app to macOS one last time; from then on updates keep their permissions.
An Apple Developer ID certificate (with a paid Apple developer account) works
the same way and can later also be notarised.

The install command's script can be tried the same way: `scripts/ci/host-installer.sh VERSION DIR`
writes it from the `.sha256` files in `DIR`, and `PSRPT_HOST_RELEASE_URL` makes it download
from a server of your own (the sums it carries stay the same, so it installs nothing else).

## Reproducing a CI build locally

The Linux and Windows jobs only run one script inside a public container
image, so the same build works on any machine with Docker:

```bash
# Linux AppImage (about 5 minutes on 8 cores)
# (the workflow names both images by their digests as well: .github/workflows/build.yml)
docker run --rm -v "$PWD:/work" -w /work docker.io/streetpea/chiaki-ng-builder:qt6.9.3 scripts/ci/build-linux.sh

# Windows zip (about 10 minutes the first time)
docker run --rm -v "$PWD:/work" -w /work debian:trixie scripts/ci/build-windows.sh
```

The results land in `dist/` (the Linux build also makes controltogether-host's own AppImage there). Both also work on an arm64 machine (an Apple
silicon Mac, for example); the Windows build is for x64 either way, the
AppImage is for the machine's own architecture.

## What the Linux build is made with

The app and controltogether-host are built in the image upstream chiaki-ng builds its AppImage in:
Qt 6.9.3 on Ubuntu 20.04 for x86_64 (glibc 2.31, so the app also starts on older systems) and on Ubuntu
24.04 for aarch64. What Ubuntu 20.04 has too old, the build makes itself, each from a source with its
SHA-256: OpenSSL (`scripts/build-openssl.sh`), NASM and OpenH264 (`scripts/build-ffmpeg.sh`).

**OpenSSL** is a 3.5, which gets fixes until April 2030, in the version the phones' apps have. A new one goes
into `scripts/build-openssl.sh`, `mobile/android/scripts/build-openssl.sh` and
`mobile/ios/scripts/build-core.sh` together. The build stops when an AppImage has one before version 3 in it, or
when Qt's TLS and the app do not run on the same one (`test/tlslibrary.cpp`).

**Images and actions.** The workflows name every image by its digest, and actions that are not GitHub's
own by their commit, so they stay the same until somebody changes them. Today's digest of an image:
`docker buildx imagetools inspect docker.io/library/alpine:3.22`; Alpine's is also in
`scripts/relay/Dockerfile.release`. What `apk` and `apt-get` install inside is the day's.

**What packs the AppImages** (linuxdeploy, its Qt plugin, and the runtime each AppImage starts with) has its
versions and SHA-256 in `scripts/build-appimage.sh`. After a change, compare what is in the AppImage before
and after.

**The tests** are ctest's: every `*-test` program of `gui/CMakeLists.txt`, the ones in `test/` and the QML in
`test/qml` run in both Linux builds, new ones by themselves. Left out are those with the label `hardware`, for a
computer that has what they need (`ctest --test-dir build -L hardware`): `pcsource-retarget` an encoder that makes
120 pictures a second, `program-sound` a program that plays, `webpages` a display with OpenGL (Xvfb with Mesa's
software drawing does). The servers' PHP tests are a job of their own, "Server tests".

## The Windows build's libraries

The Windows build takes its libraries (libplacebo, SDL, Opus, OpenSSL, the Vulkan headers and
so on) ready made from [MSYS2](https://packages.msys2.org/), which moves on every day. So that
the same commit always builds with the same ones, `scripts/ci/msys2-lock.json` names the exact
file and SHA-256 of each, those that come in as dependencies too, and a build takes those and
nothing else. The compiler, Qt, FFmpeg and the controller driver have their versions in
`scripts/ci/setup-windows-cross.sh`. An environment that was set up before (a Docker volume)
takes the packages anew, and builds FFmpeg again, as soon as the lock file is another one.

**Where the files come from.** MSYS2 deletes a file 1.75 years after a newer one took its place
([its FAQ](https://www.msys2.org/docs/faq/)). The build therefore asks the project's own copy
first, the pre-release `windows-build-packages` of this repository, and MSYS2 for what the copy
does not have. `scripts/ci/msys2-keep.sh` fills the copy from the lock file; nothing is ever
taken out of it, so older versions can be built too. It is never the latest release: no app
takes it for a new version. Without the copy the build works as long as MSYS2 has the files, and
says in its log how many came from there. A file that is gone or is not the one the lock file
names stops the build, with every address it asked and what each of them answered.

**When to renew.** Three or four times a year, in a quiet week right after a release, and when
OpenSSL or another of them has a security fix that concerns the app. Never on a release day or
between the last test and the tag: new libraries can break the build (on 19 December 2026 new
Vulkan headers did, in the middle of the 1.3.9 release) or change how the app behaves.

**How to renew:**

1. On a branch of its own: `scripts/ci/setup-windows-cross.sh --renew-lock`. It needs `python3`
   and `zstd`, installs nothing, writes the lock file with MSYS2's packages of today and lists
   what moved. Commit the lock file alone, with that list.
2. Build Windows on your own machine ("Reproducing a CI build locally" above) and try the app on
   a Windows computer: a stream on Vulkan, the sound, a controller, a room with a friend.
3. Open the pull request. Its Windows job builds with the new packages and runs the tests.
4. Merge it, then run `scripts/ci/msys2-keep.sh` once: it adds the new files to the copy
   (`--dry-run` only lists them). It needs `gh` signed in to the project's account.

If the new packages do not work, leave the lock file as it was: the old ones stay available. To
add or drop a library, change `MSYS2_PACKAGES` in `scripts/ci/setup-windows-cross.sh` and renew;
until then the build stops and says that the lock file was written for another list.

## The page for web browsers

Friends can join from a web browser ([web-guests.md](web-guests.md)). The page
they open is the folder `web/`: static files, nothing to build.
`.github/workflows/pages.yml` publishes it to GitHub Pages at
`https://crypto90.github.io/ControlTogether/`. Since 0.9.1 the app's
Invite links (**Your link**) and supporters' room links lead to
`https://play.controltogether.com/` (`PSRPT_PAGE_URL`, `PAGE_URL` in
`web/js/servers.js`) unless a host enters another address. From 0.7.0 to 0.9.0 they
led to `https://play.gamernova.net/`, which stays for good as the fallback. The
GamerNova edge (BunkerWeb on jumpgate) passes both names on to the same GitHub Pages
folder, so the page is published in one place only and never differs between the
addresses. Links of apps before 0.7.0 keep leading to the GitHub address, which stays.

The addresses are origins: what a browser keeps for the page (its friends identity,
recent sessions, settings) is kept apart for each: friends come along with **Link another
device** or a backup ([web-guests.md](web-guests.md#the-pages-two-addresses)).

Every origin of the page is on the list of pages that may use the servers on
gamernova.net (`PSRPT_*_ORIGINS` in `api/psrpt_*.config.php` there: meet, rooms, links,
friends, looks). A new address of the page has to be on that list, have its DNS record
and a BunkerWeb service of its own (with the `/r/` route)
before the app leads anybody to it: the steps for play.controltogether.com are in
[web-guests.md](web-guests.md#the-pages-two-addresses).

It is published whenever `web/` changes on `main` (and by hand: Actions → Web
page → Run workflow). Hosts run released versions, the page is always the
newest: as long as the protocol's version stays the same that is fine. A
change of the protocol version reaches browser guests as soon as it is on
`main`, and hosts on the release before it are then told to update when a
browser tries to join. So publish the release that brings such a change soon
after it is merged, or keep the change on a branch until then.

**Servers first.** The page and the app read the list of public rooms at
`https://gamernova.net/api/psrpt_rooms.php` (next to the meeting point, see
[server/rooms](../server/rooms/README.md)). Put that file on the server before
the page that reads it reaches `main`, or before the release that brings it:
otherwise the page and the app say the list could not be read, and nobody can
host a public room. The same goes for any later change to the list's requests.

The same for supporters' room links, `https://play.controltogether.com/r/<name>` since
0.9.1 (`https://play.gamernova.net/r/<name>` from 0.8.1, which keeps working):
`api/psrpt_room_preview.php` on gamernova.net and the route that passes `/r/` of each
address on to it (BunkerWeb) come before the release that writes such
links ([server/links](../server/links/README.md#the-rooms-preview)). Without the route
the link still reaches the page through its `404.html`, unless the edge answers
GitHub's 404 with an error page of its own.

This needs Pages switched on once: repository **Settings → Pages → Build and
deployment → Source: GitHub Actions**.

The WebRTC library the app needs for browser guests (libdatachannel) is
downloaded by CMake while configuring, at a pinned commit, and built into the
app. `-DCOPLAY_ENABLE_WEB=OFF` leaves it out, for a build without network.

## How the Windows build works

Windows is cross-compiled on Linux. `scripts/ci/setup-windows-cross.sh` puts
together, in `/opt/psrpt-win` inside the container:

| Part | Source |
| --- | --- |
| Compiler | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (clang, lld, mingw-w64 with UCRT) |
| Qt | the official Qt for Windows built with llvm-mingw, plus the same Qt version for Linux for its code generators (via `aqtinstall`) |
| libplacebo, SDL, Opus, OpenSSL and the other libraries | prebuilt packages from [MSYS2](https://www.msys2.org)'s CLANG64 repository, the same binaries a native MSYS2 build uses |
| FFmpeg | built from source with only the H.264/HEVC decoders the app uses |

`scripts/ci/build-windows.sh` then builds the app, and
`scripts/ci/deploy-windows.py` collects the Qt plugins, the QML modules and
every DLL the program needs into the zip (the job windeployqt does on Windows).
On an x86_64 runner the job finally starts the result with wine: it runs the
co-play tests and the app's `list` command, so a missing DLL fails the build.

Versions are pinned at the top of `setup-windows-cross.sh` (llvm-mingw, Qt,
FFmpeg). The MSYS2 packages are whatever is current when the job runs.

The zip is the app's folder as it is. The installer (`scripts/ci/windows-installer.nsi`,
built with NSIS' `makensis`, which runs on Linux) puts the same folder into
`%LOCALAPPDATA%\Programs\ControlTogether`, with an entry in the Start menu and in
Windows' list of installed apps. It installs for the user alone and asks for no
administrator: under "Program Files" the app could not replace its own folder when it
updates itself. It is a 64-bit installer, so the build can try it with the 64-bit wine it
already has: installed without its windows, checked, and removed again.

The app's folder is the app's alone: an update from inside the app, a newer installer and
the uninstaller each replace or remove it as a whole. The installer therefore only takes a
folder that is new, empty or already holds the app. When the app updates itself, it takes
the uninstaller along into the new folder and says its new version in the list of installed
apps (`gui/src/appupdater.cpp`); the update itself always comes from the zip.

Neither file is code-signed, so Windows SmartScreen will ask before the first start.

## Webcam capture per platform

Sending your own webcam needs Qt Multimedia in the build. Showing the other
players' webcams, and voice chat, work everywhere.

| Package | Qt Multimedia | Own webcam |
| --- | --- | --- |
| Windows zip | yes (camera through Windows Media Foundation) | yes |
| macOS dmg | yes (Homebrew's `qtmultimedia`, if installed on the build Mac) | yes |
| Linux AppImage | no | no |

The Linux build image doesn't contain Qt Multimedia. Adding it means
installing the module into the image's Qt at build time, leaving out its
GStreamer plugin (the image lacks the GStreamer libraries it needs), and
either bundling PulseAudio's client library or requiring it on every system,
because Qt Multimedia links against it and the app's own sound would then go
through the same copy. That has to be tried on real Linux desktops first, so
it is left out for now; the app builds without it and simply has no webcam
switch.

## Licence

ControlTogether is a fork of chiaki-ng and is licensed under the GNU
Affero General Public License v3 (`COPYING`). Giving the program to others,
including for free, is fine, but everyone who gets a build must also be able to
get the exact source code it was built from. This repository is that source:
every release is built from its tag, and GitHub attaches the source of the tag
to the release. Whoever offers the downloads somewhere else should link here.
The Windows zip contains the licence text as `LICENSE.txt`.
