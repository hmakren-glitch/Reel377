#include "PluginEditor.h"
#include "BinaryData.h"

namespace {
constexpr int artW = 2106, artH = 1390;
constexpr int ox = 234, oy = 30;                  // plate origin inside the mock-up
const juce::Colour ink { 0xff121212 }, cream { 0xffe6e1d6 }, red { 0xffb3261c };
const char* const paramIds[] = { "inL", "inR", "link", "speed", "tape", "monitor", "out", "mix", "hiss", "wow", "bias", "sat", "outR", "outLink",
    "echoMode", "delayTimeMs", "syncDivision", "feedback", "echoWear", "echoMix", "echoLowCut", "echoHighCut",
    "tapeEqEnabled", "tapeEqLow", "tapeEqHigh", "instrument", "style", "drivePreset", "adaptAmount" };

juce::Point<float> at(float x, float y) { return { x - ox, y - oy }; }
juce::Rectangle<float> box(float cx, float cy, float w, float h) { return juce::Rectangle<float>(w, h).withCentre(at(cx, cy)); }
juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }
float rad(float deg) { return juce::degreesToRadians(deg); }

// UI-side presets: they only move existing parameters (plain units).
struct Preset { const char* name; float in, speed, tape, out, mix, hiss, wow; };
const Preset presets[] = {
    { "Default Master Tape",  0.0f, 0, 0,  0.0f, 100,  50, 100 },
    { "Warm 3.75",            6.0f, 1, 0, -4.0f, 100,  50, 100 },
    { "Lo-Fi 1.875",          6.0f, 2, 0, -3.0f, 100, 100, 160 },
    { "Special Tape Clean",  -3.0f, 0, 1,  3.0f, 100,  25,  50 },
};
constexpr int numPresets = (int) (sizeof(presets) / sizeof(presets[0]));
}

DeckLook::DeckLook() {
    setColour(juce::BubbleComponent::backgroundColourId, juce::Colour(0xee202020));
    setColour(juce::BubbleComponent::outlineColourId, cream);
    setColour(juce::TooltipWindow::textColourId, juce::Colours::white);
}

void DeckLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) {
    const auto c = juce::Rectangle<int>(x, y, w, h).toFloat().getCentre();
    const float a = a0 + pos * (a1 - a0);
    if (s.getName() == "transport") {                       // brushed selector with bar handle
        g.setColour(juce::Colours::black.withAlpha(0.28f)); g.fillEllipse(c.x - 72, c.y - 62, 156, 156);
        g.setGradientFill({ juce::Colour(0xfff4f3f0), c.x - 60, c.y - 70, juce::Colour(0xff77756f), c.x + 60, c.y + 70, false });
        g.fillEllipse(c.x - 75, c.y - 75, 150, 150);
        juce::Path bar; bar.addRoundedRectangle(-19.0f, -92.0f, 38.0f, 180.0f, 8.0f);
        const auto turn = juce::AffineTransform::rotation(a).translated(c.x, c.y);
        g.setColour(juce::Colours::black.withAlpha(0.3f)); g.fillPath(bar, turn.translated(6, 8));
        g.setGradientFill({ juce::Colour(0xfffaf9f6), c.x - 30, c.y - 40, juce::Colour(0xff8a8781), c.x + 30, c.y + 40, false });
        g.fillPath(bar, turn);
        g.setColour(ink); g.drawLine({ c.getPointOnCircumference(30.0f, a), c.getPointOnCircumference(84.0f, a) }, 6.0f);
        return;
    }
    const float r = (float) s.getProperties()["cap"];       // knob body is artwork: draw the index only
    if (s.getName() == "noise") {                            // except this one, which replaces a switch
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillEllipse(c.x - r, c.y - r + 5, 2 * r + 5, 2 * r + 5);
        g.setGradientFill({ juce::Colour(0xfff1efea), c.x - r, c.y - r, juce::Colour(0xff6e6b65), c.x + r, c.y + r, false });
        g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
        g.setColour(cream);
        for (int i = 0; i <= 6; ++i) {
            const float t = a0 + (a1 - a0) * (float) i / 6.0f;
            g.drawLine({ c.getPointOnCircumference(r + 10, t), c.getPointOnCircumference(r + 19, t) }, 2.5f);
        }
    }
    g.setColour(ink);
    g.drawLine({ c.getPointOnCircumference(r * 0.40f, a), c.getPointOnCircumference(r * 0.98f, a) }, r > 40 ? 7.0f : 5.5f);
    if (!s.isEnabled()) { g.setColour(juce::Colour(0x8a1e1e1e)); g.fillEllipse(c.x - r * 1.35f, c.y - r * 1.35f, r * 2.7f, r * 2.7f); }
}

void Toggle::paintButton(juce::Graphics& g, bool, bool) {
    const auto c = getLocalBounds().toFloat().getCentre();
    g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillEllipse(c.x - 30, c.y - 24, 66, 62);
    juce::Path hex; hex.addPolygon(c, 6, 32.0f, 0.0f);
    g.setGradientFill({ juce::Colour(0xffe2ded6), c.x - 28, c.y - 30, juce::Colour(0xff55524c), c.x + 28, c.y + 30, false });
    g.fillPath(hex);
    g.setColour(juce::Colour(0xff2c2a27)); g.fillEllipse(c.x - 19, c.y - 19, 38, 38);
    const auto tip = c.translated(getToggleState() ? 24.0f : -24.0f, -6.0f);
    g.setColour(juce::Colour(0xff7f7c75)); g.drawLine({ c, tip }, 18.0f);
    g.setColour(juce::Colour(0xffeeebe4)); g.drawLine({ c, tip }, 6.0f);
    g.setGradientFill({ juce::Colours::white, tip.x - 7, tip.y - 7, juce::Colour(0xff6c6962), tip.x + 13, tip.y + 13, true });
    g.fillEllipse(tip.x - 13, tip.y - 13, 26, 26);
}

void Hotspot::paintButton(juce::Graphics& g, bool over, bool down) {
    const float a = down ? 0.40f : getToggleState() ? 0.30f : (over && isEnabled()) ? 0.12f : 0.0f;
    g.setColour(juce::Colour(0xffffb84d).withAlpha(a));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(3.0f), 6.0f);
}

Deck::Deck(Reel377Processor& p) : proc(p) {
    setLookAndFeel(&look);
    plate = juce::ImageCache::getFromMemory(BinaryData::plate_jpg, BinaryData::plate_jpgSize);
    reelL = juce::ImageCache::getFromMemory(BinaryData::reel_l_png, BinaryData::reel_l_pngSize);
    reelR = juce::ImageCache::getFromMemory(BinaryData::reel_r_png, BinaryData::reel_r_pngSize);

    auto setup = [this](juce::Slider& s, float cx, float cy, float cap, float size, const char* title) {
        addAndMakeVisible(s);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.getProperties().set("cap", cap);
        s.setTitle(title);
        s.setBounds(box(cx, cy, size, size).toNearestInt());
    };
    auto knob = [&](juce::Slider& s, float cx, float cy, float cap, const char* id, const char* title) {
        setup(s, cx, cy, cap, cap * 2.9f, title);
        s.setPopupDisplayEnabled(true, true, this);
        return std::make_unique<SA>(proc.state, id, s);
    };
    inLAtt  = knob(inL,  501, 1071, 46, "inL", "Input Gain L");
    inRAtt  = knob(inR,  729, 1071, 46, "inR", "Input Gain R");
    outLAtt = knob(outL, 1843, 1071, 46, "out", "Output Trim L");
    outRAtt = knob(outR, 2071, 1071, 46, "outR", "Output Trim R");
    mixAtt  = knob(mix,  1288, 1280, 34, "mix", "Mix");
    wowAtt  = knob(wow,  2071, 1280, 34, "wow", "Wow & Flutter");
    biasAtt = knob(bias,  505, 1280, 34, "bias", "Bias");
    satAtt  = knob(saturation, 1844, 1280, 34, "sat", "Saturation / Drive");
    noise.setName("noise");
    noiseAtt = knob(noise, 1500, 1280, 32, "hiss", "Noise (Hiss) level");
    for (auto* s : { &bias, &saturation }) s->setDoubleClickReturnValue(true, 0.0);

    setup(speed, 499, 825, 40, 110, "Tape Speed");
    speedAtt = std::make_unique<SA>(proc.state, "speed", speed);
    speed.setSliderStyle(juce::Slider::Rotary);
    speed.setRotaryParameters(rad(55.0f), rad(125.0f), true);

    transport.setName("transport");                          // animation only, no audio parameter
    setup(transport, 2018, 792, 60, 200, "Transport (reel animation only)");
    transport.setSliderStyle(juce::Slider::Rotary);
    transport.setRange(0, 3, 1);
    transport.setRotaryParameters(rad(-48.0f), rad(48.0f), true);
    transport.setValue(prop("uiTransport", (float) forward), juce::dontSendNotification);
    transport.onValueChange = [this] { setProp("uiTransport", (int) transport.getValue()); };

    auto toggle = [this](Toggle& t, float cx, const char* title) {
        addAndMakeVisible(t); t.setTitle(title); t.setBounds(box(cx, 1281, 104, 76).toNearestInt());
    };
    toggle(tape, 731, "Tape Select");      tape.setClickingTogglesState(true);
    toggle(monitor, 1076, "Monitor");      monitor.setClickingTogglesState(true);
    tapeAtt    = std::make_unique<BA>(proc.state, "tape", tape);
    monitorAtt = std::make_unique<BA>(proc.state, "monitor", monitor);

    auto hot = [this](Hotspot& b, float cx, float cy, float w, float h, const char* title) {
        addAndMakeVisible(b); b.setTitle(title); b.setBounds(box(cx, cy, w, h).toNearestInt());
    };
    hot(prev, 1060, 82, 42, 40, "Previous preset");  prev.onClick = [this] { stepPreset(-1); };
    hot(next, 1516, 82, 42, 40, "Next preset");      next.onClick = [this] { stepPreset(1); };
    hot(ab, 1988, 82, 66, 42, "A/B compare");        ab.onClick = [this] { switchAB(); };
    hot(bypass, 2084, 82, 102, 42, "Bypass");        bypass.setClickingTogglesState(true);
    bypassAtt = std::make_unique<BA>(proc.state, "bypass", bypass);
    hot(link, 2184, 82, 72, 42, "Link L/R");         link.setClickingTogglesState(true);
    linkAtt = std::make_unique<BA>(proc.state, "link", link);
    hot(reset, 617, 666, 46, 46, "Reset counter");   reset.onClick = [this] { counter = 0.0; repaint(); };
    hot(outLink, 1957, 1158, 92, 34, "Link output L/R"); outLink.setClickingTogglesState(true);
    outLinkAtt = std::make_unique<BA>(proc.state, "outLink", outLink);
    outLink.onClick = [this] { if (!outLink.getToggleState()) setNormal("outR", getNormal("out")); };  // no level jump
    transport.setTooltip("Reel animation only: does not change the sound");
    addAndMakeVisible(padL); padL.setBounds(box(884, 411, 530, 530).toNearestInt());
    addAndMakeVisible(padR); padR.setBounds(box(1691, 411, 530, 530).toNearestInt());
    setSize(artW, artH);
    timerCallback();
    startTimerHz(30);
}

Deck::~Deck() { setLookAndFeel(nullptr); }

void Deck::setNormal(const char* id, float v) {
    auto* q = proc.state.getParameter(id);
    q->beginChangeGesture();
    q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
    q->endChangeGesture();
}

float Deck::prop(const juce::String& name, float fallback) const {
    return (float) (double) proc.state.state.getProperty(name, (double) fallback);
}

void Deck::switchAB() {
    const int from = (int) prop("uiAB", 0), to = 1 - from;
    for (auto* id : paramIds) setProp("uiAB" + juce::String(from) + id, getNormal(id));
    setProp("uiAB", to);
    for (auto* id : paramIds)
        setNormal(id, prop("uiAB" + juce::String(to) + id, getNormal(id)));
    repaint();
}

void Deck::stepPreset(int delta) {
    const int i = ((int) prop("uiPreset", 0) + delta + numPresets) % numPresets;
    const auto& pr = presets[i];
    setProp("uiPreset", i);
    auto set = [this](const char* id, float plain) { setNormal(id, proc.state.getParameter(id)->convertTo0to1(plain)); };
    set("link", 1); set("monitor", 1); set("echoMode", 0); set("drivePreset", 0); set("tapeEqEnabled", 0); set("listen", 0); set("adaptAmount", 0);
    set("inL", pr.in); set("inR", pr.in); set("speed", pr.speed); set("tape", pr.tape);
    set("outLink", 1); set("out", pr.out); set("bias", 0); set("sat", 0); set("mix", pr.mix); set("hiss", pr.hiss); set("wow", pr.wow);
    repaint();
}

void Deck::timerCallback() {
    const int mode = (int) transport.getValue();
    const float base = 0.11f / (float) (1 << (int) param("speed"));
    const float step = mode == stop ? 0.0f : mode == forward ? base * proc.reelRate.load() : mode == rewind ? -0.45f : 0.45f;
    angleL += step;
    angleR += step * 1.22f;
    counter = std::fmod(counter + step * 0.25 + 10000.0, 10000.0);
    levelL = proc.vuL.load();
    levelR = proc.vuR.load();

    const bool linked = param("link") > 0.5f;
    if (inR.isEnabled() == linked) inR.setEnabled(!linked);
    const bool outsLinked = param("outLink") > 0.5f;
    if (outR.isEnabled() == outsLinked) { outR.setEnabled(!outsLinked); repaint(box(1957, 1158, 100, 40).toNearestInt()); }

    if (step != 0.0f) for (float x : { 884.0f, 1691.0f }) repaint(box(x, 500, 560, 580).toNearestInt());
    for (float x : { 1078.0f, 1500.0f }) repaint(box(x, 1060, 340, 190).toNearestInt());
    repaint(box(497, 666, 170, 60).toNearestInt());
    repaint(box(1288, 82, 420, 50).toNearestInt());
    repaint(box(1988, 82, 70, 46).toNearestInt());
}

void Deck::paintMeter(juce::Graphics& g, juce::Rectangle<float> face, float db) {
    g.setGradientFill({ juce::Colour(0xfffff3cc), face.getCentreX(), face.getY(),
                        juce::Colour(0xffe3cfa4), face.getX(), face.getBottom(), true });
    g.fillRect(face);
    const juce::Point<float> pivot { face.getCentreX(), face.getBottom() + 28 };
    auto angleFor = [](float v) {                            // linear in voltage, like a VU movement
        const float n = juce::jlimit(0.0f, 1.0f, (juce::Decibels::decibelsToGain(v) - 0.1f) / (1.4125f - 0.1f));
        return juce::jmap(n, -0.82f, 0.82f);
    };
    juce::Path arc, hot;
    arc.addCentredArc(pivot.x, pivot.y, 138, 138, 0, angleFor(-20), angleFor(0), true);
    hot.addCentredArc(pivot.x, pivot.y, 138, 138, 0, angleFor(0), angleFor(3), true);
    g.setColour(ink); g.strokePath(arc, juce::PathStrokeType(2.5f));
    g.setColour(red); g.strokePath(hot, juce::PathStrokeType(9.0f));
    g.setFont(font(23.0f));
    for (int v : { -20, -10, -7, -5, -3, -1, 0, 1, 2, 3 }) {
        const float a = angleFor((float) v);
        g.setColour(v > 0 ? red : ink);
        g.drawLine({ pivot.getPointOnCircumference(138, a), pivot.getPointOnCircumference(151, a) }, 2.5f);
        const float r = (v == 1 || v == -1) ? 161.0f : 168.0f;
        g.drawText((v > 0 ? "+" : "") + juce::String(v),
                   juce::Rectangle<float>(42, 22).withCentre(pivot.getPointOnCircumference(r, a)), juce::Justification::centred);
    }
    g.setColour(ink); g.setFont(font(24.0f));
    g.drawText("VU / LEVEL", face.withTrimmedTop(100).withHeight(30), juce::Justification::centred);
    {
        juce::Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(face.toNearestInt());
        g.drawLine({ pivot, pivot.getPointOnCircumference(160, angleFor(db)) }, 3.5f);
    }
    juce::Path cap;
    cap.addCentredArc(pivot.x, face.getBottom(), 40, 19, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    cap.closeSubPath(); g.fillPath(cap);
    g.setGradientFill({ juce::Colours::black.withAlpha(0.22f), 0, face.getY(), juce::Colours::transparentBlack, 0, face.getY() + 22, false });
    g.fillRect(face.withHeight(22));                          // bezel shadow
}

void Deck::paint(juce::Graphics& g) {
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImageAt(plate, 0, 0);

    g.setColour(juce::Colour(0xff6a4434));                    // tape from packs to rollers
    g.drawLine({ at(776, 570), at(937, 750) }, 4.5f);
    g.drawLine({ at(1808, 574), at(1640, 752) }, 4.5f);
    auto reelAt = [&](const juce::Image& img, float cx, float angle) {
        const float half = (float) img.getWidth() / 2.0f;
        const auto c = at(cx, 411);
        g.drawImageTransformed(img, juce::AffineTransform::rotation(angle, half, half).translated(c.x - half, c.y - half));
    };
    reelAt(reelL, 884, angleL);
    reelAt(reelR, 1691, angleR);

    paintMeter(g, { 916.0f - ox, 981.0f - oy, 324.0f, 158.0f }, levelL);
    paintMeter(g, { 1338.0f - ox, 981.0f - oy, 324.0f, 158.0f }, levelR);

    // counter digits
    const int n = (int) counter;
    for (int i = 0, div = 1000; i < 4; ++i, div /= 10) {
        const auto cell = box(447.0f + 33.7f * (float) i, 666, 31, 40);
        g.setColour(juce::Colour(0xff111111)); g.fillRect(cell);
        g.setColour(juce::Colour(0xfff0efe9)); g.setFont(font(38.0f));
        g.drawText(juce::String((n / div) % 10), cell, juce::Justification::centred);
    }

    g.setColour(juce::Colour(0xff1b1b1c));                    // preset name
    g.fillRect(box(1288, 82, 400, 34));
    g.setColour(cream); g.setFont(font(27.0f));
    g.drawText(presets[juce::jlimit(0, numPresets - 1, (int) prop("uiPreset", 0))].name, box(1288, 82, 400, 34), juce::Justification::centred);
    g.setColour(juce::Colour(0xff252526)); g.fillRect(box(1988, 82, 56, 30));
    const bool isB = prop("uiAB", 0) > 0.5f;
    g.setColour(cream); g.setFont(font(27.0f, true));
    g.drawText(isB ? "a/B" : "A/b", box(1988, 82, 60, 32), juce::Justification::centred);

    g.setFont(font(22.0f));                                   // scale ends: the real ranges
    for (float x : { 501.0f, 729.0f }) {
        g.drawText("-24", box(x - 58, 1137, 64, 26), juce::Justification::centred);
        g.drawText("+24", box(x + 64, 1137, 64, 26), juce::Justification::centred);
    }
    for (float x : { 505.0f, 732.0f, 1843.0f, 2071.0f }) g.drawText("dB", box(x - 2, 1156, 50, 26), juce::Justification::centred);
    g.drawText("0%", box(2019, 1331, 60, 26), juce::Justification::centred);
    g.drawText("200%", box(2133, 1331, 72, 26), juce::Justification::centred);

    const auto lk = box(1957, 1158, 88, 30);                  // output link
    g.setColour(param("outLink") > 0.5f ? juce::Colour(0xff6b5a32) : juce::Colour(0xff2a2a2b)); g.fillRoundedRectangle(lk, 5.0f);
    g.setColour(cream); g.setFont(font(20.0f)); g.drawText("LINK", lk, juce::Justification::centred);

    g.setColour(ink); g.setFont(font(24.0f, true));           // transport legend
    const char* names[] = { "STOP", "FWD", "REW", "FF" };
    const float angles[] = { -48.0f, -16.0f, 16.0f, 48.0f };
    const auto hub = at(2018, 792);
    for (int i = 0; i < 4; ++i) {
        g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(hub.getPointOnCircumference(104.0f, rad(angles[i]))));
        g.drawText(names[i], juce::Rectangle<float>(74, 26).withCentre(hub.getPointOnCircumference(136.0f, rad(angles[i]))), juce::Justification::centred);
    }
}

Reel377Editor::Reel377Editor(Reel377Processor& p) : AudioProcessorEditor(p), deck(p), panel(p), eqPanel(p) {
    addAndMakeVisible(face);
    face.addAndMakeVisible(deck);
    face.addAndMakeVisible(panel);
    face.addChildComponent(eqPanel);
    face.setSize(artW, artH + StudioPanel::height);
    deck.setTopLeftPosition(0, 0);
    panel.setBounds(0, artH, artW, StudioPanel::height);
    eqPanel.setBounds(artW / 2 - 480, artH - 330, 960, 300);
    eqPanel.setVisible((bool) p.state.state.getProperty("TapeEqOpen", false));
    panel.onTapeEqOpen = [this, &p] {
        eqPanel.setVisible(!eqPanel.isVisible());
        p.state.state.setProperty("TapeEqOpen", eqPanel.isVisible(), nullptr);
    };
    const int h = artH + StudioPanel::height;
    setResizable(true, true);
    setResizeLimits(780, 780 * h / artW, 2106, h);
    getConstrainer()->setFixedAspectRatio((double) artW / h);
    setSize(960, 960 * h / artW);
}

void Reel377Editor::resized() {
    face.setTransform(juce::AffineTransform::scale((float) getWidth() / artW));
}
