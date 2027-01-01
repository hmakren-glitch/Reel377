// Studio modules around the tape engine. Framework independent, no allocation after prepare().
// Everything here is a design of this plugin, not a measurement of the TC-377.
#pragma once
#include "TapeEngine.h"
#include <atomic>

namespace studio {

// ---------------------------------------------------------------- Tape delay / echo
struct EchoParams {
    int mode = 0;                       // 0 off, 1 delay, 2 echo
    double seconds = 0.35, feedback = 0.35, wear = 0.25, mix = 0.25, lowCut = 120, highCut = 6000;
};

class Echo {
public:
    void prepare(double rate) {
        fs = rate;
        for (auto& b : buf) b.prepare((int) (fs * 4.2) + 16);
        for (auto* s : { &fb, &wet, &feed, &wear, &tapey }) s->prepare(fs, 0.03);
        reset();
    }
    void reset() {
        for (auto& b : buf) b.reset();
        for (auto& f : hp) f.reset();
        for (auto& f : lp) f.reset();
        for (auto* s : { &fb, &wet, &feed, &wear, &tapey }) s->snap(0);
        delay = -1; ph1 = ph2 = 0; idle = true; setLo = setHi = -1;
    }
    void set(const EchoParams& p) {
        const bool on = p.mode != 0;
        target = std::clamp(p.seconds, 0.02, 4.0) * fs;
        fb.target = on ? std::clamp(p.feedback, 0.0, 0.95) : 0.0;
        wet.target = on ? std::clamp(p.mix, 0.0, 1.0) : 0.0;
        feed.target = on ? 1.0 : 0.0;
        wear.target = std::clamp(p.wear, 0.0, 1.0);
        tapey.target = p.mode == 2 ? 1.0 : 0.0;
        if (std::abs(p.lowCut - setLo) > 0.5 || std::abs(p.highCut - setHi) > 0.5) {
            setLo = p.lowCut; setHi = p.highCut;
            for (auto& f : hp) f.highpass(fs, std::clamp(setLo, 20.0, 1000.0), 0.7071);
            for (auto& f : lp) f.lowpass(fs, std::clamp(setHi, 1000.0, 16000.0), 0.7071);
        }
    }
    void process(double* l, double* r, int n) {
        double* io[2] = { l, r };
        if (feed.target == 0 && idle) return;                       // off: the signal is not touched
        for (int i = 0; i < n; ++i) {
            const double g = fb.next(), m = wet.next(), in = feed.next(), w = wear.next(), t = tapey.next();
            if (delay < 0 || (idle && i == 0)) delay = target;
            idle = false;
            delay += (target - delay) * (1.0 - std::exp(-1.0 / (0.15 * fs)));   // tape-like glide
            ph1 += 0.9 / fs; ph2 += 7.3 / fs;
            if (ph1 >= 1) ph1 -= 1;
            if (ph2 >= 1) ph2 -= 1;
            const double depth = w * (0.25 + 0.75 * t) * fs * 0.0012;
            const double d = std::max(2.0, delay + depth * (std::sin(2 * kPi * ph1) + 0.15 * std::sin(2 * kPi * ph2)));
            for (int c = 0; c < 2; ++c) {
                if (io[c] == nullptr) continue;
                double y = buf[(size_t) c].read(d - 1.0);
                y = lp[(size_t) c].process(hp[(size_t) c].process(y));
                if (t > 0) {                                           // soft saturation per repeat
                    const double k = 1.2 + 1.6 * w;
                    y += t * (std::tanh(k * y) / k - y);
                }
                double write = io[c][i] * in + g * y;
                if (std::abs(write) > 1.0) write = std::copysign(1.0 + std::tanh(std::abs(write) - 1.0), write);
                buf[(size_t) c].push(write);
                io[c][i] += m * y;
            }
        }
        if (feed.target == 0 && feed.v < 1e-4 && wet.v < 1e-4) {     // faded out: forget the tail
            for (auto& b : buf) b.reset();
            for (auto& f : hp) f.reset();
            for (auto& f : lp) f.reset();
            idle = true;
        }
    }
private:
    double fs = 48000, target = 0, delay = -1, ph1 = 0, ph2 = 0, setLo = -1, setHi = -1;
    bool idle = true;
    std::array<Delay, 2> buf;
    std::array<Biquad, 2> hp, lp;
    Smoother fb, wet, feed, wear, tapey;
};

// ---------------------------------------------------------------- Reel touch / varispeed
struct SpeedParams { bool on = false; double ratio = 1.0, driftCents = 0.0, returnMs = 400.0; };

class Varispeed {
public:
    void prepare(double rate) {
        fs = rate;
        for (auto& b : buf) b.prepare((int) (fs * 8.0) + 16);
        reset();
    }
    void reset() {
        for (auto& b : buf) b.reset();
        r = 1; lag = 0; drift = 0; phase = 0; fade = 0;
    }
    void set(const SpeedParams& s) { p = s; }
    double currentRate() const { return r; }
    void process(double* l, double* rr, int n) {
        double* io[2] = { l, rr };
        const double target = p.on ? std::clamp(p.ratio, -1.0, 2.0) : 1.0;
        const bool released = std::abs(target - 1.0) < 1e-3;
        const double tau = released ? std::max(0.05, p.returnMs / 1000.0) / 3.0 : 0.05;
        const double a = 1.0 - std::exp(-1.0 / (tau * fs));
        const double aim = p.on ? (std::pow(2.0, std::clamp(p.driftCents, 0.0, 50.0) / 1200.0) - 1.0) * fs / (2 * kPi * 0.8) : 0.0;
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < 2; ++c) if (io[c] != nullptr) buf[(size_t) c].push(io[c][i]);
            r += a * (target - r);
            drift += (aim - drift) * (1.0 - std::exp(-1.0 / (0.3 * fs)));
            if (aim == 0 && drift < 0.01) drift = 0;
            if (released && std::abs(r - 1.0) < 1e-4) r = 1.0;
            if (fade <= 0) lag = std::clamp(lag + 1.0 - r, 0.0, fs * 7.5);
            if (released && std::abs(r - 1.0) < 0.02 && lag > 0 && fade <= 0) fade = 1.0;   // rejoin live
            if (lag == 0 && drift == 0 && r == 1.0) continue;                                // untouched
            if (drift > 0) { phase += 0.8 / fs; if (phase >= 1) phase -= 1; }
            const double wobble = drift * (1.0 - std::cos(2 * kPi * phase));
            const double level = std::min(1.0, std::abs(r) * 4.0);     // a stopped reel is silent
            for (int c = 0; c < 2; ++c) {
                if (io[c] == nullptr) continue;
                double y = read(buf[(size_t) c], lag + wobble) * level;
                if (fade > 0) y += (1.0 - fade) * (read(buf[(size_t) c], wobble) - y);
                io[c][i] = y;
            }
            if (fade > 0) {
                fade -= 1.0 / (0.02 * fs);
                if (fade <= 0) { fade = 0; lag = 0; r = released ? 1.0 : r; }
            }
        }
    }
private:
    static double read(const Delay& b, double d) {
        if (d < 1.0) return b.at(0) + d * (b.at(1) - b.at(0));
        return b.read(d);
    }
    SpeedParams p;
    double fs = 48000, r = 1, lag = 0, drift = 0, phase = 0, fade = 0;
    std::array<Delay, 2> buf;
};

// ---------------------------------------------------------------- Listen / Adapt
struct AdaptParams {
    int instrument = 0;      // Vocal, Piano, AcousticGuitar, ElectricGuitar, DrumsBus, MixBus
    int style = 0;           // Pop, Rock, Jazz, Eighties, Dreamy
    bool listen = false, continuous = false, lock = false;
    double amount = 0.5;
};
struct Measurement { float rmsDb = -18, crestDb = 12, tiltDb = -9; bool valid = false; };
struct Offsets { double driveDb = 0, sat = 0, bias = 0; };

// A profile sets the direction; the measurement calibrates it to this channel.
inline Offsets profileOffsets(const AdaptParams& p, const Measurement& m) {
    static constexpr double inst[6][4] = {   // target RMS dBFS, sat, bias, expected tilt dB
        { -18, 0.20, 0.00, -9 }, { -21, 0.05, 0.10, -10 }, { -20, 0.12, 0.00, -7 },
        { -16, 0.40, 0.05, -9 }, { -17, 0.30, 0.15, -8 }, { -20, 0.10, 0.00, -9 } };
    static constexpr double sty[5][3] = {    // drive dB, sat, bias
        { 1, 0.00, -0.10 }, { 2, 0.15, 0.00 }, { -2, -0.05, 0.10 }, { 1, 0.10, -0.20 }, { -1, 0.10, 0.35 } };
    Offsets o;
    if (!m.valid) return o;
    const auto& i = inst[std::clamp(p.instrument, 0, 5)];
    const auto& s = sty[std::clamp(p.style, 0, 4)];
    const double k = std::clamp(p.amount, 0.0, 1.0);
    double drive = std::clamp(i[0] + s[0] - (double) m.rmsDb, -12.0, 12.0);
    drive -= std::max(0.0, (double) m.crestDb - 18.0) * 0.3;        // leave room for transients
    o.driveDb = k * drive;
    o.sat = k * std::max(0.0, i[1] + s[1]);
    o.bias = k * std::clamp(i[2] + s[2] + std::clamp(((double) m.tiltDb - i[3]) / 12.0, -0.5, 0.5), -1.0, 1.0);
    return o;
}

class Analyzer {
public:
    void prepare(double rate) { fs = rate; a = 1.0 - std::exp(-2 * kPi * 1500.0 / fs); restart(); wasListening = false; }
    void restart() { sum = high = count = 0; peak = 0; lp = 0; }
    // Audio thread. The result is published through atomics.
    void process(const double* l, const double* r, int n, const AdaptParams& p) {
        if (p.listen && !wasListening) restart();
        wasListening = p.listen;
        if (!p.listen || p.lock) return;
        if (!p.continuous && count >= 4.0 * fs) return;                // capture finished
        double s = 0, h = 0, pk = 0;
        for (int i = 0; i < n; ++i) {
            double x = r ? 0.5 * (l[i] + r[i]) : l[i];
            if (!std::isfinite(x)) x = 0;
            lp += a * (x - lp);
            s += x * x; h += (x - lp) * (x - lp); pk = std::max(pk, std::abs(x));
        }
        if (s / n < 1e-6) return;                                       // ignore silence (-60 dBFS)
        if (p.continuous) {
            const double keep = std::exp(-n / (3.0 * fs));
            sum *= keep; high *= keep; count *= keep; peak *= std::exp(-n / (6.0 * fs));
        }
        sum += s; high += h; count += n; peak = std::max(peak, pk);
        if (count >= (p.continuous ? 0.5 : 4.0) * fs) {
            const double mean = sum / count;
            rms = (float) (10 * std::log10(mean));
            crest = (float) (20 * std::log10(std::max(1e-9, peak) / std::sqrt(mean)));
            tilt = (float) (10 * std::log10(std::max(1e-12, high / sum)));
            valid = true;
        }
    }
    double progress() const { return std::min(1.0, count / (4.0 * fs)); }
    Measurement get() const { return { rms.load(), crest.load(), tilt.load(), valid.load() }; }
    void put(const Measurement& m) { rms = m.rmsDb; crest = m.crestDb; tilt = m.tiltDb; valid = m.valid; }
private:
    double fs = 48000, a = 0, lp = 0, sum = 0, high = 0, count = 0, peak = 0;
    bool wasListening = false;
    std::atomic<float> rms { -18 }, crest { 12 }, tilt { -9 };
    std::atomic<bool> valid { false };
};

// ---------------------------------------------------------------- The whole chain
struct StudioParams {
    Params tape;
    EchoParams echo;
    SpeedParams speed;
    AdaptParams adapt;
    int drivePreset = 0;     // 0 off, 1 clean tape, 2 guitar distortion
};

class StudioEngine {
public:
    static constexpr int kChunk = 256;
    void prepare(double rate) {
        fs = rate;
        tape.prepare(fs); echo.prepare(fs); speed.prepare(fs); analyzer.prepare(fs);
        for (auto* s : { &outL, &outR }) s->prepare(fs, 0.02);
        for (auto* s : { &drive, &sat, &bias }) s->prepare(fs, 0.25);
        for (auto& d : dry) d.prepare(tape.getLatency() + 8);
        step = 1.0 / (0.01 * fs);
        reset();
    }
    void reset() {
        tape.reset(); echo.reset(); speed.reset();
        for (auto& d : dry) d.reset();
        first = true;
    }
    int getLatency() const { return tape.getLatency(); }
    float vuDb(int c) const { return tape.vuDb(c); }
    double reelRate() const { return speed.currentRate(); }

    template <typename Sample>
    void process(const StudioParams& p, Sample* left, Sample* right, int n) {
        for (int done = 0; done < n; done += kChunk)
            chunk(p, left + done, right ? right + done : nullptr, std::min(kChunk, n - done));
    }

    Analyzer analyzer;

private:
    template <typename Sample>
    void chunk(const StudioParams& p, Sample* left, Sample* right, int n) {
        double l[kChunk], r[kChunk];
        for (int i = 0; i < n; ++i) {
            l[i] = std::isfinite((double) left[i]) ? (double) left[i] : 0.0;
            r[i] = right && std::isfinite((double) right[i]) ? (double) right[i] : 0.0;
        }
        double* rp = right ? r : nullptr;
        analyzer.process(l, rp, n, p.adapt);

        const Offsets o = profileOffsets(p.adapt, analyzer.get());
        drive.target = o.driveDb; sat.target = o.sat; bias.target = o.bias;
        if (first) { drive.snap(o.driveDb); sat.snap(o.sat); bias.snap(o.bias); }
        for (int i = 0; i < n; ++i) { drive.next(); sat.next(); bias.next(); }
        auto settle = [](Smoother& s) { if (std::abs(s.v - s.target) < 1e-4) s.v = s.target; };
        settle(drive); settle(sat); settle(bias);

        Params t = p.tape;
        double db = drive.v, comp = -drive.v;
        t.sat = std::clamp(t.sat + sat.v, 0.0, 1.0);
        t.bias = std::clamp(t.bias + bias.v, -1.0, 1.0);
        if (p.drivePreset == 1) { t.sat = 0; db -= 6; comp += 6; }
        if (p.drivePreset == 2) { t.sat = 1; db += 18; comp -= 14; }
        if (db != 0) { const double g = std::pow(10.0, db / 20); t.inGainL *= g; t.inGainR *= g; }
        t.wetTrim = comp != 0 ? std::pow(10.0, comp / 20) : 1.0;

        // Output trim and bypass come after the echo, so they are applied here.
        outL.target = t.outGain; outR.target = t.outGainR;
        const double bypassTarget = t.bypass ? 1.0 : 0.0;
        t.outGain = t.outGainR = 1.0; t.bypass = false;
        if (first) { outL.snap(outL.target); outR.snap(outR.target); bypass = bypassTarget; first = false; }

        const int latency = tape.getLatency();
        double dl[kChunk], dr[kChunk];
        for (int i = 0; i < n; ++i) {
            dry[0].push(l[i]); dl[i] = dry[0].at(latency);
            if (rp) { dry[1].push(r[i]); dr[i] = dry[1].at(latency); }
        }
        tape.setParams(t);
        tape.process(l, rp, n);
        speed.set(p.speed); speed.process(l, rp, n);
        echo.set(p.echo); echo.process(l, rp, n);

        for (int i = 0; i < n; ++i) {
            const double gl = outL.next(), gr = outR.next();
            if (bypass < bypassTarget) bypass = std::min(bypassTarget, bypass + step);
            if (bypass > bypassTarget) bypass = std::max(bypassTarget, bypass - step);
            auto finish = [this](double v, double g, double d) {
                const double x = v * g;
                return bypass <= 0 ? x : bypass >= 1 ? d : x + bypass * (d - x);
            };
            left[i] = (Sample) finish(l[i], gl, dl[i]);
            if (right) right[i] = (Sample) finish(r[i], gr, dr[i]);
        }
    }

    double fs = 48000, bypass = 0, step = 0;
    bool first = true;
    Engine tape;
    Echo echo;
    Varispeed speed;
    Smoother outL, outR, drive, sat, bias;
    std::array<Delay, 2> dry;
};

} // namespace studio
