// Eliya Tape 2.3: M/S routing and Auto Gain wrapped AROUND the 2.2 engine. The engine headers are not
// touched; with M/S on Stereo and Auto Gain off the host buffer goes straight through StudioEngine.
#pragma once
#include "StudioDsp.h"

namespace studio {

enum MsMode { msStereo = 0, msMid = 1, msSide = 2 };

class TapeChain {
public:
    static constexpr int kChunk = StudioEngine::kChunk;

    void prepare(double rate) {
        fs = rate;
        engine.prepare(fs);
        latency = engine.getLatency();
        for (auto& d : clean) d.prepare(latency + 8);
        history.assign((size_t) latency, {});                       // allocated here only
        trimL.prepare(fs, 0.02); trimR.prepare(fs, 0.02);
        detect = 1.0 - std::exp(-1.0 / (0.4 * fs));
        glide = 1.0 - std::exp(-1.0 / (0.15 * fs));
        fadeStep = 1.0 / (0.03 * fs);
        reset();
    }
    void reset() {
        engine.reset();
        for (auto& d : clean) d.reset();
        from = to = { 1, 0, 0 }; target = -1; fade = 1; pos = 0;
        inPow = outPow = 0; heard = 0; gain = 1; first = true;
    }
    int getLatency() const { return latency; }
    double autoGainDb() const { return 20.0 * std::log10(gain); }

    template <typename Sample>
    void process(const StudioParams& p, int msMode, bool autoGain, Sample* left, Sample* right, int n) {
        for (int done = 0; done < n; done += kChunk)
            chunk(p, msMode, autoGain, left + done, right ? right + done : nullptr, std::min(kChunk, n - done));
    }

    StudioEngine engine;

private:
    using Weights = std::array<double, 3>;                           // stereo, mid, side
    static double safe(double x) { return std::isfinite(x) ? std::clamp(x, -16.0, 16.0) : 0.0; }

    template <typename Sample>
    void chunk(const StudioParams& p, int msMode, bool autoGain, Sample* left, Sample* right, int n) {
        const int wanted = right ? std::clamp(msMode, 0, 2) : msStereo;  // a mono track has no side
        if (target < 0 || (right == nullptr && (target != msStereo || fade < 1))) {
            target = wanted; from = to = oneHot(wanted); fade = 1;
            std::fill(history.begin(), history.end(), to);   // same size, no allocation
        } else if (wanted != target && fade >= 1) {
            from = to; to = oneHot(wanted); target = wanted; fade = 0;
        }

        double dl[kChunk], dr[kChunk], inside = 0;
        Weights out[kChunk];
        bool plain = true;                                              // nothing to encode or decode
        for (int i = 0; i < n; ++i) {
            const double l = safe((double) left[i]), r = right ? safe((double) right[i]) : l;
            clean[0].push(l); clean[1].push(r);
            dl[i] = clean[0].at(latency); dr[i] = clean[1].at(latency);
            inside += dl[i] * dl[i] + dr[i] * dr[i];
            fade = std::min(1.0, fade + fadeStep);
            Weights w;
            for (int k = 0; k < 3; ++k) w[(size_t) k] = from[(size_t) k] + fade * (to[(size_t) k] - from[(size_t) k]);
            out[i] = history[(size_t) pos];                             // the engine delays, so decode late
            history[(size_t) pos] = w;
            pos = (pos + 1) % latency;
            if (out[i][0] != 1.0) plain = false;
            if (right && w[0] != 1.0) {                                 // encode what the engine will hear
                const double m = 0.5 * (l + r), s = 0.5 * (l - r), shared = w[1] * m + w[2] * s;
                left[i] = (Sample) (w[0] * l + shared);
                right[i] = (Sample) (w[0] * r + shared);
            }
        }

        engine.process(p, left, right, n);

        if (!plain && right)
            for (int i = 0; i < n; ++i) {
                const auto& w = out[i];
                const double eL = left[i], eR = right[i], e = 0.5 * (eL + eR);
                const double m = 0.5 * (dl[i] + dr[i]), s = 0.5 * (dl[i] - dr[i]);
                left[i] = (Sample) (w[0] * eL + w[1] * (e + s) + w[2] * (m + e));
                right[i] = (Sample) (w[0] * eR + w[1] * (e - s) + w[2] * (m - e));
            }

        // Auto Gain: match the loudness (RMS) of the delayed input. Output L/R stays in the user's hand.
        trimL.target = p.tape.outGain; trimR.target = p.tape.outGainR;
        if (first) { trimL.snap(trimL.target); trimR.snap(trimR.target); first = false; }
        const bool moving = p.speed.on && p.speed.ratio < 0.999;       // paused or scratching: hold
        const bool listenable = !p.tape.bypass && !moving && inside / (2.0 * n) > 1e-6;   // above -60 dBFS
        for (int i = 0; i < n; ++i) {
            const double tl = trimL.next(), tr = trimR.next();
            const double oL = left[i], oR = right ? (double) right[i] : oL;
            if (listenable) {
                const double trim = std::max(1e-6, 0.5 * (tl * tl + tr * tr));
                inPow += detect * (0.5 * (dl[i] * dl[i] + dr[i] * dr[i]) - inPow);
                outPow += detect * (0.5 * (oL * oL + oR * oR) / trim - outPow);
                heard = std::min(heard + 1, (int) fs);
            }
            double aim = 1.0;
            if (autoGain && !p.tape.bypass) {
                aim = gain;
                if (listenable && heard > (int) (0.05 * fs) && outPow > 1e-10)
                    aim = std::clamp(std::sqrt(inPow / outPow), 0.125, 8.0);          // at most 18 dB
            }
            gain += glide * (aim - gain);
            if (aim == 1.0 && std::abs(gain - 1.0) < 1e-5) gain = 1.0;
            if (gain != 1.0) {
                left[i] = (Sample) (oL * gain);
                if (right) right[i] = (Sample) (oR * gain);
            }
        }
    }
    static Weights oneHot(int m) { Weights w { 0, 0, 0 }; w[(size_t) m] = 1; return w; }

    double fs = 48000, fade = 1, fadeStep = 0, inPow = 0, outPow = 0, gain = 1, detect = 0, glide = 0;
    int latency = 224, pos = 0, target = -1, heard = 0;
    bool first = true;
    Weights from { 1, 0, 0 }, to { 1, 0, 0 };
    std::array<Delay, 2> clean;
    std::vector<Weights> history;
    Smoother trimL, trimR;
};

} // namespace studio
