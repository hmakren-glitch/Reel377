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
    // ---- Studio ----
    auto num = [&](const char* i, const char* n, float lo, float hi, float step, float def, const char* unit, float centre = 0) {
        juce::NormalisableRange<float> range(lo, hi, step);
        if (centre != 0) range.setSkewForCentre(centre);
        l.add(std::make_unique<F>(id(i), n, range, def, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    auto pick = [&](const char* i, const char* n, juce::StringArray items) { l.add(std::make_unique<C>(id(i), n, items, 0)); };
    auto flag = [&](const char* i, const char* n) { l.add(std::make_unique<B>(id(i), n, false)); };
    pick("echoMode", "Echo Mode", { "Off", "Delay", "Echo" });
    num("delayTimeMs", "Delay Time", 20, 2000, 1, 350, "ms", 350);
    pick("syncDivision", "Delay Sync", { "Free", "1/2", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16" });
    num("feedback", "Echo Feedback", 0, 95, 0.1f, 35, "%");
    num("echoWear", "Echo Wear", 0, 100, 0.1f, 25, "%");
    num("echoMix", "Echo Mix", 0, 100, 0.1f, 25, "%");
    num("echoLowCut", "Echo Low Cut", 20, 1000, 1, 120, "Hz", 150);
    num("echoHighCut", "Echo High Cut", 1000, 16000, 1, 6000, "Hz", 5000);
    flag("tapeEqEnabled", "Tape EQ");
    num("tapeEqLow", "Tape EQ Low", 20, 2000, 1, 120, "Hz", 200);
    num("tapeEqHigh", "Tape EQ High", 1000, 16000, 1, 6000, "Hz", 5000);
    pick("instrument", "Instrument", { "Vocal", "Piano", "Acoustic Guitar", "Electric Guitar", "Drums Bus", "Mix Bus" });
    pick("style", "Style", { "Pop", "Rock", "Jazz", "Eighties", "Dreamy" });
    pick("drivePreset", "Drive Preset", { "Off", "Clean Tape", "Guitar Distortion" });
    flag("listen", "Listen");
    pick("listenMode", "Listen Mode", { "Capture", "Continuous" });
    num("adaptAmount", "Adapt Amount", 0, 100, 0.1f, 50, "%");
    flag("adaptLock", "Adapt Lock");
    flag("reelTouch", "Reel Touch");
    num("varispeedRatio", "Varispeed", -1, 2, 0.001f, 1, "x");
    num("pitchDriftCents", "Pitch Drift", 0, 50, 0.1f, 0, "ct");
    num("reelReturnMs", "Reel Return", 50, 3000, 1, 400, "ms", 500);
    return l;
}

static const char* const kIds[] = {
    "inL", "inR", "link", "speed", "tape", "monitor", "out", "mix", "hiss", "wow", "bias", "sat", "outR", "outLink", "bypass",
    "echoMode", "delayTimeMs", "syncDivision", "feedback", "echoWear", "echoMix", "echoLowCut", "echoHighCut",
    "tapeEqEnabled", "tapeEqLow", "tapeEqHigh", "instrument", "style", "drivePreset", "listen", "listenMode",
    "adaptAmount", "adaptLock", "reelTouch", "varispeedRatio", "pitchDriftCents", "reelReturnMs" };
static_assert(std::size(kIds) == Reel377Processor::numParams);

Reel377Processor::Reel377Processor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "Reel377Studio", layout()) {
    for (size_t i = 0; i < std::size(kIds); ++i) raw[i] = state.getRawParameterValue(kIds[i]);
}

studio::StudioParams Reel377Processor::readParams(double bpm) const {
    auto v = [this](int i) { return (double) raw[(size_t) i]->load(); };
    studio::StudioParams s;
    auto& p = s.tape;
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

    s.echo.mode = (int) v(15);
    static constexpr double beats[] = { 0, 2.0, 1.0, 0.75, 0.5, 1.0 / 3.0, 0.25 };
    const int division = juce::jlimit(0, 6, (int) v(17));
    s.echo.seconds = division == 0 ? v(16) / 1000.0 : beats[division] * 60.0 / juce::jlimit(20.0, 400.0, bpm);
    s.echo.feedback = v(18) / 100.0; s.echo.wear = v(19) / 100.0; s.echo.mix = v(20) / 100.0;
    s.echo.lowCut = v(21); s.echo.highCut = v(22);
    p.tapeEq = v(23) > 0.5; p.eqLo = v(24); p.eqHi = v(25);
    s.adapt.instrument = (int) v(26); s.adapt.style = (int) v(27);
    s.drivePreset = (int) v(28);
    s.adapt.listen = v(29) > 0.5; s.adapt.continuous = v(30) > 0.5; s.adapt.amount = v(31) / 100.0; s.adapt.lock = v(32) > 0.5;
    s.speed.on = v(33) > 0.5; s.speed.ratio = v(34); s.speed.driftCents = v(35); s.speed.returnMs = v(36);
    return s;
}

void Reel377Processor::prepareToPlay(double sampleRate, int) {
    engine.prepare(sampleRate);
    setLatencySamples(engine.getLatency());
}

bool Reel377Processor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void Reel377Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto tempo = pos->getBpm()) bpm = *tempo;
    const bool stereo = buffer.getNumChannels() > 1;
    engine.process(readParams(bpm), buffer.getWritePointer(0), stereo ? buffer.getWritePointer(1) : nullptr, buffer.getNumSamples());
    vuL = engine.vuDb(0);
    vuR = engine.vuDb(stereo ? 1 : 0);
    reelRate = (float) engine.reelRate();
}

// The Listen result travels with the project, so a saved song sounds the same when reopened.
void Reel377Processor::getStateInformation(juce::MemoryBlock& data) {
    auto tree = state.copyState();
    const auto m = engine.analyzer.get();
    tree.setProperty("measValid", m.valid, nullptr);
    tree.setProperty("measRms", m.rmsDb, nullptr);
    tree.setProperty("measCrest", m.crestDb, nullptr);
    tree.setProperty("measTilt", m.tiltDb, nullptr);
    if (auto xml = tree.createXml()) copyXmlToBinary(*xml, data);
}

void Reel377Processor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(state.state.getType())) {
            auto tree = juce::ValueTree::fromXml(*xml);
            studio::Measurement m;
            m.valid = (int) tree.getProperty("measValid", 0) != 0;
            m.rmsDb = (float) (double) tree.getProperty("measRms", -18.0);
            m.crestDb = (float) (double) tree.getProperty("measCrest", 12.0);
            m.tiltDb = (float) (double) tree.getProperty("measTilt", -9.0);
            engine.analyzer.put(m);
            state.replaceState(tree);
        }
}

juce::AudioProcessorEditor* Reel377Processor::createEditor() { return new Reel377Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Reel377Processor(); }
