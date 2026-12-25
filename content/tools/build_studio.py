#!/usr/bin/env python3
"""Builds the Studio sounds: real instruments and drums, from free recordings, as small sound packs.

    python3 content/tools/build_studio.py --libs <folder with the libraries> [--only grand-piano,rock-kick] [--report r.json]

Writes  content/studio/<slug>.lds              one pack per instrument or drum hit (format: docs/STUDIO_FORMAT.md)
        engine/src/studio_table.inc            the list the engine and the apps know them by
        content/studio/CREDITS.md              where every sound comes from

The libraries are not part of this repository; content/studio/CREDITS.md says where to get them. All of them are in the
public domain (CC0) except the electric piano, which is CC BY 4.0 and needs its credit (the app shows it under SETUP).

What happens to a recording: it is trimmed to its start, tuned (its real pitch is measured and written into the pack, the
audio itself is not touched), brought to one loudness across the keyboard, cut to a sensible length, given a loop if the
instrument can hold a note, and compressed with Ogg Vorbis. Nothing was judged by ear.
"""
import argparse
import glob
import json
import multiprocessing as mp
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from studio_audio import *                                                   # noqa: E402,F403

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "content", "studio")
LIBS = ""

# ------------------------------------------------------------------ where the recordings are
# folder pattern, pattern of the file name with (?P<n>note) (?P<v>layer) and, if there are several takes, (?P<t>take);
# octaves to add so that C4 is middle C (measured)
V, S, K = "VCSL/", "VSCO-2-CE/", "karoryfer."
SOURCES = {
    "steinway": (V + "Chordophones/Zithers/Grand Piano, Steinway B/Sus/*.wav", r"Close_(?P<n>[A-G]#?\d)_vl(?P<v>\d)", 0),
    "knight": (V + "Chordophones/Zithers/Upright Piano, Knight/Sustains/*.wav", r"vl(?P<v>\d)_rr1_(?P<n>[A-G]#?-?\d)", 1),
    "rhodes": ("jlearman.jRhodes3d/jRhodes3d-mono/*.flac", r"__(?P<n>[A-G]#?\d)_(?P<v>\d)", 0),
    "harpsichord": (V + "Chordophones/Zithers/Harpsichord, French/Sustains/*.wav", r"Normal_(?P<n>[A-G]#?\d)_rr1(?P<v>)", 1),
    "organ-loud": (V + "Aerophones/Edge-blown Aerophones/Pipe Organ/Loud/*.wav", r"_(?P<n>[A-G]#?\d)(?P<v>)", 1),
    "organ-quiet": (V + "Aerophones/Edge-blown Aerophones/Pipe Organ/Quiet/*.wav", r"_(?P<n>[A-G]#?\d)_rr1(?P<v>)", 1),
    "nylon": ("spanish-classical-guitar/samples/*.flac", r"^(?P<n>[A-G]#?\d)(?P<v>)\.", 0),
    "archtop-mic": (K + "shinyguitar/Samples/acoustic/*.wav", r"^(?P<n>[a-g]b?\d)_vl(?P<v>\d)_rr(?P<t>\d)", 0),
    "archtop": (K + "shinyguitar/Samples/electric/*.wav", r"^(?P<n>[a-g]b?\d)_vl(?P<v>\d)_rr(?P<t>\d)", 0),
    "emily": (K + "emilyguitar/notes/*.wav", r"^(?P<n>[a-g]b?\d)_(?P<v>\w+)_rr(?P<t>\d)", 0),
    "bass-finger": (K + "pastabass/samples/fetuccine/*.wav", r"^(?P<n>[a-g]b?\d)_vl(?P<v>\d)_rr(?P<t>\d)", -1),
    "bass-muted": (K + "pastabass/samples/tagliatelle/*.wav", r"^(?P<n>[a-g]b?\d)_vl(?P<v>\d)_rr(?P<t>\d)", -1),
    "bass-rock": (K + "growlybass/sustain/*.wav", r"^(?P<n>[a-g]b?\d)_(?P<v>\w+)_rr(?P<t>\d)", -1),
    "bass-upright": (K + "meatbass/Samples/pizz/*.wav", r"^(?P<n>[a-g]b?\d)_vl(?P<v>\d)_rr(?P<t>\d)", 0),
    "violins": (S + "Strings/Violin Section/susVib/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "violas": (S + "Strings/Viola Section/susvib/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "cellos": (S + "Strings/Cello Section/susvib/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_1", 1),
    "basses": (S + "Strings/Solo Contrabass/SusVib/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "violins-short": (S + "Strings/Violin Section/Spic/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_rr(?P<t>\d)", 1),
    "violas-short": (S + "Strings/Viola Section/spic/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_(?:rr)?(?P<t>\d)", 1),
    "cellos-short": (S + "Strings/Cello Section/spic/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_RR(?P<t>\d)", 1),
    "violins-pizz": (S + "Strings/Violin Section/Pizz/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_rr(?P<t>\d)", 1),
    "violas-pizz": (S + "Strings/Viola Section/pizz/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_(?:rr)?(?P<t>\d)", 1),
    "cellos-pizz": (S + "Strings/Cello Section/pizzT/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_RR(?P<t>\d)", 1),
    "violin": (S + "Strings/Solo Violin/Arco Vib/*.wav", r"_(?P<n>[A-G]#?\d)_(?P<v>\w)\.", 0),
    "harp": (V + "Chordophones/Composite Chordophones/Concert Harp/*.wav", r"KSHarp_(?P<n>[A-G]#?\d)_(?P<v>[a-z]+)\d", 0),
    "trumpet": (S + "Brass/Trumpet/sus/*.wav", r"sus_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "trumpet-vib": (S + "Brass/Trumpet/susvib/*.wav", r"susvib_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "trumpet-muted": (S + "Brass/Trumpet/harmonM-sus/*.wav", r"sus_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "trumpet-short": (S + "Brass/Trumpet/stac/*.wav", r"stac_(?P<n>[A-G]#?\d)_v(?P<v>\d)_rr(?P<t>\d)", 1),
    "horns": (S + "Brass/F Horn/sus/*.wav", r"sus_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "trombone": (S + "Brass/Tenor Trombone/sus/*.wav", r"sus_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "trombone-short": (S + "Brass/Tenor Trombone/stac/*.wav", r"_(?P<n>[A-G]#?\d)_v(?P<v>\d)_(?:rr)?(?P<t>\d)", 1),
    "tuba": (S + "Brass/Tuba/sus/*.wav", r"sus_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "sax-vib": (V + "Aerophones/Reed Aerophones/Tenor Saxophone/Vibrato/*.wav", r"Main_(?P<n>[A-G]#?\d)_(?P<v>)var\d", 1),
    "sax": (V + "Aerophones/Reed Aerophones/Tenor Saxophone/Non-Vibrato/*.wav", r"Main_(?P<n>[A-G]#?\d)_vl(?P<v>\d)", 1),
    "sax-short": (V + "Aerophones/Reed Aerophones/Tenor Saxophone/Staccato/*.wav", r"Main_(?P<n>[A-G]#?\d)_(?:vl)?(?P<v>\d?)_?rr(?P<t>\d)", 1),
    "flute": (S + "Woodwinds/Flute/susvib/*.wav", r"susvib_(?P<n>[A-G]#?\d)_v1_1(?P<v>)", 1),
    "clarinet": (S + "Woodwinds/Clarinet/susLong/*.wav", r"susLong_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "oboe": (S + "Woodwinds/Oboe/Vib/*.wav", r"Vib_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "harmonica": (V + "Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C/Sustains/*/*.wav", r"_(?P<v>[A-Za-z]+) ?_(?P<n>[A-G]#?\d)", 1),
    "vibraphone": (V + "Idiophones/Struck Idiophones/Vibraphone/Soft Mallets/*.wav", r"soft_(?P<n>[A-G]#?\d)_v(?P<v>\d)", 1),
    "marimba": (V + "Idiophones/Struck Idiophones/Marimba/*.wav", r"Outrigger_(?P<n>[A-G]#?\d)_(?P<v>\w+)_", 1),
    "glockenspiel": (V + "Idiophones/Struck Idiophones/Glockenspiel/*.wav", r"glock_(?P<v>\w+)_(?P<n>[A-G]#?\d)_01", 1),
    "bells": (V + "Idiophones/Struck Idiophones/Tubular Bells 1/*.wav", r"chimes_(?P<n>[A-G]#?\d)_(?P<v>\w+)_", 1),
    "kalimba": (V + "Idiophones/Plucked Idiophones/Kalimba, Kenya/*.wav", r"Spirit_(?P<n>[A-G]#?\d)_k\d+_vl3(?P<v>)", 1),
}


def recordings(source, layer=None):
    """{midi: [paths of its takes]} of one layer of a source ('' or None: any)"""
    folder, pat, octave = SOURCES[source]
    out = {}
    for f in sorted(glob.glob(glob.escape(LIBS) + "/" + folder)):
        m = re.search(pat, os.path.basename(f))
        if not m or (layer is not None and m.group("v") != layer):
            continue
        n = name_to_midi(m.group("n")) + 12 * octave
        out.setdefault(n, []).append(f)
    assert out, "no recordings for %s layer %s" % (source, layer)
    return out


def thin(notes, step):
    """as few of the notes as possible without a gap wider than `step`"""
    m = sorted(notes)
    out = [m[0]]
    while out[-1] < m[-1]:
        near = [v for v in m if out[-1] < v <= out[-1] + step]
        out.append(max(near) if near else min(v for v in m if v > out[-1]))
    return out


def ranges(notes):
    """which keys each recording plays: up to halfway to its neighbours"""
    r = []
    for i, n in enumerate(notes):
        lo = 0 if i == 0 else (notes[i - 1] + n) // 2 + 1
        hi = 127 if i == len(notes) - 1 else (n + notes[i + 1]) // 2
        r.append((lo, hi))
    return r


# ------------------------------------------------------------------ one recording

def start(x, midi, below=34.0, hpf=0.7):
    """without rumble, from the moment it begins"""
    f = 440.0 * 2 ** ((midi - 69) / 12) if midi else 40.0
    x = highpass(x, max(18.0, hpf * f)) if hpf > 0 else x
    o = max(0, onset(x, below) - int(0.002 * RATE))
    return fade(x[o:], 0.002)


def ringing(x, longest, floor=-60.0):
    """a struck or plucked note: to the end of what can be heard, or `longest` seconds, faded out"""
    e, n = level_curve(x, 40.0)
    top = int(np.argmax(e))
    noise = float(np.median(e[-12:]))
    if noise > e.max() - 45:                       # the recording ends while the note still sounds
        noise = -200.0
    stop = len(e)
    for i in range(top, len(e)):
        if e[i] < e.max() + floor or e[i] < noise + 4.0:
            stop = i
            break
    k = max(int(0.12 * RATE), min(len(x), (stop + 1) * n, int(longest * RATE)))
    x = x[:k]
    return fade(x, 0.0, min(1.8, 0.35 * k / RATE))


def speak(x, lead=0.045):
    """A bow or a breath that takes its time: the note begins where it is nearly there, so that it comes in on the beat."""
    e, n = level_curve(x, 10.0)
    e = np.convolve(np.pad(e, 1, mode="edge"), np.ones(3) / 3, mode="valid")
    a, b = int(0.3 * RATE / n), int(1.2 * RATE / n)
    body = float(np.median(e[a:b])) if len(e) > a + 8 else float(np.median(e))
    cut = int(np.argmax(e > body - 7.0)) * n - int(lead * RATE)
    if cut <= 0:
        return x
    x = x[cut:].copy()
    k = int(0.035 * RATE)
    x[:k] *= (np.sin(np.linspace(0, np.pi / 2, k)) ** 2)[:, None]
    return x


def steady(x, how_much=0.7):
    """Takes most of the slow swelling and fading out of a held note: a groove needs it as loud after a second as at its start."""
    e, n = level_curve(x, 10.0)
    p = 10 ** (e / 10)
    k = int(0.3 * RATE / n) | 1
    q = np.convolve(np.pad(p, k // 2, mode="edge"), np.ones(k) / k, mode="valid")[:len(p)]
    q = 10 * np.log10(q + 1e-20)
    a, b = int(0.4 * RATE / n), int(3.5 * RATE / n)
    if len(q) < a + 8:
        return x
    body = float(np.median(q[a:b]))
    g = np.clip(how_much * (body - q), -8.0, 8.0)
    i = int(0.18 * RATE / n)
    g[:i] = g[i]                                   # the attack keeps its shape
    t = (np.arange(len(g)) + 0.5) * n
    return x * (10 ** (np.interp(np.arange(len(x)), t, g) / 20))[:, None]


def held(x, shortest, longest, xf, within=7.0, lead=0.35):
    """a bowed or blown note: attack, and a loop that carries it for as long as it is held"""
    e, n = level_curve(x, 60.0)
    body = float(np.median(e[int(0.4 * RATE / n):max(int(0.4 * RATE / n) + 4, int(0.8 * len(e)))]))
    first = int(np.argmax(e > body - 3.0)) * n / RATE
    last = (len(e) - 1 - int(np.argmax(e[::-1] > body - 4.0))) * n / RATE - 0.12
    t0, t1 = first + lead, min(last, first + within)
    if t1 - t0 < shortest + xf + 0.1:              # a short recording: take what there is
        shortest = max(0.35, t1 - t0 - xf - 0.1)
    got = find_loop(x, t0, t1, shortest, longest, xf)
    if not got:
        raise RuntimeError("no loop in %.2f..%.2f s" % (t0, t1))
    ls, le, rho = got
    x, gained = flatten(x, ls, le, xf)
    x = x[:le + 64]
    return x, (ls, le, int(xf * RATE), rho), gained


# ------------------------------------------------------------------ instruments

LOUD, SOFT = -16.0, -18.0          # loudness of the loud and of the soft layer (dB, see studio_audio.loudness)
PEAK = 0.89                        # recordings are stored this loud; the pack's gain brings them to the level above


class Report(dict):
    pass


def finish(pack, rep, x, midi, key, layer, take, loop, natural, target, bars=0.0):
    """Adds a zone: measures pitch and loudness and writes both into the pack."""
    if loop:
        ls, le = loop[0] / RATE, loop[1] / RATE
        p = pitch_near(x, midi, 0.1, min(3.0, le - 0.1))
        loud = loudness(x, 0.06, 0.9)                 # what nearly every note plays: its first second
    else:
        p = pitch_near(x, midi, 0.12 if len(x) > 0.6 * RATE else 0.03, 1.0)
        loud = loudness(x, 0.0, 0.4)
    if bars:                                       # bars and tubes: their tones are not whole multiples, take the main one
        f = 440.0 * 2 ** ((midi - 69) / 12)
        hz, _ = line_near(x, f * bars, 0.05, 1.5)
        p = 69 + 12 * np.log2(hz / bars / 440.0)
    if abs(p - midi) > 1.6:                        # the measurement failed: trust the name
        p = float(midi)
        rep["untuned"] = rep.get("untuned", 0) + 1
    elif abs(p - midi) > 0.8:
        rep.setdefault("wrong name", []).append((midi, round(p, 2)))
    if natural is not None:                        # keep the way the instrument is tuned in itself, within reason
        nat, most = natural
        p = p - float(np.clip(p - midi - nat, -most, most)) if most else midi + nat
    g = 10 ** ((target - loud) / 20)
    pk = np.abs(x).max()
    # One note may reach 0.8 of full scale. The spike of a hard pluck is held down by up to 9 dB for that (it lasts a
    # few milliseconds); if that is not enough the note stays a little quieter.
    if g * pk > 0.8:
        over = min(20 * np.log10(g * pk / 0.8), 9.0)
        rep.setdefault("spike held (dB)", []).append(round(over, 1))
        x = tame(x, pk * 10 ** (-over / 20))
        pk = np.abs(x).max()
        g = min(g, 0.8 / pk)
    pack.add(x * (PEAK / pk), key[0], key[1], layer, take, p * 100, g * pk / PEAK, loop)
    rep.setdefault("cents", []).append(round((p - midi) * 100, 1))
    rep.setdefault("gain", []).append(round(20 * np.log10(g * pk / PEAK), 1))
    if loop:
        rep.setdefault("loop", []).append((round(loop[3], 2), round((loop[1] - loop[0]) / RATE, 2)))


def plucked(src, layers, step, longest, stereo=False, q=3, takes=1, natural=None, only=None, floor=-60.0, shape=None, below=34.0, gains=None, bars=0.0):
    """bars: which multiple of the note the main tone of a bar or tube is (0: a normal, harmonic sound). layers: names of the soft and the loud layer in the library (or one). longest: seconds at midi 36 / 60 / 84."""
    def build(rep):
        per = [recordings(src, l) for l in layers]
        notes = sorted(set.intersection(*[set(p) for p in per]))
        if only:
            notes = [n for n in notes if only[0] <= n <= only[1]]
        notes = thin(notes, step)
        nat = None
        if natural is not None:                    # cents a single note may differ from the rest, as on the real instrument
            d = []
            for n in notes:
                x = start(load(per[-1][n][0]), n, below)
                p = pitch_near(x, n, 0.12, 1.0)
                if abs(p - n) < 0.3:
                    d.append(p - n)
            nat = (float(np.median(d)), natural / 100.0)
            rep["tuning of the whole (cents)"] = round(nat[0] * 100, 1)
        pack = Pack(0, 2 if stereo else 1, q)
        for li, p in enumerate(per):
            layer = li if len(per) > 1 else 0
            for n, key in zip(notes, ranges(notes)):
                for t in range(min(takes, len(p[n]))):
                    x = load(p[n][t])
                    if not stereo:
                        x = to_mono(x)
                    x = start(x, n, below)
                    if shape:
                        x = shape(x, n)
                    x = ringing(x, float(np.interp(n, (36, 60, 84), longest)), floor)
                    target = (LOUD if layer or len(per) == 1 else SOFT) + (gains[li] if gains else 0.0)
                    finish(pack, rep, x, n, key, layer, t, None, nat, target, bars)
        rep["notes"] = notes
        return pack
    return build


def sustained(sources, step, loop=(0.8, 2.6, 0.2), stereo=False, q=3, only=None, below=30.0, within=6.0):
    """sources: (source, layer) for the soft and the loud layer, or one."""
    def build(rep):
        per = [recordings(s, l) for s, l in sources]
        pack = Pack(0, 2 if stereo else 1, q)
        for li, p in enumerate(per):
            r = only[li] if isinstance(only, list) else only       # one range, or one for each layer
            notes = thin([n for n in p if not r or r[0] <= n <= r[1]], step)
            layer = li if len(per) > 1 else 0
            for n, key in zip(notes, ranges(notes)):
                x = load(p[n][0])
                if not stereo:
                    x = to_mono(x)
                x = steady(settle(speak(start(x, n, below)), n))
                x, lp, gained = held(x, loop[0], loop[1], loop[2], within)
                rep.setdefault("gained", []).append(round(gained, 1))
                finish(pack, rep, x, n, key, layer, 0, lp, None, LOUD if layer or len(per) == 1 else SOFT)
            rep.setdefault("notes", []).append(notes)
        return pack
    return build


def nearest(p, midi, skip=0):
    """the recording closest to a note; skip=1: the second closest (another performance of nearly the same)"""
    order = sorted(p, key=lambda n: (abs(n - midi), n))
    return order[min(skip, len(order) - 1)]


def pan(x, pos):
    """x: mono or stereo, pos -1 .. 1; keeps the level"""
    l, r = (x[:, 0], x[:, -1])
    a = (pos + 1) * np.pi / 4
    return np.stack([l * np.cos(a) * 1.4142, r * np.sin(a) * 1.4142], axis=1)


def section(parts, notes, loop=None, layers=1, takes=1, q=3, longest=1.4, within=6.0, below=30.0):
    """Several instruments playing the same note, mixed in stereo.
    parts: (source, [layer names, soft .. loud], weight at midi [(midi, weight) ..], position -1 .. 1, second player or None)."""
    def build(rep):
        pack = Pack(0, 2, q)
        cache = {}
        def rec(s, l):
            if (s, l) not in cache:
                cache[(s, l)] = recordings(s, l)
            return cache[(s, l)]
        for layer in range(layers):
            for n, key in zip(notes, ranges(notes)):
                for take in range(takes):
                    mix = np.zeros((int(9 * RATE), 2))
                    end = 0
                    who = []
                    for src, names, weight, pos, doubles in parts:
                        w = float(np.interp(n, [a for a, _ in weight], [b for _, b in weight]))
                        if w < 0.02:
                            continue
                        p = rec(src, names[min(layer, len(names) - 1)])
                        for player in range(1 + doubles):
                            m = nearest(p, n, player)
                            if abs(m - n) > 7:
                                continue
                            path = p[m][(take + player) % len(p[m])]
                            x = start(load(path), m, below)
                            if loop:
                                x = speak(x)
                            real = pitch_near(x, m, 0.25 if loop else 0.03, 1.5)
                            if abs(real - m) > 0.8:
                                real = m
                            x = retune(x, n - real + (0.05 if player else 0.0))
                            lv = loudness(x, 0.25 if loop else 0.0, 1.2 if loop else 0.25)
                            x = x * (w * 10 ** ((-20 - lv) / 20) * (0.75 if player else 1.0))
                            at = int((0.011 + 0.004 * player) * RATE) if player else 0
                            x = pan(x, -pos if player and abs(pos) > 0.05 else pos)
                            k = min(len(x), len(mix) - at)
                            mix[at:at + k] += x[:k]
                            end = max(end, at + k) if not end or not loop else min(end, at + k)      # held: until the first one stops
                        who.append(src)
                    x = mix[:end]
                    if loop:
                        x, lp, gained = held(steady(x), loop[0], loop[1], loop[2], within)
                        rep.setdefault("gained", []).append(round(gained, 1))
                    else:
                        x, lp = ringing(x, longest, -52.0), None
                    finish(pack, rep, x, n, key, layer, take, lp, (0.0, 0.0) if not loop else None, LOUD if layer or layers == 1 else SOFT)
                    if layer == 0 and take == 0:
                        rep.setdefault("plays", {})[n] = "+".join(who)
        rep["notes"] = list(notes)
        return pack
    return build


def palm_mute(x, n):
    """The heel of the hand on the strings: the highs die within a few hundredths of a second, the note soon after."""
    t = np.arange(len(x)) / RATE
    dark, mid = lowpass(x, 420.0), lowpass(x, 1500.0)
    a = np.exp(-t / 0.018)[:, None]
    b = np.exp(-t / 0.075)[:, None]
    y = x * a + mid * (b - a).clip(0) + dark * (1 - b) * 0.9
    return y * (0.12 + 0.88 * np.exp(-t / 0.16))[:, None]


STR = [("basses", ["1", "3"], [(28, 0.9), (43, 0.8), (50, 0.0)], 0.35, 0),
       ("cellos", ["1", "3"], [(36, 1.0), (57, 1.0), (69, 0.25), (74, 0.0)], 0.4, 1),
       ("violas", ["1", "2"], [(47, 0.0), (52, 0.8), (72, 0.8), (82, 0.3), (88, 0.0)], 0.1, 0),
       ("violins", ["1", "2"], [(54, 0.0), (58, 0.9), (100, 1.1)], -0.45, 1)]
SHORT = [("cellos-short", ["1", "2"], [(36, 1.0), (57, 1.0), (69, 0.2), (74, 0.0)], 0.4, 0),
         ("violas-short", ["1", "2"], [(47, 0.0), (52, 0.8), (72, 0.8), (84, 0.0)], 0.1, 0),
         ("violins-short", ["1", "2"], [(54, 0.0), (58, 0.9), (100, 1.1)], -0.45, 0)]
PIZZ = [("cellos-pizz", ["1", "2"], [(36, 1.0), (57, 1.0), (69, 0.2), (74, 0.0)], 0.4, 0),
        ("violas-pizz", ["1", "2"], [(47, 0.0), (52, 0.8), (72, 0.8), (84, 0.0)], 0.1, 0),
        ("violins-pizz", ["1", "2"], [(54, 0.0), (58, 0.9), (100, 1.1)], -0.45, 0)]
SOUL = [("trombone", ["3"], [(40, 1.0), (60, 0.9), (68, 0.4), (72, 0.0)], 0.45, 0),
        ("sax", ["3"], [(43, 0.5), (50, 0.9), (76, 0.8), (84, 0.3)], 0.05, 0),
        ("trumpet", ["3"], [(51, 0.0), (56, 0.9), (88, 1.0)], -0.45, 1)]
SOUL_SHORT = [("trombone-short", ["3"], [(40, 1.0), (60, 0.9), (68, 0.4), (72, 0.0)], 0.45, 0),
              ("sax-short", ["2"], [(43, 0.5), (50, 0.9), (76, 0.8), (84, 0.3)], 0.05, 0),
              ("trumpet-short", ["3"], [(51, 0.0), (56, 0.9), (88, 1.0)], -0.45, 0)]
FILM = [("tuba", ["1", "3"], [(29, 1.0), (43, 0.8), (52, 0.0)], 0.3, 0),
        ("trombone", ["1", "3"], [(34, 0.9), (58, 0.9), (66, 0.0)], 0.35, 1),
        ("horns", ["1", "3"], [(33, 0.3), (45, 0.9), (70, 0.9), (79, 0.3)], -0.25, 1),
        ("trumpet", ["1", "3"], [(60, 0.0), (66, 0.7), (88, 1.0)], -0.1, 0)]

# id, slug, name, family, octave the instrument is at home in (0: the C below middle C is its first note), release (s), recipe, credit.
# The ids are stored in projects: never reuse one.
INSTRUMENTS = [
    (1, "grand-piano", "Grand Piano", "keys", 0, 0.35, plucked("steinway", ["3", "4"], 4, (7.5, 6.0, 3.0), stereo=True, q=3, natural=10.0), "VCSL"),
    (2, "upright-piano", "Upright Piano", "keys", 0, 0.30, plucked("knight", ["1", "2"], 4, (5.0, 4.2, 2.0), stereo=True, q=3, only=(27, 104)), "VCSL"),
    (3, "electric-piano", "Electric Piano", "keys", 0, 0.25, plucked("rhodes", ["2", "5"], 6, (6.5, 5.5, 3.0), natural=5.0, q=4), "jRhodes3d"),
    (4, "harpsichord", "Harpsichord", "keys", 0, 0.18, plucked("harpsichord", [""], 4, (4.5, 4.0, 2.2), stereo=True, q=3), "VCSL"),
    (5, "church-organ", "Church Organ", "keys", 0, 0.55, sustained([("organ-quiet", ""), ("organ-loud", "")], 6, (1.2, 3.0, 0.25), stereo=True, q=3, only=[(45, 96), (36, 96)]), "VCSL"),   # below that the quiet pipes drown in the noise of the wind
    (10, "nylon-guitar", "Nylon Guitar", "guitar", 0, 0.30, plucked("nylon", [""], 3, (4.5, 3.6, 1.8), q=4, only=(38, 84)), "FreePats"),
    (11, "steel-guitar", "Steel Guitar", "guitar", 0, 0.30, plucked("archtop-mic", ["2", "4"], 4, (4.5, 3.8, 2.0), q=4, takes=1), "Shinyguitar"),
    (12, "jazz-guitar", "Jazz Guitar", "guitar", 0, 0.25, plucked("archtop", ["2", "4"], 4, (4.5, 3.8, 2.0), q=4), "Shinyguitar"),
    (13, "electric-guitar", "Electric Guitar", "guitar", 0, 0.12, plucked("emily", ["mp", "f"], 4, (4.1, 4.1, 3.0), q=4, takes=1), "Emilyguitar"),
    (14, "muted-guitar", "Muted Guitar", "guitar", -1, 0.08, plucked("emily", ["mf", "f"], 4, (0.8, 0.7, 0.5), q=4, takes=2, only=(37, 76), shape=palm_mute, floor=-50.0), "Emilyguitar"),
    (20, "finger-bass", "Finger Bass", "bass", -1, 0.09, plucked("bass-finger", ["2", "4"], 4, (3.6, 2.4, 1.4), q=4), "Pastabass"),
    (21, "rock-bass", "Rock Bass", "bass", -1, 0.09, plucked("bass-rock", ["p", "ff"], 4, (4.0, 2.6, 1.6), q=4), "Growlybass"),
    (22, "muted-bass", "Muted Bass", "bass", -1, 0.08, plucked("bass-muted", ["1", "3"], 4, (2.6, 2.0, 1.2), q=4), "Pastabass"),
    (23, "upright-bass", "Upright Bass", "bass", -1, 0.12, plucked("bass-upright", ["2", "4"], 4, (3.0, 2.0, 1.4), q=4, only=(26, 60)), "Meatbass"),
    (30, "string-section", "String Section", "strings", 0, 0.40, section(STR, list(range(28, 93, 4)), (2.0, 4.0, 0.5), layers=2, q=3), "VSCO 2 CE"),
    (31, "short-strings", "Short Strings", "strings", 0, 0.25, section(SHORT, list(range(36, 93, 4)), layers=2, takes=2, longest=1.2), "VSCO 2 CE"),
    (32, "pizzicato", "Pizzicato", "strings", 0, 0.30, section(PIZZ, list(range(36, 93, 4)), layers=2, takes=2, longest=1.4), "VSCO 2 CE"),
    (33, "solo-violin", "Solo Violin", "strings", 1, 0.18, sustained([("violin", "p"), ("violin", "f")], 5, (0.9, 3.0, 0.22)), "VSCO 2 CE"),
    (34, "harp", "Harp", "strings", 0, 1.20, plucked("harp", [None], 4, (5.0, 4.5, 2.2), stereo=True, q=3, only=(28, 101)), "VCSL"),
    (40, "trumpet", "Trumpet", "brass", 1, 0.12, sustained([("trumpet-vib", "2"), ("trumpet", "3")], 4, (0.8, 2.6, 0.2)), "VSCO 2 CE"),
    (41, "muted-trumpet", "Muted Trumpet", "brass", 1, 0.12, sustained([("trumpet-muted", "1"), ("trumpet-muted", "3")], 4, (0.8, 2.6, 0.2)), "VSCO 2 CE"),
    (42, "french-horns", "French Horns", "brass", 0, 0.18, sustained([("horns", "1"), ("horns", "3")], 5, (0.8, 2.6, 0.2), stereo=True), "VSCO 2 CE"),
    (43, "horn-section", "Horn Section", "brass", 1, 0.14, section(SOUL, list(range(40, 89, 4)), (0.9, 2.6, 0.3)), "VSCO 2 CE, VCSL"),
    (44, "horn-stabs", "Horn Stabs", "brass", 1, 0.12, section(SOUL_SHORT, list(range(40, 89, 4)), takes=2, longest=0.9), "VSCO 2 CE, VCSL"),
    (45, "film-brass", "Film Brass", "brass", -1, 0.30, section(FILM, list(range(30, 83, 4)), (1.2, 3.0, 0.4), layers=2), "VSCO 2 CE"),
    (50, "tenor-sax", "Tenor Sax", "winds", 0, 0.12, sustained([("sax-vib", ""), ("sax", "3")], 4, (0.8, 2.8, 0.2)), "VCSL"),
    (51, "flute", "Flute", "winds", 1, 0.14, sustained([("flute", "")], 5, (0.8, 2.8, 0.2)), "VSCO 2 CE"),
    (52, "clarinet", "Clarinet", "winds", 1, 0.12, sustained([("clarinet", "1"), ("clarinet", "3")], 4, (0.8, 2.6, 0.2)), "VSCO 2 CE"),
    (53, "oboe", "Oboe", "winds", 1, 0.12, sustained([("oboe", "1"), ("oboe", "3")], 4, (0.8, 2.6, 0.2)), "VSCO 2 CE"),
    (54, "harmonica", "Harmonica", "winds", 1, 0.10, sustained([("harmonica", "Vib"), ("harmonica", "Normal")], 5, (0.8, 2.4, 0.2)), "VCSL"),
    (60, "vibraphone", "Vibraphone", "mallets", 1, 1.60, plucked("vibraphone", ["1", "2"], 6, (6.0, 6.0, 4.0), q=4, only=(50, 90), bars=1.0), "VCSL"),
    (61, "marimba", "Marimba", "mallets", 1, 0.80, plucked("marimba", ["med", "loud"], 7, (2.6, 1.8, 0.8), stereo=True, bars=1.0), "VCSL"),
    (62, "glockenspiel", "Glockenspiel", "mallets", 2, 2.50, plucked("glockenspiel", ["loud"], 7, (3.5, 3.5, 3.5), stereo=True, bars=1.0), "VCSL"),
    (63, "tubular-bells", "Tubular Bells", "mallets", 1, 2.50, plucked("bells", [None], 5, (8.0, 8.0, 7.0), stereo=True, q=3, bars=2.0), "VCSL"),
    (64, "real-kalimba", "Real Kalimba", "mallets", 1, 1.50, plucked("kalimba", [""], 5, (3.0, 3.0, 2.0), stereo=True, bars=1.0), "VCSL"),
]


# ------------------------------------------------------------------ drums

def bell(x, hz, gain_db, q=1.0):
    """a bell-shaped equaliser band"""
    from scipy.signal import lfilter
    A = 10 ** (gain_db / 40)
    w = 2 * np.pi * hz / RATE
    al = np.sin(w) / (2 * q)
    b = np.array([1 + al * A, -2 * np.cos(w), 1 - al * A])
    a = np.array([1 + al / A, -2 * np.cos(w), 1 - al / A])
    return lfilter(b / a[0], a / a[0], x, axis=0)


def mics(*paths_weights):
    """one hit, heard by several microphones at once: (path, weight). Stereo; what is mono sits in the middle."""
    out = None
    for path, w in paths_weights:
        x = load(path) * w
        if x.shape[1] == 1:
            x = np.repeat(x, 2, axis=1)
        if out is None:
            out = x
        else:
            n = min(len(out), len(x))
            out = out[:n] + x[:n]
    return out


def rusty(piece, art, prefix, weights, levels, takes, wav="flac"):
    """Big Rusty Drums: [layer][take] -> microphones mixed. levels: the library's velocity number of the soft and the loud layer"""
    def get():
        r = []
        for v in levels:
            r.append([mics(*[("%s/%sbig-rusty-drums/Samples/%s/%s/%s/%s_vl%d_rr%d.%s" % (LIBS, K, piece, art, mic, prefix, v, t + 1, wav), w)
                             for mic, w in weights]) for t in range(takes)])
        return r
    return get


def jazz(folder, name, weights, soft, loud):
    """Virtuosity Drums; soft and loud: the ends of the file names ('vl2_rr1') of the takes"""
    def get():
        return [[mics(*[("%s/virtuosity_drums/Samples/%s/%s/%s_%s_%s.flac" % (LIBS, mic, folder, mic, name, e), w) for mic, w in weights]) for e in ends]
                for ends in (soft, loud)]
    return get


def files(pattern, *layers, mono_=False):
    def get():
        r = []
        for names in layers:
            r.append([load(LIBS + "/" + pattern % n) for n in names])
        return [[to_mono(x) if mono_ else x for x in l] for l in r]
    return get


def hit(get, loud, length, shape=None, hold=6.0, dense=0.0, hp=28.0, q=3, softer=3.0, channels=2):
    """loud: level of the loud layer over its first 0.15 s (dB); the soft one lies `softer` dB below it.
    hold: how far the first spike may be held down; dense: 0..1, how much tape-like saturation thickens the hit."""
    def build(rep):
        pack = Pack(1, channels, q)
        layers = get()
        for li, takes in enumerate(layers):
            top = li == len(layers) - 1
            for ti, x in enumerate(takes):
                x = highpass(x, hp)
                o = max(0, onset(x, 30.0, 0.5) - int(0.0006 * RATE))
                x = fade(x[o:], 0.0006)
                if shape:
                    x = shape(x)
                x = x / np.abs(x).max()
                if dense > 0:
                    k = 0.4 + 2.2 * dense
                    x = np.tanh(k * x) / np.tanh(k)
                x = ringing(x, length, -58.0)
                want = loud - (0.0 if top else softer)
                g = 10 ** ((want - loudness(x, 0.0, 0.15)) / 20)
                pk = np.abs(x).max()
                if g * pk > PEAK:
                    over = min(20 * np.log10(g * pk / PEAK), hold)
                    rep.setdefault("spike held (dB)", []).append(round(over, 1))
                    x = tame(x, pk * 10 ** (-over / 20), 0.03)
                    pk = np.abs(x).max()
                    g = min(g, PEAK / pk)
                pack.add(x * (PEAK / pk), 0, 127, li if len(layers) > 1 else 0, ti, 0, g * pk / PEAK)
                rep.setdefault("gain", []).append(round(20 * np.log10(g * pk / PEAK), 1))
                rep.setdefault("loud", []).append(round(loudness(x * g, 0.0, 0.15), 1))
        return pack
    return build


def rock_kick(x):
    return bell(bell(bell(x, 62, 3.0, 0.9), 330, -5.0, 0.8), 3600, 4.0, 0.9)


def rock_snare(x):
    return bell(bell(bell(x, 195, 2.0, 1.1), 480, -2.0, 1.0), 5000, 2.0, 0.8)


def rock_tom(x):
    return bell(bell(x, 380, -4.0, 0.8), 4200, 3.0, 0.8)


def air(x):
    return bell(highpass(x, 220.0), 9500, 1.5, 0.7)


TAKES3 = lambda v: ["vl%d_rr%d" % (v, r) for r in (1, 2, 3)]                 # noqa: E731
P_ = "virtuosity_drums/Samples/perc/close/"
KM = [("kickmic", 0.8), ("mid", 1.0), ("oh", 1.6), ("room", 0.45)]
SM = [("snaremic", 1.0), ("oh", 1.1), ("mid", 0.8), ("room", 0.35)]
TM = [("mid", 1.0), ("oh", 1.2), ("room", 0.35)]
CM = [("oh", 1.0), ("mid", 0.35)]

# id, slug, name, group, recipe, credit
HITS = [
    (1, "d-rock-kick", "Rock Kick", "kick", hit(rusty("kick_24", "kick", "k", [("kick", 1.0), ("oh", 0.55), ("sn", 0.12)], (8, 13), 3), -7.5, 0.7, rock_kick, dense=0.45), "Big Rusty Drums"),
    (2, "d-jazz-kick", "Jazz Kick", "kick", hit(jazz("kick", "kick_snon", KM, TAKES3(2), TAKES3(4)), -8.5, 0.9, dense=0.2), "Virtuosity Drums"),
    (3, "d-cajon-low", "Cajon Low", "kick", hit(files(V + "Idiophones/Struck Idiophones/Cajon/Cajon_hit1_%s.wav", ("mp_rr1", "mp_rr2"), ("fff_rr1", "fff_rr2")), -9.5, 0.6, dense=0.2), "VCSL"),
    (10, "d-rock-snare", "Rock Snare", "snare", hit(rusty("snare_14", "rimshot", "sn_rims", [("top", 0.8), ("btm", 0.45), ("oh", 0.8)], (3, 6), 3), -9.5, 0.65, rock_snare, dense=0.4, hp=90.0), "Big Rusty Drums"),
    (11, "d-fat-snare", "Fat Snare", "snare", hit(rusty("snare_14", "center", "sn_center", [("top", 1.0), ("btm", 0.6), ("oh", 0.8)], (6, 10), 3), -10.0, 0.7, None, dense=0.35, hp=80.0), "Big Rusty Drums"),
    (12, "d-jazz-snare", "Jazz Snare", "snare", hit(jazz("snare", "snare_center", SM, ["vl16", "vl17", "vl18"], ["vl31", "vl32", "vl33"]), -11.0, 0.8, dense=0.15, hp=80.0), "Virtuosity Drums"),
    (13, "d-brush-snare", "Brush Snare", "snare", hit(rusty("snare_14", "brush", "sn_b", [("top", 1.0), ("btm", 0.5), ("oh", 1.0)], (4, 7), 3), -13.0, 0.7, None, dense=0.1, hp=90.0), "Big Rusty Drums"),
    (14, "d-side-stick", "Side Stick", "snare", hit(rusty("snare_14", "sidestick", "sn_ss", [("top", 1.0), ("btm", 0.3), ("oh", 1.0)], (2, 4), 3), -13.5, 0.45, None, dense=0.2, hp=120.0), "Big Rusty Drums"),
    (15, "d-cajon-slap", "Cajon Slap", "snare", hit(files(V + "Idiophones/Struck Idiophones/Cajon/Cajon_hit3_%s.wav", ("mp_rr1", "mp_rr2"), ("f_rr1", "f_rr2")), -11.0, 0.5, dense=0.2, hp=60.0), "VCSL"),
    (20, "d-rock-hat", "Rock Hat Closed", "hats", hit(rusty("hihat_14", "tc", "ht_tc", [("cl", 0.7), ("oh", 1.0)], (5, 8), 4), -15.5, 0.35, air, dense=0.1, hp=200.0), "Big Rusty Drums"),
    (21, "d-rock-hat-open", "Rock Hat Open", "hats", hit(rusty("hihat_14", "ho", "ht_ho", [("cl", 0.6), ("oh", 1.0)], (2, 4), 2), -12.0, 2.2, air, dense=0.1, hp=200.0), "Big Rusty Drums"),
    (22, "d-jazz-hat", "Jazz Hat Closed", "hats", hit(jazz("hh", "hh_closed", CM, TAKES3(2), TAKES3(4)), -16.5, 0.4, air, hp=200.0), "Virtuosity Drums"),
    (23, "d-jazz-hat-open", "Jazz Hat Open", "hats", hit(jazz("hh", "hh_open", CM, TAKES3(2)[:2], TAKES3(4)[:2]), -13.0, 2.4, air, hp=200.0), "Virtuosity Drums"),
    (24, "d-foot-hat", "Foot Hat", "hats", hit(jazz("hh", "hh_pedal", CM, TAKES3(2), TAKES3(3)), -17.5, 0.35, air, hp=200.0), "Virtuosity Drums"),
    (25, "d-brush-hat", "Brush Hat", "hats", hit(rusty("hihat_14", "cl_brush", "ht_cl_b", [("cl", 0.7), ("oh", 1.0)], (3, 5), 3), -17.5, 0.4, air, hp=200.0), "Big Rusty Drums"),
    (30, "d-rock-crash", "Rock Crash", "cymbals", hit(rusty("crash_17", "cr", "cr", [("cl", 0.4), ("oh", 1.0)], (3, 5), 2), -12.0, 4.5, air, hp=140.0), "Big Rusty Drums"),
    (31, "d-rock-ride", "Rock Ride", "cymbals", hit(rusty("ride_22", "rd", "rd", [("cl", 0.5), ("oh", 1.0)], (5, 9), 2), -15.5, 2.8, air, hp=160.0), "Big Rusty Drums"),
    (32, "d-ride-bell", "Ride Bell", "cymbals", hit(rusty("ride_22", "bl", "rd_bl", [("cl", 0.5), ("oh", 1.0)], (2, 4), 2), -15.0, 2.4, air, hp=160.0), "Big Rusty Drums"),
    (33, "d-china", "China", "cymbals", hit(rusty("china_18", "cn", "cn", [("cl", 0.4), ("oh", 1.0)], (3, 5), 2), -12.0, 2.6, air, hp=140.0), "Big Rusty Drums"),
    (34, "d-jazz-ride", "Jazz Ride", "cymbals", hit(jazz("ride", "ride_ride", CM, TAKES3(2), TAKES3(3)), -17.0, 2.8, air, hp=160.0), "Virtuosity Drums"),
    (35, "d-jazz-crash", "Jazz Crash", "cymbals", hit(jazz("crash", "crash_crash", CM, TAKES3(2)[:2], TAKES3(3)[:2]), -13.5, 4.0, air, hp=140.0), "Virtuosity Drums"),
    (36, "d-brush-ride", "Brush Ride", "cymbals", hit(rusty("ride_22", "brush", "rd_b", [("cl", 0.5), ("oh", 1.0)], (2, 4), 2), -18.0, 2.2, air, hp=160.0), "Big Rusty Drums"),
    (40, "d-rock-tom-high", "Rock Tom High", "toms", hit(rusty("tom_14", "center", "t14", [("cl", 1.0), ("oh", 0.7), ("sn", 0.1)], (4, 6), 2), -8.5, 1.1, rock_tom, dense=0.35, hp=55.0), "Big Rusty Drums"),
    (41, "d-rock-tom-low", "Rock Tom Low", "toms", hit(rusty("tom_18", "center", "t18", [("cl", 1.0), ("oh", 0.7), ("sn", 0.1)], (5, 8), 2), -8.0, 1.3, rock_tom, dense=0.35, hp=40.0), "Big Rusty Drums"),
    (42, "d-jazz-tom-high", "Jazz Tom High", "toms", hit(jazz("htom", "htom_center", TM, ["vl8", "vl9"], ["vl15", "vl16"]), -10.0, 1.1, None, dense=0.15, hp=60.0), "Virtuosity Drums"),
    (43, "d-jazz-tom-low", "Jazz Tom Low", "toms", hit(jazz("ltom", "ltom_center", TM, ["vl8", "vl9"], ["vl15", "vl16"]), -9.5, 1.3, None, dense=0.15, hp=45.0), "Virtuosity Drums"),
    (50, "d-hand-claps", "Hand Claps", "hands", hit(files(V + "Idiophones/Struck Idiophones/Claps/Clap_%s.wav", ("rr1", "rr2", "rr3", "rr4")), -12.0, 0.45, None, dense=0.2, hp=200.0), "VCSL"),
    (51, "d-tambourine", "Tambourine", "hands", hit(files(P_ + "tambourine/Tamb1_Shake_rr%d_Close.wav", (1, 2, 3, 4)), -15.5, 0.45, None, hp=500.0, channels=1), "Virtuosity Drums"),
    (52, "d-shaker", "Shaker", "hands", hit(files(P_ + "shaker/LShaker_Shake1D_rr%d_Close.wav", (1, 2, 3, 4)), -17.0, 0.35, None, hp=500.0, channels=1), "Virtuosity Drums"),
    (53, "d-cabasa", "Cabasa", "hands", hit(files(P_ + "cabasa/Cabasa1_Rub_%s_Close.wav", ("v1_rr1", "v1_rr2", "v1_rr3"), ("v2_rr1", "v2_rr2", "v2_rr3")), -16.0, 0.4, None, hp=500.0, channels=1), "Virtuosity Drums"),
    (54, "d-cowbell", "Cowbell", "hands", hit(files(P_ + "cowbell/Cowbell1_Normal_%s_Close.wav", ("v2_rr1", "v2_rr2"), ("v3_rr1", "v3_rr2")), -13.0, 0.5, None, hp=200.0, channels=1), "Virtuosity Drums"),
    (55, "d-claves", "Claves", "hands", hit(files(P_ + "claves/Claves1_Hit_%s_Close.wav", ("v2_rr1", "v2_rr2"), ("v3_rr1", "v3_rr2")), -15.0, 0.4, None, hp=400.0, channels=1), "Virtuosity Drums"),
    (56, "d-triangle", "Triangle", "hands", hit(files(P_ + "triangle/Triangle1_Hit_%s_Close.wav", ("v1_rr1", "v1_rr2"), ("v2_rr1", "v2_rr2")), -16.0, 2.2, None, hp=800.0, channels=1), "Virtuosity Drums"),
    (57, "d-agogo-high", "Agogo High", "hands", hit(files(P_ + "agogo/Agogo_High_%s_Close.wav", ("v2_rr1", "v2_rr2"), ("v3_rr1", "v3_rr2")), -14.0, 0.7, None, hp=250.0, channels=1), "Virtuosity Drums"),
    (58, "d-agogo-low", "Agogo Low", "hands", hit(files(P_ + "agogo/Agogo_Low_%s_Close.wav", ("v1_rr1", "v1_rr2"), ("v2_rr1", "v2_rr2")), -14.0, 0.7, None, hp=200.0, channels=1), "Virtuosity Drums"),
    (59, "d-bongo-high", "Bongo High", "hands", hit(files(P_ + "bongoh/BongoH_Hit1_%s_Close.wav", ("v2_rr1", "v2_rr2", "v2_rr3"), ("v3_rr1", "v3_rr2", "v3_rr3")), -12.0, 0.45, None, dense=0.15, hp=120.0, channels=1), "Virtuosity Drums"),
    (60, "d-bongo-low", "Bongo Low", "hands", hit(files(P_ + "bongol/BongoL_Hit1_%s_Close.wav", ("v2_rr1", "v2_rr2", "v2_rr3"), ("v3_rr1", "v3_rr2", "v3_rr3")), -11.5, 0.5, None, dense=0.15, hp=100.0, channels=1), "Virtuosity Drums"),
    (61, "d-conga-high", "Conga High", "hands", hit(files(P_ + "conga/Conga_22_HitN_51_100_rr%d_Close.wav", (1, 2, 3, 4)), -11.0, 0.55, None, dense=0.15, hp=80.0, channels=1), "Virtuosity Drums"),
    (62, "d-conga-low", "Conga Low", "hands", hit(files(P_ + "tumba/Tumba_24_HitN_%s_Close.wav", ("71_100_rr1", "71_100_rr2", "71_100_rr3"), ("101_127_rr1", "101_127_rr2", "101_127_rr3")), -10.5, 0.65, None, dense=0.15, hp=60.0, channels=1), "Virtuosity Drums"),
    (63, "d-guiro", "Guiro", "hands", hit(files(P_ + "guiro/Guiro_Fast_rr%d_Close.wav", (1, 2, 3)), -17.0, 0.6, None, hp=400.0, channels=1), "Virtuosity Drums"),
    (64, "d-vibraslap", "Vibraslap", "hands", hit(files(P_ + "vibraslap/Vibraslap1_1_Hit_71_127_rr%d_Close.wav", (1, 2)), -16.0, 1.2, None, hp=300.0, channels=1), "Virtuosity Drums"),
]


# General MIDI drum note (for the MIDI export), the name of a drum lane (three letters), the name on a pad
LANES = {
    "d-rock-kick": (36, "KIK", "Kick"), "d-jazz-kick": (36, "KIK", "Kick"), "d-cajon-low": (36, "CJN", "Cajon"),
    "d-rock-snare": (38, "SNR", "Snare"), "d-fat-snare": (40, "SNR", "Fat snare"), "d-jazz-snare": (38, "SNR", "Snare"),
    "d-brush-snare": (38, "BRS", "Brush"), "d-side-stick": (37, "STK", "Stick"), "d-cajon-slap": (38, "SLP", "Slap"),
    "d-rock-hat": (42, "CH", "CH"), "d-rock-hat-open": (46, "OH", "OH"), "d-jazz-hat": (42, "CH", "CH"), "d-jazz-hat-open": (46, "OH", "OH"),
    "d-foot-hat": (44, "FHT", "Foot hat"), "d-brush-hat": (42, "BHT", "Brush hat"),
    "d-rock-crash": (49, "CRS", "Crash"), "d-rock-ride": (51, "RDE", "Ride"), "d-ride-bell": (53, "BEL", "Ride bell"), "d-china": (52, "CHN", "China"),
    "d-jazz-ride": (51, "RDE", "Ride"), "d-jazz-crash": (49, "CRS", "Crash"), "d-brush-ride": (51, "RDE", "Ride"),
    "d-rock-tom-high": (50, "TMH", "Tom hi"), "d-rock-tom-low": (45, "TML", "Tom lo"),
    "d-jazz-tom-high": (50, "TMH", "Tom hi"), "d-jazz-tom-low": (45, "TML", "Tom lo"),
    "d-hand-claps": (39, "CLP", "Claps"), "d-tambourine": (54, "TMB", "Tamb"), "d-shaker": (70, "SHK", "Shaker"), "d-cabasa": (69, "CAB", "Cabasa"),
    "d-cowbell": (56, "COW", "Cowbell"), "d-claves": (75, "CLV", "Claves"), "d-triangle": (81, "TRI", "Triangle"),
    "d-agogo-high": (67, "AGH", "Agogo hi"), "d-agogo-low": (68, "AGL", "Agogo lo"),
    "d-bongo-high": (60, "BOH", "Bongo hi"), "d-bongo-low": (61, "BOL", "Bongo lo"),
    "d-conga-high": (63, "COH", "Conga hi"), "d-conga-low": (64, "COL", "Conga lo"),
    "d-guiro": (73, "GUI", "Guiro"), "d-vibraslap": (58, "VIB", "Vibraslap"),
}


LIBRARIES = {
    "VCSL": ("Versilian Community Sample Library", "Versilian Studios and its contributors", "https://github.com/sgossner/VCSL", "CC0 1.0"),
    "VSCO 2 CE": ("VSCO 2 Community Edition", "Versilian Studios", "https://github.com/sgossner/VSCO-2-CE", "CC0 1.0"),
    "FreePats": ("Spanish Classical Guitar", "roberto@zenvoid.org, for the FreePats project", "https://github.com/freepats/spanish-classical-guitar", "CC0 1.0"),
    "Shinyguitar": ("Shinyguitar", "Karoryfer Samples (D. Smolken)", "https://github.com/sfzinstruments/karoryfer.shinyguitar", "CC0 1.0"),
    "Emilyguitar": ("Emilyguitar", "Karoryfer Samples (D. Smolken)", "https://github.com/sfzinstruments/karoryfer.emilyguitar", "CC0 1.0"),
    "Growlybass": ("Growlybass", "Karoryfer Samples", "https://github.com/sfzinstruments/karoryfer.growlybass", "CC0 1.0"),
    "Pastabass": ("Pastabass", "Karoryfer Samples (spacecoyote, D. Smolken)", "https://github.com/sfzinstruments/karoryfer.pastabass", "CC0 1.0"),
    "Meatbass": ("Meatbass", "Karoryfer Samples (D. Smolken, Ludwik Zamenhof)", "https://github.com/sfzinstruments/karoryfer.meatbass", "CC0 1.0"),
    "Big Rusty Drums": ("Big Rusty Drums", "Karoryfer Samples", "https://github.com/sfzinstruments/karoryfer.big-rusty-drums", "CC0 1.0"),
    "Virtuosity Drums": ("Virtuosity Drums", "Versilian Studios, played by Austin McMahon at Virtuosity Musical Instruments, Boston",
                         "https://github.com/sfzinstruments/virtuosity_drums", "CC0 1.0"),
    "jRhodes3d": ("jRhodes3d", "Jeffrey Learman", "https://github.com/sfzinstruments/jlearman.jRhodes3d", "CC BY 4.0"),
}


def holds(slug):
    """does a note of this pack sound for as long as it is held? (its recordings have loops)"""
    import struct
    d = open(os.path.join(OUT, slug + ".lds"), "rb").read()
    n = struct.unpack_from("<H", d, 8)[0]
    return any(struct.unpack_from("<I", d, 16 + 36 * i + 28)[0] for i in range(n))


def write_lists():
    """the engine's list of sounds, and the credits"""
    o = ["// Written by content/tools/build_studio.py: the Studio sounds. An id is stored in projects and is never given to another sound.",
         "// LD_STUDIO_INSTRUMENT(id, name, group, pack, release in seconds, home octave, sounds for as long as it is held)"]
    for e in INSTRUMENTS:
        o.append('LD_STUDIO_INSTRUMENT(%d, "%s", "%s", "%s.lds", %.2ff, %d, %d)' % (e[0], e[2], e[3], e[1], e[5], e[4], holds(e[1])))
    o.append("// LD_STUDIO_HIT(id, name, group, pack, General MIDI drum note, lane, pad)")
    for e in HITS:
        o.append('LD_STUDIO_HIT(%d, "%s", "%s", "%s.lds", %d, "%s", "%s")' % ((e[0], e[2], e[3], e[1]) + LANES[e[1]]))
    open(os.path.join(ROOT, "engine", "src", "studio_table.inc"), "w").write("\n".join(o) + "\n")

    c = ["# Where the Studio sounds come from", "",
         "Every file in this folder was made by `content/tools/build_studio.py` from the recordings below. They were cut, tuned,",
         "levelled, looped, mixed down from several microphones (drums) and compressed; none of them is an original file of its library.", "",
         "**The Electric Piano is based on samples from jRhodes3d by Jeffrey Learman** (https://github.com/sfzinstruments/jlearman.jRhodes3d),",
         "licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/) and changed as described above. Whoever passes the app or",
         "this pack on has to keep this credit; music made with it needs none. Everything else is in the public domain (CC0 1.0): no credit",
         "needed, given gladly.", "",
         "| Library | By | Licence | Used for |", "|---|---|---|---|"]
    used = {}
    for e in list(INSTRUMENTS) + list(HITS):
        for lib in e[-1].split(", "):
            used.setdefault(lib, []).append(e[2])
    for lib in LIBRARIES:
        full, by, url, lic = LIBRARIES[lib]
        c.append("| [%s](%s) | %s | %s | %s |" % (full, url, by, lic, ", ".join(used.pop(lib))))
    assert not used, "a sound without a known source: %s" % used
    open(os.path.join(OUT, "CREDITS.md"), "w").write("\n".join(c) + "\n")


# ------------------------------------------------------------------ running it

def make(job):
    kind, entry = job
    slug = entry[1]
    rep = Report(slug=slug, name=entry[2])
    try:
        pack = entry[6](rep) if kind == "instrument" else entry[4](rep)
        data = pack.bytes()
    except Exception as e:                          # noqa: BLE001 - reported, and the run fails at the end
        import traceback
        rep["error"] = traceback.format_exc() if os.environ.get("STUDIO_TRACE") else repr(e)
        return rep
    path = os.path.join(OUT, slug + ".lds")
    with open(path, "wb") as f:
        f.write(data)
    rep.update(kB=round(len(data) / 1024), seconds=round(pack.seconds(), 1), zones=len(pack.zones), channels=pack.ch, streams=len(pack.streams))
    return rep


def main():
    global LIBS
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--libs", default="")
    ap.add_argument("--only", default="")
    ap.add_argument("--report", default="")
    ap.add_argument("--lists", action="store_true", help="only write the engine's list and the credits, from the packs that are there")
    a = ap.parse_args()
    if a.lists:
        write_lists()
        return
    if not a.libs:
        ap.error("--libs is needed")
    LIBS = os.path.abspath(a.libs)
    os.makedirs(OUT, exist_ok=True)
    only = set(x for x in a.only.split(",") if x)
    jobs = [i for i, j in enumerate(ALL) if not only or j[1][1] in only]
    with mp.get_context("fork").Pool(2) as pool:
        reports = pool.map(_run, jobs, chunksize=1)
    total = 0
    for r in reports:
        if "error" in r:
            print("FAILED %s: %s" % (r["slug"], r["error"]))
            continue
        total += r["kB"]
        if "loud" in r:
            print("%-16s %5d kB %3d takes %5.1f s ch %d | level %5.1f..%5.1f dB | gain %+5.1f..%+5.1f dB%s" % (
                r["slug"], r["kB"], r["zones"], r["seconds"], r["channels"], min(r["loud"]), max(r["loud"]), min(r["gain"]), max(r["gain"]),
                " | spikes held up to %.1f dB" % max(r["spike held (dB)"]) if r.get("spike held (dB)") else ""))
            continue
        c = r.get("cents", [0])
        lp = r.get("loop")
        if r.get("spike held (dB)"):
            c2 = r["spike held (dB)"]
            r["note"] = " | spikes held: %d, up to %.1f dB" % (len(c2), max(c2))
        print("%-16s %5d kB %3d zones %6.1f s ch %d | off pitch %+5.1f..%+5.1f cents | gain %+5.1f..%+5.1f dB%s%s" % (
            r["slug"], r["kB"], r["zones"], r["seconds"], r["channels"], min(c), max(c), min(r["gain"]), max(r["gain"]),
            " | loops alike %.2f..%.2f, %.1f..%.1f s, evened out %s dB" % (min(x[0] for x in lp), max(x[0] for x in lp), min(x[1] for x in lp), max(x[1] for x in lp),
                                                                        "%.1f" % max(abs(g) for g in r["gained"])) if lp else "",
            (" | pitch not measurable: %d" % r["untuned"] if r.get("untuned") else "") + (" | named wrongly: %s" % r["wrong name"] if r.get("wrong name") else "") + r.get("note", "")))
    print("%d packs, %.1f MB" % (len(reports), total / 1024))
    if a.report:
        json.dump(reports, open(a.report, "w"), indent=1, default=str)
    if any("error" in r for r in reports):
        sys.exit(1)
    write_lists()


def _run(i):
    return make(ALL[i])


ALL = [("instrument", e) for e in INSTRUMENTS] + [("hit", e) for e in HITS]

if __name__ == "__main__":
    main()
