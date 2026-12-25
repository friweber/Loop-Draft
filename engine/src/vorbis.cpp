// The Ogg Vorbis decoder (stb_vorbis, public domain), wrapped so that nothing of it leaks out of this file.
#include <cstdint>
#include <cstdlib>
#include <vector>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"

namespace ld {

// Decodes a whole stream that lies in memory. out: interleaved samples.
bool decodeVorbis(const uint8_t* data, size_t size, std::vector<int16_t>& out, int& channels, int& rate) {
  if (!data || size < 64 || size > (1u << 28)) return false;
  int err = 0;
  stb_vorbis* v = stb_vorbis_open_memory(data, int(size), &err, nullptr);
  if (!v) return false;
  const stb_vorbis_info info = stb_vorbis_get_info(v);
  channels = info.channels; rate = int(info.sample_rate);
  const unsigned int frames = stb_vorbis_stream_length_in_samples(v);
  bool ok = channels >= 1 && channels <= 2 && rate >= 8000 && rate <= 192000 && frames > 0 && frames < (1u << 27);
  if (ok) {
    out.assign(size_t(frames) * size_t(channels), 0);
    size_t at = 0;
    while (at < out.size()) {
      const int left = int(out.size() - at > (1u << 20) ? (1u << 20) : out.size() - at);
      const int n = stb_vorbis_get_samples_short_interleaved(v, channels, out.data() + at, left);
      if (n <= 0) break;
      at += size_t(n) * size_t(channels);
    }
    ok = at + size_t(channels) * 4096 >= out.size();      // a cut-off file: far fewer samples than it promises
  }
  stb_vorbis_close(v);
  return ok;
}

}  // namespace ld
