# Loop Draft engine

The native audio core, in portable C++17 with no Android dependencies. The Android app will wrap it with Oboe and JNI; on a desktop it builds and tests on its own.

## What is in it

- **Clock:** every step starts on its exact sample, swing included. No drift.
- **Tracks:** drums (8 pads, sampler with pitch, decay, pan, choke groups), bass synth, lead/chord synth.
- **Synth:** two band-limited oscillators, resonant low-pass filter, attack/decay/sustain/release, one LFO to cutoff, pitch or amp, chords built from the scale.
- **FX:** per track drive, low and high shelf EQ, delay send, reverb send. Tempo-synced ping-pong delay, algorithmic reverb, brickwall limiter on the master.
- **Patterns:** 4 scenes, each 1 to 8 bars. Scene changes land on the bar line. Song mode plays the chain.
- **Live play:** pads and notes can be triggered at any time; while recording they are snapped to the grid and reported back.
- **Export:** offline render of a scene or the whole song, one stem per track, and a format-1 MIDI file with General MIDI drum notes.

## Threading

The UI thread owns the `Project` (plain data). Every edit sends a snapshot with `Engine::setProject()`. The audio thread swaps a pointer at the next block and hands the old one back; `collectGarbage()` frees it on the UI thread. Commands travel through a lock-free queue. `render()` never allocates, locks or touches files.

## Build and test

```sh
cmake -S . -B build -G Ninja && cmake --build build
./build/ld_tests                  # all tests; with a word, only those that have it in their name: ld_tests "real"
./build/ld_render some/folder     # demo song: master WAV, stems, MIDI
```

Sanitizer builds: `-DLD_SANITIZE=ON` (address + undefined behaviour) and `-DLD_TSAN=ON` (threads).

## Added in v0.3

- **FM mode** per synth: two operators with ratio, index, modulator decay and feedback.
- **Song automation:** two lanes per song slot sweep a filter cutoff, the drum drive or the lead delay send from a start to an end value.
- **Drum engines:** 808, 909, lo-fi acoustic, FM industrial, and the break slicer.
- **Break slicer:** the pads play eight slices of a break: the built-in synthesized one, a WAV of your own, or a scene's drums bounced with their effects (at most 24 s). An own break is saved as `<project>.break.wav` next to the project and follows undo.
- **Project files:** version 5 is a list of named records, so new fields do not break old files. Files of app builds 5 and 7 are converted on load.
- **Rolls:** a drum step can play 2, 3 or 4 hits.
- **Save files:** version 4. Files written by build 5 (version 1) are converted on load.

## Session

`Session` is what the app's UI thread uses: parameters by id, one undo step per gesture, autosave to a file, and live-recorded hits written into the project.

## Not in yet

Portable project files (the autosave is a raw snapshot tied to this version), and loading samples from the app's storage.

`third_party/dr_wav.h` is dr_wav by David Reid (public domain or MIT-0), as chosen in the spec.
`third_party/stb_vorbis.c` is stb_vorbis by Sean Barrett (public domain or MIT); it reads the recordings of the Studio sounds.

## Real instruments and drums

`studio.h` plays recordings from `content/studio/` (format: `docs/STUDIO_FORMAT.md`). They are read and unpacked on a thread of their
own, shared between tracks, and handed to the audio thread ready to play. Until a sound is there its track is silent; where the
recordings are missing altogether (iPhone, desktop) a computed synth stands in. An export waits until everything is loaded.

## Measuring the cost

`build/ld_bench [frames-per-callback]` renders light and heavy projects in small blocks, the way the phone asks for them,
and prints the mean and worst time per callback as a share of real time.
