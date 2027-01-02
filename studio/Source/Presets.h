// Factory presets. A preset first returns every sound control to its default, then sets the values listed.
// Listen settings and Auto Gain are the user's own and are left alone.
#pragma once
#include <utility>
#include <vector>

namespace factory {

struct Preset { const char* name; std::vector<std::pair<const char*, float>> set; };

inline const char* const kReset[] = {
    "inL", "inR", "link", "speed", "tape", "monitor", "out", "mix", "hiss", "wow", "bias", "sat", "outR", "outLink", "bypass",
    "echoMode", "delayTimeMs", "syncDivision", "feedback", "echoWear", "echoMix", "echoLowCut", "echoHighCut",
    "tapeEqEnabled", "tapeEqLow", "tapeEqHigh", "drivePreset", "listen", "reelTouch", "varispeedRatio", "pitchDriftCents",
    "reelReturnMs", "satMode", "drive", "tapeStop", "machine", "lowMid", "msMode" };

inline const std::vector<Preset>& presets() {
    static const std::vector<Preset> list {
        { "Default Master Tape", {} },
        { "Warm 3.75", { { "inL", 6 }, { "inR", 6 }, { "speed", 1 }, { "out", -4 }, { "outR", -4 } } },
        { "Lo-Fi 1.875", { { "inL", 6 }, { "inR", 6 }, { "speed", 2 }, { "out", -3 }, { "outR", -3 }, { "hiss", 100 }, { "wow", 160 }, { "satMode", 2 } } },
        { "Special Tape Clean", { { "inL", -3 }, { "inR", -3 }, { "tape", 1 }, { "out", 3 }, { "outR", 3 }, { "hiss", 25 }, { "wow", 50 } } },
        { "Vocal Air", { { "machine", 2 }, { "tape", 1 }, { "satMode", 4 }, { "sat", 12 }, { "bias", -35 }, { "drive", 1 }, { "hiss", 10 }, { "wow", 25 } } },
        { "Piano Warm", { { "machine", 3 }, { "lowMid", 3 }, { "sat", 8 }, { "hiss", 25 }, { "wow", 60 }, { "reelTouch", 1 }, { "pitchDriftCents", 5 } } },
        { "Drums Glue", { { "satMode", 1 }, { "drive", 7 }, { "sat", 20 }, { "lowMid", 2 }, { "hiss", 15 }, { "wow", 20 }, { "out", 8 }, { "outR", 8 } } },
        { "Lo-Fi Intro", { { "machine", 1 }, { "speed", 1 }, { "satMode", 1 }, { "sat", 45 }, { "drive", 4 }, { "wow", 160 }, { "hiss", 80 },
                           { "tapeEqEnabled", 1 }, { "tapeEqLow", 250 }, { "tapeEqHigh", 4000 }, { "out", 5 }, { "outR", 5 } } },
        { "Dub Echo 100% Wet", { { "echoMode", 2 }, { "delayTimeMs", 375 }, { "syncDivision", 3 }, { "feedback", 62 }, { "echoMix", 100 },
                                 { "echoWear", 45 }, { "echoLowCut", 200 }, { "echoHighCut", 3500 }, { "hiss", 20 } } },
        { "Mix Bus Polish", { { "machine", 2 }, { "sat", 5 }, { "drive", 1 }, { "lowMid", 0.5f }, { "hiss", 0 }, { "wow", 15 } } },
        { "Acoustic Body", { { "machine", 3 }, { "satMode", 2 }, { "sat", 15 }, { "lowMid", 2.5f }, { "drive", 2 }, { "hiss", 20 }, { "wow", 50 } } },
        { "Bass Anchors", { { "sat", 20 }, { "lowMid", 5 }, { "tapeEqEnabled", 1 }, { "tapeEqLow", 120 }, { "tapeEqHigh", 5000 }, { "hiss", 0 }, { "wow", 10 } } },
        { "Synth Drift", { { "satMode", 2 }, { "sat", 10 }, { "wow", 170 }, { "hiss", 30 }, { "reelTouch", 1 }, { "pitchDriftCents", 14 } } },
    };
    return list;
}

} // namespace factory
