package com.loopdraft.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import kotlin.math.abs
import kotlin.math.roundToInt
import kotlin.math.sin

// ---------------------------------------------------------------------------------------------------------------
// The three LFOs, together in one place: slow waves that each move one control of your choice, all the time, on top
// of wherever that control stands. Tap an LFO, tap CHOOSE, then touch the control it should move.
// ---------------------------------------------------------------------------------------------------------------

val LFO_SHAPES = listOf("SINE", "TRIANGLE", "RAMP", "SQUARE", "RANDOM")

/** One round of the wave, u: 0 .. 1. The same five shapes as the engine's. */
private fun lfoShape(shape: Int, u: Float): Float = when (shape) {
    1 -> 1f - 4f * abs(u - 0.5f)
    2 -> 2f * u - 1f
    3 -> if (u < 0.5f) 1f else -1f
    4 -> floatArrayOf(0.3f, -0.7f, 0.9f, -0.2f, 0.6f, -0.9f)[(u * 6f).toInt().coerceIn(0, 5)]
    else -> sin(6.2831855f * u)
}

/** How long one round takes, in words. */
private fun lfoRateText(rate: Float, sync: Boolean): String {
    val len = Native.lfoLength(rate, sync)
    if (!sync) return if (len >= 1f) "${(len * 10).roundToInt() / 10f} s" else "${(10f / len).roundToInt() / 10f} Hz"
    return when {
        len >= 31f -> "8 bars"
        len >= 15f -> "4 bars"
        len >= 7f -> "2 bars"
        len >= 3.5f -> "1 bar"
        len >= 1.5f -> "half a bar"
        len >= 0.75f -> "1 beat"
        len >= 0.4f -> "1/8 note"
        else -> "1/16 note"
    }
}

@Composable
private fun LfoTile(s: AppState, i: Int, values: MutableState<FloatArray>, modifier: Modifier) {
    val skin = LocalSkin.current
    val l = remember(s.rev, i) { Native.lfo(i) }
    val pid = l[0].roundToInt()
    val sh = l[2].roundToInt()
    val on = s.selLfo == i
    val shape = RoundedCornerShape(skin.buttonRadius)
    Column(
        modifier.clip(shape).background(skin.recess)
            .border(if (on) 2.dp else 1.dp, if (on) skin.secondary else skin.line, shape)
            .clickable { s.selLfo = i; s.lfoMsg = "" }
            .padding(7.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        SilkLabel("LFO ${i + 1}", color = if (on) skin.secondary else skin.silk, size = 12)
        Canvas(Modifier.fillMaxWidth().height(36.dp)) {
            val n = 48
            val mid = size.height / 2f
            val amp = size.height * 0.42f
            val w = size.width - 12.dp.toPx()
            val path = Path()
            for (k in 0..n) {
                val u = k.toFloat() / n
                val px = u * w
                val py = mid - lfoShape(sh, u) * amp
                if (k == 0) path.moveTo(px, py) else path.lineTo(px, py)
            }
            drawPath(path, color = (if (pid >= 0) skin.secondary else skin.muted).copy(alpha = if (pid >= 0) 0.9f else 0.5f), style = Stroke(width = 1.6.dp.toPx()))
            if (pid >= 0) {                                   // where the wave is right now
                val v = values.value.getOrElse(i) { 0f }.coerceIn(-1f, 1f)
                drawCircle(skin.silk, 4.dp.toPx(), Offset(size.width - 5.dp.toPx(), mid - v * amp))
            }
        }
        SilkLabel(if (pid < 0) "moves nothing" else laneName(pid, l[1].roundToInt()), color = skin.muted, size = 8)
    }
}

@Composable
fun LfoPanel(s: AppState) {
    val skin = LocalSkin.current
    val values = remember { mutableStateOf(FloatArray(3)) }
    LaunchedEffect(Unit) {
        while (true) withFrameNanos { values.value = FloatArray(3) { Native.lfoValue(it) } }
    }
    ModulePanel("Three LFOs", accent = skin.secondary) {
        SilkLabel("Slow waves that each move one control for you, all the time.", color = skin.muted, size = 9, bold = false)
        Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            for (i in 0 until 3) LfoTile(s, i, values, Modifier.weight(1f))
        }
        val i = s.selLfo.coerceIn(0, 2)
        val l = remember(s.rev, i) { Native.lfo(i) }
        val pid = l[0].roundToInt()
        val idx = l[1].roundToInt()
        val sh = l[2].roundToInt().coerceIn(0, LFO_SHAPES.size - 1)
        val sync = l[3] > 0.5f
        val rate = l[4]
        val depth = l[5]
        SilkLabel(if (pid < 0) "LFO ${i + 1} moves nothing yet" else "LFO ${i + 1} moves  ${controlName(pid, idx)}", color = skin.silk, size = 12)
        Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            HwButton(if (pid < 0) "CHOOSE WHAT IT MOVES" else "CHOOSE ANOTHER CONTROL", Modifier.weight(1f), on = s.pickLfo == i, ledColor = skin.secondary, height = 42.dp, pad = 2.dp) {
                s.pickAuto = false; s.lfoMsg = ""
                s.pickLfo = i
                s.tab = if (s.track == 0) TAB_PEDALS else TAB_SOUND
            }
            HwButton("LET GO", enabled = pid >= 0, ledColor = skin.danger, height = 42.dp, pad = 10.dp) {
                Native.setLfo(i, -1, 0, sh, sync, rate, depth, true)
                s.lfoMsg = ""; s.rev++
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            LFO_SHAPES.forEachIndexed { k, name ->
                HwButton(name, Modifier.weight(if (k == 1 || k == 4) 1.3f else 1f), on = sh == k, ledColor = skin.secondary, height = 36.dp, pad = 1.dp) {
                    Native.setLfo(i, pid, idx, k, sync, rate, depth, true); s.rev++
                }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Knob("Speed: one round", rate, 0f, 1f, Modifier.weight(1f), fmt = { lfoRateText(it, sync) },
                onStart = { Native.setLfo(i, pid, idx, sh, sync, rate, depth, true) },
                onChange = { Native.setLfo(i, pid, idx, sh, sync, it, depth, false) },
                onEnd = { s.rev++ })
            Knob("Depth", depth, 0f, 1f, Modifier.weight(1f), fmt = { pct(it) },
                onStart = { Native.setLfo(i, pid, idx, sh, sync, rate, depth, true) },
                onChange = { Native.setLfo(i, pid, idx, sh, sync, rate, it, false) },
                onEnd = { s.rev++ })
        }
        HwButton(if (sync) "IN TIME WITH THE TEMPO: ON" else "IN TIME WITH THE TEMPO: OFF (free speed)", Modifier.fillMaxWidth(), on = sync, ledColor = skin.secondary, height = 36.dp) {
            Native.setLfo(i, pid, idx, sh, !sync, rate, depth, true); s.rev++
        }
        if (s.lfoMsg.isNotEmpty()) SilkLabel(s.lfoMsg, color = skin.tertiary, size = 10, bold = false)
        Prose("CHOOSE takes you to the track's controls: touch the one this LFO should move. Controls an LFO can move get a blue frame; at full depth the control swings over its whole range.", size = 10, lines = 3)
    }
}
