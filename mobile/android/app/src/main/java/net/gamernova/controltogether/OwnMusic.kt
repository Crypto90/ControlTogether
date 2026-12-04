// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.media.AudioFormat
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.media.MediaMetadataRetriever
import android.net.Uri
import android.os.SystemClock
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.nio.ByteOrder
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import kotlin.concurrent.thread

/** A song of one's own list. */
data class OwnTrack(val uri: String, val title: String, val artist: String, val album: String, val durationMs: Long)

/** A friend's music that plays to the room while hosting. */
data class DjNow(val title: String, val artist: String, val album: String, val cover: String, val playing: Boolean, val positionMs: Long, val durationMs: Long)

/** The player as the core says it (ctroom.h, ct_music_state_json). */
data class OwnMusicState(
    val host: Boolean = false,
    /** Ours is the room's music. */
    val on: Boolean = false,
    val playing: Boolean = false,
    val current: Int = -1,
    val track: Int = 0,
    val positionMs: Long = 0,
    val durationMs: Long = 0,
    val shuffle: Boolean = false,
    /** 0 off, 1 the whole list, 2 this song. */
    val repeat: Int = 0,
    val list: List<OwnTrack> = emptyList(),
    /** We may play to the room now (a guest: where the host lets guests). */
    val may: Boolean = false,
    val guestsControl: Boolean = false,
    val guestsPlay: Boolean = false,
    /** Hosting: a friend's music plays (their slot), its name, what it is. */
    val dj: Int = 0,
    val djName: String = "",
    val djNow: DjNow? = null,
    val notice: String = "",
    val noticeSeq: Int = 0,
    /** Hosting: another app's sound plays to the room (its name), instead of the list. */
    val program: String = "",
) {
    val shown: OwnTrack? get() = list.getOrNull(current)
}

/**
 * Music files from this device played to the room, as the desktop's music player
 * (gui/src/roommusicfiles.cpp): the list, what plays, shuffle and repeat live in the core
 * (RoomNative.music*); this side picks the files (kept with Android's lasting permission, so the
 * list stays for the next session), reads their tags and covers, decodes them with the system's
 * decoders, and plays what goes to the room here too, at the Music volume.
 */
class OwnMusic(private val context: Context, val hosting: Boolean) : MusicListener {
    private val prefs = context.getSharedPreferences("own_music", Context.MODE_PRIVATE)
    private val lock = Any()
    private var handle = 0L
    private val _state = MutableStateFlow(OwnMusicState(host = hosting))
    val state: StateFlow<OwnMusicState> = _state
    /** Covers by the song's uri (the room's square JPEG), and a friend's by its hash (hosting). */
    private val _covers = MutableStateFlow<Map<String, ByteArray>>(emptyMap())
    val covers: StateFlow<Map<String, ByteArray>> = _covers
    /** When the state came (uptime ms), to count the position on between states. */
    @Volatile var stateAt = 0L
        private set
    /** The Music volume, 0..1. */
    @Volatile var volume = 0.8f
    private val out = AudioOut()
    private val tags = Executors.newSingleThreadExecutor()
    @Volatile private var decodeGen = 0
    @Volatile private var restored = false
    @Volatile private var gone = false
    /** A folder's cover.jpg or folder.jpg for its songs without a cover of their own, by the song's uri. */
    private val folderCovers = ConcurrentHashMap<String, String>()
    private var savedKey = ""

    /** The player for a session we joined (its Native handle, after start). */
    fun attachGuest(session: Long) = attach { RoomNative.musicNewGuest(session, this) }

    /** The player for sharing from here (the host's handle, after hostStart), with what guests may. */
    fun attachHost(host: Long, guestsControl: Boolean, guestsPlay: Boolean) {
        attach { RoomNative.musicNewHost(host, this) }
        call { RoomNative.musicGuests(it, guestsControl, guestsPlay) }
    }

    private fun attach(make: () -> Long) {
        val saved = synchronized(lock) {
            if (handle != 0L || gone) return
            handle = make()
            if (handle == 0L) return
            // As last time: shuffle, repeat and the list
            RoomNative.musicShuffle(handle, prefs.getBoolean("shuffle", false))
            RoomNative.musicRepeat(handle, prefs.getInt("repeat", 0))
            runCatching { JSONObject(prefs.getString("folder_covers", "{}") ?: "{}") }.getOrNull()?.let { o ->
                o.keys().forEach { k -> folderCovers[k] = o.optString(k) }
            }
            val list = loadList()
            list.forEach { t -> RoomNative.musicAdd(handle, t.uri, utf8(t.title), utf8(t.artist), utf8(t.album), t.durationMs.toInt()) }
            restored = true
            list
        }
        // Their covers again (and tags that changed)
        saved.forEach { readTags(it.uri) }
    }

    /** Before the session or the host is freed: ours leaves the room, and nothing more is decoded. */
    fun detach() {
        val h = synchronized(lock) {
            gone = true
            val h = handle
            handle = 0L
            h
        }
        decodeGen = -1
        if (h != 0L) RoomNative.musicFree(h)
        tags.shutdownNow()
        out.release()
    }

    private inline fun call(f: (Long) -> Unit) {
        synchronized(lock) { if (handle != 0L) f(handle) }
    }

    // ---- what the player's screen does

    fun play(index: Int) = call { RoomNative.musicPlay(it, index) }
    fun playNext(index: Int) = call { RoomNative.musicPlayNext(it, index) }
    fun toggle() = call { RoomNative.musicSetPlaying(it, !(_state.value.on && _state.value.playing)) }
    fun next() = call { RoomNative.musicNext(it) }
    fun previous() = call { RoomNative.musicPrevious(it) }
    fun seek(ms: Long) = call { RoomNative.musicSeek(it, ms.toInt()) }
    fun remove(index: Int) = call { RoomNative.musicRemove(it, index) }
    fun move(from: Int, to: Int) = call { RoomNative.musicMove(it, from, to) }
    fun clear() = call { RoomNative.musicClear(it) }
    fun stop() = call { RoomNative.musicStop(it) }
    /** Hosting: another app's sound as the room's music (AppSound), its name for the room; stop() or play() ends it. */
    fun program(title: String) = call { SettingsNative.musicProgram(it, title, "") }
    fun programFeed(pcm: ShortArray, frames: Int) = call { SettingsNative.musicProgramFeed(it, pcm, frames, 2, 48000) }
    fun guests(control: Boolean, play: Boolean) = call { RoomNative.musicGuests(it, control, play) }

    fun shuffle(on: Boolean) {
        prefs.edit().putBoolean("shuffle", on).apply()
        call { RoomNative.musicShuffle(it, on) }
    }

    fun repeat(mode: Int) {
        prefs.edit().putInt("repeat", mode).apply()
        call { RoomNative.musicRepeat(it, mode) }
    }

    /** Where the song that plays is now. */
    fun positionMs(): Long = synchronized(lock) { if (handle != 0L) RoomNative.musicPosition(handle).toLong() else 0L }

    /** Songs chosen in Android's file picker: kept with a lasting permission, added in the order chosen. */
    fun addFiles(uris: List<Uri>) {
        if (uris.isEmpty()) return
        thread(name = "ct-music-add") {
            uris.forEach { keepPermission(it) }
            addAll(uris.map { it to null })
        }
    }

    /** A whole folder (and its folders), in the order of its albums, numbers as numbers; a folder's cover for its songs. */
    fun addFolder(tree: Uri) = thread(name = "ct-music-folder") {
        keepPermission(tree)
        val found = ArrayList<Pair<String, Uri>>()
        val covers = HashMap<String, Uri>()
        val root = runCatching { DocumentsContract.getTreeDocumentId(tree) }.getOrNull() ?: return@thread
        fun walk(docId: String, path: String, depth: Int) {
            if (depth > 8 || found.size >= 5000) return
            val children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId)
            val columns = arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE)
            val dirs = ArrayList<Pair<String, String>>()
            runCatching {
                context.contentResolver.query(children, columns, null, null, null)?.use { c ->
                    while (c.moveToNext()) {
                        val id = c.getString(0) ?: continue
                        val name = c.getString(1) ?: ""
                        val mime = c.getString(2) ?: ""
                        val lower = name.lowercase()
                        when {
                            mime == DocumentsContract.Document.MIME_TYPE_DIR -> dirs += id to name
                            mime.startsWith("audio/") || lower.substringAfterLast('.', "") in AUDIO -> found += "$path/$name" to DocumentsContract.buildDocumentUriUsingTree(tree, id)
                            lower in COVERS || (lower.startsWith("cover.") && mime.startsWith("image/")) ->
                                covers.putIfAbsent(path, DocumentsContract.buildDocumentUriUsingTree(tree, id))
                        }
                    }
                }
            }
            dirs.forEach { (id, name) -> walk(id, "$path/$name", depth + 1) }
        }
        walk(root, "", 0)
        found.sortWith { a, b -> natural(a.first, b.first) }
        addAll(found.map { (path, uri) -> uri to covers[path.substringBeforeLast('/', "")] })
    }

    private fun addAll(list: List<Pair<Uri, Uri?>>) {
        list.forEach { (uri, cover) ->
            val u = uri.toString()
            if (cover != null) folderCovers[u] = cover.toString()
            val name = displayName(uri)
            call { RoomNative.musicAdd(it, u, utf8(name), utf8(""), utf8(""), 0) }
        }
        if (list.any { it.second != null }) saveFolderCovers()
        list.forEach { readTags(it.first.toString()) }
    }

    private fun keepPermission(uri: Uri) {
        runCatching { context.contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) }
    }

    /** The file's name without its ending: the title until the tags say better. */
    private fun displayName(uri: Uri): String = runCatching {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) c.getString(0) else null
        }
    }.getOrNull()?.substringBeforeLast('.')?.takeIf { it.isNotBlank() } ?: (uri.lastPathSegment?.substringAfterLast('/')?.substringBeforeLast('.') ?: "Song")

    // ---- tags and covers, one song after the other in the background

    private fun readTags(uri: String) {
        if (gone) return
        runCatching {
            tags.execute {
                val r = MediaMetadataRetriever()
                try {
                    r.setDataSource(context, Uri.parse(uri))
                    val title = r.extractMetadata(MediaMetadataRetriever.METADATA_KEY_TITLE).orEmpty().trim()
                    val artist = (r.extractMetadata(MediaMetadataRetriever.METADATA_KEY_ARTIST)
                        ?: r.extractMetadata(MediaMetadataRetriever.METADATA_KEY_ALBUMARTIST)).orEmpty().trim()
                    val album = r.extractMetadata(MediaMetadataRetriever.METADATA_KEY_ALBUM).orEmpty().trim()
                    val duration = r.extractMetadata(MediaMetadataRetriever.METADATA_KEY_DURATION)?.toLongOrNull() ?: 0L
                    val art = r.embeddedPicture ?: folderCovers[uri]?.let { c ->
                        runCatching { context.contentResolver.openInputStream(Uri.parse(c))?.use { it.readBytes() } }.getOrNull()
                    }
                    val cover = art?.let { roomCover(it) }
                    if (cover != null) _covers.value = _covers.value + (uri to cover)
                    call { RoomNative.musicTags(it, uri, utf8(title), utf8(artist), utf8(album), duration.toInt(), cover) }
                } catch (_: Exception) {
                    // Gone or unreadable: it stays as it is, and is skipped when it plays
                } finally {
                    runCatching { r.release() }
                }
            }
        }
    }

    // ---- decoding: the song the core asks for, in real time (the core says when enough waits)

    override fun onOpen(uri: String, positionMs: Int, gen: Int) {
        decodeGen = gen
        thread(name = "ct-music-decode") { decode(uri, positionMs, gen) }
    }

    private fun decode(uri: String, positionMs: Int, gen: Int) {
        var extractor: MediaExtractor? = null
        var codec: MediaCodec? = null
        try {
            val ex = MediaExtractor().also { extractor = it }
            ex.setDataSource(context, Uri.parse(uri), null)
            val track = (0 until ex.trackCount).firstOrNull { ex.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true }
                ?: return
            ex.selectTrack(track)
            val format = ex.getTrackFormat(track)
            val skipUs = positionMs * 1000L
            if (skipUs > 0) ex.seekTo(skipUs, MediaExtractor.SEEK_TO_PREVIOUS_SYNC)
            val c = MediaCodec.createDecoderByType(format.getString(MediaFormat.KEY_MIME)!!).also { codec = it }
            c.configure(format, null, null, 0)
            c.start()
            var channels = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            var rate = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            var float = false
            var inputDone = false
            val info = MediaCodec.BufferInfo()
            var pcm = ShortArray(8192)
            while (decodeGen == gen) {
                if (!inputDone) {
                    val i = c.dequeueInputBuffer(10_000)
                    if (i >= 0) {
                        val buf = c.getInputBuffer(i)!!
                        val n = ex.readSampleData(buf, 0)
                        if (n < 0) {
                            c.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                            inputDone = true
                        } else {
                            c.queueInputBuffer(i, 0, n, ex.sampleTime, 0)
                            ex.advance()
                        }
                    }
                }
                val o = c.dequeueOutputBuffer(info, 10_000)
                if (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                    val f = c.outputFormat
                    channels = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                    rate = f.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                    float = f.containsKey(MediaFormat.KEY_PCM_ENCODING) && f.getInteger(MediaFormat.KEY_PCM_ENCODING) == AudioFormat.ENCODING_PCM_FLOAT
                } else if (o >= 0) {
                    val buf = c.getOutputBuffer(o)
                    if (buf != null && info.size > 0 && channels > 0 && rate > 0) {
                        buf.position(info.offset)
                        buf.limit(info.offset + info.size)
                        val samples = if (float) info.size / 4 else info.size / 2
                        if (pcm.size < samples) pcm = ShortArray(samples)
                        if (float) {
                            val fb = buf.order(ByteOrder.nativeOrder()).asFloatBuffer()
                            for (k in 0 until samples) pcm[k] = (fb.get(k).coerceIn(-1f, 1f) * 32767f).toInt().toShort()
                        } else buf.order(ByteOrder.nativeOrder()).asShortBuffer().get(pcm, 0, samples)
                        // Jumped into the middle: what comes before the place asked for is left out
                        var from = 0
                        if (info.presentationTimeUs < skipUs)
                            from = (((skipUs - info.presentationTimeUs) * rate / 1_000_000L).toInt() * channels).coerceAtMost(samples)
                        val frames = (samples - from) / channels
                        if (frames > 0) {
                            val piece = if (from == 0) pcm else pcm.copyOfRange(from, samples)
                            if (!feed(gen, piece, frames, channels, rate)) {
                                c.releaseOutputBuffer(o, false)
                                return
                            }
                        }
                    }
                    c.releaseOutputBuffer(o, false)
                    if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
                }
            }
        } catch (_: Exception) {
            // Moved, gone or not a sound the system decodes: the core goes on with the next
        } finally {
            runCatching { codec?.stop() }
            runCatching { codec?.release() }
            runCatching { extractor?.release() }
            if (decodeGen == gen) call { RoomNative.musicFeedEnd(it, gen) }
        }
    }

    /** Hands the core a piece; waits while enough waits (it plays in real time). False: stop, this song is stale. */
    private fun feed(gen: Int, pcm: ShortArray, frames: Int, channels: Int, rate: Int): Boolean {
        var r = synchronized(lock) { if (handle == 0L) 0 else RoomNative.musicFeed(handle, gen, pcm, frames, channels, rate) }
        while (r == 2) {
            SystemClock.sleep(30)
            if (decodeGen != gen) return false
            r = synchronized(lock) { if (handle == 0L) 0 else RoomNative.musicFeed(handle, gen, null, 0, channels, rate) }
        }
        return r != 0
    }

    // ---- from the core's thread

    override fun onState(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val a = o.optJSONArray("list")
        val list = (0 until (a?.length() ?: 0)).map { i ->
            a!!.getJSONObject(i).let { OwnTrack(it.optString("uri"), it.optString("title"), it.optString("artist"), it.optString("album"), it.optLong("durationMs")) }
        }
        val dj = o.optJSONObject("djNow")
        val s = OwnMusicState(
            host = o.optBoolean("host"), on = o.optBoolean("on"), playing = o.optBoolean("playing"), current = o.optInt("current", -1),
            track = o.optInt("track"), positionMs = o.optLong("positionMs"), durationMs = o.optLong("durationMs"),
            shuffle = o.optBoolean("shuffle"), repeat = o.optInt("repeat"), list = list, may = o.optBoolean("may"),
            guestsControl = o.optBoolean("guestsControl"), guestsPlay = o.optBoolean("guestsPlay"), dj = o.optInt("dj"),
            djName = o.optString("djName"),
            djNow = dj?.takeIf { o.optInt("dj") != 0 }?.let {
                DjNow(it.optString("title"), it.optString("artist"), it.optString("album"), it.optString("cover"), it.optBoolean("playing"),
                    it.optLong("positionMs"), it.optLong("durationMs"))
            },
            notice = o.optString("notice"), noticeSeq = o.optInt("noticeSeq"),
            program = o.optString("program"),
        )
        stateAt = SystemClock.uptimeMillis()
        _state.value = s
        if (restored) save(list)
    }

    override fun onAudio(pcm: ShortArray, frames: Int) {
        out.volume = volume
        out.write(pcm, frames * 2, 2, 48000)
    }

    override fun onBlob(hash: String, data: ByteArray) {
        _covers.value = _covers.value + (hash to data)
    }

    // ---- what stays for the next session

    private fun save(list: List<OwnTrack>) {
        val key = list.joinToString("\n") { "${it.uri}\t${it.title}\t${it.artist}\t${it.album}\t${it.durationMs}" }
        if (key == savedKey) return
        savedKey = key
        val arr = JSONArray()
        list.forEach {
            arr.put(JSONObject().put("uri", it.uri).put("title", it.title).put("artist", it.artist).put("album", it.album).put("durationMs", it.durationMs))
        }
        prefs.edit().putString("list", arr.toString()).apply()
    }

    private fun saveFolderCovers() {
        val o = JSONObject()
        folderCovers.forEach { (k, v) -> o.put(k, v) }
        prefs.edit().putString("folder_covers", o.toString()).apply()
    }

    private fun loadList(): List<OwnTrack> = runCatching {
        val a = JSONArray(prefs.getString("list", "[]"))
        (0 until a.length()).map { a.getJSONObject(it) }.map {
            OwnTrack(it.getString("uri"), it.optString("title"), it.optString("artist"), it.optString("album"), it.optLong("durationMs"))
        }
    }.getOrDefault(emptyList())

    companion object {
        val AUDIO = setOf("mp3", "flac", "m4a", "aac", "ogg", "oga", "opus", "wav", "wave", "mp4", "3gp", "mka", "amr")
        val COVERS = setOf("cover.jpg", "cover.jpeg", "cover.png", "folder.jpg", "folder.jpeg", "folder.png", "front.jpg", "front.png")

        private fun utf8(s: String) = s.toByteArray(Charsets.UTF_8)

        /** Names in order with their numbers as numbers ("2 Song" before "10 Song"), case aside. */
        fun natural(a: String, b: String): Int {
            var i = 0
            var j = 0
            while (i < a.length && j < b.length) {
                val ca = a[i]
                val cb = b[j]
                if (ca.isDigit() && cb.isDigit()) {
                    val si = i
                    val sj = j
                    while (i < a.length && a[i].isDigit()) i++
                    while (j < b.length && b[j].isDigit()) j++
                    val na = a.substring(si, i).trimStart('0')
                    val nb = b.substring(sj, j).trimStart('0')
                    if (na.length != nb.length) return na.length - nb.length
                    val d = na.compareTo(nb)
                    if (d != 0) return d
                } else {
                    val d = ca.lowercaseChar().compareTo(cb.lowercaseChar())
                    if (d != 0) return d
                    i++
                    j++
                }
            }
            return (a.length - i) - (b.length - j)
        }

        /** A cover for the room: square from its middle, at most 320 x 320 and 48 KB (JPEG). */
        fun roomCover(bytes: ByteArray): ByteArray? = runCatching { squareJpeg(bytes) }.getOrNull()

        private fun squareJpeg(bytes: ByteArray): ByteArray? {
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size, bounds)
            var sample = 1
            while (minOf(bounds.outWidth, bounds.outHeight) / (sample * 2) >= 320) sample *= 2
            val b = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, BitmapFactory.Options().apply { inSampleSize = sample }) ?: return null
            val side = minOf(b.width, b.height)
            val square = Bitmap.createBitmap(b, (b.width - side) / 2, (b.height - side) / 2, side, side)
            var size = minOf(320, side)
            var quality = 85
            for (attempt in 0 until 16) {
                val scaled = if (size == side) square else Bitmap.createScaledBitmap(square, size, size, true)
                val out = ByteArrayOutputStream()
                scaled.compress(Bitmap.CompressFormat.JPEG, quality, out)
                if (out.size() <= 48 * 1024) return out.toByteArray()
                if (quality > 55) quality -= 10 else if (size > 96) size = size * 3 / 4 else break
            }
            return null
        }
    }
}
