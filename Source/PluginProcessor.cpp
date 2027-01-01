#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout Reel377Processor::layout() {
    using F = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool;
    APVTS::ParameterLayout l;
    auto id = [](const char* s) { return juce::ParameterID { s, 1 }; };
    auto gain = [&](const char* i, const char* n, float lo, float hi, float def, const char* unit) {
        l.add(std::make_unique<F>(id(i), n, juce::NormalisableRange<float>(lo, hi, 0.1f), def,
                                  juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    gain("inL", "Line L", -24, 24, 0, "dB");
    gain("inR", "Line R", -24, 24, 0, "dB");
    l.add(std::make_unique<B>(id("link"), "Link L/R", true));
    l.add(std::make_unique<C>(id("speed"), "Tape Speed", juce::StringArray { "7.5 ips", "3.75 ips", "1.875 ips" }, 0));
    l.add(std::make_unique<C>(id("tape"), "Tape Select", juce::StringArray { "Normal", "Special" }, 0));
    l.add(std::make_unique<C>(id("monitor"), "Monitor", juce::StringArray { "Source", "Tape" }, 1));
    gain("out", "Line Out", -24, 12, 0, "dB");
    gain("mix", "Mix", 0, 100, 100, "%");
    gain("hiss", "Hiss", 0, 200, 50, "%");
    gain("wow", "Wow & Flutter", 0, 200, 100, "%");
    // Added in 0.2, appended so existing automation keeps its order. Defaults are neutral.
    auto added = [](const char* s) { return juce::ParameterID { s, 2 }; };
    auto knob = [&](const char* i, const char* n, float lo, float hi, const char* unit) {
        l.add(std::make_unique<F>(added(i), n, juce::NormalisableRange<float>(lo, hi, 0.1f), 0.0f,
                                  juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    knob("bias", "Bias", -100, 100, "%");
    knob("sat", "Saturation", 0, 100, "%");
    knob("outR", "Line Out R", -24, 12, "dB");
    l.add(std::make_unique<B>(added("outLink"), "Link Outputs", true));
    l.add(std::make_unique<B>(added("bypass"), "Bypass", false));
    return l;
}

Reel377Processor::Reel377Processor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "Reel377", layout()) {
    const char* ids[] = { "inL", "inR", "link", "speed", "tape", "monitor", "out", "mix", "hiss", "wow",
                          "bias", "sat", "outR", "outLink", "bypass" };
    for (size_t i = 0; i < std::size(ids); ++i) raw[i] = state.getRawParameterValue(ids[i]);
}

reel::Params Reel377Processor::readParams() const {
    auto v = [this](int i) { return (double) raw[(size_t) i]->load(); };
    reel::Params p;
    p.inGainL = juce::Decibels::decibelsToGain(v(0));
    p.inGainR = v(2) > 0.5 ? p.inGainL : juce::Decibels::decibelsToGain(v(1));
    p.speed = (int) v(3);
    p.tape = (int) v(4);
    p.tapeMonitor = v(5) > 0.5;
    p.outGain = juce::Decibels::decibelsToGain(v(6));
    p.mix = v(7) / 100.0;
    p.hiss = v(8) / 100.0;
    p.wow = v(9) / 100.0;
    p.bias = v(10) / 100.0;
    p.sat = v(11) / 100.0;
    p.outGainR = v(13) > 0.5 ? p.outGain : juce::Decibels::decibelsToGain(v(12));
    p.bypass = v(14) > 0.5;
    return p;
}

void Reel377Processor::prepareToPlay(double sampleRate, int) {
    engine.prepare(sampleRate);
    engine.setParams(readParams());
    setLatencySamples(engine.getLatency());
}

bool Reel377Processor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void Reel377Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    engine.setParams(readParams());
    engine.process(buffer.getWritePointer(0),
                   buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr,
                   buffer.getNumSamples());
    vuL = engine.vuDb(0);
    vuR = engine.vuDb(buffer.getNumChannels() > 1 ? 1 : 0);
}

void Reel377Processor::getStateInformation(juce::MemoryBlock& data) {
    if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
}

void Reel377Processor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(state.state.getType())) {
            auto tree = juce::ValueTree::fromXml(*xml);
            // The first redesign faked Bypass with Mix 0 / Out 0: turn that into the real switch.
            const bool faked = (int) tree.getProperty("uiBypass", 0) == 1;
            const float mixWas = (float) (double) tree.getProperty("uiBypassMix", 1.0);
            const float outWas = (float) (double) tree.getProperty("uiBypassOut", 0.0);
            if (faked) tree.setProperty("uiBypass", 0, nullptr);
            state.replaceState(tree);
            if (faked) {
                state.getParameter("mix")->setValueNotifyingHost(mixWas);
                state.getParameter("out")->setValueNotifyingHost(outWas);
                state.getParameter("bypass")->setValueNotifyingHost(1.0f);
            }
        }
}

juce::AudioProcessorEditor* Reel377Processor::createEditor() { return new Reel377Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Reel377Processor(); }
