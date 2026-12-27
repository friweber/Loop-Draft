package com.loopdraft.app

import androidx.compose.ui.layout.positionInParent
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.unit.Density
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.core.view.WindowCompat
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.waitForUpOrCancellation
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

val PAD_NAMES = listOf("Kick", "Snare", "Clap", "CH", "OH", "Rim", "Tom", "Perc")
val PAD_SHORT = listOf("Kik", "Snr", "Clp", "CH", "OH", "Rim", "Tom", "Prc")
val PAD_ROW_COLORS = listOf(
    Color(0xFFE84838), // Kick
    Color(0xFFFF8A24), // Snare
    Color(0xFFFFCA28), // Clap
    Color(0xFF29D3E8), // CH
    Color(0xFF5FA8FF), // OH
    Color(0xFF4BE08A), // Rim
    Color(0xFFC06BFF), // Tom
    Color(0xFFFF5C93)  // Perc
)
val SCENE_NAMES = listOf("A", "B", "C", "D", "E", "F", "G", "H")
const val NUM_SCENES = 8
const val MAX_BARS = 16

// The six screens. Every one of them is about the track picked in the track bar (MIX and SONG are about all of them).
const val TAB_NOTES = 0
const val TAB_SOUND = 1
const val TAB_PEDALS = 2
const val TAB_MIX = 3
const val TAB_SONG = 4
const val TAB_BROWSE = 5
val TAB_NAMES = listOf("NOTES", "SOUND", "PEDALS", "MIX", "SONG", "BROWSE")
val TRACK_NAMES = listOf("Drums", "Bass", "Lead", "Syn 3", "Syn 4")
val SYNTH_SHORT = listOf("BS", "LD", "S3", "S4")
val SYNTH_TAG = listOf("B", "L", "3", "4")
val SYNTH_GHOST_COLORS = listOf(
    Color(0xFFFF9526), // Bass = Vivid Amber
    Color(0xFF29D3E8), // Lead = Cyan
    Color(0xFFFF4DA6), // Syn 3 = Hot Magenta
    Color(0xFF5EE86F)  // Syn 4 = Acid Green
)
val INSTRUMENT_NAMES = listOf("Custom", "Analog Bass", "Acid 303", "Reese DnB", "FM Bell", "FM E-Piano", "Super Pad", "Pluck Lead")
val DRUM_ENGINE_NAMES = listOf("808 Classic", "909 Punch", "Lo-Fi Acoustic", "FM Industrial", "Jungle Break", "Hardcore Gabber", "Warehouse Rumble", "Neuro Techstep", "EBM Electro", "Glitch Breakcore")
val DSYN_TEMPLATES = listOf("Kick", "Snare", "Hat", "Gabber", "Zap", "Clang")
val NOTE_NAMES = listOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
fun noteName(midi: Int): String = NOTE_NAMES[((midi % 12) + 12) % 12] + (midi / 12 - 1)

/** Everything the screen needs to remember. The project itself lives in the C++ engine. */
class AppState {
    var rev by mutableIntStateOf(0)          // bumped after every change, so the screen re-reads the engine
    var tab by mutableIntStateOf(0)
    var scene by mutableIntStateOf(0)        // the scene on screen
    var selPad by mutableIntStateOf(0)
    var synth by mutableIntStateOf(1)        // 0 = bass, 1 = lead
    var fxTrack by mutableIntStateOf(0)
    // The one track every screen is about: 0 drums, 1 .. 4 the synths. `synth` and `fxTrack` follow it.
    var track by mutableIntStateOf(0)
    fun pickTrack(t: Int) {
        val n = t.coerceIn(0, 4)
        track = n; fxTrack = n
        if (n > 0) synth = n - 1
        realFamily = ""
    }
    var pedalSlot by mutableIntStateOf(0)    // the pedal on the table
    var pedalPicker by mutableStateOf(false) // the shelf of pedals is open
    var soundPage by mutableIntStateOf(0)    // a synth's SOUND screen: 0 tone, 1 shape, 2 movement
    var drumSoundPage by mutableIntStateOf(0) // the drums' SOUND screen: 0 kit and pad, 1 build a drum or slice a break

    // Three LFOs. pickLfo >= 0: that LFO is waiting for a tap on the control it should move.
    var selLfo by mutableIntStateOf(0)
    var mixPage by mutableIntStateOf(0)      // the MIX screen: 0 levels, 1 the three LFOs
    var browsePage by mutableIntStateOf(0)   // the BROWSE screen: 0 styles, 1 the library
    var pickLfo by mutableIntStateOf(-1)
    var lfoMsg by mutableStateOf("")
    private var lfoRev = -1
    private val lfoIds = IntArray(3) { -1 }
    private val lfoIdx = IntArray(3)
    /** Which LFO moves this control, or -1. */
    fun lfoFor(id: Int, index: Int): Int {
        if (lfoRev != rev) {
            for (i in 0 until 3) { val l = Native.lfo(i); lfoIds[i] = l[0].roundToInt(); lfoIdx[i] = l[1].roundToInt() }
            lfoRev = rev
        }
        for (i in 0 until 3) if (lfoIds[i] == id && lfoIdx[i] == index) return i
        return -1
    }
    fun assignLfo(id: Int, index: Int) {
        val i = pickLfo
        if (i < 0) return
        val l = Native.lfo(i)
        Native.setLfo(i, id, index, l[2].roundToInt(), l[3] > 0.5f, l[4], l[5], true)
        pickLfo = -1; selLfo = i; tab = TAB_MIX; mixPage = 1
        lfoMsg = "LFO ${i + 1} now moves ${controlName(id, index)}. UNDO takes it back."
        rev++
    }

    // The techno database: genres, their patterns and starter songs.
    var techno by mutableStateOf<TechnoPack?>(null)
    var genre by mutableIntStateOf(0)
    var genreMsg by mutableStateOf("")
    var starterMsg by mutableStateOf("")
    // NOTES > GROOVES: patterns for the selected track, to listen to and to put into the open groove.
    val grooveInfos = mutableStateListOf<GrooveInfo>()   // what each groove of the library holds
    var groovePicker by mutableStateOf(false) // the GROOVES page of the NOTES screen is open
    var grooveStyle by mutableStateOf("")    // the style whose patterns are listed ("" = the first one)
    var grooveStyleOpen by mutableStateOf(false)
    var grooveWithSound by mutableStateOf(false) // a pattern is heard and put together with the sound it was written for
    var grooveAllParts by mutableStateOf(false)  // a synth track also sees what was written for the other synth tracks
    var grooveMsg by mutableStateOf("")
    var heardKey by mutableStateOf("")       // the pattern that is being listened to, or ""
    var heardFrames = 0
    var heardTrack = 0                       // the track it is heard on: leaving it ends the listening
    var heardStarted = false                 // the transport only runs because of the listening
    // SOUND > MORE: the library's kits and instruments on the sound screen.
    var shelfOpen by mutableStateOf(false)
    var shelfFamily by mutableStateOf("")
    var shelfLast by mutableStateOf("")
    var shelfMsg by mutableStateOf("")
    // Real instruments and drums.
    var realFamily by mutableStateOf("")     // the family that is unfolded ("" = the one of the instrument on the track)
    var hitOpen by mutableStateOf(false)     // the list of real drums for the selected pad
    var hitGroup by mutableStateOf("")
    var loadingSounds by mutableStateOf(false)
    // BROWSE > STYLES: one example per style.
    var styles by mutableStateOf<List<StyleExample>>(emptyList())
    var styleSel by mutableIntStateOf(-1)
    var styleFilter by mutableIntStateOf(0)  // 0 all, 1 played by a band, 2 electronic
    var styleMsg by mutableStateOf("")
    // Piano roll: how long a new note is, in sixteenths.
    var noteLen by mutableIntStateOf(1)
    var noteDrag = false                     // a finger is stretching a note (one undo step, closed when it lifts)
    var libText: (LibItem) -> String? = { null }
    var drumBar by mutableIntStateOf(0)
    var rollPage by mutableIntStateOf(0)     // half bars
    var rollMode by mutableStateOf(false)
    var accent by mutableStateOf(false)
    var slide by mutableStateOf(false)       // piano roll: taps set or clear a slide

    // Layered navigation & modular skins
    var skin by mutableStateOf(SkinConfig())
    var onSkinChanged: (SkinConfig) -> Unit = {}
    fun updateSkin(cfg: SkinConfig) { skin = cfg; onSkinChanged(cfg) }
    var showSkinStudio by mutableStateOf(false)
    var prefs by mutableStateOf(UiPrefs())
    var onPrefsChanged: (UiPrefs) -> Unit = {}
    fun updatePrefs(p: UiPrefs) { prefs = p; onPrefsChanged(p) }

    // Piano roll ghost note overlay state (high-alpha default)
    var ghostDrums by mutableStateOf(true)
    var ghostSynthMask by mutableIntStateOf(0b1111)
    var ghostAlpha by mutableFloatStateOf(0.60f)

    // The library: presets and grooves that ship with the app, plus the user's own.
    val library = mutableStateListOf<LibItem>()
    var libOpen by mutableStateOf("")        // which kind is unfolded: "instrument", "drumkit", "groove" or none
    var libName by mutableStateOf("My preset")
    var libMsg by mutableStateOf("")
    var libStyle by mutableStateOf("")       // show only this style in the open library; empty = all
    var libTempoKey by mutableStateOf(true)  // a groove also sets tempo and key
    var onLibLoad: (LibItem) -> Unit = {}
    var onLibSave: (String, String) -> Unit = { _, _ -> }
    var onLibDelete: (LibItem) -> Unit = {}
    var onLibImport: () -> Unit = {}
    val projects = mutableStateListOf<String>()
    var projectName by mutableStateOf("My loop")
    var projectMsg by mutableStateOf("")
    var confirmDelete by mutableStateOf("")
    var onSaveProject: (String) -> Unit = {}
    var onOpenProject: (String) -> Unit = {}
    var onDeleteProject: (String) -> Unit = {}
    var rec by mutableStateOf(false)
    var songMode by mutableStateOf(false)
    var playing by mutableStateOf(false)
    var step by mutableIntStateOf(-1)
    var queued by mutableIntStateOf(-1)
    var chainPos by mutableIntStateOf(0)
    var peakL by mutableFloatStateOf(0f)
    var peakR by mutableFloatStateOf(0f)
    var audioOk by mutableStateOf(false)
    var info by mutableStateOf("")
    // Independent per-synth input octave (-2 .. +2). Shifts only played/edited notes without altering other scenes.
    val inputOctave = mutableStateListOf(0, 0, 0, 0)
    var selAutoTrack by mutableIntStateOf(2)
    var selAutoLane by mutableIntStateOf(0)
    var onFirstFrame: () -> Unit = {}
    var pickAuto by mutableStateOf(false)    // "tap a control": the next tap on a knob adds it to the song automation
    var autoMsg by mutableStateOf("")

    /** Adds one automation lane to the selected song slot: from where the control stands now to the far end of its range. */
    fun addAutomation(id: Int, index: Int) {
        val info = AUTO_PARAMS[id] ?: return
        val track = autoTrackOf(id, index)
        val pos = selChainPos.coerceIn(0, (Native.chain().size - 1).coerceAtLeast(0))
        val data = Native.chainAuto(pos, track)
        val ids = (0 until 3).map { data.getOrElse(it * 3) { -1f }.roundToInt() }
        pickAuto = false
        tab = TAB_SONG
        selAutoTrack = track
        val have = ids.indexOf(id)
        val name = laneName(id, track)
        if (have >= 0) { selAutoLane = have; autoMsg = "$name is already automated here."; return }
        val lane = ids.indexOfFirst { it < 0 }
        if (lane < 0) { autoMsg = "All 3 lanes of ${TRACK_NAMES[track]} are in use in this slot. Clear one first."; return }
        val now = Native.getParam(id, index).coerceIn(info.lo, info.hi)
        val end = if (now - info.lo < (info.hi - info.lo) * 0.5f) info.hi else info.lo
        Native.setChainAuto(pos, track, lane, id, now, end)
        selAutoLane = lane
        autoMsg = "$name added on ${TRACK_NAMES[track]}. Set where it starts and ends."
        rev++
    }
    var drumRollMode by mutableIntStateOf(0) // 0=normal, 3=2x, 4=3x, 5=4x ratchet roll
    var selChainPos by mutableIntStateOf(0)
    var wide by mutableStateOf(false)        // landscape: side rail and two panes
    var exporting by mutableStateOf(false)
    var exportMsg by mutableStateOf("")
    /** Set by the activity: 0 = MIDI, 1 = WAV mix, 2 = WAV stems. */
    var onExport: (Int) -> Unit = {}
    var drumMsg by mutableStateOf("")
    var showDrumSynth by mutableStateOf(false)
    var onLoadBreak: () -> Unit = {}
    private var frames = 0

    /** LOOP: only the bar that is open goes round. Opening another bar takes the loop there. A song waits until LOOP is off. */
    var loopOn by mutableStateOf(false)
    private var loopSent = -1
    private var songWaits = false

    /** Opens a bar: drums and synths always show the same one. */
    fun openBar(bar: Int) { drumBar = bar; if (rollPage / 2 != bar) rollPage = bar * 2 }
    fun openPage(page: Int) { rollPage = page; drumBar = page / 2 }

    private fun sendLoop() {
        val bar = if (loopOn && heardKey.isEmpty()) drumBar.coerceIn(0, Native.sceneBars(scene) - 1) else -1
        if (bar != loopSent) { loopSent = bar; Native.setLoopBar(bar) }
    }

    /** One tap: the bar goes round, and starts if nothing plays. The next tap: the groove (or the song) goes on. */
    fun toggleLoop() {
        loopOn = !loopOn
        if (loopOn) {
            stopListening()
            // the bar on the screen is meant; where no bar can be seen, the one that sounds right now
            val seen = tab == TAB_NOTES && !groovePicker && (track == 0 || rollMode)
            if (!seen && playing && step >= 0) openBar(step / 16)
            songWaits = songMode
            if (songMode) { songMode = false; Native.setSongMode(false) }
            sendLoop()
            if (!playing) Native.play(scene)
        } else {
            sendLoop()
            if (songWaits) { songMode = true; Native.setSongMode(true) }
            songWaits = false
        }
    }

    /** SONG on or off. A song that is switched on is heard: no bar is held any more. */
    fun switchSong(on: Boolean) {
        if (on) { loopOn = false; sendLoop() }
        songWaits = false
        songMode = on
        Native.setSongMode(on)
    }

    /** Runs once per screen frame. */
    fun frame() {
        if (Native.poll()) rev++
        val loading = Native.loadingSounds()
        if (loading != loadingSounds) { loadingSounds = loading; rev++ }     // the pictures of the sounds are drawn again
        playing = Native.isPlaying()
        step = Native.currentStep()
        queued = Native.queuedScene()
        chainPos = Native.chainPos()
        val sc = Native.currentScene()
        if (playing && sc != scene) scene = sc
        peakL = Native.peak(0)
        peakR = Native.peak(1)
        if (heardKey.isNotEmpty()) {             // listening to a pattern ends when the transport stops or its page is left
            heardFrames++
            if ((!playing && heardFrames > 45) || tab != TAB_NOTES || !groovePicker || track != heardTrack) stopListening()
        }
        frames++
        if (frames % 60 == 0) loopSent = -2      // said again now and then: the sound engine may have been started anew
        sendLoop()
        if (frames % 180 == 0) Native.saveIfDirty()
        if (frames % 120 == 0) info = Native.info()
    }

    fun vel() = if (accent) 2 else 1

    fun scaleLen(): Int {
        val sc = Native.getParam(P.SCALE, 0).roundToInt()
        return if (sc == 3) 5 else 7 // Pentatonic = 5 notes/oct, others = 7
    }

    fun degreeOffset(synthIdx: Int): Int = inputOctave[synthIdx.coerceIn(0, 3)] * scaleLen()
}

@Composable
fun App(s: AppState) {
    LaunchedEffect(Unit) {
        withFrameNanos { }
        s.onFirstFrame()
        while (true) {
            withFrameNanos { }
            s.frame()
        }
    }
    val skin = remember(s.skin) { resolveSkin(s.skin) }
    // the clock and the battery of the phone: dark on a light skin, light on a dark one, whatever the phone's own theme is
    val view = LocalView.current
    SideEffect {
        (view.context as? android.app.Activity)?.window?.let { w ->
            val bars = WindowCompat.getInsetsController(w, view)
            bars.isAppearanceLightStatusBars = skin.isLight
            bars.isAppearanceLightNavigationBars = skin.isLight
        }
    }
    val colorScheme = if (skin.isLight) {
        lightColorScheme(
            primary = skin.primary,
            background = skin.chassis,
            surface = skin.faceplate,
            onSurface = skin.silk,
            onBackground = skin.silk
        )
    } else {
        darkColorScheme(
            primary = skin.primary,
            background = skin.chassis,
            surface = skin.faceplate,
            onSurface = skin.silk,
            onBackground = skin.silk
        )
    }

    // SIZE scales everything at once, text included: the whole layout is measured in a coarser or finer unit.
    val baseDensity = LocalDensity.current
    val density = remember(baseDensity, s.prefs.scale) { Density(baseDensity.density * s.prefs.scaleFactor, baseDensity.fontScale) }
    CompositionLocalProvider(LocalSkin provides skin, LocalUiPrefs provides s.prefs, LocalDensity provides density) {
        MaterialTheme(colorScheme = colorScheme) {
            BoxWithConstraints(Modifier.fillMaxSize().background(skin.chassis).safeDrawingPadding()) {
                val wide = maxWidth > maxHeight && maxWidth >= 520.dp
                if (s.wide != wide) s.wide = wide
                val frame = if (wide) RoundedCornerShape(8.dp) else RoundedCornerShape(bottomStart = 8.dp, bottomEnd = 8.dp)
                val content: @Composable (Modifier) -> Unit = { m ->
                    Column(
                        m.border(2.dp, if (s.pickAuto) HwYellow else if (s.pickLfo >= 0) skin.secondary else sceneColor(s.scene, skin), frame)
                            .padding(horizontal = 8.dp, vertical = 8.dp),
                        verticalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        if (s.pickAuto) {
                            Row(
                                Modifier.fillMaxWidth().clip(RoundedCornerShape(7.dp)).background(HwYellow).padding(horizontal = 10.dp, vertical = 5.dp),
                                horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically
                            ) {
                                SilkLabel("TAP A YELLOW CONTROL TO AUTOMATE IT IN SLOT #${s.selChainPos + 1}", color = HwPadInk, size = 10, modifier = Modifier.weight(1f))
                                HwButton("CANCEL", height = 26.dp, pad = 8.dp) { s.pickAuto = false; s.tab = TAB_SONG }
                            }
                        } else if (s.pickLfo >= 0) {
                            Row(
                                Modifier.fillMaxWidth().clip(RoundedCornerShape(7.dp)).background(skin.secondary).padding(horizontal = 10.dp, vertical = 5.dp),
                                horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically
                            ) {
                                SilkLabel("LFO ${s.pickLfo + 1}: TAP THE CONTROL IT SHOULD MOVE", color = skin.onAccentInk, size = 10, modifier = Modifier.weight(1f))
                                HwButton("CANCEL", height = 26.dp, pad = 8.dp) { s.pickLfo = -1; s.tab = TAB_MIX; s.mixPage = 1 }
                            }
                        }
                        if (s.tab != TAB_MIX && s.tab != TAB_SONG) TrackBar(s)
                        Box(Modifier.weight(1f).fillMaxWidth()) {
                            when (s.tab) {
                                TAB_NOTES -> if (s.track == 0) DrumsTab(s, false) else SynthNotes(s)
                                TAB_SOUND -> if (s.track == 0) DrumsTab(s, true) else SynthPanel(s)
                                TAB_PEDALS -> PedalsScreen(s)
                                TAB_MIX -> MixTab(s)
                                TAB_SONG -> SongTab(s)
                                else -> BrowseTab(s)
                            }
                        }
                    }
                }
                Row(Modifier.fillMaxSize()) {
                    WalnutRail()
                    if (wide) {
                        // the transport rail sits on the side of the hand that is free
                        if (!s.prefs.leftHanded) SideRail(s)
                        content(Modifier.weight(1f).fillMaxHeight().padding(top = 6.dp, bottom = 6.dp, start = if (s.prefs.leftHanded) 6.dp else 0.dp, end = if (s.prefs.leftHanded) 0.dp else 6.dp))
                        if (s.prefs.leftHanded) SideRail(s)
                    } else {
                        Column(Modifier.weight(1f).fillMaxHeight()) {
                            TopBar(s)
                            SceneStrip(s)
                            content(Modifier.weight(1f).fillMaxWidth().padding(horizontal = 6.dp))
                            BottomNav(s)
                        }
                    }
                    WalnutRail()
                }
                if (s.showSkinStudio) {
                    SkinStudioModal(s) { s.showSkinStudio = false }
                }
            }
        }
    }
}

/** A control the song can move over time: its name and the range its Start and End controls cover. */
data class AutoInfo(val label: String, val lo: Float, val hi: Float)

val AUTO_PARAMS: Map<Int, AutoInfo> = mapOf(
    P.FX_LEVEL to AutoInfo("Level", 0f, 1f), P.FX_DRIVE to AutoInfo("Drive", 0f, 1f),
    P.FX_EQ_LOW to AutoInfo("Low EQ", -12f, 12f), P.FX_EQ_HIGH to AutoInfo("High EQ", -12f, 12f),
    P.FX_DELAY to AutoInfo("Delay send", 0f, 0.8f), P.FX_REVERB to AutoInfo("Reverb send", 0f, 0.8f),
    P.FX_SLOT1_AMOUNT to AutoInfo("FX1 amount", 0f, 1f), P.FX_SLOT1_AMOUNT + 1 to AutoInfo("FX1 rate", 0f, 1f),
    P.FX_SLOT1_AMOUNT + 2 to AutoInfo("FX2 amount", 0f, 1f), P.FX_SLOT1_AMOUNT + 3 to AutoInfo("FX2 rate", 0f, 1f),
    P.FX_SLOT1_AMOUNT + 4 to AutoInfo("FX3 amount", 0f, 1f), P.FX_SLOT1_AMOUNT + 5 to AutoInfo("FX3 rate", 0f, 1f),
    P.KIT_HARDNESS to AutoInfo("Hardness", 0f, 1f),
    P.SYN_CUTOFF to AutoInfo("Cutoff", 80f, 8000f), P.SYN_RES to AutoInfo("Resonance", 0.5f, 15f),
    P.SYN_DETUNE to AutoInfo("Detune", -30f, 30f),
    P.SYN_ATTACK to AutoInfo("Attack", 0.001f, 1f), P.SYN_DECAY to AutoInfo("Decay", 0.02f, 3f),
    P.SYN_SUSTAIN to AutoInfo("Sustain", 0f, 1f), P.SYN_RELEASE to AutoInfo("Release", 0.01f, 3f),
    P.SYN_LEVEL to AutoInfo("Synth level", 0f, 1f),
    P.SYN_LFO_RATE to AutoInfo("LFO rate", 0.05f, 20f), P.SYN_LFO_DEPTH to AutoInfo("LFO depth", 0f, 1f),
    P.SYN_FM_RATIO to AutoInfo("FM ratio", 0.5f, 8f), P.SYN_FM_INDEX to AutoInfo("FM index", 0f, 8f),
    P.SYN_FM_DECAY to AutoInfo("FM decay", 0.01f, 3f), P.SYN_FM_FB to AutoInfo("FM feedback", 0f, 1f),
    P.SYN_WARMTH to AutoInfo("Warmth", 0f, 1f), P.SYN_MOTION to AutoInfo("Motion", 0f, 1f),
    P.SYN_FOLD to AutoInfo("Fold", 0f, 1f), P.SYN_VEC_X to AutoInfo("Vector X", 0f, 1f), P.SYN_VEC_Y to AutoInfo("Vector Y", 0f, 1f),
    P.SYN_PLUCK_BRIGHT to AutoInfo("Pluck bright", 0f, 1f)
) + (0 until 6).flatMap { slot ->
    (0..4).map { knob -> fxKnobId(slot, knob) to AutoInfo("Pedal ${slot + 1} " + listOf("knob 1", "knob 2", "knob 3", "knob 4", "mix")[knob], 0f, 1f) }
}
fun autoIsSynth(id: Int) = id in 20..39 || id in 50..61
fun autoTrackOf(id: Int, index: Int) = if (id == P.KIT_HARDNESS) 0 else if (autoIsSynth(id)) index + 1 else index
fun autoIndexOf(id: Int, track: Int) = if (id == P.KIT_HARDNESS) 0 else if (autoIsSynth(id)) track - 1 else track
val AUTO_QUICK_DRUMS = listOf(P.KIT_HARDNESS, P.FX_LEVEL, P.FX_REVERB, P.FX_DELAY, P.FX_EQ_HIGH)
val AUTO_QUICK_SYNTH = listOf(P.SYN_CUTOFF, P.SYN_RES, P.SYN_FOLD, P.FX_DRIVE, P.FX_REVERB, P.FX_DELAY, P.FX_LEVEL)

/** One preset or groove in the library. `user` ones are files the user saved or imported and can delete. */
data class LibItem(val kind: String, val name: String, val style: String, val user: Boolean, val path: String)

@Composable
fun LibraryPanel(s: AppState, kind: String, title: String, what: String, accent: Color) {
    val skin = LocalSkin.current
    val items = s.library.filter { it.kind == kind }
    if (s.libOpen != kind) {
        HwButton("$title (${items.size})", Modifier.fillMaxWidth(), ledColor = accent, height = 31.dp) {
            s.libOpen = kind; s.libMsg = ""; s.confirmDelete = ""; s.libStyle = ""
        }
        return
    }
    ModulePanel(
        title = title,
        accent = accent,
        trailing = { HwButton("CLOSE", ledColor = skin.primary, height = 26.dp, pad = 8.dp) { s.libOpen = "" } }
    ) {
        SilkLabel(what, color = skin.muted, size = 9, bold = false)
        if (kind == "groove") {
            HwButton(if (s.libTempoKey) "ALSO TAKES TEMPO AND KEY: ON" else "ALSO TAKES TEMPO AND KEY: OFF", Modifier.fillMaxWidth(), on = s.libTempoKey, ledColor = skin.tertiary, showLed = true, height = 28.dp) {
                s.libTempoKey = !s.libTempoKey
            }
        }
        val styles = items.map { if (it.user) "yours" else it.style }.filter { it.isNotEmpty() }.distinct()
        if (styles.size > 1) {
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                HwButton("ALL", on = s.libStyle.isEmpty(), ledColor = accent, height = 28.dp, pad = 8.dp) { s.libStyle = "" }
                for (st in styles) HwButton(st.uppercase(), on = s.libStyle == st, ledColor = accent, height = 28.dp, pad = 8.dp) { s.libStyle = st }
            }
        }
        for (item in items.filter { s.libStyle.isEmpty() || (if (it.user) "yours" else it.style) == s.libStyle }) {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    SilkLabel(item.name, color = skin.silk, size = 12)
                    if (item.style.isNotEmpty() || item.user) SilkLabel(listOf(item.style, if (item.user) "yours" else "").filter { t -> t.isNotEmpty() }.joinToString(" - "), color = skin.muted, size = 9, bold = false)
                }
                HwButton("LOAD", ledColor = accent, height = 30.dp, pad = 10.dp) { s.onLibLoad(item) }
                if (item.user) {
                    val sure = s.confirmDelete == "lib:" + item.path
                    HwButton(if (sure) "SURE?" else "DEL", on = sure, ledColor = skin.danger, height = 30.dp, pad = 8.dp) {
                        if (sure) { s.confirmDelete = ""; s.onLibDelete(item) } else s.confirmDelete = "lib:" + item.path
                    }
                }
            }
        }
        if (items.isEmpty()) SilkLabel("Nothing here yet.", color = skin.muted, size = 10, bold = false)
        if (s.libMsg.isNotEmpty()) SilkLabel(s.libMsg, color = skin.tertiary, size = 10, bold = false)
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
            BasicTextField(
                value = s.libName,
                onValueChange = { v -> s.libName = v.take(40).filter { c -> c.isLetterOrDigit() || c in " -_" } },
                singleLine = true,
                textStyle = TextStyle(color = skin.silk, fontSize = 14.sp),
                cursorBrush = SolidColor(accent),
                modifier = Modifier.weight(1f).clip(RoundedCornerShape(6.dp)).background(skin.recess).border(1.dp, skin.line, RoundedCornerShape(6.dp)).padding(horizontal = 10.dp, vertical = 9.dp)
            )
            HwButton("SAVE MINE", ledColor = skin.positive, height = 34.dp, pad = 8.dp) { s.onLibSave(kind, s.libName) }
            HwButton("FILE", ledColor = skin.secondary, height = 34.dp, pad = 8.dp) { s.onLibImport() }
        }
        SilkLabel("SAVE MINE: keeps the current one under that name.", color = skin.muted, size = 9, bold = false)
        SilkLabel("FILE: adds a .json preset or groove from the phone.", color = skin.muted, size = 9, bold = false)
    }
}

@Composable
fun Panes(s: AppState, left: @Composable () -> Unit, right: @Composable () -> Unit) {
    if (s.wide) {
        Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Column(Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) { left() }
            Column(Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) { right() }
        }
    } else {
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            left()
            right()
        }
    }
}

// ------------------------------------------------------------------ helpers

fun sceneColor(i: Int, skin: SkinTheme? = null): Color = when (i % 4) {
    0 -> skin?.primary ?: HwOrange
    1 -> skin?.secondary ?: HwCyan
    2 -> skin?.tertiary ?: HwYellow
    else -> skin?.positive ?: HwGreen
}

@Composable
fun Choice(s: AppState, label: String, id: Int, index: Int, options: List<String>, offset: Int = 0, accent: Color? = null) {
    val skin = LocalSkin.current
    val acc = accent ?: skin.primary
    val cur = remember(s.rev, id, index) { Native.getParam(id, index).roundToInt() }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        SilkLabel(label.uppercase(), size = 9, modifier = Modifier.width(56.dp))
        val scroll = rememberScrollState()
        val xs = remember(options.size) { IntArray(options.size) }
        LaunchedEffect(cur, options.size) {
            withFrameNanos { }                      // positions are known after the first layout
            val x = xs.getOrNull(cur - offset) ?: return@LaunchedEffect
            if (x < scroll.value || x > scroll.value + scroll.viewportSize * 2 / 3) scroll.animateScrollTo((x - scroll.viewportSize / 4).coerceAtLeast(0))
        }
        Row(Modifier.weight(1f).horizontalScroll(scroll), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            options.forEachIndexed { i, name ->
                HwButton(name, Modifier.onGloballyPositioned { c -> xs[i] = c.positionInParent().x.roundToInt() }, on = cur == i + offset, ledColor = acc, height = 30.dp, pad = 7.dp) {
                    Native.beginEdit(); Native.setParam(id, index, (i + offset).toFloat()); s.rev++
                }
            }
        }
    }
}

/**
 * The Vector engine's X/Y pad: one finger mixes the four sources in the corners.
 */
@Composable
fun VectorPad(s: AppState, synth: Int, corners: List<String>) {
    val skin = LocalSkin.current
    val px = remember { mutableFloatStateOf(0.5f) }
    val py = remember { mutableFloatStateOf(0.5f) }
    var dragging by remember { mutableStateOf(false) }
    val x0 = remember(s.rev, synth) { Native.getParam(P.SYN_VEC_X, synth) }
    val y0 = remember(s.rev, synth) { Native.getParam(P.SYN_VEC_Y, synth) }
    LaunchedEffect(x0, y0, synth) { if (!dragging) { px.floatValue = x0; py.floatValue = y0 } }
    val shape = RoundedCornerShape(8.dp)
    Box(
        Modifier.fillMaxWidth().height(164.dp).clip(shape).background(skin.scopeBg)
            .border(1.dp, if (dragging) skin.scopeTrace else skin.line, shape)
            .pointerInput(synth) {
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = false)
                    val put: (Offset) -> Unit = { o ->
                        val nx = (o.x / size.width).coerceIn(0f, 1f)
                        val ny = (o.y / size.height).coerceIn(0f, 1f)
                        px.floatValue = nx; py.floatValue = ny
                        Native.setParam(P.SYN_VEC_X, synth, nx); Native.setParam(P.SYN_VEC_Y, synth, ny)
                    }
                    dragging = true
                    Native.beginEdit()
                    put(down.position)
                    down.consume()
                    while (true) {
                        val ch = awaitPointerEvent().changes.firstOrNull { it.id == down.id } ?: break
                        if (!ch.pressed) break
                        put(ch.position)
                        ch.consume()
                    }
                    dragging = false
                    s.rev++
                }
            }
    ) {
        Canvas(Modifier.fillMaxSize()) {
            val grid = skin.scopeTrace.copy(alpha = 0.14f)
            for (i in 1..3) {
                drawLine(grid, Offset(size.width * i / 4f, 0f), Offset(size.width * i / 4f, size.height), 1.dp.toPx())
                drawLine(grid, Offset(0f, size.height * i / 4f), Offset(size.width, size.height * i / 4f), 1.dp.toPx())
            }
            val c = Offset(px.floatValue * size.width, py.floatValue * size.height)
            val beam = skin.scopeTrace.copy(alpha = 0.55f)
            drawLine(beam, Offset(c.x, 0f), Offset(c.x, size.height), 1.dp.toPx())
            drawLine(beam, Offset(0f, c.y), Offset(size.width, c.y), 1.dp.toPx())
            drawCircle(skin.scopeTrace.copy(alpha = 0.25f), 16.dp.toPx(), c)
            drawCircle(skin.scopeTrace, 7.dp.toPx(), c)
            drawCircle(Color.White, 7.dp.toPx(), c, style = Stroke(1.5.dp.toPx()))
        }
        val al = listOf(Alignment.TopStart, Alignment.TopEnd, Alignment.BottomStart, Alignment.BottomEnd)
        for (i in 0 until 4) SilkLabel(corners[i], color = skin.scopeTrace.copy(alpha = 0.85f), size = 9, modifier = Modifier.align(al[i]).padding(6.dp))
    }
}

fun pct(v: Float) = "${(v * 100).roundToInt()}%"
fun signed(v: Float, unit: String) = (if (v >= 0) "+" else "") + v.roundToInt() + unit
fun secs(v: Float) = "${(v * 100).roundToInt() / 100f}s"

// ------------------------------------------------------------------ top hardware transport & nav

@Composable
fun TopBar(s: AppState) {
    val skin = LocalSkin.current
    val canUndo = remember(s.rev) { Native.canUndo() }
    val canRedo = remember(s.rev) { Native.canRedo() }
    val bpm = remember(s.rev) { Native.getParam(P.BPM, 0).roundToInt() }
    fun setBpm(v: Int) { Native.beginEdit(); Native.setParam(P.BPM, 0, v.coerceIn(40, 240).toFloat()); s.rev++ }

    Column(Modifier.fillMaxWidth().background(skin.faceplate).padding(horizontal = 8.dp, vertical = 6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            Column(Modifier.weight(1f)) {
                Logo()
                if (!s.audioOk) SilkLabel("NO AUDIO", color = skin.danger, size = 9)
            }
            HwButton("SETUP", on = s.showSkinStudio, ledColor = skin.tertiary, height = 28.dp, pad = 7.dp) {
                s.showSkinStudio = true
            }
            HwButton("UNDO", enabled = canUndo, height = 28.dp, pad = 6.dp) { if (Native.undo()) s.rev++ }
            HwButton("REDO", enabled = canRedo, height = 28.dp, pad = 6.dp) { if (Native.redo()) s.rev++ }
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            HwButton(if (s.playing) "STOP" else "PLAY", Modifier.weight(1.1f), on = s.playing, ledColor = skin.positive, showLed = true, height = 38.dp) {
                if (s.playing) Native.stopTransport() else Native.play(s.scene)
            }
            HwButton("REC", on = s.rec, ledColor = skin.danger, showLed = true, height = 38.dp, pad = 8.dp) {
                s.rec = !s.rec; Native.setRecording(s.rec)
            }
            HwButton("LOOP", on = s.loopOn, ledColor = skin.secondary, height = 38.dp, pad = 9.dp) { s.toggleLoop() }
            HwButton("-", height = 38.dp, pad = 10.dp) { setBpm(bpm - 1) }
            SevenSegmentBpm(bpm)
            HwButton("+", height = 38.dp, pad = 10.dp) { setBpm(bpm + 1) }
        }
    }
}

@Composable
fun SceneTab(s: AppState, i: Int, modifier: Modifier, shape: RoundedCornerShape) {
    val skin = LocalSkin.current
    val bars = remember(s.rev, i) { Native.sceneBars(i) }
    val filled = remember(s.rev, i) { (0..4).any { part -> Native.partFill(i, part) > 0 } }
    val active = s.scene == i
    val queued = s.queued == i
    val col = if (queued) skin.tertiary else sceneColor(i, skin)
    Box(
        modifier
            .height(34.dp)
            .clip(shape)
            .background(if (active || queued) col else skin.buttonOff)
            .border(1.dp, if (active || queued) col else skin.line, shape)
            .clickable {
                if (!(s.playing && s.songMode)) {
                    Native.queueScene(i)
                    if (!s.playing) { s.scene = i; s.drumBar = 0; s.rollPage = 0 }
                }
            },
        contentAlignment = Alignment.Center
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            SilkLabel(SCENE_NAMES[i], color = if (active || queued) skin.onAccentInk else if (filled) skin.silk else skin.muted.copy(alpha = 0.6f), size = 12)
            if (filled && bars > 1) SilkLabel("$bars", color = (if (active || queued) skin.onAccentInk else skin.muted).copy(alpha = 0.8f), size = 8, mono = true)
        }
    }
}

@Composable
fun SceneStrip(s: AppState) {
    val skin = LocalSkin.current
    val tab = RoundedCornerShape(topStart = 9.dp, topEnd = 9.dp)
    Row(
        Modifier.fillMaxWidth().background(skin.chassis).padding(start = 6.dp, end = 6.dp, top = 5.dp),
        horizontalArrangement = Arrangement.spacedBy(3.dp)
    ) {
        for (i in 0 until NUM_SCENES) SceneTab(s, i, Modifier.weight(1f), tab)
    }
}

/** The track every screen is about: drums or one of the synths. One tap, and NOTES, SOUND and PEDALS show that track. */
@Composable
fun TrackBar(s: AppState) {
    val skin = LocalSkin.current
    val activeSynths = remember(s.rev) { Native.getParam(P.ACTIVE_SYNTHS, 0).roundToInt().coerceIn(2, 4) }
    if (s.track > activeSynths) s.pickTrack(activeSynths)
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (t in 0..activeSynths) {
            val col = if (t == 0) skin.primary else SYNTH_GHOST_COLORS[(t - 1) % 4]
            HwButton(TRACK_NAMES[t].uppercase(), Modifier.weight(1f), on = s.track == t, ledColor = col, height = 34.dp, pad = 2.dp) { s.pickTrack(t) }
        }
        if (activeSynths < 4) {
            HwButton("+", ledColor = skin.positive, height = 34.dp, pad = 12.dp) {
                Native.setActiveSynths(activeSynths + 1)
                s.pickTrack(activeSynths + 1)
                s.rev++
            }
        }
    }
}

@Composable
fun NavButton(s: AppState, i: Int, modifier: Modifier) {
    val skin = LocalSkin.current
    val col = listOf(skin.primary, skin.secondary, skin.tertiary, skin.positive, skin.primary, skin.secondary)[i]
    HwButton(text = TAB_NAMES[i], modifier = modifier, on = s.tab == i, ledColor = col, height = 42.dp, pad = 1.dp) { s.tab = i }
}

/** Landscape: logo, transport, tempo, undo, skin studio, scenes and screen buttons in one narrow column. */
@Composable
fun SideRail(s: AppState) {
    val skin = LocalSkin.current
    val canUndo = remember(s.rev) { Native.canUndo() }
    val canRedo = remember(s.rev) { Native.canRedo() }
    val bpm = remember(s.rev) { Native.getParam(P.BPM, 0).roundToInt() }
    fun setBpm(v: Int) { Native.beginEdit(); Native.setParam(P.BPM, 0, v.coerceIn(40, 240).toFloat()); s.rev++ }
    val gap = Arrangement.spacedBy(5.dp)
    val all = RoundedCornerShape(9.dp)
    Column(
        Modifier.width(210.dp).fillMaxHeight().background(skin.faceplate).verticalScroll(rememberScrollState()).padding(6.dp),
        verticalArrangement = gap
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween, modifier = Modifier.fillMaxWidth()) {
            Logo()
            HwButton("SETUP", on = s.showSkinStudio, ledColor = skin.tertiary, height = 26.dp, pad = 7.dp) { s.showSkinStudio = true }
        }
        if (!s.audioOk) SilkLabel("NO AUDIO", color = skin.danger, size = 9)
        Row(horizontalArrangement = gap) {
            HwButton(if (s.playing) "STOP" else "PLAY", Modifier.weight(1f), on = s.playing, ledColor = skin.positive, showLed = true, height = 38.dp) {
                if (s.playing) Native.stopTransport() else Native.play(s.scene)
            }
            HwButton("REC", on = s.rec, ledColor = skin.danger, showLed = true, height = 38.dp, pad = 8.dp) {
                s.rec = !s.rec; Native.setRecording(s.rec)
            }
            HwButton("LOOP", on = s.loopOn, ledColor = skin.secondary, height = 38.dp, pad = 9.dp) { s.toggleLoop() }
        }
        Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
            HwButton("-", Modifier.weight(1f), height = 36.dp) { setBpm(bpm - 1) }
            SevenSegmentBpm(bpm)
            HwButton("+", Modifier.weight(1f), height = 36.dp) { setBpm(bpm + 1) }
        }
        Row(horizontalArrangement = gap) {
            HwButton("UNDO", Modifier.weight(1f), enabled = canUndo, height = 30.dp, pad = 4.dp) { if (Native.undo()) s.rev++ }
            HwButton("REDO", Modifier.weight(1f), enabled = canRedo, height = 30.dp, pad = 4.dp) { if (Native.redo()) s.rev++ }
        }
        for (row in 0 until 2) Row(horizontalArrangement = gap) {
            for (col in 0 until 4) SceneTab(s, row * 4 + col, Modifier.weight(1f), all)
        }
        for (row in 0 until 3) Row(horizontalArrangement = gap) {
            for (col in 0 until 2) NavButton(s, row * 2 + col, Modifier.weight(1f))
        }
    }
}

@Composable
fun BottomNav(s: AppState) {
    val skin = LocalSkin.current
    Row(
        Modifier
            .fillMaxWidth()
            .background(skin.faceplate)
            .border(1.dp, skin.line)
            .padding(horizontal = 6.dp, vertical = 6.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        for (i in 0 until 6) NavButton(s, i, Modifier.weight(1f))
    }
}

// ------------------------------------------------------------------ DRUMS TAB (8x16 GRID ASSEMBLER + LAYERED DEPTH)

@Composable
fun DrumPad(s: AppState, i: Int, label: String, modifier: Modifier) {
    val skin = LocalSkin.current
    val vel by rememberUpdatedState(s.vel())
    var hit by remember { mutableStateOf(false) }
    val shape = RoundedCornerShape(if (skin.config.button == ButtonSkin.ALU_SWITCH) 4.dp else 9.dp)
    val selected = s.selPad == i
    val padColor = PAD_ROW_COLORS[i % PAD_ROW_COLORS.size]
    Box(
        modifier
            .height(62.dp)
            .clip(shape)
            .background(if (hit) skin.padActive else skin.padSurface)
            .border(if (selected) 2.dp else 1.2.dp, if (hit) skin.positive else if (selected) padColor else skin.line, shape)
            .pointerInput(i) {
                awaitEachGesture {
                    awaitFirstDown(requireUnconsumed = false)
                    Native.triggerPad(i, vel)
                    s.selPad = i
                    hit = true
                    waitForUpOrCancellation()
                    hit = false
                }
            }
            .padding(6.dp)
    ) {
        Box(
            Modifier
                .size(7.dp)
                .clip(CircleShape)
                .background(if (hit) skin.positive else if (selected) padColor else Color(0xFF6B4A4A))
                .align(Alignment.TopStart)
        )
        SilkLabel(label.uppercase(), color = skin.padInk, size = 11, modifier = Modifier.align(Alignment.BottomCenter))
    }
}

/** The bars of a groove. While LOOP is on, the open bar has the colour of the LOOP button: that one goes round. */
@Composable
fun BarPicker(bars: Int, current: Int, playingBar: Int, loop: Boolean, onPick: (Int) -> Unit) {
    val skin = LocalSkin.current
    if (bars <= 1) return
    for (first in 0 until bars step 8) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for (b in first until first + 8) {
                if (b < bars) {
                    HwButton(
                        text = if (bars > 8) "${b + 1}" else "B${b + 1}",
                        modifier = Modifier.weight(1f),
                        on = b == current || b == playingBar,
                        ledColor = if (loop && b == current) skin.secondary else if (b == playingBar) skin.positive else skin.primary,
                        height = 28.dp,
                        pad = 1.dp
                    ) { onPick(b) }
                } else if (bars > 8) {
                    Spacer(Modifier.weight(1f))
                }
            }
        }
    }
}

/**
 * Full 8x16 Drum Grid Assembler: all 8 drum tracks x 16 steps visible simultaneously.
 * Tap a row label to audition & select that track; tap any cell to toggle hit / accent / ratchet roll.
 */
@Composable
fun DrumGridAssembler(
    s: AppState,
    grid: ByteArray,
    bars: Int,
    bar: Int,
    jungle: Boolean,
    accent: Color
) {
    val skin = LocalSkin.current
    val rollLabel = when (s.drumRollMode) { 3 -> "2X"; 4 -> "3X"; 5 -> "4X"; else -> "ROLL" }
    ModulePanel(
        title = if (s.loopOn) "Bar ${bar + 1} of $bars goes round" else "Drum Grid 8x16 • Bar ${bar + 1}/$bars",
        accent = accent,
        trailing = {
            HwButton(rollLabel, on = s.drumRollMode > 0, ledColor = skin.secondary, height = 26.dp, pad = 6.dp) {
                s.drumRollMode = when (s.drumRollMode) { 0 -> 3; 3 -> 4; 4 -> 5; else -> 0 }
            }
            HwButton("ACC", on = s.accent, ledColor = skin.tertiary, height = 26.dp, pad = 6.dp) { s.accent = !s.accent }
        }
    ) {
        BarPicker(bars, bar, if (s.playing) s.step / 16 else -1, s.loopOn) { s.openBar(it) }

        // Beat ruler header (1..16)
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            SilkLabel("TRK", color = skin.muted, size = 8, modifier = Modifier.width(38.dp))
            for (stInBar in 0 until 16) {
                val st = bar * 16 + stInBar
                val isHead = s.playing && s.step == st
                val isBeat = stInBar % 4 == 0
                if (stInBar > 0 && isBeat) Spacer(Modifier.width(3.dp))
                Box(Modifier.weight(1f), contentAlignment = Alignment.Center) {
                    if (isHead) {
                        Box(Modifier.size(6.dp).clip(CircleShape).background(skin.positive))
                    } else if (isBeat) {
                        SilkLabel("${stInBar / 4 + 1}", color = skin.silk, size = 8, mono = true)
                    } else {
                        Box(Modifier.size(2.5.dp).clip(CircleShape).background(skin.muted.copy(alpha = 0.4f)))
                    }
                }
            }
        }

        val names = padNames(s, jungle)
        // 8 track rows x 16 steps
        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
            for (pad in 0 until 8) {
                val rowCol = PAD_ROW_COLORS[pad]
                val selected = s.selPad == pad
                val label = names[pad].first
                Row(
                    Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(5.dp))
                        .background(if (selected) rowCol.copy(alpha = 0.12f) else Color.Transparent)
                        .padding(vertical = 1.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    // Track label button: tap to audition & select
                    Row(
                        Modifier
                            .width(38.dp)
                            .height(32.dp)
                            .padding(end = 3.dp)
                            .clip(RoundedCornerShape(4.dp))
                            .background(if (selected) rowCol else skin.buttonOff)
                            .border(1.dp, if (selected) Color.White.copy(alpha = 0.7f) else rowCol.copy(alpha = 0.45f), RoundedCornerShape(4.dp))
                            .clickable {
                                s.selPad = pad
                                Native.triggerPad(pad, s.vel())
                            }
                            .padding(horizontal = 3.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.Center
                    ) {
                        SilkLabel(label.uppercase(), color = if (selected) skin.onAccentInk else skin.silk, size = 8, mono = true)
                    }

                    // 16 step cells
                    for (stInBar in 0 until 16) {
                        val st = bar * 16 + stInBar
                        val isBeat = stInBar % 4 == 0
                        if (stInBar > 0 && isBeat) Spacer(Modifier.width(3.dp))
                        val curV = grid[pad * 256 + st].toInt()
                        val isHead = s.playing && s.step == st
                        val beatGroupOdd = ((stInBar / 4) % 2) == 1
                        val emptyBg = if (beatGroupOdd) skin.recess else skin.recess.copy(alpha = 0.62f)
                        val cellBg = when {
                            curV >= 3 -> skin.secondary
                            curV == 2 -> rowCol
                            curV == 1 -> rowCol.copy(alpha = 0.74f)
                            else -> emptyBg
                        }
                        val cellShape = RoundedCornerShape(3.dp)
                        Box(
                            Modifier
                                .weight(1f)
                                .height(32.dp)
                                .padding(horizontal = 0.7.dp)
                                .clip(cellShape)
                                .background(cellBg)
                                .border(
                                    width = if (isHead) 1.5.dp else 0.7.dp,
                                    color = when {
                                        isHead -> skin.positive
                                        curV == 2 -> Color.White.copy(alpha = 0.85f)
                                        curV > 0 -> rowCol
                                        else -> skin.line.copy(alpha = 0.65f)
                                    },
                                    shape = cellShape
                                )
                                .clickable {
                                    s.selPad = pad
                                    if (s.drumRollMode > 0) {
                                        Native.setDrumStep(s.scene, pad, st, if (curV == s.drumRollMode) 0 else s.drumRollMode)
                                    } else {
                                        Native.toggleStep(s.scene, pad, st, s.accent)
                                    }
                                    s.rev++
                                },
                            contentAlignment = Alignment.Center
                        ) {
                            if (curV >= 3) {
                                SilkLabel("${curV - 1}", color = skin.onAccentInk, size = 8, mono = true)
                            } else if (curV == 2) {
                                Box(Modifier.align(Alignment.TopCenter).fillMaxWidth(0.65f).height(2.5.dp).background(Color.White))
                            }
                        }
                    }
                }
            }
        }
    }
}

/**
 * The drum track. NOTES (sound = false): the 8x16 grid, the pads to play and the big step buttons of one drum.
 * SOUND (sound = true): the kit and the selected pad, and on a second page the drum you build yourself or the break slicer.
 */
@Composable
fun DrumsTab(s: AppState, sound: Boolean) {
    val skin = LocalSkin.current
    val grid = remember(s.rev, s.scene) { Native.drumGrid(s.scene) }
    val bars = remember(s.rev, s.scene) { Native.sceneBars(s.scene) }
    val bar = s.drumBar.coerceIn(0, bars - 1)
    val drumEng = remember(s.rev) { Native.getParam(P.DRUM_ENGINE, 0).roundToInt().coerceIn(0, DRUM_ENGINE_NAMES.size - 1) }
    val padSynth = remember(s.rev, s.selPad) { Native.padIsSynth(s.selPad) }
    val padReal = remember(s.rev, s.selPad) { Native.getParam(P.PAD_SOUND, s.selPad) > 0.5f }
    val ownKit = remember(s.rev) { Native.ownPads() >= 4 }          // a kit from the library: the pads have sounds of their own
    val jungle = drumEng == 4
    val ownBreak = remember(s.rev) { Native.hasOwnBreak() }
    val revOn = remember(s.rev, s.selPad) { Native.getParam(P.PAD_REVERSE, s.selPad) > 0.5f }
    val peaks = remember(s.rev, s.selPad) { Native.padWave(s.selPad, 96) }
    val slice0 = remember(s.rev, s.selPad) { Native.getParam(P.PAD_SLICE_START, s.selPad) }
    val slice1 = remember(s.rev, s.selPad) { Native.getParam(P.PAD_SLICE_END, s.selPad) }
    val accent = if (jungle) skin.secondary else skin.primary
    val padLabel: (Int) -> String = { i -> if (jungle) "Slice ${i + 1}" else PAD_NAMES[i] }
    val names = padNames(s, jungle)
    fun bounce() {
        s.drumMsg = if (Native.resampleSceneToJungle(s.scene)) "" else "Nothing to bounce: the groove needs drum steps and must be shorter than 24 s."
        s.rev++
    }
    val rollLabel = when (s.drumRollMode) { 3 -> "ROLL 2X"; 4 -> "ROLL 3X"; 5 -> "ROLL 4X"; else -> "ROLL" }

    val padPicker: @Composable (Boolean) -> Unit = { audition ->
        Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            names.forEachIndexed { i, name ->
                HwButton(name.first, Modifier.weight(1f), on = s.selPad == i, ledColor = PAD_ROW_COLORS[i], height = 34.dp, pad = 1.dp) {
                    s.selPad = i
                    if (audition) Native.triggerPad(i, 2)
                }
            }
        }
    }

    val kitSelectorStrip: @Composable () -> Unit = {
        // the row scrolls to the kit in use
        val kitScroll = rememberScrollState()
        val kitXs = remember { IntArray(DRUM_ENGINE_NAMES.size) }
        LaunchedEffect(drumEng) {
            withFrameNanos { }
            val x = kitXs.getOrNull(drumEng) ?: return@LaunchedEffect
            if (x < kitScroll.value || x > kitScroll.value + kitScroll.viewportSize * 2 / 3) kitScroll.animateScrollTo((x - kitScroll.viewportSize / 4).coerceAtLeast(0))
        }
        Row(Modifier.horizontalScroll(kitScroll), horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            DRUM_ENGINE_NAMES.forEachIndexed { idx, nm ->
                HwButton(nm, Modifier.onGloballyPositioned { c -> kitXs[idx] = c.positionInParent().x.roundToInt() }, on = drumEng == idx && !ownKit, ledColor = if (idx == 4) skin.secondary else skin.primary, height = 34.dp, pad = 9.dp) {
                    if (drumEng != idx || ownKit) { Native.chooseKit(idx); s.drumMsg = ""; s.shelfLast = ""; s.rev++ }
                }
            }
        }
    }

    // ---- NOTES
    val padsPanel: @Composable () -> Unit = {
        ModulePanel(title = "Pads: play, or record with REC", accent = accent) {
            for (row in 0 until 2) Row(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                for (col in 0 until 4) DrumPad(s, row * 4 + col, names[row * 4 + col].second, Modifier.weight(1f))
            }
        }
    }
    val stepStripPanel: @Composable () -> Unit = {
        ModulePanel(
            title = "Steps of ${if (jungle) padLabel(s.selPad) else names[s.selPad].second}",
            accent = PAD_ROW_COLORS[s.selPad % 8],
            trailing = {
                HwButton(rollLabel, on = s.drumRollMode > 0, ledColor = skin.secondary, height = 26.dp, pad = 6.dp) {
                    s.drumRollMode = when (s.drumRollMode) { 0 -> 3; 3 -> 4; 4 -> 5; else -> 0 }
                }
                HwButton("ACCENT", on = s.accent, ledColor = skin.tertiary, height = 26.dp, pad = 6.dp) { s.accent = !s.accent }
            }
        ) {
            padPicker(false)
            BarPicker(bars, bar, if (s.playing) s.step / 16 else -1, s.loopOn) { s.openBar(it) }
            for (row in 0 until 2) Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                for (col in 0 until 8) {
                    val stInBar = row * 8 + col
                    val st = bar * 16 + stInBar
                    val curV = grid[s.selPad * 256 + st].toInt()
                    Tr808StepButton(
                        stepInBar = stInBar,
                        vel = curV,
                        playhead = s.playing && s.step == st,
                        modifier = Modifier.weight(1f)
                    ) {
                        if (s.drumRollMode > 0) {
                            Native.setDrumStep(s.scene, s.selPad, st, if (curV == s.drumRollMode) 0 else s.drumRollMode)
                        } else {
                            Native.toggleStep(s.scene, s.selPad, st, s.accent)
                        }
                        s.rev++
                    }
                }
            }
        }
    }

    // ---- SOUND, page 1: the kit and the pad
    val kitPanel: @Composable () -> Unit = {
        val fromShelf = if (ownKit) s.library.firstOrNull { it.kind == "drumkit" && it.path == s.shelfLast }?.name?.substringAfter(" - ") else null
        ModulePanel(title = if (jungle) "Kit: Break Slicer" else if (ownKit) "Kit: ${fromShelf ?: "pads with their own sounds"}" else "Kit: ${DRUM_ENGINE_NAMES[drumEng]}", accent = accent) {
            kitSelectorStrip()
            if (jungle) {
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
                    HwButton("BUILT-IN", Modifier.weight(1f), on = !ownBreak, ledColor = skin.secondary, height = 36.dp, pad = 2.dp) {
                        if (ownBreak) { Native.setDrumEngine(4); s.drumMsg = ""; s.rev++ }
                    }
                    HwButton("LOAD WAV", Modifier.weight(1f), ledColor = skin.secondary, height = 36.dp, pad = 2.dp) { s.onLoadBreak() }
                    HwButton("BOUNCE ${SCENE_NAMES[s.scene]}", Modifier.weight(1f), ledColor = skin.tertiary, height = 36.dp, pad = 2.dp) { bounce() }
                }
            } else {
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                    RotaryKnob(s, "Hardness", P.KIT_HARDNESS, 0, 0f, 1f, Modifier.weight(1f), capColor = Color(0xFF422A1A)) { pct(it) }
                    HwButton("BOUNCE LOOP TO SLICER", Modifier.weight(1f), ledColor = skin.secondary, height = 46.dp, pad = 2.dp) { bounce() }
                }
            }
            if (s.drumMsg.isNotEmpty()) SilkLabel(s.drumMsg, color = skin.tertiary, size = 10, bold = false)
        }
    }
    val padTonePanel: @Composable () -> Unit = {
        ModulePanel(title = "Pad: ${padLabel(s.selPad)}", accent = PAD_ROW_COLORS[s.selPad % 8]) {
            padPicker(true)
            WaveformDisplay(peaks, slice0, slice1, accent, Modifier.fillMaxWidth())
            if (!jungle) PadSound(s, padLabel(s.selPad).uppercase(), PAD_ROW_COLORS[s.selPad % 8])
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                RotaryKnob(s, "Volume", P.PAD_VOL, s.selPad, 0f, 1f, Modifier.weight(1f)) { pct(it) }
                RotaryKnob(s, "Pitch", P.PAD_PITCH, s.selPad, -12f, 12f, Modifier.weight(1f)) { signed(it, "st") }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                RotaryKnob(s, "Decay", P.PAD_DECAY, s.selPad, 0.03f, if (padReal) 2f else 1.5f, Modifier.weight(1f)) { if (padReal && it > 1.985f) "RINGS OUT" else secs(it) }
                RotaryKnob(s, "Pan", P.PAD_PAN, s.selPad, -1f, 1f, Modifier.weight(1f)) {
                    if (it < -0.02f) "L${(it * -100).roundToInt()}" else if (it > 0.02f) "R${(it * 100).roundToInt()}" else "CTR"
                }
            }
            if (!jungle) Choice(s, "Choke", P.PAD_CHOKE, s.selPad, listOf("Off", "Grp 1", "Grp 2"), accent = skin.primary)
        }
    }

    // ---- SOUND, page 2: slice the break, or build the pad's drum from scratch
    val slicerPanel: @Composable () -> Unit = {
        ModulePanel(title = "Slice: ${padLabel(s.selPad)}", accent = accent) {
            padPicker(true)
            WaveformDisplay(peaks, slice0, slice1, accent, Modifier.fillMaxWidth())
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                RotaryKnob(s, "Slice start", P.PAD_SLICE_START, s.selPad, 0f, 0.95f, Modifier.weight(1f), capColor = Color(0xFF1F3847)) { pct(it) }
                RotaryKnob(s, "Slice end", P.PAD_SLICE_END, s.selPad, 0.05f, 1f, Modifier.weight(1f), capColor = Color(0xFF1F3847)) { pct(it) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                HwButton(if (revOn) "REVERSE ON" else "REVERSE", Modifier.weight(1f), on = revOn, ledColor = skin.secondary, showLed = true, height = 36.dp) {
                    Native.beginEdit(); Native.setParam(P.PAD_REVERSE, s.selPad, if (revOn) 0f else 1f); s.rev++
                }
                HwButton("WRITE BREAK", Modifier.weight(1f), ledColor = skin.secondary, height = 36.dp) {
                    Native.writeBreakPattern(s.scene); s.rev++
                }
            }
        }
        ModulePanel(title = "The whole break", accent = accent) {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                RotaryKnob(s, "Repitch", P.JUNGLE_PITCH, 0, -12f, 12f, Modifier.weight(1f), capColor = Color(0xFF1F3847)) { signed(it, "st") }
                RotaryKnob(s, "Tight", P.JUNGLE_TIGHT, 0, 0.08f, 1.5f, Modifier.weight(1f), capColor = Color(0xFF1F3847)) { secs(it) }
            }
            RotaryKnob(s, "Crunch", P.JUNGLE_CRUNCH, 0, 0f, 1f, Modifier.fillMaxWidth(), capColor = Color(0xFF1F3847)) { pct(it) }
        }
    }
    val drumSynthPanel: @Composable () -> Unit = {
        val pad = s.selPad
        ModulePanel(
            title = "Build ${padLabel(pad)} from scratch",
            accent = skin.tertiary,
            trailing = {
                HwButton(if (padSynth || padReal) "USE KIT SOUND" else "KIT SOUND", enabled = padSynth || padReal, ledColor = skin.primary, height = 26.dp, pad = 8.dp) {
                    Native.clearCustomPad(pad); s.rev++; Native.triggerPad(pad, 2)
                }
            }
        ) {
            padPicker(true)
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel("START", size = 9, modifier = Modifier.width(38.dp))
                DSYN_TEMPLATES.forEachIndexed { idx, nm ->
                    HwButton(nm, ledColor = skin.primary, height = 32.dp, pad = 9.dp) { Native.applyDrumSynthTemplate(pad, idx); s.rev++ }
                }
            }
            val dk: @Composable (String, Int, Float, Float, Modifier, Color, (Float) -> String) -> Unit = { label, id, lo, hi, m, cap, f ->
                val v = remember(s.rev, id, pad) { Native.getParam(id, pad) }
                Knob(label, v, lo, hi, m, capColor = cap, fmt = f,
                    onStart = { Native.beginEdit() },
                    onChange = { Native.setParam(id, pad, it) },
                    onEnd = { s.rev++; Native.triggerPad(pad, 2) })
            }
            val grey = Color(0xFF323640); val blue = Color(0xFF1F3847); val brown = Color(0xFF422A1A)
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                dk("Pitch", P.DSYN_FREQ, 25f, 1200f, Modifier.weight(1f), grey) { "${it.roundToInt()}Hz" }
                dk("Drop", P.DSYN_DROP, 0f, 600f, Modifier.weight(1f), grey) { "${it.roundToInt()}Hz" }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                dk("Drop time", P.DSYN_PDEC, 0.005f, 0.30f, Modifier.weight(1f), grey) { "${(it * 1000).roundToInt()}ms" }
                dk("Length", P.DSYN_LEN, 0.05f, 1.5f, Modifier.weight(1f), grey) { secs(it) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                dk("Tone", P.DSYN_TONE, 0f, 1f, Modifier.weight(1f), grey) { pct(it) }
                dk("Noise", P.DSYN_NOISE, 0f, 1f, Modifier.weight(1f), grey) { pct(it) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                dk("Noise colour", P.DSYN_NFREQ, 300f, 10000f, Modifier.weight(1f), grey) { "${it.roundToInt()}" }
                dk("Click", P.DSYN_CLICK, 0f, 1f, Modifier.weight(1f), grey) { pct(it) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                dk("FM", P.DSYN_FM, 0f, 8f, Modifier.weight(1f), blue) { "${(it * 10).roundToInt() / 10f}" }
                dk("FM ratio", P.DSYN_FMRATIO, 0.5f, 8f, Modifier.weight(1f), blue) { "${(it * 10).roundToInt() / 10f}x" }
            }
            dk("Drive", P.DSYN_DRIVE, 0f, 1f, Modifier.fillMaxWidth(), brown) { pct(it) }
            SilkLabel(if (padSynth) "This pad plays its own synthesized drum. It stays when you change the kit." else "This pad plays ${if (padReal) "a real drum" else "the kit's sound"}. Pick a start or move a control to synthesize it.", color = skin.muted, size = 9, bold = false)
        }
    }

    if (!sound) {
        val pages: @Composable () -> Unit = {
            LayerSwitcher(layers = listOf("STEPS AND PADS", "GROOVES"), selected = if (s.groovePicker) 1 else 0, accent = accent, onSelect = { s.groovePicker = it == 1 })
        }
        if (s.wide) {
            Panes(s, left = { pages(); if (s.groovePicker) TrackGrooves(s) else { padsPanel(); stepStripPanel() } }, right = { DrumGridAssembler(s, grid, bars, bar, jungle, accent) })
        } else {
            Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                pages()
                if (s.groovePicker) {
                    TrackGrooves(s)
                } else {
                    DrumGridAssembler(s, grid, bars, bar, jungle, accent)
                    padsPanel()
                    stepStripPanel()
                }
            }
        }
    } else {
        // the page that builds a drum opens by itself when a test asks for it
        val page = if (s.showDrumSynth) 1 else s.drumSoundPage.coerceIn(0, 1)
        if (s.wide) {
            Panes(s, left = { kitPanel(); SoundShelf(s, "drumkit"); padTonePanel() }, right = { if (jungle) slicerPanel() else drumSynthPanel() })
        } else {
            Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                LayerSwitcher(
                    layers = listOf("KIT AND PAD", if (jungle) "SLICE THE BREAK" else "BUILD A DRUM"),
                    selected = page,
                    accent = accent,
                    onSelect = { idx -> s.drumSoundPage = idx; s.showDrumSynth = false }
                )
                if (page == 0) { kitPanel(); SoundShelf(s, "drumkit"); padTonePanel() } else if (jungle) slicerPanel() else drumSynthPanel()
            }
        }
    }
}

// ------------------------------------------------------------------ SYNTH TAB (LAYERED DEPTH + HIGH-ALPHA GHOST PIANO ROLL)

@Composable
fun ScalePad(s: AppState, deg: Int, modifier: Modifier) {
    val skin = LocalSkin.current
    val vel by rememberUpdatedState(s.vel())
    val synth by rememberUpdatedState(s.synth)
    val degState by rememberUpdatedState(deg)
    val name = remember(s.rev, s.synth, deg) { noteName(Native.degreeMidi(s.synth, deg)) }
    var held by remember { mutableStateOf(false) }
    val shape = RoundedCornerShape(if (skin.config.button == ButtonSkin.ALU_SWITCH) 4.dp else 9.dp)
    Box(
        modifier
            .height(70.dp)
            .clip(shape)
            .background(if (held) skin.secondary else skin.padSurface)
            .border(1.5.dp, if (held) Color.White else skin.line, shape)
            .pointerInput(Unit) {
                awaitEachGesture {
                    awaitFirstDown(requireUnconsumed = false)
                    val track = synth
                    val d = degState
                    Native.noteOn(track, d, vel)
                    held = true
                    waitForUpOrCancellation()
                    Native.noteOff(track, d)
                    held = false
                }
            },
        contentAlignment = Alignment.Center
    ) {
        SilkLabel(name, color = if (held) skin.onAccentInk else skin.padInk, size = 12, mono = true)
    }
}

private data class GhostCellHit(
    val color: Color,
    val tag: String,
    val exactOctave: Boolean,
    val octDir: Int, // -1 below, 0 exact, +1 above
    val isStart: Boolean
)

/**
 * Ghost-Layered Piano Roll: overlays active synth notes on top of high-alpha ghost notes
 * from all other enabled synths (with octave-offset indicators) AND drum Kick/Snare/Hat rhythm guides.
 */
/** The note lengths the piano roll offers, in sixteenths. */
val NOTE_LENGTHS = listOf("1/16" to 1, "1/8" to 2, "1/4" to 4, "1/2" to 8, "1 BAR" to 16)

/** The note on this pitch that sounds at step `st`: its place in the list Native.notes() gives (5 numbers a note), or -1. */
fun noteAt(notes: IntArray, st: Int, deg: Int): Int {
    var k = 0
    while (k + 4 < notes.size) {
        if (notes[k + 1] == deg && st >= notes[k] && st < notes[k] + notes[k + 2].coerceAtLeast(1)) return k
        k += 5
    }
    return -1
}

@Composable
fun GhostPianoRoll(
    s: AppState,
    bars: Int,
    page: Int,
    degOffset: Int,
    activeSynths: Int
) {
    val skin = LocalSkin.current
    val notes = remember(s.rev, s.scene, s.synth) { Native.notes(s.scene, s.synth) }
    val drumGrid = remember(s.rev, s.scene) { Native.drumGrid(s.scene) }
    val otherNotes = remember(s.rev, s.scene, s.synth, activeSynths) {
        (0 until activeSynths).filter { it != s.synth }.associateWith { Native.notes(s.scene, it) }
    }
    val rowMidis = remember(s.rev, s.synth, degOffset) {
        (0..7).map { i -> Native.degreeMidi(s.synth, degOffset + i) }
    }
    val activeColor = SYNTH_GHOST_COLORS[s.synth % SYNTH_GHOST_COLORS.size]

    // Ghost Layer Controls Bar
    Row(
        Modifier
            .fillMaxWidth()
            .horizontalScroll(rememberScrollState()),
        horizontalArrangement = Arrangement.spacedBy(4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        SilkLabel("GHOST", color = skin.muted, size = 8, mono = true)
        HwButton(
            text = "DRM",
            on = s.ghostDrums && s.ghostAlpha > 0.01f,
            ledColor = skin.primary,
            height = 24.dp,
            pad = 6.dp
        ) { s.ghostDrums = !s.ghostDrums }

        for (other in 0 until activeSynths) {
            if (other == s.synth) continue
            val bit = 1 shl other
            val on = (s.ghostSynthMask and bit) != 0 && s.ghostAlpha > 0.01f
            HwButton(
                text = SYNTH_SHORT[other],
                on = on,
                ledColor = SYNTH_GHOST_COLORS[other],
                height = 24.dp,
                pad = 6.dp
            ) { s.ghostSynthMask = s.ghostSynthMask xor bit }
        }

        val alphaText = if (s.ghostAlpha < 0.05f) "OFF" else "${(s.ghostAlpha * 100).roundToInt()}%"
        HwButton(
            text = "ALPHA $alphaText",
            on = s.ghostAlpha > 0.05f,
            ledColor = skin.tertiary,
            height = 24.dp,
            pad = 6.dp
        ) {
            s.ghostAlpha = when {
                s.ghostAlpha >= 0.75f -> 0.35f
                s.ghostAlpha >= 0.55f -> 0.80f
                s.ghostAlpha >= 0.25f -> 0f
                else -> 0.60f
            }
        }
    }

    // Half-bar page selector
    Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (pg in 0 until bars * 2) {
            val playingHere = s.playing && s.step / 8 == pg
            val goesRound = s.loopOn && pg / 2 == page / 2          // both halves of the bar are in the loop
            HwButton(
                "${pg / 2 + 1}" + (if (pg % 2 == 0) "a" else "b"),
                modifier = if (goesRound && pg != page) Modifier.border(1.5.dp, skin.secondary, RoundedCornerShape(skin.buttonRadius)) else Modifier,
                on = pg == page || playingHere,
                ledColor = if (goesRound && pg == page) skin.secondary else if (playingHere) skin.positive else skin.primary,
                height = 27.dp,
                pad = 7.dp
            ) { s.openPage(pg) }
        }
    }

    // How long a new note is. (Any note can also be stretched with a finger, see below.)
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        SilkLabel("LENGTH", color = skin.muted, size = 8, mono = true, modifier = Modifier.width(44.dp))
        for (choice in NOTE_LENGTHS) {
            HwButton(choice.first, Modifier.weight(1f), on = s.noteLen == choice.second, ledColor = activeColor, height = 30.dp, pad = 1.dp) { s.noteLen = choice.second }
        }
    }

    // 8 rows x 8 steps. A row is one surface: a tap on an empty step writes a note of the chosen length, a tap on a
    // note removes it, and a finger dragged sideways from a note (or from an empty step) sets how long it is held.
    val notesNow = rememberUpdatedState(notes)
    val totalSteps = bars * 16
    DisposableEffect(Unit) {
        onDispose { if (s.noteDrag) { s.noteDrag = false; Native.endBatch() } }
    }
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        for (i in 7 downTo 0) {
            val deg = degOffset + i
            val rowMidi = rowMidis[i]
            val name = noteName(rowMidi)
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel(name, color = skin.silk, size = 9, mono = true, modifier = Modifier.width(30.dp))
                Box(
                    Modifier
                        .weight(1f)
                        .height(30.dp)
                        .pointerInput(s.scene, s.synth, deg, page, totalSteps) {
                            detectTapGestures { off ->
                                val st = page * 8 + (off.x / size.width * 8f).toInt().coerceIn(0, 7)
                                val arr = notesNow.value
                                val k = noteAt(arr, st, deg)
                                if (k >= 0) {
                                    // on a note: it goes (with SLIDE on, its glide is switched instead)
                                    Native.toggleNote(s.scene, s.synth, arr[k], deg, s.accent, s.slide)
                                } else {
                                    val len = s.noteLen.coerceIn(1, (totalSteps - st).coerceAtLeast(1))
                                    Native.beginBatch()
                                    val added = Native.toggleNote(s.scene, s.synth, st, deg, s.accent, s.slide)
                                    if (added && len > 1) Native.putNote(s.scene, s.synth, st, deg, len, s.accent)
                                    Native.endBatch()
                                    if (added && !s.slide) { Native.noteOn(s.synth, deg, s.vel()); Native.noteOff(s.synth, deg) }
                                }
                                s.rev++
                            }
                        }
                        .pointerInput(s.scene, s.synth, deg, page, totalSteps) {
                            var anchor = -1          // the step the stretched note starts on
                            var x = 0f
                            var last = 0
                            detectHorizontalDragGestures(
                                onDragStart = { off ->
                                    val st = page * 8 + (off.x / size.width * 8f).toInt().coerceIn(0, 7)
                                    val arr = notesNow.value
                                    val k = noteAt(arr, st, deg)
                                    if (s.noteDrag) Native.endBatch()
                                    Native.beginBatch(); s.noteDrag = true
                                    if (k >= 0) {
                                        anchor = arr[k]
                                    } else {
                                        anchor = st
                                        Native.putNote(s.scene, s.synth, st, deg, 1, s.accent)
                                    }
                                    x = off.x; last = 0
                                    s.rev++
                                },
                                onDragEnd = { if (s.noteDrag) { s.noteDrag = false; Native.endBatch() }; anchor = -1; s.rev++ },
                                onDragCancel = { if (s.noteDrag) { s.noteDrag = false; Native.endBatch() }; anchor = -1; s.rev++ },
                                onHorizontalDrag = { change, dx ->
                                    change.consume()
                                    x += dx
                                    if (anchor >= 0) {
                                        val st = page * 8 + (x / size.width * 8f).toInt().coerceIn(0, 7)
                                        val len = (st - anchor + 1).coerceIn(1, (totalSteps - anchor).coerceAtLeast(1))
                                        if (len != last) {
                                            last = len
                                            Native.putNote(s.scene, s.synth, anchor, deg, len, false)
                                            s.rev++
                                        }
                                    }
                                }
                            )
                        }
                ) {
                    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                        for (col in 0 until 8) {
                            val st = page * 8 + col
                            val isBeat = col % 4 == 0
                            val playhead = s.playing && s.step == st

                            // High-alpha ghost note lookup across enabled other synths
                            var ghostHit: GhostCellHit? = null
                            if (s.ghostAlpha > 0.05f) {
                                for ((other, arr) in otherNotes) {
                                    if ((s.ghostSynthMask and (1 shl other)) == 0) continue
                                    var idx = 0
                                    while (idx + 4 < arr.size) {
                                        val nSt = arr[idx]
                                        val nDeg = arr[idx + 1]
                                        val nLen = arr[idx + 2].coerceAtLeast(1)
                                        if (st >= nSt && st < nSt + nLen) {
                                            val otherMidi = Native.degreeMidi(other, nDeg)
                                            val exact = otherMidi == rowMidi
                                            val samePitchClass = ((otherMidi - rowMidi) % 12) == 0
                                            if (exact || (samePitchClass && ghostHit == null)) {
                                                val dir = if (exact) 0 else if (otherMidi > rowMidi) 1 else -1
                                                ghostHit = GhostCellHit(
                                                    color = SYNTH_GHOST_COLORS[other],
                                                    tag = SYNTH_TAG[other],
                                                    exactOctave = exact,
                                                    octDir = dir,
                                                    isStart = (st == nSt)
                                                )
                                                if (exact) break
                                            }
                                        }
                                        idx += 5
                                    }
                                    if (ghostHit?.exactOctave == true) break
                                }
                            }

                            // Drum beat column background guide (Kick / Snare pocket)
                            val drumKick = s.ghostDrums && s.ghostAlpha > 0.05f && drumGrid[0 * 256 + st].toInt() > 0
                            val drumSnare = s.ghostDrums && s.ghostAlpha > 0.05f && (drumGrid[1 * 256 + st].toInt() > 0 || drumGrid[2 * 256 + st].toInt() > 0)
                            val baseBg = when {
                                drumKick -> PAD_ROW_COLORS[0].copy(alpha = (s.ghostAlpha * 0.24f).coerceIn(0.06f, 0.24f))
                                drumSnare -> PAD_ROW_COLORS[1].copy(alpha = (s.ghostAlpha * 0.20f).coerceIn(0.05f, 0.20f))
                                else -> skin.recess
                            }

                            val cellShape = RoundedCornerShape(5.dp)
                            Box(
                                Modifier
                                    .weight(1f)
                                    .fillMaxHeight()
                                    .clip(cellShape)
                                    .background(baseBg)
                                    .border(
                                        width = if (playhead) 2.dp else 1.dp,
                                        color = when {
                                            playhead -> skin.positive
                                            isBeat -> skin.line.copy(alpha = 0.95f)
                                            else -> skin.line.copy(alpha = 0.55f)
                                        },
                                        shape = cellShape
                                    )
                            ) {
                                // Ghost note layer (the track's own notes are drawn over it)
                                val g = ghostHit
                                if (g != null) {
                                    val gAlpha = if (g.exactOctave) s.ghostAlpha else (s.ghostAlpha * 0.52f)
                                    Box(
                                        Modifier
                                            .fillMaxSize()
                                            .padding(if (g.exactOctave) 1.5.dp else 3.dp)
                                            .clip(RoundedCornerShape(3.5.dp))
                                            .background(g.color.copy(alpha = gAlpha))
                                            .border(1.dp, g.color.copy(alpha = (s.ghostAlpha + 0.2f).coerceAtMost(1f)), RoundedCornerShape(3.5.dp)),
                                        contentAlignment = Alignment.Center
                                    ) {
                                        if (g.isStart) {
                                            val arrow = when {
                                                g.octDir > 0 -> "^"
                                                g.octDir < 0 -> "v"
                                                else -> ""
                                            }
                                            SilkLabel("${g.tag}$arrow", color = Color.White, size = 8, mono = true)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // The track's own notes: one bar from where a note starts to where it ends, however long it is.
                    Canvas(Modifier.fillMaxSize()) {
                        val gap = 3.dp.toPx()
                        val cw = (size.width - gap * 7f) / 8f
                        val first = page * 8
                        val edge = 1.2.dp.toPx()
                        val radius = CornerRadius(5.dp.toPx())
                        var k = 0
                        while (k + 4 < notes.size) {
                            val start = notes[k]
                            val end = start + notes[k + 2].coerceAtLeast(1)          // one past its last step
                            if (notes[k + 1] == deg && end > first && start < first + 8) {
                                val a = maxOf(start, first) - first
                                val b = minOf(end, first + 8) - first
                                val x0 = a * (cw + gap)
                                val x1 = b * (cw + gap) - gap
                                val loud = notes[k + 3] == 2
                                drawRoundRect(if (loud) activeColor else activeColor.copy(alpha = 0.82f), topLeft = Offset(x0, 0f), size = Size(x1 - x0, size.height), cornerRadius = radius)
                                drawRoundRect(if (loud) Color.White else activeColor, topLeft = Offset(x0 + edge / 2f, edge / 2f), size = Size(x1 - x0 - edge, size.height - edge), cornerRadius = radius, style = Stroke(edge))
                                if ((notes[k + 4] and 1) != 0 && start >= first) drawRect(HwYellow, topLeft = Offset(x0, 0f), size = Size(5.dp.toPx(), size.height))
                                val ink = Color(0xB3000000)
                                val mid = size.height / 2f
                                val tick = size.height * 0.2f
                                if (end > first + 8) {
                                    // it goes on beyond this half bar: an arrow at the right edge
                                    drawLine(ink, Offset(x1 - 9.dp.toPx(), mid - tick), Offset(x1 - 4.dp.toPx(), mid), strokeWidth = 2.dp.toPx())
                                    drawLine(ink, Offset(x1 - 4.dp.toPx(), mid), Offset(x1 - 9.dp.toPx(), mid + tick), strokeWidth = 2.dp.toPx())
                                } else {
                                    // its end: a grip to drag
                                    drawLine(ink, Offset(x1 - 5.dp.toPx(), mid - tick), Offset(x1 - 5.dp.toPx(), mid + tick), strokeWidth = 1.5.dp.toPx())
                                    drawLine(ink, Offset(x1 - 8.5.dp.toPx(), mid - tick), Offset(x1 - 8.5.dp.toPx(), mid + tick), strokeWidth = 1.5.dp.toPx())
                                }
                                if (start < first) {
                                    // it began before this half bar
                                    drawLine(ink, Offset(x0 + 9.dp.toPx(), mid - tick), Offset(x0 + 4.dp.toPx(), mid), strokeWidth = 2.dp.toPx())
                                    drawLine(ink, Offset(x0 + 4.dp.toPx(), mid), Offset(x0 + 9.dp.toPx(), mid + tick), strokeWidth = 2.dp.toPx())
                                }
                            }
                            k += 5
                        }
                    }
                }
            }
        }

        // Synchronized Drum Rhythm Footer Strip (Kick / Snare / Hat pocket markers)
        if (s.ghostDrums && s.ghostAlpha > 0.05f) {
            Row(
                Modifier.fillMaxWidth().padding(top = 2.dp),
                horizontalArrangement = Arrangement.spacedBy(3.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                SilkLabel("DRM", color = skin.primary, size = 8, mono = true, modifier = Modifier.width(30.dp))
                for (col in 0 until 8) {
                    val st = page * 8 + col
                    val kick = drumGrid[0 * 256 + st].toInt() > 0
                    val snare = drumGrid[1 * 256 + st].toInt() > 0 || drumGrid[2 * 256 + st].toInt() > 0
                    val hat = drumGrid[3 * 256 + st].toInt() > 0 || drumGrid[4 * 256 + st].toInt() > 0
                    val playhead = s.playing && s.step == st
                    Row(
                        Modifier
                            .weight(1f)
                            .height(18.dp)
                            .clip(RoundedCornerShape(4.dp))
                            .background(skin.recess)
                            .border(1.dp, if (playhead) skin.positive else skin.line.copy(alpha = 0.6f), RoundedCornerShape(4.dp)),
                        horizontalArrangement = Arrangement.spacedBy(2.dp, Alignment.CenterHorizontally),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        if (kick) Box(Modifier.size(7.dp).clip(CircleShape).background(PAD_ROW_COLORS[0].copy(alpha = (s.ghostAlpha + 0.3f).coerceAtMost(1f))))
                        if (snare) Box(Modifier.size(7.dp).clip(CircleShape).background(PAD_ROW_COLORS[1].copy(alpha = (s.ghostAlpha + 0.3f).coerceAtMost(1f))))
                        if (hat) Box(Modifier.size(5.dp).clip(CircleShape).background(PAD_ROW_COLORS[3].copy(alpha = (s.ghostAlpha + 0.25f).coerceAtMost(1f))))
                    }
                }
            }
        }
    }
}

/** NOTES of a synth track: pads to play, or the piano roll to write. Its sound is on the SOUND screen. */
@Composable
fun SynthNotes(s: AppState) {
    val skin = LocalSkin.current
    val bars = remember(s.rev, s.scene) { Native.sceneBars(s.scene) }
    val page = s.rollPage.coerceIn(0, bars * 2 - 1)
    val degOffset = remember(s.rev, s.synth, s.inputOctave[s.synth]) { s.degreeOffset(s.synth) }
    val octVal = s.inputOctave[s.synth]
    val activeSynths = remember(s.rev) { Native.getParam(P.ACTIVE_SYNTHS, 0).roundToInt().coerceIn(2, 4) }
    val chord = remember(s.rev, s.synth) { Native.getParam(P.SYN_CHORD, s.synth) > 0.5f }

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        LayerSwitcher(
            layers = listOf("PADS", "PIANO ROLL", "GROOVES"),
            selected = if (s.groovePicker) 2 else if (s.rollMode) 1 else 0,
            accent = SYNTH_GHOST_COLORS[s.synth % 4],
            onSelect = { s.groovePicker = it == 2; if (it < 2) { s.rollMode = it == 1; if (it == 0) s.slide = false } }
        )
        if (s.groovePicker) {
            TrackGrooves(s)
        } else ModulePanel(
            title = "${TRACK_NAMES[s.synth + 1]}: " + (if (s.rollMode) "write" else "play") + "  •  octave ${if (octVal >= 0) "+$octVal" else "$octVal"}",
            accent = SYNTH_GHOST_COLORS[s.synth % 4],
            trailing = {
                HwButton("OCT-", enabled = octVal > -2, height = 28.dp, pad = 7.dp) { s.inputOctave[s.synth] = (octVal - 1).coerceIn(-2, 2) }
                HwButton("OCT+", enabled = octVal < 2, height = 28.dp, pad = 7.dp) { s.inputOctave[s.synth] = (octVal + 1).coerceIn(-2, 2) }
            }
        ) {
            if (!s.rollMode) {
                for (row in 1 downTo 0) Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    for (col in 0 until 4) ScalePad(s, degOffset + row * 4 + col, Modifier.weight(1f))
                }
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    HwButton(if (chord) "CHORDS: ON (three notes a pad)" else "CHORDS: OFF", Modifier.weight(2f), on = chord, ledColor = skin.tertiary, height = 34.dp, pad = 2.dp) {
                        Native.beginEdit(); Native.setParam(P.SYN_CHORD, s.synth, if (chord) 0f else 1f); s.rev++
                    }
                    HwButton("ACCENT", Modifier.weight(1f), on = s.accent, ledColor = skin.primary, height = 34.dp, pad = 2.dp) { s.accent = !s.accent }
                }
                SilkLabel("Press REC and PLAY, then play: your notes are written into groove ${SCENE_NAMES[s.scene]}.", color = skin.muted, size = 9, bold = false)
            } else {
                GhostPianoRoll(s, bars, page, degOffset, activeSynths)
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    HwButton("ACCENT", Modifier.weight(1f), on = s.accent, ledColor = skin.primary, height = 34.dp, pad = 2.dp) { s.accent = !s.accent }
                    HwButton(if (s.slide) "SLIDE: ON (tap a note)" else "SLIDE", Modifier.weight(1.6f), on = s.slide, ledColor = skin.tertiary, height = 34.dp, pad = 2.dp) { s.slide = !s.slide }
                }
                Prose("A tap writes a note as long as LENGTH says. Drag sideways on a note to hold it longer or shorter. A tap on a note removes it.", lines = 3)
            }
        }
    }
}

// ------------------------------------------------------------------ FX & MASTER TAB (GUITAR PEDALBOARD CHAIN)

/** MIX: every track's level in one place and the master; on its second page the three LFOs, together. */
@Composable
fun MixTab(s: AppState) {
    val skin = LocalSkin.current
    val activeTracks = 1 + remember(s.rev) { Native.getParam(P.ACTIVE_SYNTHS, 0).roundToInt().coerceIn(2, 4) }
    val levels: @Composable () -> Unit = {
        ModulePanel("Mixer", accent = skin.positive) {
            for (t in 0 until activeTracks) {
                val mute = remember(s.rev, t) { Native.getParam(P.FX_MUTE, t) > 0.5f }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                    RotaryKnob(s, TRACK_NAMES[t], P.FX_LEVEL, t, 0f, 1f, Modifier.weight(1f)) { pct(it) }
                    HwButton(if (mute) "MUTED" else "MUTE", Modifier.width(76.dp), on = mute, ledColor = skin.danger, height = 40.dp, pad = 2.dp) {
                        Native.beginEdit(); Native.setParam(P.FX_MUTE, t, if (mute) 0f else 1f); s.rev++
                    }
                }
            }
        }
        ModulePanel("Master", accent = skin.primary) {
            RotaryKnob(s, "Master", P.MASTER, 0, 0f, 1f, Modifier.fillMaxWidth()) { pct(it) }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                RotaryKnob(s, "Swing", P.SWING, 0, 0f, 0.5f, Modifier.weight(1f)) { if (it < 0.005f) "STRAIGHT" else "${(50 + it * 50).roundToInt()}%" }
                RotaryKnob(s, "Delay feedback", P.DELAY_FB, 0, 0f, 0.8f, Modifier.weight(1f)) { pct(it) }
            }
            AnalogVuMeter(s.peakL, s.peakR)
        }
    }
    if (s.wide) {
        Panes(s, left = { levels() }, right = { LfoPanel(s) })
    } else {
        val page = s.mixPage.coerceIn(0, 1)
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            LayerSwitcher(layers = listOf("LEVELS", "THREE LFOs"), selected = page, accent = if (page == 0) skin.positive else skin.secondary, onSelect = { s.mixPage = it })
            if (page == 0) levels() else LfoPanel(s)
        }
    }
}

// ------------------------------------------------------------------ SONG TAB

@Composable
fun SongTab(s: AppState) {
    val skin = LocalSkin.current
    val chain = remember(s.rev) { Native.chain() }
    val bars = remember(s.rev, s.scene) { Native.sceneBars(s.scene) }

    val activeTracks = 1 + remember(s.rev) { Native.getParam(P.ACTIVE_SYNTHS, 0).roundToInt().coerceIn(2, 4) }
    val selPos = s.selChainPos.coerceIn(0, (chain.size - 1).coerceAtLeast(0))
    val autoTrk = s.selAutoTrack.coerceIn(0, activeTracks - 1)
    val autoLn = s.selAutoLane.coerceIn(0, 2)
    val autoData = remember(s.rev, selPos, autoTrk) { Native.chainAuto(selPos, autoTrk) }
    val curPid = autoData.getOrElse(autoLn * 3) { -1f }.roundToInt()
    val curStart = autoData.getOrElse(autoLn * 3 + 1) { 0f }
    val curEnd = autoData.getOrElse(autoLn * 3 + 2) { 0f }

    val quick = if (autoTrk == 0) AUTO_QUICK_DRUMS else AUTO_QUICK_SYNTH
    val laneIds = (0 until 3).map { autoData.getOrElse(it * 3) { -1f }.roundToInt() }

    Panes(s, left = {
        ModulePanel(
            title = "Song: the order the grooves play in",
            accent = skin.positive,
            trailing = {
                HwButton(if (s.songMode) "SONG ON" else "SONG OFF", on = s.songMode, ledColor = skin.positive, showLed = true, height = 28.dp) {
                    s.switchSong(!s.songMode)
                    if (s.playing) Native.play(s.scene)
                }
            }
        ) {
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                chain.forEachIndexed { pos, sc ->
                    val playingHere = s.playing && s.songMode && s.chainPos == pos
                    val selectedHere = pos == selPos
                    HwButton(
                        text = "${pos + 1}:${SCENE_NAMES[sc.coerceIn(0, NUM_SCENES - 1)]}",
                        on = playingHere || selectedHere,
                        ledColor = if (playingHere) skin.positive else skin.secondary,
                        height = 34.dp
                    ) { s.selChainPos = pos }
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel("ADD", size = 9, modifier = Modifier.width(30.dp))
                SCENE_NAMES.forEachIndexed { i, name ->
                    HwButton(name, Modifier.weight(1f), ledColor = sceneColor(i, skin), height = 36.dp, pad = 1.dp) { Native.chainAdd(i); s.selChainPos = chain.size; s.rev++ }
                }
            }
            HwButton("REMOVE SLOT #${selPos + 1}", Modifier.fillMaxWidth(), enabled = chain.size > 1, ledColor = skin.danger, height = 32.dp) {
                Native.chainRemove(selPos)
                s.selChainPos = (selPos - 1).coerceAtLeast(0)
                s.rev++
            }
        }

        ModulePanel("Groove ${SCENE_NAMES[s.scene]}: $bars ${if (bars == 1) "bar" else "bars"}", accent = sceneColor(s.scene, skin)) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel("BARS", size = 9, modifier = Modifier.width(38.dp))
                HwButton("-", Modifier.weight(1f), enabled = bars > 1, height = 36.dp, pad = 1.dp) { Native.setSceneBars(s.scene, bars - 1); s.rev++ }
                for (b in listOf(1, 2, 4, 8, 16)) HwButton("$b", Modifier.weight(1f), on = bars == b, ledColor = skin.secondary, height = 36.dp, pad = 1.dp) {
                    Native.setSceneBars(s.scene, b); s.rev++
                }
                HwButton("+", Modifier.weight(1f), enabled = bars < MAX_BARS, height = 36.dp, pad = 1.dp) { Native.setSceneBars(s.scene, bars + 1); s.rev++ }
            }
            HwButton("MAKE IT TWICE AS LONG (repeats what is there)", Modifier.fillMaxWidth(), enabled = bars * 2 <= MAX_BARS, height = 34.dp) {
                Native.growScene(s.scene, bars * 2); s.rev++
            }
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel("COPY TO", size = 9, modifier = Modifier.width(48.dp))
                SCENE_NAMES.forEachIndexed { i, name ->
                    HwButton(name, Modifier.weight(1f), enabled = i != s.scene, height = 36.dp, pad = 1.dp) {
                        Native.copyScene(s.scene, i); s.rev++
                    }
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                HwButton("CLEAR GROOVE", Modifier.weight(1f), height = 34.dp) { Native.clearScene(s.scene); s.rev++ }
                HwButton("RESET DEMO", Modifier.weight(1f), height = 34.dp) { Native.resetToDemo(); s.rev++ }
            }
            HwButton("LOAD PRESET: WAREHOUSE 303", Modifier.fillMaxWidth(), ledColor = skin.positive, height = 34.dp) {
                Native.loadStartPreset(); s.scene = 0; s.drumBar = 0; s.rollPage = 0; s.rev++
            }
        }

        ModulePanel(
            title = "Slot #${selPos + 1}: moves over time",
            accent = skin.primary
        ) {
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                for (t in 0 until activeTracks) {
                    HwButton(TRACK_NAMES[t].uppercase(), on = autoTrk == t, ledColor = skin.secondary, height = 26.dp, pad = 6.dp) { s.selAutoTrack = t; s.autoMsg = "" }
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                for (ln in 0 until 3) {
                    val name = if (laneIds[ln] >= 0) laneName(laneIds[ln], autoTrk) else "empty"
                    HwButton("${ln + 1}: $name", Modifier.weight(1f), on = autoLn == ln, ledColor = skin.primary, showLed = laneIds[ln] >= 0, height = 30.dp, pad = 2.dp) { s.selAutoLane = ln }
                }
            }
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                SilkLabel("ADD", size = 9, modifier = Modifier.width(28.dp))
                HwButton("+ ANY CONTROL", on = s.pickAuto, ledColor = skin.tertiary, showLed = true, height = 30.dp, pad = 8.dp) {
                    s.pickAuto = true; s.autoMsg = ""; s.pickLfo = -1
                    s.pickTrack(autoTrk)
                    s.tab = TAB_SOUND
                }
                for (id in quick) {
                    val info = AUTO_PARAMS[id] ?: continue
                    HwButton(info.label, on = id in laneIds, ledColor = skin.tertiary, height = 30.dp, pad = 7.dp) { s.addAutomation(id, autoIndexOf(id, autoTrk)) }
                }
            }
            if (s.autoMsg.isNotEmpty()) SilkLabel(s.autoMsg, color = skin.tertiary, size = 10, bold = false)
            if (curPid >= 0) {
                val info = AUTO_PARAMS[curPid] ?: AutoInfo("Control", minOf(curStart, curEnd, 0f), maxOf(curStart, curEnd, 1f))
                val show: (Float) -> String = { v -> if (info.hi - info.lo > 50f) "${v.roundToInt()}" else "%.2f".format(v) }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                    Knob("Start", curStart, info.lo, info.hi, Modifier.weight(1f), capColor = Color(0xFF1F3847), fmt = show,
                        onStart = { Native.beginEdit() },
                        onChange = { Native.setChainAutoLive(selPos, autoTrk, autoLn, curPid, it, curEnd) },
                        onEnd = { s.rev++ })
                    Knob("End", curEnd, info.lo, info.hi, Modifier.weight(1f), capColor = Color(0xFF422A1A), fmt = show,
                        onStart = { Native.beginEdit() },
                        onChange = { Native.setChainAutoLive(selPos, autoTrk, autoLn, curPid, curStart, it) },
                        onEnd = { s.rev++ })
                }
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    HwButton("START = NOW", Modifier.weight(1f), ledColor = skin.secondary, height = 28.dp, pad = 2.dp) {
                        val now = Native.getParam(curPid, autoIndexOf(curPid, autoTrk)).coerceIn(info.lo, info.hi)
                        Native.setChainAuto(selPos, autoTrk, autoLn, curPid, now, curEnd); s.rev++
                    }
                    HwButton("SWAP", Modifier.weight(0.7f), ledColor = skin.tertiary, height = 28.dp, pad = 2.dp) {
                        Native.setChainAuto(selPos, autoTrk, autoLn, curPid, curEnd, curStart); s.rev++
                    }
                    HwButton("REMOVE", Modifier.weight(0.8f), ledColor = skin.danger, height = 28.dp, pad = 2.dp) {
                        Native.setChainAuto(selPos, autoTrk, autoLn, -1, 0f, 0f); s.autoMsg = ""; s.rev++
                    }
                }
                SilkLabel("While slot #${selPos + 1} plays, ${laneName(curPid, autoTrk)} of ${TRACK_NAMES[autoTrk]} moves from Start to End.", color = skin.muted, size = 9, bold = false)
            } else {
                SilkLabel("Lane ${autoLn + 1} of ${TRACK_NAMES[autoTrk]} is empty. Add a control above.", color = skin.muted, size = 9, bold = false)
            }
        }

    }, right = {
        ModulePanel("Key & Scale", accent = skin.tertiary) {
            Choice(s, "Root", P.ROOT, 0, NOTE_NAMES, accent = skin.tertiary)
            Choice(s, "Scale", P.SCALE, 0, listOf("Minor", "Major", "Dorian", "Penta"), accent = skin.tertiary)
            Choice(s, "Base Oct", P.OCTAVE, 0, listOf("Low", "Mid", "High"), offset = 2, accent = skin.tertiary)
        }
        ModulePanel("Projects", accent = skin.secondary) {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                BasicTextField(
                    value = s.projectName,
                    onValueChange = { s.projectName = it.take(32).filter { c -> c.isLetterOrDigit() || c in " -_" } },
                    singleLine = true,
                    textStyle = TextStyle(color = skin.silk, fontSize = 14.sp),
                    cursorBrush = SolidColor(skin.secondary),
                    modifier = Modifier.weight(1f).clip(RoundedCornerShape(6.dp)).background(skin.recess).border(1.dp, skin.line, RoundedCornerShape(6.dp)).padding(horizontal = 10.dp, vertical = 9.dp)
                )
                HwButton("SAVE", ledColor = skin.positive, height = 34.dp, pad = 12.dp) { s.onSaveProject(s.projectName) }
            }
            if (s.projectMsg.isNotEmpty()) SilkLabel(s.projectMsg, color = skin.tertiary, size = 10, bold = false)
            if (s.projects.isEmpty()) SilkLabel("Nothing saved yet. The open project is also kept automatically when you leave the app.", color = skin.muted, size = 9, bold = false)
            for (nm in s.projects) {
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                    SilkLabel(nm, color = skin.silk, size = 12, modifier = Modifier.weight(1f))
                    HwButton("OPEN", ledColor = skin.secondary, height = 30.dp, pad = 9.dp) { s.onOpenProject(nm) }
                    val sure = s.confirmDelete == nm
                    HwButton(if (sure) "SURE?" else "DEL", on = sure, ledColor = skin.danger, height = 30.dp, pad = 9.dp) {
                        if (sure) { s.confirmDelete = ""; s.onDeleteProject(nm) } else s.confirmDelete = nm
                    }
                }
            }
        }

        ModulePanel("Export for your DAW", accent = skin.silk) {
            SilkLabel(
                if (s.songMode) "Exports the whole song." else "Exports groove ${SCENE_NAMES[s.scene]}. Switch SONG on to export the whole song.",
                color = skin.muted, size = 9, bold = false
            )
            Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                HwButton("EXPORT .MID", Modifier.weight(1f), enabled = !s.exporting, height = 38.dp, pad = 2.dp) { s.onExport(0) }
                HwButton("RENDER .WAV", Modifier.weight(1f), enabled = !s.exporting, height = 38.dp, pad = 2.dp) { s.onExport(1) }
                HwButton("STEMS", Modifier.weight(0.7f), enabled = !s.exporting, height = 38.dp, pad = 2.dp) { s.onExport(2) }
            }
            if (s.exportMsg.isNotEmpty()) SilkLabel(s.exportMsg, color = skin.tertiary, size = 10)
        }

    })
}

/** A few lines of running text (SilkLabel is for one line). */
@Composable
fun Prose(text: String, color: Color? = null, size: Int = 11, lines: Int = 4, modifier: Modifier = Modifier) {
    val skin = LocalSkin.current
    Text(text, color = color ?: skin.muted, fontSize = size.sp, lineHeight = (size + 4).sp, maxLines = lines, overflow = TextOverflow.Ellipsis, modifier = modifier)
}

/** What a control is called when another screen talks about it: "Bass: Cutoff", "Lead: Phaser Speed". */
fun controlName(id: Int, index: Int): String {
    val sk = fxKnobOf(id)
    if (sk != null) return "${TRACK_NAMES[index.coerceIn(0, 4)]}: ${laneName(id, index)}"
    val track = autoTrackOf(id, index).coerceIn(0, 4)
    return "${TRACK_NAMES[track]}: ${laneName(id, track)}"
}

/** The name of an automated control on a track; a pedal's control is named after the pedal that sits there now. */
fun laneName(id: Int, track: Int): String {
    if ((id == P.SYN_VEC_X || id == P.SYN_VEC_Y || id == P.SYN_WARMTH || id == P.SYN_MOTION) && track > 0 && realOn(track - 1) != null)
        return when (id) { P.SYN_VEC_X -> "Touch"; P.SYN_VEC_Y -> "Width"; P.SYN_WARMTH -> "Tone"; else -> "Human" }       // what these four do on a real instrument
    val sk = fxKnobOf(id) ?: return AUTO_PARAMS[id]?.label ?: "a control"
    val p = readPedal(track, sk.first)
    val info = pedalInfo(p.type) ?: return "Pedal ${sk.first + 1}"
    val knob = if (sk.second == 4) "Mix" else info.knobs.getOrNull(p.voice)?.getOrNull(sk.second).orEmpty().ifEmpty { "knob ${sk.second + 1}" }
    return "${info.name} $knob"
}

// ------------------------------------------------------------------ BROWSE: styles, finished songs, the library

@Composable
fun BrowseTab(s: AppState) {
    val skin = LocalSkin.current
    val library: @Composable () -> Unit = {
        LibraryPanel(s, "groove", "WHOLE GROOVES", "Replaces the patterns of groove ${SCENE_NAMES[s.scene]} and brings its sounds.", skin.positive)
        if (s.track == 0) LibraryPanel(s, "drumkit", "DRUM KITS", "Sets kit, pads and drum pedals. Patterns stay.", skin.primary)
        else LibraryPanel(s, "instrument", "INSTRUMENTS FOR ${TRACK_NAMES[s.track].uppercase()}", "Replaces the sound of ${TRACK_NAMES[s.track]}. Notes stay.", skin.secondary)
    }
    if (s.wide) {
        Panes(s, left = { StylesPanel(s) }, right = { StarterSongs(s); library() })
    } else {
        // one job per page: start from a style, or open the library (single patterns are on NOTES > GROOVES)
        val page = s.browsePage.coerceIn(0, 1)
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            LayerSwitcher(
                layers = listOf("STYLES", "LIBRARY"),
                selected = page,
                accent = listOf(skin.positive, skin.tertiary)[page],
                onSelect = { s.browsePage = it }
            )
            when (page) {
                0 -> { StylesPanel(s); StarterSongs(s) }
                else -> {
                    library()
                    SilkLabel("The library follows the track bar: drum kits for the drums, instruments for a synth.", color = skin.muted, size = 9, bold = false)
                }
            }
        }
    }
}
