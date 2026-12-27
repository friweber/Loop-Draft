#include "loopdraft/engine.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace ld {

namespace {
constexpr int kBlock = 256;
inline int clampScene(int s) { return s < 0 ? 0 : (s >= kNumScenes ? kNumScenes - 1 : s); }
}  // namespace

Engine::Engine(double sampleRate) : sr_(sampleRate) {
  proj_ = new Project(makeDemoProject());
  for (int i = 0; i < kNumPads; ++i) builtin_[i] = makeBuiltinSample(i, sr_);
  sampler_.init(sr_);
  for (auto& s : synth_) s.init(sr_);
  for (auto& s : studio_) s.player.init(sr_);
  delay_.init(sr_); reverb_.init(sr_); limiter_.init(sr_);
  subK_ = 1.0f - std::exp(-6.2831853f * 120.0f / float(sr_));
  perf_.init(sr_);
  master_.setTime(sr_, 15.0); master_.reset(proj_->master);
  for (int t = 0; t < kNumTracks; ++t) {
    tr_[t].level.setTime(sr_, 15.0); tr_[t].dSend.setTime(sr_, 15.0); tr_[t].rSend.setTime(sr_, 15.0);
    tr_[t].level.reset(proj_->fx[t].mute ? 0.0f : proj_->fx[t].level);
    tr_[t].dSend.reset(proj_->fx[t].delaySend); tr_[t].rSend.reset(proj_->fx[t].revSend);
    for (int sl = 0; sl < kFxSlots; ++sl) {
      tr_[t].fxSlots[sl].chorus.init(sr_);
      tr_[t].fxSlots[sl].phaser.init(sr_);
      tr_[t].fxSlots[sl].comp.init(sr_);
      tr_[t].fxSlots[sl].pedal.init(sr_);
    }
  }
  applyProject();
}

Engine::~Engine() {
  Cmd c;
  while (cmds_.pop(c)) discard(c.project, c.held);
  collectGarbage();
  delete proj_;
  for (auto* s : user_) delete s;
  for (auto& st : studio_) { delete st.now; delete st.old; }
}

// ------------------------------------------------------------------ control thread

void Engine::send(const Cmd& c) {
  if (cmds_.push(c)) return;
  discard(c.project, c.held);                    // queue full: drop, never block
}

void Engine::setProject(const Project& p) {
  collectGarbage();   // keeps the hand-back queue from ever filling up
  Cmd c{Cmd::SetProject}; c.project = new Project(p); send(c);
}
void Engine::setPadSample(int pad, std::shared_ptr<const Sample> s) {
  if (pad < 0 || pad >= kNumPads) return;
  collectGarbage();
  Cmd c{Cmd::SetSample}; c.a = pad;
  if (s) { auto* h = new HeldSample; h->s = std::move(s); c.held = h; }
  send(c);
}
void Engine::setStudio(int synth, std::shared_ptr<const StudioSound> s, StudioState state) {
  if (synth < 0 || synth >= kNumSynths) return;
  collectGarbage();
  Cmd c{Cmd::SetStudio}; c.a = synth; c.b = int(s ? StudioState::Ready : (state == StudioState::Ready ? StudioState::Waiting : state));
  if (s) { auto* h = new HeldStudio; h->s = std::move(s); c.held = h; }
  send(c);
}
void Engine::play(int scene)       { Cmd c{Cmd::Play}; c.a = clampScene(scene); send(c); }
void Engine::stop()                { send(Cmd{Cmd::Stop}); }
void Engine::queueScene(int scene) { Cmd c{Cmd::QueueScene}; c.a = clampScene(scene); send(c); }
void Engine::setSongMode(bool on)  { Cmd c{Cmd::SongMode}; c.a = on; send(c); }
void Engine::setRecording(bool on) { Cmd c{Cmd::Record}; c.a = on; send(c); }
void Engine::triggerPad(int pad, int vel) {
  if (pad < 0 || pad >= kNumPads) return;
  Cmd c{Cmd::TrigPad}; c.a = pad; c.b = vel; send(c);
}
void Engine::noteOn(int synth, int degree, int vel) {
  if (synth < 0 || synth >= kNumSynths) return;
  Cmd c{Cmd::NoteOn}; c.a = synth; c.b = degree; c.c = vel; send(c);
}
void Engine::noteOff(int synth, int degree) {
  if (synth < 0 || synth >= kNumSynths) return;
  Cmd c{Cmd::NoteOff}; c.a = synth; c.b = degree; send(c);
}
void Engine::playNote(int synth, int degree, int vel, double seconds) {
  if (synth < 0 || synth >= kNumSynths) return;
  Cmd c{Cmd::NoteOn}; c.a = synth; c.b = degree; c.c = vel; c.frames = seconds > 0.01 ? int(seconds * sr_) : int(0.01 * sr_); send(c);
}
bool Engine::pollRecorded(RecordedHit& out) { return recorded_.pop(out); }
void Engine::collectGarbage() {
  Trash t;
  while (trash_.pop(t)) discard(t.project, t.held);
}

// ------------------------------------------------------------------ audio thread

void Engine::applyProject() {
  Project& p = *proj_;
  for (int d = 0; d < 15; ++d) {                   // two octaves of the scale, an octave below where the synths play
    float hz = 440.0f * std::pow(2.0f, float(degreeToMidi(p, 0, d) - 12 - 69) / 12.0f);
    while (hz < 36.0f) hz *= 2.0f;
    scaleHz_[d] = hz;
  }
  if (p.chainLen < 1) { p.chainLen = 1; p.chain[0] = 0; }
  if (p.chainLen > kMaxChain) p.chainLen = kMaxChain;
  for (int i = 0; i < p.chainLen; ++i) p.chain[i] = clampScene(p.chain[i]);
  if (p.swing < 0) p.swing = 0;
  if (p.swing > 0.5f) p.swing = 0.5f;
  if (chainPos_ >= p.chainLen) chainPos_ = 0;
  if (step_ >= sceneSteps(p.scenes[scene_])) step_ %= sceneSteps(p.scenes[scene_]);
  for (int t = 0; t < kNumTracks; ++t) {
    const TrackFx& fx = p.fx[t];
    TrackState& ts = tr_[t];
    if (ts.cLow != fx.eqLow)   { ts.lo[0].set(false, sr_, 180.0, fx.eqLow);  ts.lo[1].set(false, sr_, 180.0, fx.eqLow);  ts.cLow = fx.eqLow; }
    if (ts.cHigh != fx.eqHigh) { ts.hi[0].set(true, sr_, 4200.0, fx.eqHigh); ts.hi[1].set(true, sr_, 4200.0, fx.eqHigh); ts.cHigh = fx.eqHigh; }
    if (ts.cDrive != fx.drive) { ts.drive.set(fx.drive); ts.cDrive = fx.drive; }
  }
  delay_.setTime(sr_, 0.75 * 60.0 / double(p.bpm < 20 ? 20 : p.bpm));   // dotted eighth
  if (frame_ == 0) {                             // nothing rendered yet: start exactly at the project's values
    master_.reset(p.master);
    for (int t = 0; t < kNumTracks; ++t) {
      tr_[t].level.reset(p.fx[t].mute ? 0.0f : p.fx[t].level);
      tr_[t].dSend.reset(p.fx[t].delaySend); tr_[t].rSend.reset(p.fx[t].revSend);
    }
  }
}

void Engine::processCommands() {
  Cmd c;
  while (cmds_.pop(c)) {
    switch (c.type) {
      case Cmd::SetProject:
        trash_.push(Trash{proj_, nullptr});
        proj_ = c.project;
        applyProject();
        break;
      case Cmd::SetSample:
        sampler_.stopPad(c.a);                      // no voice may keep pointing at the old sample
        if (user_[c.a]) trash_.push(Trash{nullptr, user_[c.a]});
        user_[c.a] = static_cast<HeldSample*>(c.held);
        break;
      case Cmd::SetStudio: {
        StudioTrack& st = studio_[c.a];
        if (st.old) { st.player.drop(st.old->s.get()); trash_.push(Trash{nullptr, st.old}); }   // two changes in a row: the older one goes at once
        st.old = st.now;                            // its notes fade out within a few milliseconds
        st.now = static_cast<HeldStudio*>(c.held);
        st.state = StudioState(c.b);
        if (st.old && st.now && st.old->s == st.now->s) { trash_.push(Trash{nullptr, st.old}); st.old = nullptr; }   // the same recordings again
        st.player.setSound(st.now ? st.now->s.get() : nullptr);
        break;
      }
      case Cmd::Play:
        if (hostSync_ && hostPlaying_) break;       // the host decides while it plays; while it stands still, our own PLAY works
        ownPlay_ = hostSync_;
        playing_ = true; step_ = 0; pending_ = -1;
        stepBase_ = double(frame_); nextFire_ = frame_;
        lastFire_ = std::numeric_limits<int64_t>::min() / 2;
        for (auto& s : sup_) s.on = false;
        for (auto& h : heldNotes_) h.on = false;
        for (auto& r : ratchets_) r.active = false;
        if (songMode_) { chainPos_ = 0; scene_ = proj_->chain[0]; } else scene_ = c.a;
        autoPos_ = chainPos_; autoScene_ = scene_; autoStart_ = frame_;
        break;
      case Cmd::Stop:
        if (hostSync_ && hostPlaying_) break;
        ownPlay_ = false;
        stopNow();
        break;
      case Cmd::QueueScene:
        if (!playing_) scene_ = c.a;
        else if (!songMode_) pending_ = (c.a == scene_) ? -1 : c.a;
        break;
      case Cmd::SongMode:
        songMode_ = c.a != 0;
        if (songMode_ && playing_ && !hostSync_) {   // the song goes on from the groove that is playing, if it has it
          const Project& p = *proj_;
          if (chainPos_ < 0 || chainPos_ >= p.chainLen || p.chain[chainPos_] != scene_)
            for (int k = 0; k < p.chainLen; ++k) if (p.chain[k] == scene_) { chainPos_ = k; break; }
          if (chainPos_ < 0 || chainPos_ >= p.chainLen) chainPos_ = 0;
        }
        break;
      case Cmd::Record:   recording_ = c.a != 0; break;
      case Cmd::TrigPad:
        sampler_.trigger(c.a, proj_->pads[c.a], padSample(c.a), c.b);
        recordHit(0, c.a, c.b);
        break;
      case Cmd::NoteOn: {
        int m[3];
        const int n = chordMidis(*proj_, proj_->synths[c.a], c.b, m);
        for (int i = 0; i < n; ++i) startNote(c.a, m[i], c.c, c.frames, n, c.b, false);
        if (c.frames < 0) recordHit(1 + c.a, c.b, c.c);
        break;
      }
      case Cmd::NoteOff: endNote(c.a, c.b); recordOff(1 + c.a, c.b); break;
    }
  }
  aPlaying_.store(playing_, std::memory_order_relaxed);
  aPending_.store(pending_, std::memory_order_relaxed);
  if (!playing_) aScene_.store(scene_, std::memory_order_relaxed);   // while playing, fireStep reports the audible scene
}

// A live hit is snapped to whichever step is closer: the one that just played or the one coming up.
void Engine::stopNow() {
  for (const auto& h : heldNotes_) if (h.on) recordOff(h.track, h.row);
  playing_ = false; pending_ = -1;
  for (auto& s : synth_) s.allNotesOff();
  for (auto& s : studio_) s.player.allNotesOff();
  for (auto& s : sup_) s.on = false;
  for (auto& r : ratchets_) r.active = false;
  aStep_.store(-1, std::memory_order_relaxed);
}

// ---- host clock, MIDI and automation (audio thread) ----

void Engine::hostTransport(bool playing, double quarterNotes, double bpm) {
  processCommands();                             // a new project is in place before positions are worked out
  hostSync_ = true;
  hostBpm_ = bpm >= 20.0 ? bpm : 0.0;
  if (tempo() != delayBpm_) { delayBpm_ = tempo(); delay_.setTime(sr_, 0.75 * 60.0 / delayBpm_); }
  const bool was = hostPlaying_;
  hostPlaying_ = playing;
  if (!playing) {
    if (playing_ && (was || !ownPlay_)) { stopNow(); aPlaying_.store(false, std::memory_order_relaxed); }   // the host stopped; a PLAY of our own carries on
    hostNext_ = -1;
    return;
  }
  ownPlay_ = false;
  const double sl = stepLen();
  const double pos = quarterNotes * 4.0;         // in sixteenths
  if (songMode_ && !aSongLoop_.load(std::memory_order_relaxed) && (pos < -1e-6 || pos >= double(songSteps()) - 1e-6)) {
    if (playing_) { stopNow(); aPlaying_.store(false, std::memory_order_relaxed); }   // before or after the song: silence
    hostNext_ = -1;
    return;
  }
  const int64_t expectNext = int64_t(std::ceil(pos - 1e-6));
  // Still in step with the host (one behind is a swung step that is due): only the timing is renewed, so nothing
  // drifts when the tempo moves. Otherwise the host jumped, looped or just started.
  if (playing_ && hostNext_ >= 0 && (hostNext_ == expectNext || hostNext_ == expectNext - 1) && hostAgrees()) {
    stepBase_ = double(frame_) + (double(hostNext_) - pos) * sl;
    nextFire_ = std::llround(stepBase_ + double(swingOffset(proj_->swing, step_)) * sl);
    return;
  }
  seekHost(pos);
}

// Is the step that fires next the one the host's count stands for? Not after the scene got longer or shorter,
// the song chain changed, or another scene took over.
bool Engine::hostAgrees() const {
  const Project& p = *proj_;
  if (!songMode_) {
    const int steps = sceneSteps(p.scenes[scene_]);
    const int ls = loopStart(steps);
    if (ls >= 0) return ls + int(((hostNext_ % kStepsPerBar) + kStepsPerBar) % kStepsPerBar) == step_;
    return int(((hostNext_ % steps) + steps) % steps) == step_;
  }
  int64_t total = 0;
  for (int c = 0; c < p.chainLen; ++c) total += sceneSteps(p.scenes[p.chain[c]]);
  if (total < 1) return false;
  int64_t rel = ((hostNext_ % total) + total) % total;
  for (int c = 0; c < p.chainLen; ++c) {
    const int st = sceneSteps(p.scenes[p.chain[c]]);
    if (rel < st) return c == chainPos_ && int(rel) == step_;
    rel -= st;
  }
  return false;
}

// The bar that goes round on its own, as its first step; -1 when the whole groove plays.
int Engine::loopStart(int steps) const {
  const int bar = aLoopBar_.load(std::memory_order_relaxed);
  return songMode_ || bar < 0 || bar * kStepsPerBar >= steps ? -1 : bar * kStepsPerBar;
}
int64_t Engine::songSteps() const {
  int64_t total = 0;
  for (int c = 0; c < proj_->chainLen; ++c) total += sceneSteps(proj_->scenes[proj_->chain[c]]);
  return total < 1 ? 1 : total;
}

void Engine::seekHost(double pos) {
  const Project& p = *proj_;
  const double sl = stepLen();
  int64_t g = int64_t(std::floor(pos + 1e-6));
  double frac = pos - double(g);
  if (frac < 0.0) frac = 0.0;
  int scene = scene_ < 0 || scene_ >= kNumScenes ? 0 : scene_, chain = 0, steps = 0;
  int64_t rel = 0;
  if (songMode_) {
    int64_t total = 0;
    for (int c = 0; c < p.chainLen; ++c) total += sceneSteps(p.scenes[p.chain[c]]);
    if (total < 1) total = 1;
    rel = ((g % total) + total) % total;
    for (int c = 0; c < p.chainLen; ++c) {
      const int st = sceneSteps(p.scenes[p.chain[c]]);
      if (rel < st) { chain = c; break; }
      rel -= st;
    }
    scene = p.chain[chain];
    steps = sceneSteps(p.scenes[scene]);
  } else {
    steps = sceneSteps(p.scenes[scene]);
    rel = ((g % steps) + steps) % steps;
    const int ls = loopStart(steps);
    if (ls >= 0) rel = ls + ((g % kStepsPerBar) + kStepsPerBar) % kStepsPerBar;
  }
  playing_ = true;
  for (auto& s : sup_) s.on = false;
  for (auto& r : ratchets_) r.active = false;
  scene_ = scene; chainPos_ = chain;
  autoPos_ = chain; autoScene_ = scene;
  autoStart_ = frame_ - std::llround((double(rel) + frac) * sl);
  lastFire_ = std::numeric_limits<int64_t>::min() / 2;
  if (frac < 1e-4) {                              // exactly on a step: it sounds now
    step_ = int(rel); hostNext_ = g; stepBase_ = double(frame_);
  } else {                                        // inside a step: the next one is the first to sound
    step_ = int(rel) + 1; hostNext_ = g + 1; stepBase_ = double(frame_) + (1.0 - frac) * sl;
    const int ls = loopStart(steps);
    if (ls >= 0 && step_ >= ls + kStepsPerBar) step_ = ls;
    if (step_ >= steps) {
      step_ = 0;
      if (songMode_) { chainPos_ = (chainPos_ + 1) % p.chainLen; scene_ = p.chain[chainPos_]; }
    }
    aStep_.store(int(rel), std::memory_order_relaxed);
    aScene_.store(scene, std::memory_order_relaxed);
    aChainPos_.store(chain, std::memory_order_relaxed);
  }
  nextFire_ = std::llround(stepBase_ + double(swingOffset(p.swing, step_)) * sl);
  aPlaying_.store(true, std::memory_order_relaxed);
}

void Engine::hostTransportOff() {
  if (!hostSync_) return;
  hostSync_ = false; hostPlaying_ = false; ownPlay_ = false; hostBpm_ = 0.0; hostNext_ = -1;
  if (tempo() != delayBpm_) { delayBpm_ = tempo(); delay_.setTime(sr_, 0.75 * 60.0 / delayBpm_); }
}

void Engine::rtTriggerPad(int pad, int vel) {
  if (pad < 0 || pad >= kNumPads) return;
  sampler_.trigger(pad, proj_->pads[pad], padSample(pad), cleanVel(vel));
}
void Engine::rtNoteOn(int synth, int midiNote, int vel) {
  if (synth < 0 || synth >= kNumSynths || midiNote < 0 || midiNote > 127) return;
  uint64_t& left = keys_[synth].left[midiNote >> 6];
  const uint64_t bit = uint64_t(1) << (midiNote & 63);
  if (left & bit) { left &= ~bit; endNote(synth, 1000 + midiNote); }          // struck again under the pedal: the old one makes room
  startNote(synth, midiNote, cleanVel(vel), -1, 1, 1000 + midiNote, false);
}
void Engine::rtNoteOff(int synth, int midiNote) {
  if (synth < 0 || synth >= kNumSynths || midiNote < 0 || midiNote > 127) return;
  if (keys_[synth].pedal) keys_[synth].left[midiNote >> 6] |= uint64_t(1) << (midiNote & 63);
  else endNote(synth, 1000 + midiNote);
}
void Engine::rtSustain(int synth, bool down) {
  if (synth < 0 || synth >= kNumSynths) return;
  Keys& k = keys_[synth];
  if (k.pedal && !down)
    for (int n = 0; n < 128; ++n) if ((k.left[n >> 6] >> (n & 63)) & 1u) endNote(synth, 1000 + n);
  if (!down) k = Keys{};
  k.pedal = down;
}
void Engine::rtBend(int synth, float semitones) {
  if (synth < 0 || synth >= kNumSynths) return;
  synth_[synth].setBend(semitones); studio_[synth].player.setBend(semitones);
}
void Engine::rtAllNotesOff() {
  for (auto& k : keys_) k = Keys{};
  for (auto& s : synth_) s.allNotesOff();
  for (auto& s : studio_) s.player.allNotesOff();
}

// A note goes to whatever the track plays with: a computed synth, or a real instrument.
void Engine::startNote(int s, int midi, int vel, int64_t gate, int voicesInChord, int tag, bool slide) {
  if (proj_->synths[s].mode == SynthMode::Studio && studio_[s].state != StudioState::Missing)
    studio_[s].player.noteOn(midi, vel, gate, voicesInChord, tag, slide, proj_->synths[s]);
  else
    synth_[s].noteOn(midi, vel, gate, voicesInChord, tag, slide);
}
void Engine::endNote(int s, int tag) { synth_[s].noteOff(tag); studio_[s].player.noteOff(tag); }

void Engine::rtQueueScene(int scene) {
  scene = clampScene(scene);
  if (!playing_) scene_ = scene;
  else if (!songMode_) pending_ = (scene == scene_) ? -1 : scene;
}
int Engine::rtPadForMidiNote(int midiNote) const {
  for (int i = 0; i < kNumPads; ++i) if (drumMidiNote(*proj_, i) == midiNote) return i;     // a pad with that real drum on it
  for (int i = 0; i < kNumPads; ++i) if (proj_->pads[i].gmNote == midiNote) return i;
  return midiNote >= 60 && midiNote < 60 + kNumPads ? midiNote - 60 : -1;
}
void Engine::rtSetOverride(int paramId, int index, float value) {
  int freeSlot = -1;
  for (int i = 0; i < kMaxOverrides; ++i) {
    if (ov_[i].id == paramId && ov_[i].index == index) { ov_[i].value = value; return; }
    if (ov_[i].id < 0 && freeSlot < 0) freeSlot = i;
  }
  if (freeSlot >= 0) { ov_[freeSlot].id = paramId; ov_[freeSlot].index = index; ov_[freeSlot].value = value; }
}
void Engine::rtClearOverrides() { for (auto& o : ov_) o.id = -1; }
void Engine::setTrackOutputs(float* const* l, float* const* r) {
  for (int t = 0; t < kNumTracks; ++t) { trkL_[t] = l ? l[t] : nullptr; trkR_[t] = (l && r) ? r[t] : nullptr; }
}

void Engine::recordHit(int track, int row, int vel) {
  if (!playing_ || !recording_) return;
  RecordedHit h; h.track = track; h.row = row; h.vel = vel;
  const bool late = frame_ - lastFire_ <= nextFire_ - frame_;
  if (late) { h.scene = lastScene_; h.step = lastStep_; }
  else {
    const bool switching = !songMode_ && pending_ >= 0 && step_ % kStepsPerBar == 0;
    h.scene = switching ? pending_ : scene_; h.step = switching ? 0 : step_;
    for (auto& s : sup_)                        // it was just heard live, so skip it once when the step arrives
      if (!s.on) { s.on = true; s.scene = h.scene; s.track = track; s.row = row; s.step = h.step; break; }
  }
  recorded_.push(h);
  if (track > 0)                                 // a note: how long it is turns out when it is let go
    for (auto& k : heldNotes_)
      if (!k.on || (k.track == track && k.row == row)) {
        k.on = true; k.track = track; k.row = row; k.scene = h.scene; k.step = h.step;
        k.at = late ? fired_ - 1 : fired_;
        break;
      }
}

// The key was let go: the note that was recorded gets the length it was held for, to the nearest sixteenth.
void Engine::recordOff(int track, int row) {
  for (auto& k : heldNotes_) {
    if (!k.on || k.track != track || k.row != row) continue;
    k.on = false;
    if (frame_ < lastFire_ || double(frame_ - lastFire_) > 8.0 * stepLen()) return;
    const double now = double(fired_ - 1) + double(frame_ - lastFire_) / stepLen();
    const int len = int(std::lround(now - double(k.at)));
    if (len < 2) return;
    RecordedHit h;
    h.track = track; h.row = row; h.scene = k.scene; h.step = k.step; h.len = len > 255 ? 255 : len;
    recorded_.push(h);
    return;
  }
}

bool Engine::suppressed(int track, int row) {
  for (auto& s : sup_)
    if (s.on && s.scene == scene_ && s.step == step_ && s.track == track && s.row == row) { s.on = false; return true; }
  return false;
}

void Engine::fireStep() {
  const Project& p = *proj_;
  if (!songMode_ && pending_ >= 0 && step_ % kStepsPerBar == 0) {   // bar line: a queued scene starts here
    scene_ = pending_; pending_ = -1; step_ = 0;
    aPending_.store(-1, std::memory_order_relaxed);
  }
  const Scene& sc = p.scenes[scene_];
  const int steps = sceneSteps(sc);
  if (step_ >= steps) step_ = 0;
  const int ls = loopStart(steps);
  if (ls >= 0 && (step_ < ls || step_ >= ls + kStepsPerBar)) step_ = ls + step_ % kStepsPerBar;      // into the bar that goes round, without missing a beat
  const double sl = stepLen();
  if (step_ == 0 && songMode_) { autoPos_ = chainPos_; autoScene_ = scene_; autoStart_ = nextFire_; }   // a song slot starts sounding

  for (int pad = 0; pad < kNumPads; ++pad) {
    const int v = sc.drums.steps[pad][step_];
    if (v && !suppressed(0, pad)) {
      sampler_.trigger(pad, p.pads[pad], padSample(pad), v >= 2 ? 2 : 1);
      const int hits = rollHits(v);
      if (hits > 1) {                           // roll: the remaining hits are spread evenly inside this step
        Ratchet& rt = ratchets_[pad];
        rt.active = true; rt.pad = pad; rt.hits = hits; rt.done = 1;
        rt.base = double(nextFire_); rt.interval = sl / double(hits);
        rt.nextFrame = std::llround(rt.base + rt.interval);
      }
    }
  }
  if (outCount_ < 512) out_[outCount_++] = OutEvent{renderDone_, -1, int16_t(step_), 0, 0, int32_t(std::llround(sl))};   // midi: which step of the groove
  for (int s = 0; s < kNumSynths; ++s) {
    const SynthPattern& pat = sc.synth[s];
    const int count = pat.count > kMaxNotes ? kMaxNotes : pat.count;
    for (int k = 0; k < count; ++k) {
      const Note& nt = pat.notes[k];
      if (nt.step != step_ || suppressed(1 + s, nt.degree)) continue;
      int m[3];
      const int n = chordMidis(p, p.synths[s], nt.degree, m);
      // It ends where the step after it really begins, swing included, less a breath: a tenth of a step at most.
      const int end = int(nt.step) + int(nt.len);
      const double held = double(nt.len) + double(swingOffset(p.swing, end)) - double(swingOffset(p.swing, nt.step));
      int64_t gate = std::llround((held - std::min(0.08 * held, 0.1)) * sl);
      // A note that a slide note follows directly is held right into it, so there is no gap to glide across.
      for (int j = 0; j < count; ++j)
        if (int(pat.notes[j].step) == end && (pat.notes[j].flags & kNoteSlide)) gate = std::llround((held + 0.25) * sl);
      if (gate < 1) gate = 1;
      if (midiOut_[s])
        for (int i = 0; i < n && outCount_ < 512; ++i) out_[outCount_++] = OutEvent{renderDone_, int16_t(s), int16_t(m[i]), int16_t(nt.vel), int16_t((nt.flags & kNoteSlide) ? 1 : 0), int32_t(gate)};
      if (midiOut_[s] || ext_[s]) continue;                    // the instrument outside plays it
      for (int i = 0; i < n; ++i) startNote(s, m[i], nt.vel, gate, n, nt.degree, (nt.flags & kNoteSlide) != 0);
    }
  }

  lastFire_ = nextFire_; lastStep_ = step_; lastScene_ = scene_;
  ++fired_;
  if (hostNext_ >= 0) ++hostNext_;
  aStep_.store(step_, std::memory_order_relaxed);
  aScene_.store(scene_, std::memory_order_relaxed);
  aChainPos_.store(chainPos_, std::memory_order_relaxed);

  stepBase_ += sl;
  ++step_;
  if (ls >= 0 && step_ >= ls + kStepsPerBar) step_ = ls;
  if (step_ >= steps) {                         // end of the scene: loop, or move along the song chain
    step_ = 0;
    if (songMode_) {
      if (hostSync_ && !ownPlay_ && chainPos_ + 1 >= p.chainLen && !aSongLoop_.load(std::memory_order_relaxed)) {
        stopNow();                              // the song is over; the host plays on without us
        aPlaying_.store(false, std::memory_order_relaxed);
        nextFire_ = std::numeric_limits<int64_t>::max() / 2;
        return;
      }
      chainPos_ = (chainPos_ + 1) % p.chainLen; scene_ = p.chain[chainPos_];
    }
  }
  nextFire_ = std::llround(stepBase_ + double(swingOffset(p.swing, step_)) * sl);
}

void Engine::renderAudio(float* l, float* r, int n) {
  const Project& p = *proj_;
  SynthParams effSynth[kNumSynths];
  TrackFx effFx[kNumTracks];
  for (int s = 0; s < kNumSynths; ++s) effSynth[s] = p.synths[s];
  for (int t = 0; t < kNumTracks; ++t) effFx[t] = p.fx[t];

  // Host automation: these values stand in for the project's own. The song's sweeps and a groove's knob movements
  // come after, so where a groove moves a knob, that movement is what sounds.
  float masterVal = p.master;
  for (int i = 0; i < kMaxOverrides; ++i) {
    const Override& o = ov_[i];
    if (o.id < 0) continue;
    const float v = o.value;
    const auto unit = [](float x, float hi) { return x < 0.0f ? 0.0f : (x > hi ? hi : x); };
    if (o.id == P_MASTER) { masterVal = unit(v, 1.0f); continue; }
    if (o.index < 0) continue;
    if (o.index < kNumTracks) {
      switch (o.id) {
        case P_FX_LEVEL:  effFx[o.index].level = unit(v, 1.0f); break;
        case P_FX_DRIVE:  effFx[o.index].drive = unit(v, 1.0f); break;
        case P_FX_DELAY:  effFx[o.index].delaySend = unit(v, 0.8f); break;
        case P_FX_REVERB: effFx[o.index].revSend = unit(v, 0.8f); break;
        default: break;
      }
    }
    if (o.index < kNumSynths) {
      if (o.id == P_SYN_CUTOFF) effSynth[o.index].cutoff = v < 60.0f ? 60.0f : (v > 12000.0f ? 12000.0f : v);
      else if (o.id == P_SYN_RES) effSynth[o.index].res = v < 0.5f ? 0.5f : (v > 15.0f ? 15.0f : v);
    }
  }
  const auto clampF = [](float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); };
  // One automated value takes the place of the project's own. t: the track.
  const auto automate = [&](int t, int id, float lin) {
    // Track FX parameters (work on Drums AND any Synth track)
    switch (id) {
      case P_FX_LEVEL: effFx[t].level     = clampF(lin, 0.0f, 1.0f); break;
      case P_FX_DRIVE: effFx[t].drive     = clampF(lin, 0.0f, 1.0f); break;
      case P_FX_EQ_LOW: effFx[t].eqLow     = clampF(lin, -12.0f, 12.0f); break;
      case P_FX_EQ_HIGH: effFx[t].eqHigh    = clampF(lin, -12.0f, 12.0f); break;
      case P_FX_DELAY: effFx[t].delaySend = clampF(lin, 0.0f, 0.8f); break;
      case P_FX_REVERB: effFx[t].revSend   = clampF(lin, 0.0f, 0.8f); break;
      case P_KIT_HARDNESS: if (t == 0) effFx[0].drive = clampF(lin, 0.0f, 1.0f); break;   // hardness is the drum track's drive
      default: {
        int slot, knob;
        if (fxSlotParam(id, slot, knob)) fxSlotKnob(effFx[t].slots[slot], knob) = clampF(lin, 0.0f, 1.0f);
        break;
      }
    }
    // Synth parameters (when t >= 1)
    if (t >= 1 && t - 1 < kNumSynths) {
      SynthParams& sp = effSynth[t - 1];
      switch (id) {
        case P_SYN_DETUNE: sp.detune     = clampF(lin, -50.0f, 50.0f); break;
        case P_SYN_CUTOFF: sp.cutoff = clampF(lin, 60.0f, 12000.0f); break;
        case P_SYN_RES: sp.res        = clampF(lin, 0.5f, 15.0f); break;
        case P_SYN_DECAY: sp.decay      = clampF(lin, 0.02f, 3.0f); break;
        case P_SYN_ATTACK: sp.attack    = clampF(lin, 0.001f, 1.0f); break;
        case P_SYN_SUSTAIN: sp.sustain  = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_RELEASE: sp.release  = clampF(lin, 0.01f, 3.0f); break;
        case P_SYN_LEVEL: sp.level      = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_LFO_RATE: sp.lfoRate    = clampF(lin, 0.05f, 20.0f); break;
        case P_SYN_LFO_DEPTH: sp.lfoDepth   = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_FM_RATIO: sp.fmRatio    = clampF(lin, 0.5f, 8.0f); break;
        case P_SYN_FM_INDEX: sp.fmIndex    = clampF(lin, 0.0f, 8.0f); break;
        case P_SYN_FM_DECAY: sp.fmModDecay = clampF(lin, 0.01f, 3.0f); break;
        case P_SYN_FM_FB: sp.fmFeedback = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_WARMTH: sp.feelWarmth = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_MOTION: sp.feelMotion = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_FOLD: sp.fold = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_VEC_X: sp.vecX = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_VEC_Y: sp.vecY = clampF(lin, 0.0f, 1.0f); break;
        case P_SYN_PLUCK_BRIGHT: sp.pluckBright = clampF(lin, 0.0f, 1.0f); break;
        default: break;
      }
    }
  };
  // Song automation: each lane sweeps one parameter from start to end across the song slot that is sounding now.
  // Up to kAutoPerTrack lanes per track. render() cuts blocks on a fixed 64-frame grid while automation is active,
  // so the result does not depend on the audio block size.
  if (playing_ && songMode_ && autoPos_ >= 0 && autoPos_ < p.chainLen) {
    const double totalSlotFrames = double(sceneSteps(p.scenes[autoScene_ < 0 || autoScene_ >= kNumScenes ? 0 : autoScene_])) * stepLen();
    const int64_t gridFrame = ((frame_ - autoStart_) / 64) * 64;     // same value for the whole 64-frame cell
    double u = totalSlotFrames > 1.0 ? double(gridFrame) / totalSlotFrames : 0.0;
    if (u < 0.0) u = 0.0; else if (u > 1.0) u = 1.0;
    const ChainAuto& ca = p.chainAuto[autoPos_];
    for (int t = 0; t < kNumTracks; ++t) {
      for (int ln = 0; ln < kAutoPerTrack; ++ln) {
        const AutoLane& al = ca.tracks[t][ln];
        if (al.paramId < 0) continue;
        if (al.paramId == P_SYN_CUTOFF) {                      // the cutoff sweeps in octaves, not in hertz
          const float s0 = clampF(al.startVal, 60.0f, 12000.0f), s1 = clampF(al.endVal, 60.0f, 12000.0f);
          automate(t, al.paramId, s0 * std::pow(s1 / s0, float(u)));
        } else automate(t, al.paramId, al.startVal + float(u) * (al.endVal - al.startVal));
      }
    }
  }
  // Knob movements of the groove that is sounding: one value per beat, straight lines in between. They come after
  // the song's sweeps, so inside a groove the groove's own movement is what you hear.
  if (playing_ && lastScene_ >= 0 && lastScene_ < kNumScenes && frame_ >= lastFire_ && double(frame_ - lastFire_) < 4.0 * stepLen()) {
    const Scene& sc = p.scenes[lastScene_];
    const int64_t gridFrame = lastFire_ + ((frame_ - lastFire_) / 64) * 64;
    double beat = (double(lastStep_) + double(gridFrame - lastFire_) / stepLen()) * 0.25;
    const double beats = double(sceneSteps(sc)) * 0.25;
    if (beat > beats) beat = beats;
    if (beat < 0.0) beat = 0.0;
    int b0 = int(beat);
    if (b0 >= kLanePoints - 1) b0 = kLanePoints - 2;
    const float fr = float(beat - double(b0));
    for (const SceneLane& ln : sc.lanes) {
      if (ln.paramId < 0) continue;
      const int t = isSynthParam(ln.paramId) ? 1 + ln.index : ln.index;
      if (t < 0 || t >= kNumTracks) continue;
      automate(t, ln.paramId, ln.points[b0] + fr * (ln.points[b0 + 1] - ln.points[b0]));
    }
  }
  // The three LFOs come last: each swings its knob around wherever everything above has left it.
  {
    const double secs = double(n) / sr_;
    const double bps = tempo() / 60.0;
    for (int i = 0; i < kNumLfos; ++i) {
      const ModLfo& lf = p.lfos[i];
      const double hz = lf.sync ? bps / double(lfoBeats(lf.rate)) : double(lfoHz(lf.rate));
      double ph = lfoPhase_[i] + hz * secs;
      if (ph >= 1.0) { ph -= std::floor(ph); lfoRand_[i] = float(int32_t(lfoSeed_ = lfoSeed_ * 1664525u + 1013904223u)) / 2147483648.0f; }
      lfoPhase_[i] = ph;
      float w = 0.0f;
      switch (lf.shape) {
        case 1: w = float(ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph); break;
        case 2: w = float(1.0 - 2.0 * ph); break;
        case 3: w = ph < 0.5 ? 1.0f : -1.0f; break;
        case 4: w = lfoRand_[i]; break;
        default: w = float(std::sin(6.283185307179586 * ph)); break;
      }
      aLfo_[i].store(w, std::memory_order_relaxed);
      if (lf.paramId < 0 || lf.depth <= 0.0f) continue;
      const int t = isSynthParam(lf.paramId) ? 1 + lf.index : lf.index;
      if (t < 0 || t >= kNumTracks) continue;
      const float u = w * (lf.depth > 1.0f ? 1.0f : lf.depth) * 0.5f;
      float* v = nullptr; float lo = 0.0f, hi = 1.0f; bool expo = false;
      switch (lf.paramId) {
        case P_FX_LEVEL: v = &effFx[t].level; break;
        case P_KIT_HARDNESS:
        case P_FX_DRIVE: v = &effFx[t].drive; break;
        case P_FX_EQ_LOW: v = &effFx[t].eqLow; lo = -12.0f; hi = 12.0f; break;
        case P_FX_EQ_HIGH: v = &effFx[t].eqHigh; lo = -12.0f; hi = 12.0f; break;
        case P_FX_DELAY: v = &effFx[t].delaySend; hi = 0.8f; break;
        case P_FX_REVERB: v = &effFx[t].revSend; hi = 0.8f; break;
        default: { int slot, knob; if (fxSlotParam(lf.paramId, slot, knob)) v = &fxSlotKnob(effFx[t].slots[slot], knob); break; }
      }
      if (!v && t >= 1) {
        SynthParams& sp = effSynth[t - 1];
        switch (lf.paramId) {
          case P_SYN_DETUNE: v = &sp.detune; lo = -50.0f; hi = 50.0f; break;
          case P_SYN_CUTOFF: v = &sp.cutoff; lo = 60.0f; hi = 12000.0f; expo = true; break;
          case P_SYN_RES: v = &sp.res; lo = 0.5f; hi = 15.0f; break;
          case P_SYN_DECAY: v = &sp.decay; lo = 0.02f; hi = 3.0f; expo = true; break;
          case P_SYN_LEVEL: v = &sp.level; break;
          case P_SYN_FM_RATIO: v = &sp.fmRatio; lo = 0.5f; hi = 8.0f; break;
          case P_SYN_FM_INDEX: v = &sp.fmIndex; hi = 8.0f; break;
          case P_SYN_FM_FB: v = &sp.fmFeedback; break;
          case P_SYN_WARMTH: v = &sp.feelWarmth; break;
          case P_SYN_MOTION: v = &sp.feelMotion; break;
          case P_SYN_FOLD: v = &sp.fold; break;
          default: break;
        }
      }
      if (!v) continue;
      *v = expo ? clampF(*v * std::pow(hi / lo, u), lo, hi) : clampF(*v + u * (hi - lo), lo, hi);
    }
  }
  for (int t = 0; t < kNumTracks; ++t) {
    if (tr_[t].cDrive != effFx[t].drive) { tr_[t].drive.set(effFx[t].drive); tr_[t].cDrive = effFx[t].drive; }
  }
  const bool trackOuts = trkL_[0] != nullptr;
  if (trackOuts) {
    for (int t = 0; t < kNumTracks; ++t) {
      std::memset(trkL_[t] + trkOff_, 0, sizeof(float) * size_t(n));
      if (trkR_[t]) std::memset(trkR_[t] + trkOff_, 0, sizeof(float) * size_t(n));
    }
  }

  float tb[kNumTracks][2][kBlock];
  float mono[kBlock];
  std::memset(tb, 0, sizeof(tb));
  sampler_.process(tb[0][0], tb[0][1], n);
  for (int s = 0; s < kNumSynths; ++s) {
    std::memset(mono, 0, sizeof(float) * size_t(n));
    StudioTrack& st = studio_[s];
    const bool studio = effSynth[s].mode == SynthMode::Studio && st.state != StudioState::Missing;
    if (ext_[s]) std::memcpy(mono, ext_[s] + extOff_, sizeof(float) * size_t(n));       // the sound comes from outside
    else if (!studio) {
      if (effSynth[s].mode == SynthMode::Studio) effSynth[s] = studioFallback(effSynth[s]);   // no recordings here
      synth_[s].process(mono, n, effSynth[s]);
      synthTail_[s] = effSynth[s];
    } else if (synth_[s].active()) {               // the track just became a real instrument: the synth's last notes end
      synth_[s].allNotesOff();
      synthTail_[s].release = 0.01f;
      synth_[s].process(mono, n, synthTail_[s]);
    }
    std::memcpy(tb[1 + s][0], mono, sizeof(float) * size_t(n));
    std::memcpy(tb[1 + s][1], mono, sizeof(float) * size_t(n));
    if (!ext_[s]) st.player.process(tb[1 + s][0], tb[1 + s][1], n, effSynth[s]);
    if (st.old && !st.player.busyWith(st.old->s.get())) { trash_.push(Trash{nullptr, st.old}); st.old = nullptr; }
  }
  // A track that has had nothing to play for a while costs nothing: its channel strip and effects are skipped.
  // (None of them rings longer than this; delay and reverb are shared and keep running.)
  bool live[kNumTracks];
  for (int t = 0; t < kNumTracks; ++t) {
    // an echo or reverb pedal on the track keeps sounding long after the last note
    bool rings = false;
    for (int sl = 0; sl < kFxSlots; ++sl) rings = rings || (!effFx[t].slots[sl].bypass && Pedal::rings(effFx[t].slots[sl].type));
    const int64_t idleAfter = int64_t(sr_ * (rings ? 20.0 : 0.75));
    bool sound = false;
    for (int i = 0; i < n && !sound; ++i) sound = tb[t][0][i] != 0.0f || tb[t][1][i] != 0.0f;
    TrackState& ts = tr_[t];
    if (sound) ts.idle = 0; else if (ts.idle < idleAfter) ts.idle += n;
    live[t] = ts.idle < idleAfter;
    if (!live[t]) {                                // a silent track takes new fader positions at once: no glide when it wakes up
      for (int sl = 0; sl < kFxSlots; ++sl) ts.fxSlots[sl].pedal.sleep();   // and its pedals start clean
      ts.level.reset(effFx[t].mute ? 0.0f : effFx[t].level);
      ts.dSend.reset(effFx[t].delaySend); ts.rSend.reset(effFx[t].revSend);
    }
  }
  {  // the pedals' clock: the tempo, and where in the groove this block starts
    const bool have = playing_ && frame_ >= lastFire_ && double(frame_ - lastFire_) < 4.0 * stepLen();
    const double beatNow = have ? (double(lastStep_) + double(frame_ - lastFire_) / stepLen()) * 0.25 : 0.0;
    const float bpmNow = float(tempo());
    for (int t = 0; t < kNumTracks; ++t)
      for (int sl = 0; sl < kFxSlots; ++sl)
        tr_[t].fxSlots[sl].pedal.setClock(bpmNow, have, beatNow, (effFx[t].slots[sl].flags & kFxSync) != 0, scaleHz_);
    perf_.setClock(bpmNow, have, beatNow, true, scaleHz_);
  }
  // what is held on the whole mix while playing live
  const FxType perfType = FxType(aPerfType_.load(std::memory_order_relaxed));
  const int perfVoice = aPerfVoice_.load(std::memory_order_relaxed);
  const bool perfOn = aPerfOn_.load(std::memory_order_relaxed) && perfType != FxType::Off, perfRings = Pedal::rings(perfType);
  const float pk[4] = {aPerfK_[0].load(), aPerfK_[1].load(), aPerfK_[2].load(), aPerfK_[3].load()};
  if (perfOn) perfTail_ = perfRings ? int64_t(sr_ * 10.0) : int64_t(sr_ * 0.05);
  const float djTarget = aDjFilter_.load(std::memory_order_relaxed);
  djNow_ += (djTarget - djNow_) * 0.2f;
  const bool djOn = std::fabs(djNow_) > 0.02f;
  float djG = 0.0f;
  if (djOn) {
    const float fc = djNow_ < 0.0f ? 18000.0f * std::pow(0.005f, -djNow_) : 20.0f * std::pow(300.0f, djNow_);
    djG = std::tan(3.14159265f * (fc > float(sr_) * 0.45f ? float(sr_) * 0.45f : fc) / float(sr_));
  } else { djIc_[0][0] = djIc_[0][1] = djIc_[1][0] = djIc_[1][1] = 0.0f; }
  float trackPeak[kNumTracks] = {};
  for (int i = 0; i < n; ++i) {
    float mL = 0, mR = 0, dL = 0, dR = 0, rL = 0, rR = 0;
    for (int t = 0; t < kNumTracks; ++t) {
      if (!live[t]) continue;
      const TrackFx& fx = effFx[t];
      TrackState& ts = tr_[t];
      const float lvl = ts.level.next(fx.mute ? 0.0f : fx.level);
      const float ds = ts.dSend.next(fx.delaySend), rs = ts.rSend.next(fx.revSend);
      float xl = ts.hi[0].tick(ts.lo[0].tick(ts.drive.tick(tb[t][0][i] * lvl)));
      float xr = ts.hi[1].tick(ts.lo[1].tick(ts.drive.tick(tb[t][1][i] * lvl)));
      for (int sl = 0; sl < kFxSlots; ++sl) {
        const FxSlot& fs = fx.slots[sl];
        if (fs.bypass || fs.type == FxType::Off) continue;
        FxSlotState& st = ts.fxSlots[sl];
        const float inL = xl, inR = xr;
        const bool keepSub = (fs.flags & kFxKeepSub) != 0;
        float lowMid = 0.0f;
        if (keepSub) {                             // the lows go round the pedal: clean, and in the middle
          st.sub[0][0] += subK_ * (xl - st.sub[0][0]); st.sub[0][1] += subK_ * (st.sub[0][0] - st.sub[0][1]);
          st.sub[1][0] += subK_ * (xr - st.sub[1][0]); st.sub[1][1] += subK_ * (st.sub[1][0] - st.sub[1][1]);
          xl -= st.sub[0][1]; xr -= st.sub[1][1];
          lowMid = 0.5f * (st.sub[0][1] + st.sub[1][1]);
        }
        // A standard pedal on character 0 sounds as it always has; its third knob is its level.
        if (fs.voice == 0 && uint8_t(fs.type) <= uint8_t(FxType::Compressor)) {
          switch (fs.type) {
            case FxType::Overdrive:
              if (i == 0) st.drive.set(fs.amount);
              xl = st.drive.tick(xl); xr = st.drive.tick(xr);
              break;
            case FxType::Bitcrush:
              st.crush.tick(xl, xr, fs.amount, fs.rate);
              break;
            case FxType::Chorus:
              st.chorus.tick(xl, xr, fs.amount, fs.rate);
              break;
            case FxType::Phaser:
              st.phaser.tick(xl, xr, fs.amount, fs.rate);
              break;
            case FxType::Filter: {
              if (i == 0) {
                const float cf = 100.0f * std::pow(100.0f, fs.amount);
                const float q = 0.7f + fs.rate * 8.0f;
                st.flt[0].set(sr_, cf, q); st.flt[1].set(sr_, cf, q);
              }
              xl = st.flt[0].low(xl); xr = st.flt[1].low(xr);
              break;
            }
            case FxType::Compressor:
              st.comp.tick(xl, xr, fs.amount);
              break;
            default: break;
          }
          if (fs.p3 != 0.5f) { xl *= fs.p3 * 2.0f; xr *= fs.p3 * 2.0f; }
        } else {
          st.pedal.tick(fs.type, fs.voice, xl, xr, fs.amount, fs.rate, fs.p3, fs.p4);
        }
        if (keepSub) { xl += lowMid; xr += lowMid; }
        if (fs.mix < 1.0f) { xl = inL + (xl - inL) * fs.mix; xr = inR + (xr - inR) * fs.mix; }
      }
      if (trackOuts) { trkL_[t][trkOff_ + i] = xl; if (trkR_[t]) trkR_[t][trkOff_ + i] = xr; }
      { const float ax = std::fabs(xl) > std::fabs(xr) ? std::fabs(xl) : std::fabs(xr); if (ax > trackPeak[t]) trackPeak[t] = ax; }
      mL += xl; mR += xr; dL += xl * ds; dR += xr * ds; rL += xl * rs; rR += xr * rs;
    }
    float oL, oR;
    delay_.tick(dL, dR, p.delayFeedback, oL, oR); mL += oL; mR += oR;
    reverb_.tick(rL, rR, oL, oR); mL += oL; mR += oR;
    const float g = master_.next(masterVal);
    mL *= g; mR *= g;
    if (perfTail_ > 0) {
      perfMix_ += ((perfOn ? 1.0f : 0.0f) - perfMix_) * 0.004f;
      if (perfRings) {                             // only what is held goes in; what rings comes on top
        float yl = mL * perfMix_, yr = mR * perfMix_;
        const float inL = yl, inR = yr;
        perf_.tick(perfType, perfVoice, yl, yr, pk[0], pk[1], pk[2], pk[3]);
        mL += yl - inL; mR += yr - inR;
      } else {
        float yl = mL, yr = mR;
        perf_.tick(perfType, perfVoice, yl, yr, pk[0], pk[1], pk[2], pk[3]);
        mL += (yl - mL) * perfMix_; mR += (yr - mR) * perfMix_;
      }
      if (!perfOn) --perfTail_;
    } else perfMix_ = 0.0f;
    if (djOn) {
      float* ch[2] = {&mL, &mR};
      for (int c = 0; c < 2; ++c) {
        const float x = *ch[c];
        const float v1 = (djIc_[c][0] + djG * (x - djIc_[c][1])) / (1.0f + djG * (djG + 0.8f));
        const float v2 = djIc_[c][1] + djG * v1;
        djIc_[c][0] = 2.0f * v1 - djIc_[c][0]; djIc_[c][1] = 2.0f * v2 - djIc_[c][1];
        *ch[c] = djNow_ < 0.0f ? v2 : x - 0.8f * v1 - v2;
      }
    }
    limiter_.tick(mL, mR);
    l[i] = mL; r[i] = mR;
    peakL_ = std::fabs(mL) > peakL_ * 0.9995f ? std::fabs(mL) : peakL_ * 0.9995f;
    peakR_ = std::fabs(mR) > peakR_ * 0.9995f ? std::fabs(mR) : peakR_ * 0.9995f;
  }
  const float fall = std::exp(-float(n) / (0.3f * float(sr_)));
  for (int t = 0; t < kNumTracks; ++t) {
    const float was = aTrackPeak_[t].load(std::memory_order_relaxed) * fall;
    aTrackPeak_[t].store(trackPeak[t] > was ? trackPeak[t] : was, std::memory_order_relaxed);
  }
}

void Engine::render(float* outL, float* outR, int frames) {
  processCommands();
  int done = 0;
  extOff_ = 0; outCount_ = 0;
  while (done < frames) {
    int n = frames - done;
    if (playing_) {
      renderDone_ = done;
      while (nextFire_ <= frame_) fireStep();           // every step starts on its exact sample
      for (int pad = 0; pad < kNumPads; ++pad) {
        Ratchet& rt = ratchets_[pad];
        while (rt.active && rt.nextFrame <= frame_) {
          sampler_.trigger(rt.pad, proj_->pads[rt.pad], padSample(rt.pad), 2);
          if (++rt.done >= rt.hits) rt.active = false;
          else rt.nextFrame = std::llround(rt.base + double(rt.done) * rt.interval);   // from the step start: no rounding build-up
        }
      }
      int64_t until = nextFire_ - frame_;
      for (int pad = 0; pad < kNumPads; ++pad) {
        if (ratchets_[pad].active) {
          const int64_t ru = ratchets_[pad].nextFrame - frame_;
          if (ru < until) until = ru;
        }
      }
      if (until < n) n = int(until);
      if (songMode_) {                          // automation grid, see renderAudio
        const int g = 64 - int(((frame_ - autoStart_) % 64 + 64) % 64);
        if (g < n) n = g;
      }
      if (frame_ >= lastFire_ && lastScene_ >= 0 && lastScene_ < kNumScenes) {   // the same for a groove's knob movements
        bool lanes = false;
        for (const SceneLane& ln : proj_->scenes[lastScene_].lanes) lanes = lanes || ln.paramId >= 0;
        if (lanes) { const int g = 64 - int((frame_ - lastFire_) % 64); if (g < n) n = g; }
      }
    }
    if (n > kBlock) n = kBlock;
    trkOff_ = done;
    renderAudio(outL + done, outR + done, n);
    extOff_ += n;
    frame_ += n; done += n;
  }
  for (int t = 0; t < kNumTracks; ++t) { trkL_[t] = nullptr; trkR_[t] = nullptr; }   // the pointers were for this call
  aPeakL_.store(peakL_, std::memory_order_relaxed);
  aPeakR_.store(peakR_, std::memory_order_relaxed);
}

void Engine::renderInterleaved(float* out, int frames) {
  float l[kBlock], r[kBlock];
  int done = 0;
  while (done < frames) {
    const int n = frames - done > kBlock ? kBlock : frames - done;
    render(l, r, n);
    for (int i = 0; i < n; ++i) { out[2 * (done + i)] = l[i]; out[2 * (done + i) + 1] = r[i]; }
    done += n;
  }
}

}  // namespace ld
