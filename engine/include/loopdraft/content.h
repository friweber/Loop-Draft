// Loop Draft engine - presets and grooves as plain JSON text.
// The format is described for authors in docs/CONTENT_FORMAT.md. Three kinds of file:
//   "instrument"  the sound of one synth track
//   "drumkit"     kit, hardness, pad settings, synthesized pads
//   "groove"      patterns for one scene, optionally with tempo, key, a drum kit and instruments
// Everything here works on plain project data. The session wraps it in an undo step.
#pragma once
#include <string>
#include <vector>

#include "loopdraft/types.h"

namespace ld {

struct ContentInfo {
  std::string kind, name, style;
  std::vector<std::string> warnings;   // things that were ignored: unknown keys and the like
};

struct ContentTarget {
  int scene = 0;            // groove: the scene whose patterns are replaced
  int synth = 0;            // instrument: the synth track that gets the sound (0..3)
  bool tempoAndKey = true;  // groove: also take bpm, swing, root and scale (these belong to the whole project)
};

// Reads the text and changes `p`. Returns false and sets `error` (with the place in the file) if anything is
// wrong; `p` is then left as it was. Values outside their range are errors, not silently clamped.
bool applyContent(const std::string& json, Project& p, const ContentTarget& target, std::string& error, ContentInfo* info = nullptr);

// What a sound is called: the preset it came from, the real instrument, or the built-in sound it was. "" for one that
// was made by hand. A preset that was changed since keeps its name.
const char* soundName(const SynthParams& sp);
const char* kitName(const Project& p);              // the kit file, or the drum engine
void setName(char (&dst)[kNameLen], const std::string& name);

// The scale degree a synth track would play nearest to a MIDI note, in the project's key.
int midiToDegree(const Project& p, int synth, int midi);

// A Standard MIDI File as a pattern, for apps that have no MIDI library of their own (the phones).
// part 0: every note becomes a drum hit (General MIDI drum notes, or the pads' own notes); if the file has a drum
// channel (10), only that channel. part 1..: the notes go to that synth, moved to the nearest notes of the project's
// scale; if the file has notes on that synth's own channel, only those. out.bars says how long the pattern is.
bool midiToScene(const uint8_t* data, size_t size, const Project& p, int part, Scene& out);

// A recording of one instrument playing one note at a time (a bass guitar, a voice, a synth line) as a note pattern.
// The recording is read at the project's tempo, and its first note is taken as the first beat of bar 1. Every
// sixteenth is listened to: is something sounding, at which pitch, was the string struck again. Notes are moved
// to the nearest notes of the project's scale; a loud note becomes an accent, a new pitch without a new attack
// (a hammer-on, a slide) a slide. Returns the number of notes; bars: how long the pattern is; lowest/highest: the
// MIDI notes that were heard (before the scale), for the message.
struct HeardNotes { int notes = 0, bars = 1, lowest = 0, highest = 0, slides = 0, accents = 0; bool cut = false; };
HeardNotes audioToNotes(const float* mono, size_t frames, double rate, const Project& p, int synth, SynthPattern& out);

// Only reads the header (kind, name, style) and checks the whole file against an empty project.
bool checkContent(const std::string& json, std::string& error, ContentInfo* info = nullptr);

// The other direction: what is in the project, as a file of this format.
std::string instrumentToJson(const Project& p, int synth, const std::string& name, const std::string& style = "");
std::string drumkitToJson(const Project& p, const std::string& name, const std::string& style = "");
// withSounds: the groove also carries the drum kit and the instruments of its tracks, so it sounds the same anywhere.
std::string grooveToJson(const Project& p, int scene, const std::string& name, const std::string& style = "", bool withSounds = true);

}  // namespace ld
