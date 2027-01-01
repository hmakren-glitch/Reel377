#include "PluginEditor.h"
#include "BinaryData.h"

namespace {
constexpr int artW = 1931, artH = 1285;
constexpr int ox = 322, oy = 85;               // artwork origin inside the reference mock-up
const juce::Colour ink { 0xff141414 }, cream { 0xffdedbd4 };

juce::Point<float> at(float x, float y) { return { x - ox, y - oy }; }   // mock-up -> artwork
juce::Rectangle<float> box(float cx, float cy, float w, float h) { return juce::Rectangle<float>(w, h).withCentre(at(cx, cy)); }
juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }
}

DeckLook::DeckLook() {
    setColour(juce::BubbleComponent::backgroundColourId, juce::Colour(0xee202020));
    setColour(juce::BubbleComponent::outlineColourId, cream);
    setColour(juce::TooltipWindow::textColourId, juce::Colours::white);
}

void DeckLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) {
    const auto c = juce::Rectangle<int>(x, y, w, h).toFloat().getCentre();
    const float a = a0 + pos * (a1 - a0);
    if (s.getName() == "speed") {                         // black selector knob with bar handle
        g.setColour(juce::Colours::black.withAlpha(0.3f));  g.fillEllipse(c.x - 53, c.y - 46, 110, 110);
        g.setGradientFill({ juce::Colour(0xfff0f0ee), c.x - 55, c.y - 55, juce::Colour(0xff77787a), c.x + 55, c.y + 55, false });
        g.fillEllipse(c.x - 56, c.y - 56, 112, 112);
        g.setColour(juce::Colour(0xff1b1b1c));             g.fillEllipse(c.x - 48, c.y - 48, 96, 96);
        juce::Path bar; bar.addRoundedRectangle(-14.0f, -60.0f, 28.0f, 120.0f, 7.0f);
        g.setColour(juce::Colour(0xff2c2c2e));             g.fillPath(bar, juce::AffineTransform::rotation(a).translated(c.x, c.y));
        g.setColour(juce::Colours::white);
        g.drawLine({ c.getPointOnCircumference(18.0f, a), c.getPointOnCircumference(52.0f, a) }, 5.0f);
        return;
    }
    const float r = (float) s.getProperties()["cap"];     // knob body is in the artwork: draw the index only
    g.setColour(ink);
    g.drawLine({ c.getPointOnCircumference(r * 0.38f, a), c.getPointOnCircumference(r * 0.93f, a) }, r > 40 ? 5.0f : 4.0f);
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.drawLine({ c.getPointOnCircumference(r * 1.07f, a), c.getPointOnCircumference(r * 1.30f, a) }, 3.5f);
    if (!s.isEnabled()) { g.setColour(juce::Colour(0x88222222)); g.fillEllipse(c.x - r * 1.4f, c.y - r * 1.4f, r * 2.8f, r * 2.8f); }
}

void Toggle::paintButton(juce::Graphics& g, bool, bool) {
    const auto c = getLocalBounds().toFloat().getCentre();
    juce::Path hex;
    hex.addPolygon(c, 6, 31.0f, horizontal ? 0.0f : juce::MathConstants<float>::halfPi);
    g.setGradientFill({ juce::Colour(0xffd9d6cf), c.x - 30, c.y - 30, juce::Colour(0xff5d5a55), c.x + 30, c.y + 30, false });
    g.fillPath(hex);
    g.setColour(juce::Colour(0xff35332f)); g.fillEllipse(c.x - 18, c.y - 18, 36, 36);
    const float d = getToggleState() ? 21.0f : -21.0f;
    const auto tip = horizontal ? c.translated(d, 0) : c.translated(0, d);
    g.setColour(juce::Colour(0xff8c8982)); g.drawLine({ c, tip }, 17.0f);
    g.setColour(juce::Colour(0xffe6e3dc)); g.drawLine({ c, tip }, 6.0f);
    g.setGradientFill({ juce::Colours::white, tip.x - 8, tip.y - 8, juce::Colour(0xff6f6c66), tip.x + 12, tip.y + 12, true });
    g.fillEllipse(tip.x - 11, tip.y - 11, 22, 22);
}

void Hotspot::paintButton(juce::Graphics& g, bool over, bool down) {
    const float a = down ? 0.35f : getToggleState() ? 0.28f : over ? 0.10f : 0.0f;
    g.setColour(juce::Colour(0xffffb84d).withAlpha(a));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(3.0f), 5.0f);
}

Deck::Deck(Reel377Processor& p) : proc(p) {
    setLookAndFeel(&look);
    plate = juce::ImageCache::getFromMemory(BinaryData::plate_jpg, BinaryData::plate_jpgSize);
    hubL = juce::ImageCache::getFromMemory(BinaryData::hub_l_png, BinaryData::hub_l_pngSize);
    hubR = juce::ImageCache::getFromMemory(BinaryData::hub_r_png, BinaryData::hub_r_pngSize);

    auto knob = [this](juce::Slider& s, float cx, float cy, float cap, const char* id, const char* title) {
        addAndMakeVisible(s);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.getProperties().set("cap", cap);
        s.setTitle(title);
        const float size = cap * 3.0f;
        s.setBounds(box(cx, cy, size, size).toNearestInt());
        s.setPopupDisplayEnabled(true, true, this);
        return std::make_unique<SA>(proc.state, id, s);
    };
    inLAtt  = knob(inL,  569,  968,  45, "inL",  "Input Gain L");
    inRAtt  = knob(inR,  795,  968,  45, "inR",  "Input Gain R");
    outAtt  = knob(out,  1891, 968,  45, "out",  "Line Out");
    mixAtt  = knob(mix,  1287, 1200, 33, "mix",  "Mix");
    hissAtt = knob(hiss, 1778, 1200, 33, "hiss", "Hiss");
    wowAtt  = knob(wow,  2005, 1200, 33, "wow",  "Wow & Flutter");

    speed.setName("speed");
    speedAtt = knob(speed, 557, 662, 50, "speed", "Tape Speed");
    speed.setSliderStyle(juce::Slider::Rotary);       // point at a speed: click or turn
    speed.setPopupDisplayEnabled(false, false, nullptr);
    // pointer angles match the three printed dots: 7.5 / 3.75 / 1.875 ips
    speed.setRotaryParameters(juce::degreesToRadians(52.0f), juce::degreesToRadians(128.0f), true);

    addAndMakeVisible(monitor); monitor.setTitle("Monitor");     monitor.setBounds(box(1288, 1102, 100, 80).toNearestInt());
    addAndMakeVisible(tape);    tape.setTitle("Tape Select");    tape.setBounds(box(682, 1209, 80, 100).toNearestInt());
    monitorAtt = std::make_unique<BA>(proc.state, "monitor", monitor);
    tapeAtt    = std::make_unique<BA>(proc.state, "tape", tape);

    addAndMakeVisible(link); link.setTitle("Link L/R"); link.setClickingTogglesState(true);
    link.setBounds(box(2137, 125, 72, 44).toNearestInt());
    linkAtt = std::make_unique<BA>(proc.state, "link", link);

    addAndMakeVisible(reset); reset.setTitle("Reset counter");     // display only, no parameter
    reset.setBounds(box(680, 418, 40, 40).toNearestInt());
    reset.onClick = [this] { counter = 0; repaint(); };

    setSize(artW, artH);
    timerCallback();
    startTimerHz(30);
}

Deck::~Deck() { setLookAndFeel(nullptr); }

void Deck::timerCallback() {
    const float step = 0.10f / (float) (1 << (int) param("speed"));
    angleL += step;
    angleR += step * 1.25f;                                  // take-up pack turns at its own rate
    counter = std::fmod(counter + step * 0.25, 10000.0);
    levelL = proc.vuL.load();
    levelR = proc.vuR.load();
    const bool linked = param("link") > 0.5f;
    if (inR.isEnabled() == linked) inR.setEnabled(!linked);
    for (auto r : { box(1021, 428, 440, 440), box(1554, 428, 440, 440), box(1124, 950, 280, 140),
                    box(1454, 950, 280, 140), box(573, 416, 150, 50), box(1288, 1102, 380, 40) })
        repaint(r.toNearestInt());
}

void Deck::paintReel(juce::Graphics& g, juce::Point<float> c, const juce::Image& hub, float angle) {
    auto disc = [&](float r) { return juce::Rectangle<float>(r * 2, r * 2).withCentre(c); };
    g.setColour(juce::Colours::black.withAlpha(0.12f)); g.fillEllipse(disc(208).translated(6, 10));
    g.setColour(juce::Colour(0x55c4c8ca));              g.fillEllipse(disc(210));          // clear flange
    g.setColour(juce::Colour(0xff4d342a));              g.fillEllipse(disc(157));          // tape pack
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    for (float r = 76; r < 154; r += 5) g.drawEllipse(disc(r), 1.2f);

    juce::Path spokes;
    for (int k = 0; k < 3; ++k) {
        juce::Path s;
        s.startNewSubPath(-27, -55); s.lineTo(-52, -186);
        s.quadraticTo(0, -202, 52, -186); s.lineTo(27, -55); s.closeSubPath();
        spokes.addPath(s, juce::AffineTransform::rotation(angle + (float) k * 2.0944f).translated(c.x, c.y));
    }
    g.setColour(juce::Colour(0x66d5d9db)); g.fillPath(spokes);
    g.setColour(juce::Colour(0xaaf4f6f7)); g.strokePath(spokes, juce::PathStrokeType(4.0f));
    g.drawEllipse(disc(209), 4.0f);
    g.setColour(juce::Colour(0x70777b7e)); g.drawEllipse(disc(199), 2.0f);
    g.drawImageTransformed(hub, juce::AffineTransform::rotation(angle, (float) hub.getWidth() / 2, (float) hub.getHeight() / 2)
                                    .translated(c.x - (float) hub.getWidth() / 2, c.y - (float) hub.getHeight() / 2));
}

void Deck::paintMeter(juce::Graphics& g, juce::Rectangle<float> face, float db) {
    g.setGradientFill({ juce::Colour(0xfffff0bf), face.getCentreX(), face.getBottom(),
                        juce::Colour(0xffe0bd80), face.getX(), face.getY(), true });
    g.fillRect(face);
    const juce::Point<float> pivot { face.getCentreX(), face.getBottom() + 22 };
    // linear in voltage, like a real VU movement
    auto angleFor = [](float v) {
        const float n = juce::jlimit(0.0f, 1.0f, (juce::Decibels::decibelsToGain(v) - 0.1f) / (1.4125f - 0.1f));
        return juce::jmap(n, -0.82f, 0.82f);
    };
    const juce::Colour red { 0xffb8271e };
    juce::Path arc, hot;
    arc.addCentredArc(pivot.x, pivot.y, 112, 112, 0, angleFor(-20), angleFor(0), true);
    hot.addCentredArc(pivot.x, pivot.y, 112, 112, 0, angleFor(0), angleFor(3), true);
    g.setColour(ink); g.strokePath(arc, juce::PathStrokeType(2.0f));
    g.setColour(red); g.strokePath(hot, juce::PathStrokeType(7.0f));
    g.setFont(font(18.0f));
    for (int v : { -20, -10, -7, -5, -3, -1, 0, 1, 2, 3 }) {
        const float a = angleFor((float) v);
        g.setColour(v > 0 ? red : ink);
        g.drawLine({ pivot.getPointOnCircumference(112, a), pivot.getPointOnCircumference(122, a) }, 2.0f);
        const float rad = (v == 1 || v == -1) ? 131.0f : 136.0f;
        g.drawText((v > 0 ? "+" : "") + juce::String(v),
                   juce::Rectangle<float>(34, 18).withCentre(pivot.getPointOnCircumference(rad, a)), juce::Justification::centred);
    }
    g.setColour(ink); g.setFont(font(23.0f, true));
    g.drawText("LEVEL", face.withTrimmedTop(76).withHeight(28), juce::Justification::centred);
    {
        juce::Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(face.toNearestInt());
        g.drawLine({ pivot, pivot.getPointOnCircumference(128, angleFor(db)) }, 3.0f);
    }
    juce::Path cap;
    cap.addCentredArc(pivot.x, face.getBottom(), 34, 17, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    cap.closeSubPath(); g.fillPath(cap);
}

void Deck::paint(juce::Graphics& g) {
    g.drawImageAt(plate, 0, 0);

    // tape path from the packs down to the head block
    g.setColour(juce::Colour(0xff4d342a));
    g.drawLine({ at(896, 517), at(1026, 706) }, 4.0f);
    g.drawLine({ at(1682, 515), at(1540, 694) }, 4.0f);
    paintReel(g, at(1021, 428), hubL, angleL);
    paintReel(g, at(1554, 428), hubR, angleR);

    paintMeter(g, { 989.0f - ox, 885.0f - oy, 270.0f, 130.0f }, levelL);
    paintMeter(g, { 1319.0f - ox, 885.0f - oy, 270.0f, 130.0f }, levelR);

    const bool onTape = param("monitor") > 0.5f;
    const auto lamp = at(onTape ? 1453.0f : 1122.0f, 1102.0f);
    g.setColour(juce::Colour(0x55ffb347)); g.fillEllipse(juce::Rectangle<float>(34, 34).withCentre(lamp));
    g.setColour(juce::Colour(0xffffc266)); g.fillEllipse(juce::Rectangle<float>(13, 13).withCentre(lamp));

    const int n = (int) counter;                             // counter digits
    for (int i = 0, div = 1000; i < 4; ++i, div /= 10) {
        const auto cell = box(524.0f + 31.5f * (float) i, 417, 29, 36);
        g.setGradientFill({ juce::Colour(0xff111111), 0, cell.getY(), juce::Colour(0xff111111), 0, cell.getBottom(), false });
        g.fillRect(cell);
        g.setColour(juce::Colour(0xffeeeeea)); g.setFont(font(32.0f));
        g.drawText(juce::String((n / div) % 10), cell, juce::Justification::centred);
    }

    g.setColour(cream); g.setFont(font(21.0f));              // scale ends show the real parameter ranges
    for (float x : { 569.0f, 795.0f }) {
        g.drawText("-24", box(x - 57, 1040, 60, 24), juce::Justification::centred);
        g.drawText("+24", box(x + 62, 1040, 60, 24), juce::Justification::centred);
    }
    auto ends = [&](float x, const char* lo, const char* hi) {
        g.drawText(lo, box(x - 58, 1262, 60, 24), juce::Justification::centred);
        g.drawText(hi, box(x + 62, 1262, 60, 24), juce::Justification::centred);
    };
    ends(1287, "DRY", "WET"); ends(1778, "0%", "200%"); ends(2005, "0%", "200%");
    g.drawText("NORMAL", box(682, 1163, 160, 24), juce::Justification::centred);
    g.drawText("SPECIAL", box(682, 1255, 160, 24), juce::Justification::centred);

    g.setFont(font(24.0f, true));
    g.drawText("TAPE SELECT", box(682, 1295, 220, 28), juce::Justification::centred);
    g.drawText("LINE OUT", box(1891, 1069, 220, 28), juce::Justification::centred);
    g.drawText("MIX", box(1287, 1295, 220, 28), juce::Justification::centred);
    g.drawText("HISS", box(1778, 1295, 220, 28), juce::Justification::centred);
    g.drawText("WOW & FLUTTER", box(2005, 1295, 220, 28), juce::Justification::centred);
}


Reel377Editor::Reel377Editor(Reel377Processor& p) : AudioProcessorEditor(p), deck(p) {
    addAndMakeVisible(deck);
    setResizable(true, true);
    setResizeLimits(840, 840 * artH / artW, 1600, 1600 * artH / artW);
    getConstrainer()->setFixedAspectRatio((double) artW / artH);
    setSize(1100, 1100 * artH / artW);
}

void Reel377Editor::resized() {
    deck.setTransform(juce::AffineTransform::scale((float) getWidth() / artW));
}
