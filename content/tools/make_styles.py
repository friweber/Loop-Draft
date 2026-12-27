#!/usr/bin/env python3
"""Writes the second sound and groove collection of Loop Draft: drum kits, synth presets and groove sets for the
styles the first collection did not have (trap, UK garage, dubstep, disco, rock, nu metal, reggae, electro, liquid
drum & bass, afro house, neo soul), and the list of style examples the apps offer as "one tap: sound, or sound and tune".

    python3 content/tools/make_styles.py            # writes into content/library/ and content/styles/styles.json

Everything is written in the public content format (docs/CONTENT_FORMAT.md), so each file can also be edited by hand
afterwards; running the script again overwrites the files it owns (their names are listed at the end of a run).
Check the result with:  ./engine/build/ld_content check content/library/*/*.json

Nothing in here has been judged by ear. The sounds were designed from how the engines work and checked by
measuring the rendered audio (level, where its energy sits); the patterns follow the usual figures of each style.
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = os.path.join(ROOT, "content", "library")
STYLES = os.path.join(ROOT, "content", "styles", "styles.json")


def slug(name):
    return re.sub(r"-+", "-", re.sub(r"[^a-z0-9]+", "-", name.lower())).strip("-")[:60]


# ------------------------------------------------------------------------------------------------ small helpers

def syn(pitch, drop, drop_time, length, tone, noise, noise_freq=3000, fm=0.0, fm_ratio=2.0, drive=0.2, click=0.2):
    """A synthesized drum (see "Drum kit" in docs/CONTENT_FORMAT.md)."""
    return {"pitch": pitch, "drop": drop, "dropTime": drop_time, "length": length, "tone": tone, "noise": noise,
            "noiseFreq": noise_freq, "fm": fm, "fmRatio": fm_ratio, "drive": drive, "click": click}


def pad(vol=0.85, pan=0.0, pitch=0.0, decay=0.45, choke=0, synth=None):
    p = {"vol": vol, "pan": pan, "pitch": pitch, "decay": decay, "choke": choke}
    if synth:
        p["synth"] = synth
    return p


def fx(kind, amount=0.5, rate=0.4, voice=0, p3=None, p4=None, mix=None, keep_sub=False, sync=False):
    e = {"type": kind, "amount": amount, "rate": rate}
    if voice:
        e["voice"] = voice
    if p3 is not None:
        e["p3"] = p3
    if p4 is not None:
        e["p4"] = p4
    if mix is not None:
        e["mix"] = mix
    if keep_sub:
        e["keepSub"] = True
    if sync:
        e["sync"] = True
    return e


def strip(level=0.8, drive=0.0, low=0.0, high=0.0, delay=0.0, reverb=0.0, pedals=()):
    return {"level": level, "drive": drive, "eqLow": low, "eqHigh": high, "delay": delay, "reverb": reverb,
            "fx": list(pedals)}


# ------------------------------------------------------------------------------------------------ levels
#
# Set by measurement, not by ear: every file was rendered (`ld_content render <file> <wav> [track]`) and its level
# compared with the sounds that were already in the library and with the other tracks of its groove. A number here
# makes a sound that many times as loud without changing its tone.

LOUDER = {
    "BS - Upright Jazz Walk": 2.5, "BS - Rock Pick Bass": 3.0, "BS - Nu Metal Grind": 2.6, "BS - Disco Octave Bass": 2.0,
    "BS - Phase Rubber House": 1.7, "BS - Garage Organ Sub": 1.35, "BS - Reggae Round Sub": 1.3, "BS - Finger Funk Mute": 1.8,
    "KY - Neo Soul Rhodes": 0.85, "KY - Jazz Organ Leslie": 0.75, "KY - Disco String Stab": 2.2, "KY - Garage Chord Stab": 2.6,
    "KY - Reggae Bubble Organ": 1.3, "KY - Wurli Bite": 1.3, "KY - House Piano Stab": 1.3,
    "LD - Trap Bell Pluck": 1.8, "LD - Electro Robot Saw": 1.6, "LD - G-Funk Whistle": 1.8, "LD - Muted Trumpet": 1.8,
    "GT - Clean Chime": 1.2, "GT - Crunch Power Chords": 1.1, "GT - Drop Chug Wall": 3.0, "GT - Reggae Chop Clean": 2.0,
    "GT - Jazz Hollow Body": 1.6,
    "PD - Liquid Air Pad": 0.9, "PD - Dubstep Dark Drone": 0.7, "PD - Trap Dark Choir Bed": 0.75, "PD - Warm Reed Organ Pad": 0.75,
    "PL - Music Box Lullaby": 1.8, "PL - Vibraphone Motor": 1.7, "PL - Marimba Wood": 1.8, "PL - Electro Zap Arp": 1.8,
    "PL - Steel Drum Island": 1.8, "PL - Trance Supersaw Pluck": 2.2,
}

# drum kits: the pads that came out too quiet next to their kick, and "track" for the whole kit
KIT_LOUDER = {
    "DR - Trap 808 Sub": {"ch": 1.3, "oh": 1.3}, "DR - UK Garage Skip": {"ch": 1.3, "oh": 1.35, "perc": 1.4},
    "DR - Dubstep Halftime": {"ch": 1.35, "oh": 1.4}, "DR - Liquid Roller": {"ch": 1.35, "oh": 1.4, "perc": 1.5},
    "DR - Afro Percussion": {"ch": 1.4, "oh": 1.4, "clap": 1.2}, "DR - Reggae One Drop": {"ch": 1.3, "oh": 1.3},
    "DR - Boom Bap Crate": {"ch": 1.2, "oh": 1.2},
    "DR - Jazz Brush Club": {"kick": 1.3, "snare": 1.3, "ch": 1.3, "oh": 1.35, "rim": 1.15, "tom": 1.3, "perc": 1.4, "track": 1.12},
    "DR - Rhythm Box 78": {"track": 1.15, "ch": 1.2, "oh": 1.2},
}

LEVEL_KNOB = ("cab", "amp", "amp2", "distortion", "fuzz", "overdrive", "compressor", "booster")   # their third knob is LEVEL


def louder(sound, gain):
    """The same instrument, `gain` times as loud. Louder: the level knobs at the end of its pedal chain take it first
    (twice as loud at most, each), then the track, then the synth; quieter: the track, so nothing ahead of it changes."""
    d = json.loads(json.dumps(sound))
    track = d.setdefault("track", {})
    if gain < 1.0:
        track["level"] = round(track.get("level", 0.8) * gain, 3)
        return d
    for e in reversed(track.get("fx", [])):
        if gain > 1.02 and e["type"] in LEVEL_KNOB:
            now = e.get("p3", 0.5)
            e["p3"] = round(min(1.0, now * gain), 3)
            gain /= e["p3"] / now
    for holder, key, top in ((track, "level", 0.92), (d, "level", 1.0)):
        if gain > 1.02:
            now = holder.get(key, 0.8)
            holder[key] = round(min(top, now * gain), 3)
            gain /= holder[key] / now
    if gain > 1.02 and len(track.get("fx", [])) < 6:                 # nothing left to turn up: a clean compressor's level
        e = fx("compressor", 0.25, 0.3, p3=round(min(1.0, 0.5 * gain), 3))
        track.setdefault("fx", []).append(e)
        gain /= e["p3"] / 0.5
    assert gain < 1.1, "cannot make this %.2f times louder still" % gain
    return d


# ------------------------------------------------------------------------------------------------ drum kits

KITS = {}


def kit(name, style, comment, base, hardness, track, pads):
    for padname, g in KIT_LOUDER.get(name, {}).items():
        if padname == "track":
            track["level"] = round(min(0.95, track["level"] * g), 3)
        else:
            pads[padname]["vol"] = round(min(1.0, pads[padname]["vol"] * g), 3)
    KITS[name] = {"kind": "drumkit", "format": 1, "name": name, "style": style, "comment": comment,
                  "kit": base, "hardness": hardness, "track": track, "pads": pads}


kit("DR - Trap 808 Sub", "trap / hip-hop",
    "A long, sliding 808 sub for a kick, a snappy clap and tight hats that take rolls well. Tune the kick's pitch to the song's key.",
    "808 Classic", 0.15,
    strip(0.84, low=2.5, high=2.0, reverb=0.06, pedals=[fx("compressor", 0.4, 0.3), fx("punch", 0.45, 0.5, mix=0.6)]),
    {"kick": pad(0.96, decay=1.5, synth=syn(46, 85, 0.045, 1.35, 1.0, 0.0, 2000, 0.0, 1.0, 0.38, 0.45)),
     "snare": pad(0.84, pitch=2, decay=0.24),
     "clap": pad(0.9, decay=0.3),
     "ch": pad(0.66, pan=-0.15, pitch=3, decay=0.05, choke=1),
     "oh": pad(0.58, pan=0.15, pitch=2, decay=0.32, choke=1),
     "rim": pad(0.7, pan=0.2, pitch=1, decay=0.12),
     "tom": pad(0.8, decay=0.6, synth=syn(98, 70, 0.07, 0.55, 1.0, 0.0, 2000, 0.0, 1.0, 0.25, 0.15)),
     "perc": pad(0.6, pan=-0.3, pitch=5, decay=0.14)})

kit("DR - Boom Bap Crate", "boom bap / hip-hop",
    "A dusty acoustic kit pitched down a little and pressed onto tape: thick kick, cracking snare, short hats.",
    "Lo-Fi Acoustic", 0.42,
    strip(0.84, low=2.0, high=-1.0, reverb=0.08, pedals=[fx("lofi", 0.18, 0.55, voice=2, p3=0.45, p4=0.2), fx("compressor", 0.55, 0.3)]),
    {"kick": pad(0.96, pitch=-2, decay=0.36),
     "snare": pad(0.92, pitch=-1, decay=0.3),
     "clap": pad(0.7, pitch=-2, decay=0.25),
     "ch": pad(0.6, pan=-0.2, decay=0.06, choke=1),
     "oh": pad(0.5, pan=0.2, decay=0.25, choke=1),
     "rim": pad(0.72, pan=0.15, decay=0.1),
     "tom": pad(0.78, pitch=-3, decay=0.4),
     "perc": pad(0.55, pan=-0.3, decay=0.12, synth=syn(900, 0, 0.01, 0.1, 0.04, 0.96, 6800, 0.0, 2.0, 0.1, 0.0))})

kit("DR - UK Garage Skip", "uk garage / 2-step",
    "Tight and dry: a short punchy kick, a high snappy snare, a woody rim and a shaker for the shuffle.",
    "909 Punch", 0.22,
    strip(0.84, low=1.5, high=2.5, reverb=0.07, pedals=[fx("compressor", 0.45, 0.3), fx("punch", 0.5, 0.35, voice=1, mix=0.5)]),
    {"kick": pad(0.95, decay=0.3, synth=syn(58, 150, 0.02, 0.28, 0.95, 0.05, 2500, 0.0, 1.5, 0.3, 0.5)),
     "snare": pad(0.86, pitch=3, decay=0.16),
     "clap": pad(0.72, pitch=1, decay=0.2),
     "ch": pad(0.62, pan=-0.2, pitch=2, decay=0.04, choke=1),
     "oh": pad(0.52, pan=0.2, pitch=2, decay=0.18, choke=1),
     "rim": pad(0.82, pan=0.1, pitch=2, decay=0.08),
     "tom": pad(0.7, pitch=4, decay=0.2),
     "perc": pad(0.5, pan=0.3, decay=0.1, synth=syn(800, 0, 0.01, 0.09, 0.05, 0.95, 7500, 0.0, 2.0, 0.1, 0.05))})

kit("DR - Dubstep Halftime", "dubstep / halftime",
    "Built for half-time: a kick with a hard front, a wide snare that fills the bar, dark short hats.",
    "Neuro Techstep", 0.4,
    strip(0.84, low=2.0, high=1.0, reverb=0.14, pedals=[fx("punch", 0.55, 0.55), fx("compressor", 0.55, 0.3)]),
    {"kick": pad(0.96, decay=0.5, synth=syn(50, 220, 0.03, 0.45, 1.0, 0.05, 2500, 0.3, 2.0, 0.5, 0.6)),
     "snare": pad(0.94, decay=0.5, synth=syn(200, 90, 0.02, 0.42, 0.5, 0.85, 4200, 1.0, 2.3, 0.45, 0.5)),
     "clap": pad(0.7, decay=0.35),
     "ch": pad(0.56, pan=-0.2, decay=0.04, choke=1),
     "oh": pad(0.48, pan=0.2, decay=0.22, choke=1),
     "rim": pad(0.66, pan=0.2, decay=0.08),
     "tom": pad(0.78, pitch=-4, decay=0.45),
     "perc": pad(0.56, pan=-0.3, decay=0.3, synth=syn(260, 40, 0.02, 0.3, 0.85, 0.2, 6000, 6.0, 2.71, 0.5, 0.3))})

kit("DR - Disco Funk Tight", "disco / funk",
    "A damped studio kit: short kick, cracking snare, bright hats, with a cowbell and a conga on the last two pads.",
    "Lo-Fi Acoustic", 0.18,
    strip(0.82, low=1.0, high=3.0, reverb=0.1, pedals=[fx("compressor", 0.45, 0.3)]),
    {"kick": pad(0.94, pitch=1, decay=0.22),
     "snare": pad(0.9, pitch=2, decay=0.2),
     "clap": pad(0.72, decay=0.22),
     "ch": pad(0.62, pan=-0.2, pitch=2, decay=0.05, choke=1),
     "oh": pad(0.58, pan=0.2, pitch=1, decay=0.28, choke=1),
     "rim": pad(0.7, pan=0.15, decay=0.08),
     "tom": pad(0.74, pan=-0.25, decay=0.22, synth=syn(230, 40, 0.03, 0.2, 0.95, 0.08, 3000, 0.3, 1.6, 0.15, 0.35)),
     "perc": pad(0.6, pan=0.3, decay=0.24, synth=syn(560, 0, 0.01, 0.22, 0.9, 0.05, 5000, 2.2, 1.48, 0.3, 0.2))})

kit("DR - Rock Room Kit", "rock / indie",
    "A live kit in a room: full kick, loud snare, long toms, and the open hat rings long enough to stand in for a crash.",
    "Lo-Fi Acoustic", 0.45,
    strip(0.84, low=2.0, high=2.0, reverb=0.2, pedals=[fx("compressor", 0.6, 0.3), fx("punch", 0.45, 0.6, mix=0.6)]),
    {"kick": pad(0.96, pitch=-1, decay=0.42),
     "snare": pad(0.96, decay=0.36),
     "clap": pad(0.6, decay=0.25),
     "ch": pad(0.6, pan=-0.25, decay=0.08, choke=1),
     "oh": pad(0.62, pan=0.25, pitch=-1, decay=0.9, choke=1),
     "rim": pad(0.7, pan=0.1, decay=0.1),
     "tom": pad(0.86, pan=-0.2, pitch=-3, decay=0.55),
     "perc": pad(0.8, pan=0.3, pitch=-8, decay=0.6)})

kit("DR - Nu Metal Clicky", "nu metal / hard rock",
    "A kick with a hard click that cuts through low guitars, a tight ringing snare, low toms, all pressed hard.",
    "Lo-Fi Acoustic", 0.66,
    strip(0.84, low=2.0, high=3.0, reverb=0.12, pedals=[fx("compressor", 0.7, 0.3), fx("punch", 0.6, 0.4, voice=1, mix=0.7)]),
    {"kick": pad(0.97, decay=0.32, synth=syn(55, 200, 0.012, 0.3, 0.9, 0.1, 4500, 0.0, 2.0, 0.6, 0.95)),
     "snare": pad(0.96, decay=0.32, synth=syn(215, 60, 0.012, 0.3, 0.55, 0.8, 5200, 0.6, 2.3, 0.55, 0.6)),
     "clap": pad(0.55, decay=0.2),
     "ch": pad(0.58, pan=-0.25, decay=0.07, choke=1),
     "oh": pad(0.62, pan=0.25, decay=0.8, choke=1),
     "rim": pad(0.7, pan=0.1, decay=0.08),
     "tom": pad(0.9, pan=-0.2, pitch=-5, decay=0.5),
     "perc": pad(0.6, pan=0.35, decay=0.2, synth=syn(700, 500, 0.06, 0.2, 0.3, 0.8, 5500, 2.0, 3.1, 0.4, 0.1))})

kit("DR - Jazz Brush Club", "jazz / neo soul",
    "Played softly: a feathered kick, a brush on the snare, a ride on the open-hat pad and a foot hat. No drive at all.",
    "Lo-Fi Acoustic", 0.04,
    strip(0.76, low=0.0, high=1.0, reverb=0.2, pedals=[fx("compressor", 0.25, 0.3)]),
    {"kick": pad(0.62, pitch=2, decay=0.3),
     "snare": pad(0.6, decay=0.25, synth=syn(180, 20, 0.02, 0.22, 0.12, 0.9, 3200, 0.0, 2.0, 0.05, 0.05)),
     "clap": pad(0.4, decay=0.2),
     "ch": pad(0.5, pan=-0.2, decay=0.05, choke=1),
     "oh": pad(0.55, pan=0.25, decay=1.0, synth=syn(420, 0, 0.01, 0.9, 0.35, 0.55, 8500, 4.2, 3.4, 0.1, 0.15)),
     "rim": pad(0.66, pan=0.1, decay=0.08),
     "tom": pad(0.6, pan=-0.2, decay=0.4),
     "perc": pad(0.4, pan=0.3, decay=0.1, synth=syn(900, 0, 0.01, 0.1, 0.03, 0.97, 7000, 0.0, 2.0, 0.0, 0.0))})

kit("DR - Reggae One Drop", "reggae / dub",
    "A deep soft kick, a cross-stick on the rim pad, a high timbale and a spring reverb. For one-drop and steppers beats.",
    "Lo-Fi Acoustic", 0.1,
    strip(0.8, low=2.5, high=0.0, reverb=0.24, pedals=[fx("compressor", 0.35, 0.3), fx("reverb", 0.3, 0.45, mix=0.25)]),
    {"kick": pad(0.94, pitch=-2, decay=0.36),
     "snare": pad(0.8, pitch=4, decay=0.15),
     "clap": pad(0.45, decay=0.2),
     "ch": pad(0.56, pan=-0.2, decay=0.05, choke=1),
     "oh": pad(0.5, pan=0.2, decay=0.2, choke=1),
     "rim": pad(0.92, pan=0.05, pitch=1, decay=0.09),
     "tom": pad(0.76, pan=-0.25, decay=0.26, synth=syn(320, 30, 0.02, 0.25, 0.9, 0.15, 4000, 1.5, 1.6, 0.2, 0.5)),
     "perc": pad(0.42, pan=0.3, decay=0.1, synth=syn(850, 0, 0.01, 0.1, 0.03, 0.97, 7200, 0.0, 2.0, 0.0, 0.0))})

kit("DR - Electro Zap 606", "electro / breakdance",
    "Machine funk: 808 kick and hats, a thin cracking snare, and a falling zap and a laser on the last two pads.",
    "808 Classic", 0.3,
    strip(0.84, low=1.5, high=2.5, reverb=0.08, pedals=[fx("compressor", 0.45, 0.3)]),
    {"kick": pad(0.94, pitch=2, decay=0.32),
     "snare": pad(0.88, decay=0.22, synth=syn(240, 120, 0.02, 0.2, 0.5, 0.8, 6000, 0.5, 2.3, 0.3, 0.4)),
     "clap": pad(0.84, decay=0.28),
     "ch": pad(0.62, pan=-0.2, decay=0.04, choke=1),
     "oh": pad(0.54, pan=0.2, decay=0.24, choke=1),
     "rim": pad(0.74, pan=0.2, pitch=3, decay=0.16),
     "tom": pad(0.78, pan=-0.2, decay=0.34, synth=syn(95, 580, 0.03, 0.32, 0.95, 0.0, 4000, 1.2, 2.0, 0.25, 0.2)),
     "perc": pad(0.6, pan=0.35, decay=0.32, synth=syn(300, 600, 0.08, 0.3, 1.0, 0.0, 4000, 2.0, 3.0, 0.2, 0.1))})

kit("DR - Rhythm Box 78", "vintage drum machine",
    "The preset rhythm box of an old home organ, all synthesized: soft thud, tick, a clave, a bongo and a cowbell.",
    "808 Classic", 0.05,
    strip(0.8, low=1.0, high=0.0, reverb=0.1, pedals=[fx("lofi", 0.1, 0.35, p3=0.25, p4=0.15)]),
    {"kick": pad(0.94, decay=0.24, synth=syn(62, 60, 0.03, 0.22, 1.0, 0.0, 2000, 0.0, 2.0, 0.1, 0.15)),
     "snare": pad(0.8, decay=0.16, synth=syn(190, 20, 0.01, 0.14, 0.55, 0.6, 3800, 0.0, 2.0, 0.1, 0.1)),
     "clap": pad(0.6, pan=0.2, decay=0.14, synth=syn(900, 0, 0.01, 0.12, 0.1, 0.9, 6500, 0.0, 2.0, 0.05, 0.0)),
     "ch": pad(0.6, pan=-0.2, decay=0.06, choke=1, synth=syn(1000, 0, 0.01, 0.05, 0.05, 0.95, 9000, 0.0, 2.0, 0.0, 0.0)),
     "oh": pad(0.52, pan=0.2, decay=0.26, choke=1, synth=syn(1000, 0, 0.01, 0.25, 0.05, 0.95, 9000, 0.0, 2.0, 0.0, 0.0)),
     "rim": pad(0.74, pan=0.15, decay=0.07, synth=syn(760, 0, 0.005, 0.06, 1.0, 0.0, 3000, 0.0, 2.0, 0.1, 0.3)),
     "tom": pad(0.76, pan=-0.2, decay=0.16, synth=syn(280, 40, 0.02, 0.14, 1.0, 0.03, 3000, 0.0, 2.0, 0.1, 0.3)),
     "perc": pad(0.62, pan=0.3, decay=0.18, synth=syn(540, 0, 0.01, 0.16, 0.9, 0.0, 3000, 1.6, 1.48, 0.25, 0.1))})

kit("DR - Chiptune Console", "chiptune / 8-bit",
    "Every drum is a square-wave blip or a burst of noise, as on a game console of the 1980s.",
    "808 Classic", 0.1,
    strip(0.76, low=0.0, high=1.0, reverb=0.03, pedals=[fx("bitcrush", 0.45, 0.4)]),
    {"kick": pad(0.9, decay=0.2, synth=syn(60, 400, 0.04, 0.18, 1.0, 0.0, 3000, 0.0, 2.0, 1.0, 0.0)),
     "snare": pad(0.76, decay=0.14, synth=syn(300, 0, 0.01, 0.12, 0.05, 1.0, 9000, 0.0, 2.0, 0.9, 0.0)),
     "clap": pad(0.66, decay=0.12, synth=syn(500, 0, 0.01, 0.1, 0.05, 1.0, 4000, 0.0, 2.0, 0.9, 0.0)),
     "ch": pad(0.5, pan=-0.2, decay=0.05, choke=1, synth=syn(1000, 0, 0.01, 0.05, 0.0, 1.0, 10000, 0.0, 2.0, 0.9, 0.0)),
     "oh": pad(0.46, pan=0.2, decay=0.16, choke=1, synth=syn(1000, 0, 0.01, 0.15, 0.0, 1.0, 10000, 0.0, 2.0, 0.9, 0.0)),
     "rim": pad(0.56, pan=0.2, decay=0.06, synth=syn(1100, 0, 0.005, 0.05, 1.0, 0.0, 3000, 0.0, 2.0, 1.0, 0.0)),
     "tom": pad(0.7, pan=-0.2, decay=0.16, synth=syn(220, 200, 0.05, 0.15, 1.0, 0.0, 3000, 0.0, 2.0, 1.0, 0.0)),
     "perc": pad(0.56, pan=0.3, decay=0.12, synth=syn(880, 300, 0.03, 0.1, 1.0, 0.0, 3000, 0.0, 2.0, 1.0, 0.0))})

kit("DR - Afro Percussion", "afro house / tribal",
    "A soft round kick under hand drums: a low and a high conga, a wood block on the rim pad, shakers for hats.",
    "909 Punch", 0.12,
    strip(0.82, low=2.0, high=1.5, reverb=0.14, pedals=[fx("compressor", 0.4, 0.3)]),
    {"kick": pad(0.94, decay=0.34, synth=syn(54, 110, 0.03, 0.34, 1.0, 0.03, 2000, 0.0, 2.0, 0.2, 0.3)),
     "snare": pad(0.62, pitch=3, decay=0.14),
     "clap": pad(0.56, pan=0.2, decay=0.16, synth=syn(800, 0, 0.01, 0.14, 0.03, 0.97, 8000, 0.0, 2.0, 0.05, 0.0)),
     "ch": pad(0.5, pan=-0.25, decay=0.06, choke=1, synth=syn(900, 0, 0.01, 0.05, 0.03, 0.97, 9000, 0.0, 2.0, 0.0, 0.0)),
     "oh": pad(0.46, pan=0.25, decay=0.2, choke=1, synth=syn(900, 0, 0.01, 0.2, 0.03, 0.97, 7000, 0.0, 2.0, 0.0, 0.0)),
     "rim": pad(0.72, pan=0.15, decay=0.08, synth=syn(820, 0, 0.005, 0.07, 1.0, 0.0, 3000, 0.8, 2.7, 0.15, 0.4)),
     "tom": pad(0.82, pan=-0.3, decay=0.26, synth=syn(180, 30, 0.03, 0.25, 0.95, 0.05, 2500, 0.2, 1.6, 0.15, 0.4)),
     "perc": pad(0.76, pan=0.3, decay=0.16, synth=syn(330, 50, 0.015, 0.14, 0.9, 0.2, 4500, 0.5, 1.7, 0.2, 0.6))})

kit("DR - Liquid Roller", "liquid drum & bass",
    "Clean and quick for 174 BPM: a short kick with a clear front, a crisp snare with body, light hats, a soft ride.",
    "909 Punch", 0.2,
    strip(0.84, low=1.5, high=2.5, reverb=0.12, pedals=[fx("compressor", 0.5, 0.3), fx("punch", 0.4, 0.45, mix=0.5)]),
    {"kick": pad(0.95, decay=0.24, synth=syn(62, 180, 0.018, 0.22, 0.95, 0.05, 3000, 0.0, 2.0, 0.3, 0.6)),
     "snare": pad(0.94, decay=0.24, synth=syn(225, 70, 0.012, 0.22, 0.55, 0.75, 5200, 0.5, 2.3, 0.3, 0.5)),
     "clap": pad(0.6, decay=0.18),
     "ch": pad(0.56, pan=-0.2, pitch=2, decay=0.04, choke=1),
     "oh": pad(0.48, pan=0.2, pitch=2, decay=0.16, choke=1),
     "rim": pad(0.6, pan=0.15, pitch=2, decay=0.07),
     "tom": pad(0.7, pan=-0.2, decay=0.25),
     "perc": pad(0.42, pan=0.3, decay=0.5, synth=syn(460, 0, 0.01, 0.45, 0.3, 0.55, 9000, 3.8, 3.4, 0.05, 0.1))})


# ------------------------------------------------------------------------------------------------ instruments

INSTRUMENTS = {}


def inst(name, style, comment, track=None, **keys):
    d = {"kind": "instrument", "format": 1, "name": name, "style": style, "comment": comment}
    d.update(keys)
    if track:
        d["track"] = track
    INSTRUMENTS[name] = louder(d, LOUDER[name]) if name in LOUDER else d


def lfo(target="off", rate=3.0, depth=0.4):
    return {"target": target, "rate": rate, "depth": depth}


def fm(ratio=2.0, index=2.5, decay=0.25, feedback=0.15):
    return {"ratio": ratio, "index": index, "decay": decay, "feedback": feedback}


def vec(x=0.5, y=0.5):
    return {"x": x, "y": y}


# ---- basses
inst("BS - Trap 808 Glide", "bass", "A pure sine 808 that slides between notes that touch. Long notes, low register; mark the second note as a slide.",
     strip(0.82, drive=0.2, low=2.0, pedals=[fx("compressor", 0.4, 0.3)]),
     engine="subtractive", osc1="sine", osc2="sine", detune=0, cutoff=700, res=0.8, attack=0.003, decay=1.4, sustain=0.75,
     release=0.3, level=0.85, lfo=lfo("off"), fold=0.12, slideTime=0.13, warmth=0.75, motion=0.05, octave=-1)
inst("BS - Garage Organ Sub", "bass", "The hollow organ bass of UK garage: low drawbars with a short percussive ping at the front.",
     strip(0.8, low=1.5, pedals=[fx("compressor", 0.45, 0.3)]),
     engine="organ", cutoff=1600, res=1.0, attack=0.002, decay=0.3, sustain=0.75, release=0.06, level=0.82, lfo=lfo("off"),
     fm=fm(2.0, 2.2, 0.08, 0.0), vector=vec(0.15, 0.6), warmth=0.6, motion=0.1, octave=-1)
inst("BS - Dubstep Wobble", "bass", "A filter that opens and shuts about four times a second. Change the LFO rate to change the wobble; hold long notes.",
     strip(0.78, drive=0.3, low=1.0, pedals=[fx("distortion", 0.35, 0.55, voice=1, mix=0.6, keep_sub=True), fx("compressor", 0.5, 0.3)]),
     engine="subtractive", osc1="saw", osc2="square", detune=11, cutoff=520, res=6.5, attack=0.004, decay=0.5, sustain=0.9,
     release=0.08, level=0.78, lfo=lfo("cutoff", 4.67, 0.85), fold=0.22, slideTime=0.06, warmth=0.55, motion=0.2, octave=-1)
inst("BS - Reggae Round Sub", "bass", "Round and deep with almost no top, for melodic reggae and dub lines. It carries the song: keep it loud.",
     strip(0.86, low=3.0, high=-3.0, pedals=[fx("compressor", 0.4, 0.3)]),
     engine="subtractive", osc1="triangle", osc2="sine", detune=0, cutoff=320, res=1.0, attack=0.004, decay=0.6, sustain=0.55,
     release=0.12, level=0.86, lfo=lfo("off"), slideTime=0.05, warmth=0.9, motion=0.05, octave=-2)
inst("BS - Finger Funk Mute", "bass", "A fingered string with the palm on the bridge: short, woody, for busy sixteenth lines.",
     strip(0.82, low=1.5, pedals=[fx("compressor", 0.55, 0.3)]),
     engine="pluck", cutoff=1500, res=1.2, attack=0.001, decay=0.16, sustain=0.0, release=0.05, level=0.84, lfo=lfo("off"),
     pluckBright=0.36, warmth=0.7, motion=0.05, octave=-1)
inst("BS - Rock Pick Bass", "bass", "A picked string through a tube bass amp and a big cabinet. For straight eighth notes under guitars.",
     strip(0.8, low=1.0, pedals=[fx("compressor", 0.5, 0.3), fx("amp2", 0.45, 0.5, voice=3, p3=0.5, p4=0.45), fx("cab", 0.6, 0.5, voice=3, p3=0.5, p4=0.5)]),
     engine="pluck", cutoff=2600, res=1.0, attack=0.001, decay=0.5, sustain=0.0, release=0.08, level=0.82, lfo=lfo("off"),
     pluckBright=0.7, warmth=0.55, motion=0.05, octave=-1)
inst("BS - Nu Metal Grind", "bass", "A low string with a grinding distortion on top of a clean sub. Doubles a down-tuned guitar riff.",
     strip(0.78, low=2.0, pedals=[fx("compressor", 0.55, 0.3), fx("distortion", 0.6, 0.6, voice=3, p3=0.45, p4=0.4, mix=0.65, keep_sub=True), fx("cab", 0.7, 0.45, voice=3)]),
     engine="pluck", cutoff=3000, res=1.0, attack=0.001, decay=0.45, sustain=0.0, release=0.06, level=0.8, lfo=lfo("off"),
     pluckBright=0.8, fold=0.15, warmth=0.5, motion=0.05, octave=-2)
inst("BS - Liquid Sine Roller", "bass", "A soft sine with a little growl from the wavefolder, for long rolling notes under fast breaks.",
     strip(0.84, low=2.0, pedals=[fx("compressor", 0.45, 0.3)]),
     engine="subtractive", osc1="sine", osc2="triangle", detune=0, cutoff=650, res=1.0, attack=0.006, decay=0.8, sustain=0.85,
     release=0.14, level=0.84, lfo=lfo("off"), fold=0.2, slideTime=0.08, warmth=0.8, motion=0.1, octave=-1)
inst("BS - Electro Square Funk", "bass", "Two square waves a little apart, plucked short. The bass of electro and early hip-hop.",
     strip(0.8, low=1.0, pedals=[fx("chorus", 0.25, 0.3, mix=0.4, keep_sub=True), fx("compressor", 0.45, 0.3)]),
     engine="subtractive", osc1="square", osc2="square", detune=7, cutoff=950, res=3.2, attack=0.002, decay=0.24, sustain=0.42,
     release=0.06, level=0.8, lfo=lfo("off"), slideTime=0.05, warmth=0.6, motion=0.15, octave=-1)
inst("BS - Phase Rubber House", "bass", "A sine bent towards a saw at the start of each note: the rubbery digital bass of 1990s house.",
     strip(0.8, low=1.0, pedals=[fx("compressor", 0.45, 0.3)]),
     engine="phase", osc1="saw", cutoff=3200, res=1.0, attack=0.002, decay=0.22, sustain=0.2, release=0.06, level=0.82,
     lfo=lfo("off"), fm=fm(1.0, 4.2, 0.12, 0.15), warmth=0.55, motion=0.1, octave=-1)
inst("BS - Upright Jazz Walk", "bass", "A dark plucked string that rings on: an upright bass for walking lines. Play quarter notes.",
     strip(0.84, low=2.0, high=-2.0, reverb=0.08, pedals=[fx("compressor", 0.35, 0.3)]),
     engine="pluck", cutoff=950, res=1.0, attack=0.002, decay=0.55, sustain=0.0, release=0.15, level=0.86, lfo=lfo("off"),
     pluckBright=0.3, warmth=0.9, motion=0.05, octave=-1)
inst("BS - Disco Octave Bass", "bass", "Short and bright enough to bounce between a note and its octave all night.",
     strip(0.8, low=1.0, pedals=[fx("compressor", 0.5, 0.3)]),
     engine="subtractive", osc1="saw", osc2="square", detune=4, cutoff=1150, res=2.5, attack=0.002, decay=0.24, sustain=0.55,
     release=0.05, level=0.8, lfo=lfo("off"), slideTime=0.04, warmth=0.6, motion=0.1, octave=-2)

# ---- keys
inst("KY - Neo Soul Rhodes", "keys & chords", "A soft electric piano with a slow tremolo. Play chords of four notes and let them ring.",
     strip(0.76, reverb=0.18, pedals=[fx("phaser", 0.3, 0.2, voice=1, p3=0.3, p4=0.4), fx("compressor", 0.3, 0.3)]),
     engine="fm", cutoff=3400, res=0.8, attack=0.003, decay=1.3, sustain=0.25, release=0.4, level=0.78,
     lfo=lfo("volume", 4.5, 0.22), fm=fm(1.0, 1.2, 0.5, 0.05), warmth=0.7, motion=0.15, octave=0)
inst("KY - Wurli Bite", "keys & chords", "A reed electric piano that barks when you hit it: more modulation, a little drive, a fast tremolo.",
     strip(0.76, drive=0.2, reverb=0.1, pedals=[fx("tremolo", 0.4, 0.55, voice=0), fx("compressor", 0.35, 0.3)]),
     engine="fm", cutoff=2800, res=1.0, attack=0.002, decay=0.8, sustain=0.3, release=0.2, level=0.78, lfo=lfo("off"),
     fm=fm(1.0, 2.3, 0.25, 0.25), warmth=0.6, motion=0.1, octave=0)
inst("KY - House Piano Stab", "keys & chords", "The bright digital piano of house music. Every note plays a whole chord of the scale: tap out rhythms with one finger.",
     strip(0.74, high=1.5, reverb=0.16, pedals=[fx("compressor", 0.45, 0.3)]),
     engine="fm", cutoff=5400, res=0.8, attack=0.002, decay=0.7, sustain=0.15, release=0.25, level=0.72, lfo=lfo("off"),
     fm=fm(1.0, 2.6, 0.18, 0.1), warmth=0.45, motion=0.05, octave=0, chord=True)
inst("KY - Disco String Stab", "keys & chords", "A stack of saws with a soft start, cut short: disco strings. Every note plays a chord of the scale.",
     strip(0.72, high=1.0, reverb=0.24, pedals=[fx("chorus", 0.35, 0.3, voice=1, p3=0.5, p4=0.6)]),
     engine="unison", osc1="saw", detune=18, cutoff=4400, res=0.8, attack=0.025, decay=0.35, sustain=0.5, release=0.25,
     level=0.7, lfo=lfo("off"), vector=vec(0.9, 0.0), warmth=0.55, motion=0.3, octave=0, chord=True)
inst("KY - Jazz Organ Leslie", "keys & chords", "Drawbars with the percussion on, through a turning speaker and a warm tube amp.",
     strip(0.74, reverb=0.14, pedals=[fx("amp", 0.3, 0.5, voice=0, p3=0.5, p4=0.4), fx("rotary", 0.6, 0.7, p3=0.5, p4=0.2)]),
     engine="organ", cutoff=5200, res=0.8, attack=0.003, decay=0.4, sustain=1.0, release=0.05, level=0.76, lfo=lfo("off"),
     fm=fm(2.0, 3.0, 0.12, 0.0), vector=vec(0.55, 0.2), warmth=0.65, motion=0.2, octave=0)
inst("KY - Reggae Bubble Organ", "keys & chords", "A short, hollow organ chop for the off-beat 'bubble' of reggae. Play two quick chords around each off-beat.",
     strip(0.72, reverb=0.16, pedals=[fx("reverb", 0.3, 0.4, mix=0.25)]),
     engine="organ", cutoff=3200, res=0.8, attack=0.002, decay=0.12, sustain=0.0, release=0.04, level=0.76, lfo=lfo("off"),
     fm=fm(2.0, 1.2, 0.05, 0.0), vector=vec(0.35, 0.5), warmth=0.6, motion=0.1, octave=0)
inst("KY - Trap Dark Piano", "keys & chords", "A muffled piano far away on a worn tape. For slow minor chords.",
     strip(0.74, low=1.0, high=-2.0, reverb=0.3, pedals=[fx("lofi", 0.3, 0.6, voice=0, p3=0.3, p4=0.25)]),
     engine="fm", cutoff=1700, res=0.8, attack=0.003, decay=1.6, sustain=0.1, release=0.5, level=0.8, lfo=lfo("off"),
     fm=fm(1.0, 1.6, 0.6, 0.05), warmth=0.85, motion=0.2, octave=0)
inst("KY - Garage Chord Stab", "keys & chords", "A short hollow stab that plays a whole chord of the scale on every note. For off-beat garage and house chords.",
     strip(0.72, high=1.0, delay=0.12, reverb=0.14, pedals=[fx("chorus", 0.3, 0.35, mix=0.5)]),
     engine="subtractive", osc1="square", osc2="saw", detune=9, cutoff=1900, res=3.0, attack=0.002, decay=0.2, sustain=0.0,
     release=0.08, level=0.7, lfo=lfo("off"), warmth=0.5, motion=0.2, octave=0, chord=True)

# ---- leads
inst("LD - Trap Bell Pluck", "lead & acid", "A cold glassy bell that rings out in delay and reverb. For slow minor melodies an octave up.",
     strip(0.72, high=1.0, delay=0.24, reverb=0.26),
     engine="fm", cutoff=7000, res=0.8, attack=0.001, decay=0.7, sustain=0.0, release=0.5, level=0.72, lfo=lfo("off"),
     fm=fm(3.5, 3.0, 0.25, 0.05), warmth=0.4, motion=0.1, octave=1)
inst("LD - G-Funk Whistle", "lead & acid", "A high sine that slides from note to note with a slow vibrato. Mark notes as slides to make it sing.",
     strip(0.7, delay=0.18, reverb=0.16),
     engine="subtractive", osc1="sine", osc2="sine", detune=3, cutoff=3200, res=0.8, attack=0.02, decay=0.3, sustain=0.85,
     release=0.15, level=0.7, lfo=lfo("pitch", 5.5, 0.1), slideTime=0.11, warmth=0.6, motion=0.1, octave=1)
inst("LD - Muted Trumpet", "lead & acid", "A thin, nasal brass voice with a little vibrato. For jazz and soul lines; hold notes.",
     strip(0.72, reverb=0.2),
     engine="phase", osc1="saw", cutoff=1900, res=5.0, attack=0.03, decay=0.4, sustain=0.8, release=0.12, level=0.72,
     lfo=lfo("pitch", 5.2, 0.07), fm=fm(1.0, 3.0, 0.3, 0.5), warmth=0.5, motion=0.1, octave=0)
inst("LD - Melodica Dub", "lead & acid", "A reedy little keyboard you blow into, with a dub echo that answers every phrase.",
     strip(0.7, reverb=0.16, pedals=[fx("dubdelay", 0.4, 0.55, p3=0.5, p4=0.45, mix=0.35, sync=True)]),
     engine="subtractive", osc1="square", osc2="square", detune=5, cutoff=2300, res=2.0, attack=0.03, decay=0.3, sustain=0.85,
     release=0.1, level=0.7, lfo=lfo("volume", 5.0, 0.12), warmth=0.55, motion=0.15, octave=0)
inst("LD - Electro Robot Saw", "lead & acid", "A buzzy saw with a quick filter wobble, like a voice through a vocoder.",
     strip(0.7, delay=0.14, reverb=0.1, pedals=[fx("chorus", 0.3, 0.4, mix=0.5)]),
     engine="subtractive", osc1="saw", osc2="saw", detune=10, cutoff=1500, res=7.0, attack=0.01, decay=0.3, sustain=0.7,
     release=0.1, level=0.7, lfo=lfo("cutoff", 6.5, 0.35), warmth=0.4, motion=0.2, octave=0)
inst("LD - Octave Fuzz Lead", "lead & acid", "A saw wave with a fuzz and a copy of itself an octave up, through a stack and an echo. Holds its notes: for solos.",
     strip(0.68, delay=0.1, reverb=0.12, pedals=[fx("fuzz", 0.6, 0.55, voice=0, p3=0.5, p4=0.5), fx("pitch", 1.0, 0.4, voice=1, p3=0.5, mix=0.35), fx("amp", 0.6, 0.55, voice=3), fx("cab", 0.6, 0.55, voice=0), fx("delay", 0.3, 0.45, voice=1, p3=0.35, mix=0.25, sync=True)]),
     engine="subtractive", osc1="saw", osc2="square", detune=5, cutoff=3400, res=1.2, attack=0.004, decay=0.7, sustain=0.78,
     release=0.22, level=0.72, lfo=lfo("pitch", 5.2, 0.06), slideTime=0.08, warmth=0.5, motion=0.15, octave=0)

# ---- guitars: a plucked string into amp and cabinet pedals
inst("GT - Clean Chime", "guitar & amps", "A bright clean guitar through a chiming class-A amp with spring reverb. For arpeggios and picked chords.",
     strip(0.72, reverb=0.12, pedals=[fx("compressor", 0.4, 0.3), fx("amp", 0.3, 0.6, voice=2, p3=0.5, p4=0.55), fx("cab", 0.5, 0.6, voice=1), fx("reverb", 0.3, 0.45, mix=0.22)]),
     engine="pluck", cutoff=6500, res=0.8, attack=0.001, decay=0.5, sustain=0.0, release=0.15, level=0.76, lfo=lfo("off"),
     pluckBright=0.66, warmth=0.5, motion=0.1, octave=0)
inst("GT - Crunch Power Chords", "guitar & amps", "A cranked stack. Every note plays a chord of the scale: one finger plays rhythm guitar.",
     strip(0.68, reverb=0.08, pedals=[fx("overdrive", 0.5, 0.55, voice=1, p3=0.5, p4=0.55), fx("amp", 0.7, 0.55, voice=3, p3=0.45, p4=0.55), fx("cab", 0.65, 0.5, voice=0)]),
     engine="pluck", cutoff=5200, res=0.8, attack=0.001, decay=0.6, sustain=0.0, release=0.12, level=0.72, lfo=lfo("off"),
     pluckBright=0.7, warmth=0.5, motion=0.05, octave=0, chord=True)
inst("GT - Drop Chug Wall", "guitar & amps", "A down-tuned guitar, gated and scooped, through a modern high-gain amp. For palm-muted riffs on the low notes.",
     strip(0.66, low=1.0, reverb=0.05, pedals=[fx("gate", 0.4, 0.3, voice=1), fx("distortion", 0.65, 0.55, voice=3, p3=0.45, p4=0.3), fx("amp2", 0.7, 0.55, voice=1, p3=0.4, p4=0.6), fx("cab", 0.75, 0.45, voice=0, p3=0.5, p4=0.6)]),
     engine="pluck", cutoff=4600, res=0.8, attack=0.001, decay=0.34, sustain=0.0, release=0.06, level=0.72, lfo=lfo("off"),
     pluckBright=0.76, warmth=0.45, motion=0.05, octave=-1)
inst("GT - Reggae Chop Clean", "guitar & amps", "A clean guitar cut off at once. Every note plays a chord of the scale: the off-beat 'skank'.",
     strip(0.7, reverb=0.14, pedals=[fx("compressor", 0.4, 0.3), fx("amp", 0.22, 0.6, voice=1, p3=0.5, p4=0.5), fx("cab", 0.5, 0.6, voice=1), fx("reverb", 0.3, 0.4, mix=0.2)]),
     engine="pluck", cutoff=5200, res=0.8, attack=0.001, decay=0.1, sustain=0.0, release=0.04, level=0.76, lfo=lfo("off"),
     pluckBright=0.55, warmth=0.5, motion=0.05, octave=0, chord=True)
inst("GT - Jazz Hollow Body", "guitar & amps", "A dark, round archtop through a clean amp. For melodies and soft chords.",
     strip(0.74, reverb=0.16, pedals=[fx("compressor", 0.3, 0.3), fx("amp2", 0.25, 0.35, voice=2, p3=0.5, p4=0.3), fx("cab", 0.45, 0.4, voice=2)]),
     engine="pluck", cutoff=2300, res=0.8, attack=0.002, decay=0.6, sustain=0.0, release=0.15, level=0.8, lfo=lfo("off"),
     pluckBright=0.26, warmth=0.9, motion=0.05, octave=0)
inst("GT - Funk Scratch Wah", "guitar & amps", "A very short bright chord through an envelope wah. Every note plays a chord: tap sixteenth-note rhythms.",
     strip(0.7, reverb=0.08, pedals=[fx("compressor", 0.5, 0.3), fx("autowah", 0.6, 0.55, voice=0, p3=0.55, p4=0.35), fx("amp", 0.2, 0.65, voice=1), fx("cab", 0.5, 0.65, voice=1)]),
     engine="pluck", cutoff=7000, res=0.8, attack=0.001, decay=0.08, sustain=0.0, release=0.03, level=0.78, lfo=lfo("off"),
     pluckBright=0.82, warmth=0.4, motion=0.05, octave=0, chord=True)

# ---- pads
inst("PD - Liquid Air Pad", "pads & vector", "A wide, slow stack of saws that opens gently. Long chords behind fast drums.",
     strip(0.66, high=1.0, reverb=0.4, pedals=[fx("chorus", 0.4, 0.25, voice=2, p3=0.5, p4=0.55)]),
     engine="unison", osc1="saw", detune=22, cutoff=2300, res=0.8, attack=0.5, decay=1.0, sustain=0.8, release=1.2, level=0.66,
     lfo=lfo("cutoff", 0.2, 0.25), vector=vec(0.8, 0.2), warmth=0.65, motion=0.45, octave=0)
inst("PD - Dubstep Dark Drone", "pads & vector", "A low drone that slowly breathes. One held note or a fifth under everything.",
     strip(0.66, low=1.0, reverb=0.4),
     engine="subtractive", osc1="saw", osc2="square", detune=9, cutoff=360, res=4.0, attack=0.8, decay=1.0, sustain=1.0,
     release=1.5, level=0.7, lfo=lfo("cutoff", 0.15, 0.4), fold=0.3, warmth=0.7, motion=0.5, octave=-1)
inst("PD - Warm Reed Organ Pad", "pads & vector", "A soft organ that fades in, turning slowly in a rotating speaker. Fills the middle without getting in the way.",
     strip(0.66, reverb=0.3, pedals=[fx("rotary", 0.5, 0.2, p3=0.5, p4=0.1)]),
     engine="organ", cutoff=2600, res=0.8, attack=0.4, decay=0.6, sustain=0.9, release=0.8, level=0.7, lfo=lfo("off"),
     fm=fm(2.0, 0.0, 0.05, 0.0), vector=vec(0.3, 0.1), warmth=0.75, motion=0.3, octave=0)
inst("PD - Trap Dark Choir Bed", "pads & vector", "Dull and far away, wobbling like an old cassette. Holds a root and a fifth under a trap beat.",
     strip(0.66, high=-1.0, reverb=0.45, pedals=[fx("lofi", 0.35, 0.5, voice=0, p3=0.2, p4=0.2)]),
     engine="subtractive", osc1="triangle", osc2="sine", detune=6, cutoff=950, res=1.5, attack=0.6, decay=1.0, sustain=0.9,
     release=1.4, level=0.72, lfo=lfo("cutoff", 0.3, 0.2), warmth=0.8, motion=0.5, octave=0)

# ---- plucks and mallets
inst("PL - Marimba Wood", "pluck & arp", "A short wooden mallet note. For busy off-beat patterns in afro house and for melodies.",
     strip(0.74, delay=0.1, reverb=0.16),
     engine="fm", cutoff=4600, res=0.8, attack=0.001, decay=0.35, sustain=0.0, release=0.25, level=0.78, lfo=lfo("off"),
     fm=fm(4.0, 1.6, 0.06, 0.0), warmth=0.7, motion=0.05, octave=0)
inst("PL - Vibraphone Motor", "pluck & arp", "Metal bars that ring long, with the slow pulsing of the motor. For jazz melodies and soft chords.",
     strip(0.72, reverb=0.26),
     engine="fm", cutoff=5200, res=0.8, attack=0.001, decay=1.8, sustain=0.0, release=1.0, level=0.76,
     lfo=lfo("volume", 5.0, 0.3), fm=fm(4.0, 0.9, 0.3, 0.0), warmth=0.6, motion=0.1, octave=0)
inst("PL - Steel Drum Island", "pluck & arp", "The hollow ring of a steel pan. Bright melodies in major keys.",
     strip(0.72, reverb=0.2, pedals=[fx("chorus", 0.25, 0.35, mix=0.4)]),
     engine="fm", cutoff=6000, res=0.8, attack=0.001, decay=0.55, sustain=0.0, release=0.4, level=0.74, lfo=lfo("off"),
     fm=fm(2.0, 3.2, 0.12, 0.2), warmth=0.5, motion=0.1, octave=0)
inst("PL - Trance Supersaw Pluck", "pluck & arp", "A stack of saws cut short, with an echo in time. For arpeggios that fill the room.",
     strip(0.68, high=1.0, reverb=0.2, pedals=[fx("delay", 0.35, 0.45, voice=2, p3=0.4, mix=0.3, sync=True)]),
     engine="unison", osc1="saw", detune=20, cutoff=3900, res=2.0, attack=0.002, decay=0.22, sustain=0.0, release=0.2,
     level=0.68, lfo=lfo("off"), vector=vec(0.9, 0.1), warmth=0.45, motion=0.25, octave=0)
inst("PL - Electro Zap Arp", "pluck & arp", "A hard digital blip with a bite at the front. For fast sixteenth-note arpeggios.",
     strip(0.68, delay=0.16, reverb=0.08),
     engine="phase", osc1="square", cutoff=5200, res=1.0, attack=0.001, decay=0.12, sustain=0.0, release=0.06, level=0.72,
     lfo=lfo("off"), fm=fm(3.0, 5.0, 0.08, 0.1), warmth=0.4, motion=0.1, octave=0)
inst("PL - Music Box Lullaby", "pluck & arp", "A tiny high chime, as from a music box. Pretty on its own, eerie over a dark beat.",
     strip(0.7, delay=0.14, reverb=0.3),
     engine="fm", cutoff=8000, res=0.8, attack=0.001, decay=0.9, sustain=0.0, release=0.7, level=0.72, lfo=lfo("off"),
     fm=fm(5.0, 1.2, 0.1, 0.0), warmth=0.5, motion=0.05, octave=1)


# ------------------------------------------------------------------------------------------------ grooves

def notes(spec, root=0, at=0):
    """'0:0:2! 3:7~ 6:[0,2,4]:4' -> notes. step:degree[:length], ! accent, ~ slide, [a,b,c] several notes at once.
    Steps are counted from the start of the pattern ('|' only makes bars readable); `root` shifts every degree."""
    out = []
    for tok in spec.replace("|", " ").split():
        accent, slide = "!" in tok, "~" in tok
        m = re.match(r"^(\d+):(\[[-\d,]+\]|-?\d+)(?::(\d+))?$", tok.replace("!", "").replace("~", ""))
        assert m, "cannot read note '%s'" % tok
        for d in [int(x) for x in m.group(2).strip("[]").split(",")]:
            n = {"step": int(m.group(1)) + at, "degree": d + root}
            assert -21 <= n["degree"] <= 35, tok
            if m.group(3) and int(m.group(3)) != 1:
                n["len"] = int(m.group(3))
            if accent:
                n["accent"] = True
            if slide:
                n["slide"] = True
            out.append(n)
    return out


def bars(pattern, roots):
    """A one-bar pattern played once on each of `roots` (steps of the scale), bar after bar."""
    out = []
    for i, r in enumerate(roots):
        out += notes(pattern, r, 16 * i)
    return out


def library_instrument(name):
    """An instrument of this script, or one that is already in the library, without its file header but with its name."""
    src = INSTRUMENTS.get(name)
    if src is None:
        for f in glob.glob(os.path.join(LIB, "instruments", "*.json")):
            j = json.load(open(f, encoding="utf-8"))
            if j.get("name") == name:
                src = j
        assert src is not None, "no instrument called '%s'" % name
    return dict({"name": name}, **{k: v for k, v in src.items() if k not in ("kind", "format", "name", "style", "comment", "author")})


def kit_body(kits, name):
    """The same for a drum kit."""
    return dict({"name": name}, **{k: v for k, v in kits[name].items() if k not in ("kind", "format", "name", "style", "comment")})


GROOVES = {}
EXAMPLES = []          # the style examples of this script, in the order they were written
TRACKS = ["bass", "lead", "syn3", "syn4"]


def style_set(name, style, title, about, bpm, swing, root, scale, kit, sounds, parts, chain):
    """Four grooves that belong together (main, lift, break, fill), with one kit and four sounds."""
    drumkit = kit_body(KITS, kit)
    names = []
    for part, nbars, drums, *lines in parts:
        full = "%s: %s" % (name, part)
        assert len(full) <= 48, full
        steps = {}
        for padname, row in drums.items():
            row_bars = row.split("|")
            assert all(len(b) == 16 for b in row_bars), "%s, %s: a bar needs 16 steps: %s" % (full, padname, row)
            assert len(row_bars) in (1, nbars) or nbars % len(row_bars) == 0, (full, padname)
            steps[padname] = "|".join(row_bars)
        synths = []
        for track, sound, line in zip(TRACKS, sounds, lines):
            sound, gain = sound if isinstance(sound, tuple) else (sound, 1.0)
            ns = line if isinstance(line, list) else notes(line)
            assert all(n["step"] < nbars * 16 for n in ns), "%s, %s: a note starts after the end" % (full, track)
            synths.append({"track": track, "instrument": louder(library_instrument(sound), gain) if gain != 1.0 else library_instrument(sound), "notes": sorted(ns, key=lambda n: (n["step"], n["degree"]))})
        GROOVES[full] = {
            "kind": "groove", "format": 1, "name": full, "style": style,
            "comment": "From the style set \"%s\" (%s). Its four grooves: %s. Suggested order: %s." % (
                name, title, ", ".join(p[0] for p in parts), " ".join(chain)),
            "bpm": bpm, "swing": swing, "root": root, "scale": scale, "octave": 3, "bars": nbars,
            "drums": {"drumkit": drumkit, "steps": steps}, "synths": synths}
        names.append(full)
    EXAMPLES.append({"name": title, "example": name, "bpm": bpm, "key": "%s %s" % (root, scale), "about": about,
                     "grooves": names, "chain": chain})


# ---- trap
PIANO_TRAP = "0:[0,2,4]:8 8:[0,2,4]:6 | 16:[-2,0,2]:8 24:[-1,1,3]:6"
PAD_TRAP = "0:[0,4]:16 | 16:[-2,2]:16"
BELL_TRAP = "0:7:2 3:4 6:5:2 8:4:3 12:2:2 14:4 | 16:7:2 19:8 22:7:2 24:5:4 28:4:2 30:2"
style_set("Night Ledger 140", "trap / hip-hop", "Trap",
          "Half-time trap: a sliding 808, rolling hats, a cold bell over dark piano chords.",
          140, 0.0, "F", "minor", "DR - Trap 808 Sub",
          ["BS - Trap 808 Glide", "LD - Trap Bell Pluck", "KY - Trap Dark Piano", ("PD - Trap Dark Choir Bed", 0.6)],
          [("808 Main", 2,
            {"kick": "x.........x.....|x......x..x.....", "clap": "........X.......|........X.......",
             "ch": "x.x.x.x.x.x.3.x.|x.x.x.4.x.x.x.3x", "oh": "......x.........|................",
             "perc": "....x.......x...|....x.....x....."},
            "0:0:8! 10:0:4 14:3:2~ | 16:0:6! 23:0:3 26:-2:3 29:0:3~", "", PIANO_TRAP, PAD_TRAP),
           ("Bell Lift", 2,
            {"kick": "x.....x...x.....|x..x...x..x.x...", "clap": "........X.......|........X.....x.",
             "ch": "x.x.x.x.3.x.x.x.|x.x.4.x.x.3.x.44", "oh": "..............x.|......x.........",
             "perc": "..x.....x.....x.|..x.....x..x...."},
            "0:0:6! 6:0:3 10:0:4 14:5:2~ | 16:3:6! 23:3:2 26:2:3 29:0:3~", BELL_TRAP, PIANO_TRAP, PAD_TRAP),
           ("Dark Break", 2,
            {"kick": "x...............|................", "clap": "........x.......|........x.......",
             "ch": "..x...x...x...x.|..x...x...3...x.", "rim": "x..x..x.........|x..x..x.....x..."},
            "0:0:14", "0:7:4 8:5:4 | 16:4:4 24:2:6", "0:[0,2,4]:16 | 16:[-2,0,2]:16", PAD_TRAP),
           ("Snare Roll Fill", 2,
            {"kick": "x.........x.....|x......x........", "clap": "........X.......|....X...........",
             "snare": "................|........x.x.x.xx", "ch": "x.x.x.x.x.x.3.x.|x.x.x.x.3.3.4.44",
             "tom": "................|..............x."},
            "0:0:8! 10:0:4 14:3:2~ | 16:0:6! 23:0:2 28:0:4", "0:7:2 3:4 6:5:2 8:4:3 12:2:2 14:4 | 16:7:8", PIANO_TRAP, PAD_TRAP)],
          "AAADBBBDCCCCBBBD")

# ---- UK garage
STAB_GARAGE = "3:0 6:0 11:0 14:0 | 19:-2 22:-2 27:-1 30:-1"
PAD_GARAGE = "0:[0,2,4]:16 | 16:[-2,0,2]:8 24:[-1,1,3]:8"
BELL_GARAGE = "0:4:2 4:7 7:6 10:4:2 | 16:2:2 20:4 23:6 26:7:3"
SHAKER_GARAGE = "x..x.x.x.x.x..x.|x..x.x.x.x.x..xx"
style_set("Rinse Skip 132", "uk garage / 2-step", "UK Garage",
          "Two-step garage: the kick skips the second beat, hats shuffle, an organ bass bounces under chord stabs.",
          132, 0.22, "G", "minor", "DR - UK Garage Skip",
          ["BS - Garage Organ Sub", "LD - Trap Bell Pluck", "KY - Garage Chord Stab", ("PD - Liquid Air Pad", 0.72)],
          [("2-Step Main", 2,
            {"kick": "x.........x.....|x......x..x.....", "snare": "....X.......X...", "clap": "............x...",
             "ch": "..x...x...x...x.", "perc": SHAKER_GARAGE, "rim": ".......x......x.|..x....x........",
             "oh": "..............x.|......x........."},
            "0:0:2! 3:0 6:0:2 11:3:2 14:2 | 16:0:2! 19:0 22:5:2 27:4:2 30:2", "", STAB_GARAGE, PAD_GARAGE),
           ("Skippy Lift", 2,
            {"kick": "x......x..x.....|x.....x...x..x..", "snare": "....X.......X...", "clap": "............x...",
             "ch": "..x..xx...x..xx.|..x..xx...x.x.x.", "perc": SHAKER_GARAGE, "rim": "...x...x......x.|..x....x.....x..",
             "oh": "......x.......x."},
            "0:0:2! 3:7 6:0:2 9:0 11:3:2 14:2 | 16:0:2! 19:7 22:5:2 25:5 27:4:2 30:6", BELL_GARAGE, STAB_GARAGE, PAD_GARAGE),
           ("Rim Break", 2,
            {"kick": "x...............", "rim": "....x..x....x...|....x..x..x.x...", "ch": "..x...x...x...x.",
             "perc": SHAKER_GARAGE},
            "0:0:6 | 16:-2:4 24:-1:4", BELL_GARAGE, "3:0 11:0 | 19:-2 27:-1", PAD_GARAGE),
           ("Snare Skip Fill", 2,
            {"kick": "x.........x.....|x......x..x.....", "snare": "....X.......X...|....X....x..X.xx", "clap": "............x...",
             "ch": "..x...x...x...x.|..x...x...x.x.x.", "perc": SHAKER_GARAGE, "tom": "................|.............x.x"},
            "0:0:2! 3:0 6:0:2 11:3:2 14:2 | 16:0:2! 19:0 22:5:2 27:4:2 30:2", "16:7:2 20:6 23:4 26:2:3", STAB_GARAGE, PAD_GARAGE)],
          "AAADBBBDCCCCBBBD")

# ---- dubstep
PIANO_DUB = "0:[0,2,4]:16 | 16:[-2,0,2]:16"
DRONE_DUB = "0:[0,4]:32"
BOX_DUB = "0:7:4 6:9:2 8:8:6 | 16:7:4 22:5:2 24:4:6"
style_set("Concrete Wobble 140", "dubstep / halftime", "Dubstep",
          "Half-time dubstep: one kick and one snare per bar, a wobbling bass, an eerie chime over a drone.",
          140, 0.0, "E", "minor", "DR - Dubstep Halftime",
          ["BS - Dubstep Wobble", "PL - Music Box Lullaby", "KY - Trap Dark Piano", ("PD - Dubstep Dark Drone", 0.58)],
          [("Half-Time Main", 2,
            {"kick": "x.........x.....|x.....x.........", "snare": "........X.......",
             "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.3.", "oh": "..............x.|................",
             "perc": "...x..x......x..|...x..x....x...."},
            "0:0:8! 8:0:4 12:3:4 | 16:0:8! 24:5:4 28:4:4", "", PIANO_DUB, DRONE_DUB),
           ("Wobble Drop", 2,
            {"kick": "x.....x...x.....|x.....x...x..x..", "snare": "........X.......|........X.....x.", "clap": "........x.......",
             "ch": "x.xxx.x.x.xxx.x.|x.xxx.x.x.x.3.x.", "oh": "......x.......x.|......x.........",
             "perc": "...x..x......x..|...x..x....x...."},
            "0:0:4! 4:0:2 6:7:2 8:0:4 12:2:4 | 16:0:4! 20:0:2 22:5:2 24:4:4 28:3:2 30:2:2", BOX_DUB, PIANO_DUB, DRONE_DUB),
           ("Eerie Break", 2,
            {"kick": "x...............|................", "rim": "........x.......", "ch": "....x.......x...|....x.......x.x."},
            "0:0:16", BOX_DUB, PIANO_DUB, DRONE_DUB),
           ("Build Fill", 2,
            {"kick": "x.........x.....|x...x...x.x.x.x.", "snare": "........X.......|........x.x.x.xx",
             "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.3.3.4.4.", "tom": "................|............x.x."},
            "0:0:8! 8:0:4 12:3:4 | 16:0:12 28:0:4", "", PIANO_DUB, DRONE_DUB)],
          "AAADBBBDCCCCBBBD")

# ---- disco / funk (four bars: Am, Dm, G, C)
R_DISCO = [0, 3, -1, 2]
HAT_DISCO = "xx.xxx.xxx.xxx.x"
STRINGS_DISCO = "0:7:6 8:9:4 12:8:4 | 16:10:6 24:9:4 28:7:4 | 32:8:6 40:6:4 44:8:4 | 48:9:8 56:7:8"
STAB_DISCO = bars("2:0 6:0:2 11:0 14:0", R_DISCO)
CLAV_DISCO = bars("0:0 3:0 4:2 7:0 8:4 10:2 11:0 14:4", R_DISCO)
BASS_DISCO = bars("0:0:2! 2:7 4:0:2 6:7 8:0:2! 10:7 12:0:2 14:7", R_DISCO)
style_set("Mirror Ball 116", "disco / funk", "Disco / Funk",
          "Four on the floor with open hats on the off-beats, an octave bass, string stabs and a clavinet.",
          116, 0.04, "A", "minor", "DR - Disco Funk Tight",
          ["BS - Disco Octave Bass", "PD - Unison String Ensemble", "KY - Disco String Stab", ("KY - FM Clavinet Funk", 0.6)],
          [("Four on the Floor", 4,
            {"kick": "x...x...x...x...", "snare": "....X.......X...", "clap": "....x.......x...", "ch": HAT_DISCO,
             "oh": "..X...X...X...X.", "perc": "....x.......x.x."},
            BASS_DISCO, "", STAB_DISCO, CLAV_DISCO),
           ("Strings Lift", 4,
            {"kick": "x...x...x...x...", "snare": "....X.......X...", "clap": "....x.......x...", "ch": HAT_DISCO,
             "oh": "..X...X...X...X.", "perc": "....x.......x.x.", "tom": "...x..x....x..x."},
            bars("0:0! 2:7 3:7 4:0 6:7 8:0! 10:7 11:4 12:0 14:7 15:6", R_DISCO), STRINGS_DISCO, STAB_DISCO, CLAV_DISCO),
           ("Filter Break", 4,
            {"kick": "x...............", "ch": HAT_DISCO, "oh": "..X...X...X...X.", "tom": "...x..x....x..x.",
             "perc": "....x.......x.x."},
            bars("0:0:3! 8:0:2", R_DISCO), STRINGS_DISCO, bars("0:0:8", R_DISCO), CLAV_DISCO),
           ("Tom Fill", 4,
            {"kick": "x...x...x...x...|x...x...x...x...|x...x...x...x...|x...x...x.......",
             "snare": "....X.......X...|....X.......X...|....X.......X...|....X.......X.xx", "clap": "....x.......x...",
             "ch": HAT_DISCO + "|" + HAT_DISCO + "|" + HAT_DISCO + "|xx.xxx.xxx......",
             "oh": "..X...X...X...X.|..X...X...X...X.|..X...X...X...X.|..X...X.........",
             "tom": "................|................|................|..........xx.xx.", "perc": "....x.......x.x."},
            BASS_DISCO, STRINGS_DISCO, STAB_DISCO, CLAV_DISCO)],
          "ADBDCCBD")

# ---- rock (four bars: Em, C, G, D)
R_ROCK = [0, -2, 2, -1]
ARP_ROCK = bars("0:0 2:4 4:7 6:9 8:7 10:4 12:7 14:4", R_ROCK)
BASS_ROCK = bars("0:0! 2:0 4:0 6:0 8:0! 10:0 12:0 14:0", R_ROCK)
CHORDS_ROCK = bars("0:0:3! 3:0:3 6:0:2 8:0:3! 11:0:3 14:0:2", R_ROCK)
style_set("Garage Door 124", "rock / indie", "Rock",
          "A band in a room: straight eighths on bass and hats, power chords, a picked clean guitar, a fuzz lead in the chorus.",
          124, 0.0, "E", "minor", "DR - Rock Room Kit",
          ["BS - Rock Pick Bass", "LD - Octave Fuzz Lead", "GT - Crunch Power Chords", "GT - Clean Chime"],
          [("Verse Drive", 4,
            {"kick": "x.....x.x.......|x.....x.x.....x.", "snare": "....X.......X...", "ch": "x.x.x.x.x.x.x.x.",
             "perc": "X...............|................|................|................"},
            BASS_ROCK, "", CHORDS_ROCK, ARP_ROCK),
           ("Chorus Open", 4,
            {"kick": "x...x.x.x...x.x.", "snare": "....X.......X...", "oh": "x.x.x.x.x.x.x.x.",
             "perc": "X...............|................|X...............|................"},
            bars("0:0! 2:0 4:0 6:0 8:0! 10:0 12:0 13:0 14:0", R_ROCK),
            "0:7:2! 2:9:2 4:10:4 8:9:2 10:7:2 12:6:2 14:7:2 | 16:9:6 22:7:2 24:6:4 28:5:4 | 32:9:2! 34:10:2 36:11:4 40:10:2 42:9:2 44:7:4 | 48:8:6 54:7:2 56:6:8",
            bars("0:0:8! 8:0:4 12:0:2 14:0:2", R_ROCK), ARP_ROCK),
           ("Half-Time Bridge", 4,
            {"kick": "x.........x.....|x.......x.x.....", "snare": "........X.......", "ch": "x...x...x...x...",
             "tom": "..............x.|.............x.x"},
            bars("0:0:6! 8:0:6", R_ROCK), "", bars("0:0:16", R_ROCK), ARP_ROCK),
           ("Tom Fill", 4,
            {"kick": "x.....x.x.......|x.....x.x.....x.|x.....x.x.......|x.....x.........",
             "snare": "....X.......X...|....X.......X...|....X.......X...|....X...x.x.....",
             "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.........",
             "tom": "................|................|................|..........x.xxxx"},
            BASS_ROCK, "", CHORDS_ROCK, ARP_ROCK)],
          "ADBDCCBD")

# ---- nu metal
RIFF_METAL = "0:0:2! 3:0:2 6:0:2 8:3:2! 10:0 13:0 14:2:2 | 16:0:2! 19:0:2 22:0:2 24:5:2! 26:4:2 28:3:2 30:2:2"
style_set("Seven String 96", "nu metal / hard rock", "Nu Metal",
          "A bouncing down-tuned riff doubled by a grinding bass, a wide chorus of held chords, a clean eerie verse.",
          96, 0.0, "D", "minor", "DR - Nu Metal Clicky",
          ["BS - Nu Metal Grind", "LD - Octave Fuzz Lead", "GT - Drop Chug Wall", "GT - Clean Chime"],
          [("Bounce Riff", 2,
            {"kick": "x..x..x...x..x..|x..x..x...x.x.x.", "snare": "....X.......X...", "ch": "x.x.x.x.x.x.x.x.",
             "oh": "..............x.|................"},
            RIFF_METAL, "", RIFF_METAL, ""),
           ("Chorus Wall", 2,
            {"kick": "x.....x...x.....|x.....x...x..x..", "snare": "........X.......", "oh": "x...x...x...x...",
             "perc": "..............x.|......x.....x..."},
            "0:0 2:0 4:0 6:0 8:5 10:5 12:6 14:6 | 16:0 18:0 20:0 22:0 24:3 26:3 28:2 30:2",
            "0:7:8 8:9:4 12:8:4 | 16:7:8 24:5:4 28:4:4",
            "0:0:8! 8:5:4! 12:6:4! | 16:0:8! 24:3:4! 28:2:4!", ""),
           ("Clean Verse", 2,
            {"kick": "x.........x.....", "rim": "....x.......x...", "ch": "x.xxx.xxx.xxx.xx"},
            "0:0:8 8:0:6 | 16:-2:8 24:-2:6", "", "",
            "0:0 2:4 4:7 6:9 8:7 10:4 12:9 14:7 | 16:-2 18:2 20:5 22:7 24:5 26:2 28:7 30:5"),
           ("Stop Fill", 2,
            {"kick": "x..x..x...x..x..|x..x..x.........", "snare": "....X.......X...|....X...x.x.x.xx",
             "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.........", "tom": "................|..........x.x.xx"},
            "0:0:2! 3:0:2 6:0:2 8:3:2! 10:0 13:0 14:2:2 | 16:0:2! 19:0:2 22:0:2 24:0:8",
            "", "0:0:2! 3:0:2 6:0:2 8:3:2! 10:0 13:0 14:2:2 | 16:0:2! 19:0:2 22:0:2 24:0:8", "")],
          "AAADBBBDCCCCBBBD")

# ---- reggae / dub
BASS_REGGAE = "0:0:3! 3:0 6:2:2 8:4:3 12:2 14:0:2 | 16:3:3! 19:3 22:5:2 24:7:3 28:5 30:3:2"
BUBBLE = " ".join("%d:[0,2,4] %d:[0,2,4]" % (s, s + 1) for s in (2, 6, 10, 14)) + " | " + \
         " ".join("%d:[0,3,5] %d:[0,3,5]" % (s, s + 1) for s in (18, 22, 26, 30))
SKANK = "2:0 6:0 10:0 14:0 | 18:3 22:3 26:3 30:3"
HAT_REGGAE = "x..xx..xx..xx..x"
style_set("Kingston Tape 76", "reggae / dub", "Reggae / Dub",
          "One drop: kick and rim together on the third beat, a deep melodic bass, off-beat guitar and organ, a melodica in echo.",
          76, 0.3, "A", "minor", "DR - Reggae One Drop",
          ["BS - Reggae Round Sub", "LD - Melodica Dub", "KY - Reggae Bubble Organ", "GT - Reggae Chop Clean"],
          [("One Drop", 2,
            {"kick": "........x.......", "rim": "........X.......", "ch": HAT_REGGAE, "oh": "..............x.|................",
             "perc": "..x...x...x...x."},
            BASS_REGGAE, "", BUBBLE, SKANK),
           ("Steppers", 2,
            {"kick": "x...x...x...x...", "snare": "........X.......", "rim": "....x.......x...", "ch": HAT_REGGAE,
             "oh": "..x...x...x...x."},
            "0:0:3! 3:0 6:2:2 8:4:3 12:2 14:0 15:2 | 16:3:3! 19:3 22:5:2 24:7:3 28:5 30:3 31:2",
            "0:7:3 4:9:2 8:8:4 14:7:2 | 16:10:3 20:9:2 24:7:6", BUBBLE, SKANK),
           ("Dub Break", 2,
            {"rim": "........x.......", "ch": HAT_REGGAE, "tom": "..............x.|...........x.xx."},
            BASS_REGGAE, "0:7:3 4:9:2 8:8:4 | 24:7:6", "", "2:0 10:0 | 18:3 26:3"),
           ("Timbale Fill", 2,
            {"kick": "........x.......", "rim": "........X.......", "ch": HAT_REGGAE + "|x..xx..xx.......",
             "tom": "................|..........x.xx3x"},
            BASS_REGGAE, "", BUBBLE, SKANK)],
          "AAADBBBDCCCCBBBD")

# ---- electro
BASS_ELECTRO = "0:0:2! 2:0 3:7 6:0:2 8:0:2! 10:3 11:7 14:5:2 | 16:0:2! 18:0 19:7 22:0:2 24:3:2! 26:3 27:10 30:2:2"
ARP_ELECTRO = " ".join("%d:%d" % (i, d) for i, d in enumerate([0, 4, 7, 4, 9, 7, 4, 7, 0, 4, 7, 4, 9, 7, 11, 9])) + " | " + \
              " ".join("%d:%d" % (16 + i, d) for i, d in enumerate([-2, 2, 5, 2, 7, 5, 2, 5, -2, 2, 5, 2, 7, 5, 9, 7]))
PAD_ELECTRO = "0:[0,2,4]:16 | 16:[-2,0,2]:16"
ROBOT = "0:7:3 4:9:2 6:10:2 8:11:4 12:9:4 | 16:7:3 20:6:2 22:4:2 24:2:8"
style_set("Planet Steady 126", "electro / breakdance", "Electro",
          "Machine funk: a syncopated 808 beat with a cowbell, a square-wave bass, a fast arpeggio and a robot lead.",
          126, 0.0, "E", "minor", "DR - Electro Zap 606",
          ["BS - Electro Square Funk", "LD - Electro Robot Saw", "PL - Electro Zap Arp", ("PD - Solina Horizon", 0.5)],
          [("Planet Beat", 2,
            {"kick": "x.....x...x.....|x.....x..xx.....", "snare": "....X.......X...", "clap": "....x.......x...",
             "ch": "X.xxX.xxX.xxX.xx", "rim": "..x..x....x..x..|..x..x....x.x..."},
            BASS_ELECTRO, "", ARP_ELECTRO, PAD_ELECTRO),
           ("Robot Lead", 2,
            {"kick": "x..x..x...x.....|x..x..x..xx.x...", "snare": "....X.......X...", "clap": "....x.......x...",
             "ch": "X.xxX.xxX.xxX.xx", "rim": "..x..x....x..x..|..x..x....x.x...", "perc": "..............x.|......x.........",
             "tom": "................|.............x.x"},
            BASS_ELECTRO, ROBOT, ARP_ELECTRO, PAD_ELECTRO),
           ("Strings Break", 2,
            {"kick": "x...............", "ch": "..x...x...x...x.", "rim": "..x..x....x..x..|..x..x....x.x..."},
            "0:0:4 | 16:-2:4", ROBOT, "", PAD_ELECTRO),
           ("Zap Fill", 2,
            {"kick": "x.....x...x.....|x.....x.........", "snare": "....X.......X...|....X...x.x.xxxx",
             "ch": "X.xxX.xxX.xxX.xx|X.xxX.xx........", "tom": "................|..........x.x.x.",
             "perc": "................|...............x"},
            BASS_ELECTRO, "", ARP_ELECTRO, PAD_ELECTRO)],
          "AAADBBBDCCCCBBBD")

# ---- liquid drum & bass (four bars: Am7, Fmaj7, Dm7, Em7)
BASS_LIQUID = "0:0:6! 6:0:3 10:0:4 14:2:2 | 16:-2:6! 22:-2:3 26:-2:4 30:-1:2 | 32:-4:6! 38:-4:3 42:-4:4 46:-3:2 | 48:-3:6! 54:-3:3 58:-3:2 60:-1:2 62:-1:2"
RHODES_LIQUID = "0:[0,2,4,6]:12 14:[0,2,4,6]:2 | 16:[-2,0,2,4]:12 30:[-2,0,2,4]:2 | 32:[0,2,3,5]:12 46:[0,2,3,5]:2 | 48:[1,3,4,6]:12 62:[1,3,4,6]:2"
PAD_LIQUID = "0:[0,4,9]:16 | 16:[-2,2,7]:16 | 32:[-4,0,5]:16 | 48:[-3,1,6]:16"
VIBES_LIQUID = "0:9:3 4:7:2 8:6:4 | 20:7:2 24:9:6 | 32:10:3 36:9:2 40:7:6 | 52:6:2 56:8:6"
style_set("Glass River 174", "liquid drum & bass", "Liquid Drum & Bass",
          "A clean two-step at 174, a rolling sine bass, electric piano chords, vibraphone and a wide pad.",
          174, 0.0, "A", "minor", "DR - Liquid Roller",
          ["BS - Liquid Sine Roller", "PL - Vibraphone Motor", "KY - Neo Soul Rhodes", ("PD - Liquid Air Pad", 0.72)],
          [("Two-Step Roller", 4,
            {"kick": "x.........x.....", "snare": "....X.......X...", "ch": "x.x.x.x.x.x.x.x.", "rim": "......x..x....x.",
             "perc": "..x...x...x...x."},
            BASS_LIQUID, "", RHODES_LIQUID, PAD_LIQUID),
           ("Rolling Lift", 4,
            {"kick": "x.........x..x..|x.........x.....|x.........x..x..|x......x..x.....", "snare": "....X.......X...",
             "ch": "x.xxx.x.x.xxx.x.", "rim": "......x..x....x.", "perc": "..x...x...x...x."},
            BASS_LIQUID, VIBES_LIQUID, RHODES_LIQUID, PAD_LIQUID),
           ("Air Break", 4,
            {"ch": "x.x.x.x.x.x.x.x.", "rim": "....x.......x...", "perc": "..x...x...x...x."},
            "0:0:14 | 16:-2:14 | 32:-4:14 | 48:-3:14", VIBES_LIQUID, RHODES_LIQUID, PAD_LIQUID),
           ("Snare Roll Fill", 4,
            {"kick": "x.........x.....", "snare": "....X.......X...|....X.......X...|....X.......X...|....X...x.x.xxxx",
             "ch": "x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.x.x.x.x.|x.x.x.x.........", "rim": "......x..x....x.",
             "tom": "................|................|................|..............x."},
            BASS_LIQUID, "", RHODES_LIQUID, PAD_LIQUID)],
          "ADBDCCBD")

# ---- afro house
MARIMBA = "0:0 3:2 4:4 6:7 8:4 11:2 12:4 14:7 | 16:-1 19:1 20:3 22:6 24:3 27:1 28:3 30:6"
PAD_AFRO = "0:[0,2,4]:16 | 16:[-1,1,3]:16"
KALIMBA = "2:9:2 6:7 8:6:2 12:7:2 | 18:8:2 22:6 24:4:4"
BASS_AFRO = "0:0:2! 3:0 6:4 10:3:2 14:2 | 16:-1:2! 19:-1 22:3 26:2:2 30:1"
style_set("Sun Drum 122", "afro house / tribal", "Afro House",
          "A steady kick under congas, shakers and a clave, a rubbery bass, an off-beat marimba and a kalimba.",
          122, 0.08, "D", "dorian", "DR - Afro Percussion",
          ["BS - Phase Rubber House", ("PL - Glass Kalimba", 1.6), "PL - Marimba Wood", ("PD - Warm Reed Organ Pad", 0.6)],
          [("Sun Groove", 2,
            {"kick": "x...x...x...x...", "clap": "....x.......x...", "ch": "x.xxx.xxx.xxx.xx", "rim": "x..x..x...x.x...",
             "tom": "..x.....x..x....", "perc": ".x..x..x.....x.x"},
            BASS_AFRO, "", MARIMBA, PAD_AFRO),
           ("Kalimba Lift", 2,
            {"kick": "x...x...x...x...", "clap": "....x.......x...", "ch": "x.xxx.xxx.xxx.xx", "rim": "x..x..x...x.x...",
             "tom": "..x..x..x..x..x.", "perc": ".x..x..x.....x.x", "oh": "..x...x...x...x."},
            "0:0:2! 3:0 6:4 8:7 10:3:2 14:2 | 16:-1:2! 19:-1 22:3 24:6 26:2:2 30:1", KALIMBA, MARIMBA, PAD_AFRO),
           ("Hand Drum Break", 2,
            {"kick": "x...............", "ch": "x.xxx.xxx.xxx.xx", "rim": "x..x..x...x.x...", "tom": "..x..x..x..x..x.",
             "perc": ".x..x..x.....x.x"},
            "", KALIMBA, MARIMBA, PAD_AFRO),
           ("Conga Fill", 2,
            {"kick": "x...x...x...x...|x...x...x.......", "clap": "....x.......x...|....x...........",
             "ch": "x.xxx.xxx.xxx.xx|x.xxx.xxx.x.....", "rim": "x..x..x...x.x...|x..x..x.........",
             "tom": "..x.....x..x....|..x.....x.x.x.x.", "perc": ".x..x..x.....x.x|.x..x..x...x.x.x"},
            BASS_AFRO, "", MARIMBA, PAD_AFRO)],
          "AAADBBBDCCCCBBBD")

# ---- neo soul / jazz (four bars: Fm7, Bb7, Ebmaj7, Cm7)
BASS_SOUL = "0:0:4 4:2:4 8:4:4 12:6:3 15:6 | 16:3:4 20:5:4 24:7:4 28:5:4 | 32:-1:4 36:1:4 40:3:4 44:1:4 | 48:-3:4 52:-1:4 56:1:4 60:-1:2 62:-2:2"
RHODES_SOUL = "0:[0,2,4,6]:6 10:[0,2,4,6]:3 | 16:[0,2,3,5]:6 27:[0,2,3,5]:4 | 32:[-1,1,3,5]:8 43:[-1,1,3,5]:3 | 48:[-1,1,3,4]:6 58:[-1,1,3,4]:4"
ORGAN_SOUL = "0:[0,4]:16 | 16:[3,7]:16 | 32:[-1,3]:16 | 48:[-3,1]:16"
VIBES_SOUL = "2:9:2 6:11:2 8:10:4 | 18:12:2 22:10:2 24:9:6 | 34:8:2 38:10:2 40:12:5 | 50:10:2 54:8:2 56:7:6"
RIDE = "x...x..xx...x..x"
style_set("Blue Room 88", "jazz / neo soul", "Neo Soul / Jazz",
          "A late-night pocket with a heavy swing: brushes and a ride, a walking upright bass, electric piano chords, vibraphone.",
          88, 0.3, "F", "dorian", "DR - Jazz Brush Club",
          ["BS - Upright Jazz Walk", "PL - Vibraphone Motor", "KY - Neo Soul Rhodes", ("KY - Jazz Organ Leslie", 0.3)],
          [("Late Night Pocket", 4,
            {"kick": "x......x..x.....|x.........x..x..", "snare": "....x.......x...", "ch": "....x.......x...", "oh": RIDE,
             "rim": "..........x....x|.......x........"},
            BASS_SOUL, "", RHODES_SOUL, ORGAN_SOUL),
           ("Vibes Head", 4,
            {"kick": "x......x..x.....|x.........x..x..", "snare": "....x.......x...", "ch": "....x.......x...", "oh": RIDE,
             "rim": "..........x....x|.......x........", "perc": "..x...x...x...x."},
            BASS_SOUL, VIBES_SOUL, RHODES_SOUL, ORGAN_SOUL),
           ("Keys Alone", 4,
            {"oh": RIDE, "ch": "....x.......x..."},
            "0:0:12 | 16:3:12 | 32:-1:12 | 48:-3:12", VIBES_SOUL, RHODES_SOUL, ""),
           ("Turnaround", 4,
            {"kick": "x......x..x.....|x.........x..x..|x......x..x.....|x.........x.....",
             "snare": "....x.......x...|....x.......x...|....x.......x...|....x.....x.x.xx", "ch": "....x.......x...",
             "oh": RIDE + "|" + RIDE + "|" + RIDE + "|x...x..xx.......",
             "tom": "................|................|................|.............x.x"},
            BASS_SOUL, "", RHODES_SOUL, ORGAN_SOUL)],
          "ADBDCCBD")


# ------------------------------------------------------------------------------------------------ the style examples

# Sets that were already in the library: which of their grooves is the main one (A), the variation (B), the break (C)
# and the fill (D). One set per style.
OLDER = [
    ("Deep House", "Velvet Garage 124", "Skippy 909 drums with swing, a warm bass, organ and electric piano.",
     ["Classic House Skippy 909", "Deep House Shaker Swing", "House Filter Break", "House Jackin Fill"]),
    ("Lo-Fi Hip-Hop", "Dusty Vinyl 84", "A lazy, swung boom-bap beat with dusty keys.",
     ["BoomBap Dilla Swing", "LoFi Minimal Dusty Verse", "LoFi Chill Breakdown", "BoomBap Ghost Snare Fill"]),
    ("Synthwave", "Neon Horizon 108", "The 1980s as remembered: gated drums, an eighth-note bass, bright leads.",
     ["Outrun 80s Main", "Synthwave Driving Half", "Neon Atmospheric Break", "Retrowave 80s Tom Fill"]),
    ("Jungle", "Amen Horizon 168", "Chopped breaks at 168 with a deep sub and atmospheres.",
     ["Amen Classic TwoStep", "Amen Chopped Syncopated", "Atmospheric Jungle Filter Brea", "Jungle Snare Rush Turnaround"]),
    ("Neurofunk", "Neuro Spine 174", "Tight two-step drums and a growling, moving bass.",
     ["Neuro TwoStep Main", "Neuro Ghost Shuffle", "Techstep Minimal Roll", "Neuro Turnaround Fill"]),
    ("Breakcore / IDM", "Glitch Cortex 180", "Fast, cut-up drums and glitches.",
     ["Breakcore Hyper Chop", "IDM Aphex Syncopation", "Glitch Micro Break", "Breakcore 4x Snare Chaos"]),
    ("Hard Techno / Gabber", "Iron Foundry 152", "Distorted kicks at 152 and industrial noise.",
     ["Schranz Main Drive", "Schranz 16th Perc Shuffle", "Industrial Break Snare Rush", "Gabber Kick Rolls"]),
    ("Ambient / Berlin School", "Potsdam Sequencer 95", "Slow sequencer patterns and wide textures, hardly any drums.",
     ["Berlin Subtle Pulse", "Berlin Industrial Clock", "Ambient Sparse Texture", "Berlin Quiet Heartbeat"]),
]


def older_examples():
    have = {}
    for f in glob.glob(os.path.join(LIB, "grooves", "*.json")):
        j = json.load(open(f, encoding="utf-8"))
        have[j["name"]] = j
    out = []
    for title, name, about, parts in OLDER:
        names = ["%s: %s" % (name, p) for p in parts]
        for n in names:
            assert n in have, "the library has no groove called '%s'" % n
        g = have[names[0]]
        out.append({"name": title, "example": name, "bpm": g["bpm"], "key": "%s %s" % (g["root"], g["scale"]),
                    "about": about, "grooves": names, "chain": "AAADBBBDCCCCBBBD"})
    return out


def write(folder, name, data):
    path = os.path.join(LIB, folder, slug(name) + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write("\n")
    return os.path.relpath(path, ROOT)


if __name__ == "__main__":
    written = []
    for n, d in KITS.items():
        written.append(write("drumkits", n, d))
    for n, d in INSTRUMENTS.items():
        written.append(write("instruments", n, d))
    for n, d in GROOVES.items():
        written.append(write("grooves", n, d))
    os.makedirs(os.path.dirname(STYLES), exist_ok=True)
    styles = sorted(EXAMPLES + older_examples(), key=lambda e: e["name"].lower())
    with open(STYLES, "w", encoding="utf-8") as f:
        json.dump({"format": 1,
                   "about": "One example per style: four grooves of the library that belong together (A main, B variation, "
                            "C break, D fill), and the order they make a tune in. Written by content/tools/make_styles.py.",
                   "styles": styles}, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print("%d drum kits, %d instruments, %d grooves, %d style examples" % (len(KITS), len(INSTRUMENTS), len(GROOVES), len(styles)))
    if "--list" in sys.argv:                        # the files, to hand to `ld_content check`
        print("\n".join(sorted(written)))
