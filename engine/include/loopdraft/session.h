// Loop Draft engine - Session: what the app's UI thread talks to.
// Owns the Project, keeps undo history, saves and loads, and forwards every change to the Engine.
// All methods are for one thread (the UI thread). The audio thread only ever touches engine().render*.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "loopdraft/content.h"
#include "loopdraft/engine.h"

namespace ld {


// Forces every field of a project into its valid range (used after loading and before sending).
void sanitize(Project& p);

// Project files (see project_io.cpp). Writing is atomic. Reading accepts the current format and the
// formats of app builds 5 and 7; `converted` reports that an older file was upgraded.
bool writeProjectFile(const char* path, const Project& p);
bool readProjectFile(const char* path, Project& out, bool* converted = nullptr);

constexpr double kMaxBreakSeconds = 24.0;

class Session {
 public:
  explicit Session(double sampleRate);

  Engine& engine() { return engine_; }
  const Project& project() const { return proj_; }

  // Undo works per gesture: call beginEdit() once, then change things, each change is sent right away.
  void beginEdit();
  // Several changes as one undo step: beginBatch(), the changes, endBatch(). (Building a whole song from a genre.)
  void beginBatch();
  void endBatch();
  bool undo();
  bool redo();
  bool canUndo() const { return !undo_.empty(); }
  size_t undoDepth() const { return undo_.size(); }   // how many steps UNDO can take back
  bool canRedo() const { return !redo_.empty(); }

  float getParam(int id, int index) const;
  static float defaultParam(int id, int index);   // what the control is set to in a new project
  void setParam(int id, int index, float value);            // no undo entry of its own

  // Each of these makes its own undo entry.
  int  toggleDrumStep(int scene, int pad, int step, bool accent);   // returns the new value 0/1/2
  void setDrumStep(int scene, int pad, int step, int value);        // 0=off, 1=norm, 2=acc, 3=2x, 4=3x, 5=4x roll
  void setChainAuto(int pos, int track, int lane, int paramId, float startVal, float endVal, bool undoStep = true);
  void setFxSlot(int track, int slot, int type, float amount, float rate, bool bypass, bool undoStep = true);
  void setFxVoice(int track, int slot, int voice);                       // the pedal's character switch
  void setLfo(int i, const ModLfo& lfo, bool undoStep = true);           // one of the three LFOs, everything at once
  void replaceProject(const Project& p);                                 // a project worked out elsewhere (a whole song set up at once); one undo step
  void putScene(int scene, const Scene& sc);                             // a whole groove (drums and all synths), one undo step
  void setFxFlags(int track, int slot, int flags);                       // kFxKeepSub, kFxSync
  void setFxSlotFull(int track, int slot, const FxSlot& s, bool undoStep = true);   // everything at once (moving pedals)
  void applyInstrument(int synth, int preset);
  void setActiveSynths(int count);
  void loadJungleKit();            // = setDrumEngine(JungleSlicer)
  void loadStandardKit();          // = setDrumEngine(Classic808)
  void setDrumEngine(int engine);  // 0..4, see DrumEngine. Jungle Slicer: pads become 8 slices of a break
  void chooseKit(int engine);      // a kit picked from a list, see ld::chooseKit
  // Real sounds (studio.h), each one undo step. They load in the background; until then the old sound stays.
  void setPadSound(int pad, int hit, bool audition = true);   // a real drum hit on one pad; 0: the kit's own sound again
  void setStudioInstrument(int synth, int id);                // the track becomes this instrument; its pedals stay
  bool loadingSounds() const { return waiting_; }             // some of them are still being loaded
  void finishLoading();                                       // waits for them (before something is rendered faster than it is heard)
  // Lets a sound be heard that was just chosen, as soon as it is loaded. Not while the music plays: there it is heard anyway.
  void audition(int synth);
  void auditionPad(int pad);
  void applyJungleTuning(float pitch, float tight, float crunch, bool undoStep = true);
  // The Jungle Slicer can slice your own break instead of the built-in one. At most kMaxBreakSeconds long.
  bool loadJungleBreakWav(const char* path);
  bool resampleSceneToJungle(int scene);   // renders the scene's drums (with their effects) and slices that
  std::shared_ptr<const Sample> activeBreak() const;   // the user's break if the project plays one, else null
  void writeBreakPattern(int scene);   // fills the scene's drums with the 8 slices in their original order
  void setKitHardness(float hardness);             // 0..1, drives the whole drum track
  // Drum synth: a pad can play a drum that is synthesized from its DrumSynthParams instead of the kit's sound.
  void synthesizeCustomPad(int pad, bool audition = true);   // switches the pad to its drum synth
  void applyDrumSynthTemplate(int pad, int tmpl);            // 0 kick, 1 snare, 2 hat, 3 gabber kick, 4 zap, 5 clang
  void clearCustomPad(int pad);                              // back to the kit's own sound
  // true if the note now exists. slide: adds the note as a slide note, or switches slide on/off on an existing one.
  bool toggleNote(int scene, int synth, int step, int degree, bool accent, int len = 1, bool slide = false);
  // A note of a given length (in sixteenths): put it there, or make the one that is there that long. Its slide stays.
  bool putNote(int scene, int synth, int step, int degree, int len, bool accent);
  void setSceneBars(int scene, int bars);
  void copyBar(int scene, int bar, Scene& clip) const;                   // one bar, as a groove one bar long
  void pasteBar(int scene, int bar, const Scene& clip, int part = -1);   // part: -1 everything, 0 drums, 1.. a synth
  void growScene(int scene, int bars);             // longer, and the new bars repeat what is there
  // A pattern from the browser goes into a groove. If the groove and the pattern differ in length, the shorter
  // one is repeated, so the groove stays whole.
  void putDrums(int scene, const DrumPattern& d, int bars);
  void putSynth(int scene, int synth, const SynthPattern& pat, int bars);
  // Listening before choosing: the engine plays `sc` (part: -1 all of it, 0 drums, 1.. a synth) in place of every
  // groove; the project is untouched. preview(nullptr) or any edit ends it.
  void preview(const Scene* sc, int part = -1, const Project* soundOf = nullptr, int soundPart = 0);
  // The same from a MIDI file in memory (see midiToScene): put it into a groove, or listen to it first.
  // part 0 drums, 1.. a synth. putMidi returns the pattern's length in bars, 0 if the file holds nothing for that part.
  int  putMidi(int scene, int part, const uint8_t* data, size_t size);
  bool previewMidi(const uint8_t* data, size_t size, int part);
  void setChain(const int* scenes, int count);     // the whole order of the song at once
  // One part of a groove file (docs/CONTENT_FORMAT.md) without its sounds: its drums (from = 0) onto the drum track,
  // or the notes of its bass, lead, synth 3 or 4 (from = 1 .. 4) onto synth track `to` (1 .. 4), at the pitch they were
  // written for. putContentPart returns the length in bars, 0 if the file is no groove or holds nothing there.
  // withSound: the part also brings the sound it was written for (drum kit and drum pedals, or the instrument and its
  // pedals) onto the track; then its notes stay as written.
  int  putContentPart(const std::string& json, int scene, int from, int to, std::string& error, bool withSound = false);
  bool previewContentPart(const std::string& json, int from, int to, std::string& error, bool withSound = false);
  // Listening to a whole groove file as it was meant: all its tracks, with their own sounds, key and tempo.
  bool previewContent(const std::string& json, std::string& error);
  void previewProject(std::unique_ptr<Project> p, int scene);            // the same with one groove of a project worked out elsewhere
  // The sounds of a content file without its patterns: of a groove its kit, instruments, pedals and strips.
  bool importContentSounds(const std::string& json, std::string& error, bool tempoAndKey = false);
  bool previewing() const { return previewing_; }
  // Knob movements inside a groove (SceneLane). point: 0 .. kLanePoints - 1, one per beat.
  int  findLane(int scene, int paramId, int index) const;
  int  writeLanePoint(int scene, int paramId, int index, int point, float value, bool undoStep = true);   // the lane, or -1 if all are taken
  void clearLane(int scene, int lane);
  void chainInsert(int pos, int scene);
  void chainSet(int pos, int scene);
  void chainMove(int from, int to);
  void copyScene(int from, int to);
  void clearScene(int scene);
  void chainAdd(int scene);
  void chainRemove(int pos);
  void resetToDemo();
  void loadStartPreset();          // the built-in "Warehouse 303" project; one undo step

  // Outline of a pad's sound for drawing: n peak values 0..1 across the whole sample. Returns how many were written.
  int padWaveform(int pad, float* out, int n);

  // Call regularly (every UI frame is fine). Writes live-recorded hits into the project.
  // Returns true if the project changed, or if a sound that was being loaded is there now (its picture can be drawn).
  bool poll();

  bool dirty() const { return dirty_; }
  bool save(const char* path);     // atomic: writes a temp file, then renames
  // A preset or groove file (see content.h). One undo step; on an error nothing changes and `error` says where.
  bool importContent(const std::string& json, const ContentTarget& target, std::string& error, ContentInfo* info = nullptr);
  bool openProject(const char* path);      // loads a named project as one undo step: UNDO goes back to what was open
  bool saveCopy(const char* path) const;   // a second copy somewhere else (a named project); the autosave state is untouched
  bool load(const char* path);     // false if the file is missing or not a project. Files from build 5 (version 1) are converted.

 private:
  void commit();
  void switchDrumMode(bool toJungle);   // swaps pads, drum patterns and drive with the stored set of the other mode
  void playAuditions();
  void startPreview(std::unique_ptr<Project> p);
  bool syncSounds(const Project& p);    // gives the engine the pad samples and instruments of what is about to sound; true: something new
  uint64_t padKey(const Project& p, int pad) const;
  void useBreak(std::shared_ptr<const Sample> s, uint32_t id = 0);
  std::shared_ptr<const Sample> findBreak(uint32_t id) const;
  struct Break { uint32_t id; std::shared_ptr<const Sample> sample; };
  std::vector<Break> breaks_;      // the last few user breaks, so undo can bring one back
  uint32_t nextBreakId_ = 1, savedBreakId_ = 0;
  uint64_t appliedPad_[kNumPads] = {};   // what each pad of the engine plays right now (see padKey)
  int appliedStudio_[kNumSynths] = {};   // which instrument the Studio synth of each track has; 0 none
  bool waiting_ = false;                 // a sound is being loaded; poll() hands it over
  int auditionPad_ = -1, auditionSynth_ = -1;   // to be heard as soon as the new sound is there
  std::unique_ptr<Project> heard_;       // while something is previewed: what the engine plays instead of the project
  uint64_t wavePad_[kNumPads] = {};
  std::shared_ptr<const Sample> wave_[kNumPads];   // UI-side copies of the pad sounds, only for drawing
  Engine engine_;
  Project proj_;
  std::vector<Project> undo_, redo_;
  bool contentPart(const std::string& json, int from, int to, Scene& out, std::string& error, std::unique_ptr<Project>* applied = nullptr) const;
  bool dirty_ = false, previewing_ = false;
  int batch_ = 0;
};

}  // namespace ld
