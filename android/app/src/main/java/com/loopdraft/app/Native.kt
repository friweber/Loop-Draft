package com.loopdraft.app

/** The bridge to the C++ engine. Call everything from the main thread. */
object Native {
    init {
        System.loadLibrary("loopdraft_jni")
    }

    // lifecycle
    external fun setAssets(assets: android.content.res.AssetManager)   // the recordings of the real instruments; before start()
    external fun start(filesDir: String): Boolean
    external fun stop()
    external fun info(): String
    external fun saveIfDirty()
    external fun poll(): Boolean

    // transport and live play
    external fun play(scene: Int)
    external fun stopTransport()
    external fun queueScene(scene: Int)
    external fun setSongMode(on: Boolean)
    external fun setLoopBar(bar: Int)          // only this bar of the groove goes round; -1: the whole groove
    external fun setRecording(on: Boolean)
    external fun triggerPad(pad: Int, vel: Int)
    external fun noteOn(synth: Int, degree: Int, vel: Int)
    external fun noteOff(synth: Int, degree: Int)

    // status
    external fun isPlaying(): Boolean
    external fun currentStep(): Int
    external fun currentScene(): Int
    external fun queuedScene(): Int
    external fun chainPos(): Int
    external fun peak(ch: Int): Float

    // undo
    external fun beginEdit()
    external fun undo(): Boolean
    external fun redo(): Boolean
    external fun canUndo(): Boolean
    external fun canRedo(): Boolean

    // parameters, ids below
    external fun getParam(id: Int, index: Int): Float
    external fun setParam(id: Int, index: Int, value: Float)

    // patterns
    external fun toggleStep(scene: Int, pad: Int, step: Int, accent: Boolean): Int
    external fun drumGrid(scene: Int): ByteArray
    /** slide: adds the note as a slide note, or switches slide on/off on an existing one. */
    external fun toggleNote(scene: Int, synth: Int, step: Int, degree: Int, accent: Boolean, slide: Boolean): Boolean
    external fun notes(scene: Int, synth: Int): IntArray
    external fun degreeMidi(synth: Int, degree: Int): Int

    // scenes and song
    external fun sceneBars(scene: Int): Int
    external fun setSceneBars(scene: Int, bars: Int)
    external fun copyScene(from: Int, to: Int)
    external fun clearScene(scene: Int)
    external fun chain(): IntArray
    external fun chainAdd(scene: Int)
    external fun chainRemove(pos: Int)
    external fun setAudioMode(mode: Int)   // 0 fast, 1 balanced, 2 safe: the smallest audio buffer
    external fun defaultParam(id: Int, index: Int): Float   // what a control is set to in a new project
    external fun resetToDemo()
    external fun loadStartPreset()      // the built-in Warehouse 303 project; undoable
    external fun setDrumStep(scene: Int, pad: Int, step: Int, value: Int)
    external fun loadJungleKit()
    external fun loadStandardKit()
    external fun setChainAuto(pos: Int, track: Int, lane: Int, paramId: Int, startVal: Float, endVal: Float)
    /** Same without its own undo entry: call beginEdit() once before a drag. */
    external fun setChainAutoLive(pos: Int, track: Int, lane: Int, paramId: Int, startVal: Float, endVal: Float)
    /** Presets and grooves as JSON text. Returns "" when it worked, otherwise the error message. One undo step. */
    external fun importContent(json: String, scene: Int, synth: Int, tempoAndKey: Boolean): String
    external fun checkContent(json: String): String
    /** kind: 0 = instrument of `synth`, 1 = drum kit, 2 = groove of `scene`. */
    external fun exportContent(kind: Int, scene: Int, synth: Int, name: String): String
    external fun saveProjectCopy(path: String): Boolean
    external fun openProject(path: String): Boolean    // one undo step
    external fun chainAuto(pos: Int, track: Int): FloatArray
    external fun setFxSlot(track: Int, slot: Int, type: Int, amount: Float, rate: Float, bypass: Boolean)
    /** Same as setFxSlot but without its own undo entry: call beginEdit() once before a drag. */
    external fun setFxSlotLive(track: Int, slot: Int, type: Int, amount: Float, rate: Float, bypass: Boolean)
    external fun fxSlot(track: Int, slot: Int): FloatArray
    // The whole pedal: [type, amount, rate, bypass, character, knob 3, knob 4, mix, flags (1 keep sub, 2 sync)].
    external fun fxSlotFull(track: Int, slot: Int): FloatArray
    external fun setFxSlotFull(track: Int, slot: Int, type: Int, amount: Float, rate: Float, bypass: Boolean,
                               voice: Int, p3: Float, p4: Float, mix: Float, flags: Int, undoStep: Boolean)
    external fun setFxVoice(track: Int, slot: Int, voice: Int)
    external fun setFxFlags(track: Int, slot: Int, flags: Int)
    external fun fxVoices(type: Int): Int
    external fun fxCanSync(type: Int, voice: Int): Boolean

    // The three LFOs: [control id (-1 none), track or synth, shape, follows tempo, rate, depth].
    external fun lfo(i: Int): FloatArray
    external fun setLfo(i: Int, paramId: Int, index: Int, shape: Int, sync: Boolean, rate: Float, depth: Float, undoStep: Boolean)
    external fun lfoValue(i: Int): Float
    external fun lfoCanMove(id: Int): Boolean
    external fun lfoLength(rate: Float, sync: Boolean): Float

    // Several changes as one undo step; patterns from MIDI files (part 0 drums, 1.. a synth); the song order.
    external fun beginBatch()
    external fun endBatch()
    external fun putMidi(scene: Int, part: Int, bytes: ByteArray): Int
    external fun previewMidi(bytes: ByteArray, part: Int): Boolean
    external fun stopPreview()
    external fun previewing(): Boolean
    external fun setChain(scenes: IntArray)
    external fun growScene(scene: Int, bars: Int)
    external fun partFill(scene: Int, part: Int): Int
    // One part of a groove file without its sounds (from/to: 0 drums, 1 .. 4 the synth tracks), and only its sounds.
    // withSound: the part also brings the kit or instrument (and pedals) it was written for.
    external fun putContentPart(json: String, scene: Int, from: Int, to: Int, withSound: Boolean): Int
    external fun previewContentPart(json: String, from: Int, to: Int, withSound: Boolean): Boolean
    /** Kit, instruments and pedals of a file, not its patterns; tempoAndKey: a groove file's tempo, swing and key too. "" = it worked. */
    external fun importContentSounds(json: String, tempoAndKey: Boolean): String
    // A note of a given length in sixteenths: new, or the one that is there made that long.
    external fun putNote(scene: Int, synth: Int, step: Int, degree: Int, len: Int, accent: Boolean): Boolean
    external fun applyInstrument(synth: Int, preset: Int)
    external fun setActiveSynths(count: Int)
    external fun writeBreakPattern(scene: Int)
    external fun padWave(pad: Int, n: Int): FloatArray

    // export: snapshotForExport() on the main thread, then the export calls may run on a worker thread
    external fun snapshotForExport()
    external fun exportMidi(path: String, song: Boolean, scene: Int): Boolean
    external fun exportWav(path: String, song: Boolean, scene: Int, stem: Int): Boolean
    external fun setDrumEngine(engine: Int)
    external fun applyJungleTuning(pitch: Float, tight: Float, crunch: Float)
    external fun loadJungleBreakWav(path: String): Boolean
    external fun resampleSceneToJungle(scene: Int): Boolean
    external fun hasOwnBreak(): Boolean
    external fun setKitHardness(hardness: Float)
    external fun synthesizeCustomPad(pad: Int, audition: Boolean)
    external fun applyDrumSynthTemplate(pad: Int, tmpl: Int)
    external fun clearCustomPad(pad: Int)               // back to the kit's own sound
    external fun padIsSynth(pad: Int): Boolean
    external fun chooseKit(engine: Int)                 // a kit from the list; a whole kit of other sounds on the pads goes
    external fun ownPads(): Int                         // how many pads play a built or a real drum instead of the kit's
    // Real instruments and drums ("id|name|group"). They load in the background; what was there before sounds until then.
    external fun forgetSounds()                         // short of memory: drops the recordings nothing plays right now
    external fun studioList(drums: Boolean): Array<String>
    external fun setStudioInstrument(synth: Int, id: Int)
    external fun setPadSound(pad: Int, hit: Int, audition: Boolean)
    external fun loadingSounds(): Boolean
    external fun studioCheck(): Int                     // for the automated test: loads every recording, returns how many did not work. Takes seconds.
    external fun audition(synth: Int)                   // plays a note once the sound is there (not while the music plays)
    external fun auditionPad(pad: Int)
}

/** Parameter ids. Must match enum Param in engine/include/loopdraft/session.h. */
object P {
    const val BPM = 0
    const val SWING = 1
    const val MASTER = 2
    const val DELAY_FB = 3
    const val ROOT = 4
    const val SCALE = 5
    const val OCTAVE = 6
    const val KIT = 7            // read-only: 0 = standard, 1 = jungle
    const val ACTIVE_SYNTHS = 8  // read-only: use setActiveSynths()
    const val PAD_VOL = 10
    const val PAD_PAN = 11
    const val PAD_PITCH = 12
    const val PAD_DECAY = 13
    const val PAD_CHOKE = 14
    const val PAD_SLICE_START = 15
    const val PAD_SLICE_END = 16
    const val PAD_REVERSE = 17
    const val PAD_SOUND = 18
    const val SYN_WAVE1 = 20
    const val SYN_WAVE2 = 21
    const val SYN_DETUNE = 22
    const val SYN_CUTOFF = 23
    const val SYN_RES = 24
    const val SYN_ATTACK = 25
    const val SYN_DECAY = 26
    const val SYN_SUSTAIN = 27
    const val SYN_RELEASE = 28
    const val SYN_LEVEL = 29
    const val SYN_LFO_RATE = 30
    const val SYN_LFO_DEPTH = 31
    const val SYN_LFO_TARGET = 32
    const val SYN_OCTAVE = 33
    const val SYN_CHORD = 34
    const val SYN_MODE = 35
    const val SYN_FM_RATIO = 36
    const val SYN_FM_INDEX = 37
    const val SYN_FM_DECAY = 38
    const val SYN_FM_FB = 39
    const val SYN_INSTRUMENT = 50
    const val SYN_WARMTH = 51
    const val SYN_MOTION = 52
    const val SYN_FOLD = 57
    const val SYN_SLIDE_TIME = 58
    const val SYN_PLUCK_BRIGHT = 59
    const val SYN_VEC_X = 60
    const val SYN_VEC_Y = 61
    const val DRUM_ENGINE = 53
    const val JUNGLE_PITCH = 54
    const val JUNGLE_TIGHT = 55
    const val JUNGLE_CRUNCH = 56
    const val KIT_HARDNESS = 62
    const val SYN_STUDIO = 63
    const val FX_SLOT1_AMOUNT = 81      // then SLOT1_RATE, SLOT2_AMOUNT, SLOT2_RATE, SLOT3_AMOUNT, SLOT3_RATE
    const val DSYN_FREQ = 70
    const val DSYN_DROP = 71
    const val DSYN_PDEC = 72
    const val DSYN_TONE = 73
    const val DSYN_NOISE = 74
    const val DSYN_NFREQ = 75
    const val DSYN_FM = 76
    const val DSYN_FMRATIO = 77
    const val DSYN_DRIVE = 78
    const val DSYN_CLICK = 79
    const val DSYN_LEN = 80
    const val FX_LEVEL = 40
    const val FX_DRIVE = 41
    const val FX_EQ_LOW = 42
    const val FX_EQ_HIGH = 43
    const val FX_DELAY = 44
    const val FX_REVERB = 45
    const val FX_MUTE = 46
}
