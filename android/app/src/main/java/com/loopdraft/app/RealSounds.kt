package com.loopdraft.app

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

// ---------------------------------------------------------------------------------------------------------------
// Real instruments and real drums: recordings that ship with the app (assets/studio), played by the engine's Studio
// synth and by the pads. The presets for them are library files in assets/studio/instruments and .../drumkits.
// ---------------------------------------------------------------------------------------------------------------

/** Something the engine has recordings of. The id is what a project stores; a drum also has a name for its lane and its pad. */
class RealSound(val id: Int, val name: String, val group: String, val lane: String, val pad: String)

object Real {
    private fun list(drums: Boolean) = Native.studioList(drums).map { line ->
        val p = line.split("|")
        RealSound(p[0].toInt(), p[1], p[2], p[3], p[4])
    }
    val instruments: List<RealSound> by lazy { list(false) }
    val hits: List<RealSound> by lazy { list(true) }
    fun instrument(id: Int) = instruments.firstOrNull { it.id == id }
    fun hit(id: Int) = hits.firstOrNull { it.id == id }
}

const val STUDIO_MODE = 7

/** The families of instruments: the engine's name, the style of their presets, the button. */
private val REAL_FAMILIES = listOf(
    Triple("keys", "real keys", "KEYS"), Triple("guitar", "real guitars", "GUITAR"), Triple("bass", "real basses", "BASS"), Triple("strings", "real strings", "STRINGS"),
    Triple("brass", "real brass", "BRASS"), Triple("winds", "real winds", "WINDS"), Triple("mallets", "real mallets", "MALLETS")
)
private val HIT_GROUPS = listOf("kick" to "KICK", "snare" to "SNARE", "hats" to "HATS", "cymbals" to "CYMBALS", "toms" to "TOMS", "hands" to "HANDS")

/** The instrument a synth track plays right now, or null if it is a computed synth. */
fun realOn(synth: Int): RealSound? =
    if (Native.getParam(P.SYN_MODE, synth).roundToInt() == STUDIO_MODE) Real.instrument(Native.getParam(P.SYN_STUDIO, synth).roundToInt()) else null

/** STUDIO on the shelf was tapped: the track gets the instrument it had before, or one that suits it. */
fun AppState.takeStudio(synth: Int) {
    val last = Native.getParam(P.SYN_STUDIO, synth).roundToInt()
    val name = (if (last != 1) Real.instrument(last)?.name else null) ?: listOf("Finger Bass", "Grand Piano", "Electric Piano", "String Section")[synth.coerceIn(0, 3)]
    val item = library.firstOrNull { it.kind == "instrument" && !it.user && it.name == name }
    if (item != null) loadSound(item) else { Native.beginEdit(); Native.setParam(P.SYN_MODE, synth, STUDIO_MODE.toFloat()); rev++ }
}

/** What the eight pads are called: on a drum lane and on the pad itself. A pad with a real drum is called after that drum. */
@Composable
fun padNames(s: AppState, jungle: Boolean): List<Pair<String, String>> = remember(s.rev, jungle) {
    List(8) { i ->
        val real = if (jungle) null else Real.hit(Native.getParam(P.PAD_SOUND, i).roundToInt())
        if (jungle) "S${i + 1}" to "S${i + 1}" else if (real != null) real.lane to real.pad else PAD_SHORT[i] to PAD_NAMES[i]
    }
}

/** Families and instruments: a tap puts one on the track, with the pedals that make it sound finished, and plays it. */
@Composable
fun RealInstruments(s: AppState, synth: Int, accent: Color, note: Color) {
    val now = remember(s.rev, synth) { realOn(synth) }
    val usual = listOf("bass", "keys", "keys", "strings")[synth.coerceIn(0, 3)]
    val fam = s.realFamily.ifEmpty { now?.group ?: usual }
    val style = REAL_FAMILIES.firstOrNull { it.first == fam }?.second ?: "real keys"
    for (chunk in REAL_FAMILIES.chunked(4)) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for (f in chunk) HwButton(f.third, Modifier.weight(1f), on = fam == f.first, ledColor = accent, height = 36.dp, pad = 1.dp) { s.realFamily = f.first }
        }
    }
    RealPresets(s, synth, style, accent)
    SilkLabel(if (s.loadingSounds) "Loading the recordings..." else "A tap changes the instrument and its pedals and plays a note. Notes stay.", color = note, size = 9, bold = false)
}

/** The presets of one family of real instruments: the plain ones in the engine's order, each followed by its other versions. */
@Composable
fun RealPresets(s: AppState, synth: Int, style: String, accent: Color) {
    val now = remember(s.rev, synth) { realOn(synth) }
    val order = Real.instruments.map { it.name }
    val shown = s.library.filter { it.kind == "instrument" && !it.user && it.style == style }.sortedWith(compareBy({ order.indexOf(it.name.substringBefore(" - ")).let { i -> if (i < 0) 999 else i } }, { it.name.length > it.name.substringBefore(" - ").length }, { it.name }))
    val last = shown.firstOrNull { it.path == s.shelfLast && it.name.substringBefore(" - ") == now?.name }
    for (chunk in shown.chunked(2)) {
        Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            for (item in chunk) {
                val on = if (last != null) item === last else item.name == now?.name
                HwButton(item.name, Modifier.weight(1f), on = on, ledColor = accent, height = 42.dp, pad = 3.dp) { s.loadSound(item) }
            }
            for (k in chunk.size until 2) Spacer(Modifier.weight(1f))
        }
    }
}

/** What the selected pad plays, and the real drums it could play instead. */
@Composable
fun PadSound(s: AppState, padName: String, accent: Color) {
    val skin = LocalSkin.current
    val pad = s.selPad
    val id = remember(s.rev, pad) { Native.getParam(P.PAD_SOUND, pad).roundToInt() }
    val built = remember(s.rev, pad) { Native.padIsSynth(pad) }
    val real = if (id > 0) Real.hit(id) else null
    val what = if (real != null) real.name else if (built) "built from scratch" else "from the kit"
    HwButton(if (s.hitOpen) "PICK A REAL DRUM FOR $padName" else "SOUND: $what", Modifier.fillMaxWidth(), on = s.hitOpen, ledColor = accent, height = 40.dp, pad = 4.dp) { s.hitOpen = !s.hitOpen }
    if (!s.hitOpen) return
    val usual = listOf("kick", "snare", "hands", "hats", "hats", "snare", "toms", "hands")[pad.coerceIn(0, 7)]
    val group = s.hitGroup.ifEmpty { real?.group ?: usual }
    for (chunk in HIT_GROUPS.chunked(3)) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for (g in chunk) HwButton(g.second, Modifier.weight(1f), on = group == g.first, ledColor = accent, height = 32.dp, pad = 1.dp) { s.hitGroup = g.first }
        }
    }
    for (chunk in Real.hits.filter { it.group == group }.chunked(2)) {
        Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            for (h in chunk) HwButton(h.name, Modifier.weight(1f), on = h.id == id, ledColor = accent, height = 38.dp, pad = 2.dp) { Native.setPadSound(pad, h.id, true); s.rev++ }
            for (k in chunk.size until 2) Spacer(Modifier.weight(1f))
        }
    }
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        HwButton("KIT'S OWN SOUND", Modifier.weight(1f), on = real == null && !built, ledColor = skin.primary, height = 34.dp, pad = 2.dp) {
            Native.clearCustomPad(pad); Native.auditionPad(pad); s.rev++
        }
        HwButton("DONE", ledColor = skin.positive, height = 34.dp, pad = 14.dp) { s.hitOpen = false }
    }
    SilkLabel("A tap changes only this pad and plays it. Decay at its end lets it ring.", color = skin.muted, size = 9, bold = false)
}

/** SETUP: who recorded the instruments. The electric piano's licence asks for this. */
@Composable
fun RealCredits() {
    val skin = LocalSkin.current
    ModulePanel("Who played the real instruments", accent = skin.tertiary) {
        Prose("They are recordings from free sample libraries, cut, tuned and compressed for this app: Versilian Community Sample Library, VSCO 2 Community Edition and " +
            "Virtuosity Drums (Versilian Studios), Karoryfer Samples (basses, guitars, Big Rusty Drums) and the FreePats Spanish guitar. All of these are in the public domain (CC0).", lines = 9)
        Prose("The Electric Piano is based on samples from jRhodes3d by Jeffrey Learman, https://github.com/sfzinstruments/jlearman.jRhodes3d, " +
            "licensed CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/), changed as above. Music you make with it needs no credit.", lines = 7)
    }
}
