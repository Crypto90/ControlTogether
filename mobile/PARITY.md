# The apps on phones, tablets and TVs, next to the desktop app

The aim (the owner, 2026-12-02): "bring the new apps as close as possible to all functionalities which
our desktop app offers. The more identical the better, so in the end it does not matter if a user
uses a tablet, a phone or a PC." This is the list of what the desktop app does, where the mobile apps
stand, and the order in which the rest comes. Words and places follow the desktop app's (and its
page's), as for the web page.

Status: ✅ in the apps · 🟡 in part · ⬜ to come · ✖ not possible there (and why).

## Joining a session

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Invite link, room code, public rooms | ✅ | ✅ | ✅ | links open the app |
| Picture (H.264, H.265), sound | ✅ | ✅ | ✅ | the device's hardware decoder |
| HDR picture | ✅ | ⬜ | ⬜ | H.265 HDR shown as SDR for now |
| Picture choice (Original / Smaller / Auto) | ✅ | ✅ | ✅ | in the menu, and the one to start with on the start screen |
| Statistics, levels | ✅ | ✅ | ✅ | one line, every number, off; choosing the line's items: later |
| Controllers by place, rumble | ✅ | ✅ | ✅ | iOS through the controller's haptics |
| DualSense haptics and trigger effects | ✅ | ⬜ | ⬜ | phase 3; iOS has the trigger API, Android needs the raw HID |
| Touch controls | (web) | ✅ | ✅ | |
| Keyboard and mouse as a controller | ✅ | ⬜ | ⬜ | phase 3 (tablets with a keyboard) |
| Remote desktop for trusted guests | ✅ | ⬜ | ⬜ | phase 3 (touch as the pointer) |
| Turns: pass on, end my turn, time left | ✅ | ✅ | ✅ | |
| Wake a sleeping console | ✅ | ✅ | ✅ | |
| Game computer: switch Game Mode / Desktop | ✅ | ✅ | ✅ | where the host lets guests |
| Voice chat, mute | ✅ | ✅ | ✅ | |
| Mute somebody just for me | ✅ | ✅ | ✅ | |
| Webcams (see and send) | ✅ | ✅ | ✅ | the front camera, eight small pictures a second, as the desktop's |
| Room music: hear it | ✅ | ✅ | ✅ | |
| Room music: now playing, cover, controls, the host's list | ✅ | ✅ | ✅ | playing music of one's own to the room: later |
| Text chat | ✅ | ✅ | ✅ | |
| Chat: replies, reactions, read marks, link previews, emoji | ✅ | ✅ | ✅ | emoji from the system's keyboard; shortcodes and sending a preview of one's own link: later |
| Players: pictures, controllers, battery, supporter heart, who talks | ✅ | ✅ | ✅ | |
| My picture | ✅ | ✅ | ✅ | the system's photo picker |
| Controller skins (drawn for everybody) | ✅ | ✅ | ✅ | the page's own drawing (web/hud.html) over the picture; others' skin files checked by the app (`ct_skin_check`). A stream look (theme) never travels to guests |
| Everybody on the game picture (overlays) | ✅ | ✅ | ✅ | the page's display and its Overlays options (players, webcams, everybody's controller, what the console gets, notes, arrange mode), in the session menu as Overlays |
| Second screen (AYN Thor) | – | ✅ | – | |
| Recent sessions | ✅ | ✅ | ✅ | |

## Friends

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Identity, friend code and link, devices sharing one identity | ✅ | ✅ | ✅ | |
| Who is online, what they play, when they are free, Join | ✅ | ✅ | ✅ | Join goes straight into the session in the app |
| Chats with each friend and in groups, plans | ✅ | ✅ | ✅ | |
| Notifications | ✅ (tray) | 🟡 | 🟡 | a notice while the app is open; in the background needs push (later) |

Friends are the page's own (`web/friends.html` with `js/friendsapp.js`): its friends panel, which
the page keeps the same as the desktop app's, in a web view that lives as long as the app, with the
page's files packed into the app. Its requests to the friends server go through the app, without a
page's Origin, as the desktop app's do (the server refuses other pages). Android's system web view
has to be Chrome 90 or newer (else Friends say how to update it); iOS 16's is.

## Playing your own console or computer

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| A PS5 or PS4 over Remote Play (home and PSN) | ✅ | ⬜ | ⬜ | phase 3: chiaki's library in the core |
| A game computer (controltogether-host) | ✅ | ⬜ | ⬜ | phase 3: Steam-Link-like from a phone, tablet or TV |
| Wake up & play | ✅ | ⬜ | ⬜ | phase 3 |

## Hosting

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Share a PS5 or PS4 with friends | ✅ | ⬜ | 🟡 | phase 4: the console's picture passed on as it is (no encoding). iOS only while the app is in front |
| Share this device's screen | ✅ | ⬜ | ✖ | Android: watch only (nobody can press in another app); iOS allows no such capture |
| Who gets in, public rooms, room code, relay | ✅ | ⬜ | ⬜ | with hosting |
| Going live on Twitch, OBS overlays, stream scenes | ✅ | ✖ | ✖ | a desktop thing: the phone's own streaming apps do it |

## Settings and the rest

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Settings (name, picture, network, meeting point, stream quality, sound, controllers) | ✅ | ✅ | ✅ | picture size; game, voices and room music each with its volume; controller test and rumble strength (the desktop's six levels); meeting point and STUN server; About. Hosting's settings come with hosting |
| Supporter key, Ko-fi codes, skins | ✅ | ✅ | ✅ | Settings › Controller skins: the page's skins page (web/looks.html) with the project's skins (try on, wear, choose with a code's credits), codes from Ko-fi, membership keys; proofs and the installation key as the desktop's |
| Updates | ✅ (in the app) | ✅ | ⬜ | Android: Settings › Updates installs the release's APK, checked against its `.sha256`, with Android's confirmation; once a day at the start (`mobile/README.md`, "Updates and signing"). iOS: through the store or re-signing |
| Stores | – | ⬜ | ⬜ | later: Play Store, Amazon Appstore, App Store (needs an Apple Developer account) |

## The order

1. **Phase 1, a guest like the desktop's (done 2026-12-02):** picture choice, the statistics' levels,
   turns, mode switch, muting a player, the chat's replies, reactions, read marks and link previews,
   players' pictures, battery, who talks, my picture, recent sessions, rumble on iOS.
2. **Phase 2 (done 2026-12-02, real devices untested):** friends, webcams, room music's player,
   controller skins and the overlays on the game picture, supporter key and Ko-fi codes, the
   settings pages, the Android app's own updates. Playing music of one's own to the room and push
   notifications: later.
3. **Phase 3:** a PS5 or PS4 and a game computer of your own, DualSense effects, keyboard and mouse,
   remote desktop.
4. **Phase 4:** hosting a PS5 or PS4 from Android (and iOS while in front).

Every phase is tested as the first one: the core against a real co-play host, the Android app in the
emulator against `coplay-sim`, the iOS app in the simulator; and on the owner's devices (Fire TV
sticks, NVIDIA Shield, a Samsung tablet, the AYN Thor, a Fire HD 10, an iPad and an iPhone).
