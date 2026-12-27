# Loop Live

Loop Master for a table full of instruments: the drums and synths of Loop Master, a hardware bass synth played by
MIDI, a second hardware synth played by hand with a looper, and every pedal on every one of them. It comes as an app
(no DAW needed on stage) and as a plugin (VST3, AU on macOS, LV2 on Linux).

## The tracks

| Track | What it is |
|---|---|
| Drums | Loop Master's drum machine |
| **TD-3** (track 1) | the bass synth outside: its notes go out as MIDI, its sound comes back through an input |
| Lead, Syn 3 (tracks 2, 3) | Loop Master's own synths |
| **MiniFreak** (track 4) | the synth you play by hand, from the other input, with a looper |

Every track has its six pedal slots, fader, mute, sends, LFOs and movements as in Loop Master: the hardware runs
through the same pedals as everything else. See the Loop Master README for all of that. Since 0.10 that includes the 35 real
instruments, the 41 real drums and one example of every style (BROWSE > STYLES).

## Wiring

1. TD-3 audio out into **input 1** of the audio interface, MiniFreak into **input 2** (SWAP INPUTS turns that round).
2. MIDI from the computer to the TD-3: the interface's MIDI out into the TD-3's MIDI in, or the TD-3 by USB.
3. In the app: `Options > Audio/MIDI Settings`. Choose the interface for input and output, a small buffer (128 or
   less), and the **MIDI output** that leads to the TD-3. Switch off "mute audio input" in the Options menu.
4. On the TD-3, set the clock source to MIDI (DIN) or USB, and note its MIDI channel (CH in the rig strip).
5. Turn the two **In** bars up until the lights go yellow on loud notes.

In a DAW, put Loop Live on a stereo audio track that listens to both inputs, and route the plugin's MIDI output to
the TD-3. How that is done differs from DAW to DAW; the app is the simpler way.

## The rig strip (RIG, top right)

- **TD-3**, three ways:
  - **LOOP LIVE PLAYS IT**: write the bassline on the SYNTH page of track 1, per groove. Notes go out with accents
    (hard hits) and slides (the note before is held into the next), so it changes with every groove you switch to.
  - **OWN PATTERNS**: the TD-3 plays what is programmed on it; Loop Live only sends clock, start and stop.
  - **TD-3 OFF**: track 1 is an ordinary Loop Master synth.
- **CLOCK OUT**: MIDI clock, start and stop for everything on the cable.
- **MiniFreak / INPUT ON**: track 4 takes the input. Off: an ordinary synth.
- **LOOPER**: set 1, 2, 4 or 8 bars. REC waits for the next bar line, records that many bars of the MiniFreak and
  plays them round; ADD lays more on top; CLEAR empties it. The loop sits before the track's pedals, so turning a
  pedal changes the loop too.

## A live set

Build grooves A to H (drums, the two synths, the TD-3 line), then MENU > Loop Master Live for the big performance
view: switch grooves on the bar, mute and solo tracks, hold effects, sweep the filter, and tie any of it to a MIDI
controller with MIDI LEARN. Improvise on the MiniFreak over it, and catch a phrase with the looper.

## Limits

- Two internal synths, not four: tracks 1 and 4 belong to the hardware while it is connected.
- The looper follows the bars at the tempo it was recorded at: change the tempo and the loop drifts; clear it and
  record again. Sixteen seconds at 96 kHz, thirty-two at 48 kHz is the longest loop.
- Swing shifts the clock ticks too; with OWN PATTERNS keep swing at zero if the TD-3 stumbles.
- Not yet tried with a real TD-3 or MiniFreak: MIDI timing and levels are checked by the automatic tests only.

## Credits for the recordings

The real instruments and drums come from free sample libraries (Versilian Studios, Karoryfer Samples, FreePats; CC0). The
Electric Piano is based on samples from [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d) by Jeffrey Learman,
licensed [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), cut, tuned and compressed for this program. MENU > Who
played the real instruments has the full text.
