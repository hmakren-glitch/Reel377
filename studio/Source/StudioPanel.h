// The Studio controls under the deck, and the pop-up Tape EQ panel. UI only.
#pragma once
#include "PluginProcessor.h"

struct StudioLook : juce::LookAndFeel_V4 {
    StudioLook() {
        const juce::Colour cream { 0xffe6e1d6 }, dark { 0xff1c1c1d }, gold { 0xffc79a45 };
        setColour(juce::Slider::rotarySliderFillColourId, gold);
        setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff4a4a4c));
        setColour(juce::Slider::thumbColourId, cream);
        setColour(juce::Slider::textBoxTextColourId, cream);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::ComboBox::backgroundColourId, dark);
        setColour(juce::ComboBox::textColourId, cream);
        setColour(juce::PopupMenu::backgroundColourId, dark);
        setColour(juce::TextButton::buttonColourId, dark);
        setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff6b5a32));
        setColour(juce::TextButton::textColourOffId, cream);
        setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(28.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(28.0f)); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::Font(juce::FontOptions(26.0f, juce::Font::bold)); }
};

// A component holding labelled controls bound to parameters.
class Controls : public juce::Component {
public:
    explicit Controls(Reel377Processor& p) : proc(p) { setLookAndFeel(&look); }
    ~Controls() override { setLookAndFeel(nullptr); }
protected:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    void knob(const char* id, const char* label, int x, int y) {
        auto* s = sliders.add(new juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
        s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 130, 30);
        s->setTitle(label);
        addAndMakeVisible(s); s->setBounds(x, y + 32, 130, 130);
        sa.add(new SA(proc.state, id, *s));
        name(label, x, y, 130);
    }
    void combo(const char* id, const char* label, int x, int y, int w) {
        auto* c = combos.add(new juce::ComboBox());
        c->addItemList(proc.state.getParameter(id)->getAllValueStrings(), 1);
        addAndMakeVisible(c); c->setBounds(x, y + 32, w, 46);
        ca.add(new CA(proc.state, id, *c));
        name(label, x, y, w);
    }
    juce::TextButton* button(const char* id, const char* label, int x, int y, int w) {
        auto* b = buttons.add(new juce::TextButton(label));
        addAndMakeVisible(b); b->setBounds(x, y, w, 50);
        if (id != nullptr) { b->setClickingTogglesState(true); ba.add(new BA(proc.state, id, *b)); }
        return b;
    }
    void name(const juce::String& text, int x, int y, int w) {
        auto* l = labels.add(new juce::Label({}, text));
        l->setJustificationType(juce::Justification::centred);
        l->setFont(juce::Font(juce::FontOptions(24.0f, juce::Font::bold)));
        l->setColour(juce::Label::textColourId, juce::Colour(0xffe6e1d6));
        addAndMakeVisible(l); l->setBounds(x, y, w, 30);
    }
    static void box(juce::Graphics& g, juce::Rectangle<int> r, const char* title) {
        g.setColour(juce::Colour(0xff29292a)); g.fillRoundedRectangle(r.toFloat(), 12.0f);
        g.setColour(juce::Colour(0xff55524c)); g.drawRoundedRectangle(r.toFloat(), 12.0f, 2.0f);
        g.setColour(juce::Colour(0xffc79a45)); g.setFont(juce::Font(juce::FontOptions(28.0f, juce::Font::bold)));
        g.drawText(title, r.withHeight(44), juce::Justification::centred);
    }
    Reel377Processor& proc;
    StudioLook look;
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<SA> sa;
    juce::OwnedArray<CA> ca;
    juce::OwnedArray<BA> ba;
};

class StudioPanel : public Controls, private juce::Timer {
public:
    static constexpr int height = 510;
    std::function<void()> onTapeEqOpen;
    explicit StudioPanel(Reel377Processor& p) : Controls(p) {
        combo("echoMode", "MODE", 40, 60, 230);          combo("syncDivision", "SYNC", 290, 60, 230);
        knob("delayTimeMs", "TIME", 40, 160);            knob("feedback", "FEEDBACK", 190, 160);
        knob("echoWear", "WEAR", 340, 160);              knob("echoMix", "ECHO MIX", 490, 160);
        knob("echoLowCut", "LOW CUT", 40, 330);          knob("echoHighCut", "HIGH CUT", 190, 330);

        combo("instrument", "INSTRUMENT", 690, 60, 270); combo("style", "STYLE", 980, 60, 240);
        combo("drivePreset", "DRIVE PRESET", 690, 160, 270); combo("listenMode", "LISTEN MODE", 980, 160, 240);
        knob("adaptAmount", "AMOUNT", 1090, 260);
        button("listen", "LISTEN", 690, 300, 190);       button("adaptLock", "LOCK", 900, 300, 150);

        button(nullptr, "TAPE EQ", 1300, 100, 220)->onClick = [this] { if (onTapeEqOpen) onTapeEqOpen(); };
        button("tapeEqEnabled", "EQ ON", 1300, 180, 220);

        button("reelTouch", "REEL TOUCH", 1600, 70, 300);
        knob("varispeedRatio", "VARISPEED", 1600, 140);  knob("pitchDriftCents", "DRIFT", 1770, 140);
        knob("reelReturnMs", "RETURN", 1600, 300);
        startTimerHz(10);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff171718));
        box(g, { 20, 10, 640, 490 }, "TAPE DELAY / ECHO");
        box(g, { 670, 10, 580, 490 }, "PROFILES / LISTEN");
        box(g, { 1260, 10, 300, 490 }, "TAPE EQ");
        box(g, { 1570, 10, 516, 490 }, "REEL TOUCH");
        g.setColour(juce::Colour(0xffe6e1d6)); g.setFont(juce::Font(juce::FontOptions(24.0f)));
        g.drawFittedText(status, { 690, 370, 390, 80 }, juce::Justification::centredLeft, 3);
        g.drawFittedText("Pick only the band that gets saturated", { 1280, 260, 260, 90 }, juce::Justification::centred, 3);
        g.drawFittedText("Turn on, then drag a reel", { 1760, 340, 300, 70 }, juce::Justification::centred, 2);
    }
private:
    void timerCallback() override {
        const auto a = proc.adaptParams();
        const auto m = proc.analyzer().get();
        juce::String s;
        if (a.listen && !a.lock && !a.continuous && proc.analyzer().progress() < 1.0)
            s = "Listening... " + juce::String((int) (proc.analyzer().progress() * 100)) + "% (play audio)";
        else if (!m.valid) s = "Press LISTEN while the channel plays";
        else {
            const auto o = studio::profileOffsets(a, m);
            s = "Input " + juce::String(m.rmsDb, 1) + " dB\nDrive " + juce::String(o.driveDb, 1) + " dB, Sat +"
                + juce::String((int) std::lround(o.sat * 100)) + "%, Bias " + juce::String((int) std::lround(o.bias * 100)) + "%";
        }
        if (s != status) { status = s; repaint(); }
    }
    juce::String status;
};

class TapeEqPanel : public Controls {
public:
    explicit TapeEqPanel(Reel377Processor& p) : Controls(p) {
        button("tapeEqEnabled", "ENABLED", 60, 120, 240);
        knob("tapeEqLow", "FROM", 400, 70);
        knob("tapeEqHigh", "UP TO", 650, 70);
    }
    void paint(juce::Graphics& g) override {
        box(g, getLocalBounds().reduced(2), "SELECTIVE TAPE EQ");
        g.setColour(juce::Colour(0xffe6e1d6)); g.setFont(juce::Font(juce::FontOptions(24.0f)));
        g.drawText("Frequencies outside the range pass through without saturation", 20, 245, getWidth() - 40, 34, juce::Justification::centred);
    }
};
