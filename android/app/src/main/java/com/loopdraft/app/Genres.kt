package com.loopdraft.app

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

// ---------------------------------------------------------------------------------------------------------------
// The techno database on the phone: ten genres, each with a kit, four sounds and pedals (SET UP SOUNDS), twelve
// patterns to listen to and put into a groove, and a whole song built from them (BUILD A SONG). The patterns are the
// MIDI files of content/techno, packed into techno.pack; the engine reads them (midiToScene).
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
    Native.stopPreview(); heard = -1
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
    if (pack == null || so == null) { genreMsg = "That song is not in the database."; return }
    val setup = GENRE_SETUPS.getOrNull(so.genre)
    Native.stopPreview(); heard = -1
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
    genreMsg = "${so.title} is in grooves A to ${SCENE_NAMES[(count - 1).coerceIn(0, NUM_SCENES - 1)]} and on the SONG screen. SONG is on, so PLAY runs it. UNDO takes it back."
    rev++
}

@Composable
fun GenrePanel(s: AppState) {
    val skin = LocalSkin.current
    val pack = s.techno
    ModulePanel("Techno genres", accent = skin.positive) {
        if (pack == null || pack.genres.isEmpty()) {
            SilkLabel("Loading the database...", color = skin.muted, size = 10, bold = false)
        } else {
            val g = s.genre.coerceIn(0, pack.genres.size - 1)
            SilkLabel("Pick one. Then its sounds, or a whole song, are one tap away.", color = skin.muted, size = 9, bold = false)
            for (row in pack.genres.indices.chunked(2)) {
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    for (i in row) {
                        HwButton(shortGenre(pack.genres[i].name), Modifier.weight(1f), on = g == i, ledColor = skin.positive, height = 38.dp, pad = 3.dp) {
                            if (s.heard >= 0) { Native.stopPreview(); s.heard = -1 }
                            s.genre = i; s.genreMsg = ""; s.patternMsg = ""
                        }
                    }
                    if (row.size == 1) Spacer(Modifier.weight(1f))
                }
            }
            val genre = pack.genres[g]
            SilkLabel("${genre.name}  •  ${genre.bpm} BPM  •  ${NOTE_NAMES[((genre.root % 12) + 12) % 12]} ${SCALE_NAMES[genre.scale.coerceIn(0, 3)]}", color = skin.silk, size = 12)
            Prose(genre.vibe, lines = 3)
            Prose("Here: " + (GENRE_SETUPS.getOrNull(g)?.why ?: ""), color = skin.silk, lines = 3)
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                HwButton("SET UP SOUNDS", Modifier.weight(1f), ledColor = skin.secondary, height = 48.dp, pad = 2.dp) { s.setUpGenre(g, false) }
                HwButton("BUILD A SONG", Modifier.weight(1f), ledColor = skin.positive, height = 48.dp, pad = 2.dp) { s.setUpGenre(g, true) }
            }
            if (!s.wide) {
                HwButton("ITS PATTERNS FOR ${TRACK_NAMES[s.track.coerceIn(0, 4)].uppercase()}: LISTEN AND PUT", Modifier.fillMaxWidth(), ledColor = skin.secondary, height = 40.dp, pad = 2.dp) { s.browsePage = 1 }
            }
            if (s.genreMsg.isNotEmpty()) Prose(s.genreMsg, color = skin.tertiary, lines = 6)
        }
    }
}

/** The genre's patterns for the selected track: listen to one on its own, put it into the open groove. */
@Composable
fun GenrePatterns(s: AppState) {
    val skin = LocalSkin.current
    val pack = s.techno ?: return
    if (pack.genres.isEmpty()) return
    val g = s.genre.coerceIn(0, pack.genres.size - 1)
    val track = s.track.coerceIn(0, 4)
    val drum = track == 0
    val previewing = remember(s.rev, s.heard) { Native.previewing() }
    val heard = if (previewing) s.heard else -1
    // a synth track sees every synth pattern; the ones written for its usual job come first
    val want = when (track) { 1 -> listOf(0); 2 -> listOf(1, 2); 3 -> listOf(3); 4 -> listOf(4); else -> emptyList() }
    val list = remember(pack, g, track) {
        pack.patterns.withIndex().filter { it.value.genre == g && it.value.drum == drum }.sortedBy { if (drum || it.value.cat in want) 0 else 1 }
    }
    ModulePanel("Patterns for ${TRACK_NAMES[track]}: ${shortGenre(pack.genres[g].name)}", accent = if (drum) skin.primary else SYNTH_GHOST_COLORS[(track - 1) % 4]) {
        if (!s.wide) {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel("${pack.genres[g].name}  •  ${pack.genres[g].bpm} BPM", color = skin.silk, size = 11, modifier = Modifier.weight(1f))
                HwButton("OTHER GENRE", height = 30.dp, pad = 9.dp) { s.browsePage = 0 }
            }
        }
        SilkLabel("LISTEN plays one on its own. PUT writes it into groove ${SCENE_NAMES[s.scene]}.", color = skin.muted, size = 9, bold = false)
        for (entry in list) {
            val idx = entry.index
            val p = entry.value
            val cat = (if (drum) DRUM_CATS else SYNTH_CATS).getOrElse(p.cat) { "" }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    SilkLabel(p.title, color = skin.silk, size = 12)
                    SilkLabel("$cat  •  ${p.bars} bars  •  energy ${p.energy} of 5", color = skin.muted, size = 9, bold = false)
                }
                HwButton(if (heard == idx) "STOP" else "LISTEN", on = heard == idx, ledColor = skin.secondary, height = 40.dp, pad = 9.dp) {
                    if (heard == idx) {
                        Native.stopPreview(); s.heard = -1
                    } else {
                        val b = pack.bytes(p.off, p.size)
                        if (b != null && Native.previewMidi(b, track)) {
                            s.heard = idx; s.heardFrames = 0; s.heardTrack = s.track; s.heardGenre = s.genre; s.patternMsg = ""
                            if (!s.playing) Native.play(s.scene)
                        } else {
                            s.patternMsg = "\"${p.title}\" holds nothing for ${TRACK_NAMES[track]}."
                        }
                    }
                    s.rev++
                }
                HwButton("PUT", ledColor = skin.positive, height = 40.dp, pad = 12.dp) {
                    val b = pack.bytes(p.off, p.size)
                    val bars = if (b == null) 0 else Native.putMidi(s.scene, track, b)
                    s.heard = -1
                    s.patternMsg = if (bars > 0) "\"${p.title}\" is on ${TRACK_NAMES[track]} in groove ${SCENE_NAMES[s.scene]}. UNDO takes it back."
                                   else "\"${p.title}\" holds nothing for ${TRACK_NAMES[track]}."
                    s.rev++
                }
            }
        }
        if (s.patternMsg.isNotEmpty()) Prose(s.patternMsg, color = skin.tertiary, lines = 3)
    }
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
    }
}
