// Part of Editor.cpp (inside its unnamed namespace), Loop Live only: the instruments on the table.
// Left: the bass synth outside (a TD-3) - who plays it, on which MIDI channel, how loud it comes in.
// Middle: the synth played by hand (a MiniFreak). Right: its looper, which records in whole bars.
class RigStrip : public juce::Component {
 public:
  std::function<void(const juce::String&)> say;

  explicit RigStrip(LoopMasterProcessor& proc) : p(proc) {
    mode.onClick = [this] {
      const int m = (p.rig.bassMode.load() + 1) % 3;
      p.rig.bassMode = m;
      static const char* const what[3] = {
        "TD-3 off: track 1 plays its own synth again, nothing is taken from the input.",
        "Loop Live plays the TD-3: the notes of track 1 (with accents and slides) go out as MIDI, its sound comes back through the input and the track's pedals.",
        "The TD-3 plays its own patterns: Loop Live only sends clock, start and stop. Set the TD-3's clock source to MIDI (or USB). Its sound still runs through track 1's pedals."};
      if (say) say(what[m]);
    };
    chan.onClick = [this] { p.rig.channel = p.rig.channel.load() % 16 + 1; };
    clock.onClick = [this] { p.rig.clock = !p.rig.clock.load(); };
    swap.onClick = [this] { p.rig.swapped = !p.rig.swapped.load(); };
    freak.onClick = [this] { p.rig.freakOn = !p.rig.freakOn.load(); };
    bars.onClick = [this] { const int b = p.rig.loopBars.load(); p.rig.loopBars = b >= 8 ? 1 : b * 2; };
    rec.onClick = [this] {
      const int st = p.rig.loopState.load();
      p.rig.loopAsk = 1;
      if (say) say(st == 0 ? "The looper waits for the next bar, then records " + juce::String(p.rig.loopBars.load()) + " bars of the MiniFreak and plays them round. (PLAY must be running.)"
                   : (st == 3 ? juce::String("Adding: what you play now is laid on top of the loop. Click again to stop adding.") : juce::String("Looper.")));
    };
    clear.onClick = [this] { p.rig.loopAsk = 2; if (say) say("The loop is empty."); };
    for (auto* b : {&mode, &chan, &clock, &swap, &freak, &bars, &rec, &clear}) addAndMakeVisible(*b);
    help(mode, "Who plays the TD-3. LOOP LIVE PLAYS IT: track 1's notes go out as MIDI. OWN PATTERNS: only clock, start and stop go out. OFF: track 1 is an ordinary synth.");
    help(chan, "The MIDI channel the TD-3 listens on. A click steps to the next.");
    help(clock, "Sends MIDI clock, start and stop, so the TD-3 (and anything else on the cable) runs in time. The MIDI output itself is chosen under Options > Audio/MIDI Settings.");
    help(swap, "Which socket is which. Normally the TD-3 is in input 1 and the MiniFreak in input 2; lit, it is the other way round.");
    help(freak, "Track 4 takes the MiniFreak from the input, through the track's pedals. Off: track 4 is an ordinary synth.");
    help(bars, "How long the looper records: 1, 2, 4 or 8 bars.");
    help(rec, "REC: waits for the next bar, records the MiniFreak for the set number of bars, then plays it round. While it plays: ADD lays more on top.");
    help(clear, "Empties the loop.");
    bar(gainA, p.rig.gainA, "How loud the TD-3 comes in. Its light should turn yellow on loud notes, never red.");
    bar(gainB, p.rig.gainB, "How loud the MiniFreak comes in.");
    level.setSliderStyle(juce::Slider::LinearBar);
    level.setRange(0.0, 1.5, 0.0);
    level.setTextBoxIsEditable(false);
    level.textFromValueFunction = [](double v) { return "Loop  " + juce::String(juce::roundToInt(v * 100.0)) + "%"; };
    level.setValue(1.0, juce::dontSendNotification);
    level.updateText();
    level.onValueChange = [this] { p.rig.loopLevel = float(level.getValue()); };
    addAndMakeVisible(level);
    help(level, "How loud the loop plays next to what you play live.");
  }

  void tick() {
    static const char* const modes[3] = {"TD-3 OFF", "LOOP LIVE PLAYS IT", "OWN PATTERNS"};
    const int m = p.rig.bassMode.load(), st = p.rig.loopState.load();
    mode.setButtonText(modes[juce::jlimit(0, 2, m)]);
    mode.setToggleState(m != 0, juce::dontSendNotification);
    chan.setButtonText("CH " + juce::String(p.rig.channel.load()));
    clock.setToggleState(p.rig.clock.load(), juce::dontSendNotification);
    swap.setToggleState(p.rig.swapped.load(), juce::dontSendNotification);
    freak.setToggleState(p.rig.freakOn.load(), juce::dontSendNotification);
    bars.setButtonText(juce::String(p.rig.loopBars.load()) + (p.rig.loopBars.load() == 1 ? " BAR" : " BARS"));
    static const char* const recText[5] = {"REC", "WAITING...", "RECORDING", "ADD", "ADDING"};
    rec.setButtonText(recText[juce::jlimit(0, 4, st)]);
    rec.setToggleState(st == 1 || st == 2 || st == 4, juce::dontSendNotification);
    state = st;
    pos = p.rig.loopPos.load();
    pa = juce::jmax(p.rig.peakA.load(), pa * 0.85f); pb = juce::jmax(p.rig.peakB.load(), pb * 0.85f);
    repaint();
  }

  void resized() override {
    auto r = getLocalBounds().reduced(8, 4);
    auto left = r.removeFromLeft(r.getWidth() * 38 / 100); r.removeFromLeft(12);
    auto mid = r.removeFromLeft(r.getWidth() * 40 / 100); r.removeFromLeft(12);
    const int h = (left.getHeight() - 2) / 2;
    area[0] = left; area[1] = mid; area[2] = r;
    auto l1 = left.removeFromTop(h); left.removeFromTop(2);
    l1.removeFromLeft(48);                                      // "TD-3", painted
    chan.setBounds(l1.removeFromRight(52)); l1.removeFromRight(3);
    mode.setBounds(l1);
    left.removeFromLeft(48);
    meterA = left.removeFromRight(70).reduced(0, 6); left.removeFromRight(4);
    clock.setBounds(left.removeFromRight(78)); left.removeFromRight(3);
    gainA.setBounds(left);
    auto m1 = mid.removeFromTop(h); mid.removeFromTop(2);
    m1.removeFromLeft(86);                                      // "MINIFREAK", painted
    swap.setBounds(m1.removeFromRight(96)); m1.removeFromRight(3);
    freak.setBounds(m1);
    mid.removeFromLeft(86);
    meterB = mid.removeFromRight(70).reduced(0, 6); mid.removeFromRight(4);
    gainB.setBounds(mid);
    auto r1 = r.removeFromTop(h); r.removeFromTop(2);
    r1.removeFromLeft(64);                                      // "LOOPER", painted
    clear.setBounds(r1.removeFromRight(60)); r1.removeFromRight(3);
    bars.setBounds(r1.removeFromRight(66)); r1.removeFromRight(3);
    rec.setBounds(r1);
    r.removeFromLeft(64);
    wheel = r.removeFromRight(120).reduced(0, 5); r.removeFromRight(4);
    level.setBounds(r);
  }

  void paint(juce::Graphics& g) override {
    g.setColour(col::faceplate);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(col::line);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 6.0f, 1.0f);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    static const char* const names[3] = {"TD-3", "MINIFREAK", "LOOPER"};
    static const juce::uint32 tint[3] = {0xffc8c8c8, 0xffe8792b, 0xff5cc8ff};
    for (int i = 0; i < 3; ++i) { g.setColour(juce::Colour(tint[i])); g.drawText(names[i], area[i].withHeight(area[i].getHeight() / 2), juce::Justification::centredLeft, false); }
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.setColour(col::muted);
    g.drawText("track 1", area[0].withTrimmedTop(area[0].getHeight() / 2), juce::Justification::centredLeft, false);
    g.drawText("track 4", area[1].withTrimmedTop(area[1].getHeight() / 2), juce::Justification::centredLeft, false);
    for (int i = 0; i < 2; ++i) {                               // the input lights
      const auto b = (i ? meterB : meterA).toFloat();
      g.setColour(col::recess);
      g.fillRoundedRectangle(b, 3.0f);
      const float db = juce::Decibels::gainToDecibels(i ? pb : pa, -60.0f), f = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
      g.setColour(db > -1.0f ? col::red : (db > -12.0f ? col::yellow : col::green));
      g.fillRoundedRectangle(b.withWidth(b.getWidth() * f), 3.0f);
    }
    const auto w = wheel.toFloat();                             // where the loop stands
    g.setColour(col::recess);
    g.fillRoundedRectangle(w, 3.0f);
    if (state >= 3) {
      g.setColour(juce::Colour(state == 4 ? 0xffff5a4d : 0xff5cc8ff).withAlpha(0.35f));
      g.fillRoundedRectangle(w, 3.0f);
      g.setColour(juce::Colours::white);
      g.fillRect(w.getX() + pos * (w.getWidth() - 3.0f), w.getY(), 3.0f, w.getHeight());
    } else if (state == 2) { g.setColour(juce::Colour(0xffff5a4d)); g.fillRoundedRectangle(w, 3.0f); }
    g.setColour(col::muted);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText(state == 0 ? "EMPTY" : (state == 1 ? "NEXT BAR" : (state == 2 ? "REC" : "")), wheel, juce::Justification::centred, false);
  }

 private:
  void bar(juce::Slider& sl, std::atomic<float>& value, const char* about) {
    sl.setSliderStyle(juce::Slider::LinearBar);
    sl.setRange(-24.0, 24.0, 0.0);
    sl.setTextBoxIsEditable(false);
    sl.textFromValueFunction = [](double v) { return "In  " + juce::String(v > 0.05 ? "+" : "") + juce::String(juce::roundToInt(v)) + " dB"; };
    sl.setDoubleClickReturnValue(true, 0.0);
    sl.setValue(double(value.load()), juce::dontSendNotification);
    sl.updateText();
    sl.onValueChange = [&sl, &value] { value = float(sl.getValue()); };
    addAndMakeVisible(sl);
    help(sl, about);
  }

  LoopMasterProcessor& p;
  juce::TextButton mode, chan, clock{"CLOCK OUT"}, swap{"INPUTS SWAPPED"}, freak{"FROM THE INPUT"}, bars, rec{"REC"}, clear{"CLEAR"};
  juce::Slider gainA, gainB, level;
  juce::Rectangle<int> area[3], meterA, meterB, wheel;
  float pa = 0.0f, pb = 0.0f, pos = 0.0f;
  int state = 0;
};
