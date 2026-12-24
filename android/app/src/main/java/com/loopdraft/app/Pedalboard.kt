package com.loopdraft.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.unit.dp
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.floor
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.tanh

// ---------------------------------------------------------------------------------------------------------------
// The pedalboard of one track: six places in a row, and ONE pedal on the table at a time, big enough to work on.
// The pedals themselves (names, colours, what each control is called for each character) are in PedalData.kt, which
// is written from the desktop plugins' catalogue, so the phone and Loop Master show the same 37 pedals.
// ---------------------------------------------------------------------------------------------------------------

/** Which engine control is knob 0..3 (4 = mix) of pedal place 0..5. The same numbering as fxSlotParamId() in the engine. */
fun fxKnobId(slot: Int, knob: Int): Int = when {
    knob == 4 -> 105 + slot
    slot >= 3 -> 93 + (slot - 3) * 4 + knob
    knob < 2 -> 81 + slot * 2 + knob
    else -> 87 + slot * 2 + (knob - 2)
}

/** The other way round: (place, knob) of a control id, or null if it is not a pedal's control. */
fun fxKnobOf(id: Int): Pair<Int, Int>? = when (id) {
    in 81..86 -> Pair((id - 81) / 2, (id - 81) % 2)
    in 87..92 -> Pair((id - 87) / 2, 2 + (id - 87) % 2)
    in 93..104 -> Pair(3 + (id - 93) / 4, (id - 93) % 4)
    in 105..110 -> Pair(id - 105, 4)
    else -> null
}

/** One place of the board as the engine holds it. flags: 1 keep the lows clean, 2 follow the tempo. */
data class PedalState(
    val type: Int, val amount: Float, val rate: Float, val bypass: Boolean,
    val voice: Int, val p3: Float, val p4: Float, val mix: Float, val flags: Int
)

fun pedalOf(f: FloatArray): PedalState =
    if (f.size < 9) PedalState(0, 0.5f, 0.4f, false, 0, 0.5f, 0.5f, 1f, 0)
    else PedalState(f[0].roundToInt(), f[1], f[2], f[3] > 0.5f, f[4].roundToInt(), f[5], f[6], f[7], f[8].roundToInt())

fun readPedal(track: Int, slot: Int): PedalState = pedalOf(Native.fxSlotFull(track, slot))

fun writePedal(track: Int, slot: Int, p: PedalState, undoStep: Boolean) =
    Native.setFxSlotFull(track, slot, p.type, p.amount, p.rate, p.bypass, p.voice, p.p3, p.p4, p.mix, p.flags, undoStep)

// ---- what the pedal's display draws (the same curves as plugin/src/PedalSpecs.inc) ----

private const val TWO_PI = 6.2831855f
private const val PI_F = 3.1415927f

private fun pulses(x: Float, width: Float, wobble: Float): Float {
    var y = 0f
    for (n in 0 until 5) {
        val c = 0.08f + 0.2f * n + wobble * sin(n * 2.1f)
        val d = (x - c) / width
        y += exp(-d * d) * 0.62f.pow(n)
    }
    return y * 1.8f - 0.9f
}

/** The picture of a pedal: what it does to a plain wave. x: 0 .. 1 across the display. */
fun pedalTrace(type: Int, x: Float): Float {
    val t = TWO_PI * x
    return when (type) {
        1 -> tanh(2.5f * sin(t * 3f)) * 0.85f
        2 -> floor(sin(t * 2f) * 3f + 0.5f) / 3f * 0.85f
        3 -> (sin(t * 3f) + 0.6f * sin(t * 3.4f + 0.6f)) * 0.55f
        4 -> sin(t * 3f + 2.2f * sin(t)) * 0.85f
        5 -> {
            val d = (x - 0.62f) / 0.07f
            if (x < 0.62f) 0.1f + 0.75f * exp(-d * d)
            else 0.85f * exp(-d * d) - 0.9f * (1f - exp(-(x - 0.62f) * 9f)) + 0.1f * exp(-(x - 0.62f) * 9f)
        }
        6 -> sin(t * 7f) * min(0.55f, 1.6f * exp(-2.2f * x))
        7 -> (2.5f * sin(t * 3f)).coerceIn(-0.6f, 0.6f) * 1.3f
        8 -> tanh(9f * (sin(t * 3f) + 0.35f)) * 0.8f
        9 -> sin(t * 5f) * (0.2f + 0.7f * x)
        10 -> sin(t * 14f) * (0.5f + 0.4f * sin(t * 2f))
        11 -> sin(t * 5f + 2.5f * sin(t * 1.5f)) * 0.8f
        12 -> 0.85f - 1.7f * abs(sin(PI_F * (1f + 5f * x * x)))
        13 -> sin(t * 9f) * cos(t) * 0.85f
        14 -> { val d = (x - 0.5f - 0.25f * sin(t)) / 0.09f; 1.7f * exp(-d * d) - 0.85f }
        15 -> sin(t * 10f * (1f - 0.5f * x)) * exp(-2.5f * x) * 0.9f
        16 -> sin(t * 6f) * 0.4f + sin(t * 3f) * 0.55f
        17 -> sin(t * 2f) * sin(t * 17f) * 0.85f
        18 -> pulses(x, 0.018f, 0f)
        19 -> pulses(x, 0.035f, 0.015f)
        20 -> sin(t * 23f + 3f * sin(t * 7f)) * exp(-3.5f * x) * 0.9f
        21 -> if (x < 0.55f) sin(t * 9f) * 0.8f else 0f
        22 -> { val u = (x * 3f) % 1f; sin(u * 40f) * (if (u < 0.08f) 1f else 0.45f * exp(-5f * u)) }
        23 -> (sin(t * 2f) * 1.6f + 0.25f * sin(t * 9f)).coerceIn(-0.75f, 0.75f)
        24 -> if ((x * 8f) % 1f < 0.55f && (x * 8f).toInt() % 4 != 3) sin(t * 24f) * 0.8f else 0f
        25 -> if (x < 0.06f) 0.9f else if (x < 0.6f) sin(t * 31f + 2f * sin(t * 9f)) * 0.55f else 0f
        26 -> sin(TWO_PI * (2f * x + 1.2f * (1f - exp(-8f * x)))) * exp(-2.2f * x) * 0.9f
        27 -> {
            var y = 0f
            for (n in 0 until 6) {
                val c = 0.1f + 0.16f * n
                val d = (x - c) / 0.05f
                y += exp(-d * d) * sin(t * (14f + 9f * (n % 3))) * (if (n % 2 == 1) 0.5f else 0.8f)
            }
            y
        }
        28 -> sin(t * 4f + 1.5f * sin(t * 0.7f)) * 0.6f + 0.12f * sin(t * 61f) * sin(t * 3.3f)
        29 -> {
            var y = 0f
            for (n in 0 until 5) {
                val c = 0.08f + 0.2f * n
                val d = (x - c) / (0.02f + 0.012f * n)
                y += exp(-d * d) * 0.7f.pow(n)
            }
            y * 1.7f - 0.85f
        }
        30 -> sin(t * (2f + 9f * x)) * 0.8f
        31 -> sin(t * 12f) * exp(-3f * ((x * 2f) % 1f)) * 0.9f
        32 -> (sin(t * 5f) * (1f - x) + sin(t * 10f) * x) * (0.4f + 0.5f * sin(PI_F * x))
        33 -> tanh(sin(t * 3f) * 4f + 0.3f) * 0.8f
        34 -> 0.75f * sin(t * 2f) + 0.1f * sin(t * 6f)
        35 -> 0.5f * sin(t * 2f) + 0.3f * sin(t * 7f)
        36 -> tanh(sin(t * 3f) * 9f) * 0.75f
        37 -> 0.7f * sin(t * 2f + 6f * x * x)
        else -> 0f
    }
}

/**
 * What the display shows right now: the pedal's picture, bent by where its controls stand and by its character,
 * and moving if the pedal moves. secs: a clock.
 */
fun pedalScope(type: Int, voice: Int, amount: Float, rate: Float, p3: Float, mix: Float, x: Float, secs: Float): Float {
    val t = TWO_PI * x
    val dry = sin(t * 3f) * 0.6f
    var xx = x
    when (type) {
        3, 4, 10, 11, 12, 13, 14, 24, 28, 30 -> { xx = x + secs * (0.05f + 0.5f * rate); xx -= floor(xx) }   // these move by themselves
        18, 19, 20, 25, 27, 29, 32, 31 -> xx = (x / (0.45f + 1.1f * rate)).coerceIn(0f, 1f)                      // these ring: longer or shorter
        else -> {}
    }
    var wet = pedalTrace(type, xx)
    when (voice) {                                             // every character bends the picture its own way
        1 -> wet = wet + 0.35f * wet * abs(wet) + 0.12f
        2 -> wet = wet * 0.8f + 0.2f * sin(t * 11f) * (0.4f + 0.6f * abs(wet))
        3 -> wet = floor(wet * 4f + 0.5f) / 4f
        else -> {}
    }
    wet *= 0.75f + 0.5f * p3
    val k = (0.2f + 0.8f * amount) * mix
    return dry * (1f - k) + wet * k
}

private fun inkOf(info: PedalInfo): Color = if (info.lightInk) Color(0xFFF4EFE2) else Color(0xFF1B1C20)
/** The colour of a lit button on this pedal: its knob caps' colour, or cream where the caps are too dark to carry dark lettering. */
private fun litOf(info: PedalInfo): Color = if (info.cap.luminance() < 0.35f) Color(0xFFEFE9D8) else info.cap

// ---------------------------------------------------------------------------------------------------------------

/** The PEDALS screen of the selected track. */
@Composable
fun PedalsScreen(s: AppState) {
    val track = s.track.coerceIn(0, 4)
    val slots = remember(s.rev, track) { (0 until 6).map { readPedal(track, it) } }
    val sel = s.pedalSlot.coerceIn(0, 5)
    val cur = slots[sel]
    Panes(s, left = {
        ChainStrip(s, slots, sel)
        if (s.pedalPicker || cur.type == 0) PedalPicker(s, track, sel, cur) else PedalCard(s, track, sel, cur, slots)
    }, right = {
        ChannelStrip(s, track)
    })
}

/** The six places in the order the sound runs through them. A tap puts that place's pedal on the table. */
@Composable
private fun ChainStrip(s: AppState, slots: List<PedalState>, sel: Int) {
    val skin = LocalSkin.current
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        SilkLabel("IN", color = skin.muted, size = 8, mono = true)
        for (i in 0 until 6) {
            val p = slots[i]
            val info = pedalInfo(p.type)
            val shape = RoundedCornerShape(7.dp)
            val on = i == sel
            val ink = if (info == null) skin.muted else inkOf(info)
            Box(
                Modifier.weight(1f).height(50.dp).clip(shape)
                    .background(if (info == null) skin.recess else if (p.bypass) info.bottom.copy(alpha = 0.4f) else info.top)
                    .border(if (on) 2.5.dp else 1.dp, if (on) skin.silk else skin.line, shape)
                    .clickable { s.pedalSlot = i; s.pedalPicker = false },
                contentAlignment = Alignment.Center
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    SilkLabel(info?.code ?: "+", color = ink, size = if (info == null) 16 else 11)
                    if (info != null) {
                        Box(Modifier.padding(top = 3.dp).size(6.dp).clip(CircleShape).background(if (p.bypass) Color(0x66000000) else Color(0xFFFF4A3A)))
                    }
                }
            }
        }
        SilkLabel("OUT", color = skin.muted, size = 8, mono = true)
    }
}

/** The pedal's own display: a tube scope on an analog pedal, an LCD on a digital one. It follows the controls as they move. */
@Composable
private fun PedalDisplay(track: Int, slot: Int, info: PedalInfo, modifier: Modifier) {
    var secs by remember { mutableFloatStateOf(0f) }
    var live by remember { mutableStateOf(readPedal(track, slot)) }
    LaunchedEffect(track, slot) {
        val t0 = withFrameNanos { it }
        while (true) {
            withFrameNanos { now ->
                secs = (now - t0) / 1e9f
                live = readPedal(track, slot)
            }
        }
    }
    val lcd = info.digital
    val back = if (lcd) Color(0xFFB7C4A8) else Color(0xFF0B0D0E)
    val trace = if (lcd) Color(0xFF10180F) else Color(0xFF8CFFB4)
    val shape = RoundedCornerShape(if (lcd) 2.dp else 10.dp)
    val p = live
    val now = secs
    Box(modifier.clip(shape).background(back).border(if (lcd) 1.5.dp else 2.5.dp, if (lcd) Color(0x99000000) else Color(0xFF4A4640), shape)) {
        Canvas(Modifier.fillMaxSize().padding(start = 8.dp, end = 8.dp, top = 16.dp, bottom = 7.dp)) {
            val mid = size.height / 2f
            if (lcd) {
                var y = 1f
                while (y < size.height) { drawLine(Color(0x12000000), Offset(0f, y), Offset(size.width, y), 1f); y += 3.dp.toPx() }
            }
            drawLine(if (lcd) Color(0x30000000) else Color(0x24FFFFFF), Offset(0f, mid), Offset(size.width, mid), 1f)
            val path = Path()
            val n = 160
            val amp = size.height * 0.45f
            for (i in 0..n) {
                val x = i.toFloat() / n
                val v = if (p.bypass) sin(TWO_PI * x * 3f) * 0.6f else pedalScope(p.type, p.voice, p.amount, p.rate, p.p3, p.mix, x, now)
                val px = x * size.width
                val py = mid - v.coerceIn(-1f, 1f) * amp
                if (i == 0) path.moveTo(px, py) else path.lineTo(px, py)
            }
            if (!lcd) drawPath(path, color = trace.copy(alpha = 0.22f), style = Stroke(width = 6.dp.toPx(), cap = StrokeCap.Round))
            drawPath(path, color = trace.copy(alpha = if (p.bypass) 0.45f else 1f), style = Stroke(width = 2.dp.toPx(), cap = StrokeCap.Round))
        }
        SilkLabel(
            if (p.bypass) "BYPASSED: THE PLAIN WAVE" else "WHAT IT DOES TO A PLAIN WAVE",
            color = trace.copy(alpha = 0.6f), size = 8, mono = true,
            modifier = Modifier.align(Alignment.TopStart).padding(start = 8.dp, top = 4.dp)
        )
    }
}

/** One pedal, large: its box in its own colours, the display, the characters, every control, the foot switch. */
@Composable
private fun PedalCard(s: AppState, track: Int, slot: Int, p: PedalState, slots: List<PedalState>) {
    val skin = LocalSkin.current
    val info = pedalInfo(p.type) ?: return
    val ink = inkOf(info)
    val voice = p.voice.coerceIn(0, info.voices.size - 1)
    val shape = RoundedCornerShape(if (info.digital) 5.dp else 16.dp)
    val canSync = remember(p.type, voice) { Native.fxCanSync(p.type, voice) }
    Column(
        Modifier.fillMaxWidth().clip(shape)
            .background(Brush.verticalGradient(listOf(info.top, info.bottom)))
            .drawBehind {
                if (info.digital) {                           // a flat box with grooves
                    var y = size.height - 34.dp.toPx()
                    while (y < size.height - 6.dp.toPx()) { drawLine(Color(0x33000000), Offset(10.dp.toPx(), y), Offset(size.width - 10.dp.toPx(), y), 1.5f); y += 5.dp.toPx() }
                } else {                                      // a cast box with four screws
                    val r = 4.dp.toPx()
                    val m = 11.dp.toPx()
                    for (c in listOf(Offset(m, m), Offset(size.width - m, m), Offset(m, size.height - m), Offset(size.width - m, size.height - m))) {
                        drawCircle(Color(0x55000000), r + 1.5f, c)
                        drawCircle(Color(0xFFB9B4A6), r, c)
                        drawLine(Color(0xFF55524A), Offset(c.x - r * 0.7f, c.y - r * 0.7f), Offset(c.x + r * 0.7f, c.y + r * 0.7f), 1.5f)
                    }
                }
            }
            .border(1.5.dp, Color(0x55000000), shape)
            .padding(horizontal = 14.dp, vertical = 14.dp),
        verticalArrangement = Arrangement.spacedBy(9.dp)
    ) {
        Row(Modifier.padding(horizontal = if (info.digital) 0.dp else 12.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Column(Modifier.weight(1f)) {
                SilkLabel(info.name.uppercase(), color = ink, size = 17)
                SilkLabel("${info.code}  •  ${if (info.digital) "DIGITAL" else "ANALOG"}  •  ${info.year}  •  PLACE ${slot + 1} OF 6", color = ink.copy(alpha = 0.7f), size = 8, mono = true)
            }
            Box(Modifier.size(13.dp).clip(CircleShape).background(Color(0xFF2A0D0A)).border(1.dp, Color(0x88000000), CircleShape), contentAlignment = Alignment.Center) {
                Box(Modifier.size(8.dp).clip(CircleShape).background(if (p.bypass) Color(0xFF4A1A14) else Color(0xFFFF4A3A)))
            }
        }
        PedalDisplay(track, slot, info, Modifier.fillMaxWidth().height(92.dp))

        if (info.voices.size > 1) {
            // the characters: in one row, or two by two where their names are long
            val perRow = if (info.voices.any { it.length > 9 }) 2 else info.voices.size
            for (row in info.voices.indices.chunked(perRow)) {
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    for (i in row) {
                        HwButton(info.voices[i].uppercase(), Modifier.weight(1f), on = voice == i, ledColor = litOf(info), height = 36.dp, pad = 1.dp) {
                            if (voice != i) { Native.setFxVoice(track, slot, i); s.rev++ }
                        }
                    }
                    for (i in row.size until perRow) Spacer(Modifier.weight(1f))
                }
            }
        }
        Prose(info.about.getOrElse(voice) { "" }, color = ink.copy(alpha = 0.85f), size = 11, lines = 2)

        // the controls this character has, two in a row; the last one is always the mix
        val names = info.knobs.getOrElse(voice) { listOf("", "", "", "") }
        val shown = (0 until 4).filter { names.getOrElse(it) { "" }.isNotEmpty() } + 4
        val keep = (p.flags and 1) != 0
        val sync = (p.flags and 2) != 0
        val keepButton: @Composable (Modifier) -> Unit = { m ->
            HwButton(if (keep) "KEEP SUB: ON" else "KEEP SUB", m, on = keep, ledColor = litOf(info), height = 34.dp, pad = 2.dp) {
                Native.setFxFlags(track, slot, p.flags xor 1); s.rev++
            }
        }
        val syncButton: @Composable (Modifier) -> Unit = { m ->
            HwButton(if (sync) "IN TIME: ON" else "IN TIME", m, on = sync, ledColor = litOf(info), height = 34.dp, pad = 2.dp) {
                Native.setFxFlags(track, slot, p.flags xor 2); s.rev++
            }
        }
        val rows = shown.chunked(2)
        for (pair in rows) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                for (k in pair) {
                    RotaryKnob(s, if (k == 4) "Mix" else names[k], fxKnobId(slot, k), track, 0f, 1f, Modifier.weight(1f), capColor = info.cap) { pct(it) }
                }
                if (pair.size == 1) {                         // the mix stands alone: the two switches go next to it
                    Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        keepButton(Modifier.fillMaxWidth())
                        if (canSync) syncButton(Modifier.fillMaxWidth())
                    }
                }
            }
        }
        if (rows.last().size == 2) {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                keepButton(Modifier.weight(1f))
                if (canSync) syncButton(Modifier.weight(1f))
            }
        }

        // the foot switch
        val foot = RoundedCornerShape(12.dp)
        Box(
            Modifier.fillMaxWidth().height(54.dp).clip(foot)
                .background(Brush.verticalGradient(listOf(Color(0xFFD9D6CC), Color(0xFF8F8B80))))
                .border(2.dp, Color(0x99000000), foot)
                .clickable { writePedal(track, slot, p.copy(bypass = !p.bypass), true); s.rev++ },
            contentAlignment = Alignment.Center
        ) {
            SilkLabel(if (p.bypass) "OFF  -  TAP TO SWITCH ON" else "ON  -  TAP TO BYPASS", color = Color(0xFF1B1C20), size = 12)
        }
    }

    // what you can do with this place of the board
    Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
        HwButton("< EARLIER", Modifier.weight(1f), enabled = slot > 0, height = 36.dp, pad = 2.dp) {
            writePedal(track, slot, slots[slot - 1], true); writePedal(track, slot - 1, p, false)
            s.pedalSlot = slot - 1; s.rev++
        }
        HwButton("LATER >", Modifier.weight(1f), enabled = slot < 5, height = 36.dp, pad = 2.dp) {
            writePedal(track, slot, slots[slot + 1], true); writePedal(track, slot + 1, p, false)
            s.pedalSlot = slot + 1; s.rev++
        }
        HwButton("CHANGE", Modifier.weight(1f), ledColor = skin.tertiary, height = 36.dp, pad = 2.dp) { s.pedalPicker = true }
        HwButton("REMOVE", Modifier.weight(1f), ledColor = skin.danger, height = 36.dp, pad = 2.dp) {
            Native.setFxSlot(track, slot, 0, 0.5f, 0.4f, false); s.rev++
        }
    }
}

/** The shelf: every pedal, sorted by what it is for. A tap puts it on the selected place. */
@Composable
private fun PedalPicker(s: AppState, track: Int, slot: Int, cur: PedalState) {
    val skin = LocalSkin.current
    ModulePanel(
        title = if (cur.type == 0) "Place ${slot + 1} is empty: pick a pedal" else "Another pedal for place ${slot + 1}",
        accent = skin.tertiary,
        trailing = { if (cur.type != 0) HwButton("BACK", height = 28.dp, pad = 9.dp) { s.pedalPicker = false } }
    ) {
        for ((family, types) in PEDAL_FAMILIES) {
            SilkLabel(family.uppercase(), color = skin.silk, size = 10)
            for (row in types.chunked(3)) {
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    for (type in row) {
                        val info = pedalInfo(type)
                        if (info == null) { Spacer(Modifier.weight(1f)) } else {
                            val shape = RoundedCornerShape(if (info.digital) 3.dp else 9.dp)
                            Column(
                                Modifier.weight(1f).height(52.dp).clip(shape)
                                    .background(Brush.verticalGradient(listOf(info.top, info.bottom)))
                                    .border(if (cur.type == type) 2.5.dp else 1.dp, if (cur.type == type) skin.silk else Color(0x66000000), shape)
                                    .clickable {
                                        Native.setFxSlot(track, slot, type, 0.5f, 0.4f, false)
                                        s.pedalPicker = false; s.rev++
                                    }
                                    .padding(horizontal = 6.dp),
                                verticalArrangement = Arrangement.Center
                            ) {
                                SilkLabel(info.name, color = inkOf(info), size = 11)
                                SilkLabel("${info.code}  ${info.year}", color = inkOf(info).copy(alpha = 0.65f), size = 8, mono = true)
                            }
                        }
                    }
                    for (i in row.size until 3) Spacer(Modifier.weight(1f))
                }
            }
        }
    }
}

/** What every track has after its pedals: level, drive, a two-band tone control and the sends to the shared delay and reverb. */
@Composable
private fun ChannelStrip(s: AppState, track: Int) {
    val skin = LocalSkin.current
    val mute = remember(s.rev, track) { Native.getParam(P.FX_MUTE, track) > 0.5f }
    ModulePanel(
        title = "After the pedals: ${TRACK_NAMES[track]}",
        accent = skin.tertiary,
        trailing = {
            HwButton(if (mute) "MUTED" else "MUTE", on = mute, ledColor = skin.danger, height = 28.dp, pad = 9.dp) {
                Native.beginEdit(); Native.setParam(P.FX_MUTE, track, if (mute) 0f else 1f); s.rev++
            }
        }
    ) {
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            RotaryKnob(s, "Level", P.FX_LEVEL, track, 0f, 1f, Modifier.weight(1f)) { pct(it) }
            RotaryKnob(s, "Drive", P.FX_DRIVE, track, 0f, 1f, Modifier.weight(1f)) { pct(it) }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            RotaryKnob(s, "Lows", P.FX_EQ_LOW, track, -12f, 12f, Modifier.weight(1f)) { signed(it, "dB") }
            RotaryKnob(s, "Highs", P.FX_EQ_HIGH, track, -12f, 12f, Modifier.weight(1f)) { signed(it, "dB") }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            RotaryKnob(s, "To delay", P.FX_DELAY, track, 0f, 0.8f, Modifier.weight(1f)) { pct(it) }
            RotaryKnob(s, "To reverb", P.FX_REVERB, track, 0f, 0.8f, Modifier.weight(1f)) { pct(it) }
        }
    }
}
