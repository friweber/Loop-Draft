# Loop Master

The Loop Draft engine as an instrument plugin. A project sounds the same here as on the phone.

## Install

Copy the plugin into the folder your host scans, then let the host rescan.

| System  | File                    | Folder                                             |
|---------|-------------------------|----------------------------------------------------|
| Windows | `Loop Master.vst3`      | `C:\Program Files\Common Files\VST3`               |
| macOS   | `Loop Master.vst3`      | `~/Library/Audio/Plug-Ins/VST3`                    |
| macOS   | `Loop Master.component` | `~/Library/Audio/Plug-Ins/Components` (Logic, GarageBand) |
| Linux   | `Loop Master.vst3`      | `~/.vst3`                                          |
| Linux   | `Loop Master.lv2`       | `~/.lv2`                                           |

The builds are not signed. On macOS, remove the download mark once after copying:

    xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Loop Master.vst3"
    xattr -cr ~/Library/Audio/Plug-Ins/Components/"Loop Master.component"

`Loop Master` (the app next to the plugins) runs without a host.

## In the host

- **Tempo and transport** come from the host while FOLLOW HOST is lit. The pattern is locked to the host's bars.
- **MIDI**: channel 10 plays the drum pads (General MIDI notes, or C4 to G4 for pad 1 to 8), channels 1 to 4 play
  Bass, Lead, Syn 3 and Syn 4. "MIDI: ..." in the top right sends every channel to one track instead.
- **Grooves**: eight of them, A to H, each 1 to 16 bars long. DRUMS and SYNTH are the bar editors: the numbers
  open a bar, `+ BAR`, `- BAR` and `x2` change the length (`x2` repeats what is there). While LOOP BAR is lit, only
  the bar that is open plays, so you can work on it; unlit, the whole groove plays.
- **Patterns**: the list beside both editors holds the library's grooves and the `.mid` files of a folder you choose
  (MIDI FOLDER). A click plays a pattern without changing anything; A to H under the list puts it into that groove.
  If pattern and groove differ in length, the shorter one is repeated. MIDI drum files are read by General MIDI
  drum notes; melodic files are moved to the nearest notes of the project's scale.
- **Pedals**: each track has six slots, the sound runs through them from left to right; the strip on top shows the
  whole board, a click on it shows that half. Thirty-two pedals with up to four knobs and a character switch each
  (table below). The phone apps play all of it and show the first three slots with two knobs.
- **Knob movements**: light REC KNOBS, let it play, and hold and move a knob or a bar: the movement is written into
  the groove that is sounding, one value per beat. Up to eight per groove. The SONG page shows them; you can draw
  them there and CLEAR them. Works for track level, drive, EQ and sends, the synth's sound controls and every pedal
  knob. While a groove moves a knob, that movement wins over the host's automation of the same control.
- **Song**: the SONG page is the timeline: blocks of grooves in a row, as wide as they are long. With PLAY THE SONG
  lit and FOLLOW HOST on, the song is tied to the host's bars from bar 1: wherever the host plays, that part of the
  song sounds. After the last block it is silent, or starts over (AFTER THE END).
- **Sounds**: the lists on DRUMS and SYNTH hold the basic kits and sounds and everything in the library. EDIT SOUND
  swaps the grid for the sound itself.
  - SYNTH: seven synths, each with its own panel. The row on top is the shelf; a click puts another one on the
    table: Analog (two oscillators and a filter), FM Two, String (plucked), Vector (four sources, blended), Unison
    (seven detuned saws and a sub), Drawbar (organ) and Phase (phase distortion).
  - DRUMS: the selected pad (volume, pan, pitch, decay, reverse, choke), a drum built from scratch (six starting
    points and eleven knobs), and the **break machine** for jungle and breakbeat: it cuts a breakbeat (the built-in
    one, a WAV of yours, or this groove's own drums) into eight slices, one per pad. WRITE BREAK puts the slices
    into the grid in their original order as a starting point.
  - Every synth has three displays that move with its knobs: its own wave (FM and Phase breathe as their bend
    fades, the Unison voices drift, the string swings, the Vector dot can be dragged, the organ shows its drawbars),
    the filter's curve, and the shape of a note. Each synth arranges them differently.
  - **Skins**: the colours of each synth, the order of its columns and where the displays sit are one entry in
    `kSkins` (`plugin/src/SoundPanel.inc`). There is one skin, "Original"; MENU > Skin lists them. A new skin is a new
    entry there. So far a skin covers the synth panels only; the rest of the window still has fixed colours.
- **Patterns**: a click in the pattern list selects. Only while LISTEN is lit does a click also play.
- **Knob movements**: besides REC KNOBS, ADD A MOVEMENT on the SONG page picks any control from a list. The selected
  movement opens in a large editor: draw it, or use FLAT, RISE, FALL, HILL, STEPS.
- **Help**: point at any control and the line at the bottom of the window says what it does. MENU > Guide shows
  a few numbered steps for the page you are on (it opens by itself the first time).
- **Boards** (PEDALS): ready-made pedal chains for drums, bass and synths. MENU > Fewer pedal controls hides the
  third and fourth knob, Mix, KEEP SUB and SYNC.
- **Bars**: COPY and PASTE move the content of a bar, also to another groove. **Mix**: a meter per track, MUTE and SOLO.
- **Song**: drag a block to move it, DUP repeats it, FROM BAR sets where on the host's timeline the song begins.
- **Loop Master Live** (MENU > Loop Master Live): one screen to play a set from.
  - Eight groove pads: a click starts a groove at the next bar line.
  - Six effects to hold, on the whole mix: stutter, gate, crush, echo, wash, lo-fi. Echo and wash ring out.
  - A filter strip over everything: left takes the highs away, right the lows; a double-click puts it back.
  - MUTE, SOLO, level and a meter per track.
  - MIDI LEARN: light it, click a pad or control (a track's name for its level), press a key or turn a knob on your
    controller. A right-click forgets. Notes that are tied to something no longer play an instrument.
  - Keys: 1 to 8 grooves, space bar play/stop, Q W E R T mutes (the window needs the keyboard focus; some hosts keep it).
- **PLAY** works on its own when no host leads, and also in a host as long as the host stands still.
- **Outputs**: the main output carries the whole mix. Five more stereo outputs carry Drums, Bass, Lead, Syn 3 and
  Syn 4 on their own, after their channel strip and effects, without delay, reverb and the master limiter.
- **Automation**: Master, and per track Level, Drive, Delay Send and Reverb Send; per synth Cutoff and Resonance;
  the groove (A to H).
- **The project is stored in the host's session.** OPEN and SAVE exchange `.ldp` project files with the phone apps.

## The pedals

A character is the way that kind of pedal is built in the real world: where it clips, what it does to the mids, how
its sweep moves. They are voicings in that spirit, not copies of one circuit. "Classic" is the pedal as Loop Draft
has always had it, so old projects sound the same. In files: `voice` 0..3 in the order below, knobs `amount`, `rate`,
`p3`, `p4`.

| Pedal | Knobs | Characters |
|---|---|---|
| Overdrive | Drive, Tone, Level, Body | Classic, Green (mid hump), Gold (clean blend), Blue (flat, low gain) |
| Distortion | Gain, Tone, Level, Mids | Rodent, Orange, Stack, Metal |
| Fuzz | Fuzz, Tone, Level, Bias | Round, Wall, Bender, Octave |
| Booster | Boost, Treble, Level, Bass | Clean, Treble, Preamp |
| Bitcrush | Crush, Rate, Level | - |
| Compressor | Sustain, Attack, Level, Blend | Classic, Squash, Optical, Studio |
| Gate | Threshold, Decay, Range, Hold | Smooth, Hard |
| Chorus | Depth, Speed, Mix, Tone | Classic, Ensemble, Wide, Tri |
| Flanger | Feedback, Speed, Depth, Manual | Jet, Mistress, Zero |
| Phaser | Depth, Speed, Feedback, Mix | Classic, Script (Feedback past noon: the later one), Stone, Vibe |
| Tremolo | Depth, Speed, Shape, Pan | Bias, Optical, Harmonic, Chop |
| Vibrato | Depth, Speed, Mix, Tone | Pitch, Tape |
| Rotary | Depth, Speed, Balance, Drive | Cabinet, Simple |
| Ring Mod | Mix, Pitch, Wobble, Wobble speed | Sine, Square |
| Low-Pass | Cutoff, Resonance, Envelope, Drive | Classic, Ladder, Band |
| Wah | Depth, Speed, Range, Sharpness | Cry, Clyde, Bass |
| Auto-Wah | Sensitivity, Peak, Range, Decay | Up, Down, Low-pass |
| Octaver | Octave, Tone, Dry, Second | Sub, Up |
| Delay | Level, Time, Repeats, Tone (Analog: Wobble) | Digital, Analog, Ping-pong |
| Tape Echo | Level, Time, Repeats, Age | Single, Multi-head, Worn |
| Reverb | Level, Decay, Tone, Pre-delay (Spring: Dwell) | Spring, Plate, Hall, Cloud |
| Punch | Attack, Sustain, Level, Clip | Punch, Snap |
| Crusher | Drive, Tone, Glue, Body | Tape, Diode, Clip |
| Slicer | Depth, Rate, Width, Pattern (Stutter: Amount) | Gate, Stutter |
| Gated Verb | Level, Gate, Size, Tone | Gated, Reverse |
| Boom | Boom, Pitch, Decay, Sensitivity | Sub, Thump |
| Cloud | Mix, Grain, Scatter, Feedback | Cloud, Reverse, Octave, Fifth |
| Lo-Fi | Wobble, Age, Drive, Noise | Cassette, Reel, Vinyl |
| Dub Delay | Level, Time, Feedback, Filter | Dub, Ping-pong, Wide |
| Freq Shift | Shift, Mix, Feedback, Spread | Up, Down, Split |
| Resonator | Mix, Note, Decay, Bright | String, Tube, Chord |
| Shimmer | Level, Decay, Shimmer (Freeze: Hold), Tone | Octave, Fifth, Freeze |

Every pedal also has, under its character switch:

- **Mix**: dry/wet. Half way on a distortion or compressor is parallel processing.
- **KEEP SUB**: everything below about 120 Hz goes round the pedal, clean and in the middle of the stereo picture.
  For kicks and basses under a fuzz, chorus or phaser.
- **SYNC** (chorus, phaser, flanger, tremolo, vibrato, wah, delay, tape echo): the speed or time follows the tempo
  and the bar. The speed knob then picks the cycle: 4 bars, 2 bars, 1 bar, 1/2, 1/4, 1/8, 1/16, 1/32; on the two
  echoes the time: 1/16, 1/8T, 1/8, 1/4T, dotted 1/8, 1/4, dotted 1/4, 1/2. Slicer and Dub Delay are always in time.

The Resonator is tuned to the project's key and scale. Mix can be moved by REC KNOBS like the other knobs.

## Build

    cmake -S plugin -B plugin/build -DCMAKE_BUILD_TYPE=Release
    cmake --build plugin/build --config Release

Linux needs the usual JUCE packages (ALSA, X11, FreeType, Fontconfig development files).

JUCE is fetched while configuring. It is dual-licensed under the AGPLv3 and the JUCE licence.

## New in 0.8

- **Techno database** (`content/techno`, packed by `content/techno/make_pack.py`): ten genres, each with a drum pattern for
  every part of a song (intro, groove, peak, break, fill, outro) and synth patterns for every role (bass, lead, arp,
  chords, pad), plus three starter songs. PATTERNS opens the browser: choose a genre, filter by part or role, LISTEN,
  PUT IN A..H. SET UP SOUNDS gives the project the genre's tempo, key, kit, four sounds and pedals; BUILD SONG also
  stacks the patterns into grooves A..F and writes the order onto the SONG page. One UNDO takes either back.
- **LFOS** (top right): three LFOs side by side. Click an LFO's button, then touch the knob or bar it should move.
  Shape, SYNC, speed and depth per LFO; saved with the project.
- **Analog and digital looks**: every synth and pedal carries the year its kind is from. Analog ones have wooden cheeks
  or worn paint, screws, round knobs and a glowing scope; digital ones are flat with grooves, dials inside a ring of
  lights and an LCD.
- The display on a pedal now follows its knobs, its character and its on/off switch.

## New in 0.9: a recording becomes a bassline

Record a line on your bass guitar (or sing it, or play it on any instrument that sounds one note at a time), save it as
a WAV file, and Loop Master reads it as notes for a synth track:

1. Set the project's **tempo** to the tempo you played at, and its key and scale to the ones you played in.
2. SYNTH page, choose the track, PATTERNS, and in the menu at the top **My MIDI files and recordings**.
   MIDI / WAV FOLDER... points it at the folder with the recording.
3. Click the recording: the line at the bottom says how many notes were heard, over how many bars, from which note
   to which. LISTEN plays them with the track's sound; A to H puts them into a groove, where the note grid edits them.

How it listens: the first note counts as beat 1 of bar 1, so cut silence is no problem but play in time from there
(a click track helps). Every sixteenth is checked for pitch, loudness and whether the string was struck again.
A loud note becomes an accent; a new pitch without a new attack (hammer-on, slide) becomes a slide; notes are moved to
the nearest notes of the project's scale. It hears one note at a time: chords and two strings ringing together
confuse it. Up to 16 bars. In Loop Live the result on track 1 goes out to the TD-3 like any other bassline.
