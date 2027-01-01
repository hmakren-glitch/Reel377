#include "PluginEditor.h"
#include "BinaryData.h"

using namespace ui;

bool ui::Scratch::on() const { return proc.state.getRawParameterValue("reelTouch")->load() > 0.5f; }
juce::RangedAudioParameter* ui::Scratch::ratio() const { return proc.state.getParameter("varispeedRatio"); }

namespace {
constexpr int fullW = 2300, fullH = 1400, compactW = 1500, compactH = 912, barH = 64;
constexpr int fullBase = 1380, compactBase = 1200;       // window width at 100 %
const char* const abIds[] = { "inL", "inR", "link", "speed", "tape", "monitor", "out", "mix", "hiss", "wow", "bias", "sat", "outR", "outLink",
    "echoMode", "delayTimeMs", "syncDivision", "feedback", "echoWear", "echoMix", "echoLowCut", "echoHighCut",
    "tapeEqEnabled", "tapeEqLow", "tapeEqHigh", "instrument", "style", "drivePreset", "adaptAmount", "satMode", "drive" };
struct Preset { const char* name; float in, speed, tape, out, mix, hiss, wow, satMode; };
const Preset presets[] = {
    { "Default Master Tape",  0.0f, 0, 0,  0.0f, 100,  50, 100, 0 },
    { "Warm 3.75",            6.0f, 1, 0, -4.0f, 100,  50, 100, 0 },
    { "Lo-Fi 1.875",          6.0f, 2, 0, -3.0f, 100, 100, 160, 2 },
    { "Special Tape Clean",  -3.0f, 0, 1,  3.0f, 100,  25,  50, 0 },
};
constexpr int numPresets = (int) (sizeof(presets) / sizeof(presets[0]));
}

EliyaEditor::EliyaEditor(EliyaProcessor& p)
    : AudioProcessorEditor(p), proc(p), reelPadL(p, true), reelPadR(p, true), strip(p, false) {
    setLookAndFeel(&look);
    wood = juce::ImageCache::getFromMemory(BinaryData::wood_jpg, BinaryData::wood_jpgSize);
    reelL = juce::ImageCache::getFromMemory(BinaryData::reel_l_png, BinaryData::reel_l_pngSize);
    reelR = juce::ImageCache::getFromMemory(BinaryData::reel_r_png, BinaryData::reel_r_pngSize);

    brushed = juce::Image(juce::Image::RGB, fullW, 660, false);      // brushed aluminium
    {
        juce::Graphics g(brushed);
        g.setGradientFill({ juce::Colour(0xffdcdbd7), 0, 0, juce::Colour(0xffc2c0bb), 0, 660, false });
        g.fillAll();
        juce::Random rnd(377);
        for (int i = 0; i < 9000; ++i) {
            g.setColour((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(0.025f + rnd.nextFloat() * 0.045f));
            g.fillRect(rnd.nextInt(fullW) - 200, rnd.nextInt(660), 80 + rnd.nextInt(600), 1);
        }
    }

    addAndMakeVisible(face);
    face.addAndMakeVisible(reelPadL);
    face.addAndMakeVisible(reelPadR);

    // one entry per parameter: where it sits in the full view and in the compact view
    auto add = [this](juce::Component* c, const char* id, const juce::String& name, juce::Rectangle<int> full, int col, int row, int span, int group) {
        owned.add(c); face.addAndMakeVisible(c);
        cells.push_back({ c, name, full, { 4 + col * 149, barH + 8 + row * 168, span * 149, 164 }, group });
        byId.push_back({ id, c });
    };
    auto knob = [&](const char* id, const char* name, juce::Rectangle<int> full, int col, int row, int group) {
        add(new Knob(proc.state, id), id, name, full, col, row, 1, group);
    };
    auto sw = [&](const char* id, const char* name, Choice::Style st, juce::StringArray items,
                  juce::Rectangle<int> full, int col, int row, int group, int span = 1) {
        add(new Choice(proc.state, id, st, items), id, name, full, col, row, span, group);
    };
    const juce::StringArray onOff { "OFF", "ON" };

    // tape (dark deck, first column)
    knob("inL", "INPUT L", { 70, 800, 136, 180 }, 0, 0, 0);
    knob("inR", "INPUT R", { 206, 800, 136, 180 }, 1, 0, 0);
    sw("link", "LINK IN", Choice::lamp, { "SPLIT", "LINKED" }, { 342, 800, 136, 180 }, 2, 0, 0);
    knob("drive", "DRIVE", { 478, 800, 136, 180 }, 3, 0, 0);
    knob("bias", "BIAS", { 70, 988, 136, 180 }, 4, 0, 0);
    knob("sat", "SATURATION", { 206, 988, 136, 180 }, 5, 0, 0);
    knob("wow", "WOW & FLUTTER", { 342, 988, 136, 180 }, 8, 0, 0);
    knob("hiss", "NOISE", { 478, 988, 136, 180 }, 9, 0, 0);
    sw("satMode", "TAPE COLOR / SATURATION MODE", Choice::selector, {}, { 74, 1178, 390, 192 }, 6, 0, 0, 2);
    knob("mix", "MIX", { 478, 1182, 136, 180 }, 0, 1, 0);

    // silver plate
    sw("tapeStop", "PAUSE", Choice::lever, { "RUN", "PAUSED" }, { 70, 560, 150, 172 }, 4, 4, 0);
    sw("speed", "TAPE SPEED", Choice::selector, { "19 cm", "9.5 cm", "4.8 cm" }, { 250, 556, 300, 172 }, 1, 1, 0);
    sw("monitor", "MONITOR", Choice::lever, { "SOURCE", "TAPE" }, { 1330, 560, 160, 172 }, 2, 1, 0);
    sw("tape", "TAPE SELECT", Choice::lever, { "NORMAL", "SPECIAL" }, { 1510, 560, 160, 172 }, 3, 1, 0);
    sw("bypass", "BYPASS", Choice::lamp, { "ACTIVE", "BYPASSED" }, { 1700, 560, 160, 172 }, 7, 1, 0);

    // meters column
    knob("out", "OUTPUT L", { 1192, 1032, 136, 180 }, 4, 1, 0);
    knob("outR", "OUTPUT R", { 1430, 1032, 136, 180 }, 5, 1, 0);
    sw("outLink", "LINK OUT", Choice::lamp, { "SPLIT", "LINKED" }, { 1312, 1196, 136, 174 }, 6, 1, 0);

    // echo
    sw("echoMode", "ECHO MODE", Choice::selector, { "OFF", "DELAY", "ECHO" }, { 646, 806, 244, 180 }, 0, 2, 1);
    sw("syncDivision", "SYNC", Choice::selector, {}, { 900, 806, 260, 208 }, 1, 2, 1);
    knob("delayTimeMs", "TIME", { 638, 1022, 134, 176 }, 2, 2, 1);
    knob("feedback", "FEEDBACK", { 772, 1022, 134, 176 }, 3, 2, 1);
    knob("echoWear", "ECHO FLUTTER", { 906, 1022, 134, 176 }, 4, 2, 1);
    knob("echoMix", "ECHO MIX", { 1040, 1022, 134, 176 }, 5, 2, 1);
    knob("echoLowCut", "LOW CUT", { 706, 1198, 134, 176 }, 6, 2, 1);
    knob("echoHighCut", "HIGH CUT", { 972, 1198, 134, 176 }, 7, 2, 1);

    // tape EQ (silver plate, right)
    sw("tapeEqEnabled", "ON / OFF", Choice::lamp, onOff, { 1812, 150, 130, 170 }, 7, 3, 2);
    knob("tapeEqLow", "FROM", { 1950, 150, 132, 170 }, 8, 3, 2);
    knob("tapeEqHigh", "UP TO", { 2086, 150, 132, 170 }, 9, 3, 2);

    // profiles and listen
    sw("listen", "LISTEN / ADAPT", Choice::lamp, { "OFF", "LISTENING" }, { 1590, 800, 140, 172 }, 0, 3, 3);
    knob("adaptAmount", "AMOUNT", { 1730, 800, 136, 172 }, 1, 3, 3);
    sw("adaptLock", "LOCK", Choice::lever, { "FREE", "LOCKED" }, { 1866, 800, 140, 172 }, 2, 3, 3);
    sw("instrument", "INSTRUMENT", Choice::selector, {}, { 1588, 1004, 210, 194 }, 3, 3, 3);
    sw("style", "STYLE", Choice::selector, { "Pop", "Rock", "Jazz", "80s", "Dreamy" }, { 1808, 1004, 196, 194 }, 4, 3, 3);
    sw("drivePreset", "PRESET", Choice::selector, { "Off", "Clean Tape", "Guitar Dist." }, { 1588, 1230, 210, 96 }, 5, 3, 3);
    sw("listenMode", "LISTEN MODE", Choice::selector, {}, { 1808, 1230, 196, 96 }, 6, 3, 3);

    // reel touch
    sw("reelTouch", "REEL TOUCH", Choice::lever, onOff, { 2052, 800, 150, 136 }, 0, 4, 4);
    knob("varispeedRatio", "VARISPEED", { 2056, 940, 142, 130 }, 1, 4, 4);
    knob("pitchDriftCents", "PITCH DRIFT", { 2056, 1072, 142, 130 }, 2, 4, 4);
    knob("reelReturnMs", "RETURN", { 2056, 1204, 142, 120 }, 3, 4, 4);
    face.addAndMakeVisible(strip);

    for (auto* b : { &prev, &next, &ab, &view }) face.addAndMakeVisible(b);
    face.addAndMakeVisible(resetCounter);
    prev.onClick = [this] { stepPreset(-1); };
    next.onClick = [this] { stepPreset(1); };
    ab.onClick = [this] { switchAB(); };
    view.onClick = [this] { setCompactView(!compact); };
    resetCounter.onClick = [this] { counter = 0; };
    face.addAndMakeVisible(scale);
    scale.addItemList({ "75%", "90%", "100%", "Fit to screen" }, 1);
    scale.setTextWhenNothingSelected("Custom size");
    scale.setSelectedId((int) proc.state.state.getProperty("uiScale", 3), juce::dontSendNotification);
    scale.onChange = [this] { setScaleChoice(scale.getSelectedId()); };

    compact = (bool) proc.state.state.getProperty("uiCompact", false);
    const int saved = (int) proc.state.state.getProperty(compact ? "uiWidthCompact" : "uiWidthFull", compact ? compactBase : fullBase);
    setResizable(true, true);
    const int w = compact ? compactW : fullW, h = compact ? compactH : fullH;
    setResizeLimits(w * 2 / 5, h * 2 / 5, 2600, 2600);
    getConstrainer()->setFixedAspectRatio((double) w / h);
    layout();
    const int width = juce::jlimit(compact ? 750 : 828, 2300, saved);
    setSize(width, juce::roundToInt((double) width * h / w));
    startTimerHz(30);
}

EliyaEditor::~EliyaEditor() { stopTimer(); setLookAndFeel(nullptr); }

void EliyaEditor::layout() {
    face.setSize(compact ? compactW : fullW, compact ? compactH : fullH);
    for (auto& c : cells) {
        const auto r = compact ? c.compact : c.full;
        c.comp->setBounds(r.withTrimmedTop(compact ? 30 : 28).reduced(compact ? 4 : 0, 0));
        if (auto* s = dynamic_cast<Choice*>(c.comp)) s->setCompact(compact);
    }
    reelPadL.setVisible(!compact); reelPadR.setVisible(!compact);
    reelPadL.setBounds(325, 95, 470, 470); reelPadR.setBounds(1185, 95, 470, 470);
    strip.setBounds(compact ? juce::Rectangle<int>(4 + 5 * 149, barH + 8 + 4 * 168 + 30, 2 * 149, 130)
                            : juce::Rectangle<int>(2052, 1326, 150, 52));
    prev.setBounds(compact ? juce::Rectangle<int>(250, 12, 40, 40) : juce::Rectangle<int>(640, 10, 48, 44));
    next.setBounds(compact ? juce::Rectangle<int>(640, 12, 40, 40) : juce::Rectangle<int>(1192, 10, 48, 44));
    ab.setBounds(compact ? juce::Rectangle<int>(700, 12, 90, 40) : juce::Rectangle<int>(1270, 10, 110, 44));
    view.setBounds(compact ? juce::Rectangle<int>(1050, 12, 190, 40) : juce::Rectangle<int>(1790, 10, 190, 44));
    view.setButtonText(compact ? "FULL VIEW" : "COMPACT VIEW");
    scale.setBounds(compact ? juce::Rectangle<int>(1260, 12, 220, 40) : juce::Rectangle<int>(2000, 10, 240, 44));
    resetCounter.setBounds(292, 486, 44, 44);
    resetCounter.setVisible(!compact);
    face.repaint();
}

void EliyaEditor::resized() {
    face.setTransform(juce::AffineTransform::scale((float) getWidth() / (float) face.getWidth()));
    proc.state.state.setProperty(compact ? "uiWidthCompact" : "uiWidthFull", getWidth(), nullptr);
}

void EliyaEditor::setScaleChoice(int choice) {
    if (choice < 1 || choice > 4) return;
    const int w = compact ? compactW : fullW, h = compact ? compactH : fullH, base = compact ? compactBase : fullBase;
    double width = base * (choice == 1 ? 0.75 : choice == 2 ? 0.9 : 1.0);
    auto area = juce::Rectangle<int>(0, 0, 1920, 1040);
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) area = d->userArea;
    const double fit = juce::jmin((double) area.getWidth() - 40, (double) (area.getHeight() - 110) * w / h);   // room for the host title bar
    if (choice == 4) width = fit;
    proc.state.state.setProperty("uiScale", choice, nullptr);
    scale.setSelectedId(choice, juce::dontSendNotification);
    setSize(juce::roundToInt(width), juce::roundToInt(width * h / w));
}

void EliyaEditor::setCompactView(bool c) {
    const int choice = scale.getSelectedId();
    proc.state.state.setProperty("uiCompact", c, nullptr);
    compact = c;
    const int w = compact ? compactW : fullW, h = compact ? compactH : fullH;
    const int saved = (int) proc.state.state.getProperty(compact ? "uiWidthCompact" : "uiWidthFull", compact ? compactBase : fullBase);
    getConstrainer()->setFixedAspectRatio((double) w / h);
    setResizeLimits(w * 2 / 5, h * 2 / 5, 2600, 2600);
    layout();
    if (choice > 0) setScaleChoice(choice);
    else setSize(saved, juce::roundToInt((double) saved * h / w));
    resized();
}

void EliyaEditor::setNormal(const char* id, float v) {
    auto* q = proc.state.getParameter(id);
    q->beginChangeGesture(); q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v)); q->endChangeGesture();
}
void EliyaEditor::setPlain(const char* id, float plain) { setNormal(id, proc.state.getParameter(id)->convertTo0to1(plain)); }

void EliyaEditor::stepPreset(int delta) {
    const int i = ((int) proc.state.state.getProperty("uiPreset", 0) + delta + numPresets) % numPresets;
    const auto& pr = presets[i];
    proc.state.state.setProperty("uiPreset", i, nullptr);
    for (const char* id : { "echoMode", "drivePreset", "tapeEqEnabled", "listen", "adaptAmount", "bias", "sat", "drive", "reelTouch", "tapeStop", "bypass" })
        setPlain(id, 0);
    setPlain("link", 1); setPlain("monitor", 1); setPlain("outLink", 1);
    setPlain("inL", pr.in); setPlain("inR", pr.in); setPlain("speed", pr.speed); setPlain("tape", pr.tape);
    setPlain("out", pr.out); setPlain("outR", pr.out); setPlain("mix", pr.mix); setPlain("hiss", pr.hiss); setPlain("wow", pr.wow);
    setPlain("satMode", pr.satMode);
    face.repaint();
}

void EliyaEditor::switchAB() {
    auto& tree = proc.state.state;
    const int from = (int) tree.getProperty("uiAB", 0), to = 1 - from;
    for (auto* id : abIds) tree.setProperty("uiAB" + juce::String(from) + id, proc.state.getParameter(id)->getValue(), nullptr);
    tree.setProperty("uiAB", to, nullptr);
    for (auto* id : abIds)
        setNormal(id, (float) (double) tree.getProperty("uiAB" + juce::String(to) + id, (double) proc.state.getParameter(id)->getValue()));
    face.repaint();
}

void EliyaEditor::timerCallback() {
    const float base = 0.11f / (float) (1 << (int) param("speed"));
    const float step = base * (param("tapeStop") > 0.5f ? 0.0f : proc.reelRate.load());
    angleL += step; angleR += step * 1.22f;
    counter = std::fmod(counter + step * 0.25 + 10000.0, 10000.0);

    const bool linked = param("link") > 0.5f, outsLinked = param("outLink") > 0.5f;
    const bool echoOn = param("echoMode") > 0.5f, eq = param("tapeEqEnabled") > 0.5f, touch = param("reelTouch") > 0.5f;
    const bool synced = param("syncDivision") > 0.5f;
    for (auto& [id, comp] : byId) {                        // dim what has no effect right now
        bool idle = false;
        if (id == "inR") { comp->setEnabled(!linked); idle = linked; }
        if (id == "outR") { comp->setEnabled(!outsLinked); idle = outsLinked; }
        if (id == "syncDivision" || id == "feedback" || id == "echoWear" || id == "echoMix" || id == "echoLowCut" || id == "echoHighCut") idle = !echoOn;
        if (id == "delayTimeMs") idle = !echoOn || synced;
        if (id == "tapeEqLow" || id == "tapeEqHigh") idle = !eq;
        if (id == "varispeedRatio" || id == "pitchDriftCents") idle = !touch;
        comp->setAlpha(idle ? 0.45f : 1.0f);
    }
    reelPadL.repaint(); reelPadR.repaint();
    face.repaint();
}

void EliyaEditor::paintMeter(juce::Graphics& g, juce::Rectangle<float> r, float db, const juce::String& name) {
    g.setColour(juce::Colour(0xff0e0e0f)); g.fillRoundedRectangle(r.expanded(7), 8.0f);
    g.setGradientFill({ juce::Colour(0xfffff1c6), r.getCentreX(), r.getBottom(), juce::Colour(0xffdfc595), r.getX(), r.getY(), true });
    g.fillRect(r);
    const float R = r.getWidth() * 0.46f;
    const juce::Point<float> pivot { r.getCentreX(), r.getBottom() - r.getHeight() * 0.08f };
    auto angleFor = [](float v) {
        const float n = juce::jlimit(0.0f, 1.0f, (juce::Decibels::decibelsToGain(v) - 0.1f) / (1.4125f - 0.1f));
        return juce::jmap(n, -0.85f, 0.85f);
    };
    juce::Path arc, hot;
    arc.addCentredArc(pivot.x, pivot.y, R, R, 0, angleFor(-20), angleFor(0), true);
    hot.addCentredArc(pivot.x, pivot.y, R, R, 0, angleFor(0), angleFor(3), true);
    g.setColour(ink); g.strokePath(arc, juce::PathStrokeType(2.0f));
    g.setColour(juce::Colour(0xffb3261c)); g.strokePath(hot, juce::PathStrokeType(6.0f));
    g.setFont(font(r.getWidth() * 0.085f));
    for (int v : { -20, -10, -5, 0, 3 }) {
        const float a = angleFor((float) v);
        g.setColour(v > 0 ? juce::Colour(0xffb3261c) : ink);
        g.drawLine({ pivot.getPointOnCircumference(R, a), pivot.getPointOnCircumference(R * 1.09f, a) }, 2.0f);
        g.drawText((v > 0 ? "+" : "") + juce::String(v), juce::Rectangle<float>(40, 20).withCentre(pivot.getPointOnCircumference(R * 1.24f, a)), juce::Justification::centred);
    }
    g.setColour(ink); g.setFont(font(r.getWidth() * 0.1f, true));
    g.drawText(name, r.withTrimmedTop(r.getHeight() * 0.56f).withHeight(24), juce::Justification::centred);
    g.drawLine({ pivot, pivot.getPointOnCircumference(R * 1.13f, angleFor(db)) }, 2.5f);
    g.fillEllipse(juce::Rectangle<float>(16, 16).withCentre(pivot));
}

void EliyaEditor::paintEqGraph(juce::Graphics& g, juce::Rectangle<float> r) {
    g.setColour(juce::Colour(0xff0e0e0f)); g.fillRoundedRectangle(r, 6.0f);
    auto x = [&](double f) { return r.getX() + r.getWidth() * (float) (std::log(f / 20.0) / std::log(1000.0)); };
    const bool on = param("tapeEqEnabled") > 0.5f;
    const float lo = on ? x(param("tapeEqLow")) : r.getX(), hi = on ? x(juce::jmax(param("tapeEqHigh"), param("tapeEqLow") * 1.5f)) : r.getRight();
    g.setColour(gold.withAlpha(on ? 0.45f : 0.2f)); g.fillRect(juce::Rectangle<float>(lo, r.getY() + 10, hi - lo, r.getHeight() - 34));
    g.setColour(cream.withAlpha(0.7f)); g.setFont(font(17.0f));
    for (auto f : { 100.0, 1000.0, 10000.0 }) {
        g.drawVerticalLine((int) x(f), r.getY() + 6, r.getBottom() - 22);
        g.drawText(f < 1000 ? juce::String((int) f) : juce::String((int) f / 1000) + "k", juce::Rectangle<float>(50, 18).withCentre({ x(f), r.getBottom() - 11 }), juce::Justification::centred);
    }
    g.setColour(juce::Colour(0xffffd27d)); g.setFont(font(18.0f, true));
    g.drawText("SATURATED BAND", r.withTrimmedTop(12).withHeight(22), juce::Justification::centred);
}

void EliyaEditor::paintStatus(juce::Graphics& g, juce::Rectangle<int> r) {
    const auto a = proc.adaptParams();
    juce::String s = "Pick instrument and style, press LISTEN while audio plays";
    if (a.lock) s = "Locked: Listen will not change anything";
    else if (proc.applying()) s = "Setting input, drive, saturation, bias, output";
    else if (a.listen) s = a.continuous ? "Listening continuously" : "Listening " + juce::String((int) (proc.analyzer().progress() * 100)) + "% (play audio)";
    else if (proc.analyzer().get().valid) s = "Done. Input measured " + juce::String(proc.analyzer().get().rmsDb, 1) + " dB";
    g.setColour(cream); g.setFont(font(20.0f));
    g.drawFittedText(s, r, juce::Justification::centred, 3);
}

void EliyaEditor::paintFace(juce::Graphics& g) {
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.fillAll(juce::Colour(0xff19191a));
    if (compact) paintCompact(g); else paintFull(g);

    // top bar, shared
    const int w = face.getWidth();
    g.setColour(juce::Colour(0xff111112)); g.fillRect(0, 0, w, barH);
    g.setColour(cream); g.setFont(font(compact ? 30.0f : 38.0f, true));
    g.drawText("ELIYA 377", 22, 0, 260, barH, juce::Justification::centredLeft);
    const auto name = compact ? juce::Rectangle<int>(296, 12, 338, 40) : juce::Rectangle<int>(700, 10, 480, 44);
    g.setColour(juce::Colour(0xff222224)); g.fillRoundedRectangle(name.toFloat(), 6.0f);
    g.setColour(cream); g.setFont(font(23.0f));
    g.drawText(presets[juce::jlimit(0, numPresets - 1, (int) proc.state.state.getProperty("uiPreset", 0))].name, name, juce::Justification::centred);
    g.setColour(gold); g.setFont(font(22.0f, true));
    g.drawText((int) proc.state.state.getProperty("uiAB", 0) ? "B" : "A", compact ? 796 : 1390, 0, 40, barH, juce::Justification::centredLeft);
}

void EliyaEditor::paintFull(juce::Graphics& g) {
    g.drawImageAt(brushed, 0, barH + 10);
    g.setColour(juce::Colour(0xff222223)); g.fillRect(0, 740, fullW, fullH - 740);
    g.setColour(juce::Colour(0xffb9b7b2)); g.fillRect(0, 736, fullW, 7);
    for (int x : { 0, fullW - 46 }) g.drawImage(wood, x, barH, 46, fullH - barH, 0, 0, wood.getWidth(), wood.getHeight());
    {
        juce::Graphics::ScopedSaveState save(g);
        g.addTransform(juce::AffineTransform::rotation(juce::MathConstants<float>::halfPi));      // grain runs sideways on the rails
        g.drawImage(wood, barH, -fullW, 20, fullW, 0, 0, wood.getWidth(), wood.getHeight());
        g.drawImage(wood, fullH - 20, -fullW, 20, fullW, 0, 0, wood.getWidth(), wood.getHeight());
    }
    auto screw = [&g](float x, float y) {
        g.setGradientFill({ juce::Colour(0xffeeede8), x - 12, y - 12, juce::Colour(0xff66645f), x + 12, y + 12, false });
        g.fillEllipse(x - 14, y - 14, 28, 28);
        g.setColour(ink); g.drawLine(x - 7, y - 7, x + 7, y + 7, 3.5f); g.drawLine(x - 7, y + 7, x + 7, y - 7, 3.5f);
    };
    screw(80, 118); screw(990, 118); screw(1750, 118); screw(2220, 708); screw(80, 765); screw(2220, 765);

    // tape path, reels, head cover
    g.setColour(juce::Colour(0xff6a4434));
    g.drawLine(470, 480, 668, 640, 5.0f); g.drawLine(1520, 470, 1312, 640, 5.0f);
    auto reel = [&](const juce::Image& img, float cx, float angle) {
        const float s = 470.0f / (float) img.getWidth(), half = (float) img.getWidth() / 2.0f;
        g.drawImageTransformed(img, juce::AffineTransform::rotation(angle, half, half).scaled(s).translated(cx - half * s, 330 - half * s));
    };
    reel(reelL, 560, angleL); reel(reelR, 1420, angleR);
    for (float x : { 668.0f, 1312.0f }) Look::cap(g, { x, 642.0f }, 40.0f, 0.0f);
    const juce::Rectangle<float> head(716, 590, 548, 136);
    g.setColour(juce::Colour(0xffe4e2dd)); g.fillRoundedRectangle(head.expanded(9), 14.0f);
    g.setGradientFill({ juce::Colour(0xff39393b), 716, 590, juce::Colour(0xff121213), 716, 726, false });
    g.fillRoundedRectangle(head, 10.0f);
    g.setColour(cream); g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultSerifFontName(), 58.0f, juce::Font::bold)));
    g.drawText("ELIYA 377", head.withHeight(76).translated(0, 10), juce::Justification::centred);
    g.setFont(font(22.0f)); g.drawText("THREE HEAD STEREO TAPE MACHINE & ECHO", head.withTrimmedTop(86).withHeight(30), juce::Justification::centred);

    // counter
    const int n = (int) counter;
    g.setColour(juce::Colour(0xff1c1c1d)); g.fillRoundedRectangle(74, 470, 276, 76, 8.0f);
    for (int i = 0, div = 1000; i < 4; ++i, div /= 10) {
        const juce::Rectangle<float> cell(90 + 47.0f * (float) i, 482, 42, 52);
        g.setColour(juce::Colour(0xff050505)); g.fillRect(cell);
        g.setColour(cream); g.setFont(font(44.0f));
        g.drawText(juce::String((n / div) % 10), cell, juce::Justification::centred);
    }

    // section boxes
    auto section = [&](juce::Rectangle<int> r, const char* title, bool light) {
        g.setColour(light ? juce::Colour(0xff26262a) : juce::Colour(0xff29292b)); g.fillRoundedRectangle(r.toFloat(), 12.0f);
        g.setColour(light ? juce::Colour(0xff5b5953) : juce::Colour(0xff6a6760)); g.drawRoundedRectangle(r.toFloat(), 12.0f, 2.0f);
        g.setColour(gold); g.setFont(font(23.0f, true));
        g.drawText(title, r.withY(r.getY() + 2).withHeight(26), juce::Justification::centred);
    };
    section({ 62, 770, 562, 610 }, "TAPE", false);
    section({ 632, 770, 544, 610 }, "TAPE DELAY / ECHO", false);
    section({ 1584, 770, 428, 610 }, "ADAPTIVE PROFILES & LISTEN", false);
    section({ 2022, 770, 210, 610 }, "REEL", false);
    section({ 1796, 108, 434, 420 }, "TAPE EQ (BAND SPLIT)", true);
    g.setColour(juce::Colour(0xe6222224)); g.fillRoundedRectangle(250, 586, 306, 144, 10.0f);   // backing for the speed list
    paintEqGraph(g, { 1814, 334, 398, 178 });
    paintMeter(g, { 1200, 800, 174, 180 }, proc.vuL.load(), "L");
    paintMeter(g, { 1388, 800, 174, 180 }, proc.vuR.load(), "R");
    paintStatus(g, { 1592, 1328, 412, 50 });

    for (auto& c : cells) {                                  // control names
        const auto r = c.full.withHeight(28);
        const bool silver = c.full.getY() < 740 && c.group != 2;
        g.setColour(silver ? ink : cream); g.setFont(font(c.name.length() > 14 ? 18.0f : 21.0f, true));
        g.drawFittedText(c.name, r, juce::Justification::centred, 1, 0.75f);
    }
}

void EliyaEditor::paintCompact(juce::Graphics& g) {
    static const juce::uint32 tint[5] = { 0xff2b2b2d, 0xff2a2f33, 0xff33302a, 0xff2c322c, 0xff322c31 };
    for (auto& c : cells) {
        const auto r = c.compact.reduced(3, 2);
        g.setColour(juce::Colour(tint[c.group])); g.fillRoundedRectangle(r.toFloat(), 9.0f);
        g.setColour(c.group == 0 ? cream : c.group == 2 ? gold : juce::Colour(0xffcfe3d6));
        static const char* const prefix[5] = { "", "ECHO ", "EQ ", "", "" };
        const juce::String title = c.group == 1 && c.name.startsWith("ECHO") ? c.name : juce::String(prefix[c.group]) + c.name;
        g.setFont(font(19.0f, true));
        g.drawFittedText(title, r.withHeight(28), juce::Justification::centred, 1, 0.7f);
    }
    const int y = barH + 8 + 4 * 168;
    g.setColour(cream); g.setFont(font(19.0f, true));
    g.drawText("SCRATCH / NUDGE", 4 + 5 * 149, y, 298, 30, juce::Justification::centred);
    paintMeter(g, { 8.0f * 149 + 16, barH + 8 + 168.0f + 30, 122, 118 }, proc.vuL.load(), "L");
    paintMeter(g, { 9.0f * 149 + 16, barH + 8 + 168.0f + 30, 122, 118 }, proc.vuR.load(), "R");
    paintStatus(g, { 4 + 7 * 149, y + 20, 3 * 149, 130 });
}
