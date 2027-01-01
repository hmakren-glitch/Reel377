#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// All coordinates in the editor are in "artwork space" (1931 x 1285); the whole face is then scaled.
struct DeckLook : juce::LookAndFeel_V4 {
    DeckLook();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float pos, float a0, float a1, juce::Slider&) override;
    juce::Font getSliderPopupFont(juce::Slider&) override { return juce::Font(juce::FontOptions(26.0f)); }
};

// Chrome toggle. horizontal: off = left, on = right. vertical: off = up, on = down.
struct Toggle : juce::Button {
    explicit Toggle(bool isHorizontal) : juce::Button({}), horizontal(isHorizontal) { setClickingTogglesState(true); }
    void paintButton(juce::Graphics&, bool, bool) override;
    const bool horizontal;
};

// Invisible hit area over artwork; draws a highlight while latched or pressed.
struct Hotspot : juce::Button {
    Hotspot() : juce::Button({}) {}
    void paintButton(juce::Graphics&, bool over, bool down) override;
};

class Deck : public juce::Component, private juce::Timer {
public:
    explicit Deck(Reel377Processor&);
    ~Deck() override;
    void paint(juce::Graphics&) override;
private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    void timerCallback() override;
    float param(const char* id) const { return proc.state.getRawParameterValue(id)->load(); }
    void paintReel(juce::Graphics&, juce::Point<float>, const juce::Image& hub, float angle);
    void paintMeter(juce::Graphics&, juce::Rectangle<float>, float db);

    Reel377Processor& proc;
    DeckLook look;
    juce::Image plate, hubL, hubR;
    juce::Slider inL, inR, out, mix, hiss, wow, speed;
    Toggle monitor { true }, tape { false };
    Hotspot link, reset;
    std::unique_ptr<SA> inLAtt, inRAtt, outAtt, mixAtt, hissAtt, wowAtt, speedAtt;
    std::unique_ptr<BA> monitorAtt, tapeAtt, linkAtt;
    float angleL = 0, angleR = 0, levelL = -60, levelR = -60;
    double counter = 377;
};

class Reel377Editor final : public juce::AudioProcessorEditor {
public:
    explicit Reel377Editor(Reel377Processor&);
    void resized() override;
private:
    Deck deck;
};
