// Written by tools/gen_phone_data.py from plugin/src/Techno.h. Do not edit by hand: change the plugin's tables and
// run the script again, so a genre sounds the same on the phone and on the desktop.
package com.loopdraft.app

/** One pedal of a genre's set-up. flags: 1 keeps the lows clean, 2 runs in time. */
class Stomp(val type: Int, val amount: Float, val rate: Float, val mix: Float, val flags: Int)
/** What a genre sounds like here: a kit and four sounds from the library (by name), two pedals per track, and why. */
class GenreSetup(val kit: String, val inst: List<String>, val fx: List<List<Stomp>>, val why: String)
/** One part of a built song: its drum section and, per synth, the role it plays (-1 silent) and which pattern of that role. */
class SongPart(val drums: Int, val role: List<Int>, val which: List<Int>)

val GENRE_SETUPS: List<GenreSetup> = listOf(
    GenreSetup("DR - Warehouse Rumble", listOf("BS - Dusty Lo-Fi Sub", "PL - Berlin Seq Pluck", "KY - Dub Techno Chord", "PD - Sci-Fi Neuro Morph"),
        listOf(
            listOf(Stomp(22, 0.5f, 0.4f, 1.0f, 0), Stomp(20, 0.45f, 0.5f, 0.14f, 0)),
            listOf(Stomp(1, 0.45f, 0.35f, 0.4f, 1), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(29, 0.5f, 0.45f, 0.35f, 2), Stomp(20, 0.5f, 0.55f, 0.28f, 0)),
            listOf(Stomp(4, 0.4f, 0.2f, 0.4f, 0), Stomp(20, 0.55f, 0.6f, 0.38f, 0)),
            listOf(Stomp(27, 0.5f, 0.4f, 0.4f, 0), Stomp(20, 0.6f, 0.7f, 0.5f, 0)),
        ),
        "A rumbling kick, a dull sub, bleeps in a dub delay, everything in a big dark room."),
    GenreSetup("DR - 909 Acid Warehouse", listOf("BS - Acid 303 Squelch", "LD - Acid Square Bite", "KY - Rave Organ Stab", "PD - Warm Tape Bed"),
        listOf(
            listOf(Stomp(22, 0.55f, 0.4f, 1.0f, 0), Stomp(23, 0.35f, 0.5f, 0.18f, 0)),
            listOf(Stomp(7, 0.55f, 0.5f, 0.5f, 1), Stomp(18, 0.4f, 0.45f, 0.2f, 2)),
            listOf(Stomp(4, 0.5f, 0.3f, 0.45f, 0), Stomp(19, 0.45f, 0.45f, 0.3f, 2)),
            listOf(Stomp(20, 0.5f, 0.5f, 0.35f, 0), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(3, 0.5f, 0.3f, 0.5f, 0), Stomp(20, 0.6f, 0.65f, 0.5f, 0)),
        ),
        "A 909, a squelching 303 through distortion with its lows left alone, rave stabs."),
    GenreSetup("DR - Gabber Assault", listOf("BS - FM Neuro Growl", "LD - Unison Hoover Stack", "KY - Rave Organ Stab", "PD - Industrial Clang FX"),
        listOf(
            listOf(Stomp(7, 0.55f, 0.45f, 0.5f, 1), Stomp(25, 0.5f, 0.4f, 0.3f, 0)),
            listOf(Stomp(8, 0.55f, 0.5f, 0.55f, 1), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(17, 0.4f, 0.3f, 0.3f, 0), Stomp(20, 0.5f, 0.5f, 0.3f, 0)),
            listOf(Stomp(23, 0.5f, 0.5f, 0.4f, 0), Stomp(25, 0.5f, 0.45f, 0.3f, 0)),
            listOf(Stomp(30, 0.4f, 0.2f, 0.4f, 0), Stomp(20, 0.6f, 0.7f, 0.5f, 0)),
        ),
        "A distorted kick with a gated room, a growling bass in fuzz, metal and noise."),
    GenreSetup("DR - Synth Dub Echo", listOf("BS - Drawbar Sub Organ", "PL - Berlin Seq Pluck", "KY - Dub Techno Chord", "PD - FM Submarine Sonar"),
        listOf(
            listOf(Stomp(28, 0.45f, 0.4f, 0.4f, 1), Stomp(29, 0.45f, 0.45f, 0.18f, 2)),
            listOf(Stomp(6, 0.5f, 0.4f, 1.0f, 0), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(29, 0.55f, 0.45f, 0.5f, 2), Stomp(20, 0.6f, 0.7f, 0.45f, 0)),
            listOf(Stomp(29, 0.6f, 0.45f, 0.55f, 2), Stomp(32, 0.45f, 0.5f, 0.3f, 0)),
            listOf(Stomp(28, 0.5f, 0.35f, 0.5f, 0), Stomp(20, 0.65f, 0.8f, 0.6f, 0)),
        ),
        "Soft drums on tape, a pure sub, chords that disappear into a dub delay and a long reverb."),
    GenreSetup("DR - 808 Miami Electro", listOf("BS - DX7 Lately Bass", "PL - Crystalline FM Harp", "KY - Juno Poly Brass", "PD - Solina Horizon"),
        listOf(
            listOf(Stomp(22, 0.5f, 0.4f, 1.0f, 0), Stomp(2, 0.3f, 0.5f, 0.2f, 0)),
            listOf(Stomp(1, 0.4f, 0.5f, 0.3f, 1), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(3, 0.5f, 0.35f, 0.45f, 0), Stomp(18, 0.45f, 0.45f, 0.3f, 2)),
            listOf(Stomp(4, 0.45f, 0.25f, 0.4f, 0), Stomp(20, 0.5f, 0.5f, 0.3f, 0)),
            listOf(Stomp(3, 0.55f, 0.3f, 0.5f, 0), Stomp(20, 0.6f, 0.7f, 0.5f, 0)),
        ),
        "An 808, an FM bass, glassy bells, strings from a string machine."),
    GenreSetup("DR - Synth Minimal Micro", listOf("BS - FM Donk Bounce", "PL - IDM Micro Glitch", "KY - Phase Square Clav", "PD - Choir Glass Vector"),
        listOf(
            listOf(Stomp(22, 0.4f, 0.4f, 1.0f, 0), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(6, 0.5f, 0.4f, 1.0f, 0), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(15, 0.5f, 0.4f, 0.4f, 0), Stomp(18, 0.4f, 0.45f, 0.25f, 2)),
            listOf(Stomp(10, 0.5f, 0.5f, 0.5f, 2), Stomp(20, 0.4f, 0.4f, 0.22f, 0)),
            listOf(Stomp(27, 0.45f, 0.4f, 0.35f, 0), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
        ),
        "Small dry drums, a bouncing bass, clicks and short chords with a lot of air between them."),
    GenreSetup("DR - Deep House 909", listOf("BS - Phase Resonant Digital", "LD - Unison Supersaw Anthem", "KY - Juno Poly Brass", "PD - Unison String Ensemble"),
        listOf(
            listOf(Stomp(22, 0.5f, 0.4f, 1.0f, 0), Stomp(20, 0.45f, 0.5f, 0.14f, 0)),
            listOf(Stomp(1, 0.4f, 0.5f, 0.3f, 1), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(18, 0.5f, 0.45f, 0.35f, 2), Stomp(32, 0.5f, 0.5f, 0.35f, 0)),
            listOf(Stomp(3, 0.5f, 0.3f, 0.5f, 0), Stomp(20, 0.6f, 0.65f, 0.45f, 0)),
            listOf(Stomp(32, 0.5f, 0.5f, 0.5f, 0), Stomp(20, 0.65f, 0.8f, 0.5f, 0)),
        ),
        "A round 909, a supersaw lead in delay and shimmer, wide strings for the big moment."),
    GenreSetup("DR - EBM Body Machine", listOf("BS - Buchla Wavefold", "LD - Dark Electro Cut", "KY - FM Clavinet Funk", "PD - Warm Tape Bed"),
        listOf(
            listOf(Stomp(7, 0.4f, 0.45f, 0.35f, 1), Stomp(25, 0.5f, 0.4f, 0.35f, 0)),
            listOf(Stomp(7, 0.5f, 0.5f, 0.5f, 1), Stomp(3, 0.45f, 0.3f, 0.3f, 0)),
            listOf(Stomp(12, 0.5f, 0.3f, 0.4f, 0), Stomp(18, 0.4f, 0.45f, 0.25f, 2)),
            listOf(Stomp(2, 0.35f, 0.5f, 0.3f, 0), Stomp(20, 0.5f, 0.5f, 0.3f, 0)),
            listOf(Stomp(4, 0.45f, 0.2f, 0.4f, 0), Stomp(20, 0.6f, 0.65f, 0.45f, 0)),
        ),
        "Hard drums in a gated room, a driving sequenced bass with chorus, cold leads."),
    GenreSetup("Warehouse Hard", listOf("Rubber Acid", "LD - VHS Wobble Brass", "KY - Drawbar House Organ", "PD - Solina Horizon"),
        listOf(
            listOf(Stomp(22, 0.55f, 0.4f, 1.0f, 0), Stomp(1, 0.45f, 0.5f, 0.35f, 1)),
            listOf(Stomp(1, 0.45f, 0.45f, 0.4f, 1), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(15, 0.5f, 0.45f, 0.5f, 0), Stomp(18, 0.4f, 0.45f, 0.25f, 2)),
            listOf(Stomp(13, 0.5f, 0.5f, 0.5f, 0), Stomp(20, 0.45f, 0.45f, 0.3f, 0)),
            listOf(Stomp(4, 0.45f, 0.2f, 0.45f, 0), Stomp(20, 0.55f, 0.6f, 0.4f, 0)),
        ),
        "Driven drums with toms and percussion up front, a rubber bass, an organ through a rotary speaker."),
    GenreSetup("DR - Neuro Scalpel", listOf("BS - FM Neuro Growl", "LD - Vector Laser Lead", "PL - Vector Cyber Arp", "PD - Shimmer Fifth Pad"),
        listOf(
            listOf(Stomp(22, 0.55f, 0.4f, 1.0f, 0), Stomp(23, 0.3f, 0.5f, 0.15f, 0)),
            listOf(Stomp(6, 0.55f, 0.4f, 1.0f, 0), Stomp(0, 0.0f, 0.0f, 0.0f, 0)),
            listOf(Stomp(12, 0.5f, 0.3f, 0.45f, 0), Stomp(29, 0.5f, 0.45f, 0.4f, 2)),
            listOf(Stomp(31, 0.45f, 0.5f, 0.4f, 0), Stomp(20, 0.5f, 0.5f, 0.3f, 0)),
            listOf(Stomp(30, 0.35f, 0.2f, 0.3f, 0), Stomp(27, 0.5f, 0.4f, 0.45f, 0)),
        ),
        "A tight kick, a rolling bass kept clean and compressed, lasers and arps in flanger and dub delay."),
)

/** Grooves A to F of a built song: intro, main groove, break, peak, build, outro. */
val SONG_PARTS: List<SongPart> = listOf(
    SongPart(0, listOf(-1, 2, -1, 4), listOf(0, 0, 0, 0)),
    SongPart(1, listOf(0, 2, -1, -1), listOf(0, 0, 0, 0)),
    SongPart(3, listOf(-1, 1, 3, 4), listOf(0, 0, 0, 0)),
    SongPart(2, listOf(0, 1, 3, 4), listOf(1, 0, 0, 0)),
    SongPart(4, listOf(0, 2, 3, -1), listOf(0, 0, 0, 0)),
    SongPart(5, listOf(0, -1, -1, 4), listOf(0, 0, 0, 0)),
)

/** The order the six grooves play in. */
val SONG_CHAIN: IntArray = intArrayOf(0, 1, 1, 4, 2, 3, 3, 1, 4, 3, 3, 5)
