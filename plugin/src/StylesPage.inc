// Part of Editor.cpp (inside its unnamed namespace): BROWSE > STYLES. One example of every style, all of them on one
// page. Each tile can be heard first; SOUND sets the project up like it, + TUNE also writes its example.
class StylesPage : public juce::Component {
 public:
  enum { Listen, Sound, Tune };
  std::function<void(int style, int what)> onPick;
  int playing = -1;                                            // the style that is being listened to
  juce::String note;                                           // what the last click did

  explicit StylesPage(const std::vector<StyleEntry>& all) : styles(all) {}

  static bool fits(const StyleEntry& e, int filter) { return filter == 0 || e.band == (filter == 1); }
  int count(int filter) const { int n = 0; for (const auto& e : styles) n += fits(e, filter) ? 1 : 0; return n; }
  int filter() const { return filter_; }
  void setFilter(int f) { filter_ = f; hot_ = -1; resized(); repaint(); }

  juce::String helpAt(juce::Point<int> at) const {
    const int t = tileAt(at);
    if (t < 0) return {};
    const StyleEntry& e = styles[size_t(tiles[size_t(t)].style)];
    if (tiles[size_t(t)].sound.contains(at)) return "SOUND: sets tempo, key, drum kit, four sounds and their pedals like " + e.name + ". Your grooves keep their notes.";
    if (tiles[size_t(t)].tune.contains(at)) return "+ TUNE: the sounds of " + e.name + ", and its example in the grooves and in the order of the song. One UNDO takes it all back.";
    return "A click plays the example of " + e.name + " without changing anything; a second click stops it.";
  }

  void resized() override {
    auto r = getLocalBounds();
    info = r.removeFromBottom(38);
    r.removeFromBottom(6);
    tiles.clear();
    for (size_t i = 0; i < styles.size(); ++i) if (fits(styles[i], filter_)) { Tile t; t.style = int(i); tiles.push_back(t); }
    const int n = int(tiles.size()), cols = r.getWidth() >= 860 ? 3 : 2, rows = juce::jmax(1, (n + cols - 1) / cols), gap = 4;
    const int h = juce::jlimit(20, 44, (r.getHeight() - gap * (rows - 1)) / rows), w = (r.getWidth() - 10 * (cols - 1)) / cols;
    for (int i = 0; i < n; ++i) {                              // down the columns, so the alphabet reads like a list
      Tile& t = tiles[size_t(i)];
      t.box = juce::Rectangle<int>(r.getX() + (i / rows) * (w + 10), r.getY() + (i % rows) * (h + gap), w, h);
      auto in = t.box.reduced(4, juce::jmax(2, h / 10));
      t.tune = in.removeFromRight(58); in.removeFromRight(4);
      t.sound = in.removeFromRight(54); in.removeFromRight(4);
      in.removeFromLeft(4);
      t.hear = in.removeFromLeft(24);
      t.text = in.withTrimmedLeft(4);
    }
  }

  void paint(juce::Graphics& g) override {
    for (size_t i = 0; i < tiles.size(); ++i) {
      const Tile& t = tiles[i];
      const StyleEntry& e = styles[size_t(t.style)];
      const bool on = t.style == playing, hot = int(i) == hot_;
      const auto box = t.box.toFloat();
      g.setColour(on ? col::green.withAlpha(0.16f) : (hot ? col::recess.brighter(0.12f) : col::recess));
      g.fillRoundedRectangle(box, 5.0f);
      g.setColour(on ? col::green : col::line);
      g.drawRoundedRectangle(box.reduced(0.5f), 5.0f, on ? 1.6f : 1.0f);
      g.setColour(e.band ? col::orange : col::cyan);
      g.fillRoundedRectangle(box.withWidth(4.0f).reduced(0.0f, 3.0f).translated(2.0f, 0.0f), 2.0f);
      // listen, or stop
      const auto h = t.hear.toFloat();
      const float s = juce::jmin(11.0f, h.getHeight() * 0.5f);
      g.setColour(on ? col::green : (hot ? col::silk : col::muted));
      if (on) g.fillRect(juce::Rectangle<float>(s, s).withCentre(h.getCentre()));
      else { juce::Path p; p.addTriangle(h.getCentreX() - s * 0.42f, h.getCentreY() - s * 0.55f, h.getCentreX() - s * 0.42f, h.getCentreY() + s * 0.55f, h.getCentreX() + s * 0.55f, h.getCentreY()); g.fillPath(p); }
      // the name, tempo and key
      const juce::String line = juce::String(juce::roundToInt(e.bpm)) + " BPM   " + e.key + (e.band ? "   real instruments" : "");
      g.setColour(col::silk);
      g.setFont(juce::Font(juce::FontOptions(juce::jlimit(11.5f, 14.0f, float(t.box.getHeight()) * 0.42f), juce::Font::bold)));
      if (t.box.getHeight() >= 27) {
        auto r = t.text;
        g.drawFittedText(e.name, r.removeFromTop(r.getHeight() * 56 / 100), juce::Justification::centredLeft, 1, 0.8f);
        g.setColour(col::muted);
        g.setFont(juce::Font(juce::FontOptions(10.5f)));
        g.drawFittedText(line, r, juce::Justification::centredLeft, 1, 0.8f);
      } else {
        g.drawFittedText(e.name, t.text.withTrimmedRight(34), juce::Justification::centredLeft, 1, 0.8f);
        g.setColour(col::muted);
        g.setFont(juce::Font(juce::FontOptions(10.5f)));
        g.drawText(juce::String(juce::roundToInt(e.bpm)), t.text, juce::Justification::centredRight, false);
      }
      key(g, t.sound, "SOUND", hot && hotPart_ == Sound, col::cyan);
      key(g, t.tune, "+ TUNE", hot && hotPart_ == Tune, col::green);
    }
    // what the style under the mouse is about, and what the last click did
    const int show = hot_ >= 0 && hot_ < int(tiles.size()) ? tiles[size_t(hot_)].style : playing;
    auto r = info;
    g.setFont(juce::Font(juce::FontOptions(13.5f)));
    if (show >= 0 && show < int(styles.size())) {
      g.setColour(col::silk);
      g.drawText(styles[size_t(show)].name + ":  " + styles[size_t(show)].about, r.removeFromTop(19), juce::Justification::centredLeft, true);
    } else {
      g.setColour(col::muted);
      g.drawText("A click on a name plays its example. SOUND sets your project up like it; + TUNE also writes the example into the grooves.", r.removeFromTop(19), juce::Justification::centredLeft, true);
    }
    g.setColour(col::yellow);
    g.drawText(note, r, juce::Justification::centredLeft, true);
  }

  void mouseMove(const juce::MouseEvent& ev) override {
    const int t = tileAt(ev.getPosition()), part = t < 0 ? 0 : partAt(tiles[size_t(t)], ev.getPosition());
    if (t != hot_ || part != hotPart_) { hot_ = t; hotPart_ = part; repaint(); }
  }
  void mouseExit(const juce::MouseEvent&) override { if (hot_ >= 0) { hot_ = -1; repaint(); } }
  void mouseDown(const juce::MouseEvent& ev) override {
    const int t = tileAt(ev.getPosition());
    if (t >= 0 && onPick) onPick(tiles[size_t(t)].style, partAt(tiles[size_t(t)], ev.getPosition()));
  }

 private:
  struct Tile { int style = 0; juce::Rectangle<int> box, hear, text, sound, tune; };
  static int partAt(const Tile& t, juce::Point<int> at) { return t.sound.contains(at) ? int(Sound) : (t.tune.contains(at) ? int(Tune) : int(Listen)); }
  int tileAt(juce::Point<int> at) const { for (size_t i = 0; i < tiles.size(); ++i) if (tiles[i].box.contains(at)) return int(i); return -1; }
  static void key(juce::Graphics& g, juce::Rectangle<int> r, const char* text, bool hot, juce::Colour c) {
    g.setColour(hot ? c : col::faceplate);
    g.fillRoundedRectangle(r.toFloat(), 4.0f);
    g.setColour(hot ? c : c.withAlpha(0.55f));
    g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 4.0f, 1.0f);
    g.setColour(hot ? col::ink : col::silk);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText(text, r, juce::Justification::centred, false);
  }
  const std::vector<StyleEntry>& styles;
  std::vector<Tile> tiles;
  juce::Rectangle<int> info;
  int filter_ = 0, hot_ = -1, hotPart_ = 0;
};
