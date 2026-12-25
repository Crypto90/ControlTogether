# Later

Ideas that are agreed on but not scheduled yet.

## An upright overlay for OBS

Wanted on 2026-12-21. The app streams an upright picture of its own since 1.4.3 (`docs/live-streaming.md`): the
people with their webcams and controllers, the viewer queue's card, the stream scenes and the alerts, kept out of
what TikTok and YouTube lay over a stream. Who streams with OBS gets the wide pages only (`gui/res/overlay`). What it
would be: the same pages standing upright, 1080 x 1920, at addresses of their own for a vertical canvas in OBS
(the Aitum Vertical plugin), with

- the display (`/`), the scenes (`/scene`) and the alerts (`/alerts`) upright, laid out by the shared
  `web/js/live/uprightlayout.js`, and the looks' upright spots;
- the same switches as the app's upright picture (layout, webcams, controllers, queue, alerts), entrances and emotes
  too, and arrange mode;
- both canvases changing scenes at the same moment, as they do in the app.

## A newer web engine in the Linux app

Looked into on 2026-12-24. The Linux app draws browser sources and the PSN sign-in with Qt WebEngine 6.9.3. Settings →
Browser sources says up to when that has security fixes, once it is more than a year ago
(`WebSources::engineFixesUntil`). Windows, Android and iOS use the system's own engine.

Why there is no small step:

- 6.9.3 is the last Qt 6.9, and a web engine only goes with the Qt it was built for.
- Qt's own builds from 6.10 on need glibc 2.34 on x86_64. The image the AppImage is built in is Ubuntu 20.04 with
  glibc 2.31: they do not even start there. For aarch64 (Ubuntu 24.04) they would, but the two apps should not differ.
- Ubuntu 20.04 has no Qt 6 of its own, and building the engine takes hours for each processor type.

What it takes:

1. A builder image of the project's own, on a system with glibc 2.34 or a little newer that still gets fixes, with
   the newest Qt (its web engine too) and what `scripts/ci/build-linux.sh` expects; named by its digest in
   `.github/workflows/build.yml`. The AppImage then needs that glibc: Ubuntu 20.04 and Debian 11 are left behind,
   SteamOS is not. What the build makes itself today because Ubuntu 20.04 has it too old, it finds there.
2. The same Qt for Windows (`scripts/ci/setup-windows-cross.sh`) in the same step: the check of the app's QML in the
   Linux build stands for both.
3. Trying it before a release: browser sources on the wide and the upright picture with their sound
   (`webpages-test`, which needs a display; Xvfb does), the PSN sign-in, the engine's sandbox on Ubuntu 24.04 and SteamOS,
   Wayland and X11, Game Mode.
4. From then on every patch release of Qt, and a line in the build's log with the engine's
   `qWebEngineChromiumSecurityPatchVersion()`.

## Joining without opening router ports

Hole punching through a meeting point is done (version 0.1.3,
`docs/nat-traversal.md`), and so is opening the two ports on the router over
UPnP while sharing (0.7.0, "The router opens the ports" there). What is left:

- **NAT-PMP / PCP.** The same as UPnP for routers that speak only these
  (Apple's AirPort, some newer routers and providers' boxes): ask for the
  forwarding, renew it, take it back. PCP can also ask a provider's carrier-grade
  NAT, where UPnP cannot help; few providers allow it. Would sit next to
  `gui/src/coplayupnp.cpp` (libnatpmp, or the few packets by hand).
- **IPv6 pinholes** (UPnP's WANIPv6FirewallControl): over IPv6 hole punching
  gets through home routers' firewalls already, so only worth it if a router
  turns up that blocks it.
- **UPnP with real routers.** Tested against a stand-in router only
  (`test/upnp/fake_igd.py`); FritzBox, Speedport, Vodafone's boxes and an
  OpenWrt router with miniupnpd are the ones to try.
- **A relay for the stream itself** was first ruled out (2026-11-20) for its
  bandwidth, several Mbit/s per friend. It came in 0.7.0 as an option: a host's
  own relay, or the project's relay for supporters (`docs/relay.md`).
  Connections that hole punching cannot make need the forwarded port, a relay
  or a VPN.

## Joining from a web browser

Done: friends join with only a browser, see `docs/web-guests.md`, on a phone or a
tablet too (the controls on the screen have an upright layout since 0.5.0), and the
stream menu works with the controller. What is left:

- **A DualSense opened directly** (touchpad, motion sensors, adaptive
  triggers, light bar; Chrome and Edge) is checked against the controller's report
  layout with built reports (`test/web`), but not yet with a real controller.
- **The battery of other controllers** in a browser: the Gamepad API has none, so only a
  DualSense opened directly shows its charge there.
- **The game's haptics** stay with the app: a browser turns them into rumble,
  because browsers have nothing finer.

## Guests wake the console

Wanted on 2026-11-22 ("wenn der host das erlaubt, wäre das sinnvoll"); built the same day
(packet `WakeUp`, `StreamInfo::console_asleep`, `kParticipantMayWake`; the room is a session
without a console, `StreamSession::asleep_room`, made by `QmlBackend::enterAsleepRoom()` and
left by `wakeAsleepConsole()`). Not tested with a real console yet. What it was designed as:
Today the session and the room end when the console goes to sleep (also when a guest who may
puts it to sleep), so nobody is left to ask. The idea:

- **Host page, off by default:** "Keep the room while the console sleeps: friends may wake it".
- When the console sleeps, the host's app ends the console session but keeps the room: guests
  stay in (or join it from the list, which says "Console asleep"), see a still picture with
  "The console is asleep", and those allowed get a **Wake the console** button.
- A guest's wish to wake goes to the host's app (a new packet), which wakes the console the
  way it does itself (Wakeup with the registration key), connects again and hosts as before;
  guests come back on their own, as after a lost console today.
- The host's app must be running (on a computer that does not sleep); the app keeps the
  computer awake only while somebody is in the room.

## A game on this computer, and Xbox

See [pc-source.md](pc-source.md).

- **A built-in Xbox client**: connecting to the Xbox console directly, like the app does with a
  PlayStation, instead of through the Xbox app. Decided for later on 2026-11-22: there is no Xbox
  to test with yet (maybe a Series X|S later). Xbox Cloud Gaming speaks nearly the same protocol
  (WebRTC with H.264, Opus and input over data channels, libdatachannel is in the app already)
  and needs only a Microsoft account, so it is the way to start without a console: login, start a
  game, picture and sound to a file, one button press. Gains over sharing the Xbox app's window:
  friends play from a Mac too, no capture or encoding on the host, maybe a controller each.

Built since: mouse and keyboard together (section 7 of pc-source.md) and player numbers next
to the names, both in 0.5.0.
