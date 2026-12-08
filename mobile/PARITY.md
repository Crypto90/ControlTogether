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
| Invite link, room code, public rooms | ✅ | 🟡 | 🟡 | controltogether:// links open the app; https links open the Android app, not the iOS one yet (needs a file on play.controltogether.com); the public list as the desktop's: live picture or cover, players' faces, who controls, browsers welcome, search, the language, console, full-room, ask-to-join and Twitch filters, its sorting, Watch on Twitch, "Needs another version of the app"; the supporter room link (play.controltogether.com/r/name: claimed while hosting, opened from Home and as a link). Untested with the real server |
| Picture (H.264, H.265), sound | ✅ | ✅ | ✅ | the device's hardware decoder, or the processor's (Settings › Decoding › Hardware decoder: Auto switches by itself when the hardware one fails; iOS with FFmpeg's, +1 MB) |
| HDR picture | ✅ | ✅ | ✅ | the stream's colours read from its parameter sets (PQ, HLG); Android tells MediaCodec, iOS the format description (EDR); Picture › HDR asks one's own PS5 for HDR where the screen shows it. Untested with a real HDR stream |
| Picture choice (Original / Smaller / Auto) | ✅ | ✅ | ✅ | in the menu, and the one to start with on the start screen |
| Statistics, levels | ✅ | ✅ | ✅ | Off, Compact (a line of one's choice, the desktop's items), Detailed; Settings › Stream statistics. Decode time on Android only (iOS's display layer decodes); where they stand: later |
| Controllers by place, rumble | ✅ | ✅ | ✅ | iOS through the controller's haptics |
| DualSense haptics and trigger effects | ✅ | 🟡 | ✅ | the console's haptics (3 kHz, both hands), light bar, player lights, adaptive triggers, for one's own console and as a guest. Android: on a USB cable (Controllers › DualSense on a cable) the app drives it itself (output reports, haptics on its sound channels 3–4); over Bluetooth haptics become rumble and the triggers stay plain (Android has no way there). iOS: Core Haptics on the controller, Apple's trigger modes. Untested with a real DualSense |
| Touch controls | (web) | ✅ | ✅ | |
| Keyboard and mouse as a controller | ✅ | ✅ | ✅ | the desktop's converter with its shooter layout; the page's own key dialog (web/keys.html) with every binding and aim option, keyboard on/off, mouse as touchpad (iOS starts the finger in the middle: it gets relative movement only); Ctrl/⌘+O menu, Ctrl/⌘+T chat, Ctrl/⌘+Shift+S statistics |
| Motion and the touchpad | ✅ | ✅ | ✅ | to guests, one's own console and a game computer: Android's sensors or a DualSense on the app's cable, iOS GCMotion and the DualSense/DS4 touchpad; with several controllers on a game computer, player 1. Untested with real controllers |
| Picture: fit, zoom, stretch; quality; smoother motion | ✅ | ✅ | ✅ | drawn by the desktop's own renderer (libplacebo, through the core): Fit / Zoom / Stretch, the six quality presets (High quality the default, as on the desktop; Fast keeps the system's direct path), Blend pictures with the desktop's mixers and Generate pictures; in the stream menu too |
| Remote desktop for trusted guests | ✅ | ✅ | ✅ | the finger is the pointer (tap, long press, two-finger scroll), a field types on the host's computer |
| Turns: pass on, end my turn, time left | ✅ | ✅ | ✅ | the desktop's chime 30 s before one's turn and at it, with a haptic; LIVE, MUTED and MUTED HERE in the players list |
| Leave me out of their streams; with my controller only; reconnect; Just talk | ✅ | ✅ | ✅ | the guest's options as the desktop's Join page and menu: no streams, controller only (Picture and sound in the menu), joining again every 2 s for 90 s (also when the host comes back or its codec changed), Just talk's lobby on the display; statistics sent to the host |
| Wake a sleeping console | ✅ | ✅ | ✅ | |
| Game computer: switch Game Mode / Desktop | ✅ | ✅ | ✅ | where the host lets guests |
| Voice chat, mute | ✅ | ✅ | ✅ | take part at the start, start muted, voices off, music off, lower the music while someone talks (to 30 %), microphone and speaker tests; muted by the host shown; others' volume to 100 % (the desktop's goes to 200 %) |
| Mute somebody just for me | ✅ | ✅ | ✅ | |
| Webcams (see and send) | ✅ | ✅ | ✅ | front or back camera, picture size, Your picture, on at the start, show others' webcams, a tile opened big; eight small pictures a second, as the desktop's; shown on the game picture by the display's Webcams part (Overlays), ours too; also while hosting from the phone (friends' over the game, Camera in the sharing panel; This device: while the app is in front) |
| Room music: hear it | ✅ | ✅ | ✅ | |
| Room music: now playing, cover, controls, the host's list | ✅ | ✅ | ✅ | |
| Room music: playing one's own to the room | ✅ | ✅ | ✅ | the host shares a Spotify Jam (guests get its button); on Android the host can also play another app's sound as room music (the system's playback capture: not possible on iOS outside a screen broadcast); as a guest where the host lets guests, and as the host sharing from the phone (the list, shuffle, repeat, guests controlling it): files (Android also folders) chosen in the system's picker, decoded on the device, Opus in the core; the player after the desktop's music window. iOS: not while sharing This device (that host lives in the broadcast extension). Untested on real devices |
| Text chat | ✅ | ✅ | ✅ | |
| The stream menu as the desktop's | ✅ | ✅ | ✅ | one menu for a friend's session, one's own console or game computer and hosting it: the top bar (the connection with Mbps and loss, Go live, Back to game, End session or Leave), the room panel (room, invites, room code, who knocks, Open to newcomers, Room size, Who gets in, Who controls and who plays, PS and Share, the players as tiles with their webcams and a menu each, Mic / Voices / Webcam / Leave voice, the chat with Open big), the dock (volume, Fit / Zoom / Stretch, the host's picture, quality, smoother motion, the controller with its rumble levels, Overlays with Arrange and Options…, scenes, alerts, the console's microphone, Disconnect controller, Mouse aims, a game computer's modes, Steam and power, statistics, Settings); under 800 wide or on a short screen one panel at the side; Back to game first for the remote and the controller; the host's display on the game picture while shared. Sharing This device keeps its own page in the room panel's design. Untested: a real console or game computer shared (the emulator has none) |
| Chat: replies, reactions, read marks, link previews, emoji | ✅ | ✅ | ✅ | the desktop's chat: pictures, names and times in the bubbles, the quick reactions (❤️ 😂 👍 😮 😢 🔥) and + for all emoji, the emoji picker, @mentions (marked), deleting, a side panel (not a sheet on iPad; OK on a TV opens a message's reactions); shortcodes (:smile:) from the page's own list (web/js/friends/chattext.js) with suggestions while typing; a preview of one's own links as the desktop makes it (Settings › Chat › Preview links I post) |
| Players: pictures, controllers, battery, supporter heart, who talks | ✅ | ✅ | ✅ | |
| My picture | ✅ | ✅ | ✅ | the system's photo picker |
| Controller skins (drawn for everybody) | ✅ | ✅ | ✅ | the page's own drawing (web/hud.html) over the picture; others' skin files checked by the app (`ct_skin_check`). A stream look (theme) never travels to guests |
| Everybody on the game picture (overlays) | ✅ | ✅ | ✅ | the page's display and its Overlays options (players, webcams, everybody's controller, what the console gets, notes, arrange mode), in the session menu as Overlays |
| Second screen (AYN Thor) | – | ✅ | – | joining: the game on one screen, the companion (players, chat, numbers) on the other, Swap screens; sharing this device: the app goes to the screen that is not shared (Move to the other screen in the sharing panel). Untested on a Thor |
| Recent sessions | ✅ | ✅ | ✅ | Open now (a quiet look at the meeting point every 15 s) and Remove from this list. Untested against the live meeting point |

## Friends

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Identity, friend code and link, devices sharing one identity | ✅ | ✅ | ✅ | |
| Who is online, what they play, when they are free, Join | ✅ | ✅ | ✅ | Join goes straight into the session in the app |
| Chats with each friend and in groups, plans | ✅ | ✅ | ✅ | |
| Notifications | ✅ (tray) | ✅ | 🟡 | a notice while the app is open; while it is closed or in the background, friends' messages, requests and friends who start hosting as the system's notifications: the page itself looks once without a window (friends.html?check). Android every 15 minutes at most (WorkManager; longer in Doze), iOS when iOS lets it (background app refresh: hours, or never after the app was swiped away). Instant news would need a push service: none without Google's or Apple's, or a UnifiedPush distributor (server change, not made) |

Friends are the page's own (`web/friends.html` with `js/friendsapp.js`): its friends panel, which
the page keeps the same as the desktop app's, in a web view that lives as long as the app, with the
page's files packed into the app. Its requests to the friends server go through the app, without a
page's Origin, as the desktop app's do (the server refuses other pages). Android's system web view
has to be Chrome 90 or newer (else Friends say how to update it); iOS 16's is.

## Playing your own console or computer

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| A PS5 or PS4 over Remote Play | ✅ | ✅ | ✅ | the console library (lib/) in the core: found on the network or by address, registered with its PIN and the PSN account (Sony's sign-in page), login PIN, Put it to rest; Settings › Stream quality per console kind at home and away (resolution, frame rate, bit rate, H264 / H265) and Weak connection (loss told to the console, a fresh picture after a failed repair); the console's microphone (on at the start, and in the menu); registering through PSN without a PIN; hidden consoles; Start right away (at home). Away from home over PSN (Play away from home, as the desktop's Play via PSN: the PSN sign-in kept and refreshed, the account's consoles from PSN, hole punching). Untested with a real console |
| A game computer (controltogether-host) | ✅ | ✅ | ✅ | found, paired with the PIN it shows, played, Sleep, Its desktop; its menu with Restart, Shut down, Game Mode / Desktop Mode (with the switching screen), Start Big Picture / Start a game, Disconnect controller(s), its microphone; woken over the network by itself; Update, What it shares…, Forget; Settings › Game computers (match its screen, bit rate, 120 fps, 4K, H264 / HEVC, HDR; AV1 falls back to HEVC, the apps decode no AV1); each controller its own player; at most 40 Mbit/s while friends watch. Untested with a real one |
| Wake up & play | ✅ | ✅ | ✅ | a resting console woken from its card with the waking steps, the wake signal again each second for up to 25 s, then connected; Cancel; a game computer over Wake-on-LAN for up to 90 s. Untested with real consoles |
| DualSense effects | ✅ | 🟡 | ✅ | as in a session (above): Android all of them on a USB cable, the light bar (Android 12+) over Bluetooth; iOS player lights, adaptive triggers (Apple's modes) and haptics |
| Keyboard and mouse | ✅ | ✅ | ✅ | as a controller with the desktop's converter (shooter layout), or to the host's computer where it lets |
| Remote desktop | ✅ | ✅ | ✅ | the finger is the pointer: where the host lets, and one's own game computer |

## Hosting

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Share a PS5 or PS4 (or a game computer) with friends | ✅ | ✅ | ✅ | the console's picture passed on as it is; the meeting point and an address at home. Goes on in the background: Android with a notification and Stop sharing (a foreground service, the processor and Wi-Fi kept awake), iOS while its sound plays. Untested on real devices |
| Share this device's screen (This device) | ✅ | ✅ | ✅ | friends watch and talk: a phone takes no controller from outside. Android: MediaProjection onto the H.264 encoder, other apps' sound from Android 10 on; a friend the host lets tap can touch the screen (an accessibility service the user turns on once). iOS: a screen broadcast (ReplayKit extension, started from iOS's sheet); the voice chat runs in the app as a call, as voice apps that share a screen do it (friends' voices from the extension over a local socket, the microphone back with the system's echo cancellation). Untested on a real iPhone: whether friends hear themselves (iOS leaving the call's sound out of the broadcast) |
| Who gets in, public rooms, room code, relay, web browsers | ✅ | 🟡 | 🟡 | Ask to join, Join as viewers, Join and play; how everybody plays, letting in, removing, closing the room, chat, the host's voice chat; friends in a web browser (libdatachannel in the core), the public room with its cover, pictures of the game and the players' pictures, the room code, the relay (the project's with a supporter key, or one's own): Settings › Hosting and the share sheet. Each player's menu: Let them play / Only let them watch, Mute for everybody, Remove and block, mouse and keyboard, Let them control the game computer; the room part: Room size, New invite… (also End for everyone, new invite), PS and Share for guests, the separate invites (same network, internet, IPv6, web link) with the router note; the share sheet: Last one out may rest it, Room stays while it sleeps, Live picture in the list, Mouse and keyboard for newcomers; a sleeping console woken by you or a friend and shared again; knocks on the picture, in the panel and as a notification; Settings › Hosting: own internet address, UDP ports, the router's ports opened by themselves (UPnP). iOS This device shares the phone's own screen: no control by friends, playing, PS and Share or waking there. One at a time with all its rules (who picks up, you decide, taking turns, may pass, turn length, skip who is away, order, pause, next player, 5 more minutes), Each their own on a game computer (a pad per player, Player 2/3/4, rumble to each), the mode switch for guests, the host's whole chat (replies, reactions, read marks, deleting, Open big), each guest's statistics (line, card, overlay), friends seeing that you host (Join, Invite to …), the supporter room link. iOS This device: no turns, Each their own or mode switch (it shares the phone's screen). Not built: Friends may control this computer. Untested on real devices: UPnP on a router (iOS may need Apple's multicast entitlement), a real console resting and waking, knock notifications |
| Going live on Twitch, stream scenes, alerts, looks | ✅ | ✅ | ✅ | Settings › Live streaming (Twitch or another service, the key kept in the system's store, 720p/1080p at 30/60, levels), Twitch login by device code, all scenes with music and QR codes, all 14 alerts (queue, minimums, test, pause and skip in the stream menu), the 19 Twitch elements, viewer actions with channel points, LIVE and NOT IN STREAM tags, players' Twitch logins in the room list; the stream sent from the core (RTMP/RTMPS, the desktop's reconnect and dropping); every premium look with its alerts, the look of the week, Coming <weekday>, Tell me on <weekday>, installing by themselves, this week's look window with its skin, next week's skin teased. From a friend's session, one's own console or game computer, and while hosting (Android also while sharing This device). Not built: iOS live while sharing This device (the broadcast extension), Android HDR to normal colour, the alert card on one's own screen; OBS addresses and Export for OBS (a computer thing). Untested with real Twitch and devices |

## Settings and the rest

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| Settings (name, picture, network, meeting point, stream quality, sound, controllers, hosting) | ✅ | ✅ | ✅ | picture size; game, voices and room music each with its volume; controller test and rumble strength (the desktop's six levels); meeting point and STUN server; hosting (friends in a web browser, the relay); own servers (meeting point, public rooms list, page for browsers, address lookup), checked before saving; streamer mode; the log with personal details hidden, detailed logs, share it, report a problem; setting sets (new, switch, rename, delete, to and from a file, between Android and iOS where both keep a setting the same way); This device's picture size, frame rate and bit rate; About with the desktop's credits and licence. Untested on devices: set switching, the log on iOS, 1440p/4K encoding |
| Speakers and microphone (Devices) | ✅ | ✅ | ✅ | Settings › Devices, also for the voice chat, applied at once in a session. Android: every output and input the system lists, a Bluetooth microphone in call mode. iOS: System default, this iPhone's speaker, iOS's own route picker (AirPlay, Bluetooth), the microphones iOS offers. Untested: Bluetooth SCO, USB and HDMI sound, AirPlay |
| Picture colours (brightness, contrast, saturation, hue, gamma, temperature) | ✅ | ✅ | ✅ | Settings › Colour with the desktop's ranges and Custom / Neutral; neutral keeps the direct path, adjusted goes through a GL stage (Android) or Core Image (iOS), 8-bit, so HDR is lost while adjusted. Latency and battery untested on devices |
| Mouse pointer hidden while streaming | ✅ | ✅ | ✅ | Settings › Mouse pointer, for a mouse on a tablet, Chromebook or iPad. Untested on devices |
| Local automation and the command line | ✅ | 🟡 | 🟡 | Android: intents (Join, Share, Play a console), shortcuts, and the desktop API's status, list, lock, mode, kick, admit and say as broadcasts with the key (Settings › Automation). iOS: Shortcuts and Siri (App Intents) and quick actions. Not yet: join policy, room size, new invite, start over, turns, kick with block, the events stream, and the options --name, --controller-only, --passcode, --dualsense, --profile, --exit-app-on-stream-exit; picture fit with the guest options |
| The desktop's other settings that mean something on a phone | ✅ | ✅ | ✅ | built: words in notifications (off as on the desktop), cleaner voice (the system's noise and echo filters), warn about weak Wi-Fi, controller only (I play on the TV, also for one's own console); with one's own console: console microphone at the start and the weak-connection choices; closing the stream (Ask me, Rest mode, Leave it on), when the device sleeps (rests one's own console), reconnect by itself (one's own console, and a guest rejoining for 90 s), the stream menu on the controller's buttons (L1+R1+L3+R3; iOS moves around the menus with the controller); the sound buffer (10–100 ms); the microphone and speaker tests; teaching a controller its buttons, buttons by position, the controller while another app is in front (iOS: GameController's background events; Android: only a DualSense on the app's cable), touchpad from the D-pad. Settings › Picture: vertical sync, frame delivery, Your screen (colour space, brightness curve, peak brightness, contrast), the renderer's scaling, deinterlacing, debanding, sigmoidization, peak detection (iOS only: Android's GLES has no compute shaders) and colour mapping, the quality preset. Not on a phone: window size, renderer backend, Vulkan's deferred swap. Untested on devices: real HDR on the renderer's path, its speed on weak phones and TV sticks, pacing at 90/120 Hz, sleeping and rest, the reconnect loops, the sound buffer, the tests, odd controllers, iOS background controllers |
| The intro film | ✅ | ✅ | ✅ | the desktop's film in the apps' words (one's PlayStation, game computer, This device), rendered to `mobile/intro/raw`: by itself at the first start, again from How it works; upright on a phone held upright; its doors pressed where it draws them |
| Supporter key, Ko-fi codes, skins | ✅ | ✅ | ✅ | Settings › Controller skins: the page's skins page (web/looks.html) with the project's skins (try on, wear, choose with a code's credits), codes from Ko-fi, membership keys; proofs and the installation key as the desktop's |
| Gifts to friends | ✅ | ✅ | ✅ | Friends › a friend's ⋯ › Give a gift… (or the chat's ⋯): the page's gift sheet and card (web/js/friends/giftview.js) in the friends web view; Open the gift redeems on the Controller skins page (LooksWeb redeem → ctFriends.giftOpened); a browser gives gifts and shows the code of one it gets (skins are worn in the apps) |
| Ko-fi purchases linked by e-mail | ✅ | ✅ | ✅ | Settings › Controller skins › Bought on Ko-fi (looks.html: Your Ko-fi e-mail, the purchases, Use it here) and the gift sheet (Your purchases not used yet, given without a code); the owner token comes from the app (`identity` in friendsapp.js). docs/kofi-link.md |
| Updates | ✅ (in the app) | ✅ | 🟡 | Android: Settings › Updates installs the release's APK, checked against its `.sha256`, with Android's confirmation; at every start (`mobile/README.md`, "Updates and signing"). iOS: a notice of a new version (the latest release's IPA) at every start; installing through re-signing or, later, the store |
| Stores | – | ⬜ | ⬜ | later: Play Store, Amazon Appstore, App Store (needs an Apple Developer account) |

## While hosting, and on the game picture (2026-12-07)

| | Desktop | Android, TV | iPhone, iPad | Notes |
| :--- | :---: | :---: | :---: | :--- |
| "Weak connection" over the picture | ✅ | ✅ | ✅ | one rule everywhere, the page's too (`coplay/include/coplay/weaknote.h`, `web/js/weaknote.js`, the core's "weak" in each stats JSON): over the last ten seconds more lost on the way than Settings' share, and frames lost for it; three seconds more once shown. Repaired loss alone never shows it |
| Bit rate while playing, changed at once | ✅ | ✅ | ✅ | desktop: This computer, a game computer (1.0.0 and newer) at once; a console's starts its stream anew, the room staying (QmlBackend::restartConsoleStream). Apps: This device in the room panel, a game computer in its stream menu (`ct_gc_set_bitrate`); a console's from a phone: not yet (its stream would start anew) |
| Whose sound friends hear | ✅ | ✅ | 🟡 | desktop (This computer): with what is shared, everything, one program, none, on the Host page and while playing. Android (This device): what the apps play, one app, none. iOS: what the apps play or none (a broadcast gets all apps' sound together) |
| Another source while hosting, the room kept | ✅ | ✅ | 🟡 | the room panel's You share › Change… opens the Host page in its switching way (only what to share). Desktop: the session is made anew on the same port with the same invite, the guests come back by themselves to the room as it was (coplay HostMemory: who was let in, who plays, their places; the lock, size, door and who controls). Apps: the core shares the new source in the running room (ct_host_share_*), the old one stays shared until the new one plays. iOS: not to or from This device (its room lives in the screen broadcast). A console's bit rate still needs a new session |

## The order

1. **Phase 1, a guest like the desktop's (done 2026-12-02):** picture choice, the statistics' levels,
   turns, mode switch, muting a player, the chat's replies, reactions, read marks and link previews,
   players' pictures, battery, who talks, my picture, recent sessions, rumble on iOS.
2. **Phase 2 (done 2026-12-02, real devices untested):** friends, webcams, room music's player,
   controller skins and the overlays on the game picture, supporter key and Ko-fi codes, the
   settings pages, the Android app's own updates. Playing music of one's own to the room and push
   notifications: later.
3. **Phase 3 (done 2026-12-02, untested with real consoles and devices):** a PS5 or PS4 and a game
   computer of your own, DualSense effects, keyboard and mouse, remote desktop.
4. **Phase 4 (done 2026-12-02, real devices untested):** hosting from Android and iOS as the
   desktop's Host page: one's own console or game computer, or This device's screen; friends in a
   web browser, public rooms with their pictures, room codes, the relay, the host's voice chat,
   sharing in the background; friends' control of an Android phone; the intro film.
5. **Phase 5 (2026-12-03, real devices untested):** Remote Play away from home over PSN, DualSense
   haptics and Android's adaptive triggers (on a cable), HDR, playing music of one's own to the
   room, the chat's shortcodes and one's own link previews, choosing the statistics line, friends'
   news while the app is closed.

Every phase is tested as the first one: the core against a real co-play host, the Android app in the
emulator against `coplay-sim`, the iOS app in the simulator; and on the owner's devices (Fire TV
sticks, NVIDIA Shield, a Samsung tablet, the AYN Thor, a Fire HD 10, an iPad and an iPhone).
