// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Base64
import android.webkit.WebResourceResponse
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.FileInputStream
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import kotlin.concurrent.thread

/**
 * The stream scenes' looks for the live pages and this week's look's page (web/js/live/bridge.js,
 * "the stream scenes' looks"): the look packs installed in the app's own folder (filesDir/looks/<id>/,
 * checked and written by the core, LooksNative), the project's looks fetched from the looks server
 * with this installation's owner token or the supporter key (never by a page), their pictures kept
 * for the pages, and what the pages need to decide which looks may be used: the installed looks,
 * the proofs and the supporter key's state, in the live settings. LiveWeb (and LooksNotice) hand
 * over every message whose type starts with "look", the paths /look/ and /scene/look/, and the
 * sounds "look:<id>/<file>".
 */
object LiveLooks {
    private const val MAX_PACK = 40L * 1024 * 1024
    private const val MAX_PREVIEW = 4L * 1024 * 1024
    private val idRe = Regex("^[a-z0-9][a-z0-9-]{0,39}$")
    private val main = Handler(Looper.getMainLooper())
    private val busy = HashSet<String>()

    /** Set by the app (MainActivity): a session runs, so nothing installs by itself and no notice shows. */
    @Volatile var inSession: () -> Boolean = { false }
    /** Set by the app: the kinds of the controllers held (Native's kinds: 1 DualSense, 2 Xbox, 4 DualShock 4). */
    @Volatile var heldKinds: () -> List<Int> = { emptyList() }
    /** Set by the app: Settings › Controller skins at Bought on Ko-fi (Redeem a code). */
    @Volatile var openSkins: (() -> Unit)? = null
    /** Set by the app: the shop for oneself on Controller skins (a shelf, or one thing's page). */
    @Volatile var openShop: ((String, String) -> Unit)? = null
    /**
     * Set where the live settings page opens (livesettings.html#looks: Stream scenes at its Look), for
     * this week's look's See it; without it See it opens the app's Settings.
     */
    @Volatile var openScenes: (() -> Unit)? = null
    /** Set by the app: one of its own pages or questions is open over the start screen (the notice waits). */
    @Volatile var pageOpen: () -> Boolean = { false }

    fun folder(context: Context): File = File(context.filesDir, "looks").apply { mkdirs() }
    private fun previews(context: Context): File = File(context.cacheDir, "looks-preview").apply { mkdirs() }

    /** A message of a page whose type starts with "look": true when it was one of the looks'. */
    fun handle(context: Context, message: JSONObject, reply: (String) -> Unit): Boolean {
        val app = context.applicationContext
        when (message.optString("type")) {
            "look-call" -> {
                val id = message.optInt("id")
                val name = message.optString("name")
                val args = message.optJSONObject("args") ?: JSONObject()
                thread(name = "ct-looks") {
                    val result = runCatching { call(app, name, args) }.getOrNull()
                    reply("ctLive.lookDone($id, ${result?.toString() ?: "null"})")
                }
            }
            "look-open-skins" -> main.post { openSkins?.invoke() }
            "look-open-shop" -> {
                val only = message.optString("only")
                val what = message.optString("what")
                main.post { openShop?.invoke(only, what) }
            }
            "look-remove" -> {
                val id = message.optString("id")
                thread(name = "ct-looks") { remove(app, id) }
            }
            "look-install" -> {} // not used by the pages (bridge.js): installs go through look-call
            // A look's set shown (this week's showcase, Stream scenes' stage): your name and picture, the
            // looks server's list for a look's nameplate, a premium emote pack's or entrance's file,
            // fetched and checked as for a session's display, only to be seen
            "look-me" -> {
                val prefs = app.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
                val name = prefs.getString("name", null)?.takeIf { it.isNotBlank() }
                    ?: android.os.Build.MODEL?.takeIf { it.isNotBlank() && it.length <= 24 } ?: "Player"
                val avatar = runCatching { Keep(app).avatar() }.getOrNull()
                    ?.let { "data:image/jpeg;base64," + android.util.Base64.encodeToString(it, android.util.Base64.NO_WRAP) } ?: ""
                main.post { reply("ctLive.me(${JSONObject().put("name", name).put("avatar", avatar)})") }
            }
            "look-plates" -> thread(name = "ct-looks") {
                val text = runCatching {
                    val c = java.net.URL("${LooksWeb.LOOKS_URL}?v=1").openConnection() as java.net.HttpURLConnection
                    c.connectTimeout = 15000
                    c.readTimeout = 20000
                    c.inputStream.use { it.readBytes().take(1024 * 1024).toByteArray().toString(Charsets.UTF_8) }
                }.getOrNull() ?: return@thread
                main.post { reply("ctLive.plates(${JSONObject.quote(text)})") }
            }
            "look-emote-pack" -> Emotes.wantPack(app, message.optString("pack")) { data ->
                reply("ctLive.emotePack(${JSONObject.quote(android.util.Base64.encodeToString(data, android.util.Base64.NO_WRAP))})")
            }
            "look-plate-art" -> Plates.wanted(app, message) { b64 -> reply("ctLive.plateArt(${JSONObject.quote(b64)})") }
            "look-entrance" -> Entrances.want(app, message.optString("entrance")) { data ->
                reply("ctLive.entrance(${JSONObject.quote(android.util.Base64.encodeToString(data, android.util.Base64.NO_WRAP))})")
            }
            else -> return false
        }
        return true
    }

    /**
     * A look's set as it stands for this player (Stream scenes' Use the whole set, setstage.js): of
     * its controller skin (`skin`, `version`, `skinEarned`), nameplate (`plate`) and emote pack
     * (`pack`) whether each is one's own (a supporter's but an earned one, or by its proof here) and in
     * use. `use`: the owned ones put in use first (the skin needs its file here). Each stays changeable
     * on its own afterwards. The entrance joins once one can choose one's own.
     */
    private fun lookSet(context: Context, a: JSONObject, use: Boolean): JSONObject {
        val keep = Keep(context)
        val own = keep.ownLook()
        val seed = own.seed
        val form = Regex("^[a-z0-9][a-z0-9-]{0,39}$")
        val skin = a.optString("skin").takeIf { form.matches(it) } ?: ""
        val version = a.optInt("version")
        val plate = a.optString("plate").takeIf { form.matches(it) } ?: ""
        val pack = a.optString("pack").takeIf { form.matches(it) } ?: ""
        val skinOwned = skin.isNotEmpty() && ((own.supporter && !a.optBoolean("skinEarned")) ||
            (seed != null && !Native.proofPick(own.proofs, seed, skin).isNullOrEmpty()))
        val plateOwned = plate.isNotEmpty() && ((own.supporter && plate != "kindred") ||
            (seed != null && Native.plateOwned(plate, own.proofs, seed)))
        val packOwned = pack.isNotEmpty() && pack in Emotes.packs(own.proofs, seed)
        if (use) {
            if (skinOwned && version > 0 && keep.skinFile(skin, version).exists()) {
                keep.lookKind = Native.LOOK_SKIN
                keep.lookSkin = skin
                keep.lookSkinVersion = version
            }
            if (plateOwned) keep.plate = plate
            if (packOwned) keep.emotePack = pack
        }
        fun piece(owned: Boolean, inUse: Boolean) = JSONObject().put("owned", owned).put("inUse", inUse)
        return JSONObject().put("ok", true)
            .put("skin", piece(skinOwned, skin.isNotEmpty() && keep.lookKind == Native.LOOK_SKIN && keep.lookSkin == skin))
            .put("plate", piece(plateOwned, plate.isNotEmpty() && keep.plate == plate))
            .put("pack", piece(packOwned, pack.isNotEmpty() && keep.emotePack == pack))
    }

    /** A look's picture as the app keeps it (/look/-preview/<id>), for the start screen's "New this week"; null without. */
    fun previewFile(context: Context, id: String): File? {
        if (!idRe.matches(id)) return null
        return previews(context.applicationContext).listFiles { f -> f.name.startsWith("$id-v") }?.maxByOrNull { it.lastModified() }
    }

    /** /look/<id>/<file>, /scene/look/background/<id>/<file> and /look/-preview/<id>; null for anything else. */
    fun serve(context: Context, path: String): WebResourceResponse? {
        val app = context.applicationContext
        if (path.startsWith("/look/-preview/")) {
            val id = path.removePrefix("/look/-preview/").substringBefore('?')
            if (!idRe.matches(id)) return null
            val f = previews(app).listFiles { f -> f.name.startsWith("$id-v") }?.maxByOrNull { it.lastModified() } ?: return null
            return WebResourceResponse(pictureType(f), null, FileInputStream(f))
        }
        val rest = when {
            path.startsWith("/scene/look/background/") -> path.removePrefix("/scene/look/background/")
            path.startsWith("/look/") -> path.removePrefix("/look/")
            else -> return null
        }
        val id = rest.substringBefore('/')
        val name = rest.substringAfter('/', "").substringBefore('?')
        val f = file(app, id, name) ?: return null
        return WebResourceResponse(LiveFiles.mime(f.name), null, FileInputStream(f))
    }

    /** A file of an installed look (never its pack.json), or null. */
    fun file(context: Context, id: String, name: String): File? {
        if (!idRe.matches(id) || !LiveFiles.safe(name) || name == "pack.json") return null
        val f = File(File(folder(context.applicationContext), id), name)
        return f.takeIf { it.isFile }
    }

    // ---- the calls

    private fun call(context: Context, name: String, a: JSONObject): JSONObject? = when (name) {
        "refresh" -> {
            sync(context)
            JSONObject().put("inSession", inSession())
        }
        "state" -> JSONObject().put("inSession", inSession())
        "list" -> {
            val (status, data, error) = request("${LooksWeb.LOOKS_URL}?v=1", "", 1024 * 1024, 20000)
            JSONObject().put("status", status).put("text", String(data, Charsets.UTF_8)).put("error", error)
        }
        "install" -> install(context, a.optString("id"), a.optBoolean("owned"))
        "installFile" -> installFile(context, a.optString("ref"))
        "remove" -> {
            remove(context, a.optString("id"))
            JSONObject().put("ok", true)
        }
        "preview" -> JSONObject().put("ok", preview(context, a.optString("id"), a.optInt("version", 1)))
        "skinFile" -> skinFile(context, a.optString("id"), a.optInt("version"))
        "music" -> music(a.optString("id"))
        "shape" -> JSONObject().put("shape", Keep(context).shape).put("held", JSONArray(heldKinds()))
        "setState" -> lookSet(context, a, false)
        "useSet" -> lookSet(context, a, true)
        "open" -> {
            open(context, a.optString("url"))
            JSONObject().put("ok", true)
        }
        else -> null
    }

    /**
     * The installed looks, the proofs and whether looks need them, into the live settings, each only
     * when it changed (every live page gets the settings anew then).
     */
    fun sync(context: Context) {
        val installed = runCatching { JSONObject(String(LooksNative.installed(folder(context).path), Charsets.UTF_8)) }.getOrDefault(JSONObject())
        if (LiveSettings.get(context, "scenes/installed_looks")?.toString() != installed.toString())
            LiveSettings.set(context, "scenes/installed_looks", installed)
        val keep = Keep(context)
        val seed = keep.installationSeed
        val ids = if (seed != null && keep.proofs.isNotEmpty()) LooksNative.proven(keep.proofs, seed).split(',').filter { it.isNotEmpty() } else emptyList()
        val proven = JSONArray(ids)
        if (LiveSettings.get(context, "looks/proven")?.toString() != proven.toString())
            LiveSettings.set(context, "looks/proven", proven)
        val needed = LooksNative.proofsNeeded()
        if (LiveSettings.get(context, "looks/proofs_needed") != needed)
            LiveSettings.set(context, "looks/proofs_needed", needed)
    }

    // ---- the supporter's proof

    /** A supporter's proof the looks server gave counts as fresh this long; then it is asked for anew. */
    private const val PROOF_FRESH_MS = 6L * 60 * 60 * 1000
    /** After a request that got no answer: not again before this for the same key (the server allows 50 a day). */
    private const val PROOF_RETRY_MS = 10L * 60 * 1000
    private val proofLock = Any()
    private var proofRunning = false
    private var proofAgain = false
    @Volatile private var proofTried = 0L
    @Volatile private var proofTriedFor = ""

    /**
     * The supporter's proof, for the heart next to our name in a friend's session: a guest's Hello
     * carries it instead of the supporter key, which opens the relay, room links and looks and so only
     * ever goes to the project's own looks server. Asked for with the key when it is valid now and the
     * last answer is older than six hours or was for another key; the proofs kept merge with the answer
     * (Native.proofsMerge). Off the main thread; a call while one runs makes it look once more after.
     */
    fun refreshSupporterProof(context: Context) {
        val app = context.applicationContext
        synchronized(proofLock) {
            if (proofRunning) {
                proofAgain = true
                return
            }
            proofRunning = true
        }
        thread(name = "ct-supporter-proof") {
            while (true) {
                runCatching { fetchSupporterProof(app) }.onFailure { AppLog.w("The supporter's proof: ${it.message}") }
                synchronized(proofLock) {
                    if (!proofAgain) {
                        proofRunning = false
                        return@thread
                    }
                    proofAgain = false
                }
            }
        }
    }

    private fun fetchSupporterProof(context: Context) {
        val keep = Keep(context)
        val key = keep.supporterKey.trim()
        if (key.isEmpty() || !runCatching { JSONObject(Native.supporterCheck(key)).optBoolean("valid") }.getOrDefault(false)) return
        val seed = keep.installationSeed ?: return
        val inst = Native.installationPublic(seed) ?: return
        // Which key the proof was asked with, without keeping the key a second time
        val forKey = java.security.MessageDigest.getInstance("SHA-256").digest(key.toByteArray(Charsets.UTF_8))
            .joinToString("") { "%02x".format(it.toInt() and 0xff) }
        val now = System.currentTimeMillis()
        if (keep.supporterProofFor == forKey && (now - keep.supporterProofAt) in 0 until PROOF_FRESH_MS) return
        if (proofTriedFor == forKey && (now - proofTried) in 0 until PROOF_RETRY_MS) return
        proofTried = now
        proofTriedFor = forKey
        val enc = { s: String -> URLEncoder.encode(s, "UTF-8") }
        val body = "v=1&action=proof&owner=${enc(keep.ownerToken)}&inst=${enc(inst)}&key=${enc(key)}"
        val (status, data, error) = request(LooksWeb.LOOKS_URL, body, 256 * 1024, 20000)
        val answer = runCatching { JSONObject(String(data, Charsets.UTF_8)) }.getOrNull()
        if (status != 200 || answer == null || !answer.optBoolean("ok")) {
            AppLog.i("No supporter's proof from the looks server: " + (answer?.optString("error")?.takeIf { it.isNotEmpty() } ?: error.ifEmpty { "status $status" }))
            return
        }
        answer.optString("supporter").takeIf { it.isNotEmpty() }?.let { AppLog.i("The looks server gave no supporter's proof for this key: $it") }
        val list = answer.optJSONArray("proofs") ?: JSONArray()
        // Only proofs, each one line of plain characters (a line break would make it two)
        val fresh = (0 until list.length()).map { list.optString(it) }
            .filter { it.startsWith("psrpt-o1.") && it.length <= 400 && it.all { c -> c.code in 33..126 } }
        // An empty answer leaves the proofs kept as they are, as the Controller skins page does (LooksWeb)
        if (fresh.isNotEmpty()) keep.proofs = Native.proofsMerge(keep.proofs, fresh.joinToString("\n")) ?: keep.proofs
        keep.supporterProofAt = now
        keep.supporterProofFor = forKey
        sync(context)
    }

    private fun remove(context: Context, id: String) {
        if (!idRe.matches(id)) return
        LooksNative.remove(folder(context).path, id)
        sync(context)
    }

    /**
     * One of the project's looks (LiveScenes::InstallStore): bought on Ko-fi it comes as this
     * installation, any other with the supporter key; at most 40 MB, checked by the core.
     */
    private fun install(context: Context, id: String, owned: Boolean): JSONObject {
        if (!idRe.matches(id)) return JSONObject().put("ok", false).put("error", "It is not a look.")
        val keep = Keep(context)
        val key = keep.supporterKey
        val valid = key.isNotEmpty() && runCatching { JSONObject(Native.supporterCheck(key)).optBoolean("valid") }.getOrDefault(false)
        if (!owned && !valid) return JSONObject().put("ok", false).put("needsKey", true)
        synchronized(busy) { if (!busy.add(id)) return JSONObject().put("ok", false).put("error", "It is being installed already.") }
        val part = File(context.cacheDir, "look-$id.part")
        try {
            val enc = { s: String -> URLEncoder.encode(s, "UTF-8") }
            val body = "v=1&action=get&id=${enc(id)}" + if (owned) "&owner=${enc(keep.ownerToken)}" else "&key=${enc(key)}"
            var status = 0
            var problem = ""
            var small = ByteArray(0)
            runCatching {
                val c = URL(LooksWeb.LOOKS_URL).openConnection() as HttpURLConnection
                c.connectTimeout = 15000
                c.readTimeout = 120000
                c.useCaches = false
                c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
                c.requestMethod = "POST"
                c.doOutput = true
                c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
                c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
                status = c.responseCode
                if (status != 200) {
                    small = (c.errorStream ?: c.inputStream)?.use { readSome(it, 64 * 1024) } ?: ByteArray(0)
                } else {
                    // A pack is at most 40 MB: whatever says it is larger is not one
                    if (c.contentLengthLong > MAX_PACK) throw java.io.IOException("The pack is too large.")
                    c.inputStream.use { input ->
                        part.outputStream().use { out ->
                            val buf = ByteArray(64 * 1024)
                            var total = 0L
                            while (true) {
                                val n = input.read(buf)
                                if (n < 0) break
                                total += n
                                if (total > MAX_PACK) throw java.io.IOException("The pack is too large.")
                                out.write(buf, 0, n)
                            }
                        }
                    }
                }
                c.disconnect()
            }.onFailure { problem = it.message ?: "The looks server could not be reached." }
            if (problem.isNotEmpty()) return JSONObject().put("ok", false).put("status", 0).put("error", problem)
            if (status != 200) return JSONObject().put("ok", false).put("status", status).put("text", String(small, Charsets.UTF_8))
            val r = JSONObject(String(LooksNative.installPath(part.path, folder(context).path, id), Charsets.UTF_8))
            if (!r.optBoolean("ok")) return JSONObject().put("ok", false).put("error", r.optString("error", "It is not a look."))
            sync(context)
            return JSONObject().put("ok", true)
        } finally {
            part.delete()
            synchronized(busy) { busy.remove(id) }
        }
    }

    /** Install a look…: the pack picked ("own:<name>", a copy of the app's own), checked and installed, the copy gone. */
    private fun installFile(context: Context, ref: String): JSONObject {
        val name = ref.removePrefix("own:")
        if (!ref.startsWith("own:") || !LiveFiles.safe(name)) return JSONObject().put("ok", false).put("error", "The file could not be opened.")
        val f = File(LiveFiles.ownFolder(context), name)
        try {
            if (!f.isFile) return JSONObject().put("ok", false).put("error", "The file could not be opened.")
            if (f.length() > MAX_PACK) return JSONObject().put("ok", false).put("error", "This file is too large to be a pack.")
            val r = JSONObject(String(LooksNative.installPath(f.path, folder(context).path, ""), Charsets.UTF_8))
            if (!r.optBoolean("ok")) return JSONObject().put("ok", false).put("error", r.optString("error"))
            sync(context)
            return JSONObject().put("ok", true).put("id", r.optJSONObject("meta")?.optString("id") ?: "")
        } finally {
            f.delete()
        }
    }

    /** The server's picture of a look, kept by its version for /look/-preview/<id>. */
    private fun preview(context: Context, id: String, version: Int): Boolean {
        if (!idRe.matches(id)) return false
        val dir = previews(context)
        val f = File(dir, "$id-v${version.coerceAtLeast(1)}")
        if (f.isFile && f.length() > 0) return true
        val (status, data, _) = request("${LooksWeb.LOOKS_URL}?v=1&preview=${URLEncoder.encode(id, "UTF-8")}", "", MAX_PREVIEW.toInt(), 20000)
        if (status != 200 || !isPicture(data)) return false
        dir.listFiles { x -> x.name.startsWith("$id-v") }?.forEach { it.delete() }
        f.writeBytes(data)
        return true
    }

    /** A controller skin's file, as the Controller skins page gets it (LooksWeb.skinFile). */
    private fun skinFile(context: Context, id: String, version: Int): JSONObject {
        if (id.isEmpty() || !id.all { it.isLetterOrDigit() || it == '-' }) return JSONObject().put("ok", false)
        val file = Keep(context).skinFile(id, version)
        var data = file.takeIf { it.exists() }?.readBytes()
        if (data == null || !Native.skinCheck(data)) {
            val (status, got, _) = request("${LooksWeb.LOOKS_URL}?v=1&skin=${URLEncoder.encode(id, "UTF-8")}", "", 8 * 1024 * 1024, 20000)
            if (status != 200 || !Native.skinCheck(got)) return JSONObject().put("ok", false)
            data = got
            file.parentFile?.listFiles { f -> f.name.startsWith("$id-v") }?.forEach { it.delete() }
            file.writeBytes(got)
        }
        return JSONObject().put("ok", true).put("data", Base64.encodeToString(data, Base64.NO_WRAP))
    }

    /** A piece of a look's music (New this week's speaker, looknotice.js lookMusic), from the looks server. */
    private fun music(id: String): JSONObject {
        if (id.isEmpty() || id.length > 40 || !id.all { it.isLowerCase() && it.isLetter() || it.isDigit() || it == '-' }) return JSONObject().put("ok", false)
        val (status, got, _) = request("${LooksWeb.LOOKS_URL}?v=1&preview=${URLEncoder.encode(id, "UTF-8")}&show=music", "", 4 * 1024 * 1024, 30000)
        if (status != 200 || got.size < 4) return JSONObject().put("ok", false)
        return JSONObject().put("ok", true).put("data", Base64.encodeToString(got, Base64.NO_WRAP))
    }

    private fun open(context: Context, address: String) {
        val uri = runCatching { Uri.parse(address) }.getOrNull() ?: return
        val host = uri.host?.lowercase() ?: return
        if (uri.scheme != "https" || !(host == "ko-fi.com" || host.endsWith(".ko-fi.com"))) return
        main.post { runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, uri).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) } }
    }

    // ---- the looks server

    private fun readSome(input: java.io.InputStream, most: Int): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        val buf = ByteArray(16 * 1024)
        while (out.size() < most) {
            val n = input.read(buf)
            if (n < 0) break
            out.write(buf, 0, minOf(n, most - out.size()))
        }
        return out.toByteArray()
    }

    /** GET (or POST with a body) to the looks server only: status, at most `most` bytes, and what went wrong. */
    private fun request(url: String, body: String, most: Int, timeout: Int): Triple<Int, ByteArray, String> {
        if (!url.startsWith(LooksWeb.LOOKS_URL)) return Triple(0, ByteArray(0), "")
        return runCatching {
            val c = URL(url).openConnection() as HttpURLConnection
            c.connectTimeout = 10000
            c.readTimeout = timeout
            c.useCaches = false
            c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
            if (body.isNotEmpty()) {
                c.requestMethod = "POST"
                c.doOutput = true
                c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
                c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            }
            val status = c.responseCode
            val stream = if (status >= 400) c.errorStream else c.inputStream
            val data = stream?.use { readSome(it, most) } ?: ByteArray(0)
            c.disconnect()
            Triple(status, data, "")
        }.getOrElse { Triple(0, ByteArray(0), it.message ?: "The looks server could not be reached.") }
    }

    private fun isPicture(d: ByteArray): Boolean =
        d.size > 12 && ((d[0] == 0xFF.toByte() && d[1] == 0xD8.toByte()) || (d[0] == 0x89.toByte() && d[1] == 'P'.code.toByte())
            || (d[0] == 'R'.code.toByte() && d[8] == 'W'.code.toByte()))

    private fun pictureType(f: File): String {
        val head = ByteArray(12)
        runCatching { FileInputStream(f).use { it.read(head) } }
        return when {
            head[0] == 0x89.toByte() -> "image/png"
            head[0] == 'R'.code.toByte() -> "image/webp"
            else -> "image/jpeg"
        }
    }
}
