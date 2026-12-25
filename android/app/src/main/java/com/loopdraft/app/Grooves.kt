package com.loopdraft.app

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

// ---------------------------------------------------------------------------------------------------------------
// Patterns, sounds and styles, each one tap away:
//  - NOTES > GROOVES: every drum pattern, bass line, melody and chord pattern of the library's grooves and of the
//    techno database, for the track that is selected. A tap plays one on its own, PUT writes it into the open groove.
//  - SOUND > MORE: the library's drum kits and instruments, straight on the sound screen.
//  - BROWSE > STYLES: one example per style. SOUND sets up how it sounds, + TUNE also writes the example.
// ---------------------------------------------------------------------------------------------------------------

/** What one groove of the library holds (which tracks have something), read once when the library is loaded. */
class GrooveInfo(val item: LibItem, val set: String, val part: String, val bpm: Int, val bars: Int, val has: BooleanArray)

val PART_KEYS = listOf("bass", "lead", "syn3", "syn4")

fun grooveInfo(item: LibItem, text: String): GrooveInfo? = try {
    val o = org.json.JSONObject(text)
    val has = BooleanArray(5)
    val steps = o.optJSONObject("drums")?.optJSONObject("steps")
    if (steps != null) {
        val keys = steps.keys()
        while (keys.hasNext()) {
            val row = steps.optString(keys.next())
            if (row.any { c -> c == 'x' || c == 'X' || c == '2' || c == '3' || c == '4' }) has[0] = true
        }
    }
    val syn = o.optJSONArray("synths")
    if (syn != null) {
        for (i in 0 until syn.length()) {
            val e = syn.optJSONObject(i) ?: continue
            val t = PART_KEYS.indexOf(e.optString("track"))
            val n = e.optJSONArray("notes")
            if (t >= 0 && n != null && n.length() > 0) has[t + 1] = true
        }
    }
    val name = item.name
    val cut = name.indexOf(": ")
    GrooveInfo(item, if (cut > 0) name.substring(0, cut) else "", if (cut > 0) name.substring(cut + 2) else name,
        o.optInt("bpm", 120), o.optInt("bars", 1).coerceIn(1, MAX_BARS), has)
} catch (e: Exception) {
    null
}

/** One example of a style: four grooves of the library that belong together, and the order they make a tune in. */
class StyleExample(val name: String, val example: String, val bpm: Int, val key: String, val about: String, val grooves: List<String>, val chain: String)

fun parseStyles(json: String): List<StyleExample> = try {
    val a = org.json.JSONObject(json).getJSONArray("styles")
    val out = ArrayList<StyleExample>()
    for (i in 0 until a.length()) {
        val o = a.getJSONObject(i)
        val g = o.getJSONArray("grooves")
        val names = ArrayList<String>()
        for (k in 0 until g.length()) names.add(g.getString(k))
        out.add(StyleExample(o.getString("name"), o.optString("example"), o.optInt("bpm"), o.optString("key"), o.optString("about"), names, o.optString("chain")))
    }
    out
} catch (e: Exception) {
    emptyList()
}

fun barsText(n: Int) = if (n == 1) "1 bar" else "$n bars"

// ------------------------------------------------------------------ NOTES > GROOVES

/** A style in the picker: grooves of the library with that style, a genre of the techno database, or both. */
class PickStyle(val key: String, val label: String, val libStyles: MutableList<String>, var genre: Int)

/** One thing to listen to: a part of a library groove (`info`, taken from track `from`) or a pattern of the techno database. */
class PickRow(val key: String, val title: String, val sub: String, val info: GrooveInfo?, val from: Int, val pat: TechnoPattern?)

private fun styleOf(g: GrooveInfo) = if (g.item.user) "yours" else g.item.style.ifEmpty { "other" }

/** What a style is called on its button: the first of its names, short enough to fit three in a row. */
private fun styleLabel(name: String): String {
    val first = name.substringBefore(" / ").trim().lowercase()
    return when (first) {
        "deep" -> "deep house"
        "liquid drum & bass" -> "liquid dnb"
        "hypnotic berlin techno" -> "berlin techno"
        else -> first
    }
}

fun AppState.pickStyles(): List<PickStyle> {
    val map = LinkedHashMap<String, PickStyle>()
    for (g in grooveInfos) {
        val st = styleOf(g)
        val label = styleLabel(st)
        val p = map.getOrPut(label) { PickStyle(label, label.uppercase(), ArrayList(), -1) }
        if (st !in p.libStyles) p.libStyles.add(st)
    }
    val pack = techno
    if (pack != null) {
        pack.genres.forEachIndexed { i, gn ->
            val label = styleLabel(shortGenre(gn.name))
            val p = map.getOrPut(label) { PickStyle(label, label.uppercase(), ArrayList(), -1) }
            p.genre = i
        }
    }
    return map.values.sortedBy { it.key }
}

/** What a style has for a track. A synth track gets the parts written for it; with allParts also those of the other synth tracks. */
fun AppState.pickRows(style: PickStyle, track: Int, allParts: Boolean): List<PickRow> {
    val own = ArrayList<PickRow>()
    val others = ArrayList<PickRow>()
    for (g in grooveInfos) {
        if (styleOf(g) !in style.libStyles) continue
        val line = (if (g.set.isEmpty()) "" else g.set + "  •  ") + barsText(g.bars)
        if (track == 0) {
            if (g.has[0]) own.add(PickRow("lib:${g.item.path}:0", g.part, line, g, 0, null))
        } else {
            if (g.has[track]) own.add(PickRow("lib:${g.item.path}:$track", g.part, line, g, track, null))
            if (allParts) {
                for (f in 1..4) {
                    if (f != track && g.has[f]) others.add(PickRow("lib:${g.item.path}:$f", g.part, "$line  •  written for ${TRACK_NAMES[f]}", g, f, null))
                }
            }
        }
    }
    val pack = techno
    if (pack != null && style.genre >= 0) {
        val want = when (track) { 1 -> listOf(0); 2 -> listOf(1, 2); 3 -> listOf(3); 4 -> listOf(4); else -> emptyList() }
        pack.patterns.forEachIndexed { idx, p ->
            if (p.genre == style.genre && p.drum == (track == 0)) {
                val mine = track == 0 || p.cat in want
                val cat = (if (p.drum) DRUM_CATS else SYNTH_CATS).getOrElse(p.cat) { "" }
                val row = PickRow("tk:$idx", p.title, "$cat  •  ${barsText(p.bars)}  •  energy ${p.energy} of 5", null, 0, p)
                if (mine) own.add(row) else if (allParts) others.add(row)
            }
        }
    }
    return own + others
}

/** Ends the listening. If the transport only ran because of it, that stops too. */
fun AppState.stopListening() {
    if (heardKey.isEmpty()) return
    Native.stopPreview()
    if (heardStarted && Native.isPlaying()) Native.stopTransport()
    heardKey = ""; heardStarted = false
    rev++
}

/** A tap on a row: it plays on its own, on the selected track; a second tap stops it. */
fun AppState.listen(row: PickRow, track: Int) {
    if (heardKey == row.key) { stopListening(); return }
    val p = row.pat
    val g = row.info
    val ok = if (p != null) {
        val b = techno?.bytes(p.off, p.size)
        b != null && Native.previewMidi(b, track)
    } else {
        val text = if (g == null) null else libText(g.item)
        text != null && Native.previewContentPart(text, row.from, track, grooveWithSound)
    }
    if (ok) {
        if (heardKey.isEmpty()) heardStarted = false
        heardKey = row.key; heardFrames = 0; heardTrack = this.track; grooveMsg = ""
        if (!Native.isPlaying()) { Native.play(scene); heardStarted = true }
    } else {
        grooveMsg = "\"${row.title}\" holds nothing for ${TRACK_NAMES[track]}."
    }
    rev++
}

/** PUT: the row's pattern goes onto the selected track of the open groove (one undo step). It keeps playing, now as part of the groove. */
fun AppState.putRow(row: PickRow, track: Int): Int {
    val p = row.pat
    val g = row.info
    val withSound = p == null && grooveWithSound
    val bars = if (p != null) {
        val b = techno?.bytes(p.off, p.size)
        if (b == null) 0 else Native.putMidi(scene, track, b)
    } else {
        val text = if (g == null) null else libText(g.item)
        if (text == null) 0 else Native.putContentPart(text, scene, row.from, track, withSound)
    }
    if (heardKey.isNotEmpty()) { Native.stopPreview(); heardKey = ""; heardStarted = false }
    grooveMsg = if (bars > 0) "\"${row.title}\" is on ${TRACK_NAMES[track]} in groove ${SCENE_NAMES[scene]}" + (if (withSound) ", with its sound" else "") + ". UNDO takes it back."
                else "\"${row.title}\" holds nothing for ${TRACK_NAMES[track]}."
    rev++
    return bars
}

@Composable
private fun PatternRow(title: String, sub: String, on: Boolean, accent: Color, onListen: () -> Unit, onPut: () -> Unit) {
    val skin = LocalSkin.current
    val shape = RoundedCornerShape(8.dp)
    Row(
        Modifier.fillMaxWidth().clip(shape).background(if (on) accent.copy(alpha = 0.22f) else skin.recess)
            .border(if (on) 2.dp else 1.dp, if (on) accent else skin.line, shape)
            .clickable { onListen() }
            .padding(start = 9.dp, end = 5.dp, top = 5.dp, bottom = 5.dp),
        horizontalArrangement = Arrangement.spacedBy(7.dp), verticalAlignment = Alignment.CenterVertically
    ) {
        SilkLabel(if (on) "STOP" else "PLAY", color = if (on) accent else skin.muted, size = 9, mono = true, modifier = Modifier.width(32.dp))
        Column(Modifier.weight(1f)) {
            SilkLabel(title, color = skin.silk, size = 12)
            SilkLabel(sub, color = skin.muted, size = 9, bold = false)
        }
        HwButton("PUT", ledColor = skin.positive, height = 38.dp, pad = 12.dp) { onPut() }
    }
}

/** NOTES > GROOVES: patterns for the selected track, style by style. */
@Composable
fun TrackGrooves(s: AppState) {
    val skin = LocalSkin.current
    val track = s.track.coerceIn(0, 4)
    val accent = if (track == 0) skin.primary else SYNTH_GHOST_COLORS[(track - 1) % 4]
    val styles = remember(s.grooveInfos.size, s.techno) { s.pickStyles() }
    ModulePanel("Grooves for ${TRACK_NAMES[track]}", accent = accent) {
        if (styles.isEmpty()) {
            SilkLabel("Loading the patterns...", color = skin.muted, size = 10, bold = false)
        } else {
            val found = styles.indexOfFirst { it.key == s.grooveStyle }
            val at = if (found < 0) 0 else found
            val style = styles[at]
            val rows = remember(style.key, track, s.grooveAllParts, s.grooveInfos.size, s.techno) { s.pickRows(style, track, s.grooveAllParts) }
            val previewing = remember(s.rev, s.heardKey) { Native.previewing() }
            val heard = if (previewing) s.heardKey else ""
            val pick: (Int) -> Unit = { i ->
                s.stopListening()
                s.grooveStyle = styles[(i + styles.size) % styles.size].key
                s.grooveMsg = ""
            }
            Row(horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
                HwButton("<", height = 42.dp, pad = 13.dp) { pick(at - 1) }
                HwButton(if (s.grooveStyleOpen) "PICK A STYLE" else "STYLE: ${style.label}", Modifier.weight(1f), on = s.grooveStyleOpen, ledColor = accent, height = 42.dp, pad = 2.dp) {
                    s.grooveStyleOpen = !s.grooveStyleOpen
                }
                HwButton(">", height = 42.dp, pad = 13.dp) { pick(at + 1) }
            }
            if (s.grooveStyleOpen) {
                for (chunk in styles.indices.chunked(3)) {
                    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                        for (i in chunk) {
                            HwButton(styles[i].label, Modifier.weight(1f), on = i == at, ledColor = accent, height = 34.dp, pad = 2.dp) { pick(i); s.grooveStyleOpen = false }
                        }
                        for (k in chunk.size until 3) Spacer(Modifier.weight(1f))
                    }
                }
            } else {
                SilkLabel("Tap one: it plays on its own. PUT writes it into groove ${SCENE_NAMES[s.scene]}.", color = skin.muted, size = 9, bold = false)
                for (row in rows) {
                    PatternRow(row.title, row.sub, heard == row.key, accent, onListen = { s.listen(row, track) }, onPut = { s.putRow(row, track) })
                }
                if (rows.isEmpty()) {
                    Prose("This style has nothing written for ${TRACK_NAMES[track]}." + (if (track > 0 && !s.grooveAllParts) " The parts of its other tracks may fit: turn them on below." else ""), lines = 3)
                }
                if (rows.any { it.info != null }) {
                    HwButton(if (s.grooveWithSound) "BRINGS ITS OWN SOUND: ON" else "BRINGS ITS OWN SOUND: OFF", Modifier.fillMaxWidth(), on = s.grooveWithSound, ledColor = skin.tertiary, showLed = true, height = 34.dp) {
                        s.stopListening(); s.grooveWithSound = !s.grooveWithSound
                    }
                    SilkLabel(if (s.grooveWithSound) "You hear and get the pattern with the sound it was written for." else "You hear and get the pattern with the sound that is on the track.", color = skin.muted, size = 9, bold = false)
                }
                if (track > 0) {
                    HwButton(if (s.grooveAllParts) "PARTS OF THE OTHER TRACKS: SHOWN" else "PARTS OF THE OTHER TRACKS: HIDDEN", Modifier.fillMaxWidth(), on = s.grooveAllParts, ledColor = skin.secondary, showLed = true, height = 34.dp) {
                        s.stopListening(); s.grooveAllParts = !s.grooveAllParts
                    }
                }
                if (s.grooveMsg.isNotEmpty()) Prose(s.grooveMsg, color = skin.tertiary, lines = 3)
            }
        }
    }
}

// ------------------------------------------------------------------ SOUND > MORE

/** A family on the shelf: its button, the style of its real instruments and that of its computed presets ("" = it has none). */
private class Family(val label: String, val real: String, val style: String)

private val FAMILIES = listOf(
    Family("BASS", "real basses", "bass"), Family("KEYS", "real keys", "keys & chords"), Family("GUITAR", "real guitars", "guitar & amps"), Family("STRINGS", "real strings", ""),
    Family("BRASS", "real brass", ""), Family("WINDS", "real winds", ""), Family("MALLETS", "real mallets", ""), Family("LEAD", "", "lead & acid"),
    Family("PADS", "", "pads & vector"), Family("PLUCK", "", "pluck & arp")
)

private fun familyOf(item: LibItem): String =
    if (item.user) "YOURS" else if (item.style.isEmpty()) "OTHER" else FAMILIES.firstOrNull { it.real == item.style || it.style == item.style }?.label ?: "OTHER"

/** A kit or an instrument of the library onto the selected track; the notes of the grooves stay. One undo step. */
fun AppState.loadSound(item: LibItem) {
    val text = libText(item)
    val err = if (text == null) "could not be read" else Native.importContent(text, scene, synth, false)
    val where = if (item.kind == "drumkit") "the drums" else TRACK_NAMES[synth + 1]
    shelfMsg = if (err.isEmpty()) "\"${item.name}\" is on $where. UNDO takes it back." else "\"${item.name}\" has an error: $err"
    if (err.isEmpty()) {
        shelfLast = item.path
        if (item.kind == "drumkit") Native.auditionPad(0) else Native.audition(synth)
    }
    rev++
}

/** The library's drum kits (kind "drumkit") or instruments (kind "instrument") on the SOUND screen: closed it is one button. */
@Composable
fun SoundShelf(s: AppState, kind: String) {
    val skin = LocalSkin.current
    val drums = kind == "drumkit"
    val synth = s.synth.coerceIn(0, 3)
    val accent = if (drums) skin.primary else SYNTH_GHOST_COLORS[synth % 4]
    val items = s.library.filter { it.kind == kind }.sortedBy { it.name.substringAfter(" - ").lowercase() }
    if (!s.shelfOpen) {
        HwButton(if (drums) "MORE DRUM KITS (${items.size})" else "MORE SOUNDS: ${items.size + INSTRUMENT_NAMES.size - 1} PRESETS", Modifier.fillMaxWidth(), ledColor = accent, height = 42.dp) {
            s.shelfOpen = true; s.shelfMsg = ""
        }
        return
    }
    ModulePanel(
        title = if (drums) "Drum kits" else "Presets for ${TRACK_NAMES[synth + 1]}",
        accent = accent,
        trailing = { HwButton("CLOSE", ledColor = skin.primary, height = 26.dp, pad = 8.dp) { s.shelfOpen = false } }
    ) {
        val shown: List<LibItem>
        var basic = false
        if (drums) {
            val real = items.filter { it.style == "real drums" }
            if (real.isNotEmpty()) {
                SilkLabel("REAL DRUMS", color = skin.silk, size = 9)
                for (chunk in real.chunked(2)) {
                    Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                        for (item in chunk) HwButton(item.name, Modifier.weight(1f), on = s.shelfLast == item.path, ledColor = accent, height = 42.dp, pad = 2.dp) { s.loadSound(item) }
                        for (k in chunk.size until 2) Spacer(Modifier.weight(1f))
                    }
                }
                SilkLabel("DRUM MACHINES AND COMPUTED DRUMS", color = skin.silk, size = 9)
            }
            shown = items.filter { it.style != "real drums" }
        } else {
            val have = items.map { familyOf(it) }.distinct()
            val chips = FAMILIES.map { it.label }.filter { it in have } + listOf("OTHER", "BASIC", "YOURS").filter { it == "BASIC" || it in have }
            val usual = listOf("BASS", "LEAD", "KEYS", "PADS")[synth]
            val fam = if (s.shelfFamily in chips) s.shelfFamily else if (usual in chips) usual else chips[0]
            for (chunk in chips.chunked(4)) {
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    for (c in chunk) HwButton(c, Modifier.weight(1f), on = fam == c, ledColor = accent, height = 32.dp, pad = 1.dp) { s.shelfFamily = c }
                    for (k in chunk.size until 4) Spacer(Modifier.weight(1f))
                }
            }
            basic = fam == "BASIC"
            shown = if (basic) emptyList() else items.filter { familyOf(it) == fam && (it.user || !it.style.startsWith("real ")) }
            val real = FAMILIES.firstOrNull { it.label == fam }?.real ?: ""
            if (items.any { !it.user && real.isNotEmpty() && it.style == real }) {
                SilkLabel("REAL INSTRUMENTS", color = skin.silk, size = 9)
                RealPresets(s, synth, real, accent)
                if (shown.isNotEmpty()) SilkLabel("SYNTHS", color = skin.silk, size = 9)
            }
        }
        if (basic) {
            val cur = remember(s.rev, synth) { Native.getParam(P.SYN_INSTRUMENT, synth).toInt() }
            for (chunk in (1 until INSTRUMENT_NAMES.size).chunked(2)) {
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    for (idx in chunk) {
                        HwButton(INSTRUMENT_NAMES[idx], Modifier.weight(1f), on = cur == idx, ledColor = accent, height = 38.dp, pad = 2.dp) {
                            Native.applyInstrument(synth, idx)
                            s.shelfLast = ""; s.shelfMsg = "\"${INSTRUMENT_NAMES[idx]}\" is on ${TRACK_NAMES[synth + 1]}. UNDO takes it back."
                            Native.noteOn(synth, 0, 2); Native.noteOff(synth, 0)
                            s.rev++
                        }
                    }
                    for (k in chunk.size until 2) Spacer(Modifier.weight(1f))
                }
            }
        }
        for (chunk in shown.chunked(2)) {
            Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                for (item in chunk) {
                    val short = item.name.substringAfter(" - ")
                    HwButton(short, Modifier.weight(1f), on = s.shelfLast == item.path, ledColor = accent, height = 38.dp, pad = 2.dp) { s.loadSound(item) }
                }
                for (k in chunk.size until 2) Spacer(Modifier.weight(1f))
            }
        }
        if (s.shelfMsg.isNotEmpty()) Prose(s.shelfMsg, color = skin.tertiary, lines = 3)
        SilkLabel(if (s.loadingSounds) "Loading the recordings..." else if (drums) "A tap changes kit, pads and drum pedals and plays the kick. Patterns stay." else "A tap changes the sound and its pedals and plays a note. Notes stay.", color = skin.muted, size = 9, bold = false)
    }
}

// ------------------------------------------------------------------ BROWSE > STYLES

/** A style on the STYLES page: an example out of the library (`example`), or a genre of the techno database (`genre`). */
class StyleEntry(val name: String, val line: String, val about: String, val example: StyleExample?, val genre: Int, val band: Boolean)

fun AppState.styleEntries(): List<StyleEntry> {
    val out = ArrayList<StyleEntry>()
    // played by a band: most of its sounds are real instruments (its grooves come from assets/studio)
    val real = library.filter { it.kind == "groove" && it.path.startsWith("studio/") }.map { it.name }.toHashSet()
    for (e in styles) {
        val band = e.grooves.isNotEmpty() && e.grooves[0] in real
        out.add(StyleEntry(e.name, "${e.bpm} BPM  •  ${e.key}" + (if (band) "  •  real instruments" else ""), e.about, e, -1, band))
    }
    val pack = techno
    if (pack != null) {
        pack.genres.forEachIndexed { i, g ->
            out.add(StyleEntry(shortGenre(g.name), "${g.bpm} BPM  •  ${NOTE_NAMES[((g.root % 12) + 12) % 12]} ${SCALE_NAMES[g.scale.coerceIn(0, 3)]}", g.vibe, null, i, false))
        }
    }
    return out.sortedBy { it.name.lowercase() }
}

/**
 * SOUND (tune = false): tempo, key, drum kit, four sounds and their pedals of a style; the grooves keep their notes.
 * + TUNE (tune = true): that, and the style's example in the grooves and in the song order. Either is one undo step.
 */
fun AppState.applyStyle(e: StyleEntry, tune: Boolean) {
    stopListening()
    val ex = e.example
    if (ex == null) {
        setUpGenre(e.genre, tune)
        styleMsg = genreMsg
        return
    }
    val texts = ArrayList<String>()
    for (n in ex.grooves) {
        val item = library.firstOrNull { it.kind == "groove" && !it.user && it.name == n }
        val t = if (item == null) null else libText(item)
        if (t != null) texts.add(t)
    }
    if (texts.isEmpty() || texts.size != ex.grooves.size) { styleMsg = "The grooves of \"${ex.example}\" are not in the library."; rev++; return }
    val count = minOf(NUM_SCENES, texts.size)
    var err = ""
    Native.beginBatch()
    if (!tune) {
        err = Native.importContentSounds(texts[0], true)
    } else {
        for (i in 0 until count) {
            if (err.isNotEmpty()) break
            Native.clearScene(i)
            Native.setSceneBars(i, 1)                         // the groove decides how long it is
            err = Native.importContent(texts[i], i, 0, i == 0)
        }
        if (err.isEmpty()) {
            val order = ex.chain.map { it - 'A' }.filter { it in 0 until count }
            if (order.isNotEmpty()) Native.setChain(order.toIntArray())
        }
    }
    Native.endBatch()
    if (err.isNotEmpty()) {
        Native.undo()
        styleMsg = "${e.name} could not be set up: $err"
        rev++
        return
    }
    if (tune) {
        songMode = true
        Native.setSongMode(true)
        scene = 0; drumBar = 0; rollPage = 0; selChainPos = 0
    }
    styleMsg = if (tune) "${e.name}: the example \"${ex.example}\" is in grooves A to ${SCENE_NAMES[count - 1]} (main part, variation, break, fill) and on the SONG screen. " +
                         "SONG is on, so PLAY runs it from the start. Make it yours on NOTES. UNDO takes it all back."
               else "${e.name}: tempo, key, drum kit, four sounds and their pedals are set, from \"${ex.example}\". Your grooves keep their notes. UNDO takes it back."
    rev++
}

@Composable
fun StylesPanel(s: AppState) {
    val skin = LocalSkin.current
    val entries = remember(s.styles, s.techno, s.library.size) { s.styleEntries() }
    ModulePanel("Styles: one example of each", accent = skin.positive) {
        if (entries.isEmpty()) {
            SilkLabel("Loading the styles...", color = skin.muted, size = 10, bold = false)
        } else {
            Prose("SOUND sets tempo, key, drum kit, four sounds and pedals. + TUNE also writes an example into the grooves and the song.", lines = 3)
            Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                listOf("ALL ${entries.size}", "WITH A BAND ${entries.count { it.band }}", "ELECTRONIC ${entries.count { !it.band }}").forEachIndexed { i, name ->
                    HwButton(name, Modifier.weight(if (i == 0) 0.7f else 1.2f), on = s.styleFilter == i, ledColor = skin.positive, height = 34.dp, pad = 2.dp) { s.styleFilter = i }
                }
            }
            entries.forEachIndexed { i, e ->
                if ((s.styleFilter == 1 && !e.band) || (s.styleFilter == 2 && e.band)) return@forEachIndexed
                val open = s.styleSel == i
                val shape = RoundedCornerShape(8.dp)
                Column(
                    Modifier.fillMaxWidth().clip(shape).background(if (open) skin.positive.copy(alpha = 0.14f) else skin.recess)
                        .border(if (open) 2.dp else 1.dp, if (open) skin.positive else skin.line, shape)
                        .clickable { s.styleSel = if (open) -1 else i; s.styleMsg = "" }
                        .padding(start = 10.dp, end = 5.dp, top = 5.dp, bottom = 5.dp),
                    verticalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            SilkLabel(e.name, color = skin.silk, size = 13)
                            SilkLabel(e.line, color = skin.muted, size = 9, bold = false)
                        }
                        HwButton("SOUND", ledColor = skin.secondary, height = 40.dp, pad = 9.dp) { s.styleSel = i; s.applyStyle(e, false) }
                        HwButton("+ TUNE", ledColor = skin.positive, height = 40.dp, pad = 9.dp) { s.styleSel = i; s.applyStyle(e, true) }
                    }
                    if (open) {
                        if (e.about.isNotEmpty()) Prose(e.about, color = skin.silk, lines = 4)
                        if (s.styleMsg.isNotEmpty()) Prose(s.styleMsg, color = skin.tertiary, lines = 7)
                    }
                }
            }
        }
    }
}
