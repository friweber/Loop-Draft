# Loop Draft

A mobile groovebox for getting a loop going quickly and finishing it later: sketch on the phone, then export MIDI and audio and keep editing in a DAW. Working title in the older documents: **PocketMod**.

## Direction

Version 1 is a native Android app (Kotlin and Compose for the screen, C++ with Oboe for sound), so it responds as fast as the phone allows. The HTML prototype stays as the design reference.

1. Engine in portable C++, tested on a desktop. **Done:** see `engine/`.
2. Android app with Oboe output and the four screens (Drums, Synth, FX, Song), autosave and undo. **Done:** see `android/`.
3. v0.3: hardware look after the design sheets in `docs/ui-reference/`, FM synth mode, per-synth input octave, song automation, jungle break slicer with rolls, export of MIDI, WAV and stems through the share sheet. **Done.**
4. v0.16 for Android: the phone app caught up with Loop Master. One track bar and six screens (NOTES, SOUND, PEDALS, MIX, SONG, BROWSE), grooves A to H with up to 16 bars, all 37 pedals in six places per track with their own faces and live displays, the seven synths each with its own panel, three LFOs, and the techno database (ten genres: set up the sounds, or build a whole song, in one tap). **Done for Android; the iPhone app follows.**
5. v0.17 for Android: patterns, sounds and styles one tap away. NOTES has a GROOVES page for every track (tap a drum pattern, bass line, melody or chord pattern to hear it, PUT writes it into the open groove, with or without the sound it was written for). The piano roll writes notes of any length. The SOUND screens open the library's 30 drum kits and 95 instruments directly. BROWSE lists 29 styles with one example each: SOUND sets up how the style sounds, + TUNE also writes the example. 11 new styles came with it (trap, UK garage, dubstep, disco/funk, rock, nu metal, reggae/dub, electro, liquid drum and bass, afro house, neo soul/jazz) with 14 drum kits, 42 instruments and 44 grooves. **Done for Android; the iPhone app follows.**
6. v0.18 for Android: real instruments and drums, played from free recordings. A synth track can be a **Studio** instrument (35 of them: pianos, guitars, basses, strings, brass, winds, mallets), and a drum pad can play one of 41 real drums. 53 presets, 9 drum kits and 64 grooves use them; eight styles are new and eight older ones are now played by a band. Format and tools: `docs/STUDIO_FORMAT.md`, credits: `content/studio/CREDITS.md`. **Done for Android and for Loop Master and Loop Live 0.10; the iPhone app plays a computed stand-in until it gets them.**
   v0.19 for Android: LOOP, beside PLAY and REC on every screen. One tap and the bar that is open goes round, a tap on another bar takes the loop there, the next tap lets the whole groove (or the song) go on.
7. Still to do: loading your own WAV samples, the FX from the design sheet that the engine does not have yet (tone, mid EQ, delay time, reverb size), playing on with the screen off.
8. Polish and tests on real devices.

## Install on your phone

Every push to `main` builds the app on GitHub, runs it on an emulator, and publishes the result:

**https://github.com/friweber/Loop-Draft/releases/latest** then tap `LoopDraft.apk`.

Android asks once to allow installs from your browser. New builds install over the old one and keep your project.
The line under the app title shows the audio path in use (API, sample rate, burst size, output latency as the phone reports it).

### The six screens of the phone app (0.19)

Pick a groove (A to H) in the top row and a track (drums or one of up to four synths) in the track bar. NOTES, SOUND and PEDALS then show that track. PLAY, REC and LOOP (only the open bar goes round) are on every screen:

| Screen | What it is for |
| :-- | :-- |
| NOTES | Drums: the 8x16 grid, the pads, the big step buttons of one drum. Synths: pads to play, or the piano roll with the other tracks faintly behind it (LENGTH sets how long a new note is; drag sideways on a note to hold it longer or shorter). GROOVES, for every track: patterns style by style; a tap plays one on its own, PUT writes it into the open groove |
| SOUND | Drums: the kit and the selected pad; a second page builds a drum from scratch or slices a break. Synths: STUDIO, the real instruments by family, or the front panel of one of the seven synths (Analog, FM Two, String, Vector, Unison, Drawbar, Phase), with three live displays and only the controls that synth has. MORE opens the library's drum kits, or its presets by family (real, bass, keys, lead, pads, pluck, guitar): a tap loads one and plays it. SOUND of a pad puts one of 41 real drums on it |
| PEDALS | Six places in a row; one pedal on the table at a time, in its own box, with its display, its characters, up to four controls, mix, KEEP SUB and IN TIME. The shelf holds all 37 pedals, sorted by what they are for |
| MIX | Levels and mutes of all tracks, the master, and on a second page the three LFOs: tap CHOOSE, then touch the control the LFO should move |
| SONG | The order the grooves play in, the open groove (1 to 16 bars, double, copy, clear), movements of controls over a song slot, key, projects, export |
| BROWSE | STYLES: one example per style, all or only those played by a band (SOUND: tempo, key, kit, four sounds and pedals; + TUNE: also the example in the grooves and the song order), and three finished songs. LIBRARY: whole grooves, drum kits, instruments, your own saved ones |

## Try the prototype

Open `prototype/index.html` in a browser (phone or desktop) and press **PLAY**. It is one self-contained file with no dependencies.

What v0.2 does:

- **Stays in time.** Notes are scheduled on the audio clock, with swing and accents.
- **Never loses work.** Autosave after every change, undo/redo for everything, and it reopens where you left off.
- **Edits while playing.** Step grids, a piano roll with chords, live recording from the pads (quantized to the grid), scene changes on the bar line.
- **Stays in key.** Root, scale and octave are selectable; chord mode builds chords from the scale.
- **Per-track FX.** Drums and synth each have drive, EQ, delay send and reverb send.
- **Exports what you hear.** WAV is rendered offline by the same engine as live playback. MIDI is a format-1 file with General MIDI drum notes, for one scene or the whole song chain.

Known limits of v0.2: loaded WAV samples are not kept after a reload, patterns are one bar of 16 steps, there are two tracks (drums and one synth), and there is no stem export yet.

## Layout

| Path | Contents |
| :-- | :-- |
| `engine/` | Native C++ audio engine with desktop tests. See `engine/README.md` |
| `android/` | The Android app: Kotlin/Compose UI, JNI bridge, Oboe audio. `android/ci/` holds the APK checks and the emulator test |
| `tools/gen_phone_data.py` | Writes the phone app's pedal catalogue and genre set-ups from the desktop plugins' tables (`plugin/src/PedalSpecs.inc`, `plugin/src/Techno.h`), so all apps show the same pedals and build the same songs |
| `prototype/index.html` | Interactive prototype v0.2. The reference for look and behaviour |
| `tests/` | Unit tests for the core logic, and an end-to-end browser test |
| `content/` | Presets, drum kits, grooves and styles (`docs/CONTENT_FORMAT.md`), and the real instruments and drums (`docs/STUDIO_FORMAT.md`) |
| `docs/SPEC.md` | Master development spec (imported from the Google Doc) |
| `specs/` | Project file schema |
| `assets/kits/` | Drum kit manifests. v1.0 is the original; v1.1 uses General MIDI notes like the prototype |

The v0.1 prototype (`pocketmod_groovebox.html`), the task board and the decision log remain in the Google Drive folder "PocketMod - Multi-Agent Dev Hub".

## Tests

```sh
npm test                                        # core logic, Node only
NODE_PATH=$(npm root -g) npm run test:browser   # needs playwright and Chrome
```
