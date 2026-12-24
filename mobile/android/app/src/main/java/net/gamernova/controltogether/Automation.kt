// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.Activity
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import androidx.core.content.pm.ShortcutInfoCompat
import androidx.core.content.pm.ShortcutManagerCompat
import androidx.core.graphics.drawable.IconCompat
import org.json.JSONArray
import org.json.JSONObject
import java.security.SecureRandom
import kotlin.concurrent.thread

/**
 * What the desktop's command line and local automation do (docs/automation.md), on Android:
 *
 * - The command line (`join <invite>`, `share`, `stream <console>`, `list`) as intents any app or
 *   shortcut can send to the app, and as its shortcuts (a long press on its icon): Join, This
 *   device, Play each of one's consoles and game computers, a recent session again.
 *     am start -a net.gamernova.controltogether.action.JOIN --es invite "controltogether://…" (or a room code;
 *       the app asks before it joins, as for every invite from outside: OutsideInvite.kt)
 *     am start -a net.gamernova.controltogether.action.SHARE                (this device's screen)
 *     am start -a net.gamernova.controltogether.action.PLAY --es console "PS5-123"  (its name or address)
 * - The local automation (Settings › Automation, off until switched on): broadcasts to
 *   net.gamernova.controltogether/.AutomationReceiver with the key in "key", answered as the
 *   desktop's HTTP requests are (JSON in the result's data, its status as the result code):
 *     am broadcast -n net.gamernova.controltogether/.AutomationReceiver \
 *       -a net.gamernova.controltogether.action.LOCK --es key "$KEY" --ez locked true
 *   STATUS, LIST, LOCK (locked), MODE (mode: together, one-at-a-time, only-me), KICK (slot),
 *   ADMIT (id, allow), SAY (text), CLIP (the last seconds of what plays, also as a guest).
 */
object Automation {
    private const val P = "net.gamernova.controltogether.action."
    const val JOIN = P + "JOIN"
    const val SHARE = P + "SHARE"
    const val PLAY = P + "PLAY"

    /** What MainActivity lends: its sharing, and starting what the intents ask for. */
    class Hooks(
        val host: () -> HostShare?,
        val clip: () -> Unit,
        /** Joins; `asked`: from another app, so the player is asked first. */
        val join: (invite: String, asked: Boolean) -> Unit,
        val shareDevice: () -> Unit,
        val playConsole: (MyConsole) -> Unit,
        val playComputer: (MyGameComputer) -> Unit,
        val problem: (String) -> Unit,
    )

    @Volatile var hooks: Hooks? = null

    private fun prefs(context: Context) = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    /** Local automation: off until it is switched on. */
    fun isOn(context: Context) = prefs(context).getBoolean("automation_on", false)
    fun setOn(context: Context, on: Boolean) = prefs(context).edit().putBoolean("automation_on", on).apply()

    /** The key apps send with every request; made once, and again with New key… */
    fun key(context: Context): String =
        prefs(context).getString("automation_key", null)?.takeIf { it.isNotEmpty() } ?: newKey(context)

    fun newKey(context: Context): String {
        val b = ByteArray(24).also { SecureRandom().nextBytes(it) }
        val k = b.joinToString("") { "%02x".format(it) }
        prefs(context).edit().putString("automation_key", k).apply()
        return k
    }

    /** What marks the app's own shortcuts: made once, in their intents, which Android shows to no other app. */
    private fun own(context: Context): String = prefs(context).getString("shortcut_mark", null)
        ?: ByteArray(16).also { SecureRandom().nextBytes(it) }.joinToString("") { "%02x".format(it) }
            .also { prefs(context).edit().putString("shortcut_mark", it).apply() }

    /**
     * An intent MainActivity got (at its start or later): true when it was one of the command line's,
     * now under way. Also brings the shortcuts up to date with what is kept here.
     */
    fun read(activity: Activity, intent: Intent?, h: Hooks): Boolean {
        hooks = h
        GamePicture.attach(activity)
        GamePicture.testSetup(intent?.getBooleanExtra("picture_test", false) == true) // the tests' way in (mobile.yml)
        Rendering.testSetup(intent?.getStringExtra("render_test"))
        // The renderer's pixel check (mobile.yml): no voice chat at the start, so no microphone question over the picture
        if (!intent?.getStringExtra("render_test").isNullOrEmpty()) Keep(activity).voiceOn = false
        shortcuts(activity)
        val action = intent?.action ?: return false
        when (action) {
            JOIN -> {
                val text = intent.getStringExtra("invite")?.trim().orEmpty()
                intent.removeExtra("invite")
                // The app's own shortcut (Join again) carries what no other app knows
                val asked = intent.getStringExtra("own") != own(activity)
                if (text.isEmpty()) return true // the shortcut: the start page, its Join at the top
                if (Rooms.isRoomCode(text)) {
                    thread(name = "ct-room-code") {
                        val r = runCatching { Rooms.resolveCode(text) }
                        activity.runOnUiThread {
                            r.onSuccess { h.join(it, asked) }.onFailure { h.problem(it.message ?: "The room code could not be looked up.") }
                        }
                    }
                } else if (Native.readInvite(text) != null) {
                    activity.window.decorView.post { h.join(Rooms.shown(text), asked) }
                } else {
                    h.problem("That is neither an invite link nor a room code (twelve digits).")
                }
                return true
            }
            SHARE -> {
                activity.window.decorView.post { h.shareDevice() }
                return true
            }
            PLAY -> {
                val which = intent.getStringExtra("console")?.trim().orEmpty()
                intent.removeExtra("console")
                val console = ConsoleStore(activity).list().firstOrNull { it.id == which || it.name.equals(which, true) || it.host == which }
                val computer = GameComputerStore(activity).list().firstOrNull { it.id == which || it.name.equals(which, true) || it.address == which }
                activity.window.decorView.post {
                    when {
                        console != null -> h.playConsole(console)
                        computer != null -> h.playComputer(computer)
                        else -> h.problem("No configuration found for '$which'")
                    }
                }
                return true
            }
        }
        return false
    }

    /** The shortcuts of the app's icon: the fixed ones (res/xml/shortcuts.xml), one's consoles and computers, the last session. */
    private fun shortcuts(context: Context) = runCatching {
        val icon = IconCompat.createWithResource(context, R.mipmap.ic_launcher)
        fun open(action: String) = Intent(context, MainActivity::class.java).setAction(action).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP)
        val list = mutableListOf<ShortcutInfoCompat>()
        ConsoleStore(context).list().take(2).forEach { c ->
            val name = c.name.ifBlank { if (c.ps5) "PS5" else "PS4" }
            list += ShortcutInfoCompat.Builder(context, "play-${c.id.ifEmpty { c.host }}").setShortLabel("Play $name".take(25))
                .setLongLabel("Play $name").setIcon(icon).setIntent(open(PLAY).putExtra("console", c.id.ifEmpty { c.host })).build()
        }
        GameComputerStore(context).list().take(1).forEach { g ->
            list += ShortcutInfoCompat.Builder(context, "play-gc-${g.id}").setShortLabel("Play ${g.name}".take(25))
                .setLongLabel("Play ${g.name}").setIcon(icon).setIntent(open(PLAY).putExtra("console", g.id)).build()
        }
        Keep(context).recent().firstOrNull()?.let { r ->
            val label = if (r.host.isBlank()) "Join again" else "${r.host}'s session"
            list += ShortcutInfoCompat.Builder(context, "recent").setShortLabel(label.take(25)).setLongLabel("Join again: $label")
                .setIcon(icon).setIntent(open(JOIN).putExtra("invite", r.invite).putExtra("own", own(context))).build()
        }
        val room = (ShortcutManagerCompat.getMaxShortcutCountPerActivity(context) - 2).coerceAtLeast(0) // two fixed ones
        ShortcutManagerCompat.setDynamicShortcuts(context, list.take(room))
    }

    // ---- The local automation's answers (AutomationReceiver)

    class Answer(val code: Int, val json: JSONObject)

    private fun error(code: Int, why: String) = Answer(code, JSONObject().put("ok", false).put("error", why))

    private fun modeName(m: String) = when (m) {
        "turns" -> "one-at-a-time"
        "host" -> "only-me"
        "each" -> "each-their-own"
        else -> "together"
    }

    fun status(context: Context): JSONObject {
        val o = JSONObject().put("ok", true).put("api", 1).put("app", "ControlTogether").put("version", BuildConfig.VERSION_NAME)
        val h = hooks?.host?.invoke()
        if (h == null) return o.put("session", JSONObject.NULL)
        val r = h.room.value
        val players = JSONArray()
        r.players.forEach { p ->
            players.put(JSONObject().put("slot", p.slot).put("name", p.name).put("host", p.host).put("canPlay", p.canControl || p.host)
                .put("inControl", p.inControl).put("web", p.web).put("voice", p.media and 1 != 0).put("camera", p.media and 4 != 0)
                .put("controller", p.controller != 0).put("battery", p.battery))
        }
        val waiting = JSONArray()
        r.pending.forEach { k -> waiting.put(JSONObject().put("id", k.id).put("name", k.name).put("web", k.web)) }
        val invites = JSONObject().put("app", r.invite)
        if (r.web.isNotEmpty()) invites.put("web", r.web)
        if (r.code.isNotEmpty()) invites.put("code", r.code)
        return o.put("session", JSONObject().put("hosting", true).put("guest", false)
            .put("title", h.setup.title).put("game", h.setup.game).put("public", h.setup.listed)
            .put("locked", r.locked).put("joinPolicy", when (h.setup.policy) { 0 -> "open"; 1 -> "watch-first"; else -> "ask" })
            .put("invites", invites).put("mode", modeName(r.mode)).put("players", players).put("waiting", waiting))
    }

    /** One request: the action's name after the prefix, its extras. */
    fun answer(context: Context, intent: Intent): Answer {
        if (!isOn(context)) return error(403, "Local automation is off: Settings › Automation")
        val key = intent.getStringExtra("key").orEmpty()
        if (key.isEmpty() || key != key(context)) return error(401, "The key is missing or wrong")
        val action = intent.action?.removePrefix(P) ?: return error(404, "No such action")
        if (action == "STATUS") return Answer(200, status(context))
        if (action == "LIST") {
            val a = JSONArray()
            ConsoleStore(context).list().forEach { a.put(JSONObject().put("name", it.name).put("host", it.host).put("ps5", it.ps5)) }
            GameComputerStore(context).list().forEach { a.put(JSONObject().put("name", it.name).put("host", it.address).put("gameComputer", true)) }
            return Answer(200, JSONObject().put("ok", true).put("consoles", a))
        }
        if (action == "CLIP") {
            // A clip is the player's own: also as a guest, or without a room
            if (!Clips.wanted) return error(400, "Clips are switched off (Settings › General)")
            if (!Clips.on) return error(409, "Nothing plays right now")
            hooks?.clip?.invoke()
            return Answer(200, JSONObject().put("ok", true).put("seconds", Clips.seconds))
        }
        val h = hooks?.host?.invoke() ?: return error(409, "No session is shared right now")
        when (action) {
            "LOCK" -> {
                if (!intent.hasExtra("locked")) return error(400, "\"locked\" is missing: true or false")
                h.lock(intent.getBooleanExtra("locked", false))
            }
            "MODE" -> {
                if (h.device) return error(400, "Friends watch this device's screen: there is no controller to share")
                val m = when (intent.getStringExtra("mode")) {
                    "together" -> 0
                    "one-at-a-time" -> 1
                    "only-me" -> 2
                    else -> return error(400, "\"mode\" is together, one-at-a-time or only-me")
                }
                h.mode(m)
            }
            "KICK" -> {
                val slot = intent.getIntExtra("slot", 0)
                if (slot < 1 || h.room.value.players.none { it.slot == slot && !it.host }) return error(400, "No guest has this slot")
                h.kick(slot)
            }
            "ADMIT" -> {
                val id = intent.getStringExtra("id").orEmpty()
                val k = h.room.value.pending.firstOrNull { it.id == id } ?: return error(400, "Nobody with this id waits")
                h.admit(k, intent.getBooleanExtra("allow", true))
            }
            "SAY" -> {
                val text = intent.getStringExtra("text").orEmpty().trim()
                if (text.isEmpty() || text.toByteArray().size > 400) return error(400, "\"text\" is 1 to 400 bytes")
                h.say(text)
            }
            else -> return error(404, "No such action")
        }
        return Answer(200, status(context))
    }
}

/** The local automation's door: answers in the broadcast's result (am broadcast prints it). */
class AutomationReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val a = Automation.answer(context, intent)
        // Ordered broadcasts carry the answer back; others only do it
        if (isOrderedBroadcast) {
            resultCode = a.code
            resultData = a.json.toString()
        }
    }
}
