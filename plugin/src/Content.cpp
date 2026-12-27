#include "Content.h"

#include <algorithm>
#include <memory>
#include <set>

#include "BinaryData.h"
#include "StudioContent.h"
#if ! JUCE_MAC
#include "StudioData.h"
#endif
#include "Techno.h"
#include "loopdraft/content.h"
#include "loopdraft/studio.h"

namespace {

// The recordings: inside the plugin's own file, so there is nothing else to install. On macOS they lie beside it in the
// bundle, because the file there holds the program twice, once for each kind of processor.
bool readPack(const std::string& name, std::vector<uint8_t>& bytes) {
#if JUCE_MAC
  static const juce::File folder = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getSiblingFile("Resources").getChildFile("studio");
  juce::MemoryBlock all;
  if (!folder.getChildFile(juce::String(name)).loadFileAsData(all) || all.isEmpty()) return false;
  const auto* first = static_cast<const uint8_t*>(all.getData());
  bytes.assign(first, first + all.getSize());
  return true;
#else
  for (int i = 0; i < StudioData::namedResourceListSize; ++i) {
    if (name != StudioData::originalFilenames[i]) continue;
    int size = 0;
    const char* data = StudioData::getNamedResource(StudioData::namedResourceList[i], size);
    if (!data || size <= 0) return false;
    const auto* first = reinterpret_cast<const uint8_t*>(data);
    bytes.assign(first, first + size);
    return true;
  }
  return false;
#endif
}

// A techno genre's name, short enough for a list of all styles: "Industrial / Hard Techno" is "Industrial Techno" there.
juce::String shortGenre(const juce::String& name) {
  const juce::String first = name.upToFirstOccurrenceOf(" / ", false, false).upToFirstOccurrenceOf(" & ", false, false);
  return first.contains("Techno") || first == "EBM" ? first : first + " Techno";
}

}  // namespace

SharedContent::SharedContent() {
  ld::setStudioReader(readPack);

  // The library. A groove that is in content/studio as well is taken from there: the same groove, played by a band.
  auto work = std::make_unique<ld::Project>();
  std::set<std::string> seen;
  const auto add = [&](const char* data, int size, bool studio) {
    if (!data || size <= 0) return;
    *work = ld::Project();
    work->activeSynths = ld::kNumSynths;
    std::string err;
    ld::ContentInfo info;
    if (!ld::applyContent(std::string(data, size_t(size)), *work, ld::ContentTarget(), err, &info) || !seen.insert(info.kind + ":" + info.name).second) return;
    LibraryEntry e;
    e.kind = juce::String(info.kind);
    e.name = juce::String::fromUTF8(info.name.c_str());
    e.style = juce::String::fromUTF8(info.style.c_str());
    e.data = data; e.size = size; e.real = studio;
    if (e.kind == "groove") {
      const ld::Scene& sc = work->scenes[0];
      e.set = e.name.contains(": ") ? e.name.upToFirstOccurrenceOf(": ", false, false) : juce::String();
      e.part = e.set.isEmpty() ? e.name : e.name.fromFirstOccurrenceOf(": ", false, false);
      e.bars = int(sc.bars); e.bpm = work->bpm;
      for (const auto& row : sc.drums.steps) for (int st = 0; st < sc.bars * ld::kStepsPerBar && !e.has[0]; ++st) e.has[0] = row[st] != 0;
      for (int y = 0; y < ld::kNumSynths; ++y) e.has[y + 1] = sc.synth[y].count > 0;
    }
    library.push_back(e);
  };
  juce::String stylesText;
  for (int i = 0; i < StudioContent::namedResourceListSize; ++i) {
    int size = 0;
    const char* data = StudioContent::getNamedResource(StudioContent::namedResourceList[i], size);
    if (juce::String(StudioContent::originalFilenames[i]) == "styles.json") stylesText = juce::String::fromUTF8(data, size); else add(data, size, true);
  }
  for (int i = 0; i < LibraryData::namedResourceListSize; ++i) {
    int size = 0;
    const char* data = LibraryData::getNamedResource(LibraryData::namedResourceList[i], size);
    add(data, size, false);
  }
  std::sort(library.begin(), library.end(), [](const LibraryEntry& a, const LibraryEntry& b) { return a.name.compareIgnoreCase(b.name) < 0; });

  // The styles: the examples made of library grooves, and the genres of the techno database.
  const juce::var v = juce::JSON::parse(stylesText);
  if (const auto* list = v["styles"].getArray())
    for (const auto& s : *list) {
      StyleEntry e;
      e.name = s["name"].toString(); e.about = s["about"].toString(); e.key = s["key"].toString(); e.example = s["example"].toString();
      e.chain = s["chain"].toString(); e.bpm = float(double(s["bpm"]));
      if (const auto* gs = s["grooves"].getArray())
        for (const auto& g : *gs) {
          const int at = find("groove", g.toString());
          if (at < 0) continue;
          library[size_t(at)].rank = int(e.grooves.size());
          e.grooves.push_back(at);
        }
      if (e.grooves.empty()) continue;
      e.band = library[size_t(e.grooves[0])].real;
      styles.push_back(e);
    }
  const techno::Pack& pk = techno::pack();
  static const char* const scales[4] = {"minor", "major", "dorian", "pentatonic"};
  static const char* const notes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  for (int g = 0; g < int(pk.genres.size()) && g < 10; ++g) {
    const techno::Genre& gn = pk.genres[size_t(g)];
    StyleEntry e;
    e.name = shortGenre(gn.name); e.about = gn.vibe; e.bpm = gn.bpm; e.genre = g;
    e.key = juce::String(notes[((gn.root % 12) + 12) % 12]) + " " + scales[juce::jlimit(0, 3, gn.scale)];
    styles.push_back(e);
  }
  std::sort(styles.begin(), styles.end(), [](const StyleEntry& a, const StyleEntry& b) { return a.name.compareIgnoreCase(b.name) < 0; });
}

SharedContent::~SharedContent() {
  ld::studioRest();                          // the last instance goes: no thread of ours is left behind, and no memory
  ld::studioForget();
}

int SharedContent::find(const char* kind, const juce::String& name) const {
  for (size_t i = 0; i < library.size(); ++i) if (library[i].name == name && library[i].kind == kind) return int(i);
  return -1;
}
