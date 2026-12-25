# The apps' first release: the day's checklist

The release that brings the apps for phones, tablets and TVs merges the `mobile` branch into
`main`. Nothing shows the apps in public before it: the page for web browsers offers them as soon
as `web/` reaches `main` (the Pages workflow), the README on GitHub as soon as it is merged, the
website once its apps part is uploaded. So all of it happens on one day, in this order. The why of
each step: [docs/releasing.md](../docs/releasing.md), "The apps in a release".

## Before the day

- [ ] The apps tried on real devices: an Android phone or tablet, a Fire TV, the AYN Thor, an
  iPhone and an iPad (installed from the Mobile workflow's artifacts).
- [ ] The Android signing key in the repository's secrets (`scripts/android-signing-key.sh`, once;
  the Mobile workflow's "Signing key" step says "Signed with the project's key").
- [ ] The website's apps part ready, switched off, in `website/` (the switch in `website/js/release.js`).
- [ ] CryptoPad's branch `apps-release` pushed, not merged.

## On the day

1. [ ] **Merge and tag.** Merge `mobile` into `main` (its pull request, Mobile and Build green),
   with the version set in `CMakeLists.txt` and `web/js/version.js` and `## Unreleased` of
   `CHANGELOG.md` turned into `## <version>`. Tag it and push the tag
   ([docs/releasing.md](../docs/releasing.md), "Publishing a release").
2. [ ] **The release has the apps.** Once "Publish the release" is done:

   ```bash
   gh release view v<version> -R Crypto90/ControlTogether --json assets --jq '.assets[].name' | grep -E 'android|ios'
   ```

   lists `ControlTogether-<version>-android.apk`, `ControlTogether-<version>-ios-unsigned.ipa`
   and a `.sha256` for each, and the notes have the part "Phones, tablets and TVs". No APK: the
   signing key is missing from the secrets (a warning in the "Android APK and iOS IPA" job).
3. [ ] **The website.** Switch its apps part on in `website/js/release.js`, pack with
   `scripts/website/pack.py`, upload with `scripts/website/upload.py`.
4. [ ] **The short addresses lead to the files.**

   ```bash
   for a in app tv android ios; do echo "== /$a"; curl -sIL "https://controltogether.com/$a" | grep -iE '^(HTTP|location)'; done
   ```

   `/app` answers with the apps' page; `/tv` and `/android` end at
   `…/releases/download/v<version>/ControlTogether-<version>-android.apk`, `/ios` at
   `…/ControlTogether-<version>-ios-unsigned.ipa`. On a Fire TV: Downloader with
   `controltogether.com/tv` installs the app.
5. [ ] **The page for web browsers.** On a phone, an invite link shows **Open in the app** under
   Join, and it opens the app, which asks before it joins; **Get the app** at the foot leads to
   controltogether.com/app.
6. [ ] **CryptoPad.** Merge its branch `apps-release` (Crypto90/CryptoPad): the README's "Play
   together" names the apps.
7. [ ] **The old name's repository**: `scripts/bridge-release.sh <version>`, as after every
   release (it leaves the APK and the IPA out).
8. [ ] **The announcements**, the user's own: the Reddit post on r/ControlTogether (flair
   **Release**, with its picture) and the Ko-fi texts.
