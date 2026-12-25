#!/usr/bin/env python3
"""Writes what the app offers around the Studio sounds (real instruments and drums, see docs/STUDIO_FORMAT.md): presets,
drum kits, grooves and style examples.

    python3 content/tools/make_studio.py            # writes into content/studio/{instruments,drumkits,grooves} and content/styles

These files are kept apart from content/library because only an app that ships the sound packs can play them as they are
meant. Such an app reads both folders; where a groove of the same name is in both, the one from here counts: it is the
library's groove, played by real instruments.

Run make_styles.py first (this script adds to its list of style examples). Check the result with
    ./engine/build/ld_content check content/studio/*/*.json

As in the other scripts, nothing has been judged by ear: the levels were measured (see GAIN), the sounds designed from how
the instruments and pedals work, the patterns follow the usual figures of each style. All melodies are new.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_styles as ms                                                          # noqa: E402
from make_styles import LEVEL_KNOB, bars, fx, lfo, notes, strip, vec              # noqa: E402

OUT = os.path.join(ms.ROOT, "content", "studio")

# ------------------------------------------------------------------------------------------------ levels
# Measured, not heard (studio_gains.py): how many times as loud each preset has to be so that those of a family are equally
# loud and sit where the app's other sounds of that kind are.
from studio_gains import GAIN                                                      # noqa: E402


def louder(sound, gain):
    """The same sound, `gain` times as loud or as quiet. The LEVEL knob of the last pedal that has one does it: the track's
    fader comes before the pedals, so an amplifier would sound different if that were moved. Without such a pedal: the fader."""
    d = json.loads(json.dumps(sound))
    track = d["track"]
    for e in reversed(track["fx"]):
        if abs(gain - 1.0) > 0.01 and e["type"] in LEVEL_KNOB:
            now = e.get("p3", 0.5)
            e["p3"] = round(max(0.03, min(1.0, now * gain)), 3)
            gain /= e["p3"] / now
    if gain < 0.99:
        track["level"] = round(track["level"] * gain, 3)
        gain = 1.0
    for holder, key, top in ((track, "level", 0.92), (d, "level", 1.0)):
        if gain > 1.01:
            now = holder.get(key, 0.8)
            holder[key] = round(min(top, now * gain), 3)
            gain /= holder[key] / now
    if gain > 1.03 and len(track["fx"]) < 6:         # nothing left to turn up: the level of a gentle compressor
        track["fx"].append(fx("compressor", 0.2, 0.3, voice=2, p3=round(min(1.0, 0.5 * gain), 3)))
        gain /= track["fx"][-1]["p3"] / 0.5
    assert gain < 1.12, "cannot make %s %.2f times louder still" % (sound.get("name", "this"), gain)
    return d


ms.louder = louder                                    # also for the grooves below
PRESETS = {}


def real(name, family, instrument, comment, track, **keys):
    d = {"kind": "instrument", "format": 1, "name": name, "style": "real " + family, "comment": comment,
         "engine": "studio", "studio": instrument}
    d.update(keys)
    d["track"] = track
    PRESETS[name] = louder(d, GAIN[name]) if name in GAIN else d


# touch: how hard it is played (0.5 as it comes: normal notes soft, accents hard). width: 0.5 as it was recorded
def play(touch=0.5, width=0.5):
    return vec(touch, width)


OFF = lfo("off", 5.2, 0.12)

# ---- keys
real("Grand Piano", "keys", "Grand Piano", "A concert grand, recorded close. Accents play the hard strings.",
     strip(0.8, reverb=0.14))
real("Grand Piano - Felt", "keys", "Grand Piano", "The same piano played very softly, with the lid nearly shut and a long room.",
     strip(0.8, high=-1.5, reverb=0.26, pedals=[fx("compressor", 0.35, 0.3, voice=2)]), vector=play(0.18), cutoff=3600, warmth=0.66)
real("Grand Piano - Pop", "keys", "Grand Piano", "Played hard, bright and pressed: a piano that stays in front of a band.",
     strip(0.8, low=-1.5, high=2.0, reverb=0.1, pedals=[fx("compressor", 0.5, 0.35)]), vector=play(0.85, 0.6))
real("Upright Piano", "keys", "Upright Piano", "An old upright in a living room: shorter, woodier, a little out of its prime.",
     strip(0.8, reverb=0.1))
real("Upright Piano - Dusty Tape", "keys", "Upright Piano", "The upright on a worn cassette. For lo-fi chords.",
     strip(0.8, high=-2.5, reverb=0.14, pedals=[fx("lofi", 0.3, 0.45, p3=0.25, p4=0.25), fx("compressor", 0.4, 0.3)]), cutoff=3800, warmth=0.7)
real("Electric Piano", "keys", "Electric Piano", "Tines and a pickup, 1977. Soft notes ring like bells, accents bark.",
     strip(0.78, reverb=0.12, pedals=[fx("chorus", 0.3, 0.2, mix=0.4)]))
real("Electric Piano - Suitcase", "keys", "Electric Piano", "With the slow phaser and the pulsing tremolo of neo soul.",
     strip(0.78, reverb=0.16, pedals=[fx("phaser", 0.35, 0.18, voice=1, p3=0.35, p4=0.45), fx("tremolo", 0.35, 0.45, voice=1, p4=0.8), fx("compressor", 0.3, 0.3)]))
real("Electric Piano - Bark", "keys", "Electric Piano", "Dug into, through a small tweed amp that is about to give up.",
     strip(0.76, reverb=0.08, pedals=[fx("compressor", 0.4, 0.3), fx("amp", 0.55, 0.5, voice=0, p3=0.5, p4=0.45), fx("cab", 0.5, 0.6, voice=1)]), vector=play(0.8))
real("Harpsichord", "keys", "Harpsichord", "Plucked strings and no dynamics at all: baroque, or a 1960s pop record.",
     strip(0.78, reverb=0.18))
real("Church Organ", "keys", "Church Organ", "Pipes in a big room. Accents pull the loud stops. Hold the notes.",
     strip(0.76, reverb=0.46))

# ---- guitars
CLEAN = [fx("compressor", 0.4, 0.3), fx("amp", 0.26, 0.6, voice=1, p3=0.5, p4=0.5), fx("cab", 0.45, 0.62, voice=1)]
real("Nylon Guitar", "guitars", "Nylon Guitar", "A Spanish guitar, fingertips on nylon. For bossa, ballads and slow arpeggios.",
     strip(0.8, reverb=0.16, pedals=[fx("compressor", 0.3, 0.3, voice=2)]), vector=play(0.5, 0.62))
real("Steel Guitar", "guitars", "Steel Guitar", "An acoustic guitar with a microphone in front of it. For picking and folk.",
     strip(0.8, high=1.5, reverb=0.12, pedals=[fx("compressor", 0.4, 0.35)]), vector=play(0.55, 0.65))
real("Steel Guitar - Strum", "guitars", "Steel Guitar", "Played twice, left and right. Every note plays a chord of the scale: tap a rhythm, get a strummed guitar.",
     strip(0.78, low=-2.0, high=2.0, reverb=0.1, pedals=[fx("compressor", 0.5, 0.35)]), vector=play(0.6, 1.0), decay=1.6, chord=True)
real("Jazz Guitar", "guitars", "Jazz Guitar", "An archtop through a clean transistor amp: round, with all the edges off.",
     strip(0.8, reverb=0.14, pedals=[fx("compressor", 0.3, 0.3), fx("amp2", 0.2, 0.42, voice=2, p3=0.5, p4=0.3), fx("cab", 0.45, 0.42, voice=1)]), cutoff=5200, warmth=0.6)
real("Jazz Guitar - Skank", "guitars", "Jazz Guitar", "Cut off at once. Every note plays a chord of the scale: the off-beat chop of reggae and ska.",
     strip(0.78, low=-3.0, high=2.0, reverb=0.16, pedals=CLEAN + [fx("reverb", 0.3, 0.4, mix=0.2)]), decay=0.16, sustain=0.0, release=0.04, chord=True)
real("Electric Guitar", "guitars", "Electric Guitar", "Clean, through a chiming valve amp with a little spring reverb.",
     strip(0.76, reverb=0.08, pedals=[fx("compressor", 0.4, 0.3), fx("amp", 0.3, 0.6, voice=2, p3=0.5, p4=0.5), fx("cab", 0.5, 0.6, voice=1), fx("reverb", 0.3, 0.45, mix=0.2)]))
real("Electric Guitar - Wide Chorus", "guitars", "Electric Guitar", "The glassy, wide clean sound of the 1980s and of quiet verses.",
     strip(0.76, reverb=0.18, pedals=[fx("compressor", 0.5, 0.3), fx("amp2", 0.2, 0.62, voice=2, p3=0.5, p4=0.5), fx("chorus", 0.45, 0.25, voice=2, p3=0.5, p4=0.6), fx("delay", 0.3, 0.45, voice=1, p3=0.35, mix=0.25, sync=True)]), vector=play(0.5, 0.75))
real("Electric Guitar - Funk Wah", "guitars", "Electric Guitar", "Short chops through an envelope wah. Every note plays a chord: tap sixteenths.",
     strip(0.76, low=-3.0, reverb=0.06, pedals=[fx("compressor", 0.5, 0.3), fx("autowah", 0.6, 0.5, p3=0.55, p4=0.35), fx("amp", 0.2, 0.62, voice=1), fx("cab", 0.45, 0.65, voice=1)]), decay=0.12, sustain=0.0, release=0.03, chord=True)
real("Electric Guitar - Crunch", "guitars", "Electric Guitar", "A cranked valve stack that cleans up on soft notes and snarls on accents. Riffs and power chords.",
     strip(0.72, reverb=0.07, pedals=[fx("overdrive", 0.35, 0.55, voice=1, p3=0.55, p4=0.5), fx("amp", 0.62, 0.55, voice=3, p3=0.45, p4=0.5), fx("cab", 0.6, 0.55, voice=0, p3=0.5, p4=0.45)]), vector=play(0.6, 0.75))
real("Electric Guitar - Wall", "guitars", "Electric Guitar", "Two takes left and right through a modern high-gain amp. Play roots and fifths for power chords.",
     strip(0.68, low=1.0, reverb=0.04, pedals=[fx("gate", 0.3, 0.45, voice=1), fx("overdrive", 0.3, 0.6, voice=1, p3=0.6, p4=0.35), fx("amp2", 0.68, 0.55, voice=1, p3=0.42, p4=0.55), fx("cab", 0.7, 0.48, voice=0, p3=0.5, p4=0.55)]), vector=play(0.8, 1.0))
real("Electric Guitar - Fuzz Lead", "guitars", "Electric Guitar", "1969: a fuzz into a loud stack and a tape echo, with a finger that shakes the string. Bend with slide notes.",
     strip(0.7, reverb=0.1, pedals=[fx("fuzz", 0.62, 0.52, voice=0, p3=0.5, p4=0.5), fx("amp", 0.6, 0.52, voice=3, p3=0.5, p4=0.5), fx("cab", 0.6, 0.52, voice=0), fx("tapeecho", 0.32, 0.42, p3=0.35, mix=0.25)]),
     vector=play(0.8, 0.5), lfo=lfo("pitch", 5.4, 0.16), slideTime=0.09, release=0.1)
real("Muted Guitar", "guitars", "Muted Guitar", "The heel of the hand on the strings, clean: a dry pluck for funk, pop and trap.",
     strip(0.8, reverb=0.08, pedals=CLEAN), vector=play(0.55, 0.7))
real("Muted Guitar - Chug", "guitars", "Muted Guitar", "Palm mutes through a modern high-gain amp, played twice. Low notes, tight rhythm.",
     strip(0.7, low=1.5, reverb=0.03, pedals=[fx("gate", 0.35, 0.3, voice=1), fx("overdrive", 0.35, 0.6, voice=1, p3=0.65, p4=0.35), fx("amp2", 0.7, 0.55, voice=1, p3=0.45, p4=0.55), fx("cab", 0.72, 0.48, voice=0, p3=0.5, p4=0.6)]), vector=play(0.85, 1.0))

# ---- basses
real("Finger Bass", "basses", "Finger Bass", "Fingertips on flat strings, evened out by a compressor. Goes with everything.",
     strip(0.82, low=1.5, pedals=[fx("compressor", 0.5, 0.3)]))
real("Finger Bass - Soul", "basses", "Finger Bass", "The tone knob shut and the strings old: round and singing, as on 1960s records.",
     strip(0.84, low=2.5, high=-3.0, pedals=[fx("compressor", 0.6, 0.3, voice=2), fx("amp2", 0.25, 0.35, voice=3, p3=0.5, p4=0.35)]), cutoff=1100, warmth=0.72)
real("Rock Bass", "basses", "Rock Bass", "Round-wound strings through a valve amp and a tall cabinet. Drives a band.",
     strip(0.8, low=1.0, pedals=[fx("compressor", 0.5, 0.3), fx("amp2", 0.42, 0.5, voice=3, p3=0.5, p4=0.45), fx("cab", 0.6, 0.55, voice=3, p3=0.5, p4=0.5)]), vector=play(0.65))
real("Rock Bass - Grind", "basses", "Rock Bass", "Dirt on top, clean lows underneath. Doubles down-tuned guitars.",
     strip(0.78, low=2.0, pedals=[fx("compressor", 0.55, 0.3), fx("distortion", 0.55, 0.6, voice=2, p3=0.45, p4=0.45, mix=0.6, keep_sub=True), fx("cab", 0.65, 0.5, voice=3)]), vector=play(0.85))
real("Muted Bass", "basses", "Muted Bass", "Picked and damped: short, dry notes for disco, dub and 1960s pop.",
     strip(0.82, low=2.0, pedals=[fx("compressor", 0.5, 0.3)]))
real("Upright Bass", "basses", "Upright Bass", "Wood and air. For walking lines, folk and slow hip-hop.",
     strip(0.84, low=1.0, reverb=0.05, pedals=[fx("compressor", 0.4, 0.3, voice=2)]))

# ---- strings
real("String Section", "strings", "String Section", "Violins, violas, cellos and a bass playing together. Hold the notes; accents dig in.",
     strip(0.78, reverb=0.3))
real("String Section - Slow Pad", "strings", "String Section", "Strings that swell in and out: a bed for a break.",
     strip(0.76, high=-1.0, reverb=0.42), vector=play(0.3, 0.65), attack=0.55, release=1.4, cutoff=5200)
real("Short Strings", "strings", "Short Strings", "Bouncing bows. For driving eighths and sixteenths, as in a film score.",
     strip(0.78, reverb=0.24, pedals=[fx("compressor", 0.35, 0.3)]))
real("Pizzicato", "strings", "Pizzicato", "The whole section plucks. Light, a little sneaky.",
     strip(0.78, reverb=0.26))
real("Solo Violin", "strings", "Solo Violin", "One player with vibrato. For a melody on top.",
     strip(0.74, reverb=0.28, delay=0.05))
real("Harp", "strings", "Harp", "Let the notes ring over each other. Runs up and down are its language.",
     strip(0.78, reverb=0.3))

# ---- brass
real("Trumpet", "brass", "Trumpet", "Open and bright. Soft notes sing with vibrato, accents blare.",
     strip(0.74, reverb=0.18))
real("Muted Trumpet", "brass", "Muted Trumpet", "A metal mute in the bell: small, close, after midnight.",
     strip(0.76, reverb=0.24))
real("French Horns", "brass", "French Horns", "Warm and far away. For the theme of a film, or behind strings.",
     strip(0.78, reverb=0.36))
real("Horn Section", "brass", "Horn Section", "Trumpets, sax and trombone of a soul band. Hold a chord or punch it short.",
     strip(0.76, high=1.0, reverb=0.12, pedals=[fx("compressor", 0.45, 0.35)]))
real("Horn Section - One Finger", "brass", "Horn Section", "Every note plays a chord of the scale: a soul band on one finger.",
     strip(0.76, high=1.0, reverb=0.12, pedals=[fx("compressor", 0.45, 0.35)]), chord=True)
real("Horn Stabs", "brass", "Horn Stabs", "The same band, only short hits.",
     strip(0.76, high=1.0, reverb=0.14, pedals=[fx("compressor", 0.45, 0.35)]))
real("Film Brass", "brass", "Film Brass", "Trombones, horns, tuba, trumpets on top. Low and slow. Accents are enormous.",
     strip(0.78, low=1.0, reverb=0.36))

# ---- winds
real("Tenor Sax", "winds", "Tenor Sax", "Breathy with vibrato when it is soft, hoarse when it is pushed.",
     strip(0.76, reverb=0.2, delay=0.04))
real("Flute", "winds", "Flute", "Air and silver. For bossa, soul and slow intros.",
     strip(0.74, reverb=0.24))
real("Clarinet", "winds", "Clarinet", "Dark and hollow below, clear above.",
     strip(0.76, reverb=0.2))
real("Oboe", "winds", "Oboe", "Narrow, plaintive: one line that cuts through strings.",
     strip(0.72, reverb=0.26))
real("Harmonica", "winds", "Harmonica", "Out on the porch.",
     strip(0.74, reverb=0.16))
real("Harmonica - Chicago", "winds", "Harmonica", "Blown into a cheap microphone and a small amp turned up all the way.",
     strip(0.7, reverb=0.1, pedals=[fx("compressor", 0.4, 0.3), fx("amp", 0.6, 0.42, voice=0, p3=0.5, p4=0.4), fx("cab", 0.4, 0.45, voice=2), fx("tapeecho", 0.3, 0.2, p3=0.2, mix=0.22)]), cutoff=4200)

# ---- mallets
real("Vibraphone", "mallets", "Vibraphone", "Metal bars with the motor on: a slow pulse under every note.",
     strip(0.76, reverb=0.22), lfo=lfo("volume", 5.0, 0.28))
real("Marimba", "mallets", "Marimba", "Rosewood and soft mallets. For patterns that go round and round.",
     strip(0.8, reverb=0.16))
real("Glockenspiel", "mallets", "Glockenspiel", "Tiny steel bars, two octaves up. A touch of it is enough.",
     strip(0.66, reverb=0.26))
real("Tubular Bells", "mallets", "Tubular Bells", "A church tower in a studio. Long, solemn, a little scary.",
     strip(0.74, reverb=0.34))
real("Real Kalimba", "mallets", "Real Kalimba", "Metal tongues on a box, plucked with the thumbs.",
     strip(0.78, reverb=0.18))

# ------------------------------------------------------------------------------------------------ drum kits
KITS = {}


def hit(sound, vol=0.85, pan=0.0, decay=None, pitch=0.0, choke=0):
    p = {"sound": sound, "vol": vol, "pan": pan, "pitch": pitch, "choke": choke}
    if decay is not None:
        p["decay"] = decay
    return p


def real_kit(name, comment, track, kick, snare, clap, ch, oh, rim, tom, perc, style="real drums"):
    KITS[name] = {"kind": "drumkit", "format": 1, "name": name, "style": style, "comment": comment, "kit": "Lo-Fi Acoustic", "hardness": track["drive"],
                  "track": track, "pads": {"kick": kick, "snare": snare, "clap": clap, "ch": ch, "oh": oh, "rim": rim, "tom": tom, "perc": perc}}


real_kit("Rock Kit", "Big old drums, hit hard, in a good room. The last pad is a crash.",
         strip(0.86, drive=0.0, low=1.0, high=1.0, reverb=0.08, pedals=[fx("compressor", 0.45, 0.3), fx("punch", 0.5, 0.5)]),
         hit("Rock Kick", 1.0), hit("Rock Snare", 0.95), hit("Hand Claps", 0.8), hit("Rock Hat Closed", 0.8, -0.25, choke=1), hit("Rock Hat Open", 0.72, -0.25, choke=1),
         hit("Side Stick", 0.8), hit("Rock Tom Low", 0.92, -0.2), hit("Rock Crash", 0.66, 0.3))
real_kit("Metal Kit", "The rock drums tuned and pressed for heavy guitars: a clicking kick, a cracking snare, a china on the last pad.",
         strip(0.88, drive=0.12, low=1.5, high=2.0, reverb=0.05, pedals=[fx("compressor", 0.6, 0.3), fx("punch", 0.68, 0.4)]),
         hit("Rock Kick", 1.0, pitch=1.0, decay=0.4), hit("Rock Snare", 1.0, pitch=1.0), hit("Fat Snare", 0.8), hit("Rock Hat Closed", 0.76, -0.3, choke=1), hit("Rock Hat Open", 0.72, -0.3, choke=1),
         hit("Side Stick", 0.8), hit("Rock Tom Low", 0.95, -0.2, pitch=-2.0), hit("China", 0.6, 0.35))
real_kit("Soul Kit", "A dry, warm kit for soul, funk and disco, with a real tambourine and real claps.",
         strip(0.86, low=1.5, reverb=0.07, pedals=[fx("compressor", 0.5, 0.3)]),
         hit("Jazz Kick", 1.0, decay=0.5), hit("Fat Snare", 0.95, decay=0.6), hit("Hand Claps", 0.85), hit("Rock Hat Closed", 0.8, -0.2, choke=1), hit("Rock Hat Open", 0.66, -0.2, decay=0.6, choke=1),
         hit("Side Stick", 0.85), hit("Conga High", 0.85, 0.25), hit("Tambourine", 0.75, 0.3))
real_kit("Jazz Kit", "A small kit in a small club, played with sticks. The ride is on the OH pad, the foot hat on CH.",
         strip(0.9, reverb=0.14, pedals=[fx("compressor", 0.25, 0.3, voice=2)]),
         hit("Jazz Kick", 0.9), hit("Jazz Snare", 0.85), hit("Side Stick", 0.7), hit("Foot Hat", 0.9, -0.25), hit("Jazz Ride", 0.95, 0.25),
         hit("Jazz Hat Closed", 0.85, -0.25), hit("Jazz Tom High", 0.85, -0.15), hit("Jazz Crash", 0.6, 0.3))
real_kit("Brush Kit", "Brushes instead of sticks: the ride whispers on the OH pad.",
         strip(0.92, reverb=0.16, pedals=[fx("compressor", 0.3, 0.3, voice=2)]),
         hit("Jazz Kick", 0.8), hit("Brush Snare", 0.95), hit("Side Stick", 0.7), hit("Brush Hat", 0.95, -0.2), hit("Brush Ride", 1.0, 0.25),
         hit("Side Stick", 0.8), hit("Jazz Tom Low", 0.85, -0.15), hit("Shaker", 0.85, 0.3))
real_kit("Campfire Kit", "No drums at all: a wooden box to sit on, claps, a shaker, a tambourine, a triangle.",
         strip(0.88, low=1.5, reverb=0.1, pedals=[fx("compressor", 0.4, 0.3)]),
         hit("Cajon Low", 1.0), hit("Cajon Slap", 0.9), hit("Hand Claps", 0.8), hit("Shaker", 0.9, -0.25), hit("Tambourine", 0.75, 0.25),
         hit("Side Stick", 0.7), hit("Bongo Low", 0.8, -0.2), hit("Triangle", 0.55, 0.35))
real_kit("Latin Percussion", "Hands and sticks: congas, bongos, cowbell, claves, shaker and guiro.",
         strip(0.88, reverb=0.12, pedals=[fx("compressor", 0.35, 0.3)]),
         hit("Conga Low", 1.0, -0.15), hit("Conga High", 0.95, 0.1), hit("Bongo High", 0.85, 0.3), hit("Shaker", 0.9, -0.3), hit("Guiro", 0.8, 0.25),
         hit("Claves", 0.8, 0.2), hit("Bongo Low", 0.85, 0.3), hit("Cowbell", 0.7, -0.2))
real_kit("Film Drums", "Low toms tuned down in a hall, a side drum, cymbals that wash. For slow, large things.",
         strip(0.88, low=2.5, reverb=0.4, pedals=[fx("compressor", 0.5, 0.3)]),
         hit("Rock Tom Low", 1.0, pitch=-6.0), hit("Rock Tom High", 0.95, -0.2, pitch=-3.0), hit("Fat Snare", 0.7), hit("Shaker", 0.8, -0.25), hit("Jazz Crash", 0.7, 0.3),
         hit("Side Stick", 0.7), hit("Rock Tom Low", 0.95, 0.2, pitch=-2.0), hit("China", 0.5, -0.3, pitch=-5.0))
real_kit("House Hands", "A 909 kick and clap under real shakers, congas, cowbell and hats.",
         strip(0.84, low=1.0, reverb=0.1, pedals=[fx("compressor", 0.45, 0.3)]),
         {"vol": 0.95}, hit("Conga High", 0.85, 0.15), {"vol": 0.8}, hit("Shaker", 0.95, -0.25), hit("Rock Hat Open", 0.7, 0.2, decay=0.45),
         hit("Claves", 0.75, 0.2), hit("Conga Low", 0.95, -0.25), hit("Cowbell", 0.6, 0.3))
KITS["House Hands"]["kit"] = "909 Punch"

# ------------------------------------------------------------------------------------------------ the library's grooves, played by the band
GROOVES = {}
ms.KITS.update(KITS)
ms.INSTRUMENTS.update(PRESETS)
TRACKS = ms.TRACKS


def groove_of(name):
    if name in ms.GROOVES:
        return json.loads(json.dumps(ms.GROOVES[name]))
    for f in sorted(os.listdir(os.path.join(ms.LIB, "grooves"))):
        j = json.load(open(os.path.join(ms.LIB, "grooves", f), encoding="utf-8"))
        if j.get("name") == name:
            return j
    raise SystemExit("no groove called '%s'" % name)


def power(ns):
    """single notes as power chords: root, fifth, octave; the root moves up where a guitar has no such low string"""
    out = []
    for n in ns:
        d = n["degree"] if n["degree"] >= 0 else n["degree"] + 7
        out += [dict(n, degree=d + k) for k in (0, 4, 7)]
    return out


def fifths(ns):
    return [dict(n, degree=n["degree"] + k) for n in ns for k in (0, 4)]


def by_the_band(example, parts, kit=None, sounds=None, lines=None, steps=None):
    """The grooves of a style example with real sounds. sounds: track -> preset, or (preset, gain, octave); the notes keep the
    octave they were written for unless one is given. lines: track -> what happens to its notes. steps: part -> pad rows."""
    for part in parts:
        g = groove_of("%s: %s" % (example, part))
        if kit:
            g["drums"].pop("kit", None)
            g["drums"]["drumkit"] = {k: v for k, v in KITS[kit].items() if k not in ("kind", "format", "name", "style", "comment")}
        g["drums"].setdefault("steps", {}).update((steps or {}).get(part, {}))
        for s in g["synths"]:
            want = (sounds or {}).get(s["track"])
            if want:
                name, gain, octave = (want + (None,))[:3] if isinstance(want, tuple) else (want, 1.0, None)
                ins = louder(ms.library_instrument(name), gain) if gain != 1.0 else json.loads(json.dumps(ms.library_instrument(name)))
                ins["octave"] = s["instrument"].get("octave", 0) if octave is None else octave
                if s["instrument"].get("chord") and s["track"] not in (lines or {}):
                    ins["chord"] = True                       # its notes were written as roots of chords
                s["instrument"] = ins
            if s["track"] in (lines or {}):
                s["notes"] = lines[s["track"]](s["notes"])
        g["comment"] = "Played by real instruments. " + g.get("comment", "")
        GROOVES[g["name"]] = g


by_the_band("Garage Door 124", ["Verse Drive", "Chorus Open", "Half-Time Bridge", "Tom Fill"], "Rock Kit",
            {"bass": ("Rock Bass", 1.0, -1), "lead": ("Electric Guitar - Fuzz Lead", 1.0), "syn3": ("Electric Guitar - Crunch", 0.8, -1), "syn4": ("Electric Guitar - Wide Chorus", 0.8)},
            {"syn3": power})
by_the_band("Seven String 96", ["Bounce Riff", "Chorus Wall", "Clean Verse", "Stop Fill"], "Metal Kit",
            {"bass": ("Rock Bass - Grind", 1.0, -2), "lead": ("Electric Guitar - Fuzz Lead", 0.95), "syn3": ("Electric Guitar - Wall", 0.75, -1), "syn4": "Electric Guitar - Wide Chorus"},
            {"syn3": fifths}, {"Chorus Wall": {"perc": "X...............|................"}})
by_the_band("Mirror Ball 116", ["Four on the Floor", "Strings Lift", "Filter Break", "Tom Fill"], "Soul Kit",
            {"bass": ("Finger Bass", 1.0, -2), "lead": ("String Section", 1.0), "syn3": ("Horn Section - One Finger", 1.1, 0), "syn4": ("Muted Guitar", 0.8)})
by_the_band("Kingston Tape 76", ["One Drop", "Steppers", "Dub Break", "Timbale Fill"], "Soul Kit",
            {"bass": ("Finger Bass - Soul", 1.0, -2), "syn4": ("Jazz Guitar - Skank", 1.0)})
by_the_band("Blue Room 88", ["Late Night Pocket", "Vibes Head", "Keys Alone", "Turnaround"], "Brush Kit",
            {"bass": ("Upright Bass", 0.8, -1), "lead": ("Vibraphone", 1.6), "syn3": ("Electric Piano - Suitcase", 0.7)})
by_the_band("Sun Drum 122", ["Sun Groove", "Kalimba Lift", "Hand Drum Break", "Conga Fill"], "House Hands",
            {"lead": ("Real Kalimba", 0.9), "syn3": ("Marimba", 0.8)})
by_the_band("Glass River 174", ["Two-Step Roller", "Rolling Lift", "Air Break", "Snare Roll Fill"], None,
            {"lead": ("Vibraphone", 1.3), "syn3": ("Electric Piano", 0.8)})
by_the_band("Dusty Vinyl 84", ["BoomBap Dilla Swing", "LoFi Minimal Dusty Verse", "LoFi Chill Breakdown", "BoomBap Ghost Snare Fill"], None,
            {"bass": ("Upright Bass", 1.0), "lead": ("Upright Piano - Dusty Tape", 1.0)})
for _n in list(GROOVES):                                       # the pad changes chords together with the piano
    if _n.startswith("Dusty Vinyl 84"):
        for _t in GROOVES[_n]["synths"]:
            if _t["track"] == "syn4" and [(n["step"], n["degree"]) for n in _t["notes"]] == [(0, 0), (8, 3)]:
                _t["notes"] = notes("0:0:10 10:3:4 14:4:2")

# ------------------------------------------------------------------------------------------------ new styles: a band, no synthesizers
_before = len(ms.EXAMPLES)

# ---- folk (four bars: G, D, Em, C)
R_FOLK = [0, -3, -2, 3]
PICK_FOLK = bars("0:-7:8! 2:4:5 4:0:6 6:7:5 8:-3:7 10:4:5 12:2:4 14:7:2", R_FOLK)
STRUM_FOLK = bars("0:0:4! 4:0:2 6:0:4 10:0:2 12:0:2! 14:0:2", R_FOLK)
BASS_FOLK = "0:0:7! 8:-3:6 14:-1:2 | 16:-3:7! 24:-6:6 30:-3:2 | 32:-2:7! 40:-5:6 46:-3:2 | 48:-4:7! 56:-7:4 60:-2:2 62:-1:2"
HARP_FOLK = "0:4:4 4:2:2 6:4:2 8:7:6 14:4:2 | 16:4:3 19:2:3 22:1:8 | 32:2:4 36:1:2 38:0:2 40:1:4 44:2:4 | 48:0:12"
HARP_FOLK2 = "0:7:6 6:8:2 8:9:6 14:7:2 | 16:8:4 20:7:2 22:4:8 | 32:5:4 36:4:2 38:2:2 40:4:6 | 48:3:4 52:2:4 56:0:8"
ms.style_set("Campfire 96", "acoustic / folk", "Acoustic / Folk",
             "No plug needed: a picked and a strummed steel guitar, an upright bass, a harmonica, a wooden box for a drum.",
             96, 0.08, "G", "major", "Campfire Kit",
             [("Upright Bass", 0.75), ("Harmonica", 1.3), ("Steel Guitar", 0.85), ("Steel Guitar - Strum", 0.45)],
             [("Porch Picking", 4,
               {"kick": "x.......x.......", "snare": "....x.......x...", "ch": "x.x.x.x.x.x.x.x."},
               BASS_FOLK, "", PICK_FOLK, ""),
              ("Everybody Sings", 4,
               {"kick": "x.....x.x.......", "snare": "....x.......x...", "clap": "....X.......X...", "ch": "x.x.x.x.x.x.x.x.",
                "oh": "..x...x...x...x.", "perc": "x...............|................|................|................"},
               BASS_FOLK, HARP_FOLK, PICK_FOLK, STRUM_FOLK),
              ("Just the Two of Them", 4,
               {"ch": "x...x...x...x..."},
               "", HARP_FOLK2, PICK_FOLK, ""),
              ("Box Fill", 4,
               {"kick": "x.......x.......|x.......x.......|x.......x.......|x.....x.x.......", "snare": "....x.......x...|....x.......x...|....x.......x...|....x.....xxx.xx",
                "ch": "x.x.x.x.x.x.x.x.", "tom": "................|................|................|..........x..x.."},
               BASS_FOLK, "", PICK_FOLK, STRUM_FOLK)],
             "ABDBCABBD")

# ---- piano ballad (four bars: Bm, G, D, A)
R_ROAD = [-2, -4, 0, -3]
PIANO_ROAD = bars("0:[-7,0]:14! 2:4:4 4:7:4 6:9:6 8:11:5 10:9:4 12:7:3 14:4:2", R_ROAD)
PIANO_ROAD2 = bars("0:[-7,0]:16! 0:[4,7,9]:4 4:[4,7,9]:4 8:[4,7,9]:4! 12:[4,7,9]:2 14:[4,7,9]:2", R_ROAD)
STRINGS_ROAD = "0:[7,9,12]:16 | 16:[7,10,12]:16 | 32:[7,9,11]:16 | 48:[6,8,11]:16"
VIOLIN_ROAD = "0:9:6 6:8:2 8:7:8 | 16:10:6 22:9:2 24:7:8 | 32:11:6 38:9:2 40:12:4 44:11:4 | 48:8:8 56:6:6"
ms.style_set("Long Road Home 72", "piano ballad", "Piano Ballad",
             "A grand piano carries everything. Strings come in behind it, then a violin, then the drums open up.",
             72, 0.0, "D", "major", "Rock Kit",
             [("Finger Bass", 0.9), ("Solo Violin", 1.1), ("Grand Piano", 0.75), ("String Section", 0.4)],
             [("Alone at the Piano", 4,
               {"rim": "....x.......x...", "kick": "x.........x....."},
               bars("0:0:15", R_ROAD), "", PIANO_ROAD, ""),
              ("Doors Open", 4,
               {"kick": "x.....x...x.....", "snare": "....X.......X...", "ch": "x.x.x.x.x.x.x.x.",
                "perc": "X...............|................|................|................"},
               bars("0:0:6! 6:0:2 8:0:6 14:0:2", R_ROAD), VIOLIN_ROAD, PIANO_ROAD2, STRINGS_ROAD),
              ("Strings Only", 4,
               {"ch": "x...x...x...x..."},
               "", VIOLIN_ROAD, bars("0:[-7,0]:16 4:4:12 8:7:8", R_ROAD), STRINGS_ROAD),
              ("Rise", 4,
               {"kick": "x.........x.....|x.........x.....|x.........x.....|x.....x.x.x.x.x.",
                "snare": "....x.......x...|....x.......x...|....x.......x...|....X...x.x.xxxx", "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.........",
                "tom": "................|................|................|..........x...x."},
               bars("0:0:6! 8:0:6", R_ROAD), "", PIANO_ROAD, STRINGS_ROAD)],
             "ACDBABDBC")

# ---- swing (one bar here is two bars of jazz: Dm7 G7 | Cmaj7 Fmaj7 | Bm7b5 Em7 | Am7)
WALK = " ".join("%d:%d:2%s" % (2 * i, d, "!" if i % 4 == 0 else "") for i, d in enumerate(
    [-4, -3, -2, 0, -1, 1, 3, 1, 2, 1, 0, -1, -2, 0, 2, 0, 1, 0, -1, -2, -3, -1, 1, -1, 0, 2, 4, 3, 2, 1, 0, -3]))
CHORDS_SWING = ["[-2,0,2,4]", "[-2,0,1,3]", "[-3,-1,0,3]", "[-3,-1,0,2]", "[-4,-2,0,1]", "[-4,-1,1]", "[-5,-3,-1,1]", "[-5,-3,-1,0]"]
COMP_SWING = " ".join("%d:%s:%d" % (8 * i + a, c, n) for i, c in enumerate(CHORDS_SWING) for a, n in (((0, 2), (3, 3)) if i % 2 == 0 else ((3, 2), (6, 1))))
HEAD_SWING = ("0:4:3 3:5 4:4:2 6:3:2 | 8:1:4 13:0 14:1:2 | 16:2:3 19:3 20:4:4 | 24:7:2 26:6 27:4:4 | "
              "32:3:3 35:4 36:5:4 | 40:4:2 42:6:2 44:8:3 47:6 | 48:7:6 54:4:2 | 56:2:2 58:0:6")
SOLO_SWING = ("0:3:2 2:5 3:7 4:9:2 6:7 7:5 | 8:6:3 11:5 12:3:2 14:1 15:3 | 16:4:4 22:2 23:4 | 24:5:2 26:4 27:2 28:0:4 | "
              "32:1:2 34:3 35:5 36:7:2 38:5 39:3 | 40:4:3 43:3 44:1:2 46:-1 | 48:0:6 54:2 55:4 | 56:7:2 58:6 59:4 60:2:3")
RIDE_SWING, FOOT_SWING = "x.xxx.xxx.xxx.xx", "..x...x...x...x."
ms.style_set("Smoky Cellar 80", "jazz / swing", "Jazz Swing",
             "A quartet at one in the morning: a walking upright bass, a ride cymbal, piano, a muted trumpet; the guitar takes a solo.",
             80, 0.33, "A", "minor", "Jazz Kit",
             [("Upright Bass", 0.65), ("Muted Trumpet", 1.15), ("Upright Piano", 0.75), ("Jazz Guitar", 1.1)],
             [("Walking In", 4,
               {"oh": RIDE_SWING, "ch": FOOT_SWING, "kick": "x...............|........x.......", "snare": "................|...x............|................|......x....x...."},
               WALK, "", COMP_SWING, ""),
              ("The Tune", 4,
               {"oh": RIDE_SWING, "ch": FOOT_SWING, "kick": "x.......x.......", "snare": "...........x....|................|......x.........|...x......x....."},
               WALK, "", COMP_SWING, ""),
              ("Guitar Solo", 4,
               {"oh": RIDE_SWING, "ch": FOOT_SWING, "rim": "................|......x.........|................|..x...x........."},
               WALK, "", "", SOLO_SWING),
              ("Trading Fours", 4,
               {"oh": RIDE_SWING + "|" + RIDE_SWING + "|" + RIDE_SWING + "|x.......x.......", "ch": FOOT_SWING,
                "kick": "x...............|........x.......|x...............|x.....x..x....x.", "snare": "................|...x............|......x.........|..xx.x..x.x3..x.",
                "tom": "................|................|................|....x..x...x.x..", "perc": "................|................|................|..............x."},
               WALK, "", COMP_SWING, "")],
             "ABBCABBD")
for _p in ("The Tune", "Trading Fours"):                       # the trumpet: written an octave below where a trumpet starts out
    ms.GROOVES["Smoky Cellar 80: " + _p]["synths"][1]["notes"] = sorted(notes(HEAD_SWING), key=lambda n: (n["step"], n["degree"]))
for _p in ("Walking In", "The Tune", "Guitar Solo", "Trading Fours"):
    ms.GROOVES["Smoky Cellar 80: " + _p]["synths"][1]["instrument"]["octave"] = 0

# ---- soul (four bars: Bb, Gm, Cm, F)
R_SOUL = [0, -2, 1, -3]
BASS_CHOIR = bars("0:0:3! 3:0 6:4:2 8:5:2! 10:4:2 12:2:2 14:-1:2", R_SOUL)
PIANO_CHOIR = " ".join("%d:%s:3%s" % (16 * b + s, c, "!" if s % 8 == 4 else "") for b, c in enumerate(["[0,2,4]", "[0,2,5]", "[1,3,5]", "[-1,1,4]"]) for s in (0, 4, 8, 12))
HORNS_CHOIR = ("0:[2,4,7]:3! 6:[2,4,7]:2 8:[4,7,9]:4! | 16:[0,2,5]:3! 22:[0,2,5]:2 24:[2,5,7]:4! | "
               "32:[1,3,5]:3! 38:[1,3,5]:2 40:[3,5,8]:4! | 48:[1,4,6]:3! 54:[1,4,6]:2 56:[4,6,8]:6!")
CHOP = bars("4:0:2! 12:0:2!", [0, -2, 1, -3])
ms.style_set("Corner Choir 104", "soul / funk", "Soul",
             "A band in its Sunday suits: a singing bass, piano on every beat, a guitar on two and four, tambourine, and horns that answer.",
             104, 0.1, "Bb", "major", "Soul Kit",
             [("Finger Bass - Soul", 0.9), ("Horn Section", 0.5), ("Upright Piano", 0.5), ("Jazz Guitar - Skank", 1.0)],
             [("Rhythm Section", 4,
               {"kick": "x.....x.x..x....", "snare": "....X.......X...", "ch": "x.x.x.x.x.x.x.x.", "perc": "x.x.X.x.x.x.X.x."},
               BASS_CHOIR, "", PIANO_CHOIR, CHOP),
              ("Horns Answer", 4,
               {"kick": "x.....x.x..x....", "snare": "....X.......X...", "clap": "....x.......x...", "ch": "x.x.x.x.x.x.x.x.", "perc": "x.x.X.x.x.x.X.x.",
                "oh": "..............x.|................"},
               BASS_CHOIR, HORNS_CHOIR, PIANO_CHOIR, CHOP),
              ("Claps and Voices", 4,
               {"clap": "....X.......X...", "perc": "x.x.X.x.x.x.X.x.", "tom": "..x..x....x..x.."},
               bars("0:0:8!", R_SOUL), "0:[2,4,7]:14 | 16:[0,2,5]:14 | 32:[1,3,5]:14 | 48:[1,3,4]:14", "", CHOP),
              ("Snare Fill", 4,
               {"kick": "x.....x.x..x....|x.....x.x..x....|x.....x.x..x....|x.....x.x.......", "snare": "....X.......X...|....X.......X...|....X.......X...|....X...xx.xx.xx",
                "ch": "x.x.x.x.x.x.x.x.", "perc": "x.x.X.x.x.x.X.x."},
               BASS_CHOIR, "56:[4,6,8]:2! 58:[4,6,8] 60:[3,4,6]:3!", PIANO_CHOIR, CHOP)],
             "ABDBCABBD")
for _g in list(ms.GROOVES):
    if _g.startswith("Corner Choir 104"):
        ms.GROOVES[_g]["synths"][0]["instrument"]["octave"] = -2
        ms.GROOVES[_g]["synths"][1]["instrument"]["octave"] = 0

# ---- bossa nova (four bars: Dmaj7 | Em7 A7 | F#m7 Bm7 | Em7 A7)
GUITAR_TIDE = ("0:[2,4,6,8]:2 3:[2,4,6,8]:2 6:[2,4,6,8]:3 10:[2,4,6,8]:2 13:[2,4,6,8]:2 | "
               "16:[3,5,7,8]:2 19:[3,5,7,8]:2 22:[3,6,9]:3 26:[3,6,9]:2 29:[3,6,8]:2 | "
               "32:[4,6,8,9]:2 35:[4,6,8,9]:2 38:[4,5,7,9]:3 42:[4,5,7,9]:2 45:[4,5,7,9]:2 | "
               "48:[3,5,7,8]:2 51:[3,5,7,8]:2 54:[3,6,9]:3 58:[3,6,9]:2 61:[3,6,8]:2")
BASS_TIDE = ("0:0:3! 3:4 4:4:3 7:0 8:0:3 11:4 12:4:3 15:1 | 16:1:3! 19:5 20:5:3 23:4 24:4:3! 27:1 28:1:3 31:2 | "
             "32:2:3! 35:6 36:6:3 39:5 40:5:3! 43:2 44:2:3 47:1 | 48:1:3! 51:5 52:5:3 55:4 56:4:3! 59:1 60:-3:3 63:-1")
FLUTE_TIDE = "0:9:6 6:8:2 8:6:6 14:4:2 | 16:7:6 22:6:2 24:5:3 27:3:5 | 32:8:6 38:7:2 40:5:6 46:4:2 | 48:5:4 52:4:2 54:5:2 56:6:8"
# the strings stay clear of the guitar's sevenths: a semitone next to them would only grate
STRINGS_TIDE = "0:[8,9,11]:16 | 16:[8,12,15]:8 24:[8,11,13]:8 | 32:[8,9,11]:8 40:[9,12,14]:8 | 48:[8,12,15]:8 56:[8,11,13]:8"
CLAVE_TIDE, KICK_TIDE = "x..x..x...x..x..", "x..xx..xx..xx..x"
ms.style_set("Evening Tide 68", "bossa nova", "Bossa Nova",
             "A nylon guitar, a soft kick, the clave on the rim, a shaker, and a flute that takes its time.",
             68, 0.0, "D", "major", "Brush Kit",
             [("Upright Bass", 0.75), ("Flute", 1.1), ("Nylon Guitar", 0.95), ("String Section - Slow Pad", 0.24)],
             [("Guitar and Shaker", 4,
               {"kick": KICK_TIDE, "rim": CLAVE_TIDE, "perc": "xxxxxxxxxxxxxxxx", "ch": "..x...x...x...x."},
               BASS_TIDE, "", GUITAR_TIDE, ""),
              ("Flute over the Bay", 4,
               {"kick": KICK_TIDE, "rim": CLAVE_TIDE, "perc": "xxxxxxxxxxxxxxxx", "oh": "x.x.x.x.x.x.x.x."},
               BASS_TIDE, FLUTE_TIDE, GUITAR_TIDE, STRINGS_TIDE),
              ("Tide Goes Out", 4,
               {"perc": "x.x.x.x.x.x.x.x."},
               "0:0:14 | 16:1:7 24:-3:7 | 32:2:7 40:-2:7 | 48:1:7 56:-3:7", FLUTE_TIDE,
               "0:[2,4,6,8]:14 | 16:[3,5,7,8]:7 24:[3,6,8]:7 | 32:[4,6,8,9]:7 40:[4,5,7,9]:7 | 48:[3,5,7,8]:7 56:[3,6,8]:7", STRINGS_TIDE),
              ("Rim Fill", 4,
               {"kick": KICK_TIDE, "rim": CLAVE_TIDE + "|" + CLAVE_TIDE + "|" + CLAVE_TIDE + "|x..x..x...xx.xxx", "perc": "xxxxxxxxxxxxxxxx",
                "tom": "................|................|................|........x..x..x."},
               BASS_TIDE, "", GUITAR_TIDE, "")],
             "ABCBADBC")

# ---- 1970s rock (A dorian: a riff on A, a chord of D)
RIFF_FIELD = ("0:[0,4]:3! 3:0 4:2:2 6:3:2 8:[3,7]:3! 11:2 12:0:2 14:-1:2 | 16:[0,4]:3! 19:0 20:2:2 22:3:2 24:4:2! 26:3:2 28:2:2 30:0:2 | "
              "32:[0,4]:3! 35:0 36:2:2 38:3:2 40:[3,7]:3! 43:2 44:0:2 46:-1:2 | 48:[0,4]:3! 51:0 52:2:2 54:3:2 56:[3,7]:2! 58:[2,6]:2! 60:[0,4]:4!")
BASS_FIELD = ("0:0:3! 3:0 4:2:2 6:3:2 8:3:3! 11:2 12:0:2 14:-1:2 | 16:0:3! 19:0 20:2:2 22:3:2 24:4:2! 26:3:2 28:2:2 30:0:2 | "
              "32:0:3! 35:0 36:2:2 38:3:2 40:3:3! 43:2 44:0:2 46:-1:2 | 48:0:3! 51:0 52:2:2 54:3:2 56:3:2! 58:2:2! 60:0:4!")
ORGAN_FIELD = " | ".join("%d:[0,2,4]:8 %d:[0,3,5]:8" % (16 * b, 16 * b + 8) for b in range(3)) + " | 48:[0,2,4]:8 56:[0,3,5]:2 58:[-1,2,4]:2 60:[0,2,4]:4"
SOLO_FIELD = ("0:7:2! 2:9:2 4:10:4 8:11:2~ 10:10:2~ 12:9:2 14:7:2 | 16:6:3 19:7:5 24:9:2 26:10:2~ 28:9:4~ | "
              "32:11:4! 36:13:4~ 40:14:6 46:13:2~ | 48:11:2 50:10:2 52:9:2 54:7:2 56:5:2 58:6:2 60:7:4")
ms.style_set("Open Field 108", "70s rock", "70s Rock",
             "Half a million people and a wall of amplifiers: a riff in unison with the bass, an organ through a turning speaker, a fuzz solo.",
             108, 0.12, "A", "dorian", "Rock Kit",
             [("Rock Bass", 0.8), ("Electric Guitar - Fuzz Lead", 0.95), ("Electric Guitar - Crunch", 0.8), ("KY - Jazz Organ Leslie", 0.3)],
             [("The Riff", 4,
               {"kick": "x..x..x.x.......", "snare": "....X.......X..x", "ch": "x.x.x.x.x.x.x.x.", "perc": "X...............|................|................|................"},
               BASS_FIELD, "", RIFF_FIELD, ""),
              ("Fuzz Solo", 4,
               {"kick": "x..x..x.x.x.....", "snare": "....X.......X..x", "oh": "x...x...x...x...", "perc": "X...............|................|X...............|................"},
               BASS_FIELD, SOLO_FIELD, "", ORGAN_FIELD),
              ("Drum Circle", 4,
               {"kick": "x.......x.......", "tom": "x..x..x.x..x..x.", "clap": "....x.......x..."},
               "0:0:14! | 16:3:14 | 32:0:14! | 48:3:14", "", "", ORGAN_FIELD),
              ("Round the Kit", 4,
               {"kick": "x..x..x.x.......|x..x..x.x.......|x..x..x.x.......|x...x...x...x...", "snare": "....X.......X..x|....X.......X..x|....X.......X..x|xxx.xxx.....x.xx",
                "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|................", "tom": "................|................|................|........xxx.x..."},
               BASS_FIELD, "", RIFF_FIELD, ORGAN_FIELD)],
             "ADBDCABD")
for _g in list(ms.GROOVES):
    if _g.startswith("Open Field 108"):
        ms.GROOVES[_g]["synths"][0]["instrument"]["octave"] = -2
        ms.GROOVES[_g]["synths"][2]["instrument"]["octave"] = -1

# ---- film score (four bars: Dm, Bb, F, C)
R_FILM = [0, -2, 2, -1]
RUN_FILM = bars("0:[0,7]! 2:0 3:0 4:4! 6:0 7:0 8:[2,9]! 10:0 11:0 12:4! 14:2 15:0", R_FILM)
LOW_FILM = "0:[0,4]:15! | 16:[-2,2]:15! | 32:[2,6]:15! | 48:[-1,3]:15!"
HIGH_FILM = "0:[7,9,11]:16 | 16:[7,9,12]:12 28:[7,9,11]:4 | 32:[6,9,11]:16 | 48:[6,8,10]:16"
THEME_FILM = "0:4:8! 8:7:6! 14:6:2 | 16:5:12! 28:4:4 | 32:6:8! 40:9:6! 46:8:2 | 48:6:8! 56:8:8!"
ms.style_set("Last Frontier 90", "film score", "Film Score",
             "An orchestra on a hill: short strings that never stop, low brass, a theme for the horns, drums in a hall.",
             90, 0.0, "D", "minor", "Film Drums",
             [("Film Brass", 0.5), ("French Horns", 0.6), ("Short Strings", 0.75), ("String Section", 0.42)],
             [("Strings on the Move", 4,
               {"kick": "x...............|........x.......", "ch": "x.x.x.x.x.x.x.x."},
               "", "", RUN_FILM, "0:0:16 | 16:-2:16 | 32:2:16 | 48:-1:16"),
              ("The Theme", 4,
               {"kick": "X.....x...x.....|X.....x...x.x...", "tom": "....x.......x...|....x.......x.x.", "ch": "x.x.x.x.x.x.x.x.", "oh": "X...............|................|................|................"},
               LOW_FILM, THEME_FILM, RUN_FILM, HIGH_FILM),
              ("Before the Storm", 4,
               {"kick": "x...............|................"},
               "", "0:4:12 | 16:5:12 | 32:6:8 40:4:6 | 48:3:12", "", HIGH_FILM),
              ("Drum Rise", 4,
               {"kick": "x.......x.......|x.......x.......|x...x...x...x...|x.x.x.x.x.x.x.x.", "tom": "....x.......x...|....x.......x...|..x...x...x...x.|.x.x.x.x.x.x.x.x",
                "clap": "................|................|........x.x.x.x.|xxxxxxxxxxxxxxxx", "ch": "x.x.x.x.x.x.x.x."},
               LOW_FILM, "", RUN_FILM, HIGH_FILM)],
             "AABCADBB")

# ---- blues (twelve bars: Am / Dm Am / F Em Am Em)
R_BLUES = [0, 0, 0, 0, 3, 3, 0, 0, -2, -3, 0, -3]
BASS_BLUES = bars("0:0:3! 3:0 4:4:3 7:4 8:6:3! 11:6 12:7:3 15:4", R_BLUES)
COMP_BLUES = bars("4:[2,4,6]:2! 7:[2,4,6] 12:[2,4,6]:2! 15:[2,4,6]", R_BLUES)
PIANO_BLUES = bars("2:[7,9] 6:[7,9] 10:[7,9] 14:[7,9]", R_BLUES)
HARP_BLUES = ("0:0:3! 3:2:2~ 6:3:2 8:4:6 | 20:3:2 22:2:2 24:0:6 | 32:0:3! 35:2:2~ 38:3:2 40:4:4 44:6:3 | 48:4:4 52:2:2 54:0:8 | "
              "64:3:3! 67:4:2 70:6:2 72:7:6 | 84:6:2 86:4:2 88:3:6 | 96:4:3! 99:2:2 102:0:8 | 118:-1:2 120:0:6 | "
              "128:7:6! 134:6:2 136:4:6 | 144:6:6! 150:4:2 152:1:6 | 160:0:8! 168:-1:2 170:0:4 | 184:2:2 186:1:2 188:-1:3")
SHUFFLE_HAT = "x..xx..xx..xx..x"
ms.style_set("Midnight Freight 66", "blues", "Blues",
             "Twelve bars, slow, with a shuffle: a harmonica through a small amp, a walking bass, guitar and piano in the gaps.",
             66, 0.33, "A", "minor", "Soul Kit",
             [("Finger Bass - Soul", 0.7), ("Harmonica - Chicago", 0.85), ("Jazz Guitar", 0.8), ("Upright Piano", 0.9)],
             [("Shuffle", 12,
               {"kick": "x.......x..x....", "snare": "....X.......X...", "ch": SHUFFLE_HAT},
               BASS_BLUES, "", COMP_BLUES, ""),
              ("Harp Solo", 12,
               {"kick": "x.......x..x....", "snare": "....X.......X...", "ch": SHUFFLE_HAT, "perc": "....x.......x..."},
               BASS_BLUES, HARP_BLUES, COMP_BLUES, PIANO_BLUES),
              ("Stop Time", 12,
               {"kick": "x...............", "snare": "x...............", "ch": "....x.......x..."},
               bars("0:0:3! 3:0:2", R_BLUES), HARP_BLUES, bars("0:[2,4,6]:3!", R_BLUES), ""),
              ("Last Call", 12,
               {"kick": "x.......x..x....", "snare": "|".join(["....X.......X..."] * 11 + ["....X...x..xx.xx"]), "ch": SHUFFLE_HAT},
               BASS_BLUES, "", COMP_BLUES, PIANO_BLUES)],
             "ABCBD")
for _g in list(ms.GROOVES):
    if _g.startswith("Midnight Freight 66"):
        ms.GROOVES[_g]["synths"][0]["instrument"]["octave"] = -2

for _set, _g in (("Evening Tide 68", 0.72), ("Last Frontier 90", 0.75)):      # drums that would stand in front of the band
    for _n, _d in ms.GROOVES.items():
        if _n.startswith(_set):
            _d["drums"]["drumkit"] = json.loads(json.dumps(_d["drums"]["drumkit"]))      # each groove its own copy
            _t = _d["drums"]["drumkit"]["track"]
            _t["level"] = round(_t["level"] * _g, 3)

NEW = ms.EXAMPLES[_before:]
for _e in NEW:
    for _n in _e["grooves"]:
        GROOVES[_n] = ms.GROOVES[_n]


def write(folder, name, data):
    path = os.path.join(OUT, folder, ms.slug(name) + ".json")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write("\n")


if __name__ == "__main__":
    for folder, items in (("instruments", PRESETS), ("drumkits", KITS), ("grooves", GROOVES)):
        have = os.path.join(OUT, folder)
        for f in os.listdir(have) if os.path.isdir(have) else []:
            os.remove(os.path.join(have, f))                 # everything in these folders is written by this script
        for n, d in items.items():
            assert len(n) <= 48, n
            write(folder, n, d)
    styles = json.load(open(ms.STYLES, encoding="utf-8"))
    names = {e["name"] for e in NEW}
    styles["styles"] = sorted([e for e in styles["styles"] if e["name"] not in names] + NEW, key=lambda e: e["name"].lower())
    with open(ms.STYLES, "w", encoding="utf-8") as f:
        json.dump(styles, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print("%d presets, %d drum kits, %d grooves (%d of them new), %d style examples" % (
        len(PRESETS), len(KITS), len(GROOVES), sum(len(e["grooves"]) for e in NEW), len(styles["styles"])))
