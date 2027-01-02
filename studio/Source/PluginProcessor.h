#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Extras.h"
#include "Presets.h"

class EliyaProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr int numParams = 45;
    EliyaProcessor();
    ~EliyaProcessor() override { stopTimer(); }
    void prepareToPlay(double sampleRate, int) override;
    void releaseResources() override {}
    void reset() override { chain.reset(); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Eliya Tape"; }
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
    const studio::Analyzer& analyzer() const { return chain.engine.analyzer; }
    studio::AdaptParams adaptParams() const { return readParams(120.0).adapt; }
    bool applying() const { return rampSteps > 0; }
    // The controls Listen moved last, for the on-screen highlight (message thread).
    juce::StringArray changed;
    juce::uint32 changedAt = 0;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    studio::StudioParams readParams(double bpm) const;
    studio::TapeChain chain;
    void applyPreset(int);
    std::atomic<int> shownPreset { 0 };      // -1 while a project is being restored
    void timerCallback() override;
    void startCalibration(const studio::Calibration&);
    static constexpr int kRampSteps = 30;
    struct Ramp { juce::RangedAudioParameter* param; float from, to; };
    std::vector<Ramp> ramp;
    int rampSteps = 0, usedResult = 0, ticks = 0;
    std::array<std::atomic<float>*, numParams> raw {};
};
