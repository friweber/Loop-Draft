#include "Processor.h"

#include "Editor.h"
#include "Techno.h"

namespace {
#if LOOP_LIVE
const char* const kTrackNames[ld::kNumTracks] = {"Drums", "TD-3", "Lead", "Syn 3", "MiniFreak"};
#else
const char* const kTrackNames[ld::kNumTracks] = {"Drums", "Bass", "Lead", "Syn 3", "Syn 4"};
#endif
}

juce::AudioProcessorValueTreeState::ParameterLayout LoopMasterProcessor::createLayout() {
  using Float = juce::AudioParameterFloat;
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  const auto unit = [](float hi) { return juce::NormalisableRange<float>(0.0f, hi, 0.0f); };
  layout.add(std::make_unique<Float>(juce::ParameterID{"master", 1}, "Master", unit(1.0f), 0.8f));
  for (int t = 0; t < ld::kNumTracks; ++t) {
    const juce::String n = kTrackNames[t], i(t);
    layout.add(std::make_unique<Float>(juce::ParameterID{"lvl" + i, 1}, n + " Level", unit(1.0f), 0.8f));
    layout.add(std::make_unique<Float>(juce::ParameterID{"drv" + i, 1}, n + " Drive", unit(1.0f), 0.0f));
    layout.add(std::make_unique<Float>(juce::ParameterID{"dly" + i, 1}, n + " Delay Send", unit(0.8f), 0.0f));
    layout.add(std::make_unique<Float>(juce::ParameterID{"rev" + i, 1}, n + " Reverb Send", unit(0.8f), 0.0f));
  }
  for (int s = 0; s < ld::kNumSynths; ++s) {
    const juce::String n = kTrackNames[s + 1], i(s);
    juce::NormalisableRange<float> cut(80.0f, 8000.0f, 0.0f);
    cut.setSkewForCentre(900.0f);
    layout.add(std::make_unique<Float>(juce::ParameterID{"cut" + i, 1}, n + " Cutoff", cut, 2000.0f));
    layout.add(std::make_unique<Float>(juce::ParameterID{"res" + i, 1}, n + " Resonance", juce::NormalisableRange<float>(0.5f, 15.0f, 0.0f), 1.0f));
  }
  layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"scene", 1}, "Scene", juce::StringArray{"A", "B", "C", "D", "E", "F", "G", "H"}, 0));
  layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"sync", 1}, "Follow Host", true));
  layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"miditrack", 1}, "MIDI Plays",
             juce::StringArray{"By Channel", "Drums", "Bass", "Lead", "Syn 3", "Syn 4"}, 0));
  return layout;
}

LoopMasterProcessor::LoopMasterProcessor()
    : juce::AudioProcessor(BusesProperties()
#if LOOP_LIVE
          .withInput("Instruments", juce::AudioChannelSet::stereo(), true)
#endif
          .withOutput("Main", juce::AudioChannelSet::stereo(), true)
          .withOutput("Drums", juce::AudioChannelSet::stereo(), false)
          .withOutput("Bass", juce::AudioChannelSet::stereo(), false)
          .withOutput("Lead", juce::AudioChannelSet::stereo(), false)
          .withOutput("Syn 3", juce::AudioChannelSet::stereo(), false)
          .withOutput("Syn 4", juce::AudioChannelSet::stereo(), false)),
      params(*this, nullptr, "PARAMS", createLayout()) {
  session_ = std::make_unique<ld::Session>(rate_);
  session_->loadStartPreset();
  scratch_.assign(size_t(ld::kNumTracks) * 2 * kScratchFrames, 0.0f);
#if LOOP_LIVE
  inA_.assign(16384, 0.0f); inB_.assign(16384, 0.0f);
  loop_.assign(size_t(48000) * 34, 0.0f);                      // eight bars at 60 BPM, with room for 48 kHz; resized in prepareToPlay
#endif

  const auto add = [this](const juce::String& id, int pid, int index) {
    maps_.push_back({id, pid, index});
    raw_.push_back(params.getRawParameterValue(id));
    mapParam_.push_back(params.getParameter(id));
  };
  add("master", ld::P_MASTER, 0);
  for (int t = 0; t < ld::kNumTracks; ++t) {
    const juce::String i(t);
    add("lvl" + i, ld::P_FX_LEVEL, t);
    add("drv" + i, ld::P_FX_DRIVE, t);
    add("dly" + i, ld::P_FX_DELAY, t);
    add("rev" + i, ld::P_FX_REVERB, t);
  }
  for (int s = 0; s < ld::kNumSynths; ++s) {
    const juce::String i(s);
    add("cut" + i, ld::P_SYN_CUTOFF, s);
    add("res" + i, ld::P_SYN_RES, s);
  }
  lastParam_.assign(maps_.size(), 0.0f);
  lastSess_.assign(maps_.size(), 0.0f);
  sceneRaw_ = params.getRawParameterValue("scene");
  syncRaw_ = params.getRawParameterValue("sync");
  midiTrackRaw_ = params.getRawParameterValue("miditrack");
  session_->engine().setSongLoop(false);          // in a host the song ends where it ends
  for (auto& ch : noteTaken_) for (auto& n : ch) n.store(false);
  for (auto& c : pedalTaken_) c.store(false);

  adoptProjectValues();
  startTimerHz(30);
}

LoopMasterProcessor::~LoopMasterProcessor() { stopTimer(); }

juce::RangedAudioParameter* LoopMasterProcessor::hostParam(int paramId, int index) const {
  for (size_t i = 0; i < maps_.size(); ++i)
    if (maps_[i].pid == paramId && maps_[i].index == index) return mapParam_[i];
  return nullptr;
}

// After a project arrived (start, load, state from the host): the host parameters show what the project holds.
void LoopMasterProcessor::adoptProjectValues() {
  const juce::ScopedLock sl(sessionLock_);
  for (size_t i = 0; i < maps_.size(); ++i) {
    const float sv = session_->getParam(maps_[i].pid, maps_[i].index);
    mapParam_[i]->setValueNotifyingHost(mapParam_[i]->convertTo0to1(sv));
    lastParam_[i] = raw_[i]->load();
    lastSess_[i] = sv;
  }
}

void LoopMasterProcessor::timerCallback() {
  const juce::ScopedLock sl(sessionLock_);
  session_->poll();
  {  // keys and knobs of a controller that are tied to something live
    const auto scope = liveFifo_.read(liveFifo_.getNumReady());
    const auto handle = [this](const LiveEvent& ev) {
      const bool isNote = ev.kind == 2, down = isNote ? ev.val > 0 : ev.val >= 64;
      const int want = learn_.load();
      if (want >= 0 && want < kLiveTargets) {
        if (isNote && !down) return;
        liveMap_[want] = LiveMap{int(ev.kind), int(ev.ch), int(ev.num)};
        learn_.store(-1);
        rebuildNoteMap();
        return;
      }
      for (int t = 0; t < kLiveTargets; ++t)
        if (liveMap_[t].kind == int(ev.kind) && liveMap_[t].ch == int(ev.ch) && liveMap_[t].num == int(ev.num)) applyLive(t, int(ev.val), isNote, down);
    };
    for (int i = 0; i < scope.blockSize1; ++i) handle(liveEvents_[scope.startIndex1 + i]);
    for (int i = 0; i < scope.blockSize2; ++i) handle(liveEvents_[scope.startIndex2 + i]);
  }
  if (!session_->previewing()) foreignSound_.store(false);
  followProject();
  if (!hostLeads_.load()) shownBpm_.store(double(session_->getParam(ld::P_BPM, 0)));
}

// A host parameter that moved (automation, a control in the editor) goes into the project.
// A project value that moved (undo, a preset from the library) goes to the host parameter.
void LoopMasterProcessor::followProject() {
  for (size_t i = 0; i < maps_.size(); ++i) {
    const float pv = raw_[i]->load();
    const float sv = session_->getParam(maps_[i].pid, maps_[i].index);
    const float span = mapParam_[i]->getNormalisableRange().getRange().getLength();
    const float eps = span * 1e-4f;
    if (std::abs(pv - lastParam_[i]) > eps) {
      if (std::abs(sv - pv) > eps) session_->setParam(maps_[i].pid, maps_[i].index, pv);
      lastParam_[i] = pv;
      lastSess_[i] = session_->getParam(maps_[i].pid, maps_[i].index);
    } else if (std::abs(sv - lastSess_[i]) > eps) {
      mapParam_[i]->setValueNotifyingHost(mapParam_[i]->convertTo0to1(sv));
      lastParam_[i] = raw_[i]->load();
      lastSess_[i] = sv;
    }
  }
}

void LoopMasterProcessor::setNonRealtime(bool offline) noexcept {
  juce::AudioProcessor::setNonRealtime(offline);
  if (!offline) return;
  const juce::ScopedLock sl(sessionLock_);                      // a render does not wait for anybody: every sound has to be there
  session_->finishLoading();
}

void LoopMasterProcessor::prepareToPlay(double sampleRate, int) {
  const juce::ScopedLock sl(sessionLock_);
  if (sampleRate <= 0.0 || std::abs(sampleRate - rate_) < 0.5) {
    if (isNonRealtime()) session_->finishLoading();
    return;
  }
  // The engine is built for one sample rate: a new session takes over the project.
  juce::MemoryBlock project, breakWav;
  const bool have = projectToMemory(project, breakWav);
  auto fresh = std::make_unique<ld::Session>(sampleRate);
  {
    const juce::SpinLock::ScopedLockType swap(swapLock_);
    session_.swap(fresh);
    rate_ = sampleRate;
  }
  if (have) projectFromMemory(project.getData(), project.getSize(), breakWav.getData(), breakWav.getSize());
  else session_->loadStartPreset();
  session_->engine().setSongMode(songMode_.load());
  session_->engine().setSongLoop(songLoop_.load());
  session_->engine().setDjFilter(djFilter_);
  if (isNonRealtime()) session_->finishLoading();
  lastScene_ = -1;
}

bool LoopMasterProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
  if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
#if LOOP_LIVE
  { const auto in = layouts.getMainInputChannelSet(); if (!in.isDisabled() && in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono()) return false; }
#endif
  for (int b = 1; b < layouts.outputBuses.size(); ++b) {
    const auto& set = layouts.outputBuses.getReference(b);
    if (!set.isDisabled() && set != juce::AudioChannelSet::stereo()) return false;
  }
  return layouts.inputBuses.isEmpty();
}

void LoopMasterProcessor::handleMidi(const juce::MidiMessage& m) {
  ld::Engine& e = session_->engine();
  const int target = int(midiTrackRaw_->load() + 0.5f);       // 0 by channel, 1 drums, 2.. synths
  int track;                                                    // 0 drums, 1.. synths
  if (target == 0) {
    const int ch = m.getChannel();                              // 1..16
    track = ch == 10 ? 0 : (ch >= 1 && ch <= ld::kNumSynths ? ch : 1);
  } else {
    track = target - 1;
  }
  // Loop Master Live: controllers, and the notes that are tied to something, go to the message thread
  const int chan = juce::jlimit(1, 16, m.getChannel());
  const bool learning = learn_.load(std::memory_order_relaxed) >= 0;
  if (track > 0 && m.isPitchWheel()) { e.rtBend(track - 1, float(m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f); return; }   // two semitones either way
  if (track > 0 && m.isSustainPedalOn() + m.isSustainPedalOff() > 0 && !learning && !pedalTaken_[chan - 1].load(std::memory_order_relaxed)) {
    e.rtSustain(track - 1, m.isSustainPedalOn());
    return;
  }
  if (m.isController() || ((m.isNoteOn() || m.isNoteOff()) && (learning || noteTaken_[chan - 1][m.getNoteNumber()].load(std::memory_order_relaxed)))) {
    if (m.isController() && (m.getControllerNumber() >= 120)) { if (m.isAllNotesOff() || m.isAllSoundOff()) e.rtAllNotesOff(); return; }
    const auto scope = liveFifo_.write(1);
    if (scope.blockSize1 > 0)
      liveEvents_[scope.startIndex1] = LiveEvent{uint8_t(m.isController() ? 1 : 2), uint8_t(chan),
                                                 uint8_t(m.isController() ? m.getControllerNumber() : m.getNoteNumber()),
                                                 uint8_t(m.isController() ? m.getControllerValue() : (m.isNoteOn() ? m.getVelocity() : 0))};
    return;
  }
  if (m.isNoteOn()) {
    const int vel = ld::keyVel(m.getVelocity());
    if (track == 0) {
      const int pad = e.rtPadForMidiNote(m.getNoteNumber());
      if (pad >= 0) e.rtTriggerPad(pad, vel);
    } else {
      e.rtNoteOn(track - 1, m.getNoteNumber(), vel);
    }
  } else if (m.isNoteOff()) {
    if (track > 0) e.rtNoteOff(track - 1, m.getNoteNumber());
  } else if (m.isAllNotesOff() || m.isAllSoundOff()) {
    e.rtAllNotesOff();
  }
}

void LoopMasterProcessor::renderSpan(juce::AudioBuffer<float>& buffer, int start, int count) {
  ld::Engine& e = session_->engine();
  auto mainBus = getBusBuffer(buffer, false, 0);
  while (count > 0) {
    const int n = juce::jmin(count, kScratchFrames);
    float* tl[ld::kNumTracks];
    float* tr[ld::kNumTracks];
    for (int t = 0; t < ld::kNumTracks; ++t) {
      auto bus = getBusBuffer(buffer, false, 1 + t);
      if (bus.getNumChannels() >= 2) {
        tl[t] = bus.getWritePointer(0) + start;
        tr[t] = bus.getWritePointer(1) + start;
      } else {                                                  // not connected: somewhere harmless
        tl[t] = scratch_.data() + size_t(2 * t) * kScratchFrames;
        tr[t] = scratch_.data() + size_t(2 * t + 1) * kScratchFrames;
      }
    }
    e.setTrackOutputs(tl, tr);
#if LOOP_LIVE
    const bool reach = start + n <= rigFrames_;                // the instruments outside, for exactly these samples
    e.setExternal(0, reach && rig.bassMode.load(std::memory_order_relaxed) != 0 ? inA_.data() + start : nullptr);
    e.setExternal(3, reach && rig.freakOn.load(std::memory_order_relaxed) ? inB_.data() + start : nullptr);
#endif
    e.render(mainBus.getWritePointer(0) + start, mainBus.getWritePointer(1) + start, n);
#if LOOP_LIVE
    { const int got = e.takeEvents(evs_ + evN_, 512 - evN_); for (int i = 0; i < got; ++i) evs_[evN_ + i].frame += start; evN_ += got; }
#endif
    start += n;
    count -= n;
  }
}

void LoopMasterProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
  juce::ScopedNoDenormals noDenormals;
  const int frames = buffer.getNumSamples();
  const juce::SpinLock::ScopedTryLockType swap(swapLock_);
  if (!swap.isLocked() || getBusBuffer(buffer, false, 0).getNumChannels() < 2) {   // a session is being replaced
    buffer.clear();
    return;
  }
  ld::Engine& e = session_->engine();
#if LOOP_LIVE
  rigBefore(buffer, frames);
#endif

  // host clock
  bool leads = false, plays = false;
  if (syncRaw_->load() > 0.5f) {
    if (auto* ph = getPlayHead()) {
      if (const auto pos = ph->getPosition()) {
        const auto ppq = pos->getPpqPosition();
        const auto bpm = pos->getBpm();
        if (ppq.hasValue() && bpm.hasValue()) {
          e.hostTransport(pos->getIsPlaying(), *ppq - (songMode_.load() ? double(songStartBar_.load() - 1) * 4.0 : 0.0), *bpm);
          shownBpm_.store(*bpm);
          leads = true;
          plays = pos->getIsPlaying();
        }
      }
    }
  }
  if (!leads) e.hostTransportOff();
  hostLeads_.store(leads);
  hostPlays_.store(plays);

  // host automation
  if (foreignSound_.load(std::memory_order_relaxed)) e.rtClearOverrides();   // the levels and filters belong to the sounds that are heard
  else for (size_t i = 0; i < maps_.size(); ++i) e.rtSetOverride(maps_[i].pid, maps_[i].index, raw_[i]->load());
  const int scene = juce::jlimit(0, ld::kNumScenes - 1, int(sceneRaw_->load() + 0.5f));
  if (scene != lastScene_) { e.rtQueueScene(scene); lastScene_ = scene; }

  // notes land on their sample
  int done = 0;
  for (const auto meta : midi) {
    const int at = juce::jlimit(0, frames, meta.samplePosition);
    if (at > done) { renderSpan(buffer, done, at - done); done = at; }
    handleMidi(meta.getMessage());
  }
  if (frames > done) renderSpan(buffer, done, frames - done);
  midi.clear();
#if LOOP_LIVE
  rigAfter(midi, frames);
#endif
}

#if LOOP_LIVE
// Before the engine runs: what comes in from the two instruments, at their gains, and the looper on the second.
void LoopMasterProcessor::rigBefore(juce::AudioBuffer<float>& buffer, int frames) {
  ld::Engine& e = session_->engine();
  const auto in = getBusBuffer(buffer, true, 0);
  const int nIn = in.getNumChannels();
  rigFrames_ = juce::jmin(frames, int(inA_.size()));
  const bool sw = rig.swapped.load(std::memory_order_relaxed) && nIn > 1;
  const float* a = nIn > 0 ? in.getReadPointer(sw ? 1 : 0) : nullptr;
  const float* b = nIn > 1 ? in.getReadPointer(sw ? 0 : 1) : nullptr;
  const float ga = juce::Decibels::decibelsToGain(rig.gainA.load(std::memory_order_relaxed)), gb = juce::Decibels::decibelsToGain(rig.gainB.load(std::memory_order_relaxed));
  const int state = rig.loopState.load(std::memory_order_relaxed);
  const float lvl = rig.loopLevel.load(std::memory_order_relaxed);
  const bool run = wasPlaying_;
  float pa = 0.0f, pb = 0.0f;
  for (int i = 0; i < rigFrames_; ++i) {
    const float x = a ? a[i] * ga : 0.0f;
    float y = b ? b[i] * gb : 0.0f;
    pa = juce::jmax(pa, std::fabs(x)); pb = juce::jmax(pb, std::fabs(y));
    if (run) {
      if (state == 2) { if (loopAt_ < int(loop_.size())) loop_[size_t(loopAt_++)] = y; }
      else if (state >= 3 && loopLen_ > 0) {
        const float was = loop_[size_t(loopAt_)];
        if (state == 4) loop_[size_t(loopAt_)] = was + y;
        y += was * lvl;
        if (++loopAt_ >= loopLen_) loopAt_ = 0;
      }
    }
    inA_[size_t(i)] = x; inB_[size_t(i)] = y;
  }
  rig.peakA.store(juce::jmax(pa, rig.peakA.load(std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
  rig.peakB.store(juce::jmax(pb, rig.peakB.load(std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
  if (loopLen_ > 0) rig.loopPos.store(float(loopAt_) / float(loopLen_), std::memory_order_relaxed);
  e.setMidiOut(0, rig.bassMode.load(std::memory_order_relaxed) == 1);
  evN_ = 0;
}

// After it: the looper follows the bars, and clock, start, stop and the bass synth's notes go out as MIDI.
void LoopMasterProcessor::rigAfter(juce::MidiBuffer& midi, int frames) {
  ld::Engine& e = session_->engine();
  const bool playing = e.isPlaying();
  const bool clock = rig.clock.load(std::memory_order_relaxed);
  const int mode = rig.bassMode.load(std::memory_order_relaxed);
  const int ch = juce::jlimit(1, 16, rig.channel.load(std::memory_order_relaxed)) - 1;
  int state = rig.loopState.load(std::memory_order_relaxed);
  switch (rig.loopAsk.exchange(0, std::memory_order_relaxed)) {
    case 1: state = state == 0 ? 1 : (state == 1 ? 0 : (state == 3 ? 4 : (state == 4 ? 3 : state))); break;
    case 2: state = 0; loopLen_ = 0; loopAt_ = 0; rig.loopPos.store(0.0f, std::memory_order_relaxed); break;
    default: break;
  }
  const auto later = [this](juce::int64 at, int a, int b, int c) {
    if (pendN_ < 512) pend_[pendN_++] = Pending{at, {juce::uint8(a), juce::uint8(b), juce::uint8(c)}};
  };
  if (playing && !wasPlaying_) {
    if (clock) later(blockPos_ + (evN_ > 0 ? evs_[0].frame : 0), 0xFA, 0, 0);           // start
    if (state >= 3) loopAt_ = 0;                               // the loop begins with the song
  }
  for (int i = 0; i < evN_; ++i) {
    const ld::Engine::OutEvent& ev = evs_[i];
    const juce::int64 at = blockPos_ + ev.frame;
    if (ev.synth < 0) {
      if (clock) for (int k = 0; k < 6; ++k) later(at + juce::int64(k) * ev.gate / 6, 0xF8, 0, 0);   // six ticks to a sixteenth
      if (ev.midi % 16 == 0) {                                 // a bar begins
        if (state == 1) { state = 2; loopAt_ = 0; barsLeft_ = juce::jlimit(1, 8, rig.loopBars.load(std::memory_order_relaxed)); }
        else if (state == 2 && --barsLeft_ <= 0) { loopLen_ = loopAt_; loopAt_ = 0; state = loopLen_ > 0 ? 3 : 0; }
      }
    } else if (mode == 1 && ev.synth == 0) {
      const int note = juce::jlimit(0, 127, int(ev.midi));
      later(at, 0x90 | ch, note, ev.vel >= 2 ? 127 : 84);      // an accent is a hard hit
      later(at + juce::jmax(1, int(ev.gate)), 0x80 | ch, note, 0);   // a note that is slid into is held past the next one's start: that is the slide
    }
  }
  if (!playing && wasPlaying_) {                               // stop: every note off now, the clock stops
    int kept = 0;
    for (int i = 0; i < pendN_; ++i) if ((pend_[i].d[0] & 0xF0) == 0x80) { pend_[i].at = blockPos_; pend_[kept++] = pend_[i]; }
    pendN_ = kept;
    if (clock) later(blockPos_, 0xFC, 0, 0);
    if (state == 2) { state = 0; loopLen_ = 0; }
  }
  // what is due in this block goes out; note-offs before note-ons that fall on the same sample
  const juce::int64 end = blockPos_ + frames;
  for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; i < pendN_; ++i) {
      const Pending& pe = pend_[i];
      const bool off = (pe.d[0] & 0xF0) == 0x80;
      if (pe.at >= end || off != (pass == 0)) continue;
      const int f = int(juce::jlimit<juce::int64>(0, frames - 1, pe.at - blockPos_));
      if (pe.d[0] >= 0xF8) midi.addEvent(juce::MidiMessage(int(pe.d[0])), f);
      else midi.addEvent(juce::MidiMessage(int(pe.d[0]), int(pe.d[1]), int(pe.d[2])), f);
    }
  int kept = 0;
  for (int i = 0; i < pendN_; ++i) if (pend_[i].at >= end) pend_[kept++] = pend_[i];
  pendN_ = kept;
  blockPos_ = end;
  wasPlaying_ = playing;
  rig.loopState.store(state, std::memory_order_relaxed);
}
#endif

juce::AudioProcessorEditor* LoopMasterProcessor::createEditor() { return new LoopMasterEditor(*this); }

// ---- project in and out ----

bool LoopMasterProcessor::projectToMemory(juce::MemoryBlock& project, juce::MemoryBlock& breakWav) {
  const juce::File tmp = juce::File::createTempFile(".ldp");
  const juce::File brk(tmp.getFullPathName() + ".break.wav");
  bool ok = session_->saveCopy(tmp.getFullPathName().toRawUTF8());
  if (ok) ok = tmp.loadFileAsData(project);
  if (ok && brk.existsAsFile()) brk.loadFileAsData(breakWav);
  tmp.deleteFile();
  brk.deleteFile();
  return ok && project.getSize() > 0;
}

bool LoopMasterProcessor::projectFromMemory(const void* project, size_t projectSize, const void* breakWav, size_t breakSize) {
  if (!project || projectSize == 0) return false;
  const juce::File tmp = juce::File::createTempFile(".ldp");
  const juce::File brk(tmp.getFullPathName() + ".break.wav");
  bool ok = tmp.replaceWithData(project, projectSize);
  if (ok && breakWav && breakSize > 0) brk.replaceWithData(breakWav, breakSize);
  if (ok) ok = session_->load(tmp.getFullPathName().toRawUTF8());
  tmp.deleteFile();
  brk.deleteFile();
  return ok;
}

void LoopMasterProcessor::getStateInformation(juce::MemoryBlock& destData) {
  const juce::ScopedLock sl(sessionLock_);
  juce::ValueTree root("LoopMaster");
  root.setProperty("version", 1, nullptr);
  root.setProperty("songMode", songMode_.load(), nullptr);
  root.setProperty("songLoop", songLoop_.load(), nullptr);
  root.setProperty("midiFolder", midiFolder, nullptr);
  root.setProperty("songStartBar", songStartBar_.load(), nullptr);
  root.setProperty("liveMode", liveMode, nullptr);
  root.setProperty("guideSeen", guideSeen, nullptr);
  root.setProperty("fewerControls", fewerControls, nullptr);
  root.setProperty("skin", skin, nullptr);
  root.setProperty("rigBass", rig.bassMode.load(), nullptr);
  root.setProperty("rigChannel", rig.channel.load(), nullptr);
  root.setProperty("rigClock", rig.clock.load(), nullptr);
  root.setProperty("rigSwapped", rig.swapped.load(), nullptr);
  root.setProperty("rigFreak", rig.freakOn.load(), nullptr);
  root.setProperty("rigGainA", double(rig.gainA.load()), nullptr);
  root.setProperty("rigGainB", double(rig.gainB.load()), nullptr);
  root.setProperty("rigLoopBars", rig.loopBars.load(), nullptr);
  {
    juce::String map;
    for (const auto& lm : liveMap_) map << lm.kind << ":" << lm.ch << ":" << lm.num << ",";
    root.setProperty("liveMap", map, nullptr);
  }
  juce::MemoryBlock project, breakWav;
  if (projectToMemory(project, breakWav)) {
    root.setProperty("project", project, nullptr);
    if (breakWav.getSize() > 0) root.setProperty("break", breakWav, nullptr);
  }
  root.appendChild(params.copyState(), nullptr);
  juce::MemoryOutputStream out(destData, false);
  root.writeToStream(out);
}

void LoopMasterProcessor::setStateInformation(const void* data, int sizeInBytes) {
  if (!data || sizeInBytes <= 0) return;
  const juce::ValueTree root = juce::ValueTree::readFromData(data, size_t(sizeInBytes));
  if (!root.isValid() || !root.hasType("LoopMaster")) return;
  const juce::ScopedLock sl(sessionLock_);
  if (const auto* project = root.getProperty("project").getBinaryData()) {
    const auto* brk = root.getProperty("break").getBinaryData();
    projectFromMemory(project->getData(), project->getSize(), brk ? brk->getData() : nullptr, brk ? brk->getSize() : 0);
  }
  setSongMode(bool(root.getProperty("songMode", false)));
  setSongLoop(bool(root.getProperty("songLoop", false)));
  midiFolder = root.getProperty("midiFolder", juce::String()).toString();
  setSongStartBar(int(root.getProperty("songStartBar", 1)));
  liveMode = bool(root.getProperty("liveMode", false));
  guideSeen = bool(root.getProperty("guideSeen", false));
  fewerControls = bool(root.getProperty("fewerControls", false));
  skin = int(root.getProperty("skin", 0));
  rig.bassMode = juce::jlimit(0, 2, int(root.getProperty("rigBass", 1)));
  rig.channel = juce::jlimit(1, 16, int(root.getProperty("rigChannel", 1)));
  rig.clock = bool(root.getProperty("rigClock", true));
  rig.swapped = bool(root.getProperty("rigSwapped", false));
  rig.freakOn = bool(root.getProperty("rigFreak", true));
  rig.gainA = float(double(root.getProperty("rigGainA", 0.0)));
  rig.gainB = float(double(root.getProperty("rigGainB", 0.0)));
  rig.loopBars = juce::jlimit(1, 8, int(root.getProperty("rigLoopBars", 4)));
  {
    juce::StringArray parts;
    parts.addTokens(root.getProperty("liveMap", juce::String()).toString(), ",", "");
    const juce::ScopedLock sl(sessionLock_);
    for (int t = 0; t < kLiveTargets; ++t) {
      liveMap_[t] = LiveMap{};
      if (t >= parts.size()) continue;
      juce::StringArray f;
      f.addTokens(parts[t], ":", "");
      if (f.size() == 3) liveMap_[t] = LiveMap{juce::jlimit(0, 2, f[0].getIntValue()), juce::jlimit(0, 16, f[1].getIntValue()), juce::jlimit(0, 127, f[2].getIntValue())};
    }
    rebuildNoteMap();
  }
  const juce::ValueTree saved = root.getChildWithName(params.state.getType());
  if (saved.isValid()) params.replaceState(saved);
  // The project is the truth for the controls it holds; the saved parameters agree with it anyway.
  adoptProjectValues();
  lastScene_ = -1;
}

bool LoopMasterProcessor::openProjectFile(const juce::File& f) {
  const juce::ScopedLock sl(sessionLock_);
  return session_->openProject(f.getFullPathName().toRawUTF8());
}

bool LoopMasterProcessor::saveProjectFile(const juce::File& f) {
  const juce::ScopedLock sl(sessionLock_);
  return session_->saveCopy(f.getFullPathName().toRawUTF8());
}

juce::String LoopMasterProcessor::importLibrary(const LibraryEntry& entry, int scene, int synth, bool tempoAndKey) {
  const juce::ScopedLock sl(sessionLock_);
  ld::ContentTarget target;
  target.scene = scene;
  target.synth = synth;
  target.tempoAndKey = tempoAndKey;
  std::string err;
  if (!session_->importContent(entry.text(), target, err)) return juce::String(err.empty() ? "could not be loaded" : err);
  followProject();                                              // so the new sound is not heard with the old one's filter and level
  return {};
}

// ---- styles, and listening before taking ----

juce::String LoopMasterProcessor::applyStyle(int index, bool tune) {
  if (index < 0 || index >= int(styles().size())) return "That style is not here.";
  const StyleEntry& st = styles()[size_t(index)];
  const juce::ScopedLock sl(sessionLock_);
  juce::String msg;
  if (st.genre >= 0) {
    msg = technoGenre(st.genre, tune);
  } else {
    ld::Session& s = *session_;
    const int count = juce::jmin(int(ld::kNumScenes), int(st.grooves.size()));
    std::string err;
    s.beginBatch();
    if (!tune) {
      s.importContentSounds(library()[size_t(st.grooves[0])].text(), err, true);
    } else {
      for (int i = 0; i < count && err.empty(); ++i) {
        s.clearScene(i);
        s.setSceneBars(i, 1);                                   // the groove decides how long it is
        ld::ContentTarget t;
        t.scene = i; t.tempoAndKey = i == 0;
        s.importContent(library()[size_t(st.grooves[size_t(i)])].text(), t, err);
      }
      int chain[ld::kMaxChain], len = 0;
      for (int i = 0; i < st.chain.length() && len < ld::kMaxChain; ++i) {
        const int sc = int(st.chain[i]) - int('A');
        if (sc >= 0 && sc < count) chain[len++] = sc;
      }
      if (err.empty() && len > 0) s.setChain(chain, len);
    }
    s.endBatch();
    if (!err.empty()) { s.undo(); return st.name + " could not be set up: " + juce::String(err); }
    msg = tune ? st.name + ": \"" + st.example + "\" is in grooves A to " + juce::String::charToString(juce::juce_wchar('A' + count - 1)) + " and on the SONG page. Light SONG to hear it through. UNDO takes it back."
               : st.name + ": tempo, key, drum kit, four sounds and their pedals are set. Your grooves keep their notes. UNDO takes it back.";
  }
  followProject();
  if (hostLeads_.load() && std::abs(shownBpm_.load() - double(st.bpm)) > 0.5)
    msg = "Your DAW runs at " + juce::String(shownBpm_.load(), 0) + " BPM, this style is made for " + juce::String(st.bpm, 0) + ": change it there.  " + msg;
  return msg;
}

juce::String LoopMasterProcessor::listenStyle(int index) {
  if (index < 0 || index >= int(styles().size())) return "That style is not here.";
  const StyleEntry& st = styles()[size_t(index)];
  if (st.genre < 0) return listenGroove(library()[size_t(st.grooves[0])]);
  const juce::ScopedLock sl(sessionLock_);
  auto w = std::make_unique<ld::Project>(session_->project());
  juce::StringArray missing;
  if (!buildGenre(*w, st.genre, true, missing)) return "That genre is not in the database.";
  foreignSound_.store(true);
  session_->previewProject(std::move(w), 3);                    // its fullest groove
  return {};
}

juce::String LoopMasterProcessor::listenGroove(const LibraryEntry& e) {
  const juce::ScopedLock sl(sessionLock_);
  std::string err;
  if (!session_->previewContent(e.text(), err)) return juce::String(err);
  foreignSound_.store(true);
  return {};
}

juce::String LoopMasterProcessor::listenPart(const LibraryEntry& e, int from, int to, bool withSound) {
  const juce::ScopedLock sl(sessionLock_);
  std::string err;
  if (!session_->previewContentPart(e.text(), from, to, err, withSound)) return juce::String(err);
  foreignSound_.store(withSound);
  return {};
}

void LoopMasterProcessor::listenScene(const ld::Scene& sc, int part) {
  const juce::ScopedLock sl(sessionLock_);
  foreignSound_.store(false);
  session_->preview(&sc, part);
}

int LoopMasterProcessor::putPart(const LibraryEntry& e, int scene, int from, int to, bool withSound) {
  const juce::ScopedLock sl(sessionLock_);
  std::string err;
  const int bars = session_->putContentPart(e.text(), scene, from, to, err, withSound);
  if (bars > 0 && withSound) followProject();
  return bars;
}

// ---- the techno database ----

namespace {
void technoSounds(ld::Project& w, int genre, const std::vector<LibraryEntry>& lib, juce::StringArray& missing) {
  const techno::Setup& su = techno::kSetups[juce::jlimit(0, 9, genre)];
  const auto load = [&](const char* kind, const char* name, int synth) {
    for (const auto& e : lib)
      if (e.kind == kind && e.name == name) {
        ld::ContentTarget t;
        t.scene = 0; t.synth = synth; t.tempoAndKey = false;
        std::string err;
        if (!ld::applyContent(std::string(e.data, size_t(e.size)), w, t, err)) missing.add(name);
        return;
      }
    missing.add(name);
  };
  load("drumkit", su.kit, 0);
  w.activeSynths = ld::kNumSynths;
  for (int i = 0; i < 4; ++i) load("instrument", su.inst[i], i);
  for (int t = 0; t < ld::kNumTracks; ++t)
    for (int slot = 0; slot < ld::kFxSlots; ++slot) {
      ld::FxSlot fs;
      if (slot < 2 && su.fx[t][slot].type > 0) {
        const techno::Stomp& st = su.fx[t][slot];
        fs.type = ld::FxType(st.type); fs.amount = st.amount; fs.rate = st.rate; fs.mix = st.mix;
        fs.flags = uint8_t((st.flags & 1 ? ld::kFxKeepSub : 0) | ((st.flags & 2) && ld::fxCanSync(fs.type, 0) ? ld::kFxSync : 0));
      }
      w.fx[t].slots[slot] = fs;
    }
}
void setChain(ld::Project& w, const int* scenes, int n) {
  w.chainLen = juce::jlimit(1, ld::kMaxChain, n);
  for (int i = 0; i < w.chainLen; ++i) { w.chain[i] = scenes[i]; w.chainAuto[i] = ld::ChainAuto(); }
}
}  // namespace

// A genre in a project: tempo, key and sounds; with song also grooves A to F and their order.
bool LoopMasterProcessor::buildGenre(ld::Project& w, int genre, bool song, juce::StringArray& missing) {
  const techno::Pack& pk = techno::pack();
  if (genre < 0 || genre >= int(pk.genres.size()) || genre >= 10) return false;
  const techno::Genre& g = pk.genres[size_t(genre)];
  w.bpm = g.bpm; w.root = g.root; w.scale = static_cast<ld::Scale>(juce::jlimit(0, 3, g.scale));
  technoSounds(w, genre, library(), missing);
  if (song) {
    auto tmp = std::make_unique<ld::Scene>();
    for (int i = 0; i < 6; ++i) {
      const techno::Part& part = techno::kParts[i];
      auto sc = std::make_unique<ld::Scene>();
      int bars[5] = {0, 0, 0, 0, 0};
      if (const techno::Pattern* d = techno::findPattern(genre, true, part.drums, 0))
        if (techno::blockToScene(d->off, d->size, w, 0, *tmp)) { sc->drums = tmp->drums; bars[0] = tmp->bars; }
      for (int y = 0; y < 4; ++y) {
        if (part.role[y] < 0) continue;
        if (const techno::Pattern* q = techno::findPattern(genre, false, part.role[y], part.which[y]))
          if (techno::blockToScene(q->off, q->size, w, y + 1, *tmp)) { sc->synth[y] = tmp->synth[y]; bars[1 + y] = tmp->bars; }
      }
      int total = 1;
      for (int b : bars) total = juce::jmax(total, b);
      if (total == 3) total = 4;
      if (bars[0] > 0 && bars[0] < total) techno::tileDrums(sc->drums, bars[0], total);
      for (int y = 0; y < 4; ++y) if (bars[1 + y] > 0 && bars[1 + y] < total) techno::tileSynth(sc->synth[y], bars[1 + y], total);
      sc->bars = total;
      w.scenes[i] = *sc;
    }
    setChain(w, techno::kSongChain, 12);
  }
  return true;
}

juce::String LoopMasterProcessor::technoGenre(int genre, bool song) {
  const juce::ScopedLock sl(sessionLock_);
  auto w = std::make_unique<ld::Project>(session_->project());
  juce::StringArray missing;
  if (!buildGenre(*w, genre, song, missing)) return "That genre is not in the database.";
  session_->replaceProject(*w);
  followProject();
  juce::String msg = techno::pack().genres[size_t(genre)].name + (song ? ": a whole song is in grooves A to F (intro, groove, break, peak, build, outro) and on the SONG page. "
                                    : ": tempo, key, drum kit, four sounds and pedals are set. ");
  msg << techno::kSetups[genre].why << " UNDO takes it all back.";
  if (!missing.isEmpty()) msg << " Not found in the library: " << missing.joinIntoString(", ") << ".";
  return msg;
}

int LoopMasterProcessor::technoCount(int what) const {
  const techno::Pack& pk = techno::pack();
  return int(what == 0 ? pk.genres.size() : (what == 1 ? pk.patterns.size() : pk.songs.size()));
}
float LoopMasterProcessor::technoBpm(int genre) const {
  const techno::Pack& pk = techno::pack();
  return genre >= 0 && genre < int(pk.genres.size()) ? pk.genres[size_t(genre)].bpm : 0.0f;
}

juce::String LoopMasterProcessor::technoStarter(int song) {
  const techno::Pack& pk = techno::pack();
  if (song < 0 || song >= int(pk.songs.size())) return "That song is not in the database.";
  const techno::Song& so = pk.songs[size_t(song)];
  const juce::ScopedLock sl(sessionLock_);
  auto w = std::make_unique<ld::Project>(session_->project());
  w->bpm = so.bpm; w->root = so.root; w->scale = static_cast<ld::Scale>(juce::jlimit(0, 3, so.scale));
  juce::StringArray missing;
  technoSounds(*w, so.genre, library(), missing);
  auto tmp = std::make_unique<ld::Scene>();
  const int n = juce::jmin(ld::kNumScenes, int(so.scenes.size()));
  for (int i = 0; i < n; ++i) {
    auto sc = std::make_unique<ld::Scene>();
    int total = 1;
    if (techno::blockToScene(so.scenes[size_t(i)].off, so.scenes[size_t(i)].size, *w, 0, *tmp)) { sc->drums = tmp->drums; total = juce::jmax(total, int(tmp->bars)); }
    for (int y = 0; y < 4; ++y)
      if (techno::blockToScene(so.scenes[size_t(i)].off, so.scenes[size_t(i)].size, *w, y + 1, *tmp)) { sc->synth[y] = tmp->synth[y]; total = juce::jmax(total, int(tmp->bars)); }
    sc->bars = total;
    w->scenes[i] = *sc;
  }
  int chain[ld::kMaxChain];
  int len = 0;
  for (int i = 0; i < so.chain.length() && len < ld::kMaxChain; ++i) {
    const int s = int(so.chain[i]) - int('A');
    if (s >= 0 && s < n) chain[len++] = s;
  }
  if (len > 0) setChain(*w, chain, len);
  session_->replaceProject(*w);
  return so.title + " is in grooves A to D and on the SONG page. UNDO takes it back.";
}

// ---- Loop Master Live ----

namespace {
struct LiveFx { const char* name; ld::FxType type; int voice; float a, r, p3, p4; };
const LiveFx kLiveFxDefs[LoopMasterProcessor::kLiveFxCount] = {
  {"STUTTER", ld::FxType::Slicer, 1, 1.0f, 0.6f, 1.0f, 1.0f},        // the last sixteenth, again and again
  {"GATE", ld::FxType::Slicer, 0, 1.0f, 0.6f, 0.45f, 0.45f},
  {"CRUSH", ld::FxType::Crusher, 2, 0.8f, 0.5f, 0.6f, 0.5f},
  {"ECHO", ld::FxType::DubDelay, 1, 0.8f, 0.6f, 0.75f, 0.35f},       // dotted eighths from side to side, ringing out
  {"WASH", ld::FxType::Reverb, 3, 0.9f, 0.8f, 0.5f, 0.3f},
  {"LO-FI", ld::FxType::LoFi, 2, 0.9f, 0.9f, 0.6f, 0.7f},
};
}  // namespace

const char* LoopMasterProcessor::liveFxName(int i) { return i >= 0 && i < kLiveFxCount ? kLiveFxDefs[i].name : ""; }

void LoopMasterProcessor::liveFx(int i, bool down) {
  const juce::ScopedLock sl(sessionLock_);
  ld::Engine& e = session_->engine();
  if (down && i >= 0 && i < kLiveFxCount) {
    const LiveFx& f = kLiveFxDefs[i];
    e.setPerformFx(int(f.type), f.voice, f.a, f.r, f.p3, f.p4);
    e.holdPerformFx(true);
    fxHeld_ = i;
  } else if (!down && (i == fxHeld_ || i < 0)) {
    e.holdPerformFx(false);
    fxHeld_ = -1;
  }
}

void LoopMasterProcessor::setLiveFilter(float v) {
  const juce::ScopedLock sl(sessionLock_);
  djFilter_ = std::abs(v) < 0.04f ? 0.0f : juce::jlimit(-1.0f, 1.0f, v);   // a little rest in the middle
  session_->engine().setDjFilter(djFilter_);
}

void LoopMasterProcessor::liveToggleMute(int track) {
  if (track < 0 || track >= ld::kNumTracks) return;
  const juce::ScopedLock sl(sessionLock_);
  solo_ = -1;
  session_->beginEdit();
  session_->setParam(ld::P_FX_MUTE, track, session_->getParam(ld::P_FX_MUTE, track) > 0.5f ? 0.0f : 1.0f);
}

void LoopMasterProcessor::liveSolo(int track) {
  const juce::ScopedLock sl(sessionLock_);
  if (track == solo_) track = -1;
  session_->beginEdit();
  if (solo_ < 0 && track >= 0) for (int t = 0; t < ld::kNumTracks; ++t) soloWas_[t] = session_->getParam(ld::P_FX_MUTE, t) > 0.5f;
  for (int t = 0; t < ld::kNumTracks; ++t) session_->setParam(ld::P_FX_MUTE, t, track < 0 ? (soloWas_[t] ? 1.0f : 0.0f) : (t == track ? 0.0f : 1.0f));
  solo_ = track;
}

void LoopMasterProcessor::livePlayStop() {
  if (hostPlays_.load()) return;
  const juce::ScopedLock sl(sessionLock_);
  ld::Engine& e = session_->engine();
  if (e.isPlaying()) e.stop(); else e.play(e.currentScene());
}

void LoopMasterProcessor::applyLive(int target, int value, bool isNote, bool down) {
  if (target >= kLiveGroove && target < kLiveGroove + 8) { if (down) setScene(target - kLiveGroove); }
  else if (target >= kLiveMute && target < kLiveMute + ld::kNumTracks) { if (down) liveToggleMute(target - kLiveMute); }
  else if (target >= kLiveLevel && target < kLiveLevel + ld::kNumTracks) {
    if (isNote) return;
    if (auto* hp = params.getParameter("lvl" + juce::String(target - kLiveLevel))) hp->setValueNotifyingHost(float(value) / 127.0f);
  }
  else if (target >= kLiveFx && target < kLiveFx + kLiveFxCount) liveFx(target - kLiveFx, down);
  else if (target == kLiveFilter) { if (!isNote) setLiveFilter(float(value) / 63.5f - 1.0f); }
  else if (target == kLivePlay) { if (down) livePlayStop(); }
}

void LoopMasterProcessor::rebuildNoteMap() {
  for (auto& ch : noteTaken_) for (auto& n : ch) n.store(false);
  for (auto& c : pedalTaken_) c.store(false);
  for (const auto& lm : liveMap_) {
    if (lm.ch < 1 || lm.ch > 16) continue;
    if (lm.kind == 2) noteTaken_[lm.ch - 1][lm.num].store(true);
    if (lm.kind == 1 && lm.num == 64) pedalTaken_[lm.ch - 1].store(true);
  }
}

void LoopMasterProcessor::liveForget(int target) {
  if (target < 0 || target >= kLiveTargets) return;
  const juce::ScopedLock sl(sessionLock_);
  liveMap_[target] = LiveMap{};
  rebuildNoteMap();
}

juce::String LoopMasterProcessor::liveMapName(int target) const {
  if (target < 0 || target >= kLiveTargets) return {};
  const LiveMap& lm = liveMap_[target];
  if (lm.kind == 1) return "CC " + juce::String(lm.num);
  if (lm.kind == 2) return juce::MidiMessage::getMidiNoteName(lm.num, true, true, 3);
  return {};
}

float LoopMasterProcessor::shownParam(int pid, int index) {
  ld::Session& s = *session_;
  const ld::Engine& e = s.engine();
  if (e.isPlaying() && !s.previewing()) {
    const int sc = e.currentScene(), st = e.currentStep();
    const int lane = st >= 0 ? s.findLane(sc, pid, index) : -1;
    if (lane >= 0) {
      const ld::SceneLane& ln = s.project().scenes[sc].lanes[lane];
      const float beat = float(st) * 0.25f;
      const int b0 = juce::jlimit(0, ld::kLanePoints - 2, int(beat));
      return ln.points[b0] + (beat - float(b0)) * (ln.points[b0 + 1] - ln.points[b0]);
    }
  }
  return s.getParam(pid, index);
}

void LoopMasterProcessor::setSongLoop(bool on) {
  const juce::ScopedLock sl(sessionLock_);
  songLoop_.store(on);
  session_->engine().setSongLoop(on);
}

void LoopMasterProcessor::setSongMode(bool on) {
  const juce::ScopedLock sl(sessionLock_);
  songMode_.store(on);
  session_->engine().setSongMode(on);
}

void LoopMasterProcessor::setScene(int scene) {
  if (auto* p = params.getParameter("scene")) {
    p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1(float(juce::jlimit(0, ld::kNumScenes - 1, scene))));
    p->endChangeGesture();
  }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LoopMasterProcessor(); }
