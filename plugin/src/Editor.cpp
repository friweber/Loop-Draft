// The Loop Master editor: scenes, drum grid, piano roll, sound and mix controls, and the library.
// Everything that touches the session holds the processor's lock.
#include "Editor.h"
#include "Techno.h"
#include <loopdraft/studio.h>
#include <loopdraft/voices.h>

namespace {

#include "Look.inc"

const char* const kPadNames[8] = {"Kick", "Snare", "Clap", "CH", "OH", "Rim", "Tom", "Perc"};
#if LOOP_LIVE
const char* const kTrackNames[5] = {"Drums", "TD-3", "Lead", "Syn 3", "MiniFreak"};
#else
const char* const kTrackNames[5] = {"Drums", "Bass", "Lead", "Syn 3", "Syn 4"};
#endif
const char* const kSceneNames[8] = {"A", "B", "C", "D", "E", "F", "G", "H"};
const char* const kKits[10] = {"808 Classic", "909 Punch", "Lo-Fi Acoustic", "FM Industrial", "Jungle Break", "Hardcore Gabber",
                               "Warehouse Rumble", "Neuro Techstep", "EBM Electro", "Glitch Breakcore"};
const char* const kInstruments[8] = {"Custom", "Analog Bass", "Acid 303", "Reese DnB", "FM Bell", "FM E-Piano", "Super Pad", "Pluck Lead"};
// Which synth a track plays, as the number of its front panel.
int synthFaceOf(const ld::Session& s, int synth) {
  return juce::jlimit(0, ld::kNumSynthModes - 1, int(s.project().synths[juce::jlimit(0, ld::kNumSynths - 1, synth)].mode));
}
const char* const kEngines[ld::kNumSynthModes] = {"Analog", "FM Two", "String", "Vector", "Unison", "Drawbar", "Phase", "Studio (real)"};
// How long a new note is, in sixteenths.
struct NoteLen { const char* label; int steps; };
const NoteLen kNoteLens[5] = {{"1/16", 1}, {"1/8", 2}, {"1/4", 4}, {"1/2", 8}, {"1 BAR", 16}};
const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

#include "PedalSpecs.inc"

// ---- knob movements inside a groove: what can move, what it is called, and its range ----
struct AutoParam { int pid; const char* name; float lo, hi; };
const AutoParam kAutoParams[] = {
  {ld::P_FX_LEVEL, "Level", 0.0f, 1.0f}, {ld::P_FX_DRIVE, "Drive", 0.0f, 1.0f}, {ld::P_FX_EQ_LOW, "Low EQ", -12.0f, 12.0f},
  {ld::P_FX_EQ_HIGH, "High EQ", -12.0f, 12.0f}, {ld::P_FX_DELAY, "Delay send", 0.0f, 0.8f}, {ld::P_FX_REVERB, "Reverb send", 0.0f, 0.8f},
  {ld::P_SYN_CUTOFF, "Cutoff", 60.0f, 12000.0f}, {ld::P_SYN_RES, "Resonance", 0.5f, 15.0f}, {ld::P_SYN_DETUNE, "Detune", -50.0f, 50.0f},
  {ld::P_SYN_ATTACK, "Attack", 0.001f, 1.0f}, {ld::P_SYN_DECAY, "Decay", 0.02f, 3.0f}, {ld::P_SYN_SUSTAIN, "Sustain", 0.0f, 1.0f},
  {ld::P_SYN_RELEASE, "Release", 0.01f, 3.0f}, {ld::P_SYN_LEVEL, "Synth level", 0.0f, 1.0f}, {ld::P_SYN_LFO_RATE, "LFO rate", 0.05f, 20.0f},
  {ld::P_SYN_LFO_DEPTH, "LFO depth", 0.0f, 1.0f}, {ld::P_SYN_FM_RATIO, "FM ratio", 0.5f, 8.0f}, {ld::P_SYN_FM_INDEX, "FM index", 0.0f, 8.0f},
  {ld::P_SYN_FM_DECAY, "FM decay", 0.01f, 3.0f}, {ld::P_SYN_FM_FB, "FM feedback", 0.0f, 1.0f}, {ld::P_SYN_WARMTH, "Warmth", 0.0f, 1.0f},
  {ld::P_SYN_MOTION, "Motion", 0.0f, 1.0f}, {ld::P_SYN_FOLD, "Fold", 0.0f, 1.0f}, {ld::P_SYN_VEC_X, "Vector X", 0.0f, 1.0f},
  {ld::P_SYN_VEC_Y, "Vector Y", 0.0f, 1.0f}, {ld::P_SYN_PLUCK_BRIGHT, "Pluck bright", 0.0f, 1.0f},
};
// False for controls that cannot move inside a groove (tempo, pad settings, switches).
bool autoRange(int pid, float& lo, float& hi) {
  int slot, knob;
  if (ld::fxSlotParam(pid, slot, knob)) { lo = 0.0f; hi = 1.0f; return true; }
  for (const auto& a : kAutoParams) if (a.pid == pid) { lo = a.lo; hi = a.hi; return true; }
  return false;
}
// 0 .. 1 across the control's range; the cutoff runs in octaves.
float autoToUnit(int pid, float v) {
  float lo = 0.0f, hi = 1.0f;
  autoRange(pid, lo, hi);
  v = juce::jlimit(lo, hi, v);
  return pid == ld::P_SYN_CUTOFF ? std::log(v / lo) / std::log(hi / lo) : (v - lo) / (hi - lo);
}
float autoFromUnit(int pid, float u) {
  float lo = 0.0f, hi = 1.0f;
  autoRange(pid, lo, hi);
  u = juce::jlimit(0.0f, 1.0f, u);
  return pid == ld::P_SYN_CUTOFF ? lo * std::pow(hi / lo, u) : lo + u * (hi - lo);
}

// A MIDI file from the disk as a pattern (see Techno.h for how the notes are read).
bool midiToScene(const juce::File& file, const ld::Project& pr, int part, ld::Scene& out) {
  juce::FileInputStream in(file);
  return in.openedOk() && techno::midiToScene(in, pr, part, out);
}

juce::String noteName(int midi) { return juce::String(kNoteNames[((midi % 12) + 12) % 12]) + juce::String(midi / 12 - 1); }

// A recording of one instrument (a bass guitar, a voice, a synth line) as the notes of a synth track.
// about: what was heard, or why nothing was.
bool wavToScene(const juce::File& file, const ld::Project& pr, int part, ld::Scene& out, juce::String& about) {
  if (part < 1) return false;
  const auto smp = ld::loadWav(file.getFullPathName().toRawUTF8());
  if (!smp || smp->frames() < 2048) { about = "This file could not be read as a WAV recording (16 or 24 bit, or float)."; return false; }
  std::vector<float> mono(smp->l);
  if (smp->r.size() == mono.size()) for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (mono[i] + smp->r[i]);
  out = ld::Scene();
  const ld::HeardNotes h = ld::audioToNotes(mono.data(), mono.size(), smp->rate, pr, part - 1, out.synth[part - 1]);
  if (h.notes == 0) { about = "No notes were found: the recording is too quiet, or more than one note sounds at a time."; return false; }
  out.bars = h.bars;
  about = juce::String(h.notes) + " notes over " + juce::String(h.bars) + (h.bars == 1 ? " bar" : " bars") + " heard at " + juce::String(juce::roundToInt(pr.bpm)) + " BPM, from "
          + noteName(h.lowest) + " to " + noteName(h.highest) + ", with " + juce::String(h.accents) + " accents and " + juce::String(h.slides) + " slides; moved to the project's scale."
          + (h.cut ? " The recording is longer than 16 bars: the rest is left out." : "")
          + " The first note counts as beat 1. Another tempo gives other notes: set the tempo you played at first.";
  return true;
}


// One control of the project: a bar with its name and value. Controls the host can automate go through the host's
// parameter, so the host sees the movement; the rest go straight to the session.
class ParamBar : public juce::Component {
 public:
  ParamBar(LoopMasterProcessor& proc, juce::String label, int paramId, int index, float lo, float hi,
           std::function<juce::String(float)> format, float centre = 0.0f)
      : p_(proc), label_(std::move(label)), pid_(paramId), index_(index), format_(std::move(format)) {
    slider_.setSliderStyle(juce::Slider::LinearBar);
    slider_.setRange(double(lo), double(hi), 0.0);
    if (centre > lo && centre < hi) slider_.setSkewFactorFromMidPoint(double(centre));
    slider_.setTextBoxIsEditable(false);
    slider_.textFromValueFunction = [this](double v) { return label_ + "  " + format_(float(v)); };
    slider_.setDoubleClickReturnValue(true, double(ld::Session::defaultParam(paramId, index)));
    slider_.onDragStart = [this] {
      dragging_ = true;
      p_.touch.pid = pid_; p_.touch.index = index_; p_.lastPid = pid_; p_.lastIndex = index_; ++p_.touchSerial; p_.touch.value = float(slider_.getValue());
      if (auto* hp = p_.hostParam(pid_, index_)) hp->beginChangeGesture();
      else { const juce::ScopedLock sl(p_.lock()); p_.session().beginEdit(); }
    };
    slider_.onDragEnd = [this] {
      dragging_ = false;
      p_.touch.pid = -1;
      if (auto* hp = p_.hostParam(pid_, index_)) hp->endChangeGesture();
    };
    slider_.onValueChange = [this] {
      if (setting_) return;
      const float v = float(slider_.getValue());
      if (dragging_) p_.touch.value = v;
      if (auto* hp = p_.hostParam(pid_, index_)) {
        hp->setValueNotifyingHost(hp->convertTo0to1(v));
      } else {
        const juce::ScopedLock sl(p_.lock());
        if (!dragging_) p_.session().beginEdit();           // a double-click reset or a wheel step is one undo step
        p_.session().setParam(pid_, index_, v);
      }
    };
    addAndMakeVisible(slider_);
    slider_.updateText();                               // the name is part of the text from the start
  }
  void setIndex(int index) {
    if (index == index_) return;
    index_ = index;
    slider_.setDoubleClickReturnValue(true, double(ld::Session::defaultParam(pid_, index_)));
    slider_.updateText();
  }
  void setLabel(const juce::String& label) { if (label != label_) { label_ = label; slider_.updateText(); } }
  void setTarget(int paramId, int index) { pid_ = paramId; setIndex(index); }
  // call with the lock held
  void refresh() {
    if (dragging_) return;
    const double v = double(p_.session().getParam(pid_, index_));
    if (std::abs(v - slider_.getValue()) > 1e-6) {
      setting_ = true;
      slider_.setValue(v, juce::dontSendNotification);
      setting_ = false;
    }
  }
  void resized() override { slider_.setBounds(getLocalBounds()); }

 private:
  LoopMasterProcessor& p_;
  juce::Slider slider_;
  juce::String label_;
  int pid_, index_;
  std::function<juce::String(float)> format_;
  bool dragging_ = false, setting_ = false;
};

// One knob of a pedal, with its name underneath. While it is turned the name gives way to the value.
class Knob : public juce::Component {
 public:
  Knob(LoopMasterProcessor& proc, int paramId) : p_(proc), pid_(paramId) {
    slider_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider_.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    slider_.setRange(0.0, 1.0, 0.0);
    slider_.setDoubleClickReturnValue(true, double(ld::Session::defaultParam(paramId, 0)));
    slider_.onDragStart = [this] {
      dragging_ = true;
      p_.touch.pid = pid_; p_.touch.index = index_; p_.lastPid = pid_; p_.lastIndex = index_; ++p_.touchSerial; p_.touch.value = float(slider_.getValue());
      const juce::ScopedLock sl(p_.lock()); p_.session().beginEdit(); repaint();
    };
    slider_.onDragEnd = [this] { dragging_ = false; p_.touch.pid = -1; repaint(); };
    slider_.onValueChange = [this] {
      if (setting_) return;
      const juce::ScopedLock sl(p_.lock());
      if (!dragging_) p_.session().beginEdit(); else p_.touch.value = float(slider_.getValue());
      p_.session().setParam(pid_, index_, float(slider_.getValue()));
      repaint();
    };
    addAndMakeVisible(slider_);
  }
  // The same knob for another control with a range and a way of writing its value.
  void configure(int paramId, int index, const juce::String& label, float lo, float hi, float centre, juce::String (*fmt)(float), juce::Colour cap, juce::Colour ink) {
    fmt_ = fmt;
    if (slider_.getMinimum() != double(lo) || slider_.getMaximum() != double(hi) || centre != centre_) {
      setting_ = true;
      slider_.setRange(double(lo), double(hi), 0.0);
      if (centre > lo && centre < hi) slider_.setSkewFactorFromMidPoint(double(centre)); else slider_.setSkewFactor(1.0);
      setting_ = false;
      centre_ = centre;
    }
    slider_.setDoubleClickReturnValue(true, double(juce::jlimit(lo, hi, ld::Session::defaultParam(paramId, 0))));
    set(paramId, index, label, cap, ink);
  }
  void set(int paramId, int index, const juce::String& label, juce::Colour cap, juce::Colour ink) {
    pid_ = paramId; index_ = index;
    if (label != label_ || ink != ink_ || cap != cap_) {
      label_ = label; ink_ = ink; cap_ = cap;
      slider_.setColour(juce::Slider::rotarySliderFillColourId, cap);
      slider_.setColour(juce::Slider::rotarySliderOutlineColourId, ink);
      repaint();
    }
  }
  // call with the lock held
  void refresh() {
    if (dragging_) return;
    const double v = double(p_.shownParam(pid_, index_));              // follows a recorded movement while it plays
    if (std::abs(v - slider_.getValue()) > 1e-6) { setting_ = true; slider_.setValue(v, juce::dontSendNotification); setting_ = false; }
  }
  // 0: an analog knob (a cap on a skirt). 1: a digital one (a flat dial inside a ring of lights).
  void setEra(int era) {
    if (int(slider_.getProperties().getWithDefault("era", 0)) == era) return;
    slider_.getProperties().set("era", era);
    slider_.repaint();
  }
  void resized() override { slider_.setBounds(getLocalBounds().withTrimmedBottom(16)); }
  void paint(juce::Graphics& g) override {
    g.setColour(ink_);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    const juce::String text = dragging_ ? (fmt_ ? fmt_(float(slider_.getValue())) : juce::String(juce::roundToInt(slider_.getValue() * 100.0))) : label_.toUpperCase();
    g.drawFittedText(text, getLocalBounds().removeFromBottom(16), juce::Justification::centred, 1, 0.75f);
  }

 private:
  juce::String (*fmt_)(float) = nullptr;
  float centre_ = 0.0f;
  LoopMasterProcessor& p_;
  juce::Slider slider_;
  juce::String label_;
  juce::Colour ink_, cap_;
  int pid_, index_ = 0;
  bool dragging_ = false, setting_ = false;
};

juce::String fmtPct(float v) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; }
juce::String fmtInt(float v) { return juce::String(juce::roundToInt(v)); }
juce::String fmtOne(float v) { return juce::String(v, 1); }
juce::String fmtSecs(float v) { return juce::String(v, 2) + " s"; }
juce::String fmtMs(float v) { return juce::String(juce::roundToInt(v * 1000.0f)) + " ms"; }
juce::String fmtSemis(float v) { return (v >= 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + " st"; }
juce::String fmtCents(float v) { return (v >= 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + " c"; }
juce::String fmtDb(float v) { return (v >= 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + " dB"; }
juce::String fmtPan(float v) {
  if (v < -0.02f) return "L" + juce::String(juce::roundToInt(-v * 100.0f));
  if (v > 0.02f) return "R" + juce::String(juce::roundToInt(v * 100.0f));
  return "centre";
}

#include "LiveAndGuide.inc"
#include "Sounds.inc"
#include "SoundPanel.inc"
#include "StylesPage.inc"
#include "LfoStrip.inc"
#if LOOP_LIVE
#include "RigStrip.inc"
#endif

}  // namespace

// ---------------------------------------------------------------------------------------------------------------

struct LoopMasterEditor::Body : public juce::Component, private juce::Timer, private juce::ListBoxModel {
  LoopMasterProcessor& p;
  Look look;

  // what is being edited
  int tab = 0, pad = 0, synth = 0, bar = 0, rollBase = 0, libKind = 0, noteLen = 1;
  bool accent = false, slide = false, loopBar = true, recKnobs = false, browse = true;
  juce::String message;

  // header
  juce::TextButton openBtn{"OPEN"}, saveBtn{"SAVE"}, undoBtn{"UNDO"}, redoBtn{"REDO"}, playBtn{"PLAY"}, syncBtn{"FOLLOW HOST"}, songBtn{"SONG"};
  juce::TextButton bpmDown{"-"}, bpmUp{"+"};
  juce::TextButton sceneBtn[8], tabBtn[6], barBtn[16];
  juce::TextButton barAdd{"+ BAR"}, barDel{"- BAR"}, barDouble{"x2"}, loopBtn{"LOOP BAR"}, recBtn{"REC KNOBS"}, browseBtn{"PATTERNS"};

  // the pattern browser beside the two editors: the library's grooves and .mid files from a folder
  // lib, from: a part of a groove of the library, written for track `from` (0 drums, 1 .. 4). off, size: a pattern of the techno database.
  struct Pattern { juce::String name, about, tag; bool midi = false, wav = false; float wavBpm = 0.0f; juce::File file; std::shared_ptr<ld::Scene> scene; int off = -1, size = 0, energy = 0, lib = -1, from = 0; };
  struct PatternModel : public juce::ListBoxModel {
    Body* b = nullptr;
    int getNumRows() override { return int(b->patterns.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
      if (row < 0 || row >= int(b->patterns.size())) return;
      const Pattern& pt = b->patterns[size_t(row)];
      const bool playing = row == b->previewRow;
      if (playing) g.fillAll(col::green.withAlpha(0.85f)); else if (selected) g.fillAll(col::orange.withAlpha(0.85f));
      g.setColour(selected || playing ? col::ink : col::silk);
      g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
      g.drawText(pt.name, 6, 2, width - 12, 17, juce::Justification::centredLeft, true);
      g.setColour(selected || playing ? col::ink.withAlpha(0.8f) : col::muted);
      g.setFont(juce::Font(juce::FontOptions(10.5f)));
      g.drawText(pt.tag, 6, 19, width - 60, 13, juce::Justification::centredLeft, true);
      for (int e = 0; e < 5 && pt.energy > 0; ++e) {             // how much energy: five small lights
        g.setColour((selected || playing ? col::ink : col::orange).withAlpha(e < pt.energy ? 0.95f : 0.2f));
        g.fillRect(width - 48 + e * 8, 22, 6, 6);
      }
      g.setColour(col::line.withAlpha(0.5f));
      g.fillRect(0, height - 1, width, 1);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { b->rowClicked(row); }
  } patternModel;
  std::vector<Pattern> patterns;
  juce::ListBox patternList;
  juce::TextButton putBtn[8], folderBtn{"MIDI / WAV FOLDER..."}, catBtn[7], setupBtn{"SET UP SOUNDS"}, buildBtn{"BUILD SONG"}, ownSoundBtn{"ITS OWN SOUND"};
  Picker collPick;
  // 0 all grooves of the library, 1..10 a techno genre, 11 the starter songs, 12 the MIDI folder, 100.. a style of the library
  int collection = 1, catFilter = -1;
  struct GrooveStyle { juce::String name; bool real; int style; };    // style: its place among the styles, -1 if it has no example
  std::vector<GrooveStyle> grooveStyles;
  bool ownSound = false;                  // a groove's part is heard and put with the sound it was written for
  juce::Rectangle<int> browseArea;
  int previewRow = -1, patternsFor = -99;
  bool previewStartedPlay = false;

  // song
  int songSel = 0, laneDrag = -1;
  juce::TextButton songAdd[8], songRemove{"REMOVE"}, songLeft{"<"}, songRight{">"}, songEndBtn, songPlayBtn{"PLAY THE SONG"}, laneClear[ld::kSceneLanes];
  std::vector<juce::Rectangle<int>> songRects;
  juce::Rectangle<int> songArea, laneArea[ld::kSceneLanes], laneTitle;
  juce::ComboBox midiBox;
  std::unique_ptr<juce::FileChooser> chooser;

  // drums
  Picker kitPick;
  juce::TextButton accentBtn{"ACCENT"}, padBtn[8];
  std::unique_ptr<ParamBar> hardness, padVol, padPitch, padDecay, padPan;

  // synth
  juce::TextButton synthBtn[4], addSynthBtn{"+ TRACK"}, slideBtn{"SLIDE"}, chordBtn{"CHORD"}, rollDown{"LOWER"}, rollUp{"HIGHER"};
  Picker instPick;
  juce::ComboBox engineBox;
  juce::TextButton lenBtn[5];
  // a note that is being drawn: the mouse is down on it and may still make it longer
  struct { bool on = false, fresh = false, moved = false, strong = false, batch = false; int step = 0, deg = 0, len = 1, vel = 1; } draw;
  juce::OwnedArray<ParamBar> synthBars;

  // mix
  juce::OwnedArray<ParamBar> mixBars;      // 4 per track, then master, swing, delay feedback
  juce::TextButton muteBtn[5];

  // pedals
  int fxTrack = 0, pedalPage = 0;
  juce::TextButton menuBtn{"MENU"}, boardsBtn{"BOARDS"}, soloBtn[ld::kNumTracks], barCopy{"COPY"}, barPaste{"PASTE"}, songDup{"DUP"}, startDown{"-"}, startUp{"+"};
  std::shared_ptr<ld::Scene> barClip;                         // the bar that was copied
  juce::String hover;                                         // what the control under the mouse says about itself
  int songDragFrom = -1;
  juce::Rectangle<int> startArea;
  LiveView live{p};
  GuideView guide;
  // the sound editors of DRUMS and SYNTH
  SoundPanel sound{p};
  juce::TextButton soundBtn{"EDIT SOUND"}, listenBtn{"LISTEN"}, lfoBtn{"LFOS"};
  std::unique_ptr<LfoStrip> lfos;
  bool lfoOpen = false;
#if LOOP_LIVE
  std::unique_ptr<RigStrip> rig;
  juce::TextButton rigBtn{"RIG"};
  bool rigOpen = true;
#endif
  bool soundView = false, listenOn = false;
  bool loading = false;                                        // recordings are on their way
  // knob movements: the one that is open in the big editor
  int laneSel = 0, lastLanePt = -1;
  float lastLaneVal = 0.0f;
  juce::TextButton laneAdd{"ADD A MOVEMENT..."}, shapeBtn[5];
  juce::Rectangle<int> laneEdit;
  juce::Rectangle<int> chipArea[ld::kFxSlots];
  int slotOf(int i) const { return pedalPage * 3 + i; }
  juce::TextButton fxTrackBtn[5], pedalOn[3], pedalLeft[3], pedalRight[3];
  juce::ComboBox pedalBox[3];
  std::unique_ptr<Knob> pedalKnob[3][4];
  juce::TextButton voiceBtn[3][4], subBtn[3], syncPedalBtn[3];
  std::unique_ptr<ParamBar> pedalMix[3];
  juce::Rectangle<int> pedalArea[3], traceArea[3], aboutArea[3];

  // library
  StylesPage styles{p.styles()};
  juce::TextButton kindBtn[4], filterBtn[3], libListenBtn{"LISTEN"}, loadBtn{"LOAD INTO PROJECT"}, tempoBtn{"TAKE TEMPO AND KEY"};
  int libPlaying = -1;                                         // the row of the list that is being listened to
  juce::ComboBox styleBox;
  juce::ListBox list;
  std::vector<int> shown;                  // indices into p.library()

  // geometry of the two grids, set in resized()
  juce::Rectangle<int> gridArea, rollArea, pageArea, lenArea;
  int tracksShown = 0;
  static constexpr int kRollRows = 15;

  explicit Body(LoopMasterProcessor& proc) : p(proc), list("library", this) {
    setLookAndFeel(&look);
    tab = juce::jlimit(0, 5, juce::SystemStats::getEnvironmentVariable("LOOPMASTER_TAB", "0").getIntValue());   // for screenshots
    {  // also for screenshots: LOOPMASTER_PEDALS="7:1,19:2,20:3" puts those pedals (type:character) on the bass
      juce::StringArray want;
      want.addTokens(juce::SystemStats::getEnvironmentVariable("LOOPMASTER_PEDALS", ""), ",", "");
      const juce::ScopedLock sl(p.lock());
      for (int i = 0; i < juce::jmin(3, want.size()); ++i) {
        if (want[i].isEmpty()) continue;
        p.session().setFxSlot(1, i, want[i].upToFirstOccurrenceOf(":", false, false).getIntValue(), 0.6f, 0.45f, i == 2 && want.size() > 3);
        p.session().setFxVoice(1, i, want[i].fromFirstOccurrenceOf(":", false, false).getIntValue());
        fxTrack = 1;
      }
      if (juce::SystemStats::getEnvironmentVariable("LOOPMASTER_DEMO", "").isNotEmpty()) {   // a song and a knob movement to look at
        ld::Session& s = p.session();
        s.growScene(0, 4); s.copyScene(0, 4); s.growScene(1, 2);
        s.chainInsert(4, 4); s.chainInsert(5, 1); s.chainInsert(6, 4);
        for (int pt = 0; pt <= 16; ++pt) s.writeLanePoint(0, ld::P_SYN_CUTOFF, 0, pt, 200.0f * std::pow(30.0f, float(pt) / 16.0f), false);
        for (int pt = 0; pt <= 16; ++pt) s.writeLanePoint(0, ld::P_FX_REVERB, 0, pt, pt % 4 == 3 ? 0.6f : 0.05f, false);
        s.setFxSlot(1, 3, 20, 0.5f, 0.5f, false); s.setFxSlot(1, 4, 18, 0.5f, 0.5f, false);
        s.writeLanePoint(0, ld::fxSlotParamId(4, 2), 1, 8, 0.9f, false);
      }
    }
    const auto button = [this](juce::TextButton& b, std::function<void()> fn) {
      b.onClick = std::move(fn);
      addAndMakeVisible(b);
    };

    button(openBtn, [this] { openProject(); });
    button(saveBtn, [this] { saveProject(); });
    button(undoBtn, [this] { const juce::ScopedLock sl(p.lock()); p.session().undo(); });
    button(redoBtn, [this] { const juce::ScopedLock sl(p.lock()); p.session().redo(); });
    button(playBtn, [this] {
      if (p.hostPlays()) return;
      const juce::ScopedLock sl(p.lock());
      if (p.session().engine().isPlaying()) p.session().engine().stop(); else p.session().engine().play(scene());
    });
    button(syncBtn, [this] {
      if (auto* prm = p.params.getParameter("sync")) prm->setValueNotifyingHost(prm->getValue() > 0.5f ? 0.0f : 1.0f);
    });
    button(songBtn, [this] { p.setSongMode(!p.songMode()); });
    button(bpmDown, [this] { nudgeBpm(-1); });
    button(bpmUp, [this] { nudgeBpm(1); });
    button(menuBtn, [this] {
      juce::PopupMenu m;
      m.addItem(1, "Loop Master Live: the screen for playing a set");
      m.addItem(2, "Guide: how this page works");
      m.addSeparator();
      m.addItem(3, "Fewer pedal controls", true, p.fewerControls);
      juce::PopupMenu skins;                                   // the look of the synths; one so far
      for (int i = 0; i < kNumSkins; ++i) skins.addItem(100 + i, kSkins[i].name, true, i == juce::jlimit(0, kNumSkins - 1, p.skin));
      m.addSubMenu("Skin", skins);
      m.addSeparator();
      m.addItem(4, "Who played the real instruments");
      m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&menuBtn), [this](int r) {
        if (r == 1) setLive(true);
        else if (r == 2) guide.show(tab);
        else if (r == 3) p.fewerControls = !p.fewerControls;
        else if (r == 4) guide.showText("Who played the real instruments", kCredits);
        else if (r >= 100) { p.skin = r - 100; repaint(); }
      });
    });
    for (int i = 0; i < 8; ++i) {
      sceneBtn[i].setButtonText(kSceneNames[i]);
      button(sceneBtn[i], [this, i] { p.setScene(i); bar = 0; });
    }
    for (int i = 0; i < 6; ++i) {
      static const char* const tabs[6] = {"DRUMS", "SYNTH", "PEDALS", "MIX", "SONG", "BROWSE"};
      tabBtn[i].setButtonText(tabs[i]);
      button(tabBtn[i], [this, i] { stopListening(); tab = i; message.clear(); showTab(); });
    }
    for (int i = 0; i < 16; ++i) {
      barBtn[i].setButtonText(juce::String(i + 1));
      button(barBtn[i], [this, i] { bar = i; });
    }
    // the bar editor: bars are added, removed and doubled here, and the one that is open can go round on its own
    button(barAdd, [this] {
      const juce::ScopedLock sl(p.lock());
      const int bars = int(p.session().project().scenes[scene()].bars);
      if (bars < ld::kMaxBars) { p.session().setSceneBars(scene(), bars + 1); bar = bars; }
    });
    button(barDel, [this] {
      const juce::ScopedLock sl(p.lock());
      const int bars = int(p.session().project().scenes[scene()].bars);
      if (bars > 1) p.session().setSceneBars(scene(), bars - 1);
    });
    button(barDouble, [this] {
      const juce::ScopedLock sl(p.lock());
      const int bars = int(p.session().project().scenes[scene()].bars);
      p.session().growScene(scene(), juce::jmin(int(ld::kMaxBars), bars * 2));
    });
    button(loopBtn, [this] { loopBar = !loopBar; });
    lfos = std::make_unique<LfoStrip>(p);
    lfos->say = [this](const juce::String& t) { message = t; };
    lfos->nameOf = [this](int pid, int index) { ld::SceneLane ln; ln.paramId = int16_t(pid); ln.index = int16_t(index); return laneName(ln); };
    addChildComponent(*lfos);
#if LOOP_LIVE
    rig = std::make_unique<RigStrip>(p);
    rig->say = [this](const juce::String& t) { message = t; };
    addAndMakeVisible(*rig);
    button(rigBtn, [this] { rigOpen = !rigOpen; rig->setVisible(rigOpen); resized(); });
    help(rigBtn, "RIG: the instruments on the table. The TD-3 (track 1), the MiniFreak (track 4) and its looper.");
#endif
    button(lfoBtn, [this] { lfoOpen = !lfoOpen; lfos->setVisible(lfoOpen); if (!lfoOpen) lfos->armed = -1; resized(); });
    help(lfoBtn, "LFOS: three slow waves that each keep moving one knob. Click an LFO, then touch the knob it should move.");
    if (juce::SystemStats::getEnvironmentVariable("LOOPMASTER_GENRE", "").isNotEmpty()) {   // for screenshots: a genre built into a song, the browser open
      const int g = juce::jlimit(1, 10, juce::SystemStats::getEnvironmentVariable("LOOPMASTER_GENRE", "1").getIntValue());
      p.technoGenre(g - 1, true);
      collection = g; browse = true;
    }
    if (juce::SystemStats::getEnvironmentVariable("LOOPMASTER_LFO", "").isNotEmpty()) {     // for screenshots
      const juce::ScopedLock sl(p.lock());
      ld::ModLfo a; a.paramId = ld::P_SYN_CUTOFF; a.index = 0; a.rate = 0.4f; a.depth = 0.6f; p.session().setLfo(0, a);
      ld::ModLfo b; b.paramId = ld::P_FX_LEVEL; b.index = 0; b.shape = 3; b.rate = 0.75f; b.depth = 0.35f; p.session().setLfo(1, b);
      lfoOpen = true; lfos->setVisible(true);
    }
    button(browseBtn, [this] { browse = !browse; if (!browse) stopListening(); showTab(); });
    button(recBtn, [this] {
      recKnobs = !recKnobs;
      message = recKnobs ? "REC KNOBS: while it plays, hold a knob or a bar and move it. The movement stays in this groove (see SONG)." : juce::String();
    });
    barAdd.setTooltip("One more bar at the end");
    barDouble.setTooltip("Twice as long: the new bars repeat what is there");

    // pattern browser
    patternModel.b = this;
    patternList.setModel(&patternModel);
    patternList.setRowHeight(34);
    addChildComponent(patternList);
    for (int i = 0; i < 8; ++i) {
      putBtn[i].setButtonText(kSceneNames[i]);
      putBtn[i].onClick = [this, i] { putPattern(i); };
      addChildComponent(putBtn[i]);
    }
    folderBtn.onClick = [this] {
      chooser = std::make_unique<juce::FileChooser>("A folder with MIDI files and WAV recordings", juce::File(p.midiFolder));
      chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this](const juce::FileChooser& fc) {
        const juce::File f = fc.getResult();
        if (f == juce::File()) return;
        p.midiFolder = f.getFullPathName();
        patternsFor = -99;
      });
    };
    addChildComponent(folderBtn);
    {
      const auto& lib = p.library();                            // the styles of the library's grooves, those played by a band first
      for (int real = 1; real >= 0; --real) {
        juce::StringArray names;
        for (const auto& e : lib) if (e.kind == "groove" && e.style.isNotEmpty() && e.real == (real == 1)) names.addIfNotAlreadyThere(e.style);
        names.sort(true);
        for (const auto& n : names) {
          bool there = false;                                   // a style that has both kinds is listed once, with the band
          for (const auto& g : grooveStyles) there = there || g.name == n;
          if (there) continue;
          int st = -1;
          for (size_t i = 0; i < p.styles().size(); ++i) if (p.styles()[i].genre < 0 && lib[size_t(p.styles()[i].grooves[0])].style == n) st = int(i);
          grooveStyles.push_back({n, real == 1, st});
        }
      }
      collPick.name.onClick = [this] { showCollectionMenu(); };
      collPick.back.onClick = [this] { stepCollection(-1); };
      collPick.next.onClick = [this] { stepCollection(1); };
      collPick.say("Where the patterns come from: the styles of the library, ten techno genres, three starter songs, or a folder of your own.", "The next or the previous style.");
      addChildComponent(collPick);
      for (int i = 0; i < 7; ++i) {
        catBtn[i].onClick = [this, i] { catFilter = i - 1; stopListening(); rebuildPatterns(); };
        addChildComponent(catBtn[i]);
        help(catBtn[i], "Shows only the patterns for this part of a song (drums) or this role (synths). ALL shows every one of the genre.");
      }
      setupBtn.onClick = [this] { useStyle(styleOfCollection(), false); };
      buildBtn.onClick = [this] {
        if (collection == 11) {
          stopListening();
          const int row = patternList.getSelectedRow();
          message = p.technoStarter(row >= 0 ? row / 4 : 0);
          p.setScene(0); bar = 0; patternsFor = -99;
        } else useStyle(styleOfCollection(), true);
      };
      ownSoundBtn.onClick = [this] {
        ownSound = !ownSound;
        const int row = previewRow;
        if (row >= 0) { stopListening(); listen(row); }
        message = ownSound ? "ITS OWN SOUND is lit: a pattern is heard and put with the kit or instrument it was written for, pedals included."
                           : "Patterns are heard and put with the sound that is on the track.";
      };
      addChildComponent(ownSoundBtn);
      help(ownSoundBtn, "ITS OWN SOUND: lit, a pattern of the library brings the kit or instrument it was written for. Unlit, it plays with the sound that is on the track.");
      addChildComponent(setupBtn); addChildComponent(buildBtn);
      help(setupBtn, "Sets the project up for this style: tempo, key, a drum kit, four sounds and pedals. Your grooves keep their notes. One UNDO takes it back.");
      help(buildBtn, "Builds a whole song in this style: its sounds, its patterns in the grooves (from A on) and their order on the SONG page. One UNDO takes it back.");
    }
    // song
    for (int i = 0; i < 8; ++i) {
      songAdd[i].setButtonText(kSceneNames[i]);
      songAdd[i].onClick = [this, i] {
        const juce::ScopedLock sl(p.lock());
        const int len = p.session().project().chainLen;
        if (len >= ld::kMaxChain) { message = "The song is full."; return; }
        songSel = juce::jlimit(0, len - 1, songSel);
        p.session().chainInsert(songSel + 1, i);
        songSel = songSel + 1;
      };
      addChildComponent(songAdd[i]);
    }
    songRemove.onClick = [this] { const juce::ScopedLock sl(p.lock()); p.session().chainRemove(songSel); songSel = juce::jmax(0, songSel - 1); };
    songLeft.onClick = [this] { const juce::ScopedLock sl(p.lock()); if (songSel > 0) { p.session().chainMove(songSel, songSel - 1); --songSel; } };
    songRight.onClick = [this] { const juce::ScopedLock sl(p.lock()); if (songSel + 1 < p.session().project().chainLen) { p.session().chainMove(songSel, songSel + 1); ++songSel; } };
    songEndBtn.onClick = [this] { p.setSongLoop(!p.songLoop()); };
    songPlayBtn.onClick = [this] { p.setSongMode(!p.songMode()); };
    for (auto* b : {&songRemove, &songLeft, &songRight, &songEndBtn, &songPlayBtn}) addChildComponent(b);
    for (int i = 0; i < ld::kSceneLanes; ++i) {
      laneClear[i].setButtonText("CLEAR");
      laneClear[i].onClick = [this, i] { const juce::ScopedLock sl(p.lock()); p.session().clearLane(scene(), i); };
      addChildComponent(laneClear[i]);
    }
    midiBox.addItemList({"MIDI: by channel", "MIDI: drums", "MIDI: bass", "MIDI: lead", "MIDI: syn 3", "MIDI: syn 4"}, 1);
    midiBox.onChange = [this] {
      if (auto* prm = p.params.getParameter("miditrack"))
        prm->setValueNotifyingHost(prm->convertTo0to1(float(juce::jmax(0, midiBox.getSelectedId() - 1))));
    };
    addAndMakeVisible(midiBox);

    // drums
    kitPick.name.onClick = [this] { showKitMenu(); };
    kitPick.back.onClick = [this] { stepKit(-1); };
    kitPick.next.onClick = [this] { stepKit(1); };
    kitPick.say("The drum kit: played by a drummer, or a drum machine. A click opens the list.", "Tries the next or the previous drum kit and plays its kick.");
    addChildComponent(kitPick);
    accentBtn.onClick = [this] { accent = !accent; };
    addChildComponent(accentBtn);
    for (int i = 0; i < 8; ++i) {
      padBtn[i].setButtonText(kPadNames[i]);
      padBtn[i].onClick = [this, i] {
        pad = i;
        const juce::ScopedLock sl(p.lock());
        p.session().engine().triggerPad(i, accent ? 2 : 1);
      };
      addChildComponent(padBtn[i]);
    }
    hardness = std::make_unique<ParamBar>(p, "Hardness", ld::P_KIT_HARDNESS, 0, 0.0f, 1.0f, fmtPct);
    padVol = std::make_unique<ParamBar>(p, "Volume", ld::P_PAD_VOL, 0, 0.0f, 1.0f, fmtPct);
    padPitch = std::make_unique<ParamBar>(p, "Pitch", ld::P_PAD_PITCH, 0, -12.0f, 12.0f, fmtSemis);
    padDecay = std::make_unique<ParamBar>(p, "Decay", ld::P_PAD_DECAY, 0, 0.03f, 2.0f, fmtRing);
    padPan = std::make_unique<ParamBar>(p, "Pan", ld::P_PAD_PAN, 0, -1.0f, 1.0f, fmtPan);
    for (auto* b : {hardness.get(), padVol.get(), padPitch.get(), padDecay.get(), padPan.get()}) addChildComponent(b);

    // synth
    for (int i = 0; i < 4; ++i) {
      synthBtn[i].setButtonText(kTrackNames[i + 1]);
      synthBtn[i].onClick = [this, i] { synth = i; };
      addChildComponent(synthBtn[i]);
    }
    addSynthBtn.onClick = [this] {
      const juce::ScopedLock sl(p.lock());
      const int n = int(p.session().getParam(ld::P_ACTIVE_SYNTHS, 0) + 0.5f);
      if (n < ld::kNumSynths) { p.session().setActiveSynths(n + 1); synth = n; }
    };
    slideBtn.onClick = [this] { slide = !slide; };
    chordBtn.onClick = [this] {
      const juce::ScopedLock sl(p.lock());
      p.session().beginEdit();
      p.session().setParam(ld::P_SYN_CHORD, synth, p.session().getParam(ld::P_SYN_CHORD, synth) > 0.5f ? 0.0f : 1.0f);
    };
    rollDown.onClick = [this] { rollBase = juce::jmax(-14, rollBase - 7); };
    rollUp.onClick = [this] { rollBase = juce::jmin(14, rollBase + 7); };
    for (auto* b : {&addSynthBtn, &slideBtn, &chordBtn, &rollDown, &rollUp}) addChildComponent(b);
    instPick.name.onClick = [this] { showSoundMenu(); };
    instPick.back.onClick = [this] { stepSound(-1); };
    instPick.next.onClick = [this] { stepSound(1); };
    instPick.say("The track's sound: real instruments and synths, by family. A click opens the list.", "Tries the next or the previous sound and plays a note.");
    for (int i = 0; i < 5; ++i) {
      lenBtn[i].setButtonText(kNoteLens[i].label);
      lenBtn[i].onClick = [this, i] { noteLen = kNoteLens[i].steps; };
      addChildComponent(lenBtn[i]);
      help(lenBtn[i], juce::String("LENGTH: the next notes you set last ") + (i == 4 ? "a whole bar" : juce::String("a note of ") + kNoteLens[i].label) + ". Drag a note's end to make it longer or shorter.");
    }
    engineBox.addItem(kEngines[kStudioFace], kStudioFace + 1);
    for (int i = 0; i < ld::kNumSynthFaces; ++i) engineBox.addItem(kEngines[i], i + 1);
    engineBox.onChange = [this] {
      const int k = engineBox.getSelectedId() - 1;
      const juce::ScopedLock sl(p.lock());
      if (k == kStudioFace && synthFaceOf(p.session(), synth) != k) { takeStudio(); return; }
      if (k >= 0 && k != int(p.session().getParam(ld::P_SYN_MODE, synth) + 0.5f)) {
        p.session().beginEdit();
        p.session().setParam(ld::P_SYN_MODE, synth, float(k));
      }
    };
    addChildComponent(instPick);
    addChildComponent(engineBox);
    const auto sb = [this](const char* name, int pid, float lo, float hi, std::function<juce::String(float)> f, float centre = 0.0f) {
      addChildComponent(synthBars.add(new ParamBar(p, name, pid, 0, lo, hi, std::move(f), centre)));
    };
    // seven for the synths, then seven for the real instruments; the rest is under EDIT SOUND
    sb("Cutoff", ld::P_SYN_CUTOFF, 80.0f, 8000.0f, fmtInt, 900.0f);
    sb("Resonance", ld::P_SYN_RES, 0.5f, 15.0f, fmtOne);
    sb("Level", ld::P_SYN_LEVEL, 0.0f, 1.0f, fmtPct);
    sb("Detune", ld::P_SYN_DETUNE, -30.0f, 30.0f, fmtCents);
    sb("Attack", ld::P_SYN_ATTACK, 0.002f, 0.4f, fmtMs, 0.05f);
    sb("Decay", ld::P_SYN_DECAY, 0.03f, 1.5f, fmtSecs);
    sb("Sustain", ld::P_SYN_SUSTAIN, 0.0f, 1.0f, fmtPct);
    sb("Touch", ld::P_SYN_VEC_X, 0.0f, 1.0f, fmtTouch);
    sb("Width", ld::P_SYN_VEC_Y, 0.0f, 1.0f, fmtWidth);
    sb("Level", ld::P_SYN_LEVEL, 0.0f, 1.0f, fmtPct);
    sb("Tone", ld::P_SYN_WARMTH, 0.0f, 1.0f, fmtTone);
    sb("Human", ld::P_SYN_MOTION, 0.0f, 1.0f, fmtPct);
    sb("Attack", ld::P_SYN_ATTACK, 0.001f, 1.0f, fmtMs, 0.05f);
    sb("Release", ld::P_SYN_RELEASE, 0.01f, 3.0f, fmtSecs, 0.3f);
    jassert(synthBars.size() == 2 * kSynthBars);
    help(*synthBars[7], "Touch: how hard the instrument is played. Soft is rounder; hard brings in the recordings that were played hard.");
    help(*synthBars[8], "Width: from one spot in the middle to wide."); help(*synthBars[10], "Tone: more bite to the left, more body to the right.");
    help(*synthBars[11], "Human: small differences from note to note in loudness and pitch.");

    // mix
    for (int t = 0; t < 5; ++t) {
      addChildComponent(mixBars.add(new ParamBar(p, "Level", ld::P_FX_LEVEL, t, 0.0f, 1.0f, fmtPct)));
      addChildComponent(mixBars.add(new ParamBar(p, "Drive", ld::P_FX_DRIVE, t, 0.0f, 1.0f, fmtPct)));
      addChildComponent(mixBars.add(new ParamBar(p, "Delay", ld::P_FX_DELAY, t, 0.0f, 0.8f, fmtPct)));
      addChildComponent(mixBars.add(new ParamBar(p, "Reverb", ld::P_FX_REVERB, t, 0.0f, 0.8f, fmtPct)));
      addChildComponent(mixBars.add(new ParamBar(p, "Low EQ", ld::P_FX_EQ_LOW, t, -12.0f, 12.0f, fmtDb)));
      addChildComponent(mixBars.add(new ParamBar(p, "High EQ", ld::P_FX_EQ_HIGH, t, -12.0f, 12.0f, fmtDb)));
      muteBtn[t].setButtonText("MUTE");
      muteBtn[t].onClick = [this, t] {
        const juce::ScopedLock sl(p.lock());
        p.session().beginEdit();
        p.session().setParam(ld::P_FX_MUTE, t, p.session().getParam(ld::P_FX_MUTE, t) > 0.5f ? 0.0f : 1.0f);
      };
      addChildComponent(muteBtn[t]);
    }
    addChildComponent(mixBars.add(new ParamBar(p, "Master", ld::P_MASTER, 0, 0.0f, 1.0f, fmtPct)));
    addChildComponent(mixBars.add(new ParamBar(p, "Swing", ld::P_SWING, 0, 0.0f, 0.5f, fmtPct)));
    addChildComponent(mixBars.add(new ParamBar(p, "Delay feedback", ld::P_DELAY_FB, 0, 0.0f, 0.8f, fmtPct)));

    // pedals
    for (int t = 0; t < 5; ++t) {
      fxTrackBtn[t].setButtonText(kTrackNames[t]);
      fxTrackBtn[t].onClick = [this, t] { fxTrack = t; };
      addChildComponent(fxTrackBtn[t]);
    }
    for (int i = 0; i < 3; ++i) {
      pedalBox[i].addItem("Empty slot", 1);
      for (const auto& fam : kPedalFamilies) {
        pedalBox[i].addSectionHeading(fam.name);
        for (int type : fam.types) if (const PedalSpec* sp = pedalSpec(type)) pedalBox[i].addItem(sp->name, sp->type + 1);
      }
      pedalBox[i].onChange = [this, i] {
        const int type = juce::jmax(0, pedalBox[i].getSelectedId() - 1);
        const juce::ScopedLock sl(p.lock());
        const ld::FxSlot cur = p.session().project().fx[fxTrack].slots[slotOf(i)];
        if (type == int(cur.type)) return;
        // a new pedal starts in the middle of its range, and switched on
        p.session().setFxSlot(fxTrack, slotOf(i), type, 0.5f, 0.4f, false);
      };
      pedalOn[i].onClick = [this, i] {
        const juce::ScopedLock sl(p.lock());
        const ld::FxSlot cur = p.session().project().fx[fxTrack].slots[slotOf(i)];
        p.session().setFxSlot(fxTrack, slotOf(i), int(cur.type), cur.amount, cur.rate, !cur.bypass);
      };
      pedalLeft[i].setButtonText("<");
      pedalRight[i].setButtonText(">");
      pedalLeft[i].onClick = [this, i] { swapPedals(slotOf(i), slotOf(i) - 1); };
      pedalRight[i].onClick = [this, i] { swapPedals(slotOf(i), slotOf(i) + 1); };
      static const int ids[3][4] = {{ld::P_FX_SLOT1_AMOUNT, ld::P_FX_SLOT1_RATE, ld::P_FX_SLOT1_P3, ld::P_FX_SLOT1_P4},
                                    {ld::P_FX_SLOT2_AMOUNT, ld::P_FX_SLOT2_RATE, ld::P_FX_SLOT2_P3, ld::P_FX_SLOT2_P4},
                                    {ld::P_FX_SLOT3_AMOUNT, ld::P_FX_SLOT3_RATE, ld::P_FX_SLOT3_P3, ld::P_FX_SLOT3_P4}};
      for (int k = 0; k < 4; ++k) {
        pedalKnob[i][k] = std::make_unique<Knob>(p, ids[i][k]);
        addChildComponent(pedalKnob[i][k].get());
        voiceBtn[i][k].onClick = [this, i, k] { const juce::ScopedLock sl(p.lock()); p.session().setFxVoice(fxTrack, slotOf(i), k); };
        addChildComponent(voiceBtn[i][k]);
      }
      pedalMix[i] = std::make_unique<ParamBar>(p, "Mix", ld::P_FX_SLOT1_MIX + i, 0, 0.0f, 1.0f, fmtPct);
      subBtn[i].setButtonText("KEEP SUB");
      subBtn[i].setTooltip("Everything below about 120 Hz goes round the pedal: clean, and in the middle");
      syncPedalBtn[i].setButtonText("SYNC");
      syncPedalBtn[i].setTooltip("The speed or time follows the tempo; the knob then picks the note length");
      subBtn[i].onClick = [this, i] { toggleFlag(slotOf(i), ld::kFxKeepSub); };
      syncPedalBtn[i].onClick = [this, i] { toggleFlag(slotOf(i), ld::kFxSync); };
      for (juce::Component* c : {static_cast<juce::Component*>(&pedalBox[i]), static_cast<juce::Component*>(&pedalOn[i]),
                                 static_cast<juce::Component*>(&pedalLeft[i]), static_cast<juce::Component*>(&pedalRight[i]),
                                 static_cast<juce::Component*>(pedalMix[i].get()), static_cast<juce::Component*>(&subBtn[i]),
                                 static_cast<juce::Component*>(&syncPedalBtn[i])})
        addChildComponent(c);
    }

    // library
    static const char* const kinds[4] = {"STYLES", "GROOVES", "SYNTH SOUNDS", "DRUM KITS"};
    static const char* const kindHelp[4] = {"STYLES: one example of every style. Hear it, then take its sounds, or its sounds and its tune.",
      "GROOVES: whole grooves, drums and all tracks, for the groove that is selected at the top.", "SYNTH SOUNDS: real instruments and synths for the track that is open on the SYNTH page.",
      "DRUM KITS: real drums and drum machines."};
    for (int i = 0; i < 4; ++i) {
      kindBtn[i].setButtonText(kinds[i]);
      kindBtn[i].onClick = [this, i] { stopListening(); message.clear(); libKind = i; fillStyles(); filterLibrary(); showTab(); };
      addChildComponent(kindBtn[i]);
      help(kindBtn[i], kindHelp[i]);
    }
    for (int i = 0; i < 3; ++i) {
      filterBtn[i].setButtonText(juce::String(i == 0 ? "ALL " : (i == 1 ? "WITH A BAND " : "ELECTRONIC ")) + juce::String(styles.count(i)));
      filterBtn[i].onClick = [this, i] { styles.setFilter(i); };
      addChildComponent(filterBtn[i]);
      help(filterBtn[i], i == 0 ? "All styles." : (i == 1 ? "Only the styles that are played by real instruments." : "Only the styles made of synths and drum machines."));
    }
    styles.onPick = [this](int style, int what) {
      if (what == StylesPage::Listen) listenStyle(style); else { useStyle(style, what == StylesPage::Tune); styles.note = message; message.clear(); }
    };
    addChildComponent(styles);
    libListenBtn.onClick = [this] { listenLibrary(); };
    addChildComponent(libListenBtn);
    help(libListenBtn, "LISTEN: plays the selected groove with its own sounds, without changing your project. A second click stops it.");
    loadBtn.onClick = [this] { loadSelected(); };
    tempoBtn.setClickingTogglesState(true);
    tempoBtn.setToggleState(true, juce::dontSendNotification);
    styleBox.onChange = [this] { filterLibrary(); };
    list.setRowHeight(24);
    addChildComponent(loadBtn);
    addChildComponent(tempoBtn);
    addChildComponent(styleBox);
    addChildComponent(list);
    fillStyles();
    filterLibrary();

    // bar clipboard
    button(barCopy, [this] {
      const juce::ScopedLock sl(p.lock());
      barClip = std::make_shared<ld::Scene>();
      p.session().copyBar(scene(), bar, *barClip);
      message = "Bar " + juce::String(bar + 1) + " is copied. Open another bar (or groove) and press PASTE.";
    });
    button(barPaste, [this] {
      if (!barClip) return;
      const juce::ScopedLock sl(p.lock());
      p.session().pasteBar(scene(), bar, *barClip, tab == 0 ? 0 : 1 + synth);
    });
    // pedal boards
    boardsBtn.onClick = [this] {
      juce::PopupMenu m;
      const char* group = "";
      for (int i = 0; i < kNumBoards; ++i) {
        if (juce::String(group) != kBoards[i].group) { group = kBoards[i].group; m.addSectionHeader(juce::String("Made for ") + group); }
        m.addItem(i + 1, kBoards[i].name);
      }
      m.addSeparator();
      m.addItem(1000, "Empty board");
      m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&boardsBtn), [this](int r) {
        if (r <= 0) return;
        const juce::ScopedLock sl(p.lock());
        for (int slot = 0; slot < ld::kFxSlots; ++slot) {
          ld::FxSlot fs;
          if (r != 1000 && slot < 4 && kBoards[r - 1].s[slot].type > 0) {
            const BoardSlot& b = kBoards[r - 1].s[slot];
            fs.type = ld::FxType(b.type); fs.voice = uint8_t(b.voice); fs.amount = b.a; fs.rate = b.r; fs.p3 = b.p3; fs.p4 = b.p4; fs.mix = b.mix; fs.flags = uint8_t(b.flags);
          }
          p.session().setFxSlotFull(fxTrack, slot, fs, slot == 0);       // one undo step for the whole board
        }
        pedalPage = 0;
        message = r == 1000 ? juce::String("The board is empty.") : juce::String(kBoards[r - 1].name) + " is on " + kTrackNames[fxTrack] + ". UNDO takes it off again.";
      });
    };
    addChildComponent(boardsBtn);
    for (int t = 0; t < ld::kNumTracks; ++t) {
      soloBtn[t].setButtonText("SOLO");
      soloBtn[t].onClick = [this, t] { p.liveSolo(t); };
      addChildComponent(soloBtn[t]);
    }
    songDup.onClick = [this] {
      const juce::ScopedLock sl(p.lock());
      const ld::Project& pr = p.session().project();
      if (pr.chainLen >= ld::kMaxChain || songSel < 0 || songSel >= pr.chainLen) return;
      p.session().chainInsert(songSel + 1, pr.chain[songSel]);
      ++songSel;
    };
    startDown.onClick = [this] { p.setSongStartBar(p.songStartBar() - 1); };
    startUp.onClick = [this] { p.setSongStartBar(p.songStartBar() + 1); };
    for (auto* b : {&songDup, &startDown, &startUp}) addChildComponent(b);

    // one sentence about every control, shown at the bottom while the mouse is over it
    help(menuBtn, "MENU: Loop Master Live for playing a set, the guide for this page, and fewer controls on the pedals.");
    help(openBtn, "Opens a project file (.ldp): from Loop Master or from Loop Draft on your phone.");
    help(saveBtn, "Saves the project as a file. Your DAW also keeps it inside its own project.");
    help(undoBtn, "Takes back the last change."); help(redoBtn, "Brings back what UNDO took away.");
    help(playBtn, "Starts and stops. While your DAW is playing, its own play button is in charge.");
    help(bpmDown, "Slower. With FOLLOW HOST lit inside a DAW, the DAW sets the tempo."); help(bpmUp, "Faster. With FOLLOW HOST lit inside a DAW, the DAW sets the tempo.");
    help(syncBtn, "FOLLOW HOST: lit, Loop Master plays with your DAW's play button, position and tempo.");
    help(midiBox, "Where notes from a MIDI keyboard or DAW track go: by channel (10 = drums, 1 to 4 = synths), or always to one track.");
    help(songBtn, "SONG: lit, the row of grooves from the SONG page plays. Unlit, the selected groove goes round.");
    help(recBtn, "REC KNOBS: lit, any knob you hold and move while it plays is written into the groove as a movement.");
    for (int i = 0; i < 8; ++i) help(sceneBtn[i], juce::String("Groove ") + kSceneNames[i] + ": one part of your set. The number is its length in bars. While playing, it takes over at the next bar line.");
    static const char* const tabHelp[6] = {"DRUMS: the drum pattern of the selected groove.", "SYNTH: bass lines and melodies of the selected groove.",
      "PEDALS: effects on each track, six in a row.", "MIX: levels, tone and sends of all tracks, with MUTE and SOLO.",
      "SONG: the grooves in a row, and the knob movements inside a groove.", "BROWSE: one example of every style, whole grooves, sounds and drum kits."};
    for (int i = 0; i < 6; ++i) help(tabBtn[i], tabHelp[i]);
    for (int i = 0; i < 16; ++i) help(barBtn[i], "Opens bar " + juce::String(i + 1) + " of this groove for editing.");
    help(loopBtn, "LOOP BAR: lit, only the bar you have open plays, so you can work on it. Unlit, the whole groove plays.");
    help(barAdd, "One more empty bar at the end of this groove."); help(barDel, "Takes the last bar off this groove.");
    help(barDouble, "Twice as long: the new bars repeat what is there."); help(barCopy, "Copies the bar that is open.");
    help(barPaste, "Puts the copied bar here: on DRUMS its drums, on SYNTH the notes of the track that is open.");
    help(browseBtn, "Shows or hides the list of patterns on the right.");
    help(patternList, "Patterns: a click plays one in place of the groove without changing anything; a second click stops it.");
    help(folderBtn, "Choose a folder on your disk. Its MIDI files appear in the list, and on a synth track its WAV recordings too: a recording of one instrument (a bass guitar, say) is read as notes.");
    for (int i = 0; i < 8; ++i) help(putBtn[i], juce::String("Puts the selected pattern into groove ") + kSceneNames[i] + ".");
    help(accentBtn, "ACCENT: lit, the hits or notes you set are loud ones.");
    help(engineBox, "How the track makes its sound: one of seven synths, or Studio, the recordings of real instruments.");
    for (int i = 0; i < 8; ++i) help(padBtn[i], juce::String("Selects ") + kPadNames[i] + " for the sound controls below, and plays it.");
    for (int t = 0; t < ld::kNumTracks; ++t) {
      help(fxTrackBtn[t], juce::String("Shows the pedals of ") + kTrackNames[t] + ".");
      help(muteBtn[t], juce::String("Silences ") + kTrackNames[t] + ", or brings it back.");
      help(soloBtn[t], juce::String("Only ") + kTrackNames[t] + " is heard. A second click brings the others back as they were.");
    }
    help(boardsBtn, "BOARDS: puts a ready-made chain of pedals on this track. UNDO takes it off again.");
    for (int i = 0; i < 3; ++i) {
      help(pedalBox[i], "Which pedal sits in this slot. \"Empty slot\" takes it out.");
      help(pedalOn[i], "Switches the pedal off and on without losing its settings.");
      help(pedalLeft[i], "Moves this pedal one place earlier in the chain."); help(pedalRight[i], "Moves this pedal one place later in the chain.");
      help(*pedalMix[i], "MIX: how much of the pedal you hear against the untouched sound. Half way is parallel processing.");
      help(subBtn[i], "KEEP SUB: everything below about 120 Hz goes round the pedal, clean and in the middle. For kicks and basses.");
      help(syncPedalBtn[i], "SYNC: the pedal's speed or time follows the tempo; its speed knob then picks a note length.");
      for (int k = 0; k < 4; ++k) help(voiceBtn[i][k], "The pedal's character: a different way this kind of pedal is built. The line below says what it is.");
    }
    for (int i = 0; i < 8; ++i) help(songAdd[i], juce::String("Puts groove ") + kSceneNames[i] + " into the song, after the selected block.");
    help(songLeft, "Moves the selected block one place earlier."); help(songRight, "Moves the selected block one place later.");
    help(songRemove, "Takes the selected block out of the song. The groove itself stays."); help(songDup, "Repeats the selected block.");
    help(songPlayBtn, "Lit: the song plays, block after block. The same as SONG at the top.");
    help(songEndBtn, "What happens after the last block when a DAW leads: silence, or the song starts over.");
    help(startDown, "The song begins one bar earlier on your DAW's timeline."); help(startUp, "The song begins one bar later on your DAW's timeline.");
    for (auto& b : laneClear) help(b, "Removes this knob movement from the groove.");
    help(loadBtn, "Loads the selected entry: a groove into the selected groove, a sound onto the open synth, a kit onto the drums.");
    help(list, "Ready-made material. Pick an entry and press LOAD.");

    // the sound editors
    sound.sceneNow = [this] { return scene(); };
    sound.say = [this](const juce::String& text) { message = text; };
    sound.onStudio = [this] { takeStudio(); };
    sound.onPreset = [this](int lib) { loadSound(lib); };
    addChildComponent(sound);
    soundBtn.onClick = [this] { soundView = !soundView; stopListening(); message.clear(); showTab(); };
    addChildComponent(soundBtn);
    help(soundBtn, "EDIT SOUND: swaps the grid for the sound itself: on SYNTH the synth with all its knobs, on DRUMS the pad, a drum built from scratch, and the break machine.");
    listenBtn.onClick = [this] {
      listenOn = !listenOn;
      if (!listenOn) stopListening();
      else if (patternList.getSelectedRow() >= 0) listen(patternList.getSelectedRow());
      else message = "LISTEN is lit: now a click on a pattern plays it in place of the groove. Nothing is changed until you press A to H.";
    };
    addChildComponent(listenBtn);
    help(listenBtn, "LISTEN: lit, a click on a pattern plays it in place of the groove (and starts playback if it stands still). Unlit, a click only selects.");
    // knob movements
    laneAdd.onClick = [this] { showMovementMenu(); };
    addChildComponent(laneAdd);
    help(laneAdd, "Adds a knob movement to this groove by choosing the control from a list. Then draw its curve on the right.");
    static const char* const shapes[5] = {"FLAT", "RISE", "FALL", "HILL", "STEPS"};
    for (int i = 0; i < 5; ++i) {
      shapeBtn[i].setButtonText(shapes[i]);
      shapeBtn[i].onClick = [this, i] { laneShape(i); };
      addChildComponent(shapeBtn[i]);
      help(shapeBtn[i], "Draws this shape over the whole groove for the selected movement. Then change it by hand.");
    }

    // live and guide lie on top of everything
    live.onExit = [this] { setLive(false); };
    live.onGuide = [this] { guide.show(6); };
    addChildComponent(live);
    guide.onClose = [this] { p.guideSeen = true; };
    addChildComponent(guide);
    {                                                           // for screenshots: LOOPMASTER_STYLE="Jazz Swing" sets a style up with its tune, "Jazz Swing:sound" without
      const juce::String want = juce::SystemStats::getEnvironmentVariable("LOOPMASTER_STYLE", "");
      for (size_t i = 0; want.isNotEmpty() && i < p.styles().size(); ++i)
        if (p.styles()[i].name == want.upToFirstOccurrenceOf(":", false, false)) useStyle(int(i), !want.endsWith(":sound"));
      synth = juce::jlimit(0, 3, juce::SystemStats::getEnvironmentVariable("LOOPMASTER_SYNTH", "0").getIntValue());
      pad = juce::jlimit(0, 7, juce::SystemStats::getEnvironmentVariable("LOOPMASTER_PAD", "0").getIntValue());
      libKind = juce::jlimit(0, 3, juce::SystemStats::getEnvironmentVariable("LOOPMASTER_KIND", "0").getIntValue());
    }
    showTab();
    {
      const bool shots = juce::SystemStats::getEnvironmentVariable("LOOPMASTER_TAB", "").isNotEmpty();
      if (juce::SystemStats::getEnvironmentVariable("LOOPMASTER_SOUND", "").isNotEmpty()) {     // for screenshots: the sound editor, on a given synth
        soundView = true;
        const int eng = juce::SystemStats::getEnvironmentVariable("LOOPMASTER_SOUND", "").getIntValue();
        const juce::ScopedLock sl(p.lock());
        if (eng > 0) p.session().setParam(ld::P_SYN_MODE, synth, float(juce::jlimit(0, ld::kNumSynthModes - 1, eng - 1)));
        showTab();
      }
      if (juce::SystemStats::getEnvironmentVariable("LOOPMASTER_LIVE", "").isNotEmpty() || (p.liveMode && !shots)) setLive(true);
      if (juce::SystemStats::getEnvironmentVariable("LOOPMASTER_GUIDE", "").isNotEmpty() || (!p.guideSeen && !shots)) guide.show(live.isVisible() ? 6 : tab);
    }
    startTimerHz(20);
  }

  ~Body() override {
    stopTimer();
    noteUp();
    {
      const juce::ScopedLock sl(p.lock());
      p.session().preview(nullptr);                             // nothing of the editor stays behind in the sound
      p.session().engine().setLoopBar(-1);
      p.touch.pid = -1;
    }
    setLookAndFeel(nullptr);
  }

  int scene() const { return juce::jlimit(0, ld::kNumScenes - 1, int(p.params.getRawParameterValue("scene")->load() + 0.5f)); }

  void nudgeBpm(int by) {
    if (p.hostLeads()) return;
    const juce::ScopedLock sl(p.lock());
    p.session().beginEdit();
    p.session().setParam(ld::P_BPM, 0, juce::jlimit(40.0f, 240.0f, p.session().getParam(ld::P_BPM, 0) + float(by)));
  }

  void openProject() {
    chooser = std::make_unique<juce::FileChooser>("Open a Loop Draft project", juce::File(), "*.ldp");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
      const juce::File f = fc.getResult();
      if (f == juce::File()) return;
      message = p.openProjectFile(f) ? "Opened " + f.getFileName() : f.getFileName() + " is not a Loop Draft project";
      bar = 0;
    });
  }

  void saveProject() {
    chooser = std::make_unique<juce::FileChooser>("Save as a Loop Draft project", juce::File(), "*.ldp");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                         [this](const juce::FileChooser& fc) {
      juce::File f = fc.getResult();
      if (f == juce::File()) return;
      if (!f.hasFileExtension("ldp")) f = f.withFileExtension("ldp");
      message = p.saveProjectFile(f) ? "Saved " + f.getFileName() : "Could not save " + f.getFileName();
    });
  }

  // ---- sounds: the lists behind the two pickers ----
  // A sound of the library onto the open synth, or a kit onto the drums. It is heard as soon as its recordings are there.
  void loadSound(int lib) {
    if (lib < 0 || lib >= int(p.library().size())) return;
    const LibraryEntry& e = p.library()[size_t(lib)];
    const bool kit = e.kind == "drumkit";
    stopListening();
    const juce::String err = p.importLibrary(e, scene(), synth, false);
    if (err.isNotEmpty()) { message = plainName(e.name) + ": " + err; return; }
    message = plainName(e.name) + " is on " + (kit ? "the drums" : kTrackNames[synth + 1]) + ", with its pedals. UNDO brings the old sound back.";
    const juce::ScopedLock sl(p.lock());
    if (kit) p.session().auditionPad(0); else p.session().audition(synth);
  }
  void loadBasic(int preset) {
    const juce::ScopedLock sl(p.lock());
    p.session().applyInstrument(synth, preset);
    p.session().audition(synth);
    message = juce::String(kInstruments[preset]) + " is on " + kTrackNames[synth + 1] + ". EDIT SOUND shows the synth it is made on.";
  }
  void loadMachine(int engine) {
    stopListening();
    const juce::ScopedLock sl(p.lock());
    p.session().chooseKit(engine);
    p.session().auditionPad(0);
    message = juce::String(kKits[engine]) + " is on the drums. Your pattern stays.";
  }
  // The real instruments: the one the track had before, or one that suits it.
  void takeStudio() {
    static const char* const usual[ld::kNumSynths] = {"Finger Bass", "Grand Piano", "Electric Piano", "String Section"};
    int before = 1;
    { const juce::ScopedLock sl(p.lock()); before = int(p.session().project().synths[synth].studio); }
    const ld::StudioInfo* i = before != 1 ? ld::studioInfo(before, false) : nullptr;
    loadSound(p.findEntry("instrument", i ? i->name : usual[synth]));
  }
  void showSoundMenu() {
    const auto& lib = p.library();
    juce::String now;
    { const juce::ScopedLock sl(p.lock()); now = juce::String::fromUTF8(ld::soundName(p.session().project().synths[synth])); }
    juce::PopupMenu m;
    m.setLookAndFeel(&look);
    m.addSectionHeader(juce::String("A sound for ") + kTrackNames[synth + 1]);
    for (int f = 0; f < kNumFamilies; ++f) {
      const auto real = familySounds(lib, f, true), made = familySounds(lib, f, false);
      juce::PopupMenu sub;
      bool here = false;
      const auto list = [&](const std::vector<int>& sounds, const char* title) {
        if (sounds.empty()) return;
        if (!real.empty()) sub.addSectionHeader(title);
        for (int i : sounds) { const bool on = lib[size_t(i)].name == now; here = here || on; sub.addItem(100 + i, plainName(lib[size_t(i)].name), true, on); }
      };
      list(real, "Real instruments"); list(made, "Synths");
      m.addSubMenu(kFamilies[f].label, sub, true, nullptr, here);
    }
    juce::PopupMenu basic;
    for (int i = 1; i < 8; ++i) basic.addItem(i, kInstruments[i], true, now == kInstruments[i]);
    m.addSubMenu("Basic", basic);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&instPick.name), [this](int r) { if (r >= 100) loadSound(r - 100); else if (r > 0) loadBasic(r); });
  }
  // Every sound in the order of the menu, for the arrows.
  void stepSound(int dir) {
    const auto& lib = p.library();
    std::vector<int> all;
    std::vector<int> firstOf(size_t(kNumFamilies), 0);
    for (int f = 0; f < kNumFamilies; ++f) {
      firstOf[size_t(f)] = int(all.size());
      for (bool real : {true, false}) for (int i : familySounds(lib, f, real)) all.push_back(i);
    }
    if (all.empty()) return;
    juce::String now;
    { const juce::ScopedLock sl(p.lock()); now = juce::String::fromUTF8(ld::soundName(p.session().project().synths[synth])); }
    int at = -1;
    for (size_t k = 0; k < all.size(); ++k) if (lib[size_t(all[k])].name == now) at = int(k);
    static const int usual[ld::kNumSynths] = {0, 7, 1, 8};       // a bass, a lead, keys, a pad
    if (at < 0) at = firstOf[size_t(usual[synth])] - (dir > 0 ? 1 : 0);
    const int n = int(all.size());
    loadSound(all[size_t(((at + dir) % n + n) % n)]);
  }
  void showKitMenu() {
    const auto& lib = p.library();
    juce::String now;
    { const juce::ScopedLock sl(p.lock()); now = juce::String::fromUTF8(ld::kitName(p.session().project())); }
    juce::PopupMenu m, more;
    m.setLookAndFeel(&look);
    m.addSectionHeader("Played by a drummer");
    for (int i : kitSounds(lib, true)) m.addItem(100 + i, plainName(lib[size_t(i)].name), true, lib[size_t(i)].name == now);
    m.addSectionHeader("Drum machines");
    for (int i = 0; i < 10; ++i) m.addItem(1 + i, kKits[i], true, now == kKits[i]);
    bool here = false;
    for (int i : kitSounds(lib, false)) {
      juce::PopupMenu::Item it(plainName(lib[size_t(i)].name));
      it.itemID = 100 + i; it.isTicked = lib[size_t(i)].name == now; it.shortcutKeyDescription = lib[size_t(i)].style;
      here = here || it.isTicked;
      more.addItem(it);
    }
    m.addSeparator();
    m.addSubMenu("More kits, by style", more, true, nullptr, here);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&kitPick.name), [this](int r) { if (r >= 100) loadSound(r - 100); else if (r > 0) loadMachine(r - 1); });
  }
  void stepKit(int dir) {
    const auto& lib = p.library();
    juce::String now;
    { const juce::ScopedLock sl(p.lock()); now = juce::String::fromUTF8(ld::kitName(p.session().project())); }
    std::vector<int> all;                                       // -1 .. -10: the drum machines
    int at = -1;
    const auto add = [&](int what, const juce::String& name) { if (name == now) at = int(all.size()); all.push_back(what); };
    for (int i : kitSounds(lib, true)) add(i, lib[size_t(i)].name);
    for (int i = 0; i < 10; ++i) if (i != int(ld::DrumEngine::JungleSlicer)) add(-1 - i, kKits[i]);      // the break machine changes the pattern: only from the menu
    for (int i : kitSounds(lib, false)) add(i, lib[size_t(i)].name);
    const int n = int(all.size());
    if (at < 0) at = dir > 0 ? -1 : 0;
    const int want = all[size_t(((at + dir) % n + n) % n)];
    if (want >= 0) loadSound(want); else loadMachine(-1 - want);
  }

  // ---- styles ----
  void useStyle(int style, bool tune) {
    if (style < 0) return;
    stopListening();
    message = p.applyStyle(style, tune);
    if (tune) { p.setScene(0); bar = 0; }
    showPatternsOf(style);
  }
  void showPatternsOf(int style) {                              // the pattern list goes along with the style
    if (style < 0 || style >= int(p.styles().size())) return;
    if (p.styles()[size_t(style)].genre >= 0) collection = 1 + p.styles()[size_t(style)].genre;
    for (size_t i = 0; i < grooveStyles.size(); ++i) if (grooveStyles[i].style == style) collection = 100 + int(i);
    catFilter = -1; patternsFor = -99;
    if (tab == 0 || tab == 1) showTab();
  }
  void startToListen() {                                        // the transport runs while something is heard, and stops with it
    ld::Engine& e = p.session().engine();
    if (!p.hostPlays() && !e.isPlaying()) { e.play(scene()); previewStartedPlay = true; }
  }
  void listenStyle(int style) {
    const bool again = styles.playing == style;
    stopListening();
    styles.note.clear();
    if (again) return;
    const juce::String err = p.listenStyle(style);
    if (err.isNotEmpty()) { styles.note = err; return; }
    const juce::ScopedLock sl(p.lock());
    startToListen();
    styles.playing = style;
    const StyleEntry& e = p.styles()[size_t(style)];
    styles.note = p.hostLeads() && std::abs(p.shownBpm() - double(e.bpm)) > 0.5
        ? "At your DAW's tempo of " + juce::String(p.shownBpm(), 0) + " BPM; it is made for " + juce::String(e.bpm, 0) + ". Another click stops it."
        : juce::String("This is how it sounds. Nothing in your project has changed. Another click stops it.");
  }
  void listenLibrary() {
    const int row = list.getSelectedRow();
    const bool again = row >= 0 && libPlaying == row;
    stopListening();
    if (again) return;
    if (row < 0 || row >= int(shown.size())) { message = "Pick a groove in the list first."; return; }
    const LibraryEntry& e = p.library()[size_t(shown[size_t(row)])];
    const juce::String err = p.listenGroove(e);
    if (err.isNotEmpty()) { message = err; return; }
    const juce::ScopedLock sl(p.lock());
    startToListen();
    libPlaying = row;
    message = "Listening to " + e.name + " with its own sounds. LOAD puts it into groove " + kSceneNames[scene()] + ".";
    list.repaint();
  }

  // ---- where the patterns come from ----
  int styleOfCollection() const {
    if (collection >= 100) return collection - 100 < int(grooveStyles.size()) ? grooveStyles[size_t(collection - 100)].style : -1;
    if (collection >= 1 && collection <= 10) for (size_t i = 0; i < p.styles().size(); ++i) if (p.styles()[i].genre == collection - 1) return int(i);
    return -1;
  }
  juce::String collectionName() const {
    if (collection >= 100 && collection - 100 < int(grooveStyles.size())) return capital(grooveStyles[size_t(collection - 100)].name);
    if (collection >= 1 && collection <= 10 && styleOfCollection() >= 0) return p.styles()[size_t(styleOfCollection())].name;
    return collection == 11 ? "Starter songs" : (collection == 12 ? "My MIDI files and recordings" : "All grooves of the library");
  }
  void setCollection(int c) {
    collection = c;
    catFilter = -1;
    stopListening();
    message.clear();
    const int st = styleOfCollection();
    if (st >= 0) message = p.styles()[size_t(st)].name + ": " + p.styles()[size_t(st)].about + "  SET UP SOUNDS gives the project its sounds; BUILD SONG also its patterns.";
    else if (collection == 11) message = "Three finished songs. Pick one of its parts, then BUILD SONG puts the whole song into A to D.";
    showTab();
  }
  void stepCollection(int dir) {
    std::vector<int> all;
    for (int i = 0; i < int(grooveStyles.size()); ++i) all.push_back(100 + i);
    for (int i = 1; i <= 12; ++i) all.push_back(i);
    all.push_back(0);
    int at = 0;
    for (size_t k = 0; k < all.size(); ++k) if (all[k] == collection) at = int(k);
    const int n = int(all.size());
    setCollection(all[size_t(((at + dir) % n + n) % n)]);
  }
  void showCollectionMenu() {
    juce::PopupMenu m, techno;
    m.setLookAndFeel(&look);
    m.addSectionHeader("Played by a band");
    for (size_t i = 0; i < grooveStyles.size(); ++i) {
      if (i > 0 && grooveStyles[i - 1].real && !grooveStyles[i].real) m.addSectionHeader("Electronic");
      m.addItem(101 + int(i), capital(grooveStyles[i].name), true, collection == 100 + int(i));
    }
    for (int g = 0; g < 10 && g < int(techno::pack().genres.size()); ++g) {
      const auto& gn = techno::pack().genres[size_t(g)];
      techno.addItem(2 + g, gn.name + "   " + juce::String(juce::roundToInt(gn.bpm)) + " BPM", true, collection == 1 + g);
    }
    m.addSeparator();
    m.addSubMenu("Techno, ten genres", techno, true, nullptr, collection >= 1 && collection <= 10);
    m.addItem(12, "Starter songs (finished)", true, collection == 11);
    m.addItem(1, "All grooves of the library", true, collection == 0);
    m.addItem(13, "My MIDI files and recordings", true, collection == 12);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&collPick.name), [this](int r) { if (r > 0) setCollection(r - 1); });
  }

  void setLive(bool on) {
    stopListening();
    p.liveMode = on;
    live.setBounds(getLocalBounds());
    live.setVisible(on);
    if (on) { live.toFront(true); if (guide.isVisible()) guide.toFront(false); }
    else { p.liveFx(-1, false); showTab(); }
  }

  // ---- pattern browser ----
  // What the list offers depends on the page: drum patterns, or patterns for the synth that is open.
  void rebuildPatterns() {
    const int part = tab == 0 ? 0 : 1 + synth;
    patternsFor = part;
    stopListening();
    patterns.clear();
    const auto& lib = p.library();
    if (collection >= 1 && collection <= 10) {                 // a techno genre: its patterns for this track
      const char* const* cats = part == 0 ? techno::kDrumCats : techno::kSynthCats;
      for (const techno::Pattern& tp : techno::pack().patterns) {
        if (tp.genre != collection - 1 || tp.drum != (part == 0) || (catFilter >= 0 && tp.cat != catFilter)) continue;
        Pattern pt;
        pt.name = tp.title; pt.about = tp.about; pt.off = tp.off; pt.size = tp.size; pt.energy = juce::jlimit(0, 5, tp.energy);
        pt.tag = juce::String(cats[juce::jlimit(0, part == 0 ? 5 : 4, tp.cat)]) + "  -  " + juce::String(tp.bars) + " bars";
        patterns.push_back(pt);
      }
    } else if (collection == 11) {                             // the starter songs, part by part
      for (const techno::Song& so : techno::pack().songs)
        for (size_t i = 0; i < so.scenes.size() && i < 4; ++i) {
          Pattern pt;
          pt.name = so.scenes[i].title; pt.about = so.title; pt.tag = so.title.upToFirstOccurrenceOf("(", false, false).trim();
          pt.off = so.scenes[i].off; pt.size = so.scenes[i].size;
          patterns.push_back(pt);
        }
    }
    if (collection == 0 || (collection >= 100 && collection - 100 < int(grooveStyles.size()))) {      // grooves of the library, part by part
      const bool one = collection >= 100;
      std::vector<int> order;
      for (size_t i = 0; i < lib.size(); ++i) if (lib[i].kind == "groove" && (!one || lib[i].style == grooveStyles[size_t(collection - 100)].name)) order.push_back(int(i));
      std::stable_sort(order.begin(), order.end(), [&lib](int a, int b) {   // the grooves that belong together stay together, the main part first
        const LibraryEntry &x = lib[size_t(a)], &y = lib[size_t(b)];
        if (x.style != y.style) return x.style.compareIgnoreCase(y.style) < 0;
        if (x.set != y.set) return x.set.compareIgnoreCase(y.set) < 0;
        return x.rank < y.rank;
      });
      const auto add = [&](int i, int from) {
        const LibraryEntry& e = lib[size_t(i)];
        Pattern pt;
        pt.name = e.part; pt.lib = i; pt.from = from;
        pt.tag = (e.set.isNotEmpty() ? e.set + "  -  " : juce::String()) + juce::String(e.bars) + (e.bars == 1 ? " bar" : " bars");
        if (from != part) pt.tag << "  -  written for " << kTrackNames[from];
        patterns.push_back(pt);
      };
      for (int i : order) if (lib[size_t(i)].has[part]) add(i, part);
      if (one && part > 0)                                      // within a style the other tracks' lines may fit too
        for (int i : order) for (int f = 1; f <= ld::kNumSynths; ++f) if (f != part && lib[size_t(i)].has[f]) add(i, f);
    }
    const juce::File dir(p.midiFolder);
    if (collection == 12 && p.midiFolder.isNotEmpty() && dir.isDirectory()) {
      juce::Array<juce::File> files = dir.findChildFiles(juce::File::findFiles, true, "*.mid;*.midi");
      files.sort();
      for (int i = 0; i < files.size() && i < 2000; ++i) {
        Pattern pt;
        pt.name = files[i].getFileNameWithoutExtension(); pt.midi = true; pt.file = files[i]; pt.tag = "MIDI file";
        patterns.push_back(pt);
      }
      if (part > 0) {                                           // recordings: one instrument, one note at a time, read as notes
        juce::Array<juce::File> wavs = dir.findChildFiles(juce::File::findFiles, true, "*.wav;*.WAV;*.wave");
        wavs.sort();
        for (int i = 0; i < wavs.size() && i < 500; ++i) {
          Pattern pt;
          pt.name = wavs[i].getFileNameWithoutExtension(); pt.wav = true; pt.file = wavs[i]; pt.tag = "RECORDING  -  becomes notes";
          patterns.push_back(pt);
        }
      }
    }
    patternList.deselectAllRows();
    patternList.updateContent();
    patternList.repaint();
  }

  // The pattern of a row that is a MIDI file or a recording, read from its file if need be. Null if it holds nothing usable.
  std::shared_ptr<ld::Scene> patternScene(int row) {
    if (row < 0 || row >= int(patterns.size())) return {};
    Pattern& pt = patterns[size_t(row)];
    if (pt.wav) {                                               // a recording: its notes depend on the tempo it is read at
      const juce::ScopedLock sl(p.lock());
      const ld::Project& pr = p.session().project();
      if (!pt.scene || pt.wavBpm != pr.bpm) {
        auto sc = std::make_shared<ld::Scene>();
        pt.wavBpm = pr.bpm;
        pt.scene = wavToScene(pt.file, pr, patternsFor, *sc, pt.about) ? sc : nullptr;
      }
      return pt.scene;
    }
    if (!pt.scene && (pt.midi || pt.off >= 0)) {
      auto sc = std::make_shared<ld::Scene>();
      const juce::ScopedLock sl(p.lock());
      if (pt.midi ? midiToScene(pt.file, p.session().project(), patternsFor, *sc) : techno::blockToScene(pt.off, pt.size, p.session().project(), patternsFor, *sc)) pt.scene = sc;
    }
    return pt.scene;
  }

  // A click selects. Only while LISTEN is lit does it also play, so nothing starts on its own.
  void rowClicked(int row) {
    if (listenOn) { listen(row); return; }
    if (row >= 0 && row < int(patterns.size())) {
      if (patterns[size_t(row)].wav) patternScene(row);        // listen to the recording now, so the line below says what was heard
      message = patterns[size_t(row)].name + (patterns[size_t(row)].about.isNotEmpty() ? ": " + patterns[size_t(row)].about : juce::String(" is selected.")) + " LISTEN plays it; A to H puts it into a groove.";
    }
  }

  // Plays the pattern in place of the groove, without changing the project. The same row again stops it.
  void listen(int row) {
    if (row == previewRow || row < 0 || row >= int(patterns.size())) { stopListening(); return; }
    const Pattern& pt = patterns[size_t(row)];
    int bars = 1;
    if (pt.lib >= 0) {
      const LibraryEntry& e = p.library()[size_t(pt.lib)];
      const juce::String err = p.listenPart(e, pt.from, patternsFor, ownSound);
      if (err.isNotEmpty()) { stopListening(); message = pt.name + ": " + err; return; }
      bars = e.bars;
    } else {
      const auto sc = patternScene(row);
      if (!sc) { stopListening(); message = "Nothing in that file that this track could play."; return; }
      p.listenScene(*sc, patternsFor);
      bars = int(sc->bars);
    }
    const juce::ScopedLock sl(p.lock());
    startToListen();
    previewRow = row;
    message = "Listening to " + pt.name + " (" + juce::String(bars) + (bars == 1 ? " bar" : " bars") + "). PUT IN A .. H keeps it; another click stops.";
  }

  void stopListening() {
    const juce::ScopedLock sl(p.lock());
    if (p.session().previewing()) p.session().preview(nullptr);
    if (previewStartedPlay && !p.hostPlays()) p.session().engine().stop();
    previewStartedPlay = false;
    if (previewRow >= 0) { previewRow = -1; message.clear(); patternList.repaint(); }
    if (styles.playing >= 0) { styles.playing = -1; styles.note.clear(); styles.repaint(); }
    if (libPlaying >= 0) { libPlaying = -1; message.clear(); list.repaint(); }
  }

  void putPattern(int target) {
    const int row = patternList.getSelectedRow();
    if (row < 0 || row >= int(patterns.size())) { message = "Pick a pattern in the list first."; return; }
    const Pattern pt = patterns[size_t(row)];
    if (pt.lib >= 0) {
      stopListening();
      if (p.putPart(p.library()[size_t(pt.lib)], target, pt.from, patternsFor, ownSound) <= 0) { message = pt.name + " has nothing for this track."; return; }
    } else {
      const auto sc = patternScene(row);
      if (!sc) { message = "Nothing in that file that this track could play."; return; }
      stopListening();
      const juce::ScopedLock sl(p.lock());
      if (patternsFor == 0) p.session().putDrums(target, sc->drums, sc->bars);
      else p.session().putSynth(target, patternsFor - 1, sc->synth[patternsFor - 1], sc->bars);
    }
    p.setScene(target);
    bar = 0;
    message = pt.name + " is in groove " + kSceneNames[target] + (pt.lib >= 0 && ownSound ? ", with its own sound" : "") + ". UNDO takes it back.";
  }

  // ---- library ----
  static const char* kindName(int k) { return k <= 1 ? "groove" : (k == 2 ? "instrument" : "drumkit"); }

  void fillStyles() {
    juce::StringArray styles;
    for (const auto& e : p.library()) if (e.kind == kindName(libKind) && e.style.isNotEmpty()) styles.addIfNotAlreadyThere(e.style);
    styles.sort(true);
    styleBox.clear(juce::dontSendNotification);
    styleBox.addItem("All styles", 1);
    for (int i = 0; i < styles.size(); ++i) styleBox.addItem(styles[i], i + 2);
    styleBox.setSelectedId(1, juce::dontSendNotification);
  }

  void filterLibrary() {
    shown.clear();
    const juce::String style = styleBox.getSelectedId() > 1 ? styleBox.getText() : juce::String();
    const auto& lib = p.library();
    for (size_t i = 0; i < lib.size(); ++i)
      if (lib[i].kind == kindName(libKind) && (style.isEmpty() || lib[i].style == style)) shown.push_back(int(i));
    std::stable_sort(shown.begin(), shown.end(), [&lib](int a, int b) { return plainName(lib[size_t(a)].name).compareIgnoreCase(plainName(lib[size_t(b)].name)) < 0; });
    list.deselectAllRows();
    list.updateContent();
    list.repaint();
  }

  void loadSelected() {
    const int row = list.getSelectedRow();
    if (row < 0 || row >= int(shown.size())) { message = "Pick an entry in the list first."; return; }
    stopListening();
    const LibraryEntry& e = p.library()[size_t(shown[size_t(row)])];
    if (e.kind != "groove") { loadSound(shown[size_t(row)]); return; }
    const juce::String err = p.importLibrary(e, scene(), synth, tempoBtn.getToggleState());
    message = err.isEmpty() ? e.name + " is in groove " + juce::String(kSceneNames[scene()]) + ", with its drum kit, sounds and pedals. UNDO takes it back." : e.name + ": " + err;
  }

  int getNumRows() override { return int(shown.size()); }
  void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
    if (row < 0 || row >= int(shown.size())) return;
    const LibraryEntry& e = p.library()[size_t(shown[size_t(row)])];
    const bool heard = row == libPlaying;
    if (heard) g.fillAll(col::green.withAlpha(0.85f)); else if (selected) g.fillAll(col::orange.withAlpha(0.85f));
    g.setColour(e.real ? col::orange : col::cyan);
    if (selected || heard) g.setColour(col::ink);
    g.fillRect(3, 4, 3, height - 8);
    g.setColour(selected || heard ? col::ink : col::silk);
    g.setFont(juce::Font(juce::FontOptions(14.0f)));
    g.drawText(plainName(e.name), 14, 0, width - 380, height, juce::Justification::centredLeft, true);
    g.setColour(selected || heard ? col::ink : col::muted);
    if (e.kind == "groove") g.drawText(juce::String(e.bars) + (e.bars == 1 ? " bar" : " bars") + "   " + juce::String(juce::roundToInt(e.bpm)) + " BPM", width - 360, 0, 130, height, juce::Justification::centredLeft, true);
    g.drawText(e.style, width - 220, 0, 212, height, juce::Justification::centredRight, true);
  }
  void listBoxItemClicked(int row, const juce::MouseEvent&) override { if (libPlaying >= 0 && row != libPlaying) listenLibrary(); }   // while listening, a click goes on to the next one
  void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override { loadSelected(); }

  // ---- layout ----
  static constexpr int kSynthBars = 7;
  bool realBars = false;                                        // the bars above the note grid are those of the real instruments
  void barsFor(bool visible) {
    { const juce::ScopedLock sl(p.lock()); realBars = synthFaceOf(p.session(), synth) == kStudioFace; }
    for (int i = 0; i < synthBars.size(); ++i) synthBars[i]->setVisible(visible && (i >= kSynthBars) == realBars);
  }
  void showTab() {
    const bool d = tab == 0, s = tab == 1, f = tab == 2, m = tab == 3, sg = tab == 4, l = tab == 5;
    const bool sv = (d || s) && soundView;                     // the sound editor takes the grid's place
    const bool ed = (d || s) && !sv, br = ed && browse;
    kitPick.setVisible(d); accentBtn.setVisible(ed);
    soundBtn.setVisible(d || s); sound.setVisible(sv); listenBtn.setVisible(br); ownSoundBtn.setVisible(br && (collection == 0 || collection >= 100));
    laneAdd.setVisible(sg); for (auto& b : shapeBtn) b.setVisible(sg);
    for (auto& b : padBtn) b.setVisible(d);
    hardness->setVisible(d);
    for (auto* b : {padVol.get(), padPitch.get(), padDecay.get(), padPan.get()}) b->setVisible(d && !sv);
    for (auto& b : synthBtn) b.setVisible(s);
    addSynthBtn.setVisible(s);
    for (auto* b : {&slideBtn, &chordBtn, &rollDown, &rollUp}) b->setVisible(s && !sv);
    instPick.setVisible(s); engineBox.setVisible(s);
    for (auto& b : lenBtn) b.setVisible(s && !sv);
    barsFor(s && !sv);
    for (auto* b : mixBars) b->setVisible(m);
    for (auto& b : muteBtn) b.setVisible(m);
    for (auto& b : fxTrackBtn) b.setVisible(f);
    for (int i = 0; i < 3; ++i) {
      pedalBox[i].setVisible(f); pedalOn[i].setVisible(f); pedalLeft[i].setVisible(f); pedalRight[i].setVisible(f);
      for (int k = 0; k < 4; ++k) { pedalKnob[i][k]->setVisible(f); voiceBtn[i][k].setVisible(f); }
      pedalMix[i]->setVisible(f); subBtn[i].setVisible(f); syncPedalBtn[i].setVisible(f);
    }
    for (auto& b : kindBtn) b.setVisible(l);
    const bool ls = l && libKind == 0, ll = l && libKind > 0;   // the styles, or one of the lists
    styles.setVisible(ls); for (auto& b : filterBtn) b.setVisible(ls);
    loadBtn.setVisible(ll); tempoBtn.setVisible(ll && libKind == 1); libListenBtn.setVisible(ll && libKind == 1); styleBox.setVisible(ll); list.setVisible(ll);
    for (auto* b : {&barAdd, &barDel, &barDouble, &loopBtn, &browseBtn, &barCopy, &barPaste}) b->setVisible(ed);
    boardsBtn.setVisible(f);
    for (auto& b : soloBtn) b.setVisible(m);
    for (auto* b : {&songDup, &startDown, &startUp}) b->setVisible(sg);
    patternList.setVisible(br); folderBtn.setVisible(br && collection == 12);
    collPick.setVisible(br);
    {
      const bool genre = collection >= 1 && collection <= 10;
      const int n = d ? 7 : 6;
      for (int i = 0; i < 7; ++i) {
        catBtn[i].setVisible(br && genre && i < n);
        catBtn[i].setButtonText(i == 0 ? "ALL" : (d ? techno::kDrumCats[i - 1] : techno::kSynthCats[juce::jmin(4, i - 1)]));
      }
      const bool style = styleOfCollection() >= 0;
      setupBtn.setVisible(br && style); buildBtn.setVisible(br && (style || collection == 11));
    }
    for (auto& b : putBtn) b.setVisible(br);
    for (auto& b : songAdd) b.setVisible(sg);
    for (auto* b : {&songRemove, &songLeft, &songRight, &songEndBtn, &songPlayBtn}) b->setVisible(sg);
    for (auto& b : laneClear) b.setVisible(false);
    if (ed) patternsFor = -99;                                 // the list is made anew for this page
    resized();
    repaint();
  }

  void resized() override {
    live.setBounds(getLocalBounds());
    guide.setBounds(getLocalBounds());
    auto r = getLocalBounds().reduced(10);
    auto top = r.removeFromTop(30);
    top.removeFromLeft(170);                                   // the name, painted
    for (auto* b : {&openBtn, &saveBtn, &undoBtn, &redoBtn}) { b->setBounds(top.removeFromLeft(62)); top.removeFromLeft(4); }
    menuBtn.setBounds(top.removeFromRight(70));
    top.removeFromRight(6);
    midiBox.setBounds(top.removeFromRight(150));
    top.removeFromRight(6);
    syncBtn.setBounds(top.removeFromRight(118));
    r.removeFromTop(8);
    auto row2 = r.removeFromTop(34);
    playBtn.setBounds(row2.removeFromLeft(96)); row2.removeFromLeft(6);
    bpmDown.setBounds(row2.removeFromLeft(30));
    row2.removeFromLeft(84);                                   // the tempo, painted
    bpmUp.setBounds(row2.removeFromLeft(30)); row2.removeFromLeft(14);
#if LOOP_LIVE
    constexpr int kRest = 8 * 3 + 8 + 66 + 8 + 174 + 58;                                                // what else stands in the row: gaps, SONG, LFOS, REC KNOBS, RIG
#else
    constexpr int kRest = 8 * 3 + 8 + 66 + 8 + 174;
#endif
    const int gw = juce::jlimit(38, 50, (row2.getWidth() - kRest) / 8);                                   // a small window has narrower grooves
    for (auto& b : sceneBtn) { b.setBounds(row2.removeFromLeft(gw)); row2.removeFromLeft(3); }
    row2.removeFromLeft(8);
    songBtn.setBounds(row2.removeFromLeft(66));
    recBtn.setBounds(row2.removeFromRight(104));
    row2.removeFromRight(6);
    lfoBtn.setBounds(row2.removeFromRight(64));
#if LOOP_LIVE
    row2.removeFromRight(6);
    rigBtn.setBounds(row2.removeFromRight(52));
#endif
    r.removeFromTop(8);
    auto tabs = r.removeFromTop(30);
    const int tw = (tabs.getWidth() - 20) / 6;
    for (auto& b : tabBtn) { b.setBounds(tabs.removeFromLeft(tw)); tabs.removeFromLeft(4); }
    r.removeFromTop(8);
    r.removeFromBottom(22);                                    // the message line, painted
#if LOOP_LIVE
    if (rigOpen) { rig->setBounds(r.removeFromBottom(60)); r.removeFromBottom(6); }
#endif
    if (lfoOpen) { lfos->setBounds(r.removeFromBottom(60)); r.removeFromBottom(6); }
    pageArea = r;

    if (tab == 0) {
      auto a = r;
      auto line1 = a.removeFromTop(28);
      kitPick.setBounds(line1.removeFromLeft(272)); line1.removeFromLeft(8);
      hardness->setBounds(line1.removeFromLeft(200)); line1.removeFromLeft(8);
      accentBtn.setBounds(line1.removeFromLeft(90));
      soundBtn.setBounds(line1.removeFromRight(120));
      gridArea = {};
      if (soundView) {                                          // pads on the left, their sound on the right
        a.removeFromTop(8);
        auto names = a.removeFromLeft(74);
        const int rh = juce::jmin(44, a.getHeight() / 8);
        for (int i = 0; i < 8; ++i) padBtn[i].setBounds(names.removeFromTop(rh).reduced(0, 2));
        a.removeFromLeft(8);
        sound.setBounds(a);
        return;
      }
      a.removeFromTop(6);
      layoutBars(a.removeFromTop(26));
      a.removeFromTop(8);
      layoutBrowser(a);
      auto bottom = a.removeFromBottom(30);
      const int bw = (bottom.getWidth() - 18) / 4;
      for (auto* b : {padVol.get(), padPitch.get(), padDecay.get(), padPan.get()}) { b->setBounds(bottom.removeFromLeft(bw)); bottom.removeFromLeft(6); }
      a.removeFromBottom(8);
      auto names = a.removeFromLeft(74);
      const int rh = a.getHeight() / 8;
      for (int i = 0; i < 8; ++i) padBtn[i].setBounds(names.removeFromTop(rh).reduced(0, 2));
      a.removeFromLeft(6);
      gridArea = a.withHeight(rh * 8);
    } else if (tab == 1) {
      auto a = r;
      auto line1 = a.removeFromTop(28);
      soundBtn.setBounds(line1.removeFromRight(112)); line1.removeFromRight(8);
      const int nTracks = juce::jlimit(2, ld::kNumSynths, int(p.session().project().activeSynths));
      for (int i = 0; i < 4; ++i) { if (i < nTracks) { synthBtn[i].setBounds(line1.removeFromLeft(LOOP_LIVE ? 74 : 62)); line1.removeFromLeft(4); } }
      if (nTracks < ld::kNumSynths) { addSynthBtn.setBounds(line1.removeFromLeft(72)); line1.removeFromLeft(4); }
      tracksShown = nTracks;
      line1.removeFromLeft(6);
      engineBox.setBounds(line1.removeFromRight(118)); line1.removeFromRight(6);
      instPick.setBounds(line1.removeFromLeft(juce::jmin(340, line1.getWidth())));
      rollArea = {};
      if (soundView) { a.removeFromTop(8); sound.setBounds(a); return; }
      a.removeFromTop(6);
      const int cols = 7, rows = 1, bh = 26;
      auto bars = a.removeFromTop(rows * (bh + 4));
      const int cw = (bars.getWidth() - (cols - 1) * 4) / cols;
      for (int i = 0; i < synthBars.size(); ++i) synthBars[i]->setBounds(bars.getX() + (i % cols) * (cw + 4), bars.getY(), cw, bh);
      a.removeFromTop(4);
      auto line2 = a.removeFromTop(28);
      accentBtn.setBounds(line2.removeFromLeft(84)); line2.removeFromLeft(4);
      slideBtn.setBounds(line2.removeFromLeft(70)); line2.removeFromLeft(4);
      chordBtn.setBounds(line2.removeFromLeft(70)); line2.removeFromLeft(10);
      rollDown.setBounds(line2.removeFromLeft(70)); line2.removeFromLeft(4);
      rollUp.setBounds(line2.removeFromLeft(70)); line2.removeFromLeft(10);
      lenArea = line2.removeFromLeft(52);                       // "LENGTH", painted
      for (auto& b : lenBtn) { b.setBounds(line2.removeFromLeft(&b == &lenBtn[4] ? 58 : 46)); line2.removeFromLeft(2); }
      a.removeFromTop(6);
      layoutBars(a.removeFromTop(26));
      a.removeFromTop(6);
      layoutBrowser(a);
      rollArea = a;
    } else if (tab == 2) {
      auto a = r;
      auto line1 = a.removeFromTop(28);
      for (auto& b : fxTrackBtn) { b.setBounds(line1.removeFromLeft(86)); line1.removeFromLeft(4); }
      boardsBtn.setBounds(line1.removeFromRight(110));
      a.removeFromTop(8);
      auto chips = a.removeFromTop(30);                         // the whole board: six slots in the order the sound takes
      chips.removeFromLeft(86); chips.removeFromRight(86);      // "IN" and "MIXER", painted
      const int chw = chips.getWidth() / ld::kFxSlots;
      for (int i = 0; i < ld::kFxSlots; ++i) chipArea[i] = chips.removeFromLeft(chw).reduced(3, 0);
      a.removeFromTop(10);
      const int gap = 26, pw = juce::jmin(300, (a.getWidth() - 2 * gap) / 3), ph = juce::jmin(a.getHeight(), 430);
      const int x0 = a.getX() + (a.getWidth() - (3 * pw + 2 * gap)) / 2;
      for (int i = 0; i < 3; ++i) {
        pedalArea[i] = juce::Rectangle<int>(x0 + i * (pw + gap), a.getY(), pw, ph);
        auto c = pedalArea[i].reduced(14, 12);
        c.removeFromTop(44);                                    // name and light, painted
        traceArea[i] = c.removeFromTop(juce::jmax(30, ph / 9)); c.removeFromTop(10);
        auto knobs = c.removeFromTop(juce::jmin(84, c.getWidth() / 4 + 16));
        const int kw = knobs.getWidth() / 4;
        for (int k = 0; k < 4; ++k) pedalKnob[i][k]->setBounds(knobs.removeFromLeft(kw).reduced(2, 0));
        c.removeFromTop(8);
        auto voices = c.removeFromTop(24);
        const int vw = voices.getWidth() / 4;
        for (int k = 0; k < 4; ++k) voiceBtn[i][k].setBounds(voices.removeFromLeft(vw).reduced(1, 0));
        aboutArea[i] = c.removeFromTop(32);
        c.removeFromTop(4);
        auto extra = c.removeFromTop(24);          // what a pedal for the studio has on top: dry/wet, the lows left alone, in time
        syncPedalBtn[i].setBounds(extra.removeFromRight(52)); extra.removeFromRight(3);
        subBtn[i].setBounds(extra.removeFromRight(76)); extra.removeFromRight(4);
        pedalMix[i]->setBounds(extra);
        auto foot = c.removeFromBottom(44);
        pedalLeft[i].setBounds(foot.removeFromLeft(36).reduced(0, 8));
        pedalRight[i].setBounds(foot.removeFromRight(36).reduced(0, 8));
        pedalOn[i].setBounds(foot.reduced(12, 0));
        c.removeFromBottom(8);
        pedalBox[i].setBounds(c.removeFromBottom(26));
      }
    } else if (tab == 3) {
      auto a = r;
      a.removeFromTop(26);                                      // the track names, painted
      const int cw = (a.getWidth() - 5 * 8) / 6;
      for (int t = 0; t < 5; ++t) {
        auto c = juce::Rectangle<int>(a.getX() + t * (cw + 8), a.getY(), cw, a.getHeight());
        for (int k = 0; k < 6; ++k) { mixBars[t * 6 + k]->setBounds(c.removeFromTop(30)); c.removeFromTop(6); }
        auto ms = c.removeFromTop(30);
        soloBtn[t].setBounds(ms.removeFromRight(ms.getWidth() / 2 - 2));
        ms.removeFromRight(4);
        muteBtn[t].setBounds(ms);
      }
      auto c = juce::Rectangle<int>(a.getX() + 5 * (cw + 8), a.getY(), cw, a.getHeight());
      for (int k = 0; k < 3; ++k) { mixBars[30 + k]->setBounds(c.removeFromTop(30)); c.removeFromTop(6); }
    } else if (tab == 4) {
      auto a = r;
      auto line1 = a.removeFromTop(28);
      line1.removeFromLeft(44);                                 // "ADD", painted
      for (auto& b : songAdd) { b.setBounds(line1.removeFromLeft(36)); line1.removeFromLeft(3); }
      line1.removeFromLeft(8);
      songLeft.setBounds(line1.removeFromLeft(32)); line1.removeFromLeft(3);
      songRight.setBounds(line1.removeFromLeft(32)); line1.removeFromLeft(6);
      songDup.setBounds(line1.removeFromLeft(46)); line1.removeFromLeft(3);
      songRemove.setBounds(line1.removeFromLeft(74)); line1.removeFromLeft(10);
      songEndBtn.setBounds(line1.removeFromRight(190)); line1.removeFromRight(6);
      songPlayBtn.setBounds(line1.removeFromRight(124)); line1.removeFromRight(8);
      startUp.setBounds(line1.removeFromRight(26)); startArea = line1.removeFromRight(juce::jmin(118, juce::jmax(60, line1.getWidth() - 28)));
      startDown.setBounds(line1.removeFromRight(26));
      a.removeFromTop(8);
      auto lanes = a.removeFromBottom(juce::jmax(236, a.getHeight() * 60 / 100));     // most of the page: the curve needs room
      a.removeFromBottom(10);
      songArea = a;
      laneTitle = lanes.removeFromTop(22);
      auto left = lanes.removeFromLeft(juce::jlimit(220, 280, lanes.getWidth() / 4));
      lanes.removeFromLeft(10);
      laneAdd.setBounds(left.removeFromBottom(26));
      left.removeFromBottom(6);
      const int rowH = juce::jlimit(18, 26, left.getHeight() / ld::kSceneLanes);
      for (int i = 0; i < ld::kSceneLanes; ++i) {               // the list: a click opens a movement in the editor
        auto row = left.removeFromTop(rowH).reduced(0, 1);
        laneClear[i].setBounds(row.removeFromRight(54));
        row.removeFromRight(4);
        laneArea[i] = row;
      }
      auto tools = lanes.removeFromTop(24);
      for (auto& b : shapeBtn) { b.setBounds(tools.removeFromLeft(64)); tools.removeFromLeft(4); }
      lanes.removeFromTop(6);
      laneEdit = lanes;
    } else {
      auto a = r;
      auto line1 = a.removeFromTop(28);
      for (auto& b : kindBtn) { b.setBounds(line1.removeFromLeft(122)); line1.removeFromLeft(4); }
      line1.removeFromLeft(10);
      styleBox.setBounds(line1.withWidth(juce::jmin(260, line1.getWidth())));
      for (int i = 2; i >= 0; --i) { filterBtn[i].setBounds(line1.removeFromRight(i == 0 ? 62 : 120)); line1.removeFromRight(4); }
      a.removeFromTop(8);
      styles.setBounds(a);
      auto bottom = a.removeFromBottom(30);
      loadBtn.setBounds(bottom.removeFromLeft(220)); bottom.removeFromLeft(8);
      libListenBtn.setBounds(bottom.removeFromLeft(120)); bottom.removeFromLeft(8);
      tempoBtn.setBounds(bottom.removeFromLeft(220));
      a.removeFromBottom(8);
      list.setBounds(a);
    }
  }

  // The bar line of the two editors: which bar is open, LOOP BAR, and the buttons that make the groove longer.
  void layoutBars(juce::Rectangle<int> area) {
    browseBtn.setBounds(area.removeFromRight(96)); area.removeFromRight(8);
    barPaste.setBounds(area.removeFromRight(54)); area.removeFromRight(3);
    barCopy.setBounds(area.removeFromRight(50)); area.removeFromRight(8);
    barDouble.setBounds(area.removeFromRight(36)); area.removeFromRight(3);
    barAdd.setBounds(area.removeFromRight(56)); area.removeFromRight(3);
    barDel.setBounds(area.removeFromRight(56)); area.removeFromRight(8);
    loopBtn.setBounds(area.removeFromLeft(86)); area.removeFromLeft(8);
    const int bw = juce::jlimit(18, 40, (area.getWidth() - 16 * 2) / 16);
    for (auto& b : barBtn) { b.setBounds(area.removeFromLeft(bw)); area.removeFromLeft(2); }
  }
  // Takes the browser's column off the right of an editor.
  void layoutBrowser(juce::Rectangle<int>& a) {
    browseArea = {};
    if (!browse) return;
    auto col = a.removeFromRight(juce::jlimit(220, 300, a.getWidth() * 3 / 10));
    a.removeFromRight(10);
    browseArea = col;
    col.removeFromTop(20);                                      // the title, painted
    collPick.setBounds(col.removeFromTop(26));
    col.removeFromTop(4);
    if (catBtn[0].isVisible()) {                                // the parts of a song, or the roles: two rows of small buttons
      const int n = tab == 0 ? 7 : 6, perRow = tab == 0 ? 4 : 3;
      for (int row = 0; row * perRow < n; ++row) {
        auto line = col.removeFromTop(22);
        const int cw = (line.getWidth() - (perRow - 1) * 2) / perRow;
        for (int i = row * perRow; i < juce::jmin(n, (row + 1) * perRow); ++i) { catBtn[i].setBounds(line.removeFromLeft(cw)); line.removeFromLeft(2); }
        col.removeFromTop(2);
      }
      col.removeFromTop(2);
    }
    {
      auto line = col.removeFromTop(24);
      if (ownSoundBtn.isVisible()) { ownSoundBtn.setBounds(line.removeFromRight(line.getWidth() * 55 / 100)); line.removeFromRight(4); }
      listenBtn.setBounds(line);
    }
    col.removeFromTop(4);
    auto put = col.removeFromBottom(26);
    const int pw = (put.getWidth() - 7 * 2) / 8;
    for (auto& b : putBtn) { b.setBounds(put.removeFromLeft(pw)); put.removeFromLeft(2); }
    col.removeFromBottom(18);                                   // "PUT IN", painted
    if (folderBtn.isVisible() || buildBtn.isVisible()) {
      auto line = col.removeFromBottom(24);
      folderBtn.setBounds(line);
      if (setupBtn.isVisible()) { setupBtn.setBounds(line.removeFromLeft(line.getWidth() / 2 - 2)); line.removeFromLeft(4); }
      buildBtn.setBounds(line);
      col.removeFromBottom(6);
    }
    patternList.setBounds(col);
  }

  // ---- drawing ----
  void paint(juce::Graphics& g) override {
    g.fillAll(col::chassis);
    g.setFont(juce::Font(juce::FontOptions(21.0f, juce::Font::bold)));
    g.setColour(col::silk);
    g.drawText("LOOP", 10, 10, 60, 30, juce::Justification::centredLeft);
    g.setColour(col::orange);
    g.drawText(LOOP_LIVE ? "LIVE" : "MASTER", 66, 10, 100, 30, juce::Justification::centredLeft);

    // tempo
    const auto tempoBox = juce::Rectangle<int>(bpmDown.getRight() + 4, bpmDown.getY(), 76, bpmDown.getHeight());
    g.setColour(juce::Colours::black);
    g.fillRoundedRectangle(tempoBox.toFloat(), 4.0f);
    g.setColour(col::red);
    g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    g.drawText(juce::String(p.shownBpm(), 1), tempoBox, juce::Justification::centred);

    g.setFont(juce::Font(juce::FontOptions(13.0f)));
    g.setColour(loading ? col::cyan : hover.isNotEmpty() ? col::silk : (message.isNotEmpty() ? col::yellow : col::muted));
    const juce::String hint = loading ? juce::String("Loading the recordings...") : hover.isNotEmpty() ? hover : message.isNotEmpty() ? message
        : ((tab == 0 || tab == 1) && soundView ? "EDIT SOUND is lit: this is the sound itself. Unlight it to get the grid back."
        : ((tab == 0 || tab == 1) && loopBar && !p.songMode() ? "LOOP BAR is lit: only the bar you have open plays. Unlight it to hear the whole groove."
        : (p.hostPlays() ? "The host leads: its play button, position and tempo."
           : (p.hostLeads() ? "The host stands still. PLAY here plays at the host's tempo; the host's own play button takes over."
                            : "Own transport. Start your host's playback, or press PLAY."))));
    g.drawText(hint, getLocalBounds().reduced(10).removeFromBottom(18), juce::Justification::centredLeft, true);

    const juce::ScopedLock sl(p.lock());
    if (tab == 0 && !soundView) paintGrid(g);
    else if (tab == 1 && !soundView) paintRoll(g);
    else if (tab == 2) paintPedals(g);
    else if (tab == 3) paintMixNames(g);
    else if (tab == 4) paintSong(g);
    if ((tab == 0 || tab == 1) && browse && !soundView) paintBrowser(g);
  }

  int stepInScene() const {
    const ld::Engine& e = p.session().engine();
    return e.isPlaying() && e.currentScene() == scene() ? e.currentStep() : -1;
  }

  void paintGrid(juce::Graphics& g) {
    const ld::Scene& sc = p.session().project().scenes[scene()];
    const int playing = stepInScene();
    const float cw = float(gridArea.getWidth()) / 16.0f, ch = float(gridArea.getHeight()) / 8.0f;
    for (int row = 0; row < 8; ++row) {
      for (int c = 0; c < 16; ++c) {
        const int st = bar * 16 + c;
        const int v = sc.drums.steps[row][st];
        juce::Rectangle<float> cell(float(gridArea.getX()) + float(c) * cw, float(gridArea.getY()) + float(row) * ch, cw, ch);
        cell = cell.reduced(2.0f);
        juce::Colour fill = (c / 4) % 2 == 0 ? col::recess : col::recess.brighter(0.06f);
        if (v >= 3) fill = col::cyan;
        else if (v == 2) fill = col::pads[row];
        else if (v == 1) fill = col::pads[row].withAlpha(0.6f);
        g.setColour(fill);
        g.fillRoundedRectangle(cell, 3.0f);
        g.setColour(st == playing ? col::green : (v == 2 ? juce::Colours::white : col::line));
        g.drawRoundedRectangle(cell, 3.0f, st == playing ? 2.0f : 1.0f);
        if (v >= 3) {
          g.setColour(col::ink);
          g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
          g.drawText(juce::String(v - 1) + "x", cell.toNearestInt(), juce::Justification::centred);
        }
      }
    }
  }

  void paintRoll(juce::Graphics& g) {
    const ld::Project& pr = p.session().project();
    const ld::SynthPattern& pat = pr.scenes[scene()].synth[synth];
    const int playing = stepInScene();
    const int labelW = 46;
    const float cw = float(rollArea.getWidth() - labelW) / 16.0f, ch = float(rollArea.getHeight()) / float(kRollRows);
    const int oct = int(pr.synths[synth].octaveShift);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    for (int row = 0; row < kRollRows; ++row) {
      const int deg = rollBase + (kRollRows - 1 - row);
      const float y = float(rollArea.getY()) + float(row) * ch;
      const bool root = ((deg % 7) + 7) % 7 == 0;
      g.setColour(root ? col::silk : col::muted);
      g.drawText(noteName(ld::degreeToMidi(pr, oct, deg)), rollArea.getX(), int(y), labelW - 6, int(ch), juce::Justification::centredRight);
      for (int c = 0; c < 16; ++c) {
        juce::Rectangle<float> cell(float(rollArea.getX() + labelW) + float(c) * cw, y, cw, ch);
        cell = cell.reduced(1.5f);
        g.setColour(root ? col::recess.brighter(0.10f) : ((c / 4) % 2 == 0 ? col::recess : col::recess.brighter(0.05f)));
        g.fillRoundedRectangle(cell, 2.0f);
        if (bar * 16 + c == playing) { g.setColour(col::green.withAlpha(0.25f)); g.fillRoundedRectangle(cell, 2.0f); }
      }
    }
    g.setColour(col::muted);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("LENGTH", lenArea, juce::Justification::centredLeft, false);
    const int count = juce::jmin(int(pat.count), ld::kMaxNotes);
    for (int k = 0; k < count; ++k) {
      const ld::Note& n = pat.notes[k];
      const int row = kRollRows - 1 - (int(n.degree) - rollBase);
      const int c0 = int(n.step) - bar * 16;
      if (row < 0 || row >= kRollRows || c0 + int(n.len) <= 0 || c0 >= 16) continue;
      const int a = juce::jmax(0, c0), b = juce::jmin(16, c0 + juce::jmax(1, int(n.len)));
      juce::Rectangle<float> cell(float(rollArea.getX() + labelW) + float(a) * cw, float(rollArea.getY()) + float(row) * ch, float(b - a) * cw, ch);
      cell = cell.reduced(1.5f);
      g.setColour(n.vel >= 2 ? col::synths[synth] : col::synths[synth].withAlpha(0.7f));
      g.fillRoundedRectangle(cell, 2.0f);
      if (n.vel >= 2) { g.setColour(juce::Colours::white); g.drawRoundedRectangle(cell, 2.0f, 1.0f); }
      if (n.flags & ld::kNoteSlide) { g.setColour(col::yellow); g.fillRect(cell.removeFromLeft(4.0f)); }
      if (c0 + int(n.len) <= 16) {                              // its end, to take hold of
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRect(cell.getRight() - 4.0f, cell.getY() + 3.0f, 1.5f, juce::jmax(2.0f, cell.getHeight() - 6.0f));
      }
    }
  }

  void toggleFlag(int slot, int flag) {
    const juce::ScopedLock sl(p.lock());
    p.session().setFxFlags(fxTrack, slot, int(p.session().project().fx[fxTrack].slots[slot].flags) ^ flag);
  }
  // The order of the pedals is the order the sound runs through them.
  void swapPedals(int a, int b) {
    if (a < 0 || b < 0 || a >= ld::kFxSlots || b >= ld::kFxSlots) return;
    const juce::ScopedLock sl(p.lock());
    const ld::FxSlot sa = p.session().project().fx[fxTrack].slots[a], sb = p.session().project().fx[fxTrack].slots[b];
    p.session().setFxSlotFull(fxTrack, a, sb);                                                 // one undo step for both
    p.session().setFxSlotFull(fxTrack, b, sa, false);
    pedalPage = b / 3;                                         // follow the pedal
  }

  void paintPedals(juce::Graphics& g) {
    const ld::TrackFx& fx = p.session().project().fx[fxTrack];
    // the whole board, small: the path of the sound through all six slots
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(col::muted);
    g.drawText(juce::String(kTrackNames[fxTrack]).toUpperCase() + " IN", chipArea[0].getX() - 89, chipArea[0].getY(), 80, chipArea[0].getHeight(), juce::Justification::centredLeft);
    g.drawText("MIXER", chipArea[ld::kFxSlots - 1].getRight() + 9, chipArea[0].getY(), 80, chipArea[0].getHeight(), juce::Justification::centredRight);
    for (int i = 0; i < ld::kFxSlots; ++i) {
      const ld::FxSlot& sl = fx.slots[i];
      const PedalSpec* sp = pedalSpec(int(sl.type));
      const auto chip = chipArea[i].toFloat();
      g.setColour(col::line);
      g.fillRect(chip.getX() - 6.0f, chip.getCentreY() - 1.5f, 6.0f, 3.0f);
      if (i == ld::kFxSlots - 1) g.fillRect(chip.getRight(), chip.getCentreY() - 1.5f, 6.0f, 3.0f);
      g.setColour(sp ? juce::Colour(sp->top).withMultipliedSaturation(sl.bypass ? 0.35f : 1.0f).withMultipliedBrightness(sl.bypass ? 0.6f : 1.0f) : col::recess);
      g.fillRoundedRectangle(chip, 5.0f);
      const bool shown = i / 3 == pedalPage;
      g.setColour(shown ? col::silk : col::line);
      g.drawRoundedRectangle(chip.reduced(0.5f), 5.0f, shown ? 2.0f : 1.0f);
      g.setColour(sp ? (sp->lightInk ? juce::Colour(0xfff7f7f7) : juce::Colour(0xff1a1408)) : col::muted);
      g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
      g.drawText(juce::String(i + 1) + "  " + (sp ? juce::String(sp->name).toUpperCase() : juce::String("EMPTY")), chipArea[i].reduced(6, 0), juce::Justification::centredLeft, true);
    }
    for (int i = 0; i < 3; ++i) {
      const auto box = pedalArea[i].toFloat();
      const ld::FxSlot& sl = fx.slots[slotOf(i)];
      const PedalSpec* sp = pedalSpec(int(sl.type));
      if (i < 2) {                                           // the cable to the next one
        g.setColour(col::line);
        const float cy = box.getCentreY();
        g.fillRect(box.getRight(), cy - 2.0f, float(pedalArea[i + 1].getX()) - box.getRight(), 4.0f);
      }
      if (!sp) {
        g.setColour(col::recess);
        g.fillRoundedRectangle(box, 12.0f);
        g.setColour(col::line);
        g.drawRoundedRectangle(box.reduced(1.0f), 12.0f, 1.5f);
        g.setColour(col::muted);
        g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        g.drawText("SLOT " + juce::String(slotOf(i) + 1), pedalArea[i].withHeight(74), juce::Justification::centred);
        continue;
      }
      const juce::Colour top(sp->top), bottom(sp->bottom);
      const bool digital = kFxEra[juce::jlimit(0, ld::kNumFxTypes - 1, sp->type)] == 1;
      const float rnd = digital ? 4.0f : 12.0f;
      g.setGradientFill(juce::ColourGradient(top, box.getX(), box.getY(), bottom, box.getX(), box.getBottom(), false));
      g.fillRoundedRectangle(box, rnd);
      g.setColour(juce::Colours::black.withAlpha(0.45f));
      g.drawRoundedRectangle(box.reduced(1.0f), rnd, 2.0f);
      const juce::Colour ink = sp->lightInk ? juce::Colour(0xfff7f7f7) : juce::Colour(0xff1a1408);
      if (digital) {                                            // a flat box: fine grooves across the top, a label strip, no screws
        g.setColour(juce::Colours::black.withAlpha(0.16f));
        for (float y = box.getY() + 6.0f; y < box.getY() + 44.0f; y += 3.0f) g.fillRect(box.getX() + 6.0f, y, box.getWidth() - 12.0f, 1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRect(box.getX() + 2.0f, box.getBottom() - 52.0f, box.getWidth() - 4.0f, 1.5f);
      } else {
        g.setColour(juce::Colours::white.withAlpha(0.18f));     // the edge catches the light
        g.drawRoundedRectangle(box.reduced(4.0f), 9.0f, 1.0f);
        juce::Random wear(sp->type * 7919);                     // paint worn off along the edges, the same every time
        g.setColour(juce::Colour(0xffc9ccd1).withAlpha(0.35f));
        for (int n = 0; n < 16; ++n) {
          const bool side = wear.nextBool();
          const float u = wear.nextFloat(), len = 4.0f + wear.nextFloat() * 14.0f;
          if (side) g.fillRect(wear.nextBool() ? box.getX() + 1.5f : box.getRight() - 3.0f, box.getY() + 14.0f + u * (box.getHeight() - 40.0f), 1.5f, len);
          else g.fillRect(box.getX() + 14.0f + u * (box.getWidth() - 40.0f), wear.nextBool() ? box.getY() + 1.5f : box.getBottom() - 3.0f, len, 1.5f);
        }
      }
      g.setColour(ink.withAlpha(0.6f));
      g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
      g.drawText(juce::String(digital ? "DIGITAL  " : "ANALOG  ") + kFxYear[juce::jlimit(0, ld::kNumFxTypes - 1, sp->type)], pedalArea[i].getX() + 22, pedalArea[i].getY() + 35,
                 pedalArea[i].getWidth() - 66, 14, juce::Justification::centredRight, false);
      for (int corner = 0; corner < 4 && !digital; ++corner) {  // four screws
        const float sx = corner % 2 ? box.getRight() - 11.0f : box.getX() + 11.0f, sy = corner / 2 ? box.getBottom() - 11.0f : box.getY() + 11.0f;
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.fillEllipse(sx - 3.5f, sy - 3.5f, 7.0f, 7.0f);
        g.setColour(juce::Colour(0xffb9bcc2));
        g.fillEllipse(sx - 2.6f, sy - 2.6f, 5.2f, 5.2f);
        g.setColour(juce::Colour(0xff4a4d52));
        g.drawLine(sx - 1.8f, sy - 1.8f, sx + 1.8f, sy + 1.8f, 1.0f);
      }
      g.setColour(ink);
      g.setFont(juce::Font(juce::FontOptions(19.0f, juce::Font::bold)));
      g.drawText(juce::String(sp->name).toUpperCase(), pedalArea[i].getX() + 22, pedalArea[i].getY() + 12, pedalArea[i].getWidth() - 100, 24, juce::Justification::centredLeft, true);
      g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
      g.setColour(ink.withAlpha(0.7f));
      g.drawText("LM-" + juce::String(sp->type).paddedLeft('0', 2) + "  " + sp->code, pedalArea[i].getX() + 22, pedalArea[i].getY() + 35, pedalArea[i].getWidth() - 100, 14, juce::Justification::centredLeft, true);
      // the light
      const juce::Rectangle<float> led(box.getRight() - 42.0f, box.getY() + 18.0f, 14.0f, 14.0f);
      g.setColour(juce::Colours::black.withAlpha(0.6f));
      g.fillEllipse(led.expanded(2.5f));
      if (!sl.bypass) { g.setColour(col::red.withAlpha(0.35f)); g.fillEllipse(led.expanded(6.0f)); }
      g.setColour(sl.bypass ? juce::Colour(0xff4a1a1a) : col::red.brighter(0.4f));
      g.fillEllipse(led);
      // the scope: what this pedal does to a wave
      // The display follows the knobs and the character; a pedal that is off shows the wave going through untouched.
      const auto tr = traceArea[i].toFloat();
      const float secs = float(std::fmod(juce::Time::getMillisecondCounterHiRes() * 0.001, 3600.0));
      const float amt = sl.bypass ? 0.0f : sl.amount, mixNow = sl.bypass ? 0.0f : sl.mix;
      const int n = int(tr.getWidth()) - 12;
      const auto at = [&](int px) { return juce::jlimit(-1.0f, 1.0f, pedalScope(sp->type, int(sl.voice), amt, sl.rate, sl.p3, mixNow, float(px) / float(n), secs)); };
      if (digital) {                                            // an LCD: dark squares on a lit pane
        const juce::Colour pane = top.withMultipliedSaturation(0.35f).withBrightness(sl.bypass ? 0.5f : 0.78f);
        g.setColour(pane);
        g.fillRect(tr);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawRect(tr, 1.5f);
        g.setColour(juce::Colour(0xff10160f).withAlpha(0.88f));
        const float half = tr.getHeight() * 0.5f - 4.0f;
        for (int px = 0; px <= n; px += 3) {
          const float v = at(px), q = std::round(v * half / 3.0f) * 3.0f;
          g.fillRect(tr.getX() + 6.0f + float(px), tr.getCentreY() - juce::jmax(q, 0.0f) - 1.0f, 2.0f, std::fabs(q) + 2.0f);
        }
      } else {                                                  // a small tube scope: a glowing line behind round glass
        g.setColour(juce::Colour(0xff0d0f10));
        g.fillRoundedRectangle(tr, 9.0f);
        g.setColour(juce::Colour(0xff4a4640));
        g.drawRoundedRectangle(tr.reduced(0.5f), 9.0f, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.07f));
        g.drawHorizontalLine(int(tr.getCentreY()), tr.getX() + 6.0f, tr.getRight() - 6.0f);
        juce::Path wave;
        for (int px = 0; px <= n; ++px) {
          const float wx = tr.getX() + 6.0f + float(px), wy = tr.getCentreY() - at(px) * (tr.getHeight() * 0.5f - 5.0f);
          if (px == 0) wave.startNewSubPath(wx, wy); else wave.lineTo(wx, wy);
        }
        const juce::Colour beam = sl.bypass ? top.withMultipliedSaturation(0.3f).withAlpha(0.5f) : top.brighter(0.5f);
        g.setColour(beam.withAlpha(0.25f));
        g.strokePath(wave, juce::PathStrokeType(5.0f));
        g.setColour(beam);
        g.strokePath(wave, juce::PathStrokeType(1.8f));
      }
      // what the chosen character is
      g.setColour(ink.withAlpha(0.85f));
      g.setFont(juce::Font(juce::FontOptions(11.5f)));
      const int voice = juce::jlimit(0, 3, int(sl.voice));
      if (sp->about[voice]) g.drawFittedText(sp->about[voice], aboutArea[i].reduced(2, 2), juce::Justification::centred, 2);
    }
  }

  void paintBrowser(juce::Graphics& g) {
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(col::muted);
    const juce::String who = tab == 0 ? "DRUM" : juce::String(kTrackNames[synth + 1]).toUpperCase();
    g.drawText(who + " PATTERNS", browseArea.withHeight(18), juce::Justification::centredLeft, true);
    g.drawText("PUT IN GROOVE", browseArea.getX(), putBtn[0].getY() - 18, browseArea.getWidth(), 16, juce::Justification::centredLeft, true);
  }

  // What a lane moves, in words.
  juce::String laneName(const ld::SceneLane& ln) const {
    const ld::Project& pr = p.session().project();
    int slot, knob;
    if (ld::fxSlotParam(ln.paramId, slot, knob)) {
      const int t = juce::jlimit(0, ld::kNumTracks - 1, int(ln.index));
      const ld::FxSlot& sl = pr.fx[t].slots[slot];
      const PedalSpec* sp = pedalSpec(int(sl.type));
      const juce::String what = sp ? juce::String(sp->name) + " " + knobName(*sp, juce::jlimit(0, 3, int(sl.voice)), knob) : "Slot " + juce::String(slot + 1);
      return juce::String(kTrackNames[t]) + ": " + what;
    }
    for (const auto& a : kAutoParams)
      if (a.pid == ln.paramId) return juce::String(kTrackNames[juce::jlimit(0, ld::kNumTracks - 1, ld::isSynthParam(ln.paramId) ? 1 + int(ln.index) : int(ln.index))]) + ": " + a.name;
    return "?";
  }

  void paintSong(juce::Graphics& g) {
    const ld::Project& pr = p.session().project();
    const ld::Engine& e = p.session().engine();
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(col::muted);
    g.drawText("ADD", songAdd[0].getX() - 44, songAdd[0].getY(), 40, songAdd[0].getHeight(), juce::Justification::centredLeft);
    g.drawText("FROM BAR " + juce::String(p.songStartBar()), startArea, juce::Justification::centred, true);
    // the song: every block is a groove, as wide as it is long
    int total = 0;
    for (int c = 0; c < pr.chainLen; ++c) total += juce::jlimit(1, ld::kMaxBars, int(pr.scenes[pr.chain[c]].bars));
    const int rowH = 46, gap = 6;
    const int maxRows = juce::jmax(1, songArea.getHeight() / (rowH + gap));
    int ppb = juce::jlimit(6, 44, songArea.getWidth() / juce::jmax(8, total));            // pixels per bar
    while (ppb > 6 && (total * ppb + songArea.getWidth() - 1) / songArea.getWidth() > maxRows) --ppb;
    songRects.clear();
    int x = songArea.getX(), y = songArea.getY(), barNo = 1;
    const bool live = e.isPlaying() && p.songMode();
    for (int c = 0; c < pr.chainLen; ++c) {
      const int sc = pr.chain[c], bars = juce::jlimit(1, ld::kMaxBars, int(pr.scenes[sc].bars)), w = bars * ppb;
      if (x + w > songArea.getRight() && x > songArea.getX()) { x = songArea.getX(); y += rowH + gap; }
      const juce::Rectangle<int> box(x, y, juce::jmin(w, songArea.getWidth()) - 2, rowH);
      songRects.push_back(box);
      const auto bf = box.toFloat();
      g.setColour(col::pads[sc % 8].withMultipliedBrightness(0.75f));
      g.fillRoundedRectangle(bf, 5.0f);
      g.setColour(juce::Colours::black.withAlpha(0.25f));
      for (int b = 1; b < bars; ++b) g.fillRect(float(x + b * ppb), bf.getY() + 4.0f, 1.0f, bf.getHeight() - 8.0f);
      g.setColour(c == songSel ? juce::Colours::white : juce::Colours::black.withAlpha(0.5f));
      g.drawRoundedRectangle(bf.reduced(0.5f), 5.0f, c == songSel ? 2.5f : 1.0f);
      g.setColour(col::ink);
      g.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
      g.drawText(kSceneNames[sc], box.reduced(6, 2), juce::Justification::topLeft, false);
      g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
      g.drawText((box.getWidth() < 64 ? juce::String() : juce::String("bar ")) + juce::String(barNo), box.reduced(6, 3), juce::Justification::bottomLeft, false);
      if (live && e.chainPos() == c) {                         // where it is playing
        const int st = juce::jmax(0, e.currentStep());
        g.setColour(juce::Colours::white);
        g.fillRect(bf.getX() + bf.getWidth() * float(st) / float(bars * 16), bf.getY(), 2.5f, bf.getHeight());
      }
      x += w; barNo += bars;
    }
    // what moves inside the groove that is open
    const int sc = scene();
    const ld::Scene& scn = pr.scenes[sc];
    const int bars = juce::jlimit(1, ld::kMaxBars, int(scn.bars)), pts = bars * 4;
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(col::muted);
    g.drawText(juce::String("KNOB MOVEMENTS IN GROOVE ") + kSceneNames[sc] + "  -  add one from the list or with REC KNOBS, then draw its curve",
               laneTitle, juce::Justification::centredLeft, true);
    int count = 0;
    for (int i = 0; i < ld::kSceneLanes; ++i) {
      const ld::SceneLane& ln = scn.lanes[i];
      const auto area = laneArea[i].toFloat();
      const bool sel = i == laneSel && ln.paramId >= 0;
      g.setColour(sel ? col::orange.withAlpha(0.85f) : col::recess);
      g.fillRoundedRectangle(area, 3.0f);
      if (ln.paramId < 0) continue;
      ++count;
      g.setColour(sel ? col::ink : col::silk);
      g.setFont(juce::Font(juce::FontOptions(12.5f, sel ? juce::Font::bold : juce::Font::plain)));
      g.drawText(laneName(ln), laneArea[i].reduced(6, 0), juce::Justification::centredLeft, true);
    }
    // the big editor for the one that is selected
    const auto ed = laneEdit.toFloat();
    g.setColour(juce::Colour(0xff0d0f10));
    g.fillRoundedRectangle(ed, 5.0f);
    const ld::SceneLane* open = laneSel >= 0 && laneSel < ld::kSceneLanes && scn.lanes[laneSel].paramId >= 0 ? &scn.lanes[laneSel] : nullptr;
    if (open == nullptr) {
      g.setColour(col::muted);
      g.setFont(juce::Font(juce::FontOptions(14.0f)));
      g.drawFittedText(count == 0 ? "No knob moves in this groove yet.\nADD A MOVEMENT picks a control from a list; REC KNOBS (top right) records one while you turn it."
                                  : "Click a movement in the list on the left to open it here.",
                       laneEdit.reduced(20), juce::Justification::centred, 3);
      return;
    }
    const float x0 = ed.getX() + 8.0f, w = ed.getWidth() - 16.0f, y0 = ed.getY() + 20.0f, h = ed.getHeight() - 30.0f;
    for (int q = 0; q <= 4; ++q) {                              // quarter lines of the control's range
      g.setColour(juce::Colours::white.withAlpha(q == 0 || q == 4 ? 0.16f : 0.07f));
      g.fillRect(x0, y0 + h * float(q) / 4.0f, w, 1.0f);
    }
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    for (int pt = 0; pt <= pts; ++pt) {                         // a line per beat, a stronger one per bar
      const float px = x0 + w * float(pt) / float(pts);
      const bool barLine = pt % 4 == 0;
      if (!barLine && pts > 32) continue;
      g.setColour(juce::Colours::white.withAlpha(barLine ? 0.22f : 0.07f));
      g.fillRect(px, y0, 1.0f, h);
      if (barLine && pt < pts) { g.setColour(col::muted); g.drawText(juce::String(pt / 4 + 1), int(px) + 3, int(ed.getY()) + 3, 30, 14, juce::Justification::centredLeft, false); }
    }
    juce::Path curve, fill;
    for (int pt = 0; pt <= pts; ++pt) {
      const float px = x0 + w * float(pt) / float(pts), py = y0 + h * (1.0f - autoToUnit(open->paramId, open->points[pt]));
      if (pt == 0) { curve.startNewSubPath(px, py); fill.startNewSubPath(px, y0 + h); fill.lineTo(px, py); } else { curve.lineTo(px, py); fill.lineTo(px, py); }
    }
    fill.lineTo(x0 + w, y0 + h);
    fill.closeSubPath();
    g.setColour(col::orange.withAlpha(0.18f));
    g.fillPath(fill);
    g.setColour(col::orange);
    g.strokePath(curve, juce::PathStrokeType(2.2f));
    if (pts <= 64)
      for (int pt = 0; pt <= pts; ++pt)
        g.fillEllipse(x0 + w * float(pt) / float(pts) - 3.0f, y0 + h * (1.0f - autoToUnit(open->paramId, open->points[pt])) - 3.0f, 6.0f, 6.0f);
    if (e.isPlaying() && e.currentScene() == sc && e.currentStep() >= 0) {
      g.setColour(juce::Colours::white.withAlpha(0.8f));
      g.fillRect(x0 + w * float(e.currentStep()) / float(pts * 4), y0, 1.5f, h);
    }
    // the value under the mouse, in the control's own unit
    const auto at = getMouseXYRelative();
    if (laneEdit.contains(at)) {
      const int pt = juce::jlimit(0, pts, int(std::floor((float(at.x) - x0) * float(pts) / w + 0.5f)));
      float lo = 0.0f, hi = 1.0f;
      autoRange(open->paramId, lo, hi);
      const float v = open->points[pt];
      const juce::String shown = hi - lo > 20.0f ? juce::String(juce::roundToInt(v)) : (lo == 0.0f && hi == 1.0f ? juce::String(juce::roundToInt(v * 100.0f)) + " %" : juce::String(v, 2));
      g.setColour(col::silk);
      g.drawText("bar " + juce::String(pt / 4 + 1) + ", beat " + juce::String(pt % 4 + 1) + ":  " + shown, laneEdit.reduced(10, 3), juce::Justification::topRight, false);
    }
  }

  // ADD A MOVEMENT: every control that can move inside a groove, track by track.
  void showMovementMenu() {
    juce::PopupMenu m;
    {
      const juce::ScopedLock sl(p.lock());
      const ld::Project& pr = p.session().project();
      const int used = 1 + juce::jlimit(1, ld::kNumSynths, int(pr.activeSynths));
      for (int t = 0; t < used; ++t) {
        juce::PopupMenu sub;
        sub.addSectionHeader("Mixer");
        for (const auto& a : kAutoParams) if (!ld::isSynthParam(a.pid)) sub.addItem(1 + a.pid * 8 + t, a.name);
        if (t > 0) {
          sub.addSectionHeader("Sound");
          for (const auto& a : kAutoParams) if (ld::isSynthParam(a.pid)) sub.addItem(1 + a.pid * 8 + (t - 1), a.name);
        }
        bool any = false;
        for (int slot = 0; slot < ld::kFxSlots; ++slot) {
          const ld::FxSlot& fs = pr.fx[t].slots[slot];
          const PedalSpec* sp = pedalSpec(int(fs.type));
          if (!sp) continue;
          if (!any) { sub.addSectionHeader("Pedals"); any = true; }
          for (int k = 0; k < 5; ++k) {
            const char* name = knobName(*sp, juce::jlimit(0, 3, int(fs.voice)), k);
            if (name[0]) sub.addItem(1 + ld::fxSlotParamId(slot, k) * 8 + t, juce::String(slot + 1) + " " + sp->name + ": " + name);
          }
        }
        m.addSubMenu(kTrackNames[t], sub);
      }
    }
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&laneAdd), [this](int r) {
      if (r <= 0) return;
      const int pid = (r - 1) / 8, index = (r - 1) % 8;
      const juce::ScopedLock sl(p.lock());
      ld::Session& s = p.session();
      int lane = s.findLane(scene(), pid, index);
      if (lane < 0) lane = s.writeLanePoint(scene(), pid, index, 0, s.getParam(pid, index));   // a new one starts flat, as the knob stands
      if (lane < 0) { message = "This groove already has " + juce::String(ld::kSceneLanes) + " knob movements. CLEAR one first."; return; }
      laneSel = lane;
      message = "Now draw the curve on the right, or press RISE, FALL, HILL or STEPS.";
    });
  }

  // One of the ready shapes over the whole groove, between the lowest and highest value the curve has now
  // (or the control's whole range if it is flat).
  void laneShape(int shape) {
    const juce::ScopedLock sl(p.lock());
    ld::Session& s = p.session();
    const int sc = scene();
    if (laneSel < 0 || laneSel >= ld::kSceneLanes) return;
    const ld::SceneLane ln = s.project().scenes[sc].lanes[laneSel];
    if (ln.paramId < 0) return;
    const int pts = juce::jlimit(1, ld::kMaxBars, int(s.project().scenes[sc].bars)) * 4;
    float lo = 1.0f, hi = 0.0f;
    for (int pt = 0; pt <= pts; ++pt) { const float u = autoToUnit(ln.paramId, ln.points[pt]); lo = juce::jmin(lo, u); hi = juce::jmax(hi, u); }
    if (hi - lo < 0.05f) { lo = 0.0f; hi = 1.0f; }
    for (int pt = 0; pt <= pts; ++pt) {
      const float t = float(pt) / float(pts);
      float u = autoToUnit(ln.paramId, s.getParam(ln.paramId, ln.index));           // FLAT: where the knob itself stands
      if (shape == 1) u = lo + (hi - lo) * t;
      else if (shape == 2) u = hi - (hi - lo) * t;
      else if (shape == 3) u = lo + (hi - lo) * (1.0f - std::abs(2.0f * t - 1.0f));
      else if (shape == 4) u = lo + (hi - lo) * float((pt / 4) % 2);               // bar by bar: low, high, low, high
      s.writeLanePoint(sc, ln.paramId, ln.index, pt, autoFromUnit(ln.paramId, u), pt == 0);
    }
  }

  void paintMixNames(juce::Graphics& g) {
    const int cw = (pageArea.getWidth() - 5 * 8) / 6;
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    for (int t = 0; t < 6; ++t) {
      g.setColour(t == 0 ? col::orange : (t == 5 ? col::silk : col::synths[t - 1]));
      g.drawText(t == 5 ? "Whole mix" : kTrackNames[t], pageArea.getX() + t * (cw + 8), pageArea.getY(), cw, 22, juce::Justification::centredLeft);
      if (t < 5) {                                            // how loud the track is right now
        const juce::Rectangle<float> meter(float(pageArea.getX() + t * (cw + 8) + cw - 76), float(pageArea.getY() + 8), 72.0f, 7.0f);
        const float lv = juce::jlimit(0.0f, 1.0f, std::sqrt(p.session().engine().trackPeak(t)));
        g.setColour(col::recess);
        g.fillRect(meter);
        g.setColour(lv > 0.95f ? col::red : col::green);
        g.fillRect(meter.withWidth(meter.getWidth() * lv));
        g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
      }
    }
  }

  // ---- mouse on the grids ----
  // Drawing in the big editor: the points the mouse passes over take its height.
  void drawLane(const juce::MouseEvent& ev, bool first) {
    if (laneDrag < 0) return;
    const juce::ScopedLock sl(p.lock());
    const int sc = scene();
    const ld::SceneLane ln = p.session().project().scenes[sc].lanes[laneDrag];
    if (ln.paramId < 0) return;
    const int pts = juce::jlimit(1, ld::kMaxBars, int(p.session().project().scenes[sc].bars)) * 4;
    const float x0 = float(laneEdit.getX()) + 8.0f, w = float(laneEdit.getWidth()) - 16.0f, y0 = float(laneEdit.getY()) + 20.0f, h = float(laneEdit.getHeight()) - 30.0f;
    const int pt = juce::jlimit(0, pts, int(std::floor((float(ev.x) - x0) * float(pts) / juce::jmax(1.0f, w) + 0.5f)));
    const float u = juce::jlimit(0.0f, 1.0f, 1.0f - (float(ev.y) - y0) / juce::jmax(1.0f, h));
    if (first || lastLanePt < 0) { lastLanePt = pt; lastLaneVal = u; }
    const int from = juce::jmin(lastLanePt, pt), to = juce::jmax(lastLanePt, pt);
    for (int q = from; q <= to; ++q) {                          // a fast stroke leaves no gaps
      const float t = to == from ? 1.0f : float(q - lastLanePt) / float(pt - lastLanePt);
      p.session().writeLanePoint(sc, ln.paramId, ln.index, q, autoFromUnit(ln.paramId, lastLaneVal + (u - lastLaneVal) * t), first && q == from);
    }
    lastLanePt = pt; lastLaneVal = u;
  }
  // ---- notes: a click sets one or takes it away; dragging sideways makes it longer or shorter ----
  static constexpr int kRollLabel = 46;
  int rollStep(int x) const { return bar * 16 + int(std::floor(float(x - rollArea.getX() - kRollLabel) * 16.0f / float(juce::jmax(1, rollArea.getWidth() - kRollLabel)))); }
  int rollDegree(int y) const { return rollBase + (kRollRows - 1 - juce::jlimit(0, kRollRows - 1, (y - rollArea.getY()) * kRollRows / juce::jmax(1, rollArea.getHeight()))); }
  // The note that sounds at a place of the grid, or null. Call with the lock held.
  const ld::Note* noteAt(int step, int degree) const {
    const ld::SynthPattern& pat = p.session().project().scenes[scene()].synth[synth];
    const ld::Note* found = nullptr;
    for (int k = 0; k < int(pat.count) && k < ld::kMaxNotes; ++k) {
      const ld::Note& n = pat.notes[k];
      if (int(n.degree) == degree && int(n.step) <= step && step < int(n.step) + juce::jmax(1, int(n.len)) && (!found || n.step > found->step)) found = &n;
    }
    return found;
  }
  // The longest a note may become: to the next one of the same pitch, or to the end of the groove.
  int roomFor(int step, int degree) const {
    const ld::Scene& sc = p.session().project().scenes[scene()];
    int end = juce::jlimit(1, ld::kMaxBars, int(sc.bars)) * 16;
    for (int k = 0; k < int(sc.synth[synth].count) && k < ld::kMaxNotes; ++k) {
      const ld::Note& n = sc.synth[synth].notes[k];
      if (int(n.degree) == degree && int(n.step) > step) end = juce::jmin(end, int(n.step));
    }
    return juce::jlimit(1, 255, end - step);
  }
  void noteDown(const juce::MouseEvent& ev, bool strong) {
    if (ev.x < rollArea.getX() + kRollLabel) return;
    const int st = juce::jlimit(bar * 16, bar * 16 + 15, rollStep(ev.x)), deg = rollDegree(ev.y);
    const juce::ScopedLock sl(p.lock());
    ld::Session& s = p.session();
    draw = {};
    draw.on = true; draw.strong = strong; draw.deg = deg;
    if (const ld::Note* n = noteAt(st, deg)) {
      draw.step = int(n->step); draw.len = juce::jmax(1, int(n->len)); draw.vel = int(n->vel);
      return;                                                   // what happens to it is decided when the mouse moves or comes up
    }
    draw.fresh = true; draw.step = st; draw.len = juce::jmin(noteLen, roomFor(st, deg)); draw.vel = strong ? 2 : 1;
    s.beginBatch(); draw.batch = true;                          // one undo step, however long it gets
    const bool added = s.toggleNote(scene(), synth, st, deg, strong, draw.len, slide);
    if (added && !slide && !s.engine().isPlaying()) {           // hear what was set, for as long as the mouse is down
      s.engine().noteOn(synth, deg, strong ? 2 : 1);
      auditionSynth = synth; auditionDeg = deg; auditionTicks = 5;
    }
  }
  void noteDrag(const juce::MouseEvent& ev) {
    const juce::ScopedLock sl(p.lock());
    ld::Session& s = p.session();
    const int len = juce::jlimit(1, roomFor(draw.step, draw.deg), rollStep(ev.x) - draw.step + 1);
    if (!draw.moved && std::abs(ev.getDistanceFromDragStartX()) < 5) return;
    draw.moved = true;
    if (len == draw.len) return;
    if (!draw.batch) { s.beginBatch(); draw.batch = true; }
    s.putNote(scene(), synth, draw.step, draw.deg, len, false);
    draw.len = len;
    message = "This note lasts " + juce::String(len) + (len == 1 ? " sixteenth." : " sixteenths.");
  }
  void noteUp() {
    if (!draw.on) return;
    const juce::ScopedLock sl(p.lock());
    ld::Session& s = p.session();
    if (!draw.fresh && !draw.moved) {                           // a click on a note: gone, or louder, or a slide
      s.toggleNote(scene(), synth, draw.step, draw.deg, draw.strong && !slide, draw.len, slide);
    }
    if (draw.batch) s.endBatch();
    draw = {};
  }
  void mouseMove(const juce::MouseEvent& ev) override {
    bool over = false;
    if (tab == 1 && !soundView && rollArea.contains(ev.getPosition()) && ev.x >= rollArea.getX() + kRollLabel) {
      const juce::ScopedLock sl(p.lock());
      over = noteAt(rollStep(ev.x), rollDegree(ev.y)) != nullptr;
    }
    setMouseCursor(over ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
  }

  void mouseDrag(const juce::MouseEvent& ev) override {
    if (tab == 4 && laneDrag >= 0) { drawLane(ev, false); repaint(); }
    if (draw.on) { noteDrag(ev); repaint(); }
  }
  void mouseUp(const juce::MouseEvent& ev) override {
    laneDrag = -1;
    noteUp();
    if (tab == 4 && songDragFrom >= 0) {                        // a block let go over another one takes its place
      for (size_t c = 0; c < songRects.size(); ++c)
        if (songRects[c].contains(ev.getPosition()) && int(c) != songDragFrom) {
          const juce::ScopedLock sl(p.lock());
          p.session().chainMove(songDragFrom, int(c));
          songSel = int(c);
          break;
        }
    }
    songDragFrom = -1;
  }
  void mouseDoubleClick(const juce::MouseEvent& ev) override {
    if (tab != 4) return;
    for (size_t c = 0; c < songRects.size(); ++c)
      if (songRects[c].contains(ev.getPosition())) {             // open that groove in the drum editor
        int sc = 0;
        { const juce::ScopedLock sl(p.lock()); sc = p.session().project().chain[c]; }
        p.setScene(sc); bar = 0; tab = 0; showTab();
        return;
      }
  }
  void mouseDown(const juce::MouseEvent& ev) override {
    if (tab == 2) {
      for (int i = 0; i < ld::kFxSlots; ++i) if (chipArea[i].contains(ev.getPosition())) { pedalPage = i / 3; repaint(); return; }
    }
    if (tab == 4) {
      for (size_t c = 0; c < songRects.size(); ++c) if (songRects[c].contains(ev.getPosition())) { songSel = int(c); songDragFrom = int(c); repaint(); return; }
      for (int i = 0; i < ld::kSceneLanes; ++i) if (laneArea[i].contains(ev.getPosition())) { laneSel = i; repaint(); return; }
      if (laneEdit.contains(ev.getPosition())) { laneDrag = laneSel; lastLanePt = -1; drawLane(ev, true); repaint(); }
      return;
    }
    const bool strong = accent || ev.mods.isRightButtonDown() || ev.mods.isShiftDown();
    if (tab == 0 && gridArea.contains(ev.getPosition())) {
      const int c = juce::jlimit(0, 15, (ev.x - gridArea.getX()) * 16 / juce::jmax(1, gridArea.getWidth()));
      const int row = juce::jlimit(0, 7, (ev.y - gridArea.getY()) * 8 / juce::jmax(1, gridArea.getHeight()));
      pad = row;
      const juce::ScopedLock sl(p.lock());
      p.session().toggleDrumStep(scene(), row, bar * 16 + c, strong);
    } else if (tab == 1 && rollArea.contains(ev.getPosition())) {
      noteDown(ev, strong);
    }
    repaint();
  }
  int auditionSynth = -1, auditionDeg = 0, auditionTicks = 0;

  // ---- keeping the controls in step with the project ----
  // The sentence of whatever the mouse is over: a control's own, or one for the painted areas.
  juce::String helpUnderMouse() {
    juce::Component* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (under == nullptr || (under != this && !isParentOf(under))) return {};
    for (juce::Component* c = under; c != nullptr && c != this; c = c->getParentComponent()) {
      const juce::var v = c->getProperties()["help"];
      if (!v.isVoid()) return v.toString();
      if (c == &live) return live.helpAt(live.getMouseXYRelative());
      if (c == &sound) return sound.helpAt(sound.getMouseXYRelative());
      if (c == &styles) return styles.helpAt(styles.getMouseXYRelative());
    }
    if (under != this) return {};
    const auto at = getMouseXYRelative();
    if (tab == 0 && gridArea.contains(at)) return "The drum grid: one row per drum, sixteen steps per bar. A click sets or removes a hit; a right-click makes it a loud one.";
    if (tab == 1 && rollArea.contains(at)) return "The note grid: a click sets a note as long as LENGTH says; drag to hold it longer. On a note: a click removes it, dragging changes its length, a right-click makes it loud.";
    if (tab == 2) {
      for (int i = 0; i < ld::kFxSlots; ++i) if (chipArea[i].contains(at)) return "The whole chain, in the order the sound takes. A click shows this half of it below.";
      for (int i = 0; i < 3; ++i) if (traceArea[i].contains(at)) return "A picture of what this pedal does to a sound.";
    }
    if (tab == 4) {
      for (const auto& r : songRects) if (r.contains(at)) return "A block of the song. Click selects it, drag moves it, a double-click opens its groove for editing.";
      for (int i = 0; i < ld::kSceneLanes; ++i) if (laneArea[i].contains(at)) return "A knob movement in this groove. A click opens it in the editor on the right.";
      if (laneEdit.contains(at)) return "The movement over the length of the groove: one point per beat, top is the control's highest value. Draw with the mouse.";
    }
    return {};
  }

  void timerCallback() override {
    {
      const juce::String h = helpUnderMouse();
      if (h != hover) { hover = h; }
      live.hover = live.isVisible() ? hover : juce::String();
    }
    {
      const juce::ScopedLock sl(p.lock());
      ld::Session& s = p.session();
      if (auditionTicks > 0 && !(auditionTicks == 1 && draw.on) && --auditionTicks == 0 && auditionSynth >= 0) s.engine().noteOff(auditionSynth, auditionDeg);
      loading = s.loadingSounds();
      const int sc = scene();
      const int bars = juce::jlimit(1, ld::kMaxBars, int(s.project().scenes[sc].bars));
      const int nSynths = juce::jlimit(2, ld::kNumSynths, int(s.getParam(ld::P_ACTIVE_SYNTHS, 0) + 0.5f));
      bar = juce::jlimit(0, bars - 1, bar);
      synth = juce::jlimit(0, nSynths - 1, synth);
      const bool onGrid = tab == 0 || tab == 1;
      for (int i = 0; i < 16; ++i) {
        barBtn[i].setVisible(onGrid && i < bars);
        barBtn[i].setToggleState(i == bar, juce::dontSendNotification);
      }
      for (int i = 0; i < 8; ++i) {
        padBtn[i].setToggleState(i == pad, juce::dontSendNotification);
        sceneBtn[i].setToggleState(i == sc, juce::dontSendNotification);
        sceneBtn[i].setButtonText(juce::String(kSceneNames[i]) + " " + juce::String(int(s.project().scenes[i].bars)));
      }
      for (int i = 0; i < 6; ++i) tabBtn[i].setToggleState(i == tab, juce::dontSendNotification);
      for (int i = 0; i < 4; ++i) {
        synthBtn[i].setVisible(tab == 1 && i < nSynths);
        synthBtn[i].setToggleState(i == synth, juce::dontSendNotification);
      }
      // the bar editor plays the bar that is open; everywhere else, and in the song, the whole groove plays
      s.engine().setLoopBar(onGrid && loopBar && !s.previewing() && !live.isVisible() ? bar : -1);
      barPaste.setEnabled(barClip != nullptr);
      if (live.isVisible()) live.tick();
      if (sound.isVisible()) { sound.setTarget(tab == 0, pad, synth); sound.tick(); }
      soundBtn.setToggleState(soundView, juce::dontSendNotification);
      listenBtn.setToggleState(listenOn, juce::dontSendNotification);
      for (int i = 0; i < 7; ++i) catBtn[i].setToggleState(i == catFilter + 1, juce::dontSendNotification);
      {
        bool any = false;
        for (const auto& lf : s.project().lfos) any = any || lf.paramId >= 0;
        lfoBtn.setToggleState(lfoOpen || any, juce::dontSendNotification);
      }
      if (lfoOpen) lfos->tick();
#if LOOP_LIVE
      rigBtn.setToggleState(rigOpen, juce::dontSendNotification);
      if (rigOpen) rig->tick();
#endif
      loopBtn.setToggleState(loopBar, juce::dontSendNotification);
      barAdd.setEnabled(bars < ld::kMaxBars); barDel.setEnabled(bars > 1); barDouble.setEnabled(bars < ld::kMaxBars);
      browseBtn.setToggleState(browse, juce::dontSendNotification);
      recBtn.setToggleState(recKnobs, juce::dontSendNotification);
      if (onGrid && browse && patternsFor != (tab == 0 ? 0 : 1 + synth)) rebuildPatterns();
      if (previewRow >= 0 && !s.previewing()) { previewRow = -1; previewStartedPlay = false; patternList.repaint(); }
      // REC KNOBS: the control that is held writes its value into the groove that is sounding, at the beat it is on
      if (recKnobs && p.touch.pid >= 0 && s.engine().isPlaying() && !s.previewing()) {
        float lo, hi;
        const int st = s.engine().currentStep(), now = s.engine().currentScene();
        if (st >= 0 && now >= 0 && now < ld::kNumScenes && autoRange(p.touch.pid, lo, hi)) {
          const int pts = juce::jlimit(1, ld::kMaxBars, int(s.project().scenes[now].bars)) * 4;
          const int pt = juce::jlimit(0, pts, (st + 2) / 4);
          if (s.writeLanePoint(now, p.touch.pid, p.touch.index, pt, juce::jlimit(lo, hi, p.touch.value), false) < 0)
            message = "This groove already has " + juce::String(ld::kSceneLanes) + " knob movements. CLEAR one on the SONG page.";
        }
      }
      addSynthBtn.setVisible(tab == 1 && nSynths < ld::kNumSynths);
      undoBtn.setEnabled(s.canUndo());
      redoBtn.setEnabled(s.canRedo());
      const bool leads = p.hostLeads(), hostPlays = p.hostPlays();
      playBtn.setEnabled(!hostPlays);
      playBtn.setButtonText(hostPlays ? "HOST" : (s.engine().isPlaying() ? "STOP" : "PLAY"));
      playBtn.setToggleState(s.engine().isPlaying(), juce::dontSendNotification);
      bpmDown.setEnabled(!leads); bpmUp.setEnabled(!leads);
      syncBtn.setToggleState(p.params.getRawParameterValue("sync")->load() > 0.5f, juce::dontSendNotification);
      songBtn.setToggleState(p.songMode(), juce::dontSendNotification);
      accentBtn.setToggleState(accent, juce::dontSendNotification);
      slideBtn.setToggleState(slide, juce::dontSendNotification);
      chordBtn.setToggleState(s.getParam(ld::P_SYN_CHORD, synth) > 0.5f, juce::dontSendNotification);
      midiBox.setSelectedId(1 + int(p.params.getRawParameterValue("miditrack")->load() + 0.5f), juce::dontSendNotification);
      for (int i = 0; i < 4; ++i) kindBtn[i].setToggleState(i == libKind, juce::dontSendNotification);
      for (int i = 0; i < 3; ++i) filterBtn[i].setToggleState(i == styles.filter(), juce::dontSendNotification);
      libListenBtn.setToggleState(libPlaying >= 0, juce::dontSendNotification);
      ownSoundBtn.setToggleState(ownSound, juce::dontSendNotification);
      collPick.setTitle(collectionName());
      if (styles.playing >= 0 && !s.previewing()) { styles.playing = -1; styles.note.clear(); previewStartedPlay = false; }
      if (libPlaying >= 0 && !s.previewing()) { libPlaying = -1; previewStartedPlay = false; list.repaint(); }

      if (tab == 0) {
        const int kit = juce::jlimit(0, 9, int(s.getParam(ld::P_DRUM_ENGINE, 0) + 0.5f));
        kitPick.setTitle(kitTitle(s));
        for (int i = 0; i < 8; ++i) padBtn[i].setButtonText(padName(s, i));
        hardness->setVisible(kit != 4);
        hardness->refresh();
        const juce::String who = padName(s, pad);
        padVol->setLabel(who + " volume"); padPitch->setLabel(who + " pitch"); padDecay->setLabel(who + " decay"); padPan->setLabel(who + " pan");
        for (auto* b : {padVol.get(), padPitch.get(), padDecay.get(), padPan.get()}) { b->setIndex(pad); b->refresh(); }
      } else if (tab == 1) {
        instPick.setTitle(soundTitle(s, synth));
        if (nSynths != tracksShown) resized();
        if (realBars != (synthFaceOf(s, synth) == kStudioFace)) barsFor(!soundView);
        for (int i = 0; i < 5; ++i) lenBtn[i].setToggleState(kNoteLens[i].steps == noteLen, juce::dontSendNotification);
        engineBox.setSelectedId(1 + synthFaceOf(s, synth), juce::dontSendNotification);
        for (auto* b : synthBars) { b->setIndex(synth); b->refresh(); }
      } else if (tab == 2) {
        fxTrack = juce::jlimit(0, nSynths, fxTrack);
        for (int t = 0; t < 5; ++t) {
          fxTrackBtn[t].setVisible(t <= nSynths);
          fxTrackBtn[t].setToggleState(t == fxTrack, juce::dontSendNotification);
        }
        for (int i = 0; i < 3; ++i) {
          const int slot = slotOf(i);
          const ld::FxSlot& sl = s.project().fx[fxTrack].slots[slot];
          const PedalSpec* sp = pedalSpec(int(sl.type));
          pedalBox[i].setSelectedId(sp ? sp->type + 1 : 1, juce::dontSendNotification);
          const int voice = juce::jlimit(0, 3, int(sl.voice));
          const juce::Colour ink = sp && !sp->lightInk ? juce::Colour(0xff1a1408) : juce::Colour(0xfff7f7f7);
          for (int k = 0; k < 4; ++k) {
            const char* name = sp ? knobName(*sp, voice, k) : "";
            pedalKnob[i][k]->setVisible(name[0] != 0 && !(p.fewerControls && k >= 2));
            help(*pedalKnob[i][k], knobHelp(name));
            pedalKnob[i][k]->set(ld::fxSlotParamId(slot, k), fxTrack, name, juce::Colour(sp ? sp->cap : 0xff1d1b18), ink);
            pedalKnob[i][k]->setEra(sp ? kFxEra[juce::jlimit(0, ld::kNumFxTypes - 1, sp->type)] : 0);
            pedalKnob[i][k]->refresh();
            const bool has = sp != nullptr && k < int(ld::kFxVoices[sp->type]) && ld::kFxVoices[sp->type] > 1;
            voiceBtn[i][k].setVisible(has);
            if (has) { voiceBtn[i][k].setButtonText(sp->voices[k]); voiceBtn[i][k].setToggleState(k == voice, juce::dontSendNotification); }
          }
          pedalMix[i]->setVisible(sp != nullptr && !p.fewerControls); subBtn[i].setVisible(sp != nullptr && !p.fewerControls);
          pedalMix[i]->setTarget(ld::fxSlotParamId(slot, 4), fxTrack); pedalMix[i]->refresh();
          subBtn[i].setToggleState((sl.flags & ld::kFxKeepSub) != 0, juce::dontSendNotification);
          syncPedalBtn[i].setVisible(sp != nullptr && !p.fewerControls && ld::fxCanSync(sl.type, voice));
          syncPedalBtn[i].setToggleState((sl.flags & ld::kFxSync) != 0, juce::dontSendNotification);
          pedalOn[i].setVisible(sp != nullptr);
          pedalOn[i].setButtonText(sl.bypass ? "OFF" : "ON");
          pedalOn[i].setToggleState(sp != nullptr && !sl.bypass, juce::dontSendNotification);
          pedalLeft[i].setEnabled(slot > 0); pedalRight[i].setEnabled(slot < ld::kFxSlots - 1);
        }
      } else if (tab == 3) {
        for (auto* b : mixBars) b->refresh();
        for (int t = 0; t < 5; ++t) {
          const bool used = t <= nSynths;
          for (int k = 0; k < 6; ++k) mixBars[t * 6 + k]->setEnabled(used);
          muteBtn[t].setEnabled(used);
          soloBtn[t].setEnabled(used);
          soloBtn[t].setToggleState(p.liveSoloed() == t, juce::dontSendNotification);
          muteBtn[t].setToggleState(s.getParam(ld::P_FX_MUTE, t) > 0.5f, juce::dontSendNotification);
        }
      } else if (tab == 4) {
        songSel = juce::jlimit(0, juce::jmax(0, int(s.project().chainLen) - 1), songSel);
        songPlayBtn.setToggleState(p.songMode(), juce::dontSendNotification);
        songEndBtn.setButtonText(p.songLoop() ? "AFTER THE END: START OVER" : "AFTER THE END: SILENCE");
        songRemove.setEnabled(s.project().chainLen > 1);
        bool openOne = false;
        for (int i = 0; i < ld::kSceneLanes; ++i) laneClear[i].setVisible(s.project().scenes[sc].lanes[i].paramId >= 0);
        if (laneSel < 0 || laneSel >= ld::kSceneLanes || s.project().scenes[sc].lanes[laneSel].paramId < 0)      // open the first one there is
          for (int i = 0; i < ld::kSceneLanes; ++i) if (s.project().scenes[sc].lanes[i].paramId >= 0) { laneSel = i; break; }
        openOne = laneSel >= 0 && laneSel < ld::kSceneLanes && s.project().scenes[sc].lanes[laneSel].paramId >= 0;
        for (auto& b : shapeBtn) b.setEnabled(openOne);
      } else {
        if (list.isVisible()) loadBtn.setEnabled(list.getSelectedRow() >= 0);
      }
    }
    repaint();
  }
};

// ---------------------------------------------------------------------------------------------------------------

LoopMasterEditor::LoopMasterEditor(LoopMasterProcessor& proc) : juce::AudioProcessorEditor(&proc) {
  body_ = std::make_unique<Body>(proc);
  addAndMakeVisible(*body_);
  setResizable(true, true);
  setResizeLimits(940, 620, 1880, 1240);
  const juce::String size = juce::SystemStats::getEnvironmentVariable("LOOPMASTER_SIZE", "1060x700");      // another one for screenshots
  setSize(size.upToFirstOccurrenceOf("x", false, false).getIntValue(), size.fromFirstOccurrenceOf("x", false, false).getIntValue());
}

LoopMasterEditor::~LoopMasterEditor() = default;

void LoopMasterEditor::resized() { if (body_) body_->setBounds(getLocalBounds()); }
void LoopMasterEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff17181c)); }
