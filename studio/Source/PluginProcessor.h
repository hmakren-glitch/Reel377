#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "StudioDsp.h"

class Reel377Processor final : public juce::AudioProcessor {
public:
    static constexpr int numParams = 37;
    Reel377Processor();
    void prepareToPlay(double sampleRate, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Reel377 Studio"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return raw[15]->load() > 0.5f ? 12.0 : 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState state;
    std::atomic<float> vuL { -60.0f }, vuR { -60.0f }, reelRate { 1.0f };
    const studio::Analyzer& analyzer() const { return engine.analyzer; }
    studio::AdaptParams adaptParams() const { return readParams(120.0).adapt; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    studio::StudioParams readParams(double bpm) const;
    studio::StudioEngine engine;
    std::array<std::atomic<float>*, numParams> raw {};
};
