# The Studio sounds: real instruments and drums

`content/studio/` holds 35 instruments and 41 drum hits made from free recordings (who recorded them, and the licences:
`content/studio/CREDITS.md`). The app plays them with the synth **Studio** (`SynthMode::Studio`) and on the drum pads.

| Where | What |
|---|---|
| `content/studio/*.lds` | one pack per instrument or drum hit |
| `content/tools/build_studio.py` | makes the packs from the original libraries, and writes `engine/src/studio_table.inc` and `CREDITS.md` |
| `content/tools/make_studio.py` | writes the presets, drum kits, grooves and style examples around them |
| `engine/include/loopdraft/studio.h` | the player, the list of sounds, and the library that loads them |

Android ships the packs inside the APK, uncompressed, and reads them from there. Loop Master and Loop Live have them inside every
plugin file and app (`plugin/src/Content.cpp`), on macOS in the bundle's Resources. The iPhone app does not ship them yet. A track
with a real instrument then plays a computed synth that comes close (`studioFallback`), and a pad with a real
drum plays the kit's own sound. The project keeps the real sound, so it comes back on a phone that has it.

## The controls of a Studio track

The filter, the envelope, the LFO, slides, chords and pedals work as on every other synth. These four have their own meaning:

| Control | In a file | What it does |
|---|---|---|
| Touch | `vector.x` | how hard it is played. From 0.7 on the loud recordings are used; an accent adds 0.35, a key of a MIDI keyboard up to that much |
| Width | `vector.y` | 0.5 = as recorded. Above that, instruments recorded with one microphone are played twice, left and right |
| Tone | `warmth` | darker or brighter |
| Human | `motion` | small differences in time, tuning and loudness from note to note |

A drum pad whose `decay` is 1.99 or more rings out as long as it was recorded. An accent plays a recording of a hard hit, and several
recordings of the same hit take turns where the library had them. Pads and drum lanes are called after the real drum they play, and the
MIDI export writes that drum's General MIDI note: a conga on the snare pad arrives in a DAW as a conga.

## Pack format (`.lds`, little endian)

Header, 16 bytes:

| Type | Meaning |
|---|---|
| 4 bytes | `LDSB` |
| u16 | version, 1 |
| u16 | kind: 0 instrument, 1 drum hit |
| u16 | number of zones |
| u16 | number of streams |
| u16 | channels, 1 or 2 |
| u16 | 0 |

One zone, 36 bytes. A zone is one recording and the keys it is played on:

| Type | Meaning |
|---|---|
| u8, u8 | lowest and highest MIDI key |
| u8 | layer: 0 soft, 1 loud |
| u8 | take: recordings of the same thing are numbered from 0 and take turns |
| u8 | stream the recording is in |
| u8 | how alike the two ends of the loop are, 0 to 255 for 0 to 1 (see below) |
| u16 | 0 |
| i32 | pitch in cents, 6000 = middle C. 0 for a drum hit |
| f32 | gain |
| u32, u32 | start and length in the stream, in frames at 44.1 kHz |
| u32, u32 | loop start and loop end, counted from the start of the zone. Loop end 0 = no loop |
| u32 | crossfade, in frames |

After the zones each stream follows as a u32 with its size in bytes and then an Ogg Vorbis file at 44.1 kHz.

**Loops** are mixed when the pack is loaded, so playing them is only a jump. With `W = min(crossfade, start, end - start)`,
`t = (i + 0.5) / W * pi / 2` and `n = 1 / sqrt(1 + likeness * sin(2t))` for `i = 0 .. W - 1`:

```
x[end - W + i] = x[end - W + i] * cos(t) * n + x[start - W + i] * sin(t) * n
```

The `n` keeps the loudness even whether the two ends are alike or not.

## Adding a sound

1. Only recordings that may be passed on in a public repository: public domain (CC0), or CC BY with the credit in `CREDITS.md` and
   on the SETUP page of the app.
2. Add it to `INSTRUMENTS` or `HITS` in `build_studio.py` with a **new id**. Ids are stored in projects and never change their meaning.
   A drum also gets its General MIDI note, a lane name of three letters and a short pad name in `LANES`.
3. `python3 content/tools/build_studio.py --libs <folder with the libraries> --only <slug>`, then the same with `--lists`.
4. `ld_tests "real"` checks every pack: that it can be read, is in tune, and has no click in its loop.
