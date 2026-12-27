// What ships inside the plugin besides its code: the library (presets, drum kits, grooves), one example per style, and
// the recordings of the real instruments and drums (docs/STUDIO_FORMAT.md). It is read once and shared by all
// instances of the plugin in a host.
#pragma once
#include <string>
#include <vector>

#include <juce_core/juce_core.h>

#include "loopdraft/types.h"

struct LibraryEntry {
  juce::String kind, name, style;            // kind: groove, instrument, drumkit
  const char* data = nullptr;
  int size = 0;
  bool real = false;                         // played by recordings
  // of a groove only
  juce::String set, part;                    // "Open Field 108: The Riff" is "Open Field 108" and "The Riff"
  int bars = 1, rank = 99;                   // rank: its place in the example of its style, the main part first
  float bpm = 120.0f;
  bool has[ld::kNumTracks] = {};             // the tracks it has something for
  std::string text() const { return std::string(data, size_t(size)); }
};

struct StyleEntry {
  juce::String name, about, key, example;    // example: what its tune is called
  float bpm = 120.0f;
  std::vector<int> grooves;                  // places in the library, the main part first
  juce::String chain;                        // the order they make a song in: "ABDB"
  int genre = -1;                            // a genre of the techno database instead
  bool band = false;                         // most of its sounds are real instruments
};

class SharedContent {
 public:
  SharedContent();
  ~SharedContent();

  std::vector<LibraryEntry> library;         // by name
  std::vector<StyleEntry> styles;            // by name
  int find(const char* kind, const juce::String& name) const;      // -1: there is no such entry
};
