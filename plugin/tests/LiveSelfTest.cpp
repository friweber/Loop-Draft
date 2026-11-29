// Loop Live driven like a host drives it: two instruments on the inputs, MIDI out for the bass synth, the looper.
#include "Processor.h"

int main() {
  juce::ScopedJuceInitialiser_GUI init;
  int fails = 0;
  const auto check = [&](bool ok, const juce::String& what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (!ok) ++fails; };
  const double sr = 48000.0;
  const int block = 256;
  LoopMasterProcessor q;
  q.setRateAndBufferSizeDetails(sr, block);
  q.prepareToPlay(sr, block);
  check(q.getName() == "Loop Live" && q.producesMidi() && q.getBusCount(true) == 1, "Loop Live has an input for the instruments and sends MIDI");
  float bpm = 120.0f;
  { const juce::ScopedLock sl(q.lock()); bpm = q.session().project().bpm; }
  double phase = 0.0;
  int clocks = 0, starts = 0, stops = 0, ons = 0, offs = 0, accents = 0, firstClock = -1, firstStart = -1, at = 0;
  bool finite = true;
  const auto run = [&](int blocks, float ampA, float ampB, double& rms) {
    juce::AudioBuffer<float> buf(2, block);
    double sum = 0.0;
    for (int b = 0; b < blocks; ++b) {
      for (int i = 0; i < block; ++i) { phase += 6.283185307179586 * 220.0 / sr; buf.setSample(0, i, ampA * float(std::sin(phase))); buf.setSample(1, i, ampB * float(std::sin(phase * 1.5))); }
      juce::MidiBuffer midi;
      q.processBlock(buf, midi);
      for (const auto meta : midi) {
        const auto m = meta.getMessage();
        if (m.isMidiClock()) { ++clocks; if (firstClock < 0) firstClock = at + meta.samplePosition; }
        else if (m.isMidiStart()) { ++starts; if (firstStart < 0) firstStart = at + meta.samplePosition; }
        else if (m.isMidiStop()) ++stops;
        else if (m.isNoteOn()) { ++ons; accents += m.getVelocity() > 100; finite = finite && m.getChannel() == 3; }
        else if (m.isNoteOff()) ++offs;
      }
      for (int i = 0; i < block; ++i) { const float v = buf.getSample(0, i); finite = finite && std::isfinite(v); sum += double(v) * double(v); }
      at += block;
    }
    rms = std::sqrt(sum / double(blocks * block));
  };
  q.rig.channel = 3;
  double quiet = 0.0, loud = 0.0, rms = 0.0;
  run(40, 0.0f, 0.0f, quiet);
  check(clocks == 0 && ons == 0, "nothing goes out while the song stands still");
  q.livePlayStop();
  const int blocks = 1500;                                       // eight seconds
  run(blocks, 0.0f, 0.0f, quiet);
  const double beats = double(blocks * block) / sr * double(bpm) / 60.0;
  std::printf("      %.1f BPM, %.1f beats: %d clocks, %d start, %d notes on, %d off, %d accents\n", double(bpm), beats, clocks, starts, ons, offs, accents);
  check(starts == 1 && firstStart >= 0 && firstClock >= firstStart, "start goes out once, before the first clock tick");
  check(std::abs(double(clocks) - beats * 24.0) < 8.0, "24 clock ticks to the beat");
  check(ons > 4 && std::abs(ons - offs) <= 2, "the notes of track 1 go out as MIDI on the chosen channel, each with its end");
  run(400, 0.3f, 0.3f, loud);
  check(finite && loud > quiet * 1.2 + 0.01, "what the two instruments play comes through their tracks");
  q.rig.loopBars = 1; q.rig.loopAsk = 1;
  run(int(4.0 * 60.0 / double(bpm) * sr / block) * 2 + 20, 0.3f, 0.3f, rms);       // two bars and a bit
  check(q.rig.loopState.load() == 3, "the looper records one bar from the next bar line and then plays it");
  q.rig.loopAsk = 2; run(4, 0.0f, 0.0f, rms);
  check(q.rig.loopState.load() == 0, "CLEAR empties the loop");
  q.rig.bassMode = 2;
  const int before = ons; clocks = 0;
  run(400, 0.2f, 0.0f, rms);
  check(ons == before && clocks > 20, "with the TD-3 on its own patterns only the clock goes out");
  q.rig.bassMode = 1;
  run(100, 0.0f, 0.0f, rms);
  q.livePlayStop();
  run(20, 0.0f, 0.0f, rms);
  check(stops == 1 && ons == offs, "stop goes out, and no note is left hanging");
  {
    juce::MemoryBlock mb; q.getStateInformation(mb);
    LoopMasterProcessor r2; r2.setStateInformation(mb.getData(), int(mb.getSize()));
    check(r2.rig.channel.load() == 3 && r2.rig.bassMode.load() == 1 && r2.rig.loopBars.load() == 1, "the rig is kept with the project");
  }
  std::printf("\n%s\n", fails ? "Loop Live self-test FAILED" : "Loop Live self-test passed");
  return fails ? 1 : 0;
}
