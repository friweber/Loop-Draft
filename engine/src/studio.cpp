#include "loopdraft/studio.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

#include "files.h"

namespace ld {

bool decodeVorbis(const uint8_t* data, size_t size, std::vector<int16_t>& out, int& channels, int& rate);   // vorbis.cpp

// ------------------------------------------------------------------ the list of sounds

namespace {
constexpr StudioInfo kInstruments[] = {
#define LD_STUDIO_INSTRUMENT(id, name, group, file, release, octave, holds) StudioInfo{id, name, group, file, release, octave, holds, 0, "", ""},
#define LD_STUDIO_HIT(id, name, group, file, gm, lane, pad)
#include "studio_table.inc"
#undef LD_STUDIO_INSTRUMENT
#undef LD_STUDIO_HIT
};
constexpr StudioInfo kHits[] = {
#define LD_STUDIO_INSTRUMENT(id, name, group, file, release, octave, holds)
#define LD_STUDIO_HIT(id, name, group, file, gm, lane, pad) StudioInfo{id, name, group, file, 0.0f, 0, 0, gm, lane, pad},
#include "studio_table.inc"
#undef LD_STUDIO_INSTRUMENT
#undef LD_STUDIO_HIT
};
}  // namespace

StudioList studioInstruments() { return {kInstruments, int(sizeof(kInstruments) / sizeof(kInstruments[0]))}; }
StudioList studioHits() { return {kHits, int(sizeof(kHits) / sizeof(kHits[0]))}; }

const StudioInfo* studioInfo(int id, bool drum) {
  for (const auto& i : drum ? studioHits() : studioInstruments()) if (i.id == id) return &i;
  return nullptr;
}

const StudioInfo* studioByName(const std::string& name, bool drum) {
  for (const auto& i : drum ? studioHits() : studioInstruments()) if (name == i.name) return &i;
  return nullptr;
}

void setStudioInstrument(SynthParams& sp, int id) {
  const StudioInfo* i = studioInfo(id, false);
  if (!i) return;
  const bool chord = sp.chord;
  sp = SynthParams{};
  sp.chord = chord;
  sp.mode = SynthMode::Studio;
  sp.studio = uint16_t(id);
  sp.octaveShift = i->octave;
  sp.attack = 0.001f; sp.decay = 3.0f; sp.sustain = 1.0f; sp.release = i->release;
  sp.cutoff = 12000.0f; sp.res = 0.7f;
  sp.lfoTarget = LfoTarget::Off; sp.lfoRate = 5.2f; sp.lfoDepth = 0.12f;      // ready to be a vibrato
  sp.feelWarmth = 0.5f; sp.feelMotion = 0.2f; sp.vecX = 0.5f; sp.vecY = 0.5f;
}

SynthParams studioFallback(const SynthParams& p) {
  SynthParams s = p;
  const StudioInfo* i = studioInfo(p.studio, false);
  const auto is = [i](const char* g) { return i && std::strcmp(i->group, g) == 0; };
  s.detune = 6.0f; s.fold = 0.0f; s.feelMotion = 0.3f;
  if (i && i->holds && is("keys")) {
    s.mode = SynthMode::Organ; s.vecX = 0.45f; s.vecY = 0.2f; s.fmIndex = 0.0f; s.cutoff = std::min(p.cutoff, 5000.0f);
  } else if (i && i->holds) {
    s.mode = SynthMode::Unison; s.wave1 = Wave::Saw; s.detune = is("strings") ? 14.0f : 5.0f; s.vecX = is("strings") ? 0.7f : 0.25f; s.vecY = 0.1f;
    s.cutoff = std::min(p.cutoff, is("winds") ? 1800.0f : 2600.0f); s.res = 0.8f; s.attack = std::max(p.attack, 0.03f); s.sustain = std::min(p.sustain, 0.8f);
  } else if (is("keys") || is("mallets")) {
    s.mode = SynthMode::Fm; s.fmRatio = is("mallets") ? 3.5f : 2.0f; s.fmIndex = 2.0f; s.fmModDecay = 0.25f; s.fmFeedback = 0.05f;
    s.cutoff = std::min(p.cutoff, 5000.0f); s.decay = std::min(p.decay, 1.2f); s.sustain = 0.0f;
  } else {
    s.mode = SynthMode::Pluck; s.pluckBright = is("bass") ? 0.35f : 0.55f; s.cutoff = std::min(p.cutoff, 6000.0f);
  }
  return s;
}

// ------------------------------------------------------------------ packs

namespace {

uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

constexpr uint32_t kMargin = 16;                   // samples the interpolation may look at beyond a recording
constexpr uint32_t kTail = 48;                     // samples after the loop's end that repeat its beginning

bool fail(std::string* error, const char* why) { if (error) *error = why; return false; }

bool decode(const std::vector<uint8_t>& b, StudioSound& s, std::string* error) {
  if (b.size() < 16 || std::memcmp(b.data(), "LDSB", 4) != 0 || rd16(&b[4]) != 1) return fail(error, "not a sound pack");
  s.drum = rd16(&b[6]) == 1;
  const size_t nz = rd16(&b[8]), ns = rd16(&b[10]);
  s.channels = rd16(&b[12]);
  if (nz < 1 || nz > 512 || ns < 1 || ns > 64 || s.channels < 1 || s.channels > 2) return fail(error, "the pack's table is damaged");
  size_t at = 16;
  if (b.size() < at + nz * 36) return fail(error, "the pack is cut off");
  struct Loop { uint32_t xfade; float rho; };
  std::vector<Loop> loops(nz);
  s.zones.resize(nz);
  for (size_t i = 0; i < nz; ++i, at += 36) {
    const uint8_t* p = &b[at];
    StudioZone& z = s.zones[i];
    z.lo = p[0]; z.hi = p[1]; z.layer = p[2]; z.take = p[3]; z.stream = p[4];
    loops[i].rho = float(p[5]) / 255.0f;
    z.root = float(int32_t(rd32(p + 8))) / 100.0f;
    std::memcpy(&z.gain, p + 12, 4);
    z.start = rd32(p + 16); z.length = rd32(p + 20); z.loopStart = rd32(p + 24); z.loopEnd = rd32(p + 28);
    loops[i].xfade = rd32(p + 32);
    if (z.stream >= ns || !(z.gain > 0.0f && z.gain < 100.0f) || z.lo > z.hi || z.layer > 1) return fail(error, "the pack's table is damaged");
    if (z.layer == 1) s.layers = true;
  }
  std::vector<std::pair<const uint8_t*, size_t>> parts;
  for (size_t i = 0; i < ns; ++i) {
    if (b.size() < at + 4) return fail(error, "the pack is cut off");
    const size_t n = rd32(&b[at]); at += 4;
    if (n > b.size() - at) return fail(error, "the pack is cut off");
    parts.push_back({&b[at], n}); at += n;
  }
  // The streams are independent, so they are decoded side by side.
  s.pcm.resize(ns);
  std::vector<int> ok(ns, 0), rates(ns, 0);
  const auto one = [&](size_t i) {
    int ch = 0;
    ok[i] = decodeVorbis(parts[i].first, parts[i].second, s.pcm[i], ch, rates[i]) && ch == s.channels ? 1 : 0;
  };
  const size_t hw = std::max(1u, std::thread::hardware_concurrency());
  const size_t workers = std::min<size_t>(ns, std::min<size_t>(4, hw));
  if (workers <= 1) for (size_t i = 0; i < ns; ++i) one(i);
  else {
    std::vector<std::thread> th;
    for (size_t w = 0; w < workers; ++w) th.emplace_back([&, w] { for (size_t i = w; i < ns; i += workers) one(i); });
    for (auto& t : th) t.join();
  }
  for (size_t i = 0; i < ns; ++i) if (!ok[i] || rates[i] != rates[0]) return fail(error, "the pack's audio is damaged");
  s.rate = double(rates[0]);
  const size_t ch = size_t(s.channels);
  for (size_t i = 0; i < nz; ++i) {
    StudioZone& z = s.zones[i];
    std::vector<int16_t>& pcm = s.pcm[z.stream];
    const uint64_t frames = pcm.size() / ch;
    if (z.length < 8 || z.start < kMargin || uint64_t(z.start) + z.length + kMargin > frames) return fail(error, "a recording lies outside its stream");
    if (z.loopEnd == 0) continue;
    if (z.loopEnd > z.length || z.loopStart + 64 > z.loopEnd || z.length < z.loopEnd + kTail) return fail(error, "a loop lies outside its recording");
    // The last stretch of the loop fades into what comes before its beginning, so going round cannot be heard. How
    // much the two are alike (rho) decides how the fade keeps its level.
    int16_t* d = pcm.data() + size_t(z.start) * ch;
    const uint32_t w = std::min(loops[i].xfade, std::min(z.loopStart, z.loopEnd - z.loopStart));
    for (uint32_t k = 0; k < w; ++k) {
      const float th = (float(k) + 0.5f) / float(w) * 1.5707963f;
      const float c = std::cos(th), sn = std::sin(th), g = 1.0f / std::sqrt(1.0f + loops[i].rho * std::sin(2.0f * th));
      for (size_t cc = 0; cc < ch; ++cc) {
        int16_t& e = d[size_t(z.loopEnd - w + k) * ch + cc];
        const float v = (float(e) * c + float(d[size_t(z.loopStart - w + k) * ch + cc]) * sn) * g;
        e = int16_t(std::lround(std::max(-32768.0f, std::min(32767.0f, v))));
      }
    }
    std::memcpy(d + size_t(z.loopEnd) * ch, d + size_t(z.loopStart) * ch, sizeof(int16_t) * kTail * ch);
  }
  return true;
}

// Everything that has been loaded, shared by the whole program.
struct Key {
  int id = 0;
  int rate = 0;                                    // 0: an instrument. Otherwise: a drum hit, made for this sample rate
  bool operator<(const Key& o) const { return rate != o.rate ? rate < o.rate : id < o.id; }
  bool operator==(const Key& o) const { return id == o.id && rate == o.rate; }
};
struct Loaded {
  std::shared_ptr<const StudioSound> snd;
  std::shared_ptr<const Sample> pad;
  uint64_t used = 0;
  bool collected = false;                          // somebody has come for it since it was loaded
  explicit operator bool() const { return snd || pad; }
  bool idle() const { return snd ? snd.use_count() == 1 : pad.use_count() == 1; }
  size_t bytes() const { return snd ? snd->bytes() : (pad->l.size() + pad->r.size()) * sizeof(float); }
};

class Library {
 public:
  ~Library() { rest(); }
  void rest() {
    { std::lock_guard<std::mutex> g(m_); stop_ = true; queue_.clear(); }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
    std::lock_guard<std::mutex> g(m_);
    stop_ = false;
  }
  void reader(StudioReader r) {
    std::lock_guard<std::mutex> g(m_);
    read_ = std::move(r); failed_.clear();
  }
  Loaded peek(Key key) {
    std::lock_guard<std::mutex> g(m_);
    const auto it = have_.find(key);
    if (it == have_.end()) return {};
    it->second.used = ++clock_;
    it->second.collected = true;
    return it->second;
  }
  bool failed(Key key) { std::lock_guard<std::mutex> g(m_); return failed_.count(key) != 0; }
  Loaded load(Key key) {
    if (Loaded l = peek(key)) return l;
    if (failed(key)) return {};
    std::lock_guard<std::mutex> one(loading_);     // two threads never decode the same pack
    if (Loaded l = peek(key)) return l;
    const StudioInfo* info = studioInfo(key.id, key.rate != 0);
    StudioReader r;
    { std::lock_guard<std::mutex> g(m_); r = read_; }
    Loaded l;
    std::vector<uint8_t> bytes;
    if (info && r && r(info->file, bytes)) {
      auto s = std::make_shared<StudioSound>();
      std::string why;
      if (decode(bytes, *s, &why) && s->drum == (key.rate != 0)) {
        s->id = info->id;
        if (key.rate) l.pad = makeStudioPad(*s, double(key.rate)); else l.snd = s;
      }
    }
    std::lock_guard<std::mutex> g(m_);
    if (!l) { failed_.insert(key); return {}; }
    l.used = ++clock_;
    have_[key] = l;
    trim(kKeep);
    return l;
  }
  void request(Key key) {
    std::lock_guard<std::mutex> g(m_);
    if (have_.count(key) || failed_.count(key)) return;
    if (!read_ || !studioInfo(key.id, key.rate != 0)) { failed_.insert(key); return; }   // a program without packs: no need for a thread
    if (std::find(queue_.begin(), queue_.end(), key) != queue_.end()) return;
    queue_.push_back(key);
    if (!th_.joinable()) th_ = std::thread([this] { run(); });
    cv_.notify_all();
  }
  void forget() { std::lock_guard<std::mutex> g(m_); trim(0); failed_.clear(); }

 private:
  static constexpr size_t kKeep = 96u << 20;       // unused sounds are kept up to this size, the ones used last
  void run() {
    for (;;) {
      Key key;
      {
        std::unique_lock<std::mutex> g(m_);
        cv_.wait(g, [this] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        key = queue_.front();
      }
      load(key);
      std::lock_guard<std::mutex> g(m_);
      const auto it = std::find(queue_.begin(), queue_.end(), key);
      if (it != queue_.end()) queue_.erase(it);
    }
  }
  // May it go? Not the one that was used last, and not one that was asked for a moment ago and still waits to be
  // collected: a project with many instruments would otherwise push out its own sounds while it loads them.
  bool ripe(const Loaded& l) const { return l.used != clock_ && (l.collected || clock_ - l.used > 400); }
  void trim(size_t keep) {
    size_t total = 0;
    for (const auto& e : have_) total += e.second.bytes();
    while (total > keep) {
      auto old = have_.end();
      for (auto it = have_.begin(); it != have_.end(); ++it)
        if (it->second.idle() && (keep == 0 || ripe(it->second)) && (old == have_.end() || it->second.used < old->second.used)) old = it;
      if (old == have_.end()) break;
      total -= old->second.bytes();
      have_.erase(old);
    }
  }
  std::mutex m_, loading_;
  std::condition_variable cv_;
  std::thread th_;
  std::map<Key, Loaded> have_;
  std::set<Key> failed_;
  std::deque<Key> queue_;
  StudioReader read_;
  uint64_t clock_ = 0;
  bool stop_ = false;
};

Library& library() { static Library l; return l; }
Key padKey(int id, double rate) { return Key{id, int(rate + 0.5)}; }

// ------------------------------------------------------------------ interpolation

// Eight neighbours of a position, weighted by a windowed sinc: 256 positions in between, and straight lines between those.
struct Kernel {
  static constexpr int kTaps = 8, kPhases = 256;
  float c[kPhases + 1][kTaps], d[kPhases + 1][kTaps];
  Kernel() {
    for (int p = 0; p <= kPhases; ++p) {
      double sum = 0.0;
      for (int k = 0; k < kTaps; ++k) {
        const double x = double(k - 3) - double(p) / kPhases;
        const double s = std::fabs(x) < 1e-9 ? 1.0 : std::sin(kPi * 0.94 * x) / (kPi * 0.94 * x);
        const double u = x / 4.0;
        const double w = std::fabs(u) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(kPi * u) + 0.08 * std::cos(2.0 * kPi * u);
        c[p][k] = float(s * w); sum += s * w;
      }
      for (int k = 0; k < kTaps; ++k) c[p][k] = float(c[p][k] / sum);
    }
    for (int p = 0; p <= kPhases; ++p)
      for (int k = 0; k < kTaps; ++k) d[p][k] = p < kPhases ? c[p + 1][k] - c[p][k] : 0.0f;
  }
};
const Kernel kKernel;

inline float unit(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

}  // namespace

std::shared_ptr<const StudioSound> decodeStudio(const std::vector<uint8_t>& bytes, std::string* error) {
  auto s = std::make_shared<StudioSound>();
  if (!decode(bytes, *s, error)) return nullptr;
  return s;
}

void setStudioReader(StudioReader reader) { library().reader(std::move(reader)); }

void setStudioFolder(const std::string& folder) {
  setStudioReader([folder](const std::string& file, std::vector<uint8_t>& bytes) {
    FILE* f = openFile((folder + "/" + file).c_str(), "rb");
    if (!f) return false;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) bytes.insert(bytes.end(), buf, buf + n);
    std::fclose(f);
    return !bytes.empty();
  });
}

std::shared_ptr<const StudioSound> studioLoad(int id) { return library().load(Key{id, 0}).snd; }
std::shared_ptr<const StudioSound> studioPeek(int id) { return library().peek(Key{id, 0}).snd; }
void studioRequest(int id) { library().request(Key{id, 0}); }
bool studioFailed(int id) { return library().failed(Key{id, 0}); }
std::shared_ptr<const Sample> studioPadLoad(int id, double rate) { return library().load(padKey(id, rate)).pad; }
std::shared_ptr<const Sample> studioPadPeek(int id, double rate) { return library().peek(padKey(id, rate)).pad; }
void studioPadRequest(int id, double rate) { library().request(padKey(id, rate)); }
bool studioPadFailed(int id, double rate) { return library().failed(padKey(id, rate)); }
void studioForget() { library().forget(); }
void studioRest() { library().rest(); }

std::unique_ptr<Sample> makeStudioPad(const StudioSound& s, double sampleRate) {
  auto out = std::make_unique<Sample>();
  out->rate = sampleRate;
  const double step = s.rate / sampleRate;         // how far one output sample moves in the recording
  // A windowed sinc, tabulated: 512 positions between two samples, straight lines between those.
  constexpr int kHalf = 16, kTaps = 2 * kHalf, kPos = 512;
  const double cut = std::min(1.0, 1.0 / step) * 0.97;
  std::vector<float> tab(size_t(kPos + 1) * kTaps);
  for (int p = 0; p <= kPos; ++p) {
    double w[kTaps], sum = 0.0;
    for (int k = 0; k < kTaps; ++k) {
      const double x = double(k - kHalf + 1) - double(p) / kPos;
      const double u = std::max(-1.0, std::min(1.0, x / kHalf));
      w[k] = (std::fabs(x) < 1e-9 ? 1.0 : std::sin(kPi * cut * x) / (kPi * cut * x)) * (0.42 + 0.5 * std::cos(kPi * u) + 0.08 * std::cos(2.0 * kPi * u));
      sum += w[k];
    }
    for (int k = 0; k < kTaps; ++k) tab[size_t(p * kTaps + k)] = float(w[k] / sum);
  }
  const size_t ch = size_t(s.channels);
  size_t total = 0;
  for (const auto& z : s.zones) total += size_t(double(z.length) / step) + 8;
  out->l.reserve(total);
  if (ch == 2) out->r.reserve(total);
  std::vector<float> in;
  for (const auto& z : s.zones) {
    Sample::Take t;
    t.layer = z.layer;
    t.from = uint32_t(out->l.size());
    const int16_t* d = s.pcm[z.stream].data() + size_t(z.start) * ch;
    in.assign((size_t(z.length) + 2 * kTaps) * ch, 0.0f);       // silence on both sides
    const float g = z.gain / 32768.0f;
    for (size_t i = 0; i < size_t(z.length) * ch; ++i) in[size_t(kTaps) * ch + i] = float(d[i]) * g;
    const size_t n = size_t(double(z.length) / step);
    for (size_t i = 0; i < n; ++i) {
      const double pos = double(i) * step;
      const size_t i0 = size_t(pos);
      const float f = float(pos - double(i0)) * float(kPos);
      const int ph = std::min(kPos - 1, int(f));
      const float ff = f - float(ph);
      const float *a = &tab[size_t(ph * kTaps)], *b = a + kTaps;
      const float* x = &in[(size_t(kTaps) + i0 - size_t(kHalf - 1)) * ch];
      float l = 0.0f, r = 0.0f;
      if (ch == 1) for (int k = 0; k < kTaps; ++k) l += (a[k] + ff * (b[k] - a[k])) * x[k];
      else for (int k = 0; k < kTaps; ++k) { const float w = a[k] + ff * (b[k] - a[k]); l += w * x[2 * k]; r += w * x[2 * k + 1]; }
      out->l.push_back(l);
      if (ch == 2) out->r.push_back(r);
    }
    t.to = uint32_t(out->l.size());
    out->takes.push_back(t);
    for (int k = 0; k < 8; ++k) { out->l.push_back(0.0f); if (ch == 2) out->r.push_back(0.0f); }
  }
  return out;
}

// ------------------------------------------------------------------ playing

void StudioPlayer::init(double sr) {
  sr_ = sr; clock_ = 0; snd_ = nullptr; cut_ = -1.0f; amp_ = 1.0f;
  for (auto& v : v_) v = Voice{};
  for (auto& f : flt_) f.reset();
}

void StudioPlayer::setSound(const StudioSound* s) {
  if (s == snd_) return;
  for (auto& v : v_) if (v.stage != Off && v.snd != s) v.stage = Cut;
  snd_ = s;
}

bool StudioPlayer::busyWith(const StudioSound* s) const {
  for (const auto& v : v_) if (v.stage != Off && v.snd == s) return true;
  return false;
}

void StudioPlayer::drop(const StudioSound* s) {
  for (auto& v : v_) if (v.snd == s) { v.stage = Off; v.snd = nullptr; v.data = nullptr; }
  if (snd_ == s) snd_ = nullptr;
}

StudioPlayer::Voice* StudioPlayer::pick() {
  int sounding = 0;
  Voice* free = nullptr;
  for (auto& v : v_) {
    if (v.stage == Off) { if (!free) free = &v; }
    else if (v.stage != Cut) ++sounding;
  }
  if (sounding >= kVoices - 4 || !free) {          // too many: the quietest one that was let go stops, else the oldest
    Voice* t = nullptr;
    for (auto& v : v_) if (v.stage == Release && (!t || v.env < t->env)) t = &v;
    if (!t) for (auto& v : v_) if (v.stage != Off && v.stage != Cut && (!t || v.born < t->born)) t = &v;
    if (t) { if (free) t->stage = Cut; else free = t; }
    if (!free) free = &v_[0];
  }
  return free;
}

void StudioPlayer::start(const StudioZone& z, int midi, float gain, float pan, float cents, int wait, int64_t gate, int tag) {
  Voice* t = pick();
  *t = Voice{};
  t->snd = snd_;
  t->ch = snd_->channels;
  t->data = snd_->pcm[z.stream].data() + size_t(z.start) * size_t(t->ch);
  t->length = z.length; t->loopStart = z.loopStart; t->loopEnd = z.loopEnd;
  t->root = z.root;
  t->semis = t->target = float(midi) + cents * 0.01f;
  const float a = (pan + 1.0f) * 0.25f * float(kPi);
  t->gl = gain * z.gain * 1.41421356f * std::cos(a); t->gr = gain * z.gain * 1.41421356f * std::sin(a);
  t->stage = Attack; t->tag = tag; t->gate = gate; t->wait = wait;
  t->born = ++clock_;
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  t->lfoPh = float(rng_ & 0xFFFFu) / 65536.0f * 0.2f;
}

void StudioPlayer::noteOn(int midi, int vel, int64_t gateFrames, int voicesInChord, int tag, bool slide, const SynthParams& p) {
  if (!snd_) return;
  if (slide && voicesInChord <= 1) {               // the note that sounds is bent to the new one, as on the other synths
    Voice* t = nullptr;
    for (auto& v : v_) if (v.stage != Off && v.stage != Cut && (!t || v.born > t->born)) t = &v;
    if (t) {
      const float by = float(midi) - t->target;
      for (auto& v : v_)                           // both halves of a pair move
        if (v.stage != Off && v.stage != Cut && v.born + 1 >= t->born && v.tag == t->tag) {
          v.target += by; v.gate = gateFrames; if (v.stage == Release) v.stage = Decay;
        }
      const int old = t->tag;
      for (auto& v : v_) if (v.stage != Off && v.stage != Cut && v.born + 1 >= t->born && v.tag == old) v.tag = tag;
      return;
    }
  }
  const float touch = unit(p.vecX);
  const float hard = touch + 0.35f * velAccent(vel);
  const int layer = snd_->layers && hard >= 0.7f ? 1 : 0;
  const auto rnd = [this] { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return float(rng_) / 4294967296.0f * 2.0f - 1.0f; };
  const float human = unit(p.feelMotion);
  const auto zone = [&](int key, int skip) -> const StudioZone* {
    const StudioZone* first = nullptr;
    int n = 0;
    for (const auto& z : snd_->zones) if (z.layer == layer && key >= z.lo && key <= z.hi) { if (!first) first = &z; ++n; }
    if (n < 2) return first;
    int want = int((turn_[0] + uint32_t(skip)) % uint32_t(n));
    for (const auto& z : snd_->zones) if (z.layer == layer && key >= z.lo && key <= z.hi && want-- == 0) return &z;
    return first;
  };
  const StudioZone* z = zone(midi, 0);
  if (!z) return;
  const float chord = 1.0f / std::sqrt(float(voicesInChord < 1 ? 1 : voicesInChord));
  const float g = velGain(vel) * (0.7f + 0.6f * touch) * chord * (1.0f + 0.10f * human * rnd());
  const float width = unit(p.vecY) * 2.0f;
  if (snd_->channels == 1 && width > 1.02f) {      // one microphone, asked to be wide: played twice, left and right
    const float w = width - 1.0f;
    const StudioZone* other = zone(midi, 1);
    if (other == z) {                              // no second take: the neighbour's recording, so the two never move as one
      const StudioZone* beside = zone(z->hi < 127 ? z->hi + 1 : z->lo - 1, 0);
      if (beside && std::fabs(beside->root - float(midi)) < 6.5f) other = beside;
    }
    start(*z, midi, g * 0.78f, -w, -2.0f - 3.0f * w + 4.0f * human * rnd(), 0, gateFrames, tag);
    start(*other, midi, g * 0.78f, w, 2.0f + 3.0f * w + 4.0f * human * rnd(), int(sr_ * (0.007 + 0.006 * double(w))), gateFrames, tag);
  } else {
    start(*z, midi, g, 0.0f, 5.0f * human * rnd(), 0, gateFrames, tag);
  }
  ++turn_[0];
}

void StudioPlayer::noteOff(int tag) {
  for (auto& v : v_) if ((v.stage == Attack || v.stage == Decay) && v.gate < 0 && v.tag == tag) v.stage = Release;
}

void StudioPlayer::allNotesOff() {
  for (auto& v : v_) if (v.stage == Attack || v.stage == Decay) v.stage = Release;
}

bool StudioPlayer::process(float* l, float* r, int n, const SynthParams& p) {
  bool any = false;
  for (const auto& v : v_) any = any || v.stage != Off;
  if (!any) { cut_ = -1.0f; tilt_[0] = tilt_[1] = 0.0f; for (auto& f : flt_) f.reset(); return false; }
  const float sr = float(sr_);
  const auto mul = [&](float sec) { return std::exp(std::log(1e-3f) / ((sec < 0.004f ? 0.004f : sec) * sr)); };
  const float attInc = 1.0f / ((p.attack < 0.0007f ? 0.0007f : p.attack) * sr);
  const float decMul = mul(p.decay), relMul = mul(p.release), cutMul = mul(0.008f);
  const float sus = unit(p.sustain);
  const float slideK = 1.0f - std::exp(-16.0f / ((p.slideTime < 0.005f ? 0.005f : p.slideTime) * sr));
  const float depth = unit(p.lfoDepth), lfoInc = p.lfoRate / sr;
  const bool vibrato = p.lfoTarget == LfoTarget::Pitch && depth > 0.0f;
  const float side = unit(p.vecY) * 2.0f;
  float bl[256], br[256];
  for (int done = 0; done < n;) {
    const int m = n - done < 256 ? n - done : 256;
    std::memset(bl, 0, sizeof(float) * size_t(m)); std::memset(br, 0, sizeof(float) * size_t(m));
    for (auto& v : v_) {
      if (v.stage == Off) continue;
      const double speed = v.snd->rate / sr_;
      const int ch = v.ch;
      double inc = 0.0;
      const float wide = ch == 2 ? side : 1.0f;
      for (int i = 0; i < m; ++i) {
        if (v.wait > 0) { --v.wait; continue; }
        if ((v.age & 15u) == 0 || i == 0) {        // pitch: where a slide is, and the vibrato, which comes in after the start
          if ((v.age & 15u) == 0) {
            v.semis += slideK * (v.target - v.semis);
            if (vibrato) {
              v.lfoPh += 16.0f * lfoInc; if (v.lfoPh >= 1.0f) v.lfoPh -= std::floor(v.lfoPh);
              if (v.age > uint64_t(0.18f * sr) && v.vib < 1.0f) v.vib = std::min(1.0f, v.vib + 16.0f / (0.45f * sr));
            }
          }
          const float bend = bend_ + (vibrato ? depth * v.vib * std::sin(2.0f * float(kPi) * v.lfoPh) : 0.0f);
          inc = speed * std::pow(2.0, double(v.semis + bend - v.root) / 12.0);
        }
        ++v.age;
        const uint32_t i0 = uint32_t(v.pos);
        const float f = float(v.pos - double(i0)) * float(Kernel::kPhases);
        const int ph = int(f);
        const float ff = f - float(ph);
        const float *c = kKernel.c[ph], *d = kKernel.d[ph];
        const int16_t* s = v.data + (int64_t(i0) - 3) * ch;
        float xl = 0.0f, xr;
        if (ch == 1) {
          for (int k = 0; k < Kernel::kTaps; ++k) xl += (c[k] + ff * d[k]) * float(s[k]);
          xr = xl;
        } else {
          xr = 0.0f;
          for (int k = 0; k < Kernel::kTaps; ++k) { const float w = c[k] + ff * d[k]; xl += w * float(s[2 * k]); xr += w * float(s[2 * k + 1]); }
          if (wide != 1.0f) { const float mid = 0.5f * (xl + xr), sd = 0.5f * (xl - xr) * wide; xl = mid + sd; xr = mid - sd; }
        }
        bl[i] += xl * v.gl * v.env; br[i] += xr * v.gr * v.env;
        if (v.stage == Attack) { v.env += attInc; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = Decay; } }
        else if (v.stage == Decay) v.env = sus + (v.env - sus) * decMul;
        else { v.env *= v.stage == Cut ? cutMul : relMul; }
        if (v.gate > 0 && --v.gate == 0 && (v.stage == Attack || v.stage == Decay)) v.stage = Release;
        v.pos += inc;
        if (v.loopEnd) { if (v.pos >= double(v.loopEnd)) v.pos -= double(v.loopEnd - v.loopStart); }
        else if (v.pos >= double(v.length - 1)) { v.stage = Off; break; }
        if (v.env < 1e-4f && v.stage != Attack) { v.stage = Off; break; }
      }
      if (v.stage == Off) { v.snd = nullptr; v.data = nullptr; }
    }
    // The track's own tone controls, after its notes: a low pass, a tilt around 700 Hz, and what an LFO does to them.
    const float touch = unit(p.vecX);
    const float soften = touch < 0.5f ? std::pow(2.0f, (touch - 0.5f) * 4.0f) : 1.0f;
    const bool sweep = p.lfoTarget == LfoTarget::Cutoff && depth > 0.0f, trem = p.lfoTarget == LfoTarget::Amp && depth > 0.0f;
    const bool filter = p.cutoff < 11900.0f || soften < 0.999f || sweep;
    const float tone = (unit(p.feelWarmth) - 0.5f) * 14.0f;       // dB: + more body, - more bite
    const bool tilt = std::fabs(tone) > 0.05f;
    const float gLow = std::pow(10.0f, tone / 20.0f), gHigh = 1.0f / gLow;
    const float tk = 1.0f - std::exp(-2.0f * float(kPi) * 700.0f / sr);
    const float scale = p.level * 1.8f / 32768.0f;                // about as loud as the computed keys and pads
    for (int i = 0; i < m; ++i) {
      if ((i & 15) == 0) {
        lfoPh_ += 16.0f * lfoInc; if (lfoPh_ >= 1.0f) lfoPh_ -= std::floor(lfoPh_);
        const float lfo = sweep || trem ? std::sin(2.0f * float(kPi) * lfoPh_) : 0.0f;
        if (filter) {
          float want = std::min(p.cutoff, 16000.0f) * soften;
          if (sweep) want *= std::pow(2.0f, lfo * depth * 1.5f);
          want = std::max(40.0f, std::min(16000.0f, want));
          cut_ = cut_ < 0.0f ? want : cut_ + 0.35f * (want - cut_);
          flt_[0].set(sr_, cut_, p.res < 0.5f ? 0.5f : p.res); flt_[1].set(sr_, cut_, p.res < 0.5f ? 0.5f : p.res);
        }
        const float ampT = trem ? 1.0f - 0.5f * depth * (1.0f - lfo) : 1.0f;
        amp_ += 0.35f * (ampT - amp_);
      }
      float xl = bl[i] * scale * amp_, xr = br[i] * scale * amp_;
      if (filter) { xl = flt_[0].low(xl); xr = flt_[1].low(xr); }
      if (tilt) {
        tilt_[0] += tk * (xl - tilt_[0]); tilt_[1] += tk * (xr - tilt_[1]);
        xl = tilt_[0] * gLow + (xl - tilt_[0]) * gHigh; xr = tilt_[1] * gLow + (xr - tilt_[1]) * gHigh;
      }
      l[done + i] += xl; r[done + i] += xr;
    }
    done += m;
  }
  return true;
}

}  // namespace ld
