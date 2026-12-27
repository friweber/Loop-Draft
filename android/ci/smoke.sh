#!/usr/bin/env bash
# Runs on an emulator in CI: installs the APK, starts it in self-test mode, and checks that it stays alive,
# that the audio thread is running the sequencer, and that sound is coming out. Saves screenshots and the log.
set -uo pipefail
APK="$1"; OUT="$2"
mkdir -p "$OUT"
fail=0
ACT=com.loopdraft.app/.MainActivity

adb install -r "$APK" || exit 1
adb logcat -c
# The emulator's own launcher sometimes hangs, and its "isn't responding" dialog then covers every picture.
# If that dialog is up, press its "Wait" button (found by its text, so nothing is tapped blindly).
dismiss_anr() {
  adb shell dumpsys window windows 2>/dev/null | grep -q "Application Not Responding" || return 0
  adb shell uiautomator dump /sdcard/ui.xml >/dev/null 2>&1 || return 0
  local b
  b=$(adb shell cat /sdcard/ui.xml 2>/dev/null | tr '>' '\n' | grep 'text="Wait"' | grep -oE 'bounds="\[[0-9]+,[0-9]+\]\[[0-9]+,[0-9]+\]"' | head -1)
  [ -n "$b" ] || return 0
  set -- $(echo "$b" | grep -oE '[0-9]+')
  adb shell input tap $(( ($1 + $3) / 2 )) $(( ($2 + $4) / 2 ))
  sleep 1
}
shot() {
  sleep 2
  dismiss_anr
  adb exec-out screencap -p > "$OUT/$1.png"
}

# The emulator's own launcher sometimes hangs and puts a dialog over everything. Keep such dialogs off the screenshots.
adb shell settings put global hide_error_dialogs 1 || true
adb shell am start -W -n "$ACT" --ez selftest true
sleep 12
shot 1_drums_playing
adb shell pidof com.loopdraft.app || { echo "FAIL: app is not running"; fail=1; }

# The six screens: NOTES, SOUND and PEDALS are about the track picked in the track bar (0 drums, 1.. the synths).
go() { adb shell am start -W -S -n "$ACT" "$@"; }
go --ei tab 0 --ei track 1;                 shot 2_notes_synth_pads
go --ei tab 0 --ei track 1 --ez roll true;  shot 3_notes_piano_roll
go --ei tab 1 --ei track 0;                 shot 4_sound_drums
go --ei tab 1 --ei track 1 --ei page 0;     shot 5_sound_synth_tone
go --ei tab 1 --ei track 1 --ei page 1;     shot 6_sound_synth_filter_envelope
go --ei tab 1 --ei track 1 --ei page 2;     shot 7_sound_synth_movement
go --ei tab 2 --ei track 1;                 shot 8_pedals
go --ei tab 3;                              shot 9_mix
go --ei tab 4;                              shot 10_song
go --ei tab 5 --ei track 1 --ei page 0;     shot 11_browse_styles
go --ei tab 5 --ei track 1 --ei page 1;     shot 11c_browse_library
go --ei tab 0 --ei track 0 --ez jungle true; shot 12_jungle
# landscape, with four synth tracks and a pedal chain
adb shell cmd window user-rotation lock 1
sleep 2
land() { adb shell cmd window user-rotation lock 1; sleep 1; go "$@"; adb shell cmd window user-rotation lock 1; sleep 2; }
land --ei tab 0 --ei track 0;               shot 13_land_notes
land --ei tab 1 --ez four true;             shot 14_land_sound
land --ei tab 2 --ez four true;             shot 15_land_pedals
land --ei tab 4 --ez four true;             shot 16_land_song
land --ei tab 3 --ez four true;             shot 16b_land_mix
land --ei tab 5 --ez four true;             shot 16c_land_browse
adb shell cmd window user-rotation lock 0
sleep 2
go --ei tab 2 --ez four true;               shot 17_pedals_four_tracks
# the bounced loop must survive leaving the slicer and restarting the app
go --ei tab 1 --ei track 0 --es kit bounce; sleep 9
go --ei tab 1 --ei track 0;                 shot 18_bounced_after_restart
go --ei tab 1 --ei track 0 --es kit 909;    sleep 9
go --ei tab 1 --ei track 0 --ei page 1 --es kit slicer; shot 19_back_in_slicer
# named projects, the Vector synth and the Song screen
go --ei tab 1 --es kit project;             shot 20_vector_synth
go --ei tab 4;                              shot 21_song_projects
# the library: a built-in groove, then an own instrument saved and loaded again
go --ei tab 5 --es kit lib; sleep 3;        shot 22_library
# song automation: lanes added from controls, and the screen while a control is being picked
go --ei tab 4 --es kit autopick;            shot 23_song_automation
go --ei tab 2 --es kit autopick --ez picking true; shot 24_pick_a_control
# the drum synth; after a restart the synthesized pad must still be there
go --ei tab 1 --ei track 0 --es kit dsyn;   shot 25_drum_synth; sleep 7
go --ei tab 1 --ei track 0 --es kit dsyncheck; sleep 2
# setup dialog, a large and a compact size, other looks, rail on the right
go --ei tab 0 --ei track 0 --ez setup true; shot 26_setup
go --ei tab 0 --ei track 0 --ei uisize 2;   shot 27_large
go --ei tab 2 --ei track 1 --ei uisize 0 --ei rig 2; shot 28_compact_cream
go --ei tab 1 --ei track 1 --ei rig 3;      shot 29_cyber_knobs
adb shell cmd window user-rotation lock 1; sleep 3
go --ei tab 0 --ei track 0 --ez lefthand true; adb shell cmd window user-rotation lock 1; sleep 2; shot 30_land_rail_right
adb shell cmd window user-rotation lock 0; sleep 1
# ---- what is new in 0.16 ----
# the other six synths, each with its own panel
n=31
for m in 1:fm 2:string 3:vector 4:unison 5:drawbar 6:phase; do
  go --ei tab 1 --ei track 2 --es kit mode --ei mode "${m%%:*}"; shot "${n}_synth_${m##*:}"; n=$((n + 1))
done
# a board of six pedals with characters, then each of them on the table, and the shelf of all pedals
go --ei tab 2 --es kit pedals --ei slot 0;  shot 37_pedal_amp
go --ei tab 2 --ei track 1 --ei slot 1;     shot 38_pedal_cab
go --ei tab 2 --ei track 1 --ei slot 2;     shot 39_pedal_phaser_vibe
go --ei tab 2 --ei track 1 --ei slot 3;     shot 40_pedal_delay_in_time
go --ei tab 2 --ei track 1 --ei slot 4;     shot 41_pedal_reverb_cloud
go --ei tab 2 --ei track 1 --ei slot 5;     shot 42_pedal_pitch
go --ei tab 2 --ei track 1 --ei slot 5 --ez picker true; shot 43_pedal_shelf
# three LFOs: two connected, then the screen while the third is choosing its control
go --ei tab 3 --ei page 1 --es kit lfo;      shot 44_lfos
go --ei tab 3 --es kit lfo --ez picking true; shot 45_lfo_choosing
# groove H, sixteen bars long
go --ei tab 0 --ei track 0 --es kit long;   shot 46_groove_h_16_bars
go --ei tab 4 --ei groove 7;                shot 47_song_groove_h
# the techno database: a pattern listened to and put on a track, a whole song built from a genre, a starter song
go --ei tab 0 --ei track 1 --ei genre 3 --ez grooves true --es gstyle dub_techno --es kit put; sleep 3; shot 48_pattern_put
go --ei tab 5 --ei track 0 --ei genre 1 --ei page 0 --es kit genre; sleep 5; shot 49_genre_song_built
go --ei tab 4;                              shot 50_genre_song
go --ei tab 0 --ei track 1 --ei groove 3 --ez roll true; shot 51_genre_bass_notes
go --ei tab 2 --ei track 1 --ei slot 0;     shot 52_genre_bass_pedals
go --ei tab 1 --ei track 3;                 shot 53_genre_chords_sound
go --ei tab 5 --ei track 2 --ei page 0 --es kit starter; sleep 5; shot 54_starter_song
# 0.17: patterns for every track (listened to and put with their own sound), notes of any length, the library's
# sounds on the SOUND screens, one example per style
go --ei tab 0 --ei track 0 --es gstyle trap --es kit grooves; sleep 5; shot 55_grooves_drums_trap
go --ei tab 0 --ei track 0;                 shot 56_grooves_drums_put
go --ei tab 0 --ei track 1 --ei groove 1 --es gstyle reggae --es kit grooves; sleep 5; shot 57_grooves_bass_reggae
go --ei tab 0 --ei track 3 --ez grooves true --es gstyle disco --ez allparts true; shot 58_grooves_other_parts
go --ei tab 0 --ei track 0 --ez grooves true --ez gopen true; shot 59_grooves_pick_a_style
go --ei tab 0 --es kit longnote;            shot 60_long_notes
go --ei tab 1 --es kit shelf; sleep 4;      shot 61_sound_shelf_guitars
go --ei tab 1 --ei track 0 --ez shelf true; shot 62_sound_shelf_kits
go --ei tab 1 --ei track 1 --ez shelf true; shot 63_sound_shelf_basses
go --ei tab 5 --ei page 0 --es stylename Afro_House --es kit style; sleep 6; shot 64_style_afro_house
go --ei tab 4;                              shot 65_style_song
go --ei tab 0 --ei track 0;                 shot 66_style_drums
go --ei tab 0 --ei track 3 --ez roll true;  shot 67_style_chords
go --ei tab 5 --ei page 0 --es kit allstyles; sleep 20
# 0.18: real instruments on the SOUND screen, a real drum on a pad, real kits, styles played by a band
go --ei tab 1 --ei track 2 --es kit real;   shot 70_studio_keys; sleep 40
go --ei tab 1 --ei track 2 --es realfamily guitar; shot 71_studio_guitars
go --ei tab 1 --ei track 2 --ei page 1;     shot 72_studio_filter_envelope
go --ei tab 1 --ei track 2 --ei page 2;     shot 73_studio_movement
go --ei tab 1 --ei track 0 --ei pad 1;      shot 74_real_kit
go --ei tab 1 --ei track 0 --ei pad 7 --ez hits true; shot 75_real_drum_for_a_pad
go --ei tab 1 --ei track 0 --ez shelf true; shot 76_real_kits
go --ei tab 1 --ei track 3 --ez shelf true --es family STRINGS; shot 77_shelf_real_strings
go --ei tab 5 --ei page 0 --ei stylefilter 1; shot 78_styles_with_a_band
go --ei tab 5 --ei page 0 --ei stylefilter 1 --es stylename Jazz_Swing --es kit style; sleep 7; shot 79_style_jazz_swing
go --ei tab 2 --ei track 1;                 shot 80_jazz_bass_pedals
go --ei tab 0 --ei track 3 --ez roll true;  shot 81_jazz_piano_notes
go --ei tab 0 --ei track 0;                 shot 84_jazz_drum_lanes
land --ei tab 1 --ei track 3;               shot 82_land_studio
land --ei tab 1 --ei track 0;               shot 83_land_real_kit
adb shell cmd window user-rotation lock 0; sleep 1
land --ei tab 0 --ei track 2 --ez grooves true --es gstyle trap; shot 68_land_grooves
land --ei tab 0 --ei track 1 --ez roll true; shot 69_land_piano_roll
adb shell cmd window user-rotation lock 0; sleep 1
# 0.19: LOOP. The test tells which bars were heard; then the pictures: a bar that goes round, on the drums and in the piano roll
go --ei tab 0 --ei track 0 --es kit loop; sleep 21; shot 85_loop_drums
go --ei tab 0 --ei track 1 --ez roll true --ez loop true; shot 86_loop_roll
land --ei tab 0 --ei track 0 --ez loop true; shot 87_land_loop
adb shell cmd window user-rotation lock 0; sleep 1
adb shell pidof com.loopdraft.app || { echo "FAIL: app died while switching screens"; fail=1; }

adb logcat -d > "$OUT/logcat.txt"
grep -E "LoopDraft" "$OUT/logcat.txt" | sed 's/^.*LoopDraft *: //' > "$OUT/selftest.txt"
cat "$OUT/selftest.txt"
# a crash of this app (other apps of the emulator image are not this test's business)
if grep -A3 "FATAL EXCEPTION" "$OUT/logcat.txt" | grep "Process: com.loopdraft.app"; then echo "FAIL: crash in log"; fail=1; fi
if grep -E "UnsatisfiedLinkError|Fatal signal.*loopdraft" "$OUT/logcat.txt"; then echo "FAIL: crash in log"; fail=1; fi
grep -q "selftest playing=true" "$OUT/selftest.txt" || { echo "FAIL: transport never started (audio thread not running?)"; fail=1; }
steps=$(grep -o "selftest playing=true step=[0-9]*" "$OUT/selftest.txt" | sort -u | wc -l)
[ "$steps" -ge 3 ] || { echo "FAIL: the step counter is not advancing ($steps distinct steps)"; fail=1; }
grep -E "selftest .*sound=true" "$OUT/selftest.txt" >/dev/null || { echo "FAIL: no sound reached the output"; fail=1; }
grep -q "selftest export midi=true wav=true share=true" "$OUT/selftest.txt" || { echo "FAIL: export of MIDI/WAV or the share link did not work"; fail=1; }
grep -q "boot audio=true" "$OUT/selftest.txt" || { echo "FAIL: audio output did not open"; fail=1; }
[ "$(grep -c "boot audio=true bpm=131" "$OUT/selftest.txt")" -ge 4 ] || { echo "FAIL: the saved project was not restored after restarting the app"; fail=1; }
grep -q "starting with the Warehouse 303 preset" "$OUT/logcat.txt" || { echo "FAIL: a fresh install did not open with the preset"; fail=1; }
grep -q "kit bounce ok=true" "$OUT/selftest.txt" || { echo "FAIL: bouncing the loop into the slicer did not work"; fail=1; }
grep -q "kit engine=4 ownBreak=true" "$OUT/selftest.txt" || { echo "FAIL: the bounced loop was gone after restarting the app"; fail=1; }
grep -q "kit back in slicer ownBreak=true" "$OUT/selftest.txt" || { echo "FAIL: the bounced loop was gone after leaving the slicer and restarting"; fail=1; }
grep -q "project reopened mode=3 list=1" "$OUT/selftest.txt" || { echo "FAIL: saving and reopening a named project did not work"; fail=1; }
grep -q "dsyn after restart engine=5 pad0=true" "$OUT/selftest.txt" || { echo "FAIL: the synthesized drum pad was gone after a restart"; fail=1; }
grep -Eq 'lib items=3[0-9][0-9] bad=0 groove=\[Loaded "' "$OUT/selftest.txt" || { echo "FAIL: the built-in library did not load"; fail=1; }
grep -q 'own=\[Loaded "CI bass"' "$OUT/selftest.txt" || { echo "FAIL: saving and loading an own instrument did not work"; fail=1; }
grep -q "autopick bass=23,81 drums=62" "$OUT/selftest.txt" || { echo "FAIL: adding automation from a control did not work"; fail=1; }
grep -q "techno genres=10 patterns=120 songs=3" "$OUT/selftest.txt" || { echo "FAIL: the techno database did not load"; fail=1; }
grep -q "mode synth=1 now=6" "$OUT/selftest.txt" || { echo "FAIL: switching the synth engine did not work"; fail=1; }
grep -q "pedals types=33,34,4,18,20,37 voices=2,1,3,0,3,1 flags=1,2 p4=0.8 mix=0.7 sync18=true sync33=false n33=4" "$OUT/selftest.txt" || { echo "FAIL: the full pedals (type, character, flags, four controls, mix) did not come back as set"; fail=1; }
grep -q "lfo a=23,1 b=82,1 c=-1 can=true,false name=\[Bass: Phaser Speed\]" "$OUT/selftest.txt" || { echo "FAIL: connecting the LFOs did not work"; fail=1; }
grep -q "long bars=16 fill=" "$OUT/selftest.txt" || { echo "FAIL: groove H with sixteen bars did not work"; fail=1; }
grep -Eq "put heard=true previewing=true after=false bars=[24] fill=[1-9]" "$OUT/selftest.txt" || { echo "FAIL: listening to a pattern and putting it on a track did not work"; fail=1; }
# a built song: intro = drums, arp and pad only; every groove has drums or notes; one undo step; nothing missing in the library
grep -Eq "genre 1 built bpm=138 chain=12 bars=[0-9,]+ fill=[1-9][0-9]*/0/[1-9][0-9]*/0/[1-9][0-9]*,[1-9][0-9]*/[1-9]" "$OUT/selftest.txt" || { echo "FAIL: building a song from a genre did not put the patterns where they belong"; fail=1; }
grep -Eq "genre 1 built .* undo=true redo=138 msg=Acid Techno" "$OUT/selftest.txt" || { echo "FAIL: a built song is not one undo step"; fail=1; }
if grep -q "genre 1 built .*Not found in the library" "$OUT/selftest.txt"; then echo "FAIL: a genre asks for a kit or sound the library does not have"; fail=1; fi
grep -Eq "starter bpm=136 chain=12 fill=[1-9][0-9]*,[1-9][0-9]*,[1-9][0-9]*,[1-9][0-9]*" "$OUT/selftest.txt" || { echo "FAIL: loading a starter song did not work"; fail=1; }
# 0.17
grep -Eq "grooves style=trap track=0 styles=[23][0-9] rows=4 all=4 first=\[808 Main\] heard=true untouched=true bars=2 fill=[1-9][0-9]* kit=0 mode=[0-6] pad0=true after=false undo=true" "$OUT/selftest.txt" || { echo "FAIL: listening to a drum groove with its kit and putting it did not work"; fail=1; }
grep -Eq "grooves style=reggae track=1 styles=[23][0-9] rows=4 all=13 first=\[One Drop\] heard=true untouched=true bars=2 fill=[1-9][0-9]* kit=[0-9] mode=7 pad0=(true|false) after=false undo=true" "$OUT/selftest.txt" || { echo "FAIL: listening to a bass line with its sound and putting it did not work"; fail=1; }
grep -q "longnote count=4 lens=0:6,2:1,4:8,8:2 in=true,false,true" "$OUT/selftest.txt" || { echo "FAIL: notes of several lengths did not come back as written"; fail=1; }
grep -Eq "shelf mode=2 pedals=6,33,34,20,0,0 kit=0 pad0=true kits=39 sounds=1[0-9][0-9]" "$OUT/selftest.txt" || { echo "FAIL: loading an instrument and a kit from the SOUND screen did not work"; fail=1; }
grep -Eq "style Afro House entries=37 examples=27 sound\[bpm=122 kit=1 notesKept=true undo=true\] tune\[bpm=122 chain=16 bars=2,2,2,2 fill=[1-9][0-9]*/[1-9][0-9]*/0/[1-9][0-9]*/[1-9][0-9]*,[1-9].* synths=4 undo=true\]" "$OUT/selftest.txt" || { echo "FAIL: a style's example (sound only, then sound and tune) did not come out right"; fail=1; }
grep -Eq "real first=\[[A-Z][A-Za-z ]+\] off=true now=\[Grand Piano\] pads=8 bell=54 loaded=true sound=true kick=true" "$OUT/selftest.txt" || { echo "FAIL: a real instrument or real drums did not load or did not sound"; fail=1; }
grep -q "studio all=76 bad=0" "$OUT/selftest.txt" || { echo "FAIL: not every recording could be loaded"; fail=1; }
grep -Eq "style Jazz Swing entries=37 .*sound\[bpm=80 kit=2 notesKept=true undo=true\] tune\[bpm=80 chain=8 " "$OUT/selftest.txt" || { echo "FAIL: a style played by a band did not come out right"; fail=1; }
grep -q "allstyles entries=37 bad=0" "$OUT/selftest.txt" || { echo "FAIL: not every style on the STYLES page builds its tune"; fail=1; }
grep -Eq "loop held=2 moved=0 open=0,1 free=0?123.* groove=5 song=false/true on=false" "$OUT/selftest.txt" || { echo "FAIL: LOOP did not hold the bar that is open, or the song did not come back"; fail=1; }
[ "$fail" = 0 ] && echo "SMOKE TEST PASSED"
exit "$fail"
