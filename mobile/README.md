# ControlTogether on phones, tablets and TVs

Join a friend's session from an Android phone or tablet, an Android TV or Fire TV, a handheld such as
the AYN Thor, an iPhone or an iPad: their game on your screen, your controller (or the glass) in their
game. Or play your own PS5, PS4 or game computer, and share it with friends, or the device's own
screen, as the desktop app's Host page does.

| | |
| :--- | :--- |
| `core/` | the part all of them share, behind a C interface (`include/ctmobile.h`): a guest of a co-play session (`coplay::Client`), one's own console (the console library, `lib/`) and game computer, and a host (`coplay::Host`) with the meeting point, web browsers (libdatachannel), the relay, the list of public rooms and room codes; `test/` joins a real co-play host over loopback and hosts one |
| `android/` | one APK for phones, tablets, Android TV, Fire TV and handhelds (Kotlin, Jetpack Compose); the picture decoded by MediaCodec straight onto the screen |
| `ios/` | iPhone and iPad (Swift, SwiftUI); the picture decoded by AVSampleBufferDisplayLayer |

## What they do

- **Join** with the invite link (pasted, or opened from a message: links open the app, which asks
  before it joins and keeps the microphone off), with the **room code** from the host's screen, or
  from the list of **public rooms**. A phone or tablet stays in the session behind another app.
- **The picture** decoded by the device's own hardware, shown as soon as each frame is ready;
  H.264 and H.265. **The game's sound.**
- **Controllers** by the place of their buttons (the bottom one is Cross / A): DualSense, DualShock 4,
  Xbox controllers, the Shield's, Fire TV's game controllers, a handheld's built-in controls.
  Without one, **touch controls** on phones and tablets: a stick where the left thumb lands, d-pad,
  face buttons, shoulders and triggers, right stick, Options, Create, PS. The console's rumble on
  Android controllers.
- **The players**, the **chat**, the **statistics**, **waking** a sleeping console where the host
  lets you, the voice chat, webcams, the room's music, controller skins. On a TV everything works
  with the remote.
- **Your own PS5 or PS4** (Remote Play at home: found on the network or by its address, registered
  once with its PIN and your PSN account) and **your game computer** (paired with the PIN it shows).
- **Share with friends**, as the desktop's Host page: who gets in (Ask to join, Join as viewers,
  Join and play), a public room on the list, the invite, the room code, a link for friends in a web
  browser, the relay (Settings › Hosting), how everybody plays, the voice chat. Up to 8 with you, 16
  with a relay. Android keeps sharing in the background with a notification and Stop sharing.
- **This device**: its own screen and sound shared with friends, who watch and talk (on a phone
  nobody else can press in another app). Android: the system asks to record the screen; other apps'
  sound from Android 10 on. iPhone and iPad: a screen broadcast, started from the system's sheet.

- **The intro film**, the desktop's in the apps' words, at the first start and from How it works.

- **Remote Play away from home** over PSN for one's own PS5 or PS4, **DualSense haptics** and
  effects (adaptive triggers on Android need the cable), **HDR**, **music of one's own** to the room,
  emoji shortcodes and **previews of one's own links** in the chat, **the statistics line** of one's
  choice.

- **Friends' news while the app is closed:** messages, requests and friends who start hosting as the
  system's notifications; Android looks every 15 minutes at most, iOS when iOS lets it.


## Installing them

They are not in any store yet. Every release on GitHub carries the Android app
(`ControlTogether-<version>-android.apk`), which then updates itself, and the iPhone and iPad app
(`ControlTogether-<version>-ios-unsigned.ipa`), each with its `.sha256`; test builds are the
**Mobile** workflow's artifacts. The website's short addresses lead to the latest release's files:
`controltogether.com/android` and `controltogether.com/tv` to the APK, `controltogether.com/ios` to
the IPA, and `controltogether.com/app` is the apps' page.

**Android phones and tablets** (a Samsung tablet, the AYN Thor): open the `.apk` on the device and
allow your browser or file manager to install apps once (Android asks).

**Fire HD tablets:** Settings › Security & Privacy › Apps from Unknown Sources, then open the `.apk`.

**Fire TV sticks:** Settings › My Fire TV › Developer Options › Install unknown apps (no Developer
Options? Settings › My Fire TV › About, press the device name seven times). Install the
*Downloader* app from the Amazon store, allow it there, and enter `controltogether.com/tv`.

**NVIDIA Shield and other Android TVs:** the same with *Downloader* (from Google Play), or from a
computer with `adb connect <its address>` and `adb install ControlTogether-…-android.apk` once
Network debugging is on (Developer options).

**iPhone and iPad:** the `.ipa` carries no developer's signature. Sign and install it with your own
Apple ID through **Sideloadly** (Windows, macOS) or **AltStore**. Sharing the iPhone's own screen (This
device) needs the app group that the app and its broadcast extension have in common: AltStore signs
both with it, Sideloadly has not been tried. With a free Apple ID the app works for 7 days, then
it is installed the same way again; iOS 16 and newer ask once to switch on Developer Mode
(Settings › Privacy & Security). An Apple Developer account would make that a year, and the App Store
would need one.

## Updates and signing (Android)

**Settings › Updates** asks GitHub for the latest release of Crypto90/ControlTogether when the page
opens, and once a day when the app starts (**Check for updates** switches that off; nothing is
downloaded by itself). With a newer `ControlTogether-<version>-android.apk` it shows the version and
its "What's new", and **Update** downloads the APK into the app's cache, checks it against the
release's `.sha256` (and GitHub's own digest of the file), and hands it to Android's
PackageInstaller, which shows its own confirmation and then closes the app to replace it. The
first time, Android 8 and newer ask to allow the app to install apps (**Open the setting** goes
there; on a Fire TV it is under Settings › My Fire TV › Developer options › Install unknown apps).
All of it works with a TV's remote, no browser needed. The code: `Updater.kt`, `ui/Updates.kt`, as
the desktop's update (`docs/releasing.md`, "The app updating itself").

Android puts a version over the installed one only when both are signed with the same key. So
every APK from CI is signed with **the project's key**, from the repository's secrets:

| Secret | What it is |
| --- | --- |
| `CT_ANDROID_KEYSTORE_BASE64` | the keystore (PKCS12), base64 |
| `CT_ANDROID_KEYSTORE_PASSWORD` | its password |
| `CT_ANDROID_KEY_ALIAS` | the key's name in it (`controltogether`) |
| `CT_ANDROID_KEY_PASSWORD` | the key's password, the same as the keystore's |

`scripts/android-signing-key.sh` makes the key once on your Mac (with keytool, in
`~/ControlTogether-android.jks` unless you name another place), asks for the password without
showing it, and uploads all four with `gh secret set`. **Back up the keystore and its password**:
GitHub never gives a secret back, and without the key no new version installs over the app any
more, so everybody would have to uninstall it and install it again. Run the script again with the
same file to upload it once more.

`app/build.gradle.kts` signs with it when `CT_ANDROID_KEYSTORE` (the decoded file) and the
passwords are in the environment, which the Mobile workflow's **Signing key** step sets up;
without them (a pull request from a fork, a build of your own) it signs with the build machine's
debug key, and `BuildConfig.PROJECT_KEY` is false: such a copy shows a newer version but says it
has to be uninstalled first, since Android would refuse the update. `versionCode` grows with every
version (`major × 10000 + minor × 100 + patch`, from the top `CMakeLists.txt`), as Android wants of
an update. Test builds from before the key, and any copy signed otherwise, have to be removed once
before the first signed version.

**The TV remote** on the app's own screens (`ui/Remote.kt`): whatever opens over the screen (a page
such as Settings, a question, a sheet, a menu, a dialog) is a layer, `Modifier.remoteLayer`: the
remote goes into it as it opens, cannot wander to the screen underneath, and goes back where it was
when it closes. A text field the remote moves onto only lights up; OK brings Android's keyboard
(`CtTextField`, in place of Material's `OutlinedTextField`). So a new page, question, sheet or menu
takes `remoteLayer` on the element that fills it, and a new text field is a `CtTextField`.

## Building

**The core and its test** (any computer with CMake, OpenSSL and Opus):

```bash
cmake -S mobile/core -B build/core -DCTMOBILE_TESTS=ON -DCTMOBILE_SYSTEM_OPUS=ON
cmake --build build/core && build/core/ctmobile-test
```

**Android** (the Android SDK with NDK 27.2.12479018 and CMake 3.22.1, JDK 17, Gradle 8.11):

```bash
ANDROID_NDK_ROOT=$ANDROID_HOME/ndk/27.2.12479018 mobile/android/scripts/build-openssl.sh
cd mobile/android && gradle assembleRelease
```

**iOS** (macOS with Xcode, `brew install xcodegen protobuf meson ninja`; with `ccache` too, the core's unchanged
files are not compiled again):

```bash
mobile/ios/scripts/build-core.sh
cd mobile/ios && xcodegen generate && open ControlTogether.xcodeproj
```

While CMake configures the core, it downloads libdatachannel, Opus, json-c and miniupnpc, for each
platform and processor type anew. `mobile/scripts/fetch-sources.sh <dir>` fetches them once, trying
again when a download breaks off; CMake takes them with `-DCTMOBILE_SOURCES=<dir>`, Gradle with
`-PctSources=<dir>`, `build-core.sh` from `CT_SOURCES`. The workflow does it that way and keeps them.

`.github/workflows/mobile.yml` does all of it: the core's test, the APK, the unsigned IPA, pictures
of the iOS app in the simulator (an iPhone and an iPad, a job each), the Android app joining a simulated host
(`coplay-sim`) in the emulator, and beside that test its screens at five sizes, each in an emulator
of its own (`android-screens`). For a release, the **Build** workflow (`build.yml`) calls it with `release: true`, which
builds only the APK and the IPA, each with its `.sha256`, for the release's files (`docs/releasing.md`,
"The apps in a release"; the first release's day: `RELEASE-DAY.md`).

The icons and the TV banner come from the project's own icon: `android/art/render.sh` and
`ios/art/render.sh` make them again. The typeface is Plus Jakarta Sans (SIL Open Font License,
`android/PlusJakartaSans-OFL.txt`).
