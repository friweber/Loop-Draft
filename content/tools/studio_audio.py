"""Audio helpers for build_studio.py: reading, trimming, measuring, looping and packing recordings.

Nothing here is judged by ear. Pitch, loudness, loop quality and the loss through compression are all measured.
"""
import math
import os
import re
import struct
import subprocess
import tempfile

import numpy as np
import soundfile as sf
from scipy.signal import butter, resample_poly, sosfilt, sosfiltfilt

RATE = 44100
_NOTE = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


# ------------------------------------------------------------------ basics

def name_to_midi(s):
    """'A#3', 'eb2', 'Gb-1' -> midi, C4 = 60 (a library may count its octaves differently: see `octave` in the recipes)"""
    m = re.match(r"^([A-Ga-g])([#b]?)(-?\d)$", s)
    if not m:
        return None
    return _NOTE[m.group(1).upper()] + {"#": 1, "b": -1, "": 0}[m.group(2)] + 12 * (int(m.group(3)) + 1)


def load(path):
    x, sr = sf.read(path, dtype="float32", always_2d=True)
    x = x.astype(np.float64)
    if sr != RATE:
        g = math.gcd(sr, RATE)
        x = resample_poly(x, RATE // g, sr // g, axis=0)
    return x - x.mean(axis=0)


def mono(x):
    return x.mean(axis=1) if x.ndim == 2 else x


def to_mono(x):
    """One channel out of two: the sum where both hear the same, otherwise the better microphone (no comb filter)."""
    if x.shape[1] == 1:
        return x
    a, b = x[:, 0], x[:, 1]
    r = float((a * b).sum() / math.sqrt((a * a).sum() * (b * b).sum() + 1e-20))
    if r > 0.6:
        return ((a + b) * 0.5)[:, None]
    return (a if (a * a).sum() >= (b * b).sum() else b)[:, None]


def db(v):
    return 20.0 * math.log10(max(float(v), 1e-10))


def level_curve(x, ms=10.0):
    n = max(8, int(RATE * ms / 1000))
    m2 = (x * x).mean(axis=1) if x.ndim == 2 else x * x
    k = len(m2) // n
    if k < 1:
        return np.array([-200.0]), n
    return 10.0 * np.log10(m2[:k * n].reshape(k, n).mean(axis=1) + 1e-20), n


def onset(x, below=34.0, ms=1.0):
    """The first moment that comes within `below` dB of the loudest one (samples)."""
    e, n = level_curve(x, ms)
    return max(0, int(np.argmax(e > e.max() - below)) * n - n)


def highpass(x, hz):
    sos = butter(2, hz / (RATE / 2), "high", output="sos")
    pad = min(len(x) - 1, RATE // 4)
    return sosfiltfilt(sos, x, axis=0, padlen=pad)


def lowpass(x, hz, order=2):
    return sosfiltfilt(butter(order, hz / (RATE / 2), "low", output="sos"), x, axis=0, padlen=min(len(x) - 1, 4096))


def shelf(x, hz, gain_db, high):
    """a gentle shelf: the filtered band is added back, so nothing rings"""
    band = sosfilt(butter(1, hz / (RATE / 2), "high" if high else "low", output="sos"), x, axis=0)
    return x + band * (10 ** (gain_db / 20) - 1.0)


def fade(x, fin=0.0, fout=0.0):
    x = x.copy()
    a, b = min(int(fin * RATE), len(x)), min(int(fout * RATE), len(x))
    if a > 1:
        x[:a] *= (0.5 - 0.5 * np.cos(np.pi * np.arange(a) / a))[:, None]
    if b > 1:
        x[-b:] *= (0.5 + 0.5 * np.cos(np.pi * np.arange(b) / b))[:, None]
    return x


_KW = (butter(2, 38 / (RATE / 2), "high", output="sos"), butter(1, 1700 / (RATE / 2), "high", output="sos"))


def loudness(x, frm=0.0, sec=0.6):
    """Level in dB of a stretch: halfway between the plain level and one weighted like hearing (BS.1770, roughly)."""
    seg = x[int(frm * RATE):int((frm + sec) * RATE)]
    if len(seg) < 64:
        seg = x
    y = sosfilt(_KW[0], seg, axis=0)
    y = y + 0.585 * sosfilt(_KW[1], y, axis=0)
    k = 10 * math.log10((y * y).mean() + 1e-20)
    p = 10 * math.log10((seg * seg).mean() + 1e-20)
    return 0.5 * (k + p)


def tame(x, ceiling, release=0.05):
    """Holds the first spike of a hard pluck or hit under `ceiling`, looking 1.5 ms ahead; the rest stays as it is."""
    env = np.abs(x).max(axis=1)
    if env.max() <= ceiling:
        return x
    need = np.minimum(1.0, ceiling / (env + 1e-12))
    L = int(0.0015 * RATE) | 1
    pad = np.concatenate([need, np.ones(L)])
    ahead = np.lib.stride_tricks.sliding_window_view(pad, L)[:len(need)].min(axis=1)
    k = 1.0 - np.exp(-1.0 / (release * RATE))
    g = np.empty(len(ahead))
    cur = 1.0
    for i, n in enumerate(ahead):
        cur = n if n < cur else cur + (1.0 - cur) * k
        g[i] = cur
    w = np.hanning(L + 2)[1:-1]
    g = np.convolve(np.concatenate([np.full(L // 2, g[0]), g, np.full(L // 2, g[-1])]), w / w.sum(), "valid")
    y = x * np.minimum(g, ahead)[:, None] if len(g) != len(x) else x * g[:, None]
    m = np.abs(y).max()
    return y * min(1.0, ceiling / m)


# ------------------------------------------------------------------ pitch

def rough_f0(m, lo=24.0, hi=4800.0):
    n = len(m)
    m = m - m.mean()
    N = 1 << int(np.ceil(np.log2(2 * n)))
    w = np.hanning(n)
    ac = np.fft.irfft(np.abs(np.fft.rfft(m * w, N)) ** 2)[:n]
    wc = np.fft.irfft(np.abs(np.fft.rfft(w, N)) ** 2)[:n]
    ac = ac / (wc + 1e-9 * wc[0])
    ac = ac / (ac[0] + 1e-20)
    a, b = max(2, int(RATE / hi)), min(int(RATE / lo), int(n * 0.6))
    s = ac[a:b]
    pk = [i for i in range(1, len(s) - 1) if s[i] > s[i - 1] and s[i] >= s[i + 1]]
    if not pk:
        return 0.0
    best = max(s[i] for i in pk)
    for i in pk:
        if s[i] > 0.9 * best:
            return RATE / (a + i)
    return 0.0


def _pitch_at(x, midi, frm, sec, spread=1.2):
    """The average pitch (midi, float) of a recording whose note is known. Many short stretches are compared with
    themselves a whole number of periods later (normalised cross-correlation); their pitches are averaged by weight, so
    vibrato and the differences between the players of a section cancel out."""
    m = mono(x)
    f = 440.0 * 2 ** ((midi - 69) / 12)
    T = RATE / f
    # compare about 16 ms apart, but at most 8 periods: then a recording may be off by most of a semitone and is still understood
    k = min(8, max(1, int(round(0.016 * RATE / T))))
    if f < 90:
        k = max(k, 2)
    win = int(max(0.030 * RATE, 3 * T))
    r = 2 ** (spread / 12)
    lo, hi = int(k * T / r), int(k * T * r) + 2
    # a lag that is k periods of this note must not be k+-1 periods of a neighbour: narrow the search
    lo, hi = max(lo, int(k * T - 0.45 * T)), min(hi, int(k * T + 0.45 * T) + 2)
    a, b = int(frm * RATE), min(int((frm + sec) * RATE), len(m)) - win - hi - 2
    if b <= a:
        a, b = 0, len(m) - win - hi - 2
        if b <= a:
            return float(midi), 0.0
    vals = []
    for s in range(a, b, max(256, int(0.012 * RATE))):
        u = m[s:s + win]
        eu = float((u * u).sum())
        if eu < 1e-12:
            continue
        reg = m[s + lo - 1:s + hi + 1 + win]
        N = 1 << int(np.ceil(np.log2(len(reg) + win)))
        cc = np.fft.irfft(np.fft.rfft(reg, N) * np.conj(np.fft.rfft(u, N)))[:hi - lo + 2]
        c2 = np.concatenate([[0.0], np.cumsum(reg * reg)])
        en = c2[win:win + hi - lo + 2] - c2[:hi - lo + 2]
        n = cc / np.sqrt(en * eu + 1e-20)
        i = 1 + int(np.argmax(n[1:-1]))
        if n[i] < 0.6:
            continue
        d = 0.5 * (n[i - 1] - n[i + 1]) / (n[i - 1] - 2 * n[i] + n[i + 1] - 1e-20)
        lag = lo - 1 + i + float(np.clip(d, -1, 1))
        vals.append((69 + 12 * math.log2(RATE * k / lag / 440.0), n[i] ** 4 * math.sqrt(eu), n[i]))
    if len(vals) < 3:
        return float(midi), 0.0
    v = np.array(vals)
    mid = np.median(v[:, 0])
    keep = np.abs(v[:, 0] - mid) < 0.9
    if v[keep, 1].sum() <= 0:
        return float(midi), 0.0
    return float((v[keep, 0] * v[keep, 1]).sum() / v[keep, 1].sum()), float(np.average(v[keep, 2], weights=v[keep, 1]))


def pitch_sure(x, midi, frm=0.08, sec=1.2):
    """(pitch, how sure 0..1). Also looks a semitone to either side: a few recordings carry the wrong name."""
    best = _pitch_at(x, midi, frm, sec)
    for d in (-1, 1):
        o = _pitch_at(x, midi + d, frm, sec)
        if o[1] > best[1] + 0.03 and o[1] > 0.9:
            best = o
    return best


def pitch_near(x, midi, frm=0.08, sec=1.2):
    return pitch_sure(x, midi, frm, sec)[0]


def line_near(x, hz, frm=0.1, sec=2.0, cents=120.0):
    """the strongest line close to `hz`: (Hz, level) - for bells and bars, whose tones are not whole multiples"""
    m = mono(x)[int(frm * RATE):int((frm + sec) * RATE)]
    N = 1 << int(np.ceil(np.log2(len(m) * 8)))
    s = np.abs(np.fft.rfft(m * np.blackman(len(m)), N))
    r = 2 ** (cents / 1200)
    a, b = int(hz / r * N / RATE), int(hz * r * N / RATE) + 2
    i = a + int(np.argmax(s[a:b]))
    y0, y1, y2 = np.log(s[i - 1] + 1e-20), np.log(s[i] + 1e-20), np.log(s[i + 1] + 1e-20)
    return (i + 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 + 1e-20)) * RATE / N, float(s[i])


def settle(x, midi, how_much=0.85):
    """A player who starts a note flat or sharp and then finds it: the slow part of that way is taken out, so that chords
    are in tune from their first moment. Vibrato is faster than what is looked at here and stays."""
    step, win = 0.06, 0.36
    t, p = [], []
    for a in np.arange(0.05, len(x) / RATE - win - 0.06, step):
        v, sure = pitch_sure(x, midi, a, win)
        if sure > 0.8 and abs(v - midi) < 1.7:
            t.append(a + win / 2)
            p.append(v)
    if len(p) < 6:
        return x
    p = np.array(p)
    d = p - np.median(p[len(p) // 4:])
    d = np.convolve(np.pad(np.clip(d, -0.6, 0.6), 2, mode="edge"), np.ones(5) / 5, mode="valid")
    if np.abs(d).max() < 0.03:
        return x
    semis = -how_much * np.interp(np.arange(len(x)) / RATE, t, d)
    pos = np.concatenate([[0.0], np.cumsum(2 ** (semis / 12))[:-1]])
    return _at(x, pos[pos < len(x) - 1], 0.96)


def retune(x, semitones):
    """Resamples: the recording sounds `semitones` higher (and shorter) or lower."""
    if abs(semitones) < 1e-4:
        return x
    r = 2 ** (semitones / 12)
    return _at(x, np.arange(int(len(x) / r)) * r, min(1.0, 1.0 / r) * 0.96)


def _at(x, pos, cut):
    """the sound at any positions between its samples: band-limited, a windowed sinc of 32 points"""
    n = len(pos)
    i0 = np.floor(pos).astype(np.int64)
    fr = pos - i0
    half = 16
    out = np.zeros((n, x.shape[1]))
    px = np.pad(x, ((half, half + 1), (0, 0)))
    for k in range(-half + 1, half + 1):
        t = k - fr
        w = cut * np.sinc(cut * t) * (0.5 + 0.5 * np.cos(np.pi * np.clip(t / half, -1, 1)))
        out += px[i0 + k + half] * w[:, None]
    return out


# ------------------------------------------------------------------ loops for held notes

def _bands(seg):
    S = np.abs(np.fft.rfft(mono(seg) * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / RATE)
    e = [0, 250, 500, 1000, 2000, 4000, 8000, 16000]
    return np.array([10 * np.log10(S[(f >= a) & (f < b)].sum() + 1e-12) for a, b in zip(e[:-1], e[1:])])


def find_loop(x, t0, t1, shortest, longest, xf):
    """A stretch ls..le (samples) that can go round: what comes before le sounds like what comes before ls.
    Returns (ls, le, how alike the two are, 0..1)."""
    D = 4
    m = resample_poly(mono(x), 1, D)
    r = RATE / D
    w = int(xf * r)
    best = []
    for ls in np.arange(t0 + xf, t1 - shortest, 0.02):
        a = int(ls * r)
        tpl = m[a - w:a]
        lo, hi = int((ls + shortest) * r), int(min(t1, ls + longest) * r)
        if hi - lo < 8 or a - w < 0:
            continue
        reg = m[lo - w:hi]
        N = 1 << int(np.ceil(np.log2(len(reg) + w)))
        cc = np.fft.irfft(np.fft.rfft(reg, N) * np.conj(np.fft.rfft(tpl, N)))[:hi - lo]
        c2 = np.concatenate([[0.0], np.cumsum(reg * reg)])
        en = c2[w:w + hi - lo] - c2[:hi - lo]
        ncc = cc / np.sqrt(en * (tpl * tpl).sum() + 1e-20)
        j = int(np.argmax(ncc))
        best.append((float(ncc[j]), a * D, (lo + j) * D))
    if not best:
        return None
    best.sort(reverse=True)
    W = int(xf * RATE)
    picked = None
    for c, ls, le in best[:40]:
        # to the sample
        ref = mono(x)[ls - W:ls]
        top = (-2.0, 0)
        for d in range(-6, 7):
            s = mono(x)[le + d - W:le + d]
            if len(s) < W:
                continue
            v = float((s * ref).sum() / math.sqrt((s * s).sum() * (ref * ref).sum() + 1e-20))
            top = max(top, (v, le + d))
        c, le = top
        if le <= 0:
            continue
        d = np.abs(_bands(x[ls - W:ls]) - _bands(x[le - W:le]))[:6].mean()
        score = c - 0.035 * d + 0.015 * min((le - ls) / RATE, 4.0)
        if picked is None or score > picked[0]:
            picked = (score, ls, le, c)
    return picked[1], picked[2], max(0.0, min(1.0, picked[3]))


def flatten(x, ls, le, xf):
    """Takes out what the player gained or lost between the two ends of the loop, so going round does not pump."""
    W = int(xf * RATE)
    d = 10 * math.log10(((x[le - W:le] ** 2).mean() + 1e-20) / ((x[ls - W:ls] ** 2).mean() + 1e-20))
    x = x.copy()
    n = le - ls
    x[ls:le] *= (10 ** (-d / 20 * np.arange(n) / n))[:, None]
    if len(x) > le:
        x[le:] *= 10 ** (-d / 20)
    return x, d


def bake_loop(x, ls, le, xf, rho):
    """The crossfade the player of the packs does when it loads one (engine/src/studio.cpp does exactly this)."""
    x = x.copy()
    W = min(int(xf), ls, le - ls)
    th = (np.arange(W) + 0.5) / W * (np.pi / 2)
    nrm = 1.0 / np.sqrt(1.0 + rho * np.sin(2 * th))
    x[le - W:le] = x[le - W:le] * (np.cos(th) * nrm)[:, None] + x[ls - W:ls] * (np.sin(th) * nrm)[:, None]
    return x


def unroll(x, ls, le, seconds):
    n = int(seconds * RATE)
    out = [x[:le]]
    have = le
    while have < n:
        out.append(x[ls:le]); have += le - ls
    return np.concatenate(out)[:n]


# ------------------------------------------------------------------ packs

def vorbis(x, quality):
    """Ogg Vorbis through ffmpeg. x: samples x channels, -1 .. 1"""
    with tempfile.TemporaryDirectory() as d:
        w, o = os.path.join(d, "a.wav"), os.path.join(d, "a.ogg")
        sf.write(w, np.clip(x, -1, 1), RATE, subtype="PCM_24")
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", w, "-map_metadata", "-1", "-fflags", "+bitexact",
                        "-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", str(quality), "-serial_offset", "1", o], check=True)
        return open(o, "rb").read()


GAP = 2048          # silence between recordings in a stream, so none smears into the next


class Pack:
    """One instrument or one drum hit: its recordings one after the other in a few Vorbis streams, and a table of zones."""

    def __init__(self, kind, channels, quality, stream_seconds=36.0):
        self.kind, self.ch, self.q, self.most = kind, channels, quality, stream_seconds
        self.streams = [[]]
        self.fill = 0
        self.zones = []

    def add(self, x, lo, hi, layer, take, root_cents, gain, loop=None):
        if x.shape[1] != self.ch:
            x = to_mono(x) if self.ch == 1 else np.repeat(x, 2, axis=1)
        if self.fill > self.most * RATE:
            self.streams.append([]); self.fill = 0
        s = self.streams[-1]
        s.append(np.zeros((GAP, self.ch))); self.fill += GAP
        start = self.fill
        s.append(x); self.fill += len(x)
        ls, le, xf, rho = loop if loop else (0, 0, 0, 0.0)
        self.zones.append(dict(lo=lo, hi=hi, layer=layer, take=take, stream=len(self.streams) - 1, rho=int(round(rho * 255)),
                               root=int(round(root_cents)), gain=gain, start=start, length=len(x), ls=int(ls), le=int(le), xf=int(xf)))

    def seconds(self):
        return sum(z["length"] for z in self.zones) / RATE

    def bytes(self):
        body = []
        for s in self.streams:
            body.append(vorbis(np.concatenate(s + [np.zeros((GAP, self.ch))]), self.q))
        out = struct.pack("<4sHHHHHH", b"LDSB", 1, self.kind, len(self.zones), len(body), self.ch, 0)
        for z in self.zones:
            out += struct.pack("<BBBBBBHifIIIII", z["lo"], z["hi"], z["layer"], z["take"], z["stream"], z["rho"], 0, z["root"], z["gain"],
                               z["start"], z["length"], z["ls"], z["le"], z["xf"])
        for b in body:
            out += struct.pack("<I", len(b)) + b
        return out
