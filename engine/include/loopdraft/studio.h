// Loop Draft engine - the Studio sounds: real instruments and drums, played from recordings.
//
// A sound pack (content/studio/*.lds, see docs/STUDIO_FORMAT.md) holds the recordings of one instrument or one drum
// hit as Ogg Vorbis, with a table that says which recording plays which keys, how it is tuned, how loud it is, and
// where a held note goes round. Packs are decoded into memory before they are played; nothing is read or decoded on
// the audio thread.
//
// If a pack is not there (an app that ships without them), the track plays a built-in synth sound instead.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "loopdraft/dsp.h"
#include "loopdraft/types.h"
#include "loopdraft/voices.h"

namespace ld {

struct StudioZone {
  uint8_t lo = 0, hi = 127;     // the keys this recording plays
  uint8_t layer = 0;            // 0 played softly, 1 played hard
  uint8_t take = 0;             // several recordings of the same note take turns
  uint8_t stream = 0;
  float root = 60.0f;           // the pitch of the recording (midi, measured)
  float gain = 1.0f;
  uint32_t start = 0, length = 0;                  // samples in the stream
  uint32_t loopStart = 0, loopEnd = 0;             // from `start`; loopEnd 0: the note dies away by itself
};

// One instrument or drum hit, decoded. Never changed once it is built, so the audio thread and an export can share it.
struct StudioSound {
  int id = 0;
  bool drum = false;
  int channels = 1;
  double rate = 44100.0;
  bool layers = false;                             // has soft and hard recordings
  std::vector<StudioZone> zones;
  std::vector<std::vector<int16_t>> pcm;           // one per stream, interleaved
  size_t bytes() const { size_t n = 0; for (const auto& p : pcm) n += p.size() * sizeof(int16_t); return n; }
};

struct StudioInfo {
  int id;                       // stored in projects; never reused
  const char* name;
  const char* group;            // instruments: keys guitar bass strings brass winds mallets; hits: kick snare hats cymbals toms hands
  const char* file;             // "grand-piano.lds"
  float release;                // seconds: how fast a note stops when it is let go
  int8_t octave;                // where the instrument is at home, relative to the track's octave
  uint8_t holds;                // 1: a note sounds for as long as it is held; 0: it dies away by itself
  uint8_t gm;                   // drum hits: the General MIDI drum note, for the MIDI export
  const char* lane;             // drum hits: the name for a drum lane, at most three letters
  const char* pad;              // drum hits: the name for a pad
};
struct StudioList {
  const StudioInfo* first;
  int count;
  const StudioInfo* begin() const { return first; }
  const StudioInfo* end() const { return first + count; }
};
StudioList studioInstruments();
StudioList studioHits();
const StudioInfo* studioInfo(int id, bool drum);                       // null: no such id
// Makes `sp` play an instrument the way it is: its own octave, attack and release, nothing filtered. Keeps `chord`.
void setStudioInstrument(SynthParams& sp, int id);
// The computed synth that stands in for an instrument when there are no packs, set up to be as near as it can.
SynthParams studioFallback(const SynthParams& p);
const StudioInfo* studioByName(const std::string& name, bool drum);    // null: no such name

// Where the packs come from: file name -> its bytes. Set it once at start, before anything asks for a sound.
using StudioReader = std::function<bool(const std::string& file, std::vector<uint8_t>& bytes)>;
void setStudioReader(StudioReader reader);
void setStudioFolder(const std::string& folder);                       // packs as files in a folder

// Decodes a pack. Null (and why) if it is damaged.
std::shared_ptr<const StudioSound> decodeStudio(const std::vector<uint8_t>& bytes, std::string* error = nullptr);

// Loaded sounds are kept (the ones used last) and shared by everything in the program. What the audio thread plays
// is kept in any case.
//   Load     now: waits until it is there. Null: there is no such pack
//   Peek     only if it is there already
//   Request  starts loading it in the background
//   Failed   it was asked for, and there is no such pack
std::shared_ptr<const StudioSound> studioLoad(int id);
std::shared_ptr<const StudioSound> studioPeek(int id);
void studioRequest(int id);
bool studioFailed(int id);
// The same for a drum hit, as a sample for the pads: all its takes, at the engine's sample rate.
std::shared_ptr<const Sample> studioPadLoad(int id, double sampleRate);
std::shared_ptr<const Sample> studioPadPeek(int id, double sampleRate);
void studioPadRequest(int id, double sampleRate);
bool studioPadFailed(int id, double sampleRate);
void studioForget();                                                   // drops what nobody uses (tests, low memory)
// Ends the thread that loads in the background; the next request starts it again. A plugin calls this when its last
// instance goes: Windows cannot unload a library that still has a thread of its own running.
void studioRest();

std::unique_ptr<Sample> makeStudioPad(const StudioSound& s, double sampleRate);

// Plays one instrument on a synth track.
class StudioPlayer {
 public:
  void init(double sr);
  // The sound to play from now on (null: none). Notes that still sound keep the old one, so it must live until
  // busyWith(old) says no; what has not ended by then is faded out quickly.
  void setSound(const StudioSound* s);
  const StudioSound* sound() const { return snd_; }
  bool busyWith(const StudioSound* s) const;
  void drop(const StudioSound* s);                 // stops everything that plays `s`, at once
  void noteOn(int midi, int vel, int64_t gateFrames, int voicesInChord, int tag, bool slide, const SynthParams& p);
  void noteOff(int tag);
  void allNotesOff();
  void setBend(float semitones) { bend_ = semitones; }                 // the pitch wheel: moves everything that sounds
  bool process(float* l, float* r, int n, const SynthParams& p);       // adds into l and r; false: nothing sounds
 private:
  enum Stage : uint8_t { Off, Attack, Decay, Release, Cut };
  struct Voice {
    Stage stage = Off;
    const StudioSound* snd = nullptr;
    const int16_t* data = nullptr;                 // first sample of the zone
    uint32_t length = 0, loopStart = 0, loopEnd = 0;
    int ch = 1, tag = 0;
    double pos = 0.0;
    float semis = 0, target = 0, root = 60;        // sounding pitch, where a slide is heading, pitch of the recording
    float gl = 0, gr = 0, env = 0, width = 1.0f, lfoPh = 0, vib = 0;
    int64_t gate = 0;
    uint64_t age = 0, born = 0;
    int wait = 0;                                  // the second guitar of a pair comes in a moment later
  };
  Voice* pick();
  void start(const StudioZone& z, int midi, float gain, float pan, float cents, int wait, int64_t gate, int tag);
  static constexpr int kVoices = 24;               // up to 20 sound, the rest let a voice that had to go fade out
  Voice v_[kVoices];
  const StudioSound* snd_ = nullptr;
  double sr_ = 48000.0;
  uint64_t clock_ = 0;
  uint32_t turn_[2] = {}, rng_ = 0x2F6E2B1u;
  Svf flt_[2];
  float tilt_[2] = {}, cut_ = -1.0f, amp_ = 1.0f, lfoPh_ = 0.0f, bend_ = 0.0f;
};

}  // namespace ld
