// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.File

/** A session we were in, for Recent sessions on the start screen. */
data class Recent(val invite: String, val host: String, val time: Long)

/** What the app keeps between starts: recent sessions, our picture. */
class Keep(private val context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private val avatarFile = File(context.filesDir, "avatar.jpg")

    fun recent(): List<Recent> = runCatching {
        val a = JSONArray(prefs.getString("recent", "[]"))
        (0 until a.length()).map { a.getJSONObject(it) }.map { Recent(it.getString("invite"), it.optString("host"), it.optLong("time")) }
    }.getOrDefault(emptyList())

    /** The newest first, eight at most, one entry per host. */
    fun remember(invite: String, host: String): List<Recent> {
        val list = (listOf(Recent(invite, host, System.currentTimeMillis())) + recent().filter { it.invite != invite && (host.isBlank() || it.host != host) }).take(8)
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("invite", it.invite).put("host", it.host).put("time", it.time)) }
        prefs.edit().putString("recent", a.toString()).apply()
        return list
    }

    /** The host of a session we are in made a new invite and handed it to us: its entry has that one now. */
    fun renew(before: String, invite: String): List<Recent> {
        val list = recent().filter { it.invite != invite }.map { if (it.invite == before) it.copy(invite = invite) else it }
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("invite", it.invite).put("host", it.host).put("time", it.time)) }
        prefs.edit().putString("recent", a.toString()).apply()
        return list
    }

    /** Remove from this list. */
    fun forget(invite: String): List<Recent> {
        val list = recent().filter { it.invite != invite }
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("invite", it.invite).put("host", it.host).put("time", it.time)) }
        prefs.edit().putString("recent", a.toString()).apply()
        return list
    }

    var picture: Int
        get() = prefs.getInt("picture", 0)
        set(v) = prefs.edit().putInt("picture", v).apply()

    /** Sound: each its own volume, 0..100. */
    var gameVolume: Int
        get() = prefs.getInt("vol_game", 100)
        set(v) = prefs.edit().putInt("vol_game", v).apply()
    var voiceVolume: Int
        get() = prefs.getInt("vol_voice", 100)
        set(v) = prefs.edit().putInt("vol_voice", v).apply()
    var musicVolume: Int
        get() = prefs.getInt("vol_music", 80)
        set(v) = prefs.edit().putInt("vol_music", v).apply()
    /**
     * The others' controller presses heard while a session shows everybody's controller (web/js/presssounds.js
     * in the display), and how loud, 0..100: on and quiet unless changed, as the desktop's.
     */
    var pressSounds: Boolean
        get() = prefs.getBoolean("press_sounds", true)
        set(v) = prefs.edit().putBoolean("press_sounds", v).apply()
    var pressVolume: Int
        get() = prefs.getInt("press_volume", 50)
        set(v) = prefs.edit().putInt("press_volume", v.coerceIn(0, 100)).apply()
    /** Network & invites: the meeting point, and the STUN server ("" the default, "off", or one's own). */
    var meet: Boolean
        get() = prefs.getBoolean("meet", true)
        set(v) = prefs.edit().putBoolean("meet", v).apply()
    var stun: String
        get() = prefs.getString("stun", "") ?: ""
        set(v) = prefs.edit().putString("stun", v).apply()
    /**
     * The intro film: "pending" at the first start of a new installation (it shows by itself once),
     * "seen" after; an installation from before the film counts as having seen it.
     */
    var introState: String
        get() = prefs.getString("intro", null) ?: (if (prefs.contains("name") || prefs.contains("recent")) "seen" else "pending").also { introState = it }
        set(v) = prefs.edit().putString("intro", v).apply()
    /**
     * When the card after a good session last showed (SupportNotice.kt; ms since 1970, 0 never): at most
     * once in 30 days for the whole installation, not for each setting set (Sets.INSTALLATION).
     */
    var supportNoticeShown: Long
        get() = prefs.getLong("support_notice_shown", 0L)
        set(v) = prefs.edit().putLong("support_notice_shown", v).apply()

    // ---- Hosting: sharing one's console, game computer or this device with friends

    /** Friends without the app join in their web browser. */
    var hostWeb: Boolean
        get() = prefs.getBoolean("host_web", true)
        set(v) = prefs.edit().putBoolean("host_web", v).apply()
    /** The relay: 0 off, 1 the project's (a supporter key, or an access key of its own), 2 one's own (its link). */
    var relayMode: Int
        get() = prefs.getInt("relay_mode", 0)
        set(v) = prefs.edit().putInt("relay_mode", v).apply()
    var relayKey: String
        get() = prefs.getString("relay_key", "") ?: ""
        set(v) = prefs.edit().putString("relay_key", v).apply()
    var relayLink: String
        get() = prefs.getString("relay_link", "") ?: ""
        set(v) = prefs.edit().putString("relay_link", v).apply()
    /** Who gets in: 0 Join and play, 1 Join as viewers, 2 Ask to join (ct_host_new's policy). */
    var hostPolicy: Int
        get() = prefs.getInt("host_policy", 2)
        set(v) = prefs.edit().putInt("host_policy", v).apply()
    /** A public room: on the list, with its title, game and language. */
    var roomPublic: Boolean
        get() = prefs.getBoolean("room_public", false)
        set(v) = prefs.edit().putBoolean("room_public", v).apply()
    var roomTitle: String
        get() = prefs.getString("room_title", "") ?: ""
        set(v) = prefs.edit().putString("room_title", v).apply()
    var roomGame: String
        get() = prefs.getString("room_game", "") ?: ""
        set(v) = prefs.edit().putString("room_game", v).apply()
    var roomLang: String
        get() = prefs.getString("room_lang", "") ?: ""
        set(v) = prefs.edit().putString("room_lang", v).apply()
    /** Live picture in the list (a public room's picture of the game now and then). */
    var roomPreview: Boolean
        get() = prefs.getBoolean("room_preview", true)
        set(v) = prefs.edit().putBoolean("room_preview", v).apply()

    // ---- Hosting: the room's choices that hold for the next sharing too, and the Network page's

    /** PS and Share for guests. */
    var hostSystemButtons: Boolean
        get() = prefs.getBoolean("host_system_buttons", true)
        set(v) = prefs.edit().putBoolean("host_system_buttons", v).apply()
    /** Last one out may rest it. */
    var hostMaySleep: Boolean
        get() = prefs.getBoolean("host_may_sleep", false)
        set(v) = prefs.edit().putBoolean("host_may_sleep", v).apply()
    /** Room stays while it sleeps: friends can wake the console. */
    var hostKeepRoomAsleep: Boolean
        get() = prefs.getBoolean("host_keep_room_asleep", false)
        set(v) = prefs.edit().putBoolean("host_keep_room_asleep", v).apply()
    /** Mouse and keyboard (a game computer): friends you allow use theirs in the game. */
    var hostKeyMouse: Boolean
        get() = prefs.getBoolean("host_key_mouse", false)
        set(v) = prefs.edit().putBoolean("host_key_mouse", v).apply()
    /** Open the ports on the router by itself (UPnP), as the desktop has it: on at first. */
    var hostUpnp: Boolean
        get() = prefs.getBoolean("host_upnp", true)
        set(v) = prefs.edit().putBoolean("host_upnp", v).apply()
    /** Own internet address ("" found by itself). */
    var hostAddress: String
        get() = prefs.getString("host_address", "") ?: ""
        set(v) = prefs.edit().putString("host_address", v).apply()
    /** The UDP port (the desktop's 9410 at first; 0 any free one) and the one for browsers (0 the next one). */
    var hostPort: Int
        get() = prefs.getInt("host_port", 9410)
        set(v) = prefs.edit().putInt("host_port", v).apply()
    var hostWebPort: Int
        get() = prefs.getInt("host_web_port", 0)
        set(v) = prefs.edit().putInt("host_web_port", v).apply()

    // ---- The room: statistics, the chat, one's own music (as the desktop's settings)

    /** The stream statistics while playing: 0 off, 1 compact (one line of the chosen items), 2 detailed. */
    var statsLevel: Int
        get() = prefs.getInt("stats_level", 0)
        set(v) = prefs.edit().putInt("stats_level", v.coerceIn(0, 2)).apply()
    /** What the compact line shows (RoomNative.STATS_* bits). */
    var statsItems: Int
        get() = prefs.getInt("stats_items", RoomNative.STATS_DEFAULT)
        set(v) = prefs.edit().putInt("stats_items", v).apply()
    /** "Preview links I post". */
    var linkPreviews: Boolean
        get() = prefs.getBoolean("link_previews", true)
        set(v) = prefs.edit().putBoolean("link_previews", v).apply()
    /** Hosting: "Guests control the music" and "Guests play music to the room" (both off at first). */
    var musicGuestsControl: Boolean
        get() = prefs.getBoolean("music_guests_control", false)
        set(v) = prefs.edit().putBoolean("music_guests_control", v).apply()
    var musicGuestsPlay: Boolean
        get() = prefs.getBoolean("music_guests_play", false)
        set(v) = prefs.edit().putBoolean("music_guests_play", v).apply()

    /** How strongly the controller rumbles: 0 off … 3 normal … 5 very strong (the desktop's levels). */
    var rumbleLevel: Int
        get() = prefs.getInt("rumble_level", 3)
        set(v) = prefs.edit().putInt("rumble_level", v.coerceIn(0, 5)).apply()

    // ---- A guest's choices (the same keys and defaults as the iOS app's)

    /** Join "With my controller only": no picture or sound here (one sits in front of the same TV). */
    var controllerOnly: Boolean
        get() = prefs.getBoolean("controller_only", false)
        set(v) = prefs.edit().putBoolean("controller_only", v).apply()
    /** Take part in the voice chat at a session's start, and with the microphone muted. */
    var voiceOn: Boolean
        get() = prefs.getBoolean("voice_on", true)
        set(v) = prefs.edit().putBoolean("voice_on", v).apply()
    var voiceStartMuted: Boolean
        get() = prefs.getBoolean("voice_start_muted", false)
        set(v) = prefs.edit().putBoolean("voice_start_muted", v).apply()
    /** Lower the music while someone talks; the room's music off for us. */
    var musicDuck: Boolean
        get() = prefs.getBoolean("music_duck", true)
        set(v) = prefs.edit().putBoolean("music_duck", v).apply()
    var musicMuted: Boolean
        get() = prefs.getBoolean("music_muted", false)
        set(v) = prefs.edit().putBoolean("music_muted", v).apply()
    /** The webcam: "front" or "back", its picture size (0 Small, 1 Medium, 2 Large), on when a session starts. */
    var camFacing: String
        get() = prefs.getString("cam_facing", "front") ?: "front"
        set(v) = prefs.edit().putString("cam_facing", v).apply()
    var camSize: Int
        get() = prefs.getInt("cam_size", 1)
        set(v) = prefs.edit().putInt("cam_size", v.coerceIn(0, 2)).apply()
    var camOnStart: Boolean
        get() = prefs.getBoolean("cam_on_start", false)
        set(v) = prefs.edit().putBoolean("cam_on_start", v).apply()
    /** Show the other players' webcams; leave me out of their streams. */
    var showCams: Boolean
        get() = prefs.getBoolean("show_cams", true)
        set(v) = prefs.edit().putBoolean("show_cams", v).apply()
    var noStreams: Boolean
        get() = prefs.getBoolean("no_streams", false)
        set(v) = prefs.edit().putBoolean("no_streams", v).apply()
    /** The picture on the screen: "fit", "zoom" or "stretch", the zoom (-1..4, -1 "No black bars"). */
    var pictureFit: String
        get() = prefs.getString("picture_fit", "fit") ?: "fit"
        set(v) = prefs.edit().putString("picture_fit", v).apply()
    var pictureZoom: Float
        get() = prefs.getFloat("picture_zoom", 0f)
        set(v) = prefs.edit().putFloat("picture_zoom", v.coerceIn(-1f, 4f)).apply()
    /** Keyboard & mouse: the keys page's last {type:'keys'} message, as it came ("" nothing set yet). */
    var keysJson: String
        get() = prefs.getString("keys_json", "") ?: ""
        set(v) = prefs.edit().putString("keys_json", v).apply()
    /** Just talk: the lobby (true) or the plain view. */
    var lobby: Boolean
        get() = prefs.getBoolean("lobby", true)
        set(v) = prefs.edit().putBoolean("lobby", v).apply()
    /** Emotes: the pack the controller's wheel sends from (the picker's and the wheel's last); the wheel on or off. */
    var emotePack: String
        get() = prefs.getString("emote_pack", "free") ?: "free"
        set(v) = prefs.edit().putString("emote_pack", v).apply()
    var emoteWheel: Boolean
        get() = prefs.getBoolean("emote_wheel", true)
        set(v) = prefs.edit().putBoolean("emote_wheel", v).apply()

    // ---- Controller skins (looks.html says what is chosen; the app keeps what a session needs)

    /** One's look: a Native.LOOK_*, the free colours' names, the skin worn and its version. */
    var lookKind: Int
        get() = prefs.getInt("look_kind", Native.LOOK_NONE)
        set(v) = prefs.edit().putInt("look_kind", v).apply()
    var lookColour: String
        get() = prefs.getString("look_colour", "") ?: ""
        set(v) = prefs.edit().putString("look_colour", v).apply()
    var lookColourDs4: String
        get() = prefs.getString("look_colour_ds4", "") ?: ""
        set(v) = prefs.edit().putString("look_colour_ds4", v).apply()
    var lookColourXb: String
        get() = prefs.getString("look_colour_xb", "") ?: ""
        set(v) = prefs.edit().putString("look_colour_xb", v).apply()
    var lookSkin: String
        get() = prefs.getString("look_skin", "") ?: ""
        set(v) = prefs.edit().putString("look_skin", v).apply()
    var lookSkinVersion: Int
        get() = prefs.getInt("look_skin_version", 0)
        set(v) = prefs.edit().putInt("look_skin_version", v).apply()
    /** The Controller shape: "" Automatic, "ds", "ds4" or "xb". */
    var shape: String
        get() = prefs.getString("look_shape", "") ?: ""
        set(v) = prefs.edit().putString("look_shape", v).apply()
    var supporterKey: String
        get() = prefs.getString("supporter_key", "") ?: ""
        set(v) = prefs.edit().putString("supporter_key", v).apply()
    /** One's nameplate as chosen on Controller skins ("" for none); shown only while one owns it (ownPlate()). */
    var plate: String
        get() = prefs.getString("plate", "") ?: ""
        set(v) = prefs.edit().putString("plate", v).apply()

    /**
     * The nameplate friends and everybody in a session see (docs/controller-skins.md "Nameplates"): the
     * one chosen, while it is one's own (a supporter's, or by a proof kept here); "" for none.
     * `look` is ownLook() where the caller has it already (whether one supports the project).
     */
    fun ownPlate(look: OwnLook = ownLook()): String = platePicked(look.supporter, look.seed, look.proofs)

    private fun platePicked(supporter: Boolean, seed: ByteArray?, kept: String): String {
        val id = plate
        // The apps' own or a look's own of the looks server's list: by its form (the proof says whose it is)
        if (id.isEmpty() || !Regex("^[a-z0-9][a-z0-9-]{0,31}$").matches(id)) return ""
        // A supporter has every one sold; Kindred (Bring your friends) only by its proof
        if (supporter && id != "kindred") return id
        return if (seed != null && Native.plateOwned(id, kept, seed)) id else ""
    }

    /** One's entrance as chosen on Controller skins ("" for Pop in); worn only while one owns it (ownEntrance()). */
    var entrance: String
        get() = prefs.getString("entrance", "") ?: ""
        set(v) = prefs.edit().putString("entrance", v).apply()

    /**
     * The entrance everybody sees one arrive in (docs/entrances.md): the one chosen, while it is one's own (a
     * supporter's, but Kindred; or by a proof kept here); "" for Pop in. As ownPlate().
     */
    fun ownEntrance(look: OwnLook = ownLook()): String = entrancePicked(look.supporter, look.seed, look.proofs)

    private fun entrancePicked(supporter: Boolean, seed: ByteArray?, kept: String): String {
        val id = entrance
        // The apps' own or a look's own of the looks server's list: by its form; never Pop in, everybody's
        if (id.isEmpty() || id == "hello" || !Regex("^[a-z0-9][a-z0-9-]{0,31}$").matches(id)) return ""
        // A supporter has every one sold; Kindred (Bring your friends) only by its proof
        if (supporter && id != "kindred") return id
        return if (seed != null && Native.entranceOwned(id, kept, seed)) id else ""
    }

    /** The looks server's proofs of what this installation bought, and the supporter's one, one per line. */
    var proofs: String
        get() = prefs.getString("proofs", "") ?: ""
        set(v) = prefs.edit().putString("proofs", v).apply()
    /**
     * When the looks server last answered for the supporter's proof (ms), and for which key (its
     * SHA-256 in hex, never the key): asked again after six hours or for another key (LiveLooks).
     */
    var supporterProofAt: Long
        get() = prefs.getLong("supporter_proof_at", 0L)
        set(v) = prefs.edit().putLong("supporter_proof_at", v).apply()
    var supporterProofFor: String
        get() = prefs.getString("supporter_proof_for", "") ?: ""
        set(v) = prefs.edit().putString("supporter_proof_for", v).apply()

    /** 32 random bytes in base64url, made once: who this installation is to the looks server. */
    val ownerToken: String
        get() = prefs.getString("owner_token", null) ?: run {
            val b = ByteArray(32).also { java.security.SecureRandom().nextBytes(it) }
            android.util.Base64.encodeToString(b, android.util.Base64.URL_SAFE or android.util.Base64.NO_PADDING or android.util.Base64.NO_WRAP)
                .also { prefs.edit().putString("owner_token", it).apply() }
        }

    /** This installation's own key (its seed), made once; it signs the Hello for a bought skin. */
    val installationSeed: ByteArray?
        get() {
            prefs.getString("installation_seed", null)?.let { return android.util.Base64.decode(it, android.util.Base64.NO_WRAP) }
            val seed = Native.installationNew() ?: return null
            prefs.edit().putString("installation_seed", android.util.Base64.encodeToString(seed, android.util.Base64.NO_WRAP)).apply()
            return seed
        }

    private val skinsDir = File(context.filesDir, "skins")

    fun skinFile(id: String, version: Int): File = File(skinsDir.apply { mkdirs() }, "${id.filter { it.isLetterOrDigit() || it == '-' }}-v$version.psrptskin")

    /**
     * One's look for a session, with the skin's file and proof where one is worn and owned, and
     * whether we support the project: the session shows the supporter's proof for that, never the key.
     */
    fun ownLook(): OwnLook {
        val key = supporterKey.trim()
        val supporter = key.isNotEmpty() && runCatching { org.json.JSONObject(Native.supporterCheck(key)).optBoolean("valid") }.getOrDefault(false)
        val seed = installationSeed
        val kept = proofs
        if (lookKind == Native.LOOK_SKIN && lookSkin.isNotEmpty()) {
            val file = skinFile(lookSkin, lookSkinVersion).takeIf { it.exists() }?.readBytes()
            val proof = if (seed != null) Native.proofPick(kept, seed, lookSkin) ?: "" else ""
            if (file != null && Native.skinCheck(file))
                return OwnLook(Native.LOOK_SKIN, skin = file, supporter = supporter, proof = proof, seed = seed, proofs = kept,
                    plate = platePicked(supporter, seed, kept), entrance = entrancePicked(supporter, seed, kept))
        }
        if (lookKind == Native.LOOK_COLOUR || lookKind == Native.LOOK_COLOURS)
            return OwnLook(lookKind, lookColour, lookColourDs4, lookColourXb, supporter = supporter, seed = seed, proofs = kept,
                plate = platePicked(supporter, seed, kept), entrance = entrancePicked(supporter, seed, kept))
        return OwnLook(supporter = supporter, seed = seed, proofs = kept, plate = platePicked(supporter, seed, kept),
            entrance = entrancePicked(supporter, seed, kept))
    }

    /**
     * One's controller as friends and a public room show it (PadLook, docs/friends.md "Their
     * controller"): a skin worn and owned (bought, its proof here, or a supporter's), or a free
     * colour, on the shape chosen (Automatic: the PS4's or the Xbox one where only that one has a
     * colour of its own, else the PS5 one, as the desktop's LiveSkins::OwnPad); null for none.
     * `look` is ownLook() where the caller has it already.
     */
    fun ownPad(look: OwnLook = ownLook()): PadLook? {
        val own = shape.takeIf { it == "ds" || it == "ds4" || it == "xb" }
            ?: if (look.colourXb.isNotEmpty() && look.colourDs4.isEmpty()) "xb"
            else if (look.colourDs4.isNotEmpty() && look.colourXb.isEmpty()) "ds4" else "ds"
        return when (look.kind) {
            Native.LOOK_SKIN -> if (look.proof.isNotEmpty() || look.supporter) PadLook.skin(lookSkin, own) else null
            Native.LOOK_COLOUR, Native.LOOK_COLOURS ->
                PadLook.colour(look.colour, if (own == "xb") look.colourXb else if (own == "ds4") look.colourDs4 else "", own)
            else -> null
        }
    }

    /** A skin kept here (any version of it, the newest), checked; null without one. */
    fun keptSkin(id: String): ByteArray? {
        val clean = id.filter { it.isLetterOrDigit() || it == '-' }
        if (clean.isEmpty()) return null
        val files = skinsDir.listFiles { f -> f.name.startsWith("$clean-v") && f.name.endsWith(".psrptskin") } ?: return null
        return files.sortedByDescending { it.name.removePrefix("$clean-v").removeSuffix(".psrptskin").toIntOrNull() ?: 0 }
            .firstNotNullOfOrNull { f -> runCatching { f.readBytes() }.getOrNull()?.takeIf { Native.skinCheck(it) } }
    }

    fun avatar(): ByteArray? = avatarFile.takeIf { it.exists() }?.readBytes()

    fun clearAvatar() {
        avatarFile.delete()
    }

    /**
     * A picture from the gallery as the others get it: square from its middle, 256 pixels, JPEG
     * small enough for a session (at most 48 KB, as the desktop app's).
     */
    fun setAvatar(uri: Uri): ByteArray? = runCatching {
        val source = context.contentResolver.openInputStream(uri).use { BitmapFactory.decodeStream(it) } ?: return null
        val side = minOf(source.width, source.height)
        val square = Bitmap.createBitmap(source, (source.width - side) / 2, (source.height - side) / 2, side, side)
        var size = 256
        var bytes: ByteArray
        var quality = 88
        while (true) {
            val scaled = Bitmap.createScaledBitmap(square, size, size, true)
            val out = ByteArrayOutputStream()
            scaled.compress(Bitmap.CompressFormat.JPEG, quality, out)
            bytes = out.toByteArray()
            if (bytes.size <= 48 * 1024 || size <= 96) break
            if (quality > 60) quality -= 10 else size -= 32
        }
        avatarFile.writeBytes(bytes)
        bytes
    }.getOrNull()
}
