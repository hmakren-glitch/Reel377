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
        delay = -1; ph1 = ph2 = 0; idle = true; fresh = true; setLo = setHi = -1;
    }
    void set(const EchoParams& p) {
        const bool on = p.mode != 0;
        target = std::clamp(p.seconds, 0.02, 4.0) * fs;
        fb.target = on ? std::clamp(p.feedback, 0.0, 0.95) : 0.0;
        wet.target = on ? std::clamp(p.mix, 0.0, 1.0) : 0.0;
        feed.target = on ? 1.0 : 0.0;
        wear.target = std::clamp(p.wear, 0.0, 1.0);
        tapey.target = p.mode == 2 ? 1.0 : 0.0;
        if (fresh) { for (auto* s : { &fb, &wet, &feed, &wear, &tapey }) s->snap(s->target); fresh = false; }   // no fade-in when a project starts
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
                io[c][i] += m * (y - io[c][i]);                        // 100 %: only the repeats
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
    bool idle = true, fresh = true;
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
        for (auto& b : buf) b.prepare((int) (fs * 2.6) + 16);          // at most 2 s behind live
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
        const double target = p.on ? std::clamp(p.ratio, 0.0, 1.0) : 1.0;     // an insert cannot run ahead of live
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
            if (fade <= 0) {
                lag = std::clamp(lag + 1.0 - r, 0.0, fs * 2.0);
                if (lag >= fs * 2.0 && r > 0.05) fade = 1.0;                  // 2 s behind: crossfade back to live
            }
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
                fade -= 1.0 / (0.03 * fs);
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

// What Listen writes into the tape controls. Nothing here touches echo, Tape EQ, mix or speed.
struct Calibration {
    bool apply = false;
    double inDb = 0, outDb = 0, driveDb = 0, sat = 0, bias = 0, lowMidDb = 0, wow = 100, hiss = 50;   // sat/bias in -1..1
    int machine = -1, satMode = -1;                                                                   // -1 = leave as is
};

// A profile sets the direction; the measurement calibrates it to this channel.
inline Calibration calibrate(const AdaptParams& p, const Measurement& m) {
    static constexpr double inst[6][6] = {   // target RMS dBFS, sat, bias, expected tilt dB, low-mid dB, machine
        { -18, 0.20, 0.00, -9, 1.5, 0 }, { -21, 0.05, 0.10, -10, 0.0, 2 }, { -20, 0.12, 0.00, -7, 0.0, 2 },
        { -17, 0.40, 0.05, -9, 2.0, 3 }, { -17, 0.30, 0.15, -8, 3.0, 3 }, { -20, 0.08, 0.00, -9, 0.5, 2 } };
    static constexpr double sty[5][7] = {    // drive dB, sat, bias, low-mid dB, wow %, noise %, sat mode
        { 0, 0.00, -0.08, 0.0, 60, 25, 0 }, { 3, 0.12, 0.00, 1.0, 80, 40, 1 }, { -2, -0.05, 0.08, 0.5, 70, 40, 2 },
        { 1, 0.08, -0.15, 0.0, 50, 20, 4 }, { -1, 0.08, 0.25, 0.0, 150, 45, 0 } };
    Calibration c;
    const double k = std::clamp(p.amount, 0.0, 1.0);
    if (!m.valid || k <= 0) return c;
    const int ii = std::clamp(p.instrument, 0, 5), si = std::clamp(p.style, 0, 4);
    const auto& i = inst[ii];
    const auto& s = sty[si];
    c.apply = true;
    const double peak = (double) m.rmsDb + (double) m.crestDb;
    double gain = std::clamp(i[0] - (double) m.rmsDb, -12.0, 12.0);
    gain = std::max(-12.0, std::min(gain, -3.0 - peak));             // never push peaks above -3 dBFS
    c.inDb = k * gain;
    c.outDb = -c.inDb;                                               // same loudness in the mix
    c.driveDb = k * s[0];
    c.sat = k * std::clamp(i[1] + s[1], 0.0, 1.0);
    c.bias = k * std::clamp(i[2] + s[2] + std::clamp(((double) m.tiltDb - i[3]) / 24.0, -0.2, 0.2), -1.0, 1.0);
    const double dark = (double) m.tiltDb < i[3] - 6.0 ? 0.3 : 1.0;  // already thick: add little low-mid
    c.lowMidDb = k * dark * (i[4] + s[3]);
    c.wow = 100 + k * (s[4] - 100);
    c.hiss = 50 + k * (s[5] - 50);
    if (k >= 0.25) {                                                 // switches only move with a real amount
        c.machine = (int) i[5];
        if (si == 1 && ii == 3) c.machine = 1;                       // rock electric guitar: dirty reel
        if (si == 4) c.machine = 0;
        c.satMode = (int) s[6];
    }
    return c;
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
            ++serial;
        }
    }
    double progress() const { return std::min(1.0, count / (4.0 * fs)); }
    Measurement get() const { return { rms.load(), crest.load(), tilt.load(), valid.load() }; }
    int resultCount() const { return serial.load(); }
private:
    double fs = 48000, a = 0, lp = 0, sum = 0, high = 0, count = 0, peak = 0;
    bool wasListening = false;
    std::atomic<float> rms { -18 }, crest { 12 }, tilt { -9 };
    std::atomic<bool> valid { false };
    std::atomic<int> serial { 0 };
};

// ---------------------------------------------------------------- The whole chain
struct StudioParams {
    Params tape;
    EchoParams echo;
    SpeedParams speed;
    AdaptParams adapt;
    int drivePreset = 0;     // 0 off, 1 clean tape, 2 guitar distortion
    double driveDb = 0;      // extra record level, mostly level compensated
};

class StudioEngine {
public:
    static constexpr int kChunk = 256;
    void prepare(double rate) {
        fs = rate;
        for (auto* e : machines()) e->prepare(fs);
        echo.prepare(fs); speed.prepare(fs); analyzer.prepare(fs);
        for (auto* s : { &outL, &outR }) s->prepare(fs, 0.02);
        drive.prepare(fs, 0.05);
        for (auto& d : dry) d.prepare(getLatency() + 8);
        step = 1.0 / (0.01 * fs);
        reset();
    }
    void reset() {
        for (auto* e : machines()) e->reset();
        active = &classicA; incoming = nullptr; machine = -1; warm = 0; mixIn = 0;
        echo.reset(); speed.reset();
        for (auto& d : dry) d.reset();
        first = true;
    }
    int getLatency() const { return classicA.getLatency(); }
    float vuDb(int c) const { return active->vuDb(c); }
    bool switching() const { return incoming != nullptr; }
    double reelRate() const { return speed.currentRate(); }

    template <typename Sample>
    void process(const StudioParams& p, Sample* left, Sample* right, int n) {
        for (int done = 0; done < n; done += kChunk)
            chunk(p, left + done, right ? right + done : nullptr, std::min(kChunk, n - done));
    }

    Analyzer analyzer;
    int recoveries = 0;

private:
    template <typename Sample>
    void chunk(const StudioParams& p, Sample* left, Sample* right, int n) {
        double l[kChunk], r[kChunk];
        for (int i = 0; i < n; ++i) {
            l[i] = safe((double) left[i]);
            r[i] = right ? safe((double) right[i]) : 0.0;
        }
        double* rp = right ? r : nullptr;
        analyzer.process(l, rp, n, p.adapt);

        drive.target = p.driveDb;
        if (first) drive.snap(p.driveDb);
        for (int i = 0; i < n; ++i) drive.next();
        if (std::abs(drive.v - drive.target) < 1e-4) drive.v = drive.target;

        Params t = p.tape;
        double db = drive.v, comp = -0.85 * drive.v;
        if (p.drivePreset == 1) { t.sat = 0; db -= 6; comp += 6; }
        if (p.drivePreset == 2) { t.sat = 1; db += 18; comp -= 14; }
        if (db != 0) { const double g = std::pow(10.0, db / 20); t.inGainL *= g; t.inGainR *= g; }
        t.wetTrim = comp != 0 ? std::pow(10.0, comp / 20) : 1.0;

        // Output trim and bypass come after the echo, so they are applied here.
        outL.target = t.outGain; outR.target = t.outGainR;
        const double bypassTarget = t.bypass ? 1.0 : 0.0;
        t.outGain = t.outGainR = 1.0; t.bypass = false;
        if (first) { outL.snap(outL.target); outR.snap(outR.target); bypass = bypassTarget; first = false; }

        const int latency = getLatency();
        double dl[kChunk], dr[kChunk];
        for (int i = 0; i < n; ++i) {
            dry[0].push(l[i]); dl[i] = dry[0].at(latency);
            if (rp) { dry[1].push(r[i]); dr[i] = dry[1].at(latency); }
        }
        runTape(t, l, rp, n);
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
        bool broken = false;                          // never hand NaN/Inf to the host, and recover
        for (int i = 0; i < n; ++i)
            if (!std::isfinite((double) left[i]) || (right && !std::isfinite((double) right[i]))) broken = true;
        if (broken) {
            for (int i = 0; i < n; ++i) { left[i] = 0; if (right) right[i] = 0; }
            reset(); ++recoveries;
        }
    }

    // Machine changes run the new machine silently for 20 ms, then crossfade for 30 ms.
    void runTape(Params t, double* l, double* r, int n) {
        const int wanted = std::clamp(t.machine, 0, 3);
        if (machine < 0) { machine = wanted; active = wanted == 2 ? (Machinery*) &master : (Machinery*) &classicA; }
        else if (wanted != machine && incoming == nullptr) {
            incoming = wanted == 2 ? (Machinery*) &master : active == &classicA ? (Machinery*) &classicB : (Machinery*) &classicA;
            incoming->reset(); next = wanted; warm = (int) (0.02 * fs); mixIn = 0;
        }
        if (incoming == nullptr) { t.machine = machine; active->setParams(t); active->process(l, r, n); return; }
        double l2[kChunk], r2[kChunk];
        std::copy(l, l + n, l2);
        if (r) std::copy(r, r + n, r2);
        t.machine = machine; active->setParams(t); active->process(l, r, n);
        t.machine = next; incoming->setParams(t); incoming->process(l2, r ? r2 : nullptr, n);
        for (int i = 0; i < n; ++i) {
            if (warm > 0) { --warm; continue; }
            mixIn = std::min(1.0, mixIn + 1.0 / (0.03 * fs));
            l[i] += mixIn * (l2[i] - l[i]);
            if (r) r[i] += mixIn * (r2[i] - r[i]);
        }
        if (mixIn >= 1.0) { active = incoming; incoming = nullptr; machine = next; }
    }
    std::array<Machinery*, 3> machines() { return { &classicA, &classicB, &master }; }
    static double safe(double x) { return std::isfinite(x) ? std::clamp(x, -16.0, 16.0) : 0.0; }   // +24 dBFS
    double fs = 48000, bypass = 0, step = 0;
    bool first = true;
    Engine<4> classicA, classicB;
    Engine<8> master;
    Machinery* active = &classicA;
    Machinery* incoming = nullptr;
    int machine = -1, next = 0, warm = 0;
    double mixIn = 0;
    Echo echo;
    Varispeed speed;
    Smoother outL, outR, drive;
    std::array<Delay, 2> dry;
};

} // namespace studio
