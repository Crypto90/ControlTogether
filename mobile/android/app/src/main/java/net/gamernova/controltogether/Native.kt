// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.view.Surface

/** The native side (src/main/cpp/jni.cpp): the shared co-play guest (mobile/core/include/ctmobile.h). */
object Native {
    init {
        System.loadLibrary("controltogether")
    }

    external fun version(): String
    /** "host name\nconsole" (both may be empty) when the text is an invite, else null. */
    external fun readInvite(text: String): ByteArray?
    external fun create(invite: String, name: String, playerId: Long, controller: Int, listener: SessionListener, error: Array<String?>): Long
    /** Null when in, else why not. Blocks for seconds. */
    /** Network & invites, before connect(): the meeting point on or off; STUN "" default, "off", or "host[:port]". */
    external fun setNetwork(handle: Long, meet: Boolean, stun: String): Boolean
    /** Whether a STUN server as typed is one setNetwork() takes. */
    external fun checkStun(stun: String): Boolean
    /** How our controller looks to everybody, before connect(): a LOOK_*, free colours' names, a skin's file. */
    external fun setLook(handle: Long, kind: Int, colour: String, colourDs4: String, colourXb: String, skin: ByteArray?): Boolean
    /**
     * That we support the project, before connect(): of the proofs (one per line) the supporter's one
     * valid now for this installation, signed with its key (the seed); true if there is one. Never the
     * key itself: it opens the relay, room links and looks, and a host is just another player.
     */
    external fun setSupporterProof(handle: Long, proofs: String, seed: ByteArray): Boolean
    /** Emotes (ctmobile.h): the packs this installation may send, as JSON ["free", ...]. */
    external fun emotePacks(proofs: String, seed: ByteArray?): String
    /** Before connecting: the proofs of the packs bought, signed for the session with the installation's key. */
    external fun setEmoteProofs(handle: Long, proofs: String, seed: ByteArray)
    /** The controller's emote wheel: the packs we may send ("free,neon"), the one chosen last, on or off. */
    external fun setEmotes(handle: Long, packs: String, pack: String, wheel: Boolean)
    /** Our emote (a pack, 0..7); false sooner than a second after the last. */
    external fun emote(handle: Long, pack: String, index: Int): Boolean
    /** With a bought skin, before connect(): its proof and this installation's key. */
    external fun setOwnership(handle: Long, proof: String, seed: ByteArray)
    /**
     * Our nameplate, before connect() and after setSupporterProof(): its id, with its proof among the
     * kept ones (signed with this installation's key) or as a supporter; false if neither (none is sent).
     */
    external fun setPlate(handle: Long, id: String, proofs: String, seed: ByteArray): Boolean
    /**
     * Our entrance (docs/entrances.md), before connect() and after setSupporterProof(): as setPlate(), its id
     * ("" for Pop in); false if neither proof nor supporter (none is sent: one arrives in Pop in).
     */
    external fun setEntrance(handle: Long, id: String, proofs: String, seed: ByteArray): Boolean
    /** The one-time ticket a streamer's viewer queue gave us when it called us (ct_session_set_ticket), before connecting. */
    external fun setTicket(handle: Long, ticket: String)
    /** Bring your friends: [installation key, signature] of "psrpt-vouch1 <r>" (ct_vouch_sign), or null for a malformed code. */
    external fun vouchSign(seed: ByteArray, r: String): Array<String>?
    /** The nameplates' ids, comma-separated, in their order (ct_nameplate_ids). */
    external fun nameplateIds(): String
    /** Whether a kept proof says this installation owns nameplate `id`. */
    external fun plateOwned(id: String, proofs: String, seed: ByteArray): Boolean
    /** Whether a kept proof says this installation owns entrance `id`. */
    external fun entranceOwned(id: String, proofs: String, seed: ByteArray): Boolean
    /** Everybody's inputs (onInputs), for the display on the game picture. */
    external fun wantInputs(handle: Long, on: Boolean)
    /** Your game night counts everybody's presses: the host sends their inputs while it runs (ct_session_night_inputs). */
    external fun nightInputs(handle: Long, on: Boolean)
    /** Whether a skin's file is the project's. */
    external fun skinCheck(data: ByteArray): Boolean
    /** A premium emote pack's file is the project's (ct_emote_pack_check). */
    external fun emotePackCheck(data: ByteArray): Boolean
    /** A nameplate's pictures file is the project's (ct_plate_art_check). */
    external fun plateArtCheck(data: ByteArray): Boolean
    external fun emotePackData(pack: String, emotes: String, feelings: String): Boolean
    /** A premium entrance's file is the project's (ct_entrance_check). */
    external fun entranceCheck(data: ByteArray): Boolean
    /** A supporter key as typed: {"valid","until","why"}. */
    external fun supporterCheck(key: String): String
    /** A new installation key (its seed), and its public half as the looks server names it. */
    external fun installationNew(): ByteArray?
    external fun installationPublic(seed: ByteArray): String?
    /** Of the proofs (one per line), the one for this installation and skin, valid now. */
    external fun proofPick(proofs: String, seed: ByteArray, skin: String): String?
    /**
     * The proofs to keep after the looks server answered (one per line): the fresh ones as they came,
     * and a supporter's proof of the kept ones still valid when the fresh have none. Null if too long.
     */
    external fun proofsMerge(kept: String, fresh: String): String?
    // ---- one's own PS5 or PS4 (the same listener as a friend's session; picture and sound alike)

    /** A session with one's own console (its registration from consoleRegister), or 0 and why in error[0]. */
    external fun consoleCreate(host: String, ps5: Boolean, registration: String, height: Int, fps: Int, codec: Int,
        listener: SessionListener, error: Array<String?>): Long
    external fun consoleStart(handle: Long): Boolean
    external fun consoleLoginPin(handle: Long, pin: String)
    external fun consoleSleep(handle: Long)
    /** Registering with the console's PIN and the PSN account id: its registration as JSON, or "!" and why. Blocking. */
    external fun consoleRegister(host: String, ps5: Boolean, target: Int, accountId: String, pin: String): String
    external fun consoleWake(host: String, ps5: Boolean, key: String): Boolean
    // ---- one's own PS5 or PS4 away from home, through PSN (PsnAway.kt)

    /** The certificates PSN's servers are checked against (a PEM file), once, before the calls below. */
    external fun psnCaFile(path: String)
    /** A new id of this device for signing in with PlayStation (Sony's "duid"). */
    external fun psnClientDuid(): String
    /** The account's PS5s that allow Remote Play as JSON ([{"duid","name","ps5"}]), or "!" and why. Blocking. */
    external fun psnConsoles(accessToken: String): ByteArray
    /** A session with one's own console through PSN ("" duid: the account's main PS4), or 0 and why in error[0]. */
    external fun consolePsnCreate(accessToken: String, accountId: String, duid: String, ps5: Boolean, height: Int, fps: Int, codec: Int,
        listener: SessionListener, error: Array<String?>): Long
    /** Starts a console's session: null, or why not. Through PSN it opens the way first: blocking (consoleCancel gives up). */
    external fun consoleConnect(handle: Long): String?
    /** From another thread: a consoleConnect still opening the way gives up soon; free it once that returned. */
    external fun consoleCancel(handle: Long)
    // ---- one's own game computer (controltogether-host)

    /** Game computers on the network and at the addresses (comma-separated): a JSON array. Blocking. */
    external fun gcFind(addresses: String, timeoutMs: Int): String
    external fun gcNewAppId(): String
    /** Asks it to show a PIN: "" when it shows one, else why not. Blocking. */
    external fun gcAskPin(address: String, appId: String, appName: String): String
    /** Pairing with the PIN it shows: {"key",...} as JSON, or "!" and why. Blocking. */
    external fun gcPair(address: String, appId: String, appName: String, hostId: String, pin: String): String
    external fun gcCreate(address: String, appId: String, appName: String, pairing: String, height: Int, fps: Int,
        listener: SessionListener, error: Array<String?>): Long
    /** Until its picture starts: null, or why not. Blocking. */
    external fun gcConnect(handle: Long): String?
    external fun gcCancel(handle: Long)
    /** 1 sleep, 2 restart, 3 shut down. */
    external fun gcPower(handle: Long, action: Int): Boolean
    /** 1 Game Mode, 2 Desktop Mode. */
    external fun gcSwitchMode(handle: Long, mode: Int)

    // ---- keyboard and mouse: as a controller (the desktop's converter), or to the host's computer

    const val KEYPAD_MOUSE = 0x40000000
    const val KEYPAD_WHEEL_UP = 0x40001001
    const val KEYPAD_WHEEL_DOWN = 0x40001002
    const val KEYPAD_NOTHING = 0
    const val KEYPAD_BOUND = 1
    const val KEYPAD_CATCH = 2
    external fun keypadNew(): Long
    external fun keypadFree(keypad: Long)
    /** A key (USB HID usage) or mouse button (KEYPAD_MOUSE + 1..5): KEYPAD_NOTHING, _BOUND or _CATCH. */
    external fun keypadPress(keypad: Long, input: Int, down: Boolean): Int
    external fun keypadWheel(keypad: Long, notches: Int, nowMs: Long)
    external fun keypadMove(keypad: Long, dx: Float, dy: Float, nowMs: Long)
    external fun keypadAim(keypad: Long, on: Boolean)
    external fun keypadReleaseAll(keypad: Long)
    /** [buttons, l2, r2, lx, ly, rx, ry, busy] */
    external fun keypadState(keypad: Long, nowMs: Long): IntArray
    /**
     * Mouse and keyboard to the host's computer (where it lets this player), or with `absolute` the
     * pointer at x, y (0..65535) over the picture (remote desktop; a game computer's desktop too).
     */
    external fun keyMouse(handle: Long, buttons: Int, moveX: Int, moveY: Int, wheelY: Int, wheelX: Int, keys: ByteArray?,
        absolute: Boolean, x: Int, y: Int)

    // ---- hosting from this device: one's own console or game computer shared with friends

    /** policy: 0 Join and play, 1 Join as viewers, 2 Ask to join. */
    external fun hostNew(name: String, avatar: ByteArray?, maxGuests: Int, policy: Int, listener: HostListener): Long
    /** Before hostStart: the meeting point and the STUN server, as setNetwork. */
    external fun hostNetwork(host: Long, meet: Boolean, stun: String): Boolean
    /** Before hostStart: friends in a web browser too; false when this build cannot. */
    external fun hostWeb(host: Long, on: Boolean): Boolean
    /** Before hostStart: 0 no relay, 1 the project's (key: a supporter or access key), 2 one's own (key: its link). Null, or why not. */
    external fun hostRelay(host: Long, mode: Int, key: String): String?
    /** Whether this build knows the project's relay. */
    external fun relayOffered(): Boolean
    /** The room for invites and the list of public rooms (JSON: public, title, game, lang, console, titleId, gc). */
    external fun hostRoom(host: Long, json: String)
    external fun hostSupporter(host: Long, key: String)
    /** The host's own nameplate ("" for none), which the app checked it owns (Keep.ownPlate()): everybody sees it. */
    external fun hostPlate(host: Long, id: String)
    /** The host's own entrance ("" for Pop in), which the app checked it owns (Keep.ownEntrance()): everybody sees it. */
    external fun hostEntrance(host: Long, id: String)
    /** The host's controller for the list of public rooms: kind 0 none, 1 a free colour (what, own), 2 a skin (what: its id). */
    external fun hostPad(host: Long, kind: Int, what: String, own: String, shape: String, proof: String, seed: ByteArray?)
    /** A public room's picture of the game (JPEG, at most 640 x 360 and 48 KB), and the players' pictures (64 x 64 JPEGs, null for none). */
    external fun hostRoomPicture(host: Long, jpeg: ByteArray)
    // Your game night (ct_night_*, GameNight.kt): one for the evening, stepped every half second with the session
    // that runs now; a step gives a moment's id (upper 32 bits) and how long before now its picture is from (lower)
    external fun nightNew(): Long
    external fun nightStep(night: Long, session: Long): Long
    external fun nightStepHost(night: Long, host: Long): Long
    external fun nightKept(night: Long): ByteArray
    external fun nightEnd(night: Long): ByteArray
    external fun nightFree(night: Long)
    external fun hostRoomFaces(host: Long, faces: Array<ByteArray?>)
    /** The invite for friends, or "!" and why. */
    external fun hostStart(host: Long, address: String): String
    /** This device's own screen as what is shared: its size and frame rate; then its encoder's H.264 and its sound. */
    external fun hostShareDevice(host: Long, width: Int, height: Int, fps: Int)
    /** Just talk, as the desktop's Host page: no game, the players talk, write and see each other. */
    external fun hostShareTalk(host: Long)
    external fun hostDeviceVideo(host: Long, data: java.nio.ByteBuffer, offset: Int, size: Int)
    external fun hostDeviceAudio(host: Long, pcm: ShortArray, frames: Int, channels: Int, rate: Int)
    /** The host's own voice chat, as setMic and mic. */
    external fun hostSetMic(host: Long, open: Boolean, muted: Boolean)
    /** The host's webcam on or off as everybody sees it, and while on its pictures (JPEG). */
    external fun hostCamera(host: Long, on: Boolean)
    external fun hostCam(host: Long, jpeg: ByteArray)
    /** Lets a friend touch this device's screen (their pointer: HostListener.onPointer), or not. */
    external fun hostDesktop(host: Long, slot: Int, allowed: Boolean)
    external fun hostMic(host: Long, pcm: ShortArray, count: Int, rate: Int)
    /** Shares what a session (one's own console or game computer) plays. */
    external fun hostShare(host: Long, session: Long)
    /** 0 Together, 1 One at a time, 2 Only me, 3 Each their own controller. */
    external fun hostMode(host: Long, mode: Int)
    external fun hostAdmit(host: Long, id: String, allow: Boolean)
    external fun hostKick(host: Long, slot: Int)
    external fun hostLock(host: Long, locked: Boolean)
    external fun hostChat(host: Long, text: String): Int
    external fun hostFree(host: Long)

    // ---- hosting: room controls (the desktop's player menu, room panel and Network page)

    /** Let them play (true) or Only let them watch. */
    external fun hostCanControl(host: Long, slot: Int, on: Boolean)
    /** Mute for everybody: their microphone no longer reaches the others. */
    external fun hostSilence(host: Long, slot: Int, on: Boolean)
    /** Remove and block. */
    external fun hostBlock(host: Long, slot: Int)
    /** Room size: friends besides the host, 1..7 (15 with a relay); what holds. */
    external fun hostMaxGuests(host: Long, n: Int): Int
    /** Who gets in from now on: 0 Join and play, 1 Join as viewers, 2 Ask to join. */
    external fun hostJoinPolicy(host: Long, policy: Int)
    /** Make a new invite; End for everyone, new invite. */
    external fun hostNewInvite(host: Long)
    external fun hostStartOver(host: Long)
    /** PS and Share for guests. */
    external fun hostSystemButtons(host: Long, on: Boolean)
    /** Last one out may rest it; Room stays while it sleeps (friends can wake the console). */
    external fun hostMaySleep(host: Long, on: Boolean)
    external fun hostMayWake(host: Long, on: Boolean)
    /** The console sleeps and the room stays (true), or not any more. */
    external fun hostAsleep(host: Long, on: Boolean)
    /** Mouse and keyboard for a friend (a game computer), and for newcomers. */
    external fun hostKeyMouse(host: Long, slot: Int, on: Boolean)
    external fun hostKeyMouseNewcomers(host: Long, on: Boolean)
    /** Live picture in the list. */
    external fun hostPreview(host: Long, on: Boolean)
    /** Before hostStart: the UDP ports (0 any; the browsers' 0: the next one), the own internet address, UPnP. */
    external fun hostPorts(host: Long, port: Int, webPort: Int): Boolean
    external fun hostPublicAddress(host: Long, address: String)
    external fun hostUpnp(host: Long, on: Boolean)

    /** Looking for consoles (and at `address` too): the listener's onFound gets each as JSON; 0 without a network. */
    external fun finderNew(address: String, listener: FinderListener): Long
    external fun finderFree(handle: Long)

    /** Our picture for the others (an image file, at most 48 KB), before connect(). */
    external fun setAvatar(handle: Long, data: ByteArray)
    external fun connect(handle: Long): String?
    external fun cancel(handle: Long)
    external fun start(handle: Long)
    external fun setSurface(handle: Long, surface: Surface?)
    external fun setPad(handle: Long, buttons: Int, l2: Int, r2: Int, lx: Int, ly: Int, rx: Int, ry: Int)
    external fun setController(handle: Long, kind: Int)
    external fun setBattery(handle: Long, battery: Int)
    external fun wake(handle: Long)
    /** 0 the host decides, 1 the original picture, 2 the smaller one. */
    external fun setPicture(handle: Long, choice: Int)
    external fun setCamera(handle: Long, on: Boolean)
    /** One picture of our webcam (JPEG). */
    external fun cam(handle: Long, jpeg: ByteArray)
    /** A control of the room's music: 1 play, 2 pause, 3 next, 4 previous, 5 seek, 6 play the list's song at `track`, 7 put it next. */
    external fun music(handle: Long, action: Int, track: Int, position: Int)
    external fun passControl(handle: Long, slot: Int)
    external fun endTurn(handle: Long)
    /** A game computer: 1 Game Mode, 2 Desktop Mode. */
    external fun switchMode(handle: Long, mode: Int)
    external fun chatReply(handle: Long, text: ByteArray, reply: Int): Int
    external fun react(handle: Long, seq: Int, emoji: ByteArray, on: Boolean)
    external fun chatDelete(handle: Long, seq: Int)
    external fun setMic(handle: Long, open: Boolean, muted: Boolean)
    /** Our microphone: mono 16-bit samples at any rate. */
    external fun mic(handle: Long, pcm: ShortArray, count: Int, rate: Int)
    external fun chatRead(handle: Long, seq: Int)
    external fun chat(handle: Long, text: ByteArray): Int
    /** Numbers for the statistics, and "weak": the "Weak connection" note shows (the desktop's and the page's rule). */
    external fun stats(handle: Long): ByteArray
    /** Settings › Sound & Wi-Fi › "Warn about weak Wi-Fi" (per cent) for "weak" in every stats(). */
    external fun setWeakWarning(percent: Int)
    external fun free(handle: Long)
    external fun roomCodeAlias(digits: String): ByteArray?
    external fun roomCodeOpen(digits: String, alias: ByteArray, sealed: String): String?

    // Buttons, as the desktop app's
    const val CROSS = 1 shl 0
    const val CIRCLE = 1 shl 1
    const val SQUARE = 1 shl 2
    const val TRIANGLE = 1 shl 3
    const val LEFT = 1 shl 4
    const val RIGHT = 1 shl 5
    const val UP = 1 shl 6
    const val DOWN = 1 shl 7
    const val L1 = 1 shl 8
    const val R1 = 1 shl 9
    const val L3 = 1 shl 10
    const val R3 = 1 shl 11
    const val OPTIONS = 1 shl 12
    const val SHARE = 1 shl 13
    const val TOUCHPAD = 1 shl 14
    const val PS = 1 shl 15

    const val LOOK_NONE = 0
    const val LOOK_COLOUR = 1
    const val LOOK_SKIN = 2
    const val LOOK_COLOURS = 3

    const val CONTROLLER_NONE = 0
    const val CONTROLLER_DUALSENSE = 1
    const val CONTROLLER_XBOX = 2
    const val CONTROLLER_OTHER = 3
    const val CONTROLLER_DUALSHOCK4 = 4

    const val END_HOST_ENDED = 0
    const val END_REMOVED = 1
    const val END_LOST = 2
    const val END_HOST_RECONNECTING = 3
    /** We came from a streamer's viewer queue and our turn is over (CT_END_TURN_OVER): "Get in line again", never joined again by itself. */
    const val END_TURN_OVER = 4
}

/** What the native side tells a session; called from its threads. Texts come as UTF-8 bytes. */
interface SessionListener {
    fun onWaiting()
    /** Somebody answered who did not show that they made the invite: the host is still looked for. */
    fun onLooking()
    fun onState(json: ByteArray)
    fun onChat(json: ByteArray)
    /** stream: 0 the game, 1 the room's music, 16 + slot a player's voice. */
    fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int)
    fun onRumble(left: Int, right: Int)
    fun onEnded(reason: Int)
    /** A picture the state or the chat names by its hash. */
    fun onBlob(hash: String, data: ByteArray)
    /** Read marks, reactions, deleted messages (JSON). */
    fun onMarks(json: ByteArray)
    /** A player's webcam: one whole picture (JPEG). */
    fun onCam(slot: Int, jpeg: ByteArray)
    /** The room's music (JSON). */
    fun onMusic(json: ByteArray)
    /** Everybody's inputs (JSON), while asked for. */
    fun onInputs(json: ByteArray)
    /** One's own console says something (JSON with "event"): its login PIN wanted, its LED, its triggers. */
    fun onConsole(json: ByteArray)
    /** Somebody's emote, ours too, or the controller's emote wheel (JSON, ct_callbacks.emote). */
    fun onEmote(json: ByteArray) {}
    /** One POST to the meeting point: "status\nbody" as bytes, or null when no answer came. */
    fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray?
}

/** Consoles found on the network (Native.finderNew). */
interface FinderListener {
    fun onFound(json: ByteArray)
}

/** A host on this device (Native.hostNew): who is here, the chat, the meeting point's and the list's requests. */
interface HostListener {
    fun onState(json: ByteArray)
    fun onChat(json: ByteArray)
    /** A friend's voice (stream 16 + their slot), decoded. */
    fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int)
    /** A player's picture by its hash. */
    fun onBlob(hash: String, data: ByteArray)
    /** Sharing this device: the encoder's next frame should be a key frame. */
    fun onKeyframe()
    /** A friend's webcam: one whole picture (JPEG). */
    fun onCam(slot: Int, jpeg: ByteArray)
    /** A friend the host lets touch this device points at the picture (0..65535), buttons held, the wheel; gone: let go. */
    fun onPointer(slot: Int, buttons: Int, x: Int, y: Int, wheel: Int, gone: Boolean)
    fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray?
    /** The chat's read marks, reactions and deleted messages (JSON, as a guest's onMarks). */
    fun onMarks(json: ByteArray) {}
    /** Somebody knocks, a friend asks to wake the console, the last one out put it to rest (JSON with "event"). */
    fun onEvent(json: ByteArray)
    /** Somebody's emote, ours too, or the controller's emote wheel (JSON, ct_callbacks.emote). */
    fun onEmote(json: ByteArray) {}
}
