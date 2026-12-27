// Part of Editor.cpp (inside its unnamed namespace): what sounds are called on the screen, how the library's sounds are
// sorted into families, and the small control that shows a name between two arrows.

// "BS - Acid 303 Squelch" is "Acid 303 Squelch" on the screen: the two letters in front only sort the files.
juce::String plainName(const juce::String& n) {
  const bool tagged = n.length() > 5 && n.substring(2, 5) == " - " && n.substring(0, 2).containsOnly("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
  return tagged ? n.substring(5) : n;
}
// "jazz / swing" is "Jazz / swing".
juce::String capital(const juce::String& s) { return s.substring(0, 1).toUpperCase() + s.substring(1); }

// What a pad is called: after the real drum on it, as a slice in the break machine, or as the kit names it.
juce::String padName(const ld::Session& s, int pad) {
  const ld::Project& pr = s.project();
  pad = juce::jlimit(0, ld::kNumPads - 1, pad);
  if (pr.drumEngine == ld::DrumEngine::JungleSlicer) return "Slice " + juce::String(pad + 1);
  if (const ld::StudioInfo* i = ld::studioInfo(pr.pads[pad].sound, true)) return i->pad;
  return kPadNames[pad];
}
juce::String soundTitle(const ld::Session& s, int synth) {
  const ld::SynthParams& sp = s.project().synths[juce::jlimit(0, ld::kNumSynths - 1, synth)];
  const juce::String n = juce::String::fromUTF8(ld::soundName(sp));
  return n.isNotEmpty() ? plainName(n) : juce::String("Own sound (") + kEngines[juce::jlimit(0, ld::kNumSynthModes - 1, int(sp.mode))] + ")";
}
juce::String kitTitle(const ld::Session& s) { return plainName(juce::String::fromUTF8(ld::kitName(s.project()))); }

// The families of the synth sounds: the button, the style of its real instruments in the library, and of its computed ones.
struct Family { const char* label; const char* group; const char* real; const char* style; };
const Family kFamilies[] = {
  {"Bass", "bass", "real basses", "bass"}, {"Keys", "keys", "real keys", "keys & chords"}, {"Guitar", "guitar", "real guitars", "guitar & amps"},
  {"Strings", "strings", "real strings", ""}, {"Brass", "brass", "real brass", ""}, {"Winds", "winds", "real winds", ""}, {"Mallets", "mallets", "real mallets", ""},
  {"Lead", "", "", "lead & acid"}, {"Pads", "", "", "pads & vector"}, {"Pluck", "", "", "pluck & arp"},
};
constexpr int kNumFamilies = int(sizeof(kFamilies) / sizeof(kFamilies[0])), kNumRealFamilies = 7;

// The sounds of one family: the recorded ones (real) in the order of the instruments, each followed by its other
// versions ("Electric Piano", "Electric Piano - Bark"), or the computed ones by name.
std::vector<int> familySounds(const std::vector<LibraryEntry>& lib, int family, bool real) {
  const Family& f = kFamilies[juce::jlimit(0, kNumFamilies - 1, family)];
  std::vector<int> out;
  for (size_t i = 0; i < lib.size(); ++i) {
    const LibraryEntry& e = lib[i];
    if (e.kind != "instrument" || e.real != real) continue;
    const juce::String style = e.style == "acid" ? juce::String("lead & acid") : (e.style == "pluck" ? juce::String("pluck & arp") : e.style);
    if (style == (real ? f.real : f.style)) out.push_back(int(i));
  }
  const auto place = [&lib](int i) {
    const juce::String base = lib[size_t(i)].name.upToFirstOccurrenceOf(" - ", false, false);
    int n = 0;
    for (const ld::StudioInfo& s : ld::studioInstruments()) { if (base == s.name) return n; ++n; }
    return 999;
  };
  std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
    if (real) {
      const int pa = place(a), pb = place(b);
      if (pa != pb) return pa < pb;
      const bool plainA = !lib[size_t(a)].name.contains(" - "), plainB = !lib[size_t(b)].name.contains(" - ");
      if (plainA != plainB) return plainA;
    }
    return plainName(lib[size_t(a)].name).compareIgnoreCase(plainName(lib[size_t(b)].name)) < 0;
  });
  return out;
}
// The drum kits: played by a drummer, or computed.
std::vector<int> kitSounds(const std::vector<LibraryEntry>& lib, bool real) {
  std::vector<int> out;
  for (size_t i = 0; i < lib.size(); ++i) if (lib[i].kind == "drumkit" && lib[i].real == real) out.push_back(int(i));
  std::sort(out.begin(), out.end(), [&lib](int a, int b) { return plainName(lib[size_t(a)].name).compareIgnoreCase(plainName(lib[size_t(b)].name)) < 0; });
  return out;
}

// A name between two arrows. The name opens the whole list; the arrows go to its neighbours, one click each.
class Picker : public juce::Component {
 public:
  juce::TextButton back{"<"}, name, next{">"};
  Picker() { for (auto* b : {&back, &name, &next}) addAndMakeVisible(b); name.getProperties().set("list", true); }
  void setTitle(const juce::String& t) { if (name.getButtonText() != t) name.setButtonText(t); }
  void say(const juce::String& what, const juce::String& arrows) { help(name, what); help(back, arrows); help(next, arrows); }
  void resized() override {
    auto r = getLocalBounds();
    back.setBounds(r.removeFromLeft(24)); r.removeFromLeft(2);
    next.setBounds(r.removeFromRight(24)); r.removeFromRight(2);
    name.setBounds(r);
  }
  void paintOverChildren(juce::Graphics& g) override {              // a small triangle: here is a list
    const auto b = name.getBounds().toFloat();
    juce::Path t;
    t.addTriangle(b.getRight() - 15.0f, b.getCentreY() - 2.5f, b.getRight() - 7.0f, b.getCentreY() - 2.5f, b.getRight() - 11.0f, b.getCentreY() + 2.5f);
    g.setColour(col::muted);
    g.fillPath(t);
  }
};
