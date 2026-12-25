package com.loopdraft.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableFloatState
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.unit.dp
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.floor
import kotlin.math.log10
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.sqrt

// ---------------------------------------------------------------------------------------------------------------
// The SOUND screen of a synth track. Every engine is a synth of its own, with its own front panel: its name and
// colours, analog (wooden cheeks, a glowing scope) or digital (a flat box, an LCD), and only the controls it has.
// The seven computed synths, their colours and the displays' curves are the ones of Loop Master (plugin/src/SoundPanel.inc);
// the eighth, Studio, plays recordings of real instruments (RealSounds.kt).
// ---------------------------------------------------------------------------------------------------------------

class SynthFace(
    val code: String, val name: String, val about: String,
    val top: Color, val bottom: Color, val cap: Color, val lightInk: Boolean, val trace: Color,
    val digital: Boolean, val year: String, val own: String, val display: String
)

val SYNTH_FACES: List<SynthFace> = listOf(
    SynthFace("LM-A", "Analog", "Two oscillators into a filter. Basses, leads, pads: the all-rounder.",
        Color(0xFF2D2A26), Color(0xFF191715), Color(0xFFE8792B), true, Color(0xFFFF9A4A), false, "1972", "OSCILLATORS", "THE TWO OSCILLATORS, ADDED"),
    SynthFace("LM-F", "FM Two", "Two sine operators, one bending the other. Bells, electric pianos, metallic basses.",
        Color(0xFF1F5A4C), Color(0xFF11362D), Color(0xFFD9F2E6), true, Color(0xFF6DFFCF), true, "1983", "OPERATORS", "ONE OPERATOR BENDS THE OTHER - FAINT: A NOTE'S START"),
    SynthFace("LM-S", "String", "A plucked string. Guitars, harps, kalimbas, slap basses.",
        Color(0xFF7A5230), Color(0xFF4D321B), Color(0xFFF1EAD8), true, Color(0xFFFFD9A0), false, "1978", "STRING", "THE STRING"),
    SynthFace("LM-V", "Vector", "Four sound sources in the corners; X and Y blend between them. Moving, morphing sounds.",
        Color(0xFF24406E), Color(0xFF142645), Color(0xFFFFCA28), true, Color(0xFFFFD84A), true, "1986", "SOURCES", "THE BLEND OF THE FOUR CORNERS"),
    SynthFace("LM-U", "Unison", "Seven detuned saws and a sub. Supersaw leads, hoovers, reese basses, big pads.",
        Color(0xFF6B2A5E), Color(0xFF401638), Color(0xFFF7D6EF), true, Color(0xFFFF8FE6), true, "1996", "STACK", "SEVEN VOICES DRIFTING"),
    SynthFace("LM-D", "Drawbar", "An organ built from harmonics, with a percussive click. House organs, stabs, soft pads.",
        Color(0xFFE6DCC3), Color(0xFFBDB08F), Color(0xFF5A2D1A), false, Color(0xFFFFB35C), false, "1955", "DRAWBARS", "THE DRAWBARS"),
    SynthFace("LM-P", "Phase", "A sine wave bent out of shape, more at the start of each note. Digital basses, brass, resonant sweeps.",
        Color(0xFFC3C9D1), Color(0xFF8D95A0), Color(0xFF1E4FA3), false, Color(0xFF5CC8FF), true, "1984", "PHASE", "A SINE, BENT - FAINT: A NOTE'S START"),
    SynthFace("LM-R", "Studio", "Real instruments, recorded note by note: pianos, guitars, basses, strings, brass, winds, mallets.",
        Color(0xFFF3EDE0), Color(0xFFD2C7B2), Color(0xFF8C1D18), false, Color(0xFFFFC069), false, "TODAY", "PLAYING", "")
)

/** How the shelf shows them: the real instruments first. The numbers are the engine's synth modes. */
private val SHELF_ORDER = listOf(STUDIO_MODE, 0, 1, 2, 3, 4, 5, 6)

// ---- the controls as they stand this very frame, so the displays follow a finger ----

private val LIVE_IDS = intArrayOf(
    P.SYN_WAVE1, P.SYN_WAVE2, P.SYN_DETUNE, P.SYN_CUTOFF, P.SYN_RES, P.SYN_ATTACK, P.SYN_DECAY, P.SYN_SUSTAIN, P.SYN_RELEASE,
    P.SYN_LFO_RATE, P.SYN_LFO_DEPTH, P.SYN_LFO_TARGET, P.SYN_FM_RATIO, P.SYN_FM_INDEX, P.SYN_FM_DECAY, P.SYN_FM_FB,
    P.SYN_WARMTH, P.SYN_FOLD, P.SYN_PLUCK_BRIGHT, P.SYN_VEC_X, P.SYN_VEC_Y
)

private class SynthLive(val v: FloatArray) {
    val wave1: Int get() = v[0].roundToInt()
    val wave2: Int get() = v[1].roundToInt()
    val detune: Float get() = v[2]
    val cutoff: Float get() = v[3]
    val res: Float get() = v[4]
    val attack: Float get() = v[5]
    val decay: Float get() = v[6]
    val sustain: Float get() = v[7]
    val release: Float get() = v[8]
    val lfoRate: Float get() = v[9]
    val lfoDepth: Float get() = v[10]
    val lfoTarget: Int get() = v[11].roundToInt()
    val fmRatio: Float get() = v[12]
    val fmIndex: Float get() = v[13]
    val fmDecay: Float get() = v[14]
    val fmFb: Float get() = v[15]
    val warmth: Float get() = v[16]
    val fold: Float get() = v[17]
    val bright: Float get() = v[18]
    val vecX: Float get() = v[19]
    val vecY: Float get() = v[20]
}

private fun readSynth(synth: Int) = SynthLive(FloatArray(LIVE_IDS.size) { Native.getParam(LIVE_IDS[it], synth) })

// ---- what the displays draw ----

private const val TWO_PI = 6.2831855f
private const val PI_F = 3.1415927f
private val HARM = floatArrayOf(1f, 2f, 3f, 4f, 6f, 8f)
private val UNISON_AT = floatArrayOf(-1f, -0.62f, -0.27f, 0.31f, 0.66f, 1f)

private fun frac(t: Float) = t - floor(t)

/** One of the four plain waves (0 saw, 1 square, 2 triangle, 3 sine), t in cycles. */
private fun shape(w: Int, t0: Float): Float {
    val t = frac(t0)
    return when (w) {
        0 -> 2f * t - 1f
        1 -> if (t < 0.5f) 1f else -1f
        2 -> 4f * abs(t - 0.5f) - 1f
        else -> sin(TWO_PI * t)
    }
}

/** The level of an organ drawbar: 0 the sub, 1 .. 6 the harmonics. The same sums as the engine's. */
private fun drawbar(sp: SynthLive, k: Int): Float {
    if (k == 0) return 0.5f * (1f - 0.6f * sp.vecX)
    val h = k - 1
    return HARM[h].pow(-(2.6f - 2.4f * sp.vecX)) * (if (h == 1 || h == 3 || h == 4 || h == 5) 1f - 0.95f * sp.vecY else 1f)
}

/**
 * One sample of the synth's wave, t in cycles. pulse: how bright a note is at this moment, 1 at its start, fading as the
 * synth's "fade" control says; this is what makes the FM and Phase pictures breathe.
 */
private fun waveAt(face: Int, t: Float, sp: SynthLive, clock: Float, pulse: Float): Float {
    val det = sp.detune / 1200f
    var x: Float
    when (face) {
        1 -> x = sin(TWO_PI * t + sp.fmIndex * pulse * sin(TWO_PI * t * sp.fmRatio))
        3 -> {
            val a = shape(sp.wave1, t)
            val b = shape(sp.wave2, t * (1f + det) + clock * det * 30f)
            val c = sin(TWO_PI * t + sp.fmIndex * pulse * sin(TWO_PI * t * sp.fmRatio))
            val d = shape(1, t * 0.5f)
            x = 0.8f * ((1f - sp.vecX) * ((1f - sp.vecY) * a + sp.vecY * c) + sp.vecX * ((1f - sp.vecY) * b + sp.vecY * d))
        }
        4 -> {
            val spread = (abs(sp.detune) * 1.2f + 4f) / 1200f
            val w = if (sp.wave1 == 1) 1 else 0
            var side = 0f
            for (k in 0 until 6) side += shape(w, t * (1f + spread * UNISON_AT[k]) + clock * spread * UNISON_AT[k] * 60f + 0.13f * k)
            x = shape(w, t) * (0.75f - 0.35f * sp.vecX) + side * sp.vecX * 0.26f + sin(TWO_PI * t * 0.5f) * sp.vecY * 0.7f
        }
        5 -> {
            var sum = sin(TWO_PI * t * 0.5f) * drawbar(sp, 0)
            var norm = drawbar(sp, 0)
            for (k in 0 until 6) { sum += sin(TWO_PI * t * HARM[k]) * drawbar(sp, k + 1); norm += drawbar(sp, k + 1) }
            x = sum / max(0.2f, norm) * 1.6f
        }
        6 -> {
            val d = (sp.fmIndex / 8f).coerceIn(0f, 1f) * (sp.fmFb + (1f - sp.fmFb) * pulse)
            val u = frac(t)
            x = when (sp.wave1) {
                0 -> { val knee = 0.5f - 0.49f * d; -cos(TWO_PI * (if (u < knee) 0.5f * u / knee else 0.5f + 0.5f * (u - knee) / (1f - knee))) }
                1 -> { val half = if (u < 0.5f) 0f else 0.5f; -cos(TWO_PI * (half + 0.5f * min(1f, (u - half) * 2f / (1f - 0.97f * d)))) }
                2 -> sin(TWO_PI * u * (1f + d * (1f + sp.fmRatio * 2f) * 7f)) * (1f - u) * 1.3f
                else -> -cos(TWO_PI * min(1f, u / (1f - 0.95f * d)))
            }
        }
        else -> x = 0.5f * (shape(sp.wave1, t) + shape(sp.wave2, t * (1f + det) + clock * det * 30f))
    }
    if (sp.fold > 0.01f) x = sin(TWO_PI * x * (1f + 5f * sp.fold) * 0.25f)
    return x.coerceIn(-1f, 1f)
}

/** A bright line with a soft one behind it on a tube; a plain dark line on an LCD. */
private fun DrawScope.glow(path: Path, trace: Color, lcd: Boolean) {
    if (!lcd) drawPath(path, color = trace.copy(alpha = 0.22f), style = Stroke(width = 6.dp.toPx(), cap = StrokeCap.Round))
    drawPath(path, color = trace, style = Stroke(width = 2.dp.toPx(), cap = StrokeCap.Round))
}

private fun inkOf(face: SynthFace): Color = if (face.lightInk) Color(0xFFF4EFE2) else Color(0xFF1B1C20)
/** What is switched on. A light panel takes the colour of its display: cream would not stand out there. */
private fun litOf(face: SynthFace): Color = if (!face.lightInk) face.trace else if (face.cap.luminance() < 0.35f) Color(0xFFEFE9D8) else face.cap

/** A display in the synth's own style. `draw` gets the colour to draw with. */
@Composable
private fun FaceDisplay(face: SynthFace, title: String, modifier: Modifier, draw: DrawScope.(Color) -> Unit) {
    val lcd = face.digital
    val back = if (lcd) Color(red = 0.55f + 0.2f * face.trace.red, green = 0.6f + 0.2f * face.trace.green, blue = 0.52f + 0.2f * face.trace.blue, alpha = 1f) else Color(0xFF0B0D0E)
    val trace = if (lcd) Color(0xFF0E150D) else face.trace
    val shape = RoundedCornerShape(if (lcd) 2.dp else 9.dp)
    Box(modifier.clip(shape).background(back).border(if (lcd) 1.5.dp else 2.5.dp, if (lcd) Color(0x99000000) else Color(0xFF4A4640), shape)) {
        Canvas(Modifier.fillMaxSize().padding(start = 9.dp, end = 9.dp, top = 20.dp, bottom = 8.dp)) {
            if (lcd) {                                        // the rows of an LCD
                var y = 0f
                while (y < size.height) { drawLine(Color(0x10000000), Offset(0f, y), Offset(size.width, y), 1f); y += 3.dp.toPx() }
            }
            drawLine(if (lcd) Color(0x30000000) else Color(0x24FFFFFF), Offset(0f, size.height / 2f), Offset(size.width, size.height / 2f), 1f)
            draw(trace)
        }
        SilkLabel(title, color = trace.copy(alpha = 0.6f), size = 8, mono = true, modifier = Modifier.align(Alignment.TopStart).padding(start = 8.dp))
    }
}

/** The synth's own display: its wave as the controls stand (a swinging string on String, the drawbars on Drawbar). */
@Composable
private fun WaveDisplay(face: SynthFace, mode: Int, live: MutableState<SynthLive>, clock: MutableFloatState, modifier: Modifier) {
    val lcd = face.digital
    FaceDisplay(face, face.display, modifier) { trace ->
        val sp = live.value
        val ck = clock.floatValue
        val mid = size.height / 2f
        val amp = size.height * 0.45f
        var left = 0f
        if (mode == 5) {                                      // seven bars, pulled out as far as they sound
            val bw = min(16.dp.toPx(), size.width * 0.32f / 7f)
            val gap = 4.dp.toPx()
            val cap = 10.dp.toPx()
            for (k in 0 until 7) {
                val lv = (drawbar(sp, k) * (if (k == 0) 1.6f else 1f)).coerceIn(0f, 1f)
                val x0 = k * (bw + gap)
                drawRect(trace.copy(alpha = 0.5f), Offset(x0 + bw / 2f - 1f, 0f), Size(2f, (size.height - cap) * lv))
                val col = if (k == 0 || k == 1) Color(0xFF8A4A2A) else if (k == 2 || k == 4 || k == 5 || k == 6) Color(0xFFF1EAD8) else Color(0xFF1D1B18)
                drawRoundRect(col, Offset(x0, (size.height - cap) * lv), Size(bw, cap), CornerRadius(3f, 3f))
            }
            left = 7f * (bw + gap) + 8.dp.toPx()
        }
        val w = size.width - left
        val n = 150
        val path = Path()
        if (mode == 2) {                                      // String: it swings between its two ends and dies away
            val ring = max(0.1f, sp.decay * 1.5f)
            val age = ck % (ring + 0.7f)
            val fade = exp(-3f * age / ring)
            val harmonics = 1 + (sp.bright * 7f).toInt()
            for (i in 0..n) {
                val u = i.toFloat() / n
                var y = 0f
                for (hm in 1..harmonics) y += sin(PI_F * hm * u) * cos(TWO_PI * hm * ck * 2.2f) / hm * exp(-(hm - 1) * age * 2f)
                val px = left + w * u
                val py = mid - y * fade * amp
                if (i == 0) path.moveTo(px, py) else path.lineTo(px, py)
            }
            drawCircle(trace, 4.dp.toPx(), Offset(left, mid))
            drawCircle(trace, 4.dp.toPx(), Offset(left + w, mid))
        } else {
            val cycles = if (mode == 4) 4f else 2f
            if (mode == 6) {                                  // Phase: the plain sine it started as, faint, behind it
                val plain = Path()
                for (i in 0..n) {
                    val u = i.toFloat() / n
                    val py = mid + cos(TWO_PI * cycles * u) * amp
                    if (i == 0) plain.moveTo(left + w * u, py) else plain.lineTo(left + w * u, py)
                }
                drawPath(plain, color = trace.copy(alpha = 0.25f), style = Stroke(width = 1.2.dp.toPx()))
            }
            if (mode == 1 || mode == 6 || mode == 3) {        // faint: the wave at the very start of a note, before the bend fades
                val start = Path()
                for (i in 0..n) {
                    val u = i.toFloat() / n
                    val py = mid - waveAt(mode, cycles * u, sp, ck, 1f) * amp
                    if (i == 0) start.moveTo(left + w * u, py) else start.lineTo(left + w * u, py)
                }
                drawPath(start, color = trace.copy(alpha = 0.3f), style = Stroke(width = 1.2.dp.toPx()))
            }
            val pulse = exp(-(ck % 1.8f) / max(0.02f, sp.fmDecay))
            for (i in 0..n) {
                val u = i.toFloat() / n
                val py = mid - waveAt(mode, cycles * u, sp, ck, pulse) * amp
                if (i == 0) path.moveTo(left + w * u, py) else path.lineTo(left + w * u, py)
            }
        }
        glow(path, trace, lcd)
    }
}

/** The filter: what is let through, from low notes on the left to high on the right. It wobbles if the LFO moves it. */
@Composable
private fun FilterDisplay(face: SynthFace, live: MutableState<SynthLive>, clock: MutableFloatState, modifier: Modifier, tilt: Boolean = false) {
    val lcd = face.digital
    FaceDisplay(face, "FILTER: LOW NOTES LEFT, HIGH NOTES RIGHT", modifier) { trace ->
        val sp = live.value
        var fc = if (tilt) sp.cutoff else sp.cutoff * 2f.pow((0.5f - sp.warmth) * 1.1f)      // on real instruments warmth is a tone control of its own
        if (sp.lfoTarget == 1 && sp.lfoDepth > 0f) fc *= 2f.pow(sin(TWO_PI * clock.floatValue * sp.lfoRate) * sp.lfoDepth * 1.5f)
        fc = fc.coerceIn(40f, 16000f)
        val q = max(0.5f, sp.res)
        val curve = Path()
        val fill = Path()
        val n = 140
        for (i in 0..n) {
            val hz = 30f * (16000f / 30f).pow(i.toFloat() / n)
            val r = hz / fc
            val mag = 1f / sqrt((1f - r * r) * (1f - r * r) + (r / q) * (r / q))
            val db = (20f * log10(max(1e-4f, mag))).coerceIn(-30f, 24f)
            val px = size.width * i / n
            val py = size.height * (1f - (db + 30f) / 54f)
            if (i == 0) { curve.moveTo(px, py); fill.moveTo(px, size.height); fill.lineTo(px, py) } else { curve.lineTo(px, py); fill.lineTo(px, py) }
        }
        fill.lineTo(size.width, size.height)
        fill.close()
        drawPath(fill, color = trace.copy(alpha = 0.16f))
        glow(curve, trace, lcd)
    }
}

/** The envelope: one note from its start to after its end, with a dot running along it. */
@Composable
private fun EnvelopeDisplay(face: SynthFace, mode: Int, live: MutableState<SynthLive>, clock: MutableFloatState, modifier: Modifier) {
    val lcd = face.digital
    FaceDisplay(face, if (mode == 2) "HOW LONG IT RINGS" else if (mode == STUDIO_MODE) "ENVELOPE, ON TOP OF THE RECORDING" else "ENVELOPE: ATTACK, DECAY, SUSTAIN, RELEASE", modifier) { trace ->
        val sp = live.value
        val cycle = (clock.floatValue % 2.4f) / 2.4f
        val env = Path()
        var dotX = -1f
        var dotY = 0f
        if (mode == 2) {
            val ring = max(0.1f, sp.decay)
            for (i in 0..60) {
                val u = i / 60f
                val y = exp(-u * 4.5f / (ring / 1.5f).coerceIn(0.15f, 1f))
                val px = size.width * u
                val py = size.height - y * size.height
                if (i == 0) env.moveTo(px, py) else env.lineTo(px, py)
                if (abs(u - cycle) < 0.009f) { dotX = px; dotY = py }
            }
        } else {
            val a = sqrt(sp.attack.coerceIn(0.001f, 3f))      // square roots, so short times still show
            val d = sqrt(sp.decay.coerceIn(0.001f, 3f))
            val hold = 0.6f
            val r = sqrt(sp.release.coerceIn(0.001f, 3f))
            val total = a + d + hold + r
            val xs = floatArrayOf(0f, a / total, (a + d) / total, (a + d + hold) / total, 1f)
            val ys = floatArrayOf(0f, 1f, sp.sustain, sp.sustain, 0f)
            for (i in 0 until 5) {
                val px = size.width * xs[i]
                val py = size.height - ys[i] * size.height
                if (i == 0) env.moveTo(px, py) else env.lineTo(px, py)
            }
            for (i in 0 until 4) {
                if (cycle >= xs[i] && cycle <= xs[i + 1]) {
                    val t = (cycle - xs[i]) / max(1e-4f, xs[i + 1] - xs[i])
                    dotX = size.width * cycle
                    dotY = size.height - (ys[i] + (ys[i + 1] - ys[i]) * t) * size.height
                }
            }
        }
        glow(env, trace, lcd)
        if (dotX >= 0f) drawCircle(if (lcd) Color.Black else Color.White, 4.dp.toPx(), Offset(dotX, dotY))
    }
}

// ---- the controls ----

private class K(val label: String, val id: Int, val lo: Float, val hi: Float, val log: Boolean, val fmt: (Float) -> String)

private val fmtPct: (Float) -> String = { pct(it) }
private val fmtOne: (Float) -> String = { "${(it * 10).roundToInt() / 10f}" }
private val fmtHz: (Float) -> String = { "${it.roundToInt()} Hz" }
private val fmtCents: (Float) -> String = { signed(it, " c") }
private val fmtTime: (Float) -> String = { if (it < 1f) "${(it * 1000).roundToInt()} ms" else secs(it) }

private val K_CUTOFF = K("Cutoff", P.SYN_CUTOFF, 60f, 12000f, true, fmtHz)
private val K_RESO = K("Resonance", P.SYN_RES, 0.5f, 15f, false, fmtOne)
private val K_RATIO = K("Ratio", P.SYN_FM_RATIO, 0.5f, 8f, false, fmtOne)
private val K_AMOUNT = K("Amount", P.SYN_FM_INDEX, 0f, 8f, false, fmtOne)
private val K_FADE = K("Fade", P.SYN_FM_DECAY, 0.01f, 2f, true, fmtTime)
private val K_FEEDBACK = K("Feedback", P.SYN_FM_FB, 0f, 1f, false, fmtPct)
private val K_DETUNE = K("Detune", P.SYN_DETUNE, -50f, 50f, false, fmtCents)

/** The controls only this synth has (under its display). */
private fun ownKnobs(mode: Int): List<K> = when (mode) {
    1 -> listOf(K_RATIO, K_AMOUNT, K_FADE, K_FEEDBACK)
    2 -> listOf(K("Bright", P.SYN_PLUCK_BRIGHT, 0f, 1f, false, fmtPct), K("Ring", P.SYN_DECAY, 0.03f, 3f, true, fmtTime))
    3 -> listOf(K_DETUNE, K_RATIO, K_AMOUNT)
    4 -> listOf(K("Spread", P.SYN_DETUNE, -50f, 50f, false, fmtCents), K("Stack", P.SYN_VEC_X, 0f, 1f, false, fmtPct), K("Sub", P.SYN_VEC_Y, 0f, 1f, false, fmtPct))
    5 -> listOf(K("Tone", P.SYN_VEC_X, 0f, 1f, false, fmtPct), K("Hollow", P.SYN_VEC_Y, 0f, 1f, false, fmtPct),
        K("Click", P.SYN_FM_INDEX, 0f, 8f, false, fmtOne), K("Click length", P.SYN_FM_DECAY, 0.01f, 2f, true, fmtTime))
    6 -> listOf(K("Bend", P.SYN_FM_INDEX, 0f, 8f, false, fmtOne), K("Fade", P.SYN_FM_DECAY, 0.01f, 2f, true, fmtTime),
        K("Stay", P.SYN_FM_FB, 0f, 1f, false, fmtPct), K("Sweep", P.SYN_FM_RATIO, 0.5f, 8f, false, fmtOne), K_DETUNE)
    STUDIO_MODE -> listOf(K("Touch", P.SYN_VEC_X, 0f, 1f, false) { if (it < 0.34f) "SOFT ${pct(it)}" else if (it > 0.69f) "HARD ${pct(it)}" else pct(it) },
        K("Width", P.SYN_VEC_Y, 0f, 1f, false) { if (it < 0.02f) "MONO" else if (abs(it - 0.5f) < 0.015f) "AS IT IS" else pct(it) },
        K("Tone", P.SYN_WARMTH, 0f, 1f, false) { if (it < 0.485f) "BRIGHT ${((0.5f - it) * 200).roundToInt()}" else if (it > 0.515f) "WARM ${((it - 0.5f) * 200).roundToInt()}" else "AS IT IS" },
        K("Human", P.SYN_MOTION, 0f, 1f, false, fmtPct))
    else -> listOf(K_DETUNE)
}

private fun envelopeKnobs(mode: Int): List<K> =
    if (mode == 2) listOf(K("Release", P.SYN_RELEASE, 0.01f, 3f, true, fmtTime))
    else listOf(K("Attack", P.SYN_ATTACK, 0.001f, 1f, true, fmtTime), K("Decay", P.SYN_DECAY, 0.02f, 3f, true, fmtTime),
        K("Sustain", P.SYN_SUSTAIN, 0f, 1f, false, fmtPct), K("Release", P.SYN_RELEASE, 0.01f, 3f, true, fmtTime))

/** Controls two in a row; a last single one gets the whole width. */
@Composable
private fun KnobRows(s: AppState, synth: Int, face: SynthFace, knobs: List<K>) {
    for (pair in knobs.chunked(2)) {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for (k in pair) RotaryKnob(s, k.label, k.id, synth, k.lo, k.hi, Modifier.weight(1f), capColor = face.cap, log = k.log, fmt = k.fmt)
        }
    }
}

/** A switch with a few positions, in the panel's own lettering. */
@Composable
private fun FaceChoice(s: AppState, face: SynthFace, label: String, id: Int, index: Int, options: List<String>, offset: Int = 0) {
    val cur = remember(s.rev, id, index) { Native.getParam(id, index).roundToInt() }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        SilkLabel(label.uppercase(), color = inkOf(face).copy(alpha = 0.8f), size = 9, modifier = Modifier.width(52.dp))
        options.forEachIndexed { i, name ->
            HwButton(name, Modifier.weight(1f), on = cur == i + offset, ledColor = litOf(face), height = 36.dp, pad = 1.dp) {
                Native.beginEdit(); Native.setParam(id, index, (i + offset).toFloat()); s.rev++
            }
        }
    }
}

@Composable
private fun FaceHeading(face: SynthFace, text: String) {
    val ink = inkOf(face)
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        SilkLabel(text, color = ink.copy(alpha = 0.85f), size = 10)
        Box(Modifier.weight(1f).height(1.dp).background(ink.copy(alpha = 0.25f)))
    }
}

/** The synth's box: its colours from top to bottom, wooden cheeks on an analog one, grooves on a digital one. */
@Composable
private fun FaceCard(face: SynthFace, content: @Composable ColumnScope.() -> Unit) {
    val shape = RoundedCornerShape(if (face.digital) 4.dp else 12.dp)
    Column(
        Modifier.fillMaxWidth().clip(shape)
            .background(Brush.verticalGradient(listOf(face.top, face.bottom)))
            .drawBehind {
                if (face.digital) {
                    var y = 5.dp.toPx()
                    for (i in 0 until 3) { drawLine(Color(0x33000000), Offset(0f, y), Offset(size.width, y), 1.5f); y += 3.dp.toPx() }
                } else {
                    val cheek = 8.dp.toPx()
                    val wood = Brush.horizontalGradient(listOf(Color(0xFF6B4226), Color(0xFF3A2111)), startX = 0f, endX = cheek)
                    drawRect(wood, Offset(0f, 0f), Size(cheek, size.height))
                    drawRect(Brush.horizontalGradient(listOf(Color(0xFF3A2111), Color(0xFF6B4226)), startX = size.width - cheek, endX = size.width), Offset(size.width - cheek, 0f), Size(cheek, size.height))
                }
            }
            .border(1.5.dp, Color(0x66000000), shape)
            .padding(horizontal = if (face.digital) 12.dp else 18.dp, vertical = 14.dp),
        verticalArrangement = Arrangement.spacedBy(9.dp),
        content = content
    )
}

/** The shelf: the real instruments and the seven synths. A tap takes another one out and puts it on this track. */
@Composable
private fun SynthShelf(s: AppState, synth: Int, mode: Int) {
    val skin = LocalSkin.current
    Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
        for (i in SHELF_ORDER) {
            val f = SYNTH_FACES[i]
            val shape = RoundedCornerShape(if (f.digital) 3.dp else 9.dp)
            Column(
                Modifier.width(84.dp).height(50.dp).clip(shape)
                    .background(Brush.verticalGradient(listOf(f.top, f.bottom)))
                    .border(if (i == mode) 2.5.dp else 1.dp, if (i == mode) skin.silk else Color(0x66000000), shape)
                    .clickable { if (i != mode) { if (i == STUDIO_MODE) s.takeStudio(synth) else { Native.beginEdit(); Native.setParam(P.SYN_MODE, synth, i.toFloat()); s.rev++ } } }
                    .padding(horizontal = 7.dp),
                verticalArrangement = Arrangement.Center
            ) {
                SilkLabel(f.name.uppercase(), color = inkOf(f), size = 11)
                SilkLabel("${f.code}  ${f.year}", color = inkOf(f).copy(alpha = 0.65f), size = 8, mono = true)
            }
        }
    }
}

@Composable
fun SynthPanel(s: AppState) {
    val skin = LocalSkin.current
    val synth = s.synth.coerceIn(0, 3)
    val mode = remember(s.rev, synth) { Native.getParam(P.SYN_MODE, synth).roundToInt().coerceIn(0, SYNTH_FACES.size - 1) }
    val studio = mode == STUDIO_MODE
    val face = SYNTH_FACES[mode]
    val ink = inkOf(face)
    val waves = listOf("SAW", "SQUARE", "TRI", "SINE")

    // one clock for the three displays; they read it (and the controls) while drawing, so nothing else is redone per frame
    val clock = remember { mutableFloatStateOf(0f) }
    val live = remember(synth) { mutableStateOf(readSynth(synth)) }
    LaunchedEffect(synth) {
        val t0 = withFrameNanos { it }
        while (true) {
            withFrameNanos { now ->
                clock.floatValue = (now - t0) / 1e9f
                live.value = readSynth(synth)
            }
        }
    }

    val head: @Composable ColumnScope.() -> Unit = {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            SilkLabel(face.name.uppercase(), color = ink, size = 20)
            SilkLabel("${face.code}  •  ${if (studio) "RECORDED" else if (face.digital) "DIGITAL" else "ANALOG"}  •  ${face.year}  •  ON ${TRACK_NAMES[synth + 1].uppercase()}", color = ink.copy(alpha = 0.7f), size = 8, mono = true, modifier = Modifier.weight(1f))
        }
        Prose(face.about, color = ink.copy(alpha = 0.85f), size = 11, lines = 2)
    }
    val tone: @Composable ColumnScope.() -> Unit = {
        if (studio) RealInstruments(s, synth, litOf(face), ink.copy(alpha = 0.75f))
        else WaveDisplay(face, mode, live, clock, Modifier.fillMaxWidth().height(if (mode == 3) 78.dp else 104.dp))
        FaceHeading(face, face.own)
        when (mode) {
            0 -> { FaceChoice(s, face, "Osc 1", P.SYN_WAVE1, synth, waves); FaceChoice(s, face, "Osc 2", P.SYN_WAVE2, synth, waves) }
            3 -> {
                VectorPad(s, synth, listOf("OSC 1", "OSC 2", "FM", "SUB"))
                FaceChoice(s, face, "Osc 1", P.SYN_WAVE1, synth, waves); FaceChoice(s, face, "Osc 2", P.SYN_WAVE2, synth, waves)
            }
            4 -> FaceChoice(s, face, "Voices", P.SYN_WAVE1, synth, listOf("SAWS", "SQUARES"))
            6 -> FaceChoice(s, face, "Shape", P.SYN_WAVE1, synth, listOf("SAW", "SQUARE", "RESO", "PULSE"))
            else -> {}
        }
        KnobRows(s, synth, face, ownKnobs(mode))
    }
    val shapePage: @Composable ColumnScope.() -> Unit = {
        FilterDisplay(face, live, clock, Modifier.fillMaxWidth().height(82.dp), tilt = studio)
        KnobRows(s, synth, face, listOf(K_CUTOFF, K_RESO))
        EnvelopeDisplay(face, mode, live, clock, Modifier.fillMaxWidth().height(82.dp))
        KnobRows(s, synth, face, envelopeKnobs(mode))
    }
    val move: @Composable ColumnScope.() -> Unit = {
        FaceHeading(face, if (studio) "VIBRATO, TREMOLO, WAH: A WOBBLE OF YOUR OWN" else "LFO: A SLOW WOBBLE OF THIS SYNTH")
        FaceChoice(s, face, "Moves", P.SYN_LFO_TARGET, synth, listOf("OFF", "FILTER", "PITCH", "LEVEL"))
        KnobRows(s, synth, face, listOf(K("Rate", P.SYN_LFO_RATE, 0.05f, 20f, true) { "${(it * 100).roundToInt() / 100f} Hz" }, K("Depth", P.SYN_LFO_DEPTH, 0f, 1f, false, fmtPct)))
        FaceHeading(face, "CHARACTER")
        val slideTime = K("Slide time", P.SYN_SLIDE_TIME, 0.01f, 0.4f, false, fmtTime)
        KnobRows(s, synth, face, if (studio) listOf(slideTime) else listOf(K("Warmth", P.SYN_WARMTH, 0f, 1f, false, fmtPct), K("Motion", P.SYN_MOTION, 0f, 1f, false, fmtPct),
            K("Fold", P.SYN_FOLD, 0f, 1f, false, fmtPct), slideTime))
        FaceHeading(face, "OUT")
        FaceChoice(s, face, "Octave", P.SYN_OCTAVE, synth, listOf("-2", "-1", "0", "+1", "+2"), offset = -2)
        KnobRows(s, synth, face, listOf(K("Level", P.SYN_LEVEL, 0f, 1f, false, fmtPct)))
    }

    if (s.wide) {
        Panes(s, left = {
            SynthShelf(s, synth, mode)
            SoundShelf(s, "instrument")
            FaceCard(face) { head(); tone() }
        }, right = {
            FaceCard(face) { shapePage(); move() }
        })
    } else {
        val page = s.soundPage.coerceIn(0, 2)
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            SynthShelf(s, synth, mode)
            SoundShelf(s, "instrument")
            FaceCard(face) {
                head()
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    listOf("TONE", "FILTER + ENVELOPE", "MOVEMENT").forEachIndexed { i, name ->
                        HwButton(name, Modifier.weight(if (i == 1) 1.7f else 1f), on = page == i, ledColor = litOf(face), height = 38.dp, pad = 1.dp) { s.soundPage = i }
                    }
                }
                when (page) {
                    0 -> tone()
                    1 -> shapePage()
                    else -> move()
                }
            }
            SilkLabel("A double tap on a control puts it back to where a new project has it.", color = skin.muted, size = 9, bold = false)
        }
    }
}
