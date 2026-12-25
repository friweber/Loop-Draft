// Reads Standard MIDI Files (format 0 and 1) into patterns. See content.h.
#include "loopdraft/content.h"
#include "loopdraft/engine.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace ld {
namespace {

struct MidiNote { double tick; double len; int channel; int note; int vel; };   // channel 1 .. 16

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]); }
uint32_t be16(const uint8_t* p) { return (uint32_t(p[0]) << 8) | uint32_t(p[1]); }

// Every note of the file with where it starts and how long it is, in ticks. tpq: ticks per quarter note.
bool readNotes(const uint8_t* d, size_t size, int& tpq, std::vector<MidiNote>& notes) {
  if (!d || size < 14 || std::memcmp(d, "MThd", 4) != 0) return false;
  const uint32_t headLen = be32(d + 4);
  const uint32_t tracks = be16(d + 10), division = be16(d + 12);
  if (headLen < 6 || (division & 0x8000u) != 0 || division == 0) return false;      // SMPTE time: no bars to go by
  tpq = int(division);
  size_t pos = 8 + size_t(headLen);
  for (uint32_t t = 0; t < tracks && pos + 8 <= size; ++t) {
    if (std::memcmp(d + pos, "MTrk", 4) != 0) {              // some other chunk: skip it
      pos += 8 + size_t(be32(d + pos + 4));
      --t;
      if (pos + 8 > size) break;
      continue;
    }
    const size_t len = be32(d + pos + 4);
    size_t q = pos + 8;
    const size_t end = q + len <= size ? q + len : size;
    pos = end;
    double tick = 0.0;
    uint8_t running = 0;
    int open[16][128];                                        // the index in notes of the note that is sounding, or -1
    std::memset(open, 0xff, sizeof(open));
    const auto varLen = [&](uint32_t& v) {
      v = 0;
      for (int i = 0; i < 4 && q < end; ++i) { const uint8_t b = d[q++]; v = (v << 7) | (b & 0x7fu); if (!(b & 0x80u)) return true; }
      return false;
    };
    while (q < end) {
      uint32_t delta = 0;
      if (!varLen(delta)) break;
      tick += double(delta);
      if (q >= end) break;
      uint8_t status = d[q];
      if (status & 0x80u) ++q; else status = running;         // running status: the last one again
      if (status == 0xff) {                                   // meta: type, length, data
        if (q >= end) break;
        ++q;
        uint32_t n = 0;
        if (!varLen(n)) break;
        q += n;
      } else if (status == 0xf0 || status == 0xf7) {
        uint32_t n = 0;
        if (!varLen(n)) break;
        q += n;
      } else if (status >= 0x80) {
        running = status;
        const int kind = status & 0xf0, ch = status & 0x0f;
        const int need = (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
        if (q + size_t(need) > end) break;
        const int a = d[q] & 0x7f, b = need == 2 ? (d[q + 1] & 0x7f) : 0;
        q += size_t(need);
        if (kind == 0x90 && b > 0) {
          if (open[ch][a] >= 0) notes[size_t(open[ch][a])].len = tick - notes[size_t(open[ch][a])].tick;   // struck again
          open[ch][a] = int(notes.size());
          notes.push_back(MidiNote{tick, -1.0, ch + 1, a, b});
        } else if (kind == 0x80 || (kind == 0x90 && b == 0)) {
          if (open[ch][a] >= 0) { notes[size_t(open[ch][a])].len = tick - notes[size_t(open[ch][a])].tick; open[ch][a] = -1; }
        }
      } else break;                                           // data without a status: the file is broken
    }
  }
  return true;
}

}  // namespace

bool midiToScene(const uint8_t* data, size_t size, const Project& p, int part, Scene& out) {
  int tpq = 0;
  std::vector<MidiNote> notes;
  if (part < 0 || part > kNumSynths || !readNotes(data, size, tpq, notes) || tpq <= 0) return false;
  const double perStep = double(tpq) / 4.0;
  out = Scene();
  bool tenOnly = false, ownChannel = false;
  for (const MidiNote& n : notes) {
    if (part == 0 && n.channel == 10) tenOnly = true;
    if (part > 0 && n.channel == part) ownChannel = true;
  }
  int last = -1;
  for (const MidiNote& n : notes) {
    const int step = int(std::floor(n.tick / perStep + 0.5));
    if (step < 0 || step >= kMaxSteps) continue;
    const bool strong = n.vel >= 100;
    if (part == 0) {
      if (tenOnly && n.channel != 10) continue;
      int pad = -1;
      for (int i = 0; i < kNumPads && pad < 0; ++i) if (int(p.pads[i].gmNote) == n.note) pad = i;
      for (int i = 0; i < kNumPads && pad < 0; ++i) if (drumMidiNote(p, i) == n.note) pad = i;      // a pad with that real drum
      if (pad < 0) {
        switch (n.note) {
          case 35: case 36: pad = 0; break;
          case 38: case 40: pad = 1; break;
          case 39: pad = 2; break;
          case 42: case 44: pad = 3; break;
          case 46: case 49: case 51: case 52: case 55: case 57: case 59: pad = 4; break;
          case 37: pad = 5; break;
          case 41: case 43: case 45: case 47: case 48: case 50: pad = 6; break;
          default: pad = 7; break;
        }
      }
      if (out.drums.steps[pad][step] < 2) out.drums.steps[pad][step] = strong ? 2 : 1;
    } else {
      if (n.channel == 10 || (ownChannel && n.channel != part)) continue;
      SynthPattern& pat = out.synth[part - 1];
      if (pat.count >= kMaxNotes) continue;
      int deg = midiToDegree(p, part - 1, n.note);
      if (deg < -21) deg = -21;
      if (deg > 35) deg = 35;
      bool twice = false;
      for (int i = 0; i < pat.count && !twice; ++i) twice = pat.notes[i].step == step && pat.notes[i].degree == deg;
      if (twice) continue;
      Note nt;
      nt.step = uint16_t(step); nt.degree = int8_t(deg); nt.vel = strong ? 2 : 1;
      const double len = n.len > 0.0 ? n.len : perStep;
      int steps = int(std::floor(len / perStep + 0.5));
      if (steps < 1) steps = 1;
      if (steps > 255) steps = 255;
      nt.len = uint8_t(steps);
      pat.notes[pat.count++] = nt;
    }
    if (step > last) last = step;
  }
  if (last < 0) return false;
  int bars = last / 16 + 1;
  if (bars > kMaxBars) bars = kMaxBars;
  out.bars = bars;
  return true;
}

}  // namespace ld
