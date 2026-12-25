// Checks preset and groove files, and renders them to WAV so they can be listened to without the app.
//   ld_content check <file.json>...          exit code 1 if any file has an error
//   ld_content render <file.json> <out.wav>  what the file sounds like on top of the start project
//   ld_content midi <file.json> <out.mid>    a groove as a MIDI file
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#include "loopdraft/content.h"
#include "loopdraft/engine.h"
#include "loopdraft/session.h"
#include "loopdraft/studio.h"

static bool readFile(const char* path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

int main(int argc, char** argv) {
  const std::string cmd = argc > 1 ? argv[1] : "";
  const char* packs = std::getenv("LD_STUDIO_DIR");   // the real instruments and drums: from the source tree, or from there
  ld::setStudioFolder(packs ? packs : LD_STUDIO);
  if (cmd == "check" && argc > 2) {
    int bad = 0;
    for (int i = 2; i < argc; ++i) {
      std::string text, err;
      ld::ContentInfo info;
      if (!readFile(argv[i], text)) { std::printf("ERROR %s: cannot open\n", argv[i]); ++bad; continue; }
      if (!ld::checkContent(text, err, &info)) { std::printf("ERROR %s: %s\n", argv[i], err.c_str()); ++bad; continue; }
      if (info.kind == "groove") {
        // Its parts one by one, the way the apps' groove pickers take them: with the sound that is on the track, and
        // with their own. A part may be empty; what is there has to arrive, and its sound must not move the others.
        for (int part = 0; part <= ld::kNumSynths && err.empty(); ++part) {
          for (int own = 0; own < 2 && err.empty(); ++own) {
            ld::Session s(48000.0);
            const ld::SynthParams other = s.project().synths[part == 1 ? 1 : 0];
            std::string why;
            const int bars = s.putContentPart(text, 2, part, part, why, own == 1);
            const bool empty = why.find("has no") != std::string::npos;
            if (bars <= 0 && !empty) err = "part " + std::to_string(part) + ": " + why;
            else if (bars > 0 && s.project().scenes[2].bars < bars) err = "part " + std::to_string(part) + " is longer than the groove it was put into";
            else if (std::memcmp(&other, &s.project().synths[part == 1 ? 1 : 0], sizeof(other)) != 0) err = "part " + std::to_string(part) + " changed the sound of another track";
          }
        }
        if (!err.empty()) { std::printf("ERROR %s: %s\n", argv[i], err.c_str()); ++bad; continue; }
      }
      std::printf("ok    %s: %s \"%s\"%s%s\n", argv[i], info.kind.c_str(), info.name.c_str(), info.style.empty() ? "" : ", ", info.style.c_str());
      for (const auto& w : info.warnings) std::printf("      warning: %s\n", w.c_str());
    }
    return bad ? 1 : 0;
  }
  if ((cmd == "render" && (argc == 4 || argc == 5)) || (cmd == "midi" && argc == 4)) {
    std::string text, err;
    ld::ContentInfo info;
    if (!readFile(argv[2], text)) { std::printf("ERROR %s: cannot open\n", argv[2]); return 1; }
    auto p = std::make_unique<ld::Project>(ld::makeStartProject());
    ld::ContentTarget tg;                            // scene A; an instrument goes on the bass track
    if (!ld::applyContent(text, *p, tg, err, &info)) { std::printf("ERROR %s: %s\n", argv[2], err.c_str()); return 1; }
    for (const auto& w : info.warnings) std::printf("warning: %s\n", w.c_str());
    if (cmd == "midi") {
      const std::vector<uint8_t> mid = ld::buildMidi(*p, false, 0);
      FILE* f = std::fopen(argv[3], "wb");
      if (!f) { std::printf("ERROR cannot write %s\n", argv[3]); return 1; }
      std::fwrite(mid.data(), 1, mid.size(), f);
      std::fclose(f);
      std::printf("wrote %s\n", argv[3]);
      return 0;
    }
    ld::RenderOptions o;
    o.songMode = false; o.scene = 0; o.tailSeconds = 1.5;
    if (info.kind == "instrument") o.soloTrack = 1;  // hear the instrument alone, playing the start project's bass line
    if (info.kind == "drumkit") o.soloTrack = 0;
    if (argc == 5) {                                 // one track of a groove alone: to balance its parts
      const std::string names[5] = {"drums", "bass", "lead", "syn3", "syn4"};
      int solo = -1;
      for (int i = 0; i < 5; ++i) if (names[i] == argv[4]) solo = i;
      if (solo < 0) { std::printf("ERROR the track is one of: drums, bass, lead, syn3, syn4\n"); return 2; }
      o.soloTrack = solo;
    }
    const ld::RenderResult rr = ld::renderOffline(*p, o);
    float pk = 0;
    for (size_t i = 0; i < rr.l.size(); ++i) pk = std::fmax(pk, std::fmax(std::fabs(rr.l[i]), std::fabs(rr.r[i])));
    if (!ld::writeWav16(argv[3], rr.l.data(), rr.r.data(), rr.l.size(), rr.sampleRate)) { std::printf("ERROR cannot write %s\n", argv[3]); return 1; }
    std::printf("wrote %s: %s \"%s\", %.1f s, peak %.2f\n", argv[3], info.kind.c_str(), info.name.c_str(), double(rr.l.size()) / rr.sampleRate, double(pk));
    return 0;
  }
  std::printf("usage:\n  ld_content check <file.json>...\n  ld_content render <file.json> <out.wav> [drums|bass|lead|syn3|syn4]\n  ld_content midi <file.json> <out.mid>\n");
  return 2;
}
