#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "StudioPanel.h"

// UI layer only. All coordinates are mock-up pixels; the whole face is scaled to the window.
struct DeckLook : juce::LookAndFeel_V4 {
    DeckLook();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float pos, float a0, float a1, juce::Slider&) override;
    juce::Font getSliderPopupFont(juce::Slider&) override { return juce::Font(juce::FontOptions(30.0f)); }
};

struct Toggle : juce::Button {                 // chrome lever: off = left, on = right
    Toggle() : juce::Button({}) {}
    void paintButton(juce::Graphics&, bool, bool) override;
    std::function<void(float)> onWheel;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { if (onWheel) onWheel(w.deltaY); }
};

struct Hotspot : juce::Button {                // hit area over the artwork
    Hotspot() : juce::Button({}) {}
    void paintButton(juce::Graphics&, bool over, bool down) override;
};

// Hand on a reel: drag around the hub to drive varispeed.
class ReelPad : public juce::Component, private juce::Timer {
public:
    explicit ReelPad(Reel377Processor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    ~ReelPad() override { release(); }
    bool hitTest(int x, int y) override {
        return proc.state.getRawParameterValue("reelTouch")->load() > 0.5f
            && getLocalBounds().toFloat().getCentre().getDistanceFrom({ (float) x, (float) y }) < (float) getWidth() / 2;
    }
    void mouseDown(const juce::MouseEvent& e) override {
        held = true; moved = 0; last = angle(e);
        ratio()->beginChangeGesture(); set(0.0f); startTimerHz(60);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        const float a = angle(e);
        moved += std::remainder(a - last, juce::MathConstants<float>::twoPi);
        last = a;
    }
    void mouseUp(const juce::MouseEvent&) override { release(); }
private:
    juce::RangedAudioParameter* ratio() const { return proc.state.getParameter("varispeedRatio"); }
    float angle(const juce::MouseEvent& e) const {
        const auto d = e.position - getLocalBounds().toFloat().getCentre();
        return std::atan2(d.x, -d.y);
    }
    void set(float v) { ratio()->setValueNotifyingHost(ratio()->convertTo0to1(juce::jlimit(-1.0f, 2.0f, v))); }
    void timerCallback() override { set(moved * 60.0f / 3.3f); moved = 0; }     // 3.3 rad/s = normal speed
    void release() { if (!held) return; held = false; stopTimer(); set(1.0f); ratio()->endChangeGesture(); }
    Reel377Processor& proc;
    bool held = false;
    float last = 0, moved = 0;
};

class Deck : public juce::Component, private juce::Timer {
public:
    explicit Deck(Reel377Processor&);
    ~Deck() override;
    void paint(juce::Graphics&) override;
private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    enum Transport { stop, forward, rewind, fastForward };

    void timerCallback() override;
    float param(const char* id) const { return proc.state.getRawParameterValue(id)->load(); }
    float getNormal(const char* id) const { return proc.state.getParameter(id)->getValue(); }
    void setNormal(const char* id, float v);
    float prop(const juce::String& name, float fallback) const;
    void setProp(const juce::String& name, const juce::var& v) { proc.state.state.setProperty(name, v, nullptr); }
    void toggleNoise();
    void switchAB();
    void stepPreset(int delta);
    void paintMeter(juce::Graphics&, juce::Rectangle<float>, float db);

    Reel377Processor& proc;
    ReelPad padL { proc }, padR { proc };
    DeckLook look;
    juce::Image plate, reelL, reelR;
    juce::Slider inL, inR, outL, outR, mix, wow, speed, transport, bias, saturation, noise;
    Toggle tape, monitor;
    Hotspot prev, next, ab, bypass, link, outLink, reset;
    std::unique_ptr<SA> inLAtt, inRAtt, outLAtt, outRAtt, mixAtt, wowAtt, speedAtt, biasAtt, satAtt, noiseAtt;
    std::unique_ptr<BA> tapeAtt, monitorAtt, linkAtt, outLinkAtt, bypassAtt;
    float angleL = 0.0f, angleR = 0.0f, levelL = -60.0f, levelR = -60.0f;
    double counter = 377.0;
};

class Reel377Editor final : public juce::AudioProcessorEditor {
public:
    explicit Reel377Editor(Reel377Processor&);
    void resized() override;
private:
    Deck deck;
    StudioPanel panel;
    TapeEqPanel eqPanel;
    juce::Component face;
    juce::TooltipWindow tips { this, 500 };
};
