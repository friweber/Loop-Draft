// Runs the plugin the way a host does, without a host: transport, outputs, automation, MIDI, state.
#include <cstdio>

#include "../src/Processor.h"
#include "loopdraft/content.h"
#include "loopdraft/studio.h"

namespace {

struct Head : juce::AudioPlayHead {
  bool playing = false;
  double ppq = 0.0, bpm = 120.0;
  juce::Optional<PositionInfo> getPosition() const override {
    PositionInfo info;
    info.setIsPlaying(playing);
    info.setPpqPosition(ppq);
    info.setBpm(bpm);
    return info;
  }
};

// What the message loop of a host would do: the processor's timer runs a few times.
void timers() {
  for (int i = 0; i < 4; ++i) { juce::Thread::sleep(45); juce::Timer::callPendingTimersSynchronously(); }
}

double level(const juce::AudioBuffer<float>& b, int channel) {
  double sum = 0.0;
  if (channel < b.getNumChannels()) {
    const float* x = b.getReadPointer(channel);
    for (int i = 0; i < b.getNumSamples(); ++i) sum += std::abs(double(x[i]));
  }
  return sum;
}

}  // namespace

int main() {
  juce::ScopedJuceInitialiser_GUI init;
  int fails = 0;
  const auto check = [&fails](bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++fails;
  };
  const double sr = 44100.0;
  const int block = 512;

  LoopMasterProcessor p;
  Head head;
  p.setPlayHead(&head);
  auto layout = p.getBusesLayout();
  for (int b = 1; b < layout.outputBuses.size(); ++b) layout.outputBuses.getReference(b) = juce::AudioChannelSet::stereo();
  check(p.setBusesLayout(layout), "all six stereo outputs can be switched on");
  p.setRateAndBufferSizeDetails(sr, block);
  p.prepareToPlay(sr, block);
  juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), block);
  juce::MidiBuffer midi;
  check(buf.getNumChannels() == 12, "twelve output channels");

  double mainOut = 0.0, drums = 0.0, bass = 0.0;
  const auto run = [&](int blocks) {
    mainOut = drums = bass = 0.0;
    for (int i = 0; i < blocks; ++i) {
      buf.clear();
      p.processBlock(buf, midi);
      midi.clear();
      mainOut += level(buf, 0); drums += level(buf, 2); bass += level(buf, 4);
      if (head.playing) head.ppq += double(block) * head.bpm / (60.0 * sr);
    }
  };

  run(50);
  check(mainOut < 1e-6, "silent while the host is stopped");
  head.playing = true;
  run(400);
  const double playingLevel = mainOut / 400.0;                 // per block
  check(mainOut > 1.0 && drums > 1.0, "plays with the host: main and drum output carry sound");
  check(p.hostLeads(), "the host leads");
  check(std::abs(p.shownBpm() - 120.0) < 1e-6, "shows the host's tempo");
  {
    const juce::ScopedLock sl(p.lock());
    check(p.session().engine().isPlaying(), "the sequencer runs");
    const int expect = int(std::floor(head.ppq * 4.0)) % (16 * int(p.session().project().scenes[0].bars));
    const int step = p.session().engine().currentStep();
    check(step == expect || step == (expect + 15) % 16 || step == expect - 1, "the step is where the host's position is");
  }

  const double drumsBefore = drums;
  p.params.getParameter("lvl0")->setValueNotifyingHost(0.0f);
  run(60);
  run(400);
  check(drums < drumsBefore * 0.001, "a host parameter pulls the drums down");
  p.params.getParameter("lvl0")->setValueNotifyingHost(0.8f);
  run(60);
  run(400);
  check(drums > drumsBefore * 0.5, "and up again");

  {  // Loop Master Live: the filter and a held effect act on the whole mix
    run(400);
    const double plain = mainOut;
    p.setLiveFilter(-1.0f);                                    // all highs off
    run(60); run(400);
    check(mainOut < plain * 0.8, "live: the filter takes sound away");
    p.setLiveFilter(0.0f);
    run(60); run(400);
    check(mainOut > plain * 0.8, "live: and gives it back in the middle");
    p.liveFx(2, true);                                         // CRUSH
    run(60); run(400);
    const double crushed = mainOut;
    check(std::abs(crushed - plain) > plain * 0.05 && p.liveFxHeld() == 2, "live: a held effect changes the mix");
    p.liveFx(2, false);
    run(60); run(400);
    check(std::abs(mainOut - plain) < std::abs(crushed - plain) * 0.6 && p.liveFxHeld() < 0, "live: let go, the mix is back");
    p.liveSolo(1);
    run(60); run(400);
    check(drums < plain * 0.001 && p.liveSoloed() == 1, "solo silences the other tracks");
    p.liveSolo(1);
    run(60); run(400);
    check(drums > 1.0 && p.liveSoloed() < 0, "and brings them back");
    check(p.liveMapName(LoopMasterProcessor::kLiveFilter).isEmpty(), "nothing is tied to a controller to begin with");
  }

  head.playing = false;
  run(600);                                                    // delay and reverb ring out
  run(50);
  check(mainOut / 50.0 < playingLevel * 1e-4, "quiet again after the host stopped");
  midi.addEvent(juce::MidiMessage::noteOn(1, 45, 0.9f), 0);
  run(40);
  check(bass > 0.5, "a MIDI note on channel 1 plays the bass");
  midi.addEvent(juce::MidiMessage::noteOff(1, 45), 0);
  run(300);
  midi.addEvent(juce::MidiMessage::noteOn(10, 36, 0.9f), 100);
  run(20);
  check(drums > 0.5, "a MIDI note on channel 10 plays the kick");

  {
    const juce::ScopedLock sl(p.lock());
    p.session().beginEdit();
    p.session().setDrumStep(0, 5, 3, 2);
    p.session().setParam(ld::P_BPM, 0, 97.0f);
    p.session().setSceneBars(7, 16);                       // groove H, sixteen bars, a pedal in slot six, a knob movement
    p.session().setDrumStep(7, 2, 255, 1);
    p.session().setFxSlot(1, 5, int(ld::FxType::TapeEcho), 0.4f, 0.5f, false);
    p.session().writeLanePoint(7, ld::fxSlotParamId(5, 2), 1, 64, 0.8f);
  }
  p.setSongMode(true);
  p.setSongLoop(true);
  p.midiFolder = "/somewhere/midi";
  p.setSongStartBar(9);
  p.liveMode = true; p.guideSeen = true; p.fewerControls = true;
  juce::MemoryBlock state;
  p.getStateInformation(state);
  check(state.getSize() > 1000, "state is written");

  LoopMasterProcessor q;
  q.setStateInformation(state.getData(), int(state.getSize()));
  {
    const juce::ScopedLock sl(q.lock());
    check(q.session().project().scenes[0].drums.steps[5][3] == 2 && std::abs(q.session().getParam(ld::P_BPM, 0) - 97.0f) < 0.01f,
          "the host's session brings the project back");
  }
  check(q.songMode(), "song mode comes back");
  check(q.songStartBar() == 9 && q.liveMode && q.guideSeen && q.fewerControls, "the song's first bar and the editor's settings come back");
  check(q.songLoop() && q.midiFolder == "/somewhere/midi", "and so do the song's end and the MIDI folder");
  {
    const juce::ScopedLock sl(q.lock());
    const ld::Project& pr = q.session().project();
    check(pr.scenes[7].bars == 16 && pr.scenes[7].drums.steps[2][255] == 1, "groove H keeps its sixteen bars");
    check(pr.fx[1].slots[5].type == ld::FxType::TapeEcho, "the sixth pedal slot is kept");
    check(pr.scenes[7].lanes[0].paramId == ld::fxSlotParamId(5, 2) && pr.scenes[7].lanes[0].points[64] == 0.8f, "a knob movement inside a groove is kept");
  }
  if (auto* sc = dynamic_cast<juce::AudioParameterChoice*>(q.params.getParameter("scene")))
    check(sc->choices.size() == 8, "eight grooves for the host to choose from");
  q.setRateAndBufferSizeDetails(96000.0, 256);
  q.prepareToPlay(96000.0, 256);
  {
    const juce::ScopedLock sl(q.lock());
    check(q.session().project().scenes[0].drums.steps[5][3] == 2, "the project survives a change of sample rate");
    check(std::abs(q.session().engine().sampleRate() - 96000.0) < 1.0, "the engine runs at the new rate");
  }
  check(!p.library().empty() && p.library().size() >= 100, "the library is inside the plugin");
  {
    const juce::String err = q.importLibrary(q.library().front(), 1, 0, true);
    check(err.isEmpty(), "a library entry loads");
  }

  {  // the techno database: every genre builds a song with something in every groove
    check(q.technoCount(0) == 10 && q.technoCount(1) == 120 && q.technoCount(2) == 3, "the techno database is inside the plugin");
    bool all = true, clean = true;
    for (int g = 0; g < 10; ++g) {
      const juce::String msg = q.technoGenre(g, true);
      clean = clean && !msg.contains("Not found");
      const juce::ScopedLock sl(q.lock());
      const ld::Project& pr = q.session().project();
      all = all && pr.chainLen == 12 && std::abs(pr.bpm - q.technoBpm(g)) < 0.01f && pr.activeSynths == 4;
      for (int s = 0; s < 6; ++s) {
        int hits = 0, notes = 0;
        for (const auto& row : pr.scenes[s].drums.steps) for (int st = 0; st < pr.scenes[s].bars * 16; ++st) hits += row[st] != 0;
        for (const auto& sy : pr.scenes[s].synth) notes += sy.count;
        all = all && hits > 0 && notes > 0 && pr.scenes[s].bars >= 2;
      }
      all = all && pr.scenes[3].synth[0].count > 0 && pr.scenes[3].synth[3].count > 0 && pr.fx[1].slots[0].type != ld::FxType::Off;
    }
    check(all, "every genre becomes a song: six grooves with drums and synths, a chain of twelve");
    check(clean, "every sound a genre asks for is in the library");
    for (int s = 0; s < 3; ++s) {
      q.technoStarter(s);
      const juce::ScopedLock sl(q.lock());
      const ld::Project& pr = q.session().project();
      bool ok = pr.chainLen >= 11;
      for (int i = 0; i < 4; ++i) ok = ok && pr.scenes[i].synth[0].count + pr.scenes[i].synth[1].count + pr.scenes[i].synth[2].count + pr.scenes[i].synth[3].count > 0;
      check(ok, "a starter song loads into A to D");
    }
    {
      const juce::ScopedLock sl(q.lock());
      ld::ModLfo lf; lf.paramId = ld::P_SYN_CUTOFF; lf.index = 0; lf.depth = 0.8f;
      q.session().setLfo(1, lf);
    }
    juce::MemoryBlock st; q.getStateInformation(st);
    LoopMasterProcessor r2; r2.setStateInformation(st.getData(), int(st.getSize()));
    const juce::ScopedLock sl(r2.lock());
    check(r2.session().project().lfos[1].paramId == ld::P_SYN_CUTOFF && r2.session().project().lfos[1].depth == 0.8f, "an LFO is kept with the project");
  }

  {  // the real instruments, and one example of every style
    LoopMasterProcessor r;
    Head still;
    r.setPlayHead(&still);
    r.setRateAndBufferSizeDetails(sr, block);
    r.prepareToPlay(sr, block);
    juce::AudioBuffer<float> out(r.getTotalNumOutputChannels(), block);
    juce::MidiBuffer notes;
    const auto hear = [&](int blocks, bool playing) {          // how loud the main output is, per sample
      double sum = 0.0;
      still.playing = playing;
      for (int i = 0; i < blocks; ++i) {
        out.clear();
        r.processBlock(out, notes);
        notes.clear();
        sum += level(out, 0);
        if (playing) still.ppq += double(block) * still.bpm / (60.0 * sr);
      }
      return sum / double(blocks * block);
    };
    const auto ready = [&r] { const juce::ScopedLock sl(r.lock()); r.session().finishLoading(); return !r.session().loadingSounds(); };
    check(&r.library() == &p.library(), "all instances share one library");
    int real = 0, realKits = 0, bands = 0;
    for (const auto& e : r.library()) { real += e.kind == "instrument" && e.real; realKits += e.kind == "drumkit" && e.real; }
    check(real == 53 && realKits == 9, "53 presets and 9 kits of real instruments are inside the plugin");
    bool whole = r.styles().size() == 37;
    for (const auto& st : r.styles()) { whole = whole && (st.genre >= 0 || (st.grooves.size() == 4 && st.chain.length() >= 4)); bands += st.band; }
    check(whole && bands == 16, "37 styles, 16 of them played by a band");

    bool sounds = true, tunes = true, once = true, quiet = true;
    for (int i = 0; i < int(r.styles().size()); ++i) {
      juce::String before;
      const auto all = [&r] { const juce::ScopedLock sl(r.lock()); return juce::String(ld::grooveToJson(r.session().project(), 0, "x", "", true)); };
      { const juce::ScopedLock sl(r.lock()); r.session().resetToDemo(); before = ld::grooveToJson(r.session().project(), 0, "x", "", false); }
      const juce::String start = all();
      for (bool tune : {false, true}) {                         // one UNDO brings back what was there
        r.applyStyle(i, tune);
        const juce::ScopedLock sl(r.lock());
        r.session().undo();
        if (all() != start) { once = false; std::printf("      %s: UNDO does not bring everything back\n", r.styles()[size_t(i)].name.toRawUTF8()); }
      }
      const juce::String said = r.applyStyle(i, false);
      const bool loaded = ready();
      {
        const juce::ScopedLock sl(r.lock());
        const ld::Project& pr = r.session().project();
        const juce::String after = ld::grooveToJson(pr, 0, "x", "", false);
        bool ok = loaded && !said.contains("could not") && !said.contains("Not found") && std::abs(pr.bpm - r.styles()[size_t(i)].bpm) < 0.01f
                  && before.fromFirstOccurrenceOf("\"steps\"", false, false) == after.fromFirstOccurrenceOf("\"steps\"", false, false);
        for (const auto& sp : pr.synths) ok = ok && (sp.mode != ld::SynthMode::Studio || ld::studioPeek(sp.studio) != nullptr);
        if (!ok) {
          std::printf("      %s: %s (loaded %d, %.1f BPM)\n", r.styles()[size_t(i)].name.toRawUTF8(), said.toRawUTF8(), int(loaded), double(pr.bpm));
          for (const auto& sp : pr.synths) if (sp.mode == ld::SynthMode::Studio) std::printf("        %s: %s\n", ld::soundName(sp), ld::studioPeek(sp.studio) ? "there" : (ld::studioFailed(sp.studio) ? "failed" : "not loaded"));
        }
        sounds = sounds && ok;
      }
      r.applyStyle(i, true);
      ready();
      {
        const juce::ScopedLock sl(r.lock());
        const ld::Project& pr = r.session().project();
        tunes = tunes && pr.chainLen >= 4;
        for (int c = 0; c < pr.chainLen; ++c) {
          const ld::Scene& sc = pr.scenes[pr.chain[c]];
          int something = 0;
          for (const auto& row : sc.drums.steps) for (int st = 0; st < sc.bars * 16; ++st) something += row[st] != 0;
          for (const auto& sy : sc.synth) something += sy.count;
          tunes = tunes && something > 0;
        }
      }
      still.bpm = double(r.styles()[size_t(i)].bpm); still.ppq = 0.0;
      const double loud = hear(260, true);
      if (loud < 0.004) { quiet = false; std::printf("      %s: only %.4f\n", r.styles()[size_t(i)].name.toRawUTF8(), loud); }
      hear(5, false);
    }
    check(sounds, "every style sets up its sounds, and the grooves keep their notes");
    check(tunes, "every style writes its tune: no groove of the song is empty");
    check(once, "each of that is one step for UNDO");
    check(quiet, "every style is heard");

    {  // listening: the sound of the style, not of the project's knobs, and nothing is changed
      int jazz = 0;
      for (int i = 0; i < int(r.styles().size()); ++i) if (r.styles()[size_t(i)].name == "Jazz Swing") jazz = i;
      size_t depth;
      { const juce::ScopedLock sl(r.lock()); r.session().resetToDemo(); r.session().setParam(ld::P_SYN_CUTOFF, 0, 200.0f); depth = r.session().undoDepth(); }
      timers();              // the knobs follow
      still.bpm = 80.0; still.ppq = 0.0;
      check(r.listenStyle(jazz).isEmpty() && ready(), "a style can be listened to");
      const double heard = hear(600, true);
      { const juce::ScopedLock sl(r.lock()); check(r.session().undoDepth() == depth && r.session().project().synths[0].mode != ld::SynthMode::Studio, "and the project stays as it is"); r.session().preview(nullptr); }
      hear(400, false);
      r.applyStyle(jazz, true); ready();
      timers();
      still.ppq = 0.0;
      const double taken = hear(600, true);
      check(heard > 0.004 && std::abs(heard / taken - 1.0) < 0.1, "it sounds the same before and after it is taken");
      hear(600, false);
    }
    {  // played from a keyboard
      { const juce::ScopedLock sl(r.lock()); r.session().setStudioInstrument(1, 1); }
      ready();
      timers();
      const auto play = [&](int velocity, bool pedal) {
        if (pedal) notes.addEvent(juce::MidiMessage::controllerEvent(2, 64, 127), 0);
        notes.addEvent(juce::MidiMessage::noteOn(2, 60, juce::uint8(velocity)), 1);
        const double first = hear(20, false);
        notes.addEvent(juce::MidiMessage::noteOff(2, 60), 0);
        hear(80, false);
        const double after = hear(20, false);
        notes.addEvent(juce::MidiMessage::controllerEvent(2, 64, 0), 0);
        hear(300, false);
        return std::make_pair(first, after);
      };
      const auto soft = play(30, false), hard = play(120, false), held = play(120, true);
      check(hard.first > 3.0 * soft.first && soft.first > 1e-5, "a real piano answers to how hard a key is played");
      check(held.second > 20.0 * hard.second && held.second > 1e-4, "the sustain pedal holds its notes");
      check(hear(20, false) < 1e-4, "and lets them go");
    }
    {  // a DAW opens the project and renders at once, faster than anybody listens
      juce::MemoryBlock st;
      r.getStateInformation(st);
      LoopMasterProcessor w;
      Head roll;
      roll.playing = true; roll.bpm = 80.0;
      w.setPlayHead(&roll);
      w.setStateInformation(st.getData(), int(st.getSize()));
      w.setNonRealtime(true);
      w.setRateAndBufferSizeDetails(sr, block);
      w.prepareToPlay(sr, block);
      { const juce::ScopedLock sl(w.lock()); check(!w.session().loadingSounds(), "a render waits until every recording is there"); }
      juce::AudioBuffer<float> b2(w.getTotalNumOutputChannels(), block);
      juce::MidiBuffer none;
      double sum = 0.0;
      for (int i = 0; i < 20; ++i) { b2.clear(); w.processBlock(b2, none); sum += level(b2, 0); roll.ppq += double(block) * 80.0 / (60.0 * sr); }
      check(sum / double(20 * block) > 0.002, "and starts with sound");
      const juce::ScopedLock sl(w.lock());
      check(juce::String(ld::soundName(w.session().project().synths[0])) == juce::String(ld::soundName(r.session().project().synths[0])), "a sound keeps its name in the host's session");
    }
  }

  std::printf("\n%s\n", fails ? "SELF-TEST FAILED" : "self-test passed");
  return fails ? 1 : 0;
}
