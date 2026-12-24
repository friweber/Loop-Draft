package com.loopdraft.app

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

// ---------------------------------------------------------------------------------------------------------------
// The techno database on the phone: ten genres, each with a kit, four sounds and pedals, twelve patterns and a whole
// song built from them. BROWSE > STYLES lists the genres next to the library's styles (SOUND sets one up, + TUNE
// builds its song); NOTES > GROOVES lists their patterns. The patterns are the MIDI files of content/techno, packed
// into techno.pack; the engine reads them (midiToScene).
// ---------------------------------------------------------------------------------------------------------------

class TechnoGenre(val name: String, val bpm: Int, val root: Int, val scale: Int, val vibe: String)
class TechnoPattern(val genre: Int, val drum: Boolean, val cat: Int, val title: String, val bars: Int, val energy: Int, val about: String, val off: Int, val size: Int)
class TechnoScene(val title: String, val off: Int, val size: Int)
class TechnoSong(val title: String, val bpm: Int, val root: Int, val scale: Int, val chain: String, val genre: Int, val scenes: List<TechnoScene>)

class TechnoPack(val genres: List<TechnoGenre>, val patterns: List<TechnoPattern>, val songs: List<TechnoSong>, private val blob: ByteArray) {
    /** One MIDI file out of the pack, or null if the numbers do not fit. */
    fun bytes(off: Int, size: Int): ByteArray? =
        if (off < 0 || size <= 0 || off.toLong() + size > blob.size) null else blob.copyOfRange(off, off + size)

    /** The `which`-th pattern of a kind in a genre (the first one if there are fewer). */
    fun find(genre: Int, drum: Boolean, cat: Int, which: Int): TechnoPattern? {
        var first: TechnoPattern? = null
        var n = 0
        for (p in patterns) {
            if (p.genre == genre && p.drum == drum && p.cat == cat) {
                if (first == null) first = p
                if (n == which) return p
                n++
            }
        }
        return first
    }
}

fun parseTechnoPack(json: String, blob: ByteArray): TechnoPack? = try {
    val o = org.json.JSONObject(json)
    val genres = ArrayList<TechnoGenre>()
    val ga = o.getJSONArray("genres")
    for (i in 0 until ga.length()) {
        val g = ga.getJSONObject(i)
        genres.add(TechnoGenre(g.getString("name"), g.getInt("bpm"), g.getInt("root"), g.getInt("scale"), g.optString("vibe", "")))
    }
    val patterns = ArrayList<TechnoPattern>()
    val pa = o.getJSONArray("patterns")
    for (i in 0 until pa.length()) {
        val p = pa.getJSONObject(i)
        patterns.add(TechnoPattern(p.getInt("g"), p.getBoolean("drum"), p.getInt("cat"), p.getString("title"), p.optInt("bars", 1), p.optInt("energy", 0), p.optString("about", ""), p.getInt("off"), p.getInt("size")))
    }
    val songs = ArrayList<TechnoSong>()
    val sa = o.optJSONArray("songs")
    if (sa != null) {
        for (i in 0 until sa.length()) {
            val so = sa.getJSONObject(i)
            val scenes = ArrayList<TechnoScene>()
            val sc = so.getJSONArray("scenes")
            for (k in 0 until sc.length()) { val x = sc.getJSONObject(k); scenes.add(TechnoScene(x.optString("title", ""), x.getInt("off"), x.getInt("size"))) }
            val gs = so.optJSONArray("genres")
            songs.add(TechnoSong(so.getString("title"), so.getInt("bpm"), so.getInt("root"), so.getInt("scale"), so.optString("chain", ""), if (gs != null && gs.length() > 0) gs.getInt(0) else 0, scenes))
        }
    }
    TechnoPack(genres, patterns, songs, blob)
} catch (e: Exception) {
    null
}

val DRUM_CATS = listOf("INTRO", "GROOVE", "PEAK", "BREAK", "FILL", "OUTRO")
val SYNTH_CATS = listOf("BASS", "LEAD", "ARP", "CHORDS", "PAD")
val SCALE_NAMES = listOf("minor", "major", "dorian", "pentatonic")

/** "Acid Techno / 303" -> "Acid Techno": what fits on a button. */
fun shortGenre(name: String): String = name.substringBefore(" / ").substringBefore(" & ")

/** The kit, the four sounds and the pedals of a set-up. Returns the names the library does not have. */
private fun AppState.applySounds(setup: GenreSetup): List<String> {
    val missing = ArrayList<String>()
    fun load(kind: String, name: String, synth: Int) {
        val item = library.firstOrNull { it.kind == kind && it.name == name }
        val text = if (item == null) null else libText(item)
        if (text == null || Native.importContent(text, 0, synth, false).isNotEmpty()) missing.add(name)
    }
    load("drumkit", setup.kit, 0)
    Native.setActiveSynths(4)
    for (i in 0 until 4) load("instrument", setup.inst[i], i)
    for (t in 0 until 5) {
        for (slot in 0 until 6) {
            val st = if (slot < 2) setup.fx[t][slot] else null
            if (st != null && st.type > 0) {
                val flags = (if ((st.flags and 1) != 0) 1 else 0) or (if ((st.flags and 2) != 0 && Native.fxCanSync(st.type, 0)) 2 else 0)
                Native.setFxSlotFull(t, slot, st.type, st.amount, st.rate, false, 0, 0.5f, 0.5f, st.mix, flags, false)
            } else {
                Native.setFxSlotFull(t, slot, 0, 0.5f, 0.4f, false, 0, 0.5f, 0.5f, 1f, 0, false)
            }
        }
    }
    return missing
}

/**
 * SET UP SOUNDS (song = false): tempo, key, drum kit, four sounds and pedals of a genre.
 * BUILD A SONG (song = true): that, and six grooves A to F (intro, groove, break, peak, build, outro) in song order.
 * Either is one undo step.
 */
fun AppState.setUpGenre(g: Int, song: Boolean) {
    val pack = techno
    val genre = pack?.genres?.getOrNull(g)
    val setup = GENRE_SETUPS.getOrNull(g)
    if (pack == null || genre == null || setup == null) { genreMsg = "The genre database is not loaded yet."; return }
    stopListening()
    Native.beginBatch()
    Native.setParam(P.BPM, 0, genre.bpm.toFloat())
    Native.setParam(P.ROOT, 0, genre.root.toFloat())
    Native.setParam(P.SCALE, 0, genre.scale.coerceIn(0, 3).toFloat())
    val missing = applySounds(setup)
    if (song) {
        for (i in 0 until 6) {
            val part = SONG_PARTS[i]
            Native.clearScene(i)
            Native.setSceneBars(i, 1)                         // the patterns decide how long the groove is
            val d = pack.find(g, true, part.drums, 0)
            val db = if (d == null) null else pack.bytes(d.off, d.size)
            if (db != null) Native.putMidi(i, 0, db)
            for (y in 0 until 4) {
                if (part.role[y] < 0) continue
                val q = pack.find(g, false, part.role[y], part.which[y])
                val qb = if (q == null) null else pack.bytes(q.off, q.size)
                if (qb != null) Native.putMidi(i, y + 1, qb)
            }
        }
        Native.setChain(SONG_CHAIN)
    }
    Native.endBatch()
    if (song) {
        songMode = true
        Native.setSongMode(true)
        scene = 0; drumBar = 0; rollPage = 0; selChainPos = 0
    }
    genreMsg = genre.name + (if (song) ": a whole song is in grooves A to F (intro, groove, break, peak, build, outro) and on the SONG screen. SONG is on, so PLAY runs it from the start. "
                             else ": tempo, key, drum kit, four sounds and pedals are set. ") +
        setup.why + " UNDO takes it all back." + (if (missing.isEmpty()) "" else " Not found in the library: " + missing.joinToString(", ") + ".")
    rev++
}

/** One of the database's finished songs: its sounds, its grooves and their order. One undo step. */
fun AppState.loadStarterSong(n: Int) {
    val pack = techno
    val so = pack?.songs?.getOrNull(n)
    if (pack == null || so == null) { starterMsg = "That song is not in the database."; return }
    val setup = GENRE_SETUPS.getOrNull(so.genre)
    stopListening()
    Native.beginBatch()
    Native.setParam(P.BPM, 0, so.bpm.toFloat())
    Native.setParam(P.ROOT, 0, so.root.toFloat())
    Native.setParam(P.SCALE, 0, so.scale.coerceIn(0, 3).toFloat())
    if (setup != null) applySounds(setup)
    val count = minOf(NUM_SCENES, so.scenes.size)
    for (i in 0 until count) {
        Native.clearScene(i)
        Native.setSceneBars(i, 1)
        val b = pack.bytes(so.scenes[i].off, so.scenes[i].size) ?: continue
        for (part in 0..4) Native.putMidi(i, part, b)          // one file holds all five tracks, each on its own channel
    }
    val order = so.chain.map { it - 'A' }.filter { it in 0 until count }
    if (order.isNotEmpty()) Native.setChain(order.toIntArray())
    Native.endBatch()
    songMode = true
    Native.setSongMode(true)
    scene = 0; drumBar = 0; rollPage = 0; selChainPos = 0
    styleMsg = ""
    starterMsg = "${so.title} is in grooves A to ${SCENE_NAMES[(count - 1).coerceIn(0, NUM_SCENES - 1)]} and on the SONG screen. SONG is on, so PLAY runs it. UNDO takes it back."
    rev++
}

@Composable
fun StarterSongs(s: AppState) {
    val skin = LocalSkin.current
    val pack = s.techno ?: return
    if (pack.songs.isEmpty()) return
    ModulePanel("Finished starter songs", accent = skin.tertiary) {
        pack.songs.forEachIndexed { i, so ->
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    SilkLabel(so.title.substringAfter(": "), color = skin.silk, size = 12)
                    SilkLabel("${so.bpm} BPM  •  ${so.scenes.size} grooves  •  ${so.chain.length} parts", color = skin.muted, size = 9, bold = false)
                }
                HwButton("LOAD", ledColor = skin.tertiary, height = 40.dp, pad = 12.dp) { s.loadStarterSong(i) }
            }
        }
        SilkLabel("A song replaces the sounds, the grooves it uses and the song order.", color = skin.muted, size = 9, bold = false)
        if (s.starterMsg.isNotEmpty()) Prose(s.starterMsg, color = skin.tertiary, lines = 4)
    }
}
