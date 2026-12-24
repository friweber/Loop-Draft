#!/usr/bin/env python3
"""Writes the phone app's tables from the ones the desktop plugins use, so every app shows the same pedals (names,
colours, control labels) and sets up the same sounds and songs for a techno genre.

    plugin/src/PedalSpecs.inc  ->  android/.../PedalData.kt
    plugin/src/Techno.h        ->  android/.../GenreData.kt

    python3 tools/gen_phone_data.py
"""
import ast, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "plugin", "src", "PedalSpecs.inc")
APP = os.path.join(ROOT, "android", "app", "src", "main", "java", "com", "loopdraft", "app")
KOTLIN = os.path.join(APP, "PedalData.kt")
TECHNO = os.path.join(ROOT, "plugin", "src", "Techno.h")
GENRES = os.path.join(APP, "GenreData.kt")


def block(text, start):
    """The text between the brace that follows `start` and its partner."""
    i = text.index("{", text.index(start))
    depth, j, in_str = 0, i, False
    while True:
        c = text[j]
        if in_str:
            if c == "\\": j += 1
            elif c == '"': in_str = False
        elif c == '"': in_str = True
        elif c == "{": depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0: return text[i:j + 1]
        j += 1


def to_python(c):
    """A C++ initializer list as a Python literal."""
    out, in_str, i = [], False, 0
    while i < len(c):
        ch = c[i]
        if in_str:
            out.append(ch)
            if ch == "\\": out.append(c[i + 1]); i += 1
            elif ch == '"': in_str = False
        elif ch == '"': in_str = True; out.append(ch)
        elif c.startswith("//", i): i = c.index("\n", i); continue
        elif ch == "{": out.append("[")
        elif ch == "}": out.append("]")
        else: out.append(ch)
        i += 1
    s = "".join(out)
    s = re.sub(r"\btrue\b", "True", s); s = re.sub(r"\bfalse\b", "False", s)
    s = re.sub(r"(\d(?:\.\d+)?)f\b", r"\1", s)
    return ast.literal_eval(s)


def knob_name(type_, knobs, voice, i):
    """The same rules as knobName() in PedalSpecs.inc."""
    classic = voice == 0 and type_ <= 6
    if classic:
        if i == 2: return "Level"
        if i == 3: return ""
        if i == 1 and type_ in (1, 6): return ""
    if i == 3:
        if type_ == 8 and voice in (1, 3): return ""
        if type_ == 18 and voice == 1: return "Wobble"
        if type_ == 20 and voice == 0: return "Dwell"
        if type_ == 24 and voice == 1: return "Amount"
    if i == 2 and type_ == 32 and voice == 2: return "Hold"
    if i == 2 and type_ == 13 and voice == 1: return ""
    return knobs[i]


def load():
    text = open(SRC, encoding="utf-8").read()
    # the rules above are a copy: stop if the original changed, so the copy gets a look
    rules = text[text.index("const char* knobName("):text.index("const int kFxEra")]
    import hashlib
    digest = hashlib.sha1(re.sub(r"\s+", " ", rules).encode()).hexdigest()[:12]
    pedals = to_python(block(text, "const PedalSpec kPedals[]"))
    era = to_python(block(text, "const int kFxEra["))
    year = to_python(block(text, "const char* const kFxYear["))
    fams = to_python(block(text, "const PedalFamily kPedalFamilies[]"))
    return pedals, era, year, fams, digest


# knob_name() above is a copy of knobName() in PedalSpecs.inc. This is that function's fingerprint when the copy was
# made; if the original changes, the script stops until the copy has been brought up to date (then: --digest).
KNOB_RULES = "d44bba967e04"


def q(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("$", "\\$") + '"'


def kotlin(pedals, era, year, fams):
    L = ["// Written by tools/gen_phone_data.py from plugin/src/PedalSpecs.inc. Do not edit by hand: change the plugin's",
         "// catalogue and run the script again, so the phone and the desktop show the same pedals.",
         "package com.loopdraft.app", "", "import androidx.compose.ui.graphics.Color", "",
         "/** One pedal as the screen shows it. knobs[character][0..3]: what each control is called; \"\" = not there. */",
         "class PedalInfo(",
         "    val type: Int, val code: String, val name: String, val top: Color, val bottom: Color, val lightInk: Boolean, val cap: Color,",
         "    val voices: List<String>, val about: List<String>, val knobs: List<List<String>>, val digital: Boolean, val year: String",
         ")", "", "val PEDALS: List<PedalInfo> = listOf("]
    for p in pedals:
        type_, code, name, top, bottom, light, cap, knobs, voices, about = p
        knobs = (list(knobs) + ["", "", "", ""])[:4]
        voices = [v for v in voices if v]
        about = (list(about) + [""] * 4)[:len(voices)]
        per_voice = [[knob_name(type_, knobs, v, i) for i in range(4)] for v in range(len(voices))]
        L.append("    PedalInfo(%d, %s, %s, Color(0x%08XL), Color(0x%08XL), %s, Color(0x%08XL)," % (
            type_, q(code), q(name), top, bottom, "true" if light else "false", cap))
        L.append("        listOf(%s)," % ", ".join(q(v) for v in voices))
        L.append("        listOf(%s)," % ", ".join(q(a) for a in about))
        L.append("        listOf(%s), %s, %s)," % (
            ", ".join("listOf(%s)" % ", ".join(q(k) for k in row) for row in per_voice),
            "true" if era[type_] else "false", q(year[type_])))
    L += [")", "", "/** How the pedal menu is ordered: families, each with its pedals (by type number). */",
          "val PEDAL_FAMILIES: List<Pair<String, List<Int>>> = listOf("]
    for name, types in fams:
        L.append("    %s to listOf(%s)," % (q(name), ", ".join(str(t) for t in types if t)))
    L += [")", "", "private val PEDAL_BY_TYPE: Map<Int, PedalInfo> = PEDALS.associateBy { it.type }",
          "fun pedalInfo(type: Int): PedalInfo? = PEDAL_BY_TYPE[type]", ""]
    return "\n".join(L)


def fl(x):
    return repr(float(x)) + "f"


def genres_kotlin():
    text = open(TECHNO, encoding="utf-8").read()
    setups = to_python(block(text, "inline const Setup kSetups["))
    parts = to_python(block(text, "inline const Part kParts["))
    chain = to_python(block(text, "inline const int kSongChain["))
    L = ["// Written by tools/gen_phone_data.py from plugin/src/Techno.h. Do not edit by hand: change the plugin's tables and",
         "// run the script again, so a genre sounds the same on the phone and on the desktop.",
         "package com.loopdraft.app", "",
         "/** One pedal of a genre's set-up. flags: 1 keeps the lows clean, 2 runs in time. */",
         "class Stomp(val type: Int, val amount: Float, val rate: Float, val mix: Float, val flags: Int)",
         "/** What a genre sounds like here: a kit and four sounds from the library (by name), two pedals per track, and why. */",
         "class GenreSetup(val kit: String, val inst: List<String>, val fx: List<List<Stomp>>, val why: String)",
         "/** One part of a built song: its drum section and, per synth, the role it plays (-1 silent) and which pattern of that role. */",
         "class SongPart(val drums: Int, val role: List<Int>, val which: List<Int>)", "",
         "val GENRE_SETUPS: List<GenreSetup> = listOf("]
    for kit, inst, fx, why in setups:
        L.append("    GenreSetup(%s, listOf(%s)," % (q(kit), ", ".join(q(i) for i in inst)))
        L.append("        listOf(")
        for track in fx:
            L.append("            listOf(%s)," % ", ".join("Stomp(%d, %s, %s, %s, %d)" % (s[0], fl(s[1]), fl(s[2]), fl(s[3]), s[4]) for s in track))
        L.append("        ),")
        L.append("        %s)," % q(why))
    L += [")", "", "/** Grooves A to F of a built song: intro, main groove, break, peak, build, outro. */",
          "val SONG_PARTS: List<SongPart> = listOf("]
    for drums, role, which in parts:
        L.append("    SongPart(%d, listOf(%s), listOf(%s))," % (drums, ", ".join(map(str, role)), ", ".join(map(str, which))))
    L += [")", "", "/** The order the six grooves play in. */",
          "val SONG_CHAIN: IntArray = intArrayOf(%s)" % ", ".join(map(str, chain)), ""]
    return "\n".join(L), len(setups)


if __name__ == "__main__":
    pedals, era, year, fams, digest = load()
    if "--digest" in sys.argv:
        print(digest); sys.exit(0)
    if digest != KNOB_RULES:
        sys.exit("knobName() in PedalSpecs.inc has changed: update knob_name() and KNOB_RULES in this script first.")
    open(KOTLIN, "w", encoding="utf-8").write(kotlin(pedals, era, year, fams))
    print("%d pedals, %d families -> %s" % (len(pedals), len(fams), os.path.relpath(KOTLIN, ROOT)))
    code, n = genres_kotlin()
    open(GENRES, "w", encoding="utf-8").write(code)
    print("%d genre set-ups -> %s" % (n, os.path.relpath(GENRES, ROOT)))
