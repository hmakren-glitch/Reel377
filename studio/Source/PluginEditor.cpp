#include "PluginEditor.h"
#include "BinaryData.h"

using namespace ui;

bool ui::Scratch::on() const { return proc.state.getRawParameterValue("reelTouch")->load() > 0.5f; }
juce::RangedAudioParameter* ui::Scratch::ratio() const { return proc.state.getParameter("varispeedRatio"); }

namespace {
constexpr int fullW = 2576, fullH = 1449, compactW = 1500, compactH = 912, barH = 70;
constexpr int fullBase = 1500, compactBase = 1200;       // window width at 100 %
const char* const abIds[] = { "inL", "inR", "link", "speed", "tape", "monitor", "out", "mix", "hiss", "wow", "bias", "sat", "outR", "outLink",
    "echoMode", "delayTimeMs", "syncDivision", "feedback", "echoWear", "echoMix", "echoLowCut", "echoHighCut",
    "tapeEqEnabled", "tapeEqLow", "tapeEqHigh", "instrument", "style", "drivePreset", "adaptAmount", "satMode", "drive", "machine", "lowMid", "msMode" };
}

EliyaEditor::EliyaEditor(EliyaProcessor& p)
    : AudioProcessorEditor(p), proc(p), reelPadL(p, true), reelPadR(p, true), strip(p, false) {
    setLookAndFeel(&look);
    plate = juce::ImageCache::getFromMemory(BinaryData::plate_jpg, BinaryData::plate_jpgSize);
    look.knob = juce::ImageCache::getFromMemory(BinaryData::knob_png, BinaryData::knob_pngSize);
    reelL = juce::ImageCache::getFromMemory(BinaryData::reel_l_png, BinaryData::reel_l_pngSize);
    reelR = juce::ImageCache::getFromMemory(BinaryData::reel_r_png, BinaryData::reel_r_pngSize);

    addAndMakeVisible(face);
    face.addAndMakeVisible(reelPadL);
    face.addAndMakeVisible(reelPadR);

    // one entry per parameter: where it sits in the full view and in the compact view
    auto add = [this](juce::Component* c, const char* id, const juce::String& name, juce::Rectangle<int> full, int col, int row, int span, int group) {
        owned.add(c); face.addAndMakeVisible(c);
        cells.push_back({ c, id, name, full, { 4 + col * 149, barH + 2 + row * 168, span * 149, 164 }, group });
    };
    // knob centre, radius and value line, as measured on the reference picture
    auto knob = [&](const char* id, const char* name, float x, float y, float r, float valueY, int col, int row, int group) {
        auto* k = new Knob(proc.state, id);
        const int textH = r < 35 ? 26 : 32;
        const float half = valueY - y - (float) textH * 0.5f;
        k->getProperties().set("fullR", r);
        k->getProperties().set("textH", textH);
        add(k, id, name, juce::Rectangle<float>(x - 70, y - half, 140, 2 * half + (float) textH).toNearestInt(), col, row, 1, group);
    };
    const juce::StringArray onOff { "OFF", "ON" };
    auto lamp = [&](const char* id, const char* name, juce::StringArray items, float x, float y, int col, int row, int group) {
        auto* c = new Choice(proc.state, id, Choice::lamp, items);
        c->art.knob = { x, y };
        add(c, id, name, c->fullBounds(), col, row, 1, group);
    };
    auto lever = [&](const char* id, const char* name, juce::StringArray items, juce::Point<float> centre,
                     juce::Point<float> top, juce::Point<float> bottom, int upValue, bool silver, int col, int row, int group) {
        auto* c = new Choice(proc.state, id, Choice::lever, items);
        c->art.knob = centre; c->art.first = top; c->art.second = bottom; c->art.upValue = upValue; c->art.silver = silver;
        add(c, id, name, c->fullBounds(), col, row, 1, group);
    };
    auto pick = [&](const char* id, const char* name, juce::StringArray items, juce::Point<float> centre, float r,
                    juce::Rectangle<float> list, bool silver, int col, int row, int span, int group) {
        auto* c = new Choice(proc.state, id, Choice::selector, items);
        c->art.knob = centre; c->art.radius = r; c->art.list = list; c->art.silver = silver;
        add(c, id, name, c->fullBounds(), col, row, span, group);
    };

    // tape
    knob("inL", "INPUT L", 153, 955, 46, 1019, 0, 0, 0);
    knob("inR", "INPUT R", 305, 955, 46, 1019, 1, 0, 0);
    lamp("link", "LINK IN", { "SPLIT", "LINKED" }, 458, 954, 2, 0, 0);
    knob("drive", "DRIVE", 609, 955, 46, 1019, 3, 0, 0);
    knob("bias", "BIAS", 153, 1133, 46, 1198, 4, 0, 0);
    knob("sat", "SATURATION", 305, 1133, 46, 1198, 5, 0, 0);
    knob("wow", "WOW & FLUTTER", 458, 1133, 46, 1198, 8, 0, 0);
    knob("hiss", "NOISE", 609, 1133, 46, 1198, 9, 0, 0);
    pick("satMode", "TAPE COLOR / SATURATION MODE", {}, { 172, 1331 }, 55, { 258, 1255, 262, 156 }, false, 6, 0, 2, 0);
    knob("mix", "MIX", 609, 1321, 46, 1387, 0, 1, 0);
    // silver plate
    lever("tapeStop", "PAUSE", { "RUN", "PAUSE" }, { 158, 716 }, { 232, 684 }, { 232, 748 }, 0, true, 4, 4, 0);
    pick("speed", "TAPE SPEED", { "19 cm", "9.5 cm", "4.8 cm" }, { 348, 712 }, 51, { 410, 650, 100, 126 }, true, 1, 1, 1, 0);
    lever("monitor", "MONITOR", { "SOURCE", "TAPE" }, { 1578, 702 }, { 1650, 671 }, { 1650, 735 }, 1, true, 2, 1, 0);
    lever("tape", "TAPE SELECT", { "NORMAL", "SPECIAL" }, { 1778, 710 }, { 1856, 671 }, { 1856, 736 }, 0, true, 3, 1, 0);
    lamp("bypass", "BYPASS", { "ACTIVE", "BYPASSED" }, 1991, 703, 7, 1, 0);
    // new: tape machine and low-mid drive, between the reels
    pick("machine", "TAPE MACHINE", {}, { 962, 318 }, 36, { 1012, 238, 282, 160 }, false, 8, 2, 1, 0);
    knob("lowMid", "LOW-MID DRIVE", 1105, 516, 44, 580, 9, 2, 0);
    // outputs
    knob("out", "OUTPUT L", 1410, 1178, 46, 1246, 4, 1, 0);
    knob("outR", "OUTPUT R", 1675, 1178, 46, 1246, 5, 1, 0);
    lamp("outLink", "LINK OUT", { "SPLIT", "LINKED" }, 1542, 1175, 6, 1, 0);
    {   // 2.3: loudness match and mid/side, under the right meter
        auto* ag = new Choice(proc.state, "autoGain", Choice::lamp, { "OFF", "MATCHING" });
        ag->art.knob = { 1408, 1355 }; ag->art.inside = "ACTIVE";
        add(ag, "autoGain", "AUTO GAIN", ag->fullBounds(), 5, 4, 1, 0);
        auto* ms = new Choice(proc.state, "msMode", Choice::toggle3, { "STEREO", "MID", "SIDE" });
        ms->art.knob = { 1558, 1355 };
        add(ms, "msMode", "M/S MODE", ms->fullBounds(), 6, 4, 1, 0);
    }
    // echo
    pick("echoMode", "ECHO MODE", { "OFF", "DELAY", "ECHO" }, { 778, 971 }, 44, { 832, 895, 162, 144 }, false, 0, 2, 1, 1);
    pick("syncDivision", "SYNC", {}, { 1066, 983 }, 44, { 1124, 896, 172, 168 }, false, 1, 2, 1, 1);
    knob("delayTimeMs", "TIME", 788, 1165, 45, 1230, 2, 2, 1);
    knob("feedback", "FEEDBACK", 937, 1165, 45, 1230, 3, 2, 1);
    knob("echoWear", "ECHO FLUTTER", 1088, 1165, 45, 1230, 4, 2, 1);
    knob("echoMix", "ECHO MIX", 1239, 1165, 45, 1230, 5, 2, 1);
    knob("echoLowCut", "LOW CUT", 863, 1334, 45, 1398, 6, 2, 1);
    knob("echoHighCut", "HIGH CUT", 1162, 1334, 45, 1398, 7, 2, 1);
    // tape EQ
    lamp("tapeEqEnabled", "ON / OFF", onOff, 2100, 262, 7, 3, 2);
    knob("tapeEqLow", "FROM", 2257, 262, 47, 328, 8, 3, 2);
    knob("tapeEqHigh", "UP TO", 2409, 262, 47, 328, 9, 3, 2);
    // profiles and listen
    lamp("listen", "LISTEN / ADAPT", { "OFF", "LISTENING" }, 1860, 954, 0, 3, 3);
    knob("adaptAmount", "AMOUNT", 2013, 955, 46, 1020, 1, 3, 3);
    lever("adaptLock", "LOCK", { "FREE", "LOCKED" }, { 2168, 954 }, { 2168, 906 }, { 2168, 1004 }, 0, false, 2, 3, 3);
    pick("instrument", "INSTRUMENT", {}, { 1824, 1166 }, 36, { 1870, 1089, 158, 154 }, false, 3, 3, 1, 3);
    pick("style", "STYLE", { "Pop", "Rock", "Jazz", "80s", "Dreamy" }, { 2068, 1166 }, 36, { 2106, 1089, 130, 130 }, false, 4, 3, 1, 3);
    pick("drivePreset", "PRESET", { "Off", "Clean Tape", "Guitar Dist" }, { 1824, 1338 }, 24, { 1870, 1301, 158, 78 }, false, 5, 3, 1, 3);
    pick("listenMode", "LISTEN MODE", {}, { 2068, 1338 }, 24, { 2110, 1306, 128, 60 }, false, 6, 3, 1, 3);
    // reel touch
    lever("reelTouch", "REEL TOUCH", onOff, { 2382, 940 }, { 2382, 899 }, { 2382, 982 }, 1, false, 0, 4, 4);
    knob("varispeedRatio", "VARISPEED", 2382, 1060, 28, 1104, 1, 4, 4);
    knob("pitchDriftCents", "PITCH DRIFT", 2382, 1183, 28, 1228, 2, 4, 4);
    knob("reelReturnMs", "RETURN", 2382, 1310, 28, 1354, 3, 4, 4);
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
    const int width = juce::jlimit(compact ? 750 : 1000, 2576, saved);
    setSize(width, juce::roundToInt((double) width * h / w));
    startTimerHz(30);
}

EliyaEditor::~EliyaEditor() { stopTimer(); setLookAndFeel(nullptr); }

void EliyaEditor::layout() {
    face.setSize(compact ? compactW : fullW, compact ? compactH : fullH);
    for (auto& c : cells) {
        auto* choice = dynamic_cast<Choice*>(c.comp);
        if (choice != nullptr) choice->setCompact(compact);
        if (auto* k = dynamic_cast<Knob*>(c.comp)) {
            k->getProperties().set("r", compact ? 0.0f : (float) k->getProperties()["fullR"]);
            k->setTextHeight(compact ? 0 : (int) k->getProperties()["textH"]);
        }
        c.comp->setBounds(compact ? c.compact.withTrimmedTop(30).reduced(4, 0) : c.full);
    }
    reelPadL.setVisible(!compact); reelPadR.setVisible(!compact);
    reelPadL.setBounds(369, 105, 504, 504); reelPadR.setBounds(1336, 105, 504, 504);
    strip.setBounds(compact ? juce::Rectangle<int>(4 + 7 * 149, barH + 2 + 4 * 168 + 30, 2 * 149, 130)
                            : juce::Rectangle<int>(2280, 1363, 206, 34));
    auto place = [this](juce::Component& c, juce::Rectangle<int> small, juce::Rectangle<int> big) { c.setBounds(compact ? small : big); };
    place(prev, { 250, 14, 40, 42 }, { 716, 13, 54, 45 });
    place(next, { 640, 14, 40, 42 }, { 1334, 13, 54, 45 });
    place(ab, { 700, 14, 90, 42 }, { 1421, 13, 121, 45 });
    place(view, { 1050, 14, 190, 42 }, { 2004, 13, 212, 45 });
    view.setButtonText(compact ? "FULL VIEW" : "COMPACT VIEW");
    place(scale, { 1260, 14, 220, 42 }, { 2238, 13, 180, 45 });
    resetCounter.setBounds(326, 527, 48, 48);
    resetCounter.setVisible(!compact);
    resetCounter.setAlpha(0.01f);                      // the button itself is part of the picture
    lastLook.clear();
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
    const int count = (int) factory::presets().size();
    setPlain("factoryPreset", (float) (((int) param("factoryPreset") + delta + count) % count));   // the processor applies it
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
    const float base = 0.08f / (float) (1 << (int) param("speed"));
    const float step = base * (param("tapeStop") > 0.5f ? 0.0f : proc.reelRate.load());
    angleL += step; angleR += step * 1.22f;
    counter = std::fmod(counter + step * 0.25 + 10000.0, 10000.0);
    needleL += 0.35f * (juce::jmax(-40.0f, proc.vuL.load()) - needleL);      // smooth between audio blocks
    needleR += 0.35f * (juce::jmax(-40.0f, proc.vuR.load()) - needleR);

    const bool linked = param("link") > 0.5f, outsLinked = param("outLink") > 0.5f;
    const bool echoOn = param("echoMode") > 0.5f, eq = param("tapeEqEnabled") > 0.5f, touch = param("reelTouch") > 0.5f;
    const bool synced = param("syncDivision") > 0.5f;
    for (auto& c : cells) {                                // dim what has no effect right now
        const auto& id = c.id;
        bool idle = false;
        if (id == "inR") { c.comp->setEnabled(!linked); idle = linked; }
        if (id == "outR") { c.comp->setEnabled(!outsLinked); idle = outsLinked; }
        if (id == "syncDivision" || id == "feedback" || id == "echoWear" || id == "echoMix" || id == "echoLowCut" || id == "echoHighCut") idle = !echoOn;
        if (id == "delayTimeMs") idle = !echoOn || synced;
        if (id == "tapeEqLow" || id == "tapeEqHigh") idle = !eq;
        if (id == "varispeedRatio" || id == "pitchDriftCents") idle = !touch;
        c.comp->setAlpha(idle ? 0.5f : 1.0f);
    }

    // repaint only what moves: the plate is large
    const juce::String look_ = juce::String(param("tapeEqEnabled")) + juce::String(param("tapeEqLow")) + juce::String(param("tapeEqHigh"))
        + juce::String((int) param("factoryPreset")) + juce::String((int) proc.state.state.getProperty("uiAB", 0))
        + juce::String((int) touch);
    const bool glow = !proc.changed.isEmpty() && juce::Time::getMillisecondCounter() - proc.changedAt < 2500;
    if (look_ != lastLook || glow || glowing) { lastLook = look_; glowing = glow; face.repaint(); reelPadL.repaint(); reelPadR.repaint(); return; }
    if (compact) {
        face.repaint(8 * 149, barH + 168, 298, 170);
        face.repaint(7 * 149, barH + 4 * 168, 460, 168);
    } else {
        if (step != 0.0f) { face.repaint(365, 100, 512, 590); face.repaint(1332, 100, 512, 590); face.repaint(110, 515, 200, 70); }
        face.repaint(1330, 825, 432, 260);
        face.repaint(1779, 1384, 470, 34);
    }
}

void EliyaEditor::paintMeter(juce::Graphics& g, juce::Rectangle<float> r, float db, const juce::String& name) {
    const float w = r.getWidth(), h = r.getHeight();
    g.setColour(juce::Colour(0xff0e0e0f)); g.fillRoundedRectangle(r.expanded(6), 9.0f);
    g.setGradientFill({ juce::Colour(0xfffff3cd), r.getCentreX(), r.getBottom() - h * 0.12f, juce::Colour(0xffd6ad72), r.getX(), r.getY(), true });
    g.fillRoundedRectangle(r, 5.0f);                                     // warm lamp behind the scale
    const juce::Point<float> pivot { r.getCentreX(), r.getBottom() - h * 0.09f };
    const float R = juce::jmin(h * 0.60f, w * 0.52f);
    auto angleFor = [](float v) {                                        // linear in voltage, like a VU movement
        const float n = juce::jlimit(-0.03f, 1.03f, (juce::Decibels::decibelsToGain(v) - 0.1f) / (1.4125f - 0.1f));
        return juce::jmap(n, -0.78f, 0.78f);
    };
    juce::Path arc, hot;
    arc.addCentredArc(pivot.x, pivot.y, R, R, 0, angleFor(-20), angleFor(0), true);
    hot.addCentredArc(pivot.x, pivot.y, R + 3, R + 3, 0, angleFor(0), angleFor(3), true);
    g.setColour(ink); g.strokePath(arc, juce::PathStrokeType(2.0f));
    g.setColour(juce::Colour(0xffb3261c)); g.strokePath(hot, juce::PathStrokeType(8.0f));
    g.setFont(font(juce::jmax(11.0f, w * 0.076f), true));
    for (int v : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 }) {
        const float a = angleFor((float) v);
        g.setColour(v > 0 ? juce::Colour(0xffb3261c) : ink);
        g.drawLine({ pivot.getPointOnCircumference(R, a), pivot.getPointOnCircumference(R * 1.11f, a) }, v == 0 ? 3.0f : 1.8f);
        const bool label = w > 150 ? (v != -2 && v != 1) : (v == -20 || v == -10 || v == -5 || v == 0 || v == 3);
        if (!label) continue;
        const float out = (v == -1 || v == 2) ? 1.34f : 1.23f;
        g.drawText(juce::String(std::abs(v)), juce::Rectangle<float>(36, 20).withCentre(pivot.getPointOnCircumference(R * out, a)), juce::Justification::centred);
    }
    g.setColour(ink); g.setFont(font(w * 0.13f, true));
    g.drawText("VU", r.withTrimmedTop(h * 0.52f).withHeight(h * 0.14f), juce::Justification::centred);
    g.setFont(font(w * 0.085f, true));
    g.drawText("LEVEL " + name, r.withTrimmedTop(h * 0.67f).withHeight(h * 0.12f), juce::Justification::centred);
    const auto tip = pivot.getPointOnCircumference(R * 1.16f, angleFor(db));
    g.setColour(juce::Colours::black.withAlpha(0.22f)); g.drawLine({ pivot.translated(5, 4), tip.translated(5, 4) }, 2.6f);
    g.setColour(juce::Colour(0xff151515)); g.drawLine({ pivot, tip }, 2.4f);
    g.fillEllipse(juce::Rectangle<float>(w * 0.13f, w * 0.13f).withCentre(pivot));
    g.setGradientFill({ juce::Colours::black.withAlpha(0.25f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + h * 0.14f, false });
    g.fillRect(r.withHeight(h * 0.14f));                                 // bezel shadow
}

void EliyaEditor::paintEqGraph(juce::Graphics& g, juce::Rectangle<float> r) {
    g.setColour(juce::Colour(0xff121011)); g.fillRoundedRectangle(r, 8.0f);
    auto x = [&](double f) { return r.getX() + r.getWidth() * (float) (std::log(f / 20.0) / std::log(1000.0)); };
    const bool on = param("tapeEqEnabled") > 0.5f;
    const float lo = on ? x(param("tapeEqLow")) : r.getX(), hi = on ? x(juce::jmax(param("tapeEqHigh"), param("tapeEqLow") * 1.5f)) : r.getRight();
    g.setColour(gold.withAlpha(on ? 0.45f : 0.16f)); g.fillRect(juce::Rectangle<float>(lo, r.getY() + 44, hi - lo, r.getHeight() - 78));
    g.setColour(gold.withAlpha(0.28f));
    for (double d : { 30.0, 40.0, 50.0, 70.0, 200.0, 300.0, 500.0, 700.0, 2000.0, 3000.0, 5000.0, 7000.0, 15000.0 }) g.drawVerticalLine((int) x(d), r.getY() + 44, r.getBottom() - 34);
    g.setColour(cream.withAlpha(0.8f)); g.setFont(font(19.0f));
    for (auto f : { 100.0, 1000.0, 10000.0 }) {
        g.drawVerticalLine((int) x(f), r.getY() + 44, r.getBottom() - 30);
        g.drawText(f < 1000 ? juce::String((int) f) : juce::String((int) f / 1000) + "k", juce::Rectangle<float>(60, 22).withCentre({ x(f), r.getBottom() - 16 }), juce::Justification::centred);
    }
    g.setColour(juce::Colour(0xffffb54d)); g.setFont(font(23.0f, true));
    g.drawText("SATURATED BAND", r.withTrimmedTop(12).withHeight(28), juce::Justification::centred);
}

void EliyaEditor::paintStatus(juce::Graphics& g, juce::Rectangle<int> r) {
    const auto a = proc.adaptParams();
    juce::String s = "Pick instrument and style, press LISTEN while audio plays";
    if (a.lock) s = "Locked: Listen will not change anything";
    else if (proc.applying()) s = "Turning the tape controls to match...";
    else if (a.listen) s = a.continuous ? "Listening continuously" : "Listening " + juce::String((int) (proc.analyzer().progress() * 100)) + "% (play audio)";
    else if (proc.analyzer().get().valid) s = "Done. Input measured " + juce::String(proc.analyzer().get().rmsDb, 1) + " dB";
    g.setColour(cream); g.setFont(font(21.0f));
    g.drawFittedText(s, r, juce::Justification::centred, compact ? 5 : 3, 0.75f);
}

// A gold ring around every control Listen just moved.
void EliyaEditor::paintHighlights(juce::Graphics& g) {
    const auto age = juce::Time::getMillisecondCounter() - proc.changedAt;
    if (proc.changed.isEmpty() || age >= 2500) return;
    const float a = juce::jlimit(0.0f, 1.0f, (2500.0f - (float) age) / 700.0f);
    for (auto& c : cells) {
        if (!proc.changed.contains(c.id)) continue;
        auto r = c.comp->getBounds().toFloat();
        if (!compact) {
            if (dynamic_cast<Knob*>(c.comp) != nullptr) r = r.withHeight(r.getHeight() - (float) (int) c.comp->getProperties()["textH"]).withSizeKeepingCentre(118, 118);
        }
        g.setColour(gold.withAlpha(0.35f * a)); g.fillRoundedRectangle(r.expanded(6), 18.0f);
        g.setColour(gold.withAlpha(a)); g.drawRoundedRectangle(r.expanded(6), 18.0f, 4.0f);
    }
}

void EliyaEditor::paintFace(juce::Graphics& g) {
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    if (compact) paintCompact(g); else paintFull(g);
    paintHighlights(g);
    g.setColour(gold); g.setFont(font(26.0f, true));
    g.drawText((int) proc.state.state.getProperty("uiAB", 0) ? "B" : "A", compact ? juce::Rectangle<int>(798, 14, 40, 42) : juce::Rectangle<int>(1556, 13, 40, 45), juce::Justification::centredLeft);
    const auto name = compact ? juce::Rectangle<int>(296, 14, 338, 42) : juce::Rectangle<int>(785, 13, 534, 45);
    g.setColour(juce::Colour(0xff232325)); g.fillRoundedRectangle(name.toFloat(), 7.0f);
    g.setColour(cream); g.setFont(font(25.0f));
    g.drawText(factory::presets()[(size_t) juce::jlimit(0, (int) factory::presets().size() - 1, (int) param("factoryPreset"))].name, name, juce::Justification::centred);
}

void EliyaEditor::paintFull(juce::Graphics& g) {
    g.drawImageAt(plate, 0, 0);

    // tape path and reels
    g.setColour(juce::Colour(0xff6a4434));
    g.drawLine(790, 545, 730, 672, 5.0f); g.drawLine(1420, 545, 1484, 672, 5.0f);
    auto reel = [&](const juce::Image& img, float cx, float angle) {
        const float s = 506.0f / (float) img.getWidth(), half = (float) img.getWidth() / 2.0f;
        g.setColour(juce::Colours::black.withAlpha(0.10f)); g.fillEllipse(cx - 244, 357 - 232, 500, 500);     // drop shadow
        g.setOpacity(1.0f);
        g.drawImageTransformed(img, juce::AffineTransform::rotation(angle, half, half).scaled(s).translated(cx - half * s, 357 - half * s));
    };
    reel(reelL, 621, angleL); reel(reelR, 1588, angleR);

    // counter
    const int n = (int) counter;
    for (int i = 0, div = 1000; i < 4; ++i, div /= 10) {
        const juce::Rectangle<float> cell(104 + 53.0f * (float) i, 522, 44, 58);
        g.setColour(juce::Colour(0xff0a0a0b)); g.fillRect(cell);
        g.setColour(cream); g.setFont(font(50.0f));
        g.drawText(juce::String((n / div) % 10), cell, juce::Justification::centred);
    }

    // boxes for the two new controls, in the style of the EQ panel
    auto panel = [&](juce::Rectangle<int> r, const char* title) {
        g.setColour(juce::Colours::black.withAlpha(0.25f)); g.fillRoundedRectangle(r.toFloat().translated(3, 8), 14.0f);
        g.setColour(juce::Colour(0xff2a2a2c)); g.fillRoundedRectangle(r.toFloat(), 14.0f);
        g.setColour(juce::Colour(0xff77746d)); g.drawRoundedRectangle(r.toFloat(), 14.0f, 2.0f);
        g.setColour(juce::Colour(0xffe9a441)); g.setFont(font(27.0f, true));
        g.drawText(title, r.withY(r.getY() + 10).withHeight(30), juce::Justification::centred);
    };
    panel({ 905, 180, 400, 232 }, "TAPE MACHINE");
    panel({ 975, 424, 260, 184 }, "LOW-MID DRIVE");

    // name and the titles of the 2.3 row
    const juce::String serif = juce::Font::getDefaultSerifFontName();
    g.setColour(cream); g.setFont(font(40.0f, true));
    g.drawText("ELIYA TAPE", juce::Rectangle<int>(26, 8, 300, 56), juce::Justification::centredLeft);
    g.setFont(juce::Font(juce::FontOptions(serif, 58.0f, juce::Font::bold)));
    g.drawText("ELIYA TAPE", juce::Rectangle<int>(900, 664, 420, 60), juce::Justification::centred);
    g.setColour(juce::Colour(0xff6a6760));                    // frame and divider of the output section
    g.drawRoundedRectangle(1330, 1086, 430, 332, 12.0f, 2.0f);
    g.drawLine(1489, 1276, 1489, 1404, 2.0f);
    g.setColour(cream); g.setFont(font(27.0f, true));
    g.drawText("LINK OUT", juce::Rectangle<int>(1478, 1085, 128, 28), juce::Justification::centred);
    g.drawText("AUTO GAIN", juce::Rectangle<int>(1340, 1269, 140, 28), juce::Justification::centred);
    g.drawText("M/S MODE", juce::Rectangle<int>(1520, 1269, 210, 28), juce::Justification::centred);

    paintEqGraph(g, { 2030, 364, 448, 190 });
    g.setColour(juce::Colour(0xff1b1b1d)); g.fillRoundedRectangle(1330, 826, 430, 258, 12.0f);
    g.setColour(juce::Colour(0xff6a6760)); g.drawRoundedRectangle(1330, 826, 430, 258, 12.0f, 2.0f);
    paintMeter(g, { 1343, 839, 198, 232 }, needleL, "L");
    paintMeter(g, { 1549, 839, 198, 232 }, needleR, "R");
    paintStatus(g, { 1779, 1384, 466, 34 });
}

void EliyaEditor::paintCompact(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff19191a));
    g.setColour(juce::Colour(0xff111112)); g.fillRect(0, 0, compactW, barH);
    g.setColour(cream); g.setFont(font(30.0f, true));
    g.drawText("ELIYA TAPE", 22, 0, 220, barH, juce::Justification::centredLeft);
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
    const int y = barH + 2 + 4 * 168;
    g.setColour(cream); g.setFont(font(19.0f, true));
    g.drawText("SCRATCH / NUDGE", 4 + 7 * 149, y, 298, 30, juce::Justification::centred);
    paintMeter(g, { 8.0f * 149 + 14, barH + 168.0f + 16, 128, 140 }, needleL, "L");
    paintMeter(g, { 9.0f * 149 + 14, barH + 168.0f + 16, 128, 140 }, needleR, "R");
    paintStatus(g, { 4 + 9 * 149 + 6, y + 20, 137, 130 });
}
