// Framework-independent DSP core (C++17). No allocations after prepare().
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio {

constexpr double kPi = 3.14159265358979323846;
constexpr int kOS = 4;                 // oversampling factor
constexpr int kTaps = 129;             // linear-phase FIR, at the oversampled rate
constexpr int kOsLatency = (kTaps - 1) / kOS;   // up + down, in base samples (= 32)
constexpr double kRefPeak = 0.125892541;        // 0 VU = sine at -18 dBFS peak

struct Params {
    double inGainL = 1.0, inGainR = 1.0, outGain = 1.0; // linear
    int speed = 0;        // 0 = 7.5, 1 = 3.75, 2 = 1.875 ips
    int tape = 0;         // 0 = Normal, 1 = Special
    bool tapeMonitor = true;
    double mix = 1.0;     // 0..1
    double hiss = 0.5;    // 1.0 = service manual S/N
    double wow = 1.0;     // 1.0 = service manual wow & flutter limit
    // Added in 0.2. Neutral values reproduce the 0.1 sound sample for sample.
    double outGainR = 1.0; // linear; the caller copies outGain here when outputs are linked
    double bias = 0.0;     // -1 under-bias .. 0 calibrated .. +1 over-bias
    double sat = 0.0;      // 0..1 extra record-level saturation
    bool bypass = false;   // latency-aligned input, untouched
    // Studio additions. Neutral values reproduce v1 exactly.
    double wetTrim = 1.0;  // tape path only, used to level-compensate added drive
    bool tapeEq = false;   // only the eqLo..eqHi band reaches the saturator
    double eqLo = 120.0, eqHi = 6000.0;
    int satMode = 0;       // 0 TC-377 Warm (= v1), 1 Tape Drive, 2 Soft Tube, 3 Hard/Console, 4 Crisp 80s
};

struct Smoother {
    double v = 0, target = 0, a = 0;
    void prepare(double fs, double seconds) { a = 1.0 - std::exp(-1.0 / (seconds * fs)); }
    void snap(double x) { v = target = x; }
    double next() { v += a * (target - v); return v; }
};

// Direct form II transposed biquad
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set(double B0, double B1, double B2, double A0, double A1, double A2) {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void lowpass(double fs, double f, double q) {
        const double w = 2 * kPi * std::min(f, 0.45 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass(double fs, double f, double q) {
        const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak(double fs, double f, double q, double dB) {
        const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q), A = std::pow(10.0, dB / 40);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void highShelf(double fs, double f, double dB) {          // RBJ, S = 0.7; 0 dB is an exact identity
        const double w = 2 * kPi * std::min(f, 0.45 * fs) / fs, c = std::cos(w), A = std::pow(10.0, dB / 40);
        const double al = std::sin(w) / 2 * std::sqrt((A + 1 / A) * (1 / 0.7 - 1) + 2), k = 2 * std::sqrt(A) * al;
        set(A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
            (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
    }
    // (1 + sT1) / (1 + sT2), bilinear. inverse == true swaps zero and pole.
    void shelf(double fs, double t1, double t2, bool inverse) {
        const double k1 = 2 * fs * t1, k2 = 2 * fs * t2;
        if (!inverse) set(1 + k1, 1 - k1, 0, 1 + k2, 1 - k2, 0);
        else          set(1 + k2, 1 - k2, 0, 1 + k1, 1 - k1, 0);
    }
};

// Windowed-sinc 4x up/down sampler (Kaiser, cutoff at base Nyquist)
struct Oversampler {
    std::array<double, kTaps> h{}, up{}, down{};
    int upPos = 0, downPos = 0;
    static double bessel0(double x) {
        double s = 1, t = 1;
        for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
        return s;
    }
    void prepare() {
        const double beta = 8.0, fc = 0.5 / kOS;
        const int m = (kTaps - 1) / 2;
        double sum = 0;
        for (int n = 0; n < kTaps; ++n) {
            const double k = n - m, r = k / m;
            const double sinc = (n == m) ? 2 * fc : std::sin(2 * kPi * fc * k) / (kPi * k);
            h[n] = sinc * bessel0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / bessel0(beta);
            sum += h[n];
        }
        for (auto& c : h) c /= sum;
        reset();
    }
    void reset() { up.fill(0); down.fill(0); upPos = downPos = 0; }
    static void push(std::array<double, kTaps>& b, int& p, double x) { b[p] = x; p = (p + 1) % kTaps; }
    double dot(const std::array<double, kTaps>& b, int p) const {
        double y = 0; int i = p;
        for (int n = 0; n < kTaps; ++n) { i = (i == 0) ? kTaps - 1 : i - 1; y += h[n] * b[i]; }
        return y;
    }
    void upsample(double x, double out[kOS]) {
        for (int j = 0; j < kOS; ++j) { push(up, upPos, j == 0 ? x * kOS : 0.0); out[j] = dot(up, upPos); }
    }
    double downsample(const double in[kOS]) {
        double y = 0;
        for (int j = 0; j < kOS; ++j) { push(down, downPos, in[j]); if (j == 0) y = dot(down, downPos); }
        return y;
    }
};

// 4th-order Linkwitz-Riley split; low + high is an all-pass (flat magnitude).
struct LR4 {
    Biquad l1, l2, h1, h2;
    void set(double fs, double f) { l1.lowpass(fs, f, 0.70710678); l2.lowpass(fs, f, 0.70710678); h1.highpass(fs, f, 0.70710678); h2.highpass(fs, f, 0.70710678); }
    void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
    double low(double x) { return l2.process(l1.process(x)); }
    double high(double x) { return h2.process(h1.process(x)); }
};

struct Delay {
    std::vector<double> buf; int w = 0;
    void prepare(int size) { buf.assign((size_t) size, 0.0); w = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0); w = 0; }
    void push(double x) { buf[(size_t) w] = x; w = (w + 1) % (int) buf.size(); }
    double at(int d) const { const int n = (int) buf.size(); return buf[(size_t) ((w - 1 - d + 2 * n) % n)]; }
    double read(double d) const {           // cubic (Catmull-Rom)
        const int i = (int) d; const double f = d - i;
        const double a = at(i - 1), b = at(i), c = at(i + 1), e = at(i + 2);
        return b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
};

// Response targets per [tape][speed]. Upper limit is treated as the -3 dB point.
// Special @ 1.875 was illegible in the manual scan: 10 kHz is an assumption.
constexpr double kHfLimit[2][3] = { { 25000, 17000, 9000 }, { 30000, 20000, 10000 } };
constexpr double kLfLimit[2][3] = { { 20, 30, 30 }, { 20, 30, 30 } };
constexpr double kEqTau[3]   = { 50e-6, 90e-6, 90e-6 };        // NAB (not from the manual)
constexpr double kBumpHz[3]  = { 60, 42, 32 };                 // assumption
constexpr double kBumpDb[3]  = { 1.5, 1.1, 0.8 };              // assumption
constexpr double kWowRms[3]  = { 0.0009, 0.0012, 0.0017 };     // manual: 0.09/0.12/0.17 %
constexpr double kSnrDb[2]   = { 52, 55 };                     // manual
constexpr double kDrive[2]   = { 3.0, 2.6 };                   // tuned for ~1.2 % THD at 0 VU
// Bias and saturation behaviour: generic analogue-tape tendencies, not TC-377 measurements.
constexpr double kBiasShelfHz[3] = { 6000, 4000, 2500 };       // slower tape: bias reaches lower
constexpr double kBiasShelfDb = 3.5;                           // +/- treble at full under/over bias

class Channel {
public:
    void prepare(double fs, int latency) {
        os.prepare();
        dry.prepare(latency + 8);
        line.prepare(latency + (int) (0.02 * fs) + 8);
        reset();
    }
    void reset() {
        os.reset(); dry.reset(); line.reset();
        for (auto* f : { &pre, &de, &lp, &hp, &bump, &dc, &biasEq, &air }) f->reset();
        prevX = prevBand = 0; low = env = 0;
        for (auto* f : { &xLo, &xHi, &apHi }) f->reset();
    }
    void setBiasEq(double fsOs, int speed, double bias) {
        biasEq.highShelf(fsOs, kBiasShelfHz[speed], -kBiasShelfDb * bias);
        split = 1.0 - std::exp(-2 * kPi * 5000.0 / fsOs);
        release = 1.0 - std::exp(-1.0 / (0.008 * fsOs));
    }
    void setCrossover(double fsOs, double lo, double hi) { xLo.set(fsOs, lo); xHi.set(fsOs, hi); apHi.set(fsOs, hi); }
    void resetCrossover() { xLo.reset(); xHi.reset(); apHi.reset(); prevBand = prevX; }
    // Saturation characters (design choices, not measurements of specific devices).
    // Every curve has unity gain for small signals, so switching does not jump in level.
    static double curve(int mode, double x, double a, double b) {
        switch (mode) {
            case 1: return shape(x, 1.9 * a, b);                         // Tape Drive: earlier, denser
            case 2: return shape(x, 0.9 * a, b + 0.4);                    // Soft Tube: even harmonics
            case 3: {                                                     // Hard/Console: clean, then a firm knee
                const double k = 0.7 * a, u = std::clamp(k * x, -1.5, 1.5);
                return (u - 4.0 * u * u * u / 27.0) / k;
            }
            case 4: return shape(x, 0.6 * a, 0.02);                      // Crisp 80s: more headroom
            default: return shape(x, a, b);
        }
    }
    // Hysteresis, bias kink and record saturation.
    double record(double r, double& prev, double drive, double bias, double sat) const {
        const double slope = (r - prev) * 20.0;                  // crude hysteresis: lag by direction
        prev = r;
        r -= 0.006 * (1.0 + 4.0 * sat) * std::tanh(slope) * std::min(1.0, std::abs(r) * 8.0);
        const double under = std::max(0.0, -bias), over = std::max(0.0, bias);
        if (under > 0) {                                          // crossover-like kink: odd harmonics
            const double d = 0.07 * under, knee = 0.012;
            r = (r - d * knee * std::tanh(r / knee)) / (1.0 - 0.5 * d);
        }
        const double dr = drive * (1.0 + 2.0 * sat) * (1.0 + 0.5 * under - 0.3 * over); // saturation point
        const double b = std::max(0.0, 0.03 + 0.05 * bias);        // even harmonics
        const double y = curve(mode, r, dr, b);
        return modeFade > 0 ? y + modeFade * (curve(oldMode, r, dr, b) - y) : y;
    }
    void setVoicing(double fsOs, int speed, int tape) {
        const double tau = kEqTau[speed], t2 = tau / (tape ? 3.5 : 4.0);
        pre.shelf(fsOs, tau, t2, false);     // record EQ into the "tape"
        de.shelf(fsOs, tau, t2, true);       // exact inverse on playback
        lp.lowpass(fsOs, kHfLimit[tape][speed], 0.7071);
        hp.highpass(fsOs, kLfLimit[tape][speed] * 0.65, 0.7071);
        bump.peak(fsOs, kBumpHz[speed], 1.1, kBumpDb[speed] * (tape ? 0.85 : 1.0));
        dc.highpass(fsOs, 5.0, 0.7071);
    }
    static double shape(double x, double a, double b) {
        const double t = std::tanh(b);
        return (std::tanh(a * x + b) - t) / (a * (1 - t * t));   // unity small-signal gain
    }
    // Returns the signal on the record/playback path, OS latency included.
    double tapeSample(double x, double drive, double tapeMix, double bias, double sat, double eqMix, double hfAllowed) {
        double up[kOS];
        os.upsample(x, up);
        for (double& s : up) {
            const double preamp = shape(s, 0.35, 0.02);          // always in circuit
            const double r = pre.process(preamp);
            double sum = 0;
            if (eqMix < 1.0) sum = record(r, prevX, drive, bias, sat);
            if (eqMix > 0.0) {                                    // saturate the chosen band only
                const double lo = xLo.low(r), rest = xLo.high(r);
                const double mid = xHi.low(rest), top = xHi.high(rest);
                const double split = apHi.low(lo) + apHi.high(lo) + top + record(mid, prevBand, drive, bias, sat);
                sum = eqMix >= 1.0 ? split : sum + eqMix * (split - sum);
                if (eqMix >= 1.0) prevX = r;
            }
            double y = de.process(sum);
            y = lp.process(hp.process(bump.process(y)));
            y = biasEq.process(y);
            if (airDb > 0) y = air.process(y);
            low += split * (y - low);                         // level-dependent treble loss
            const double hf = y - low;
            env += (std::abs(hf) > env ? 0.25 : release) * (std::abs(hf) - env);
            const double k = (4.0 * sat + 3.0 * std::max(0.0, bias)) * hfAllowed * (1.0 - 0.25 * airDb);   // Crisp keeps its top
            y -= hf * (1.0 - 1.0 / (1.0 + k * env));
            s = dc.process(preamp + tapeMix * (y - preamp));
        }
        return os.downsample(up);
    }
    Oversampler os; Delay dry, line;
    Biquad pre, de, lp, hp, bump, dc, biasEq, air;
    int mode = 0, oldMode = 0;
    double modeFade = 0, airDb = 0;
    LR4 xLo, xHi, apHi;
    double prevX = 0, prevBand = 0, low = 0, env = 0, split = 0, release = 0;
};

class Engine {
public:
    void prepare(double sampleRate) {
        fs = sampleRate;
        baseDelay = (int) std::lround(0.004 * fs);              // room for wow & flutter
        latency = kOsLatency + baseDelay;
        for (auto& c : ch) c.prepare(fs, latency);
        for (auto* s : smoothers()) s->prepare(fs, 0.02);
        bypassStep = 1.0 / (0.01 * fs);
        vuA = 1.0 - std::exp(-1.0 / (0.065 * fs));              // ~300 ms to 99 %
        eqOn.prepare(fs, 0.01); eqLo.prepare(fs, 0.03); eqHi.prepare(fs, 0.03);
        speed = tape = -1;
        first = true;
        reset();
    }
    void reset() {
        for (auto& c : ch) c.reset();
        phase.fill(0); noise1 = noise2 = mod = 0; vu = { 0, 0 }; rng = 0x1234567u;
        control = 0; eqBias = 99; first = true; setLo = setHi = -1; eqWas = false;
        satMode = -1; modeFade = 0;
    }
    int getLatency() const { return latency; }
    float vuDb(int c) const { return (float) (20 * std::log10(std::max(1e-6, vu[(size_t) c] / (kRefPeak * 2 / kPi)))); }

    void setParams(const Params& p) {
        gL.target = p.inGainL; gR.target = p.inGainR; gOut.target = p.outGain;
        gOutR.target = p.outGainR; bias.target = p.bias; sat.target = p.sat;
        bypassTarget = p.bypass ? 1.0 : 0.0;
        wetTrim.target = p.wetTrim;
        eqOn.target = p.tapeEq ? 1.0 : 0.0;
        eqLo.target = std::clamp(p.eqLo, 20.0, 2000.0); eqHi.target = std::clamp(p.eqHi, 1000.0, 16000.0);
        mix.target = p.mix; hiss.target = p.hiss; wow.target = p.wow;
        monitor.target = p.tapeMonitor ? 1.0 : 0.0;
        drive.target = kDrive[p.tape];
        const int wanted = std::clamp(p.satMode, 0, 4);
        if (satMode < 0) { satMode = oldMode = wanted; modeFade = 0; for (auto& c : ch) applyMode(c); }
        else if (wanted != satMode && modeFade <= 0) { oldMode = satMode; satMode = wanted; modeFade = 1.0; }
        if (p.speed != speed || p.tape != tape) {
            speed = p.speed; tape = p.tape;
            for (auto& c : ch) c.setVoicing(fs * kOS, speed, tape);
            eqBias = 99;                                    // retune the bias shelf
        }
        if (first) {
            for (auto* s : smoothers()) s->snap(s->target);
            bypassMix = bypassTarget;
            eqOn.snap(eqOn.target); eqLo.snap(eqLo.target); eqHi.snap(eqHi.target);
            first = false;
        }
    }

    template <typename Sample>
    void process(Sample* left, Sample* right, int n) {
        for (int i = 0; i < n; ++i) {
            const double g[2] = { gL.next(), gR.next() };
            const double out[2] = { gOut.next(), gOutR.next() };
            const double bs = bias.next(), st = sat.next();
            if (bypassMix < bypassTarget) bypassMix = std::min(bypassTarget, bypassMix + bypassStep);
            if (bypassMix > bypassTarget) bypassMix = std::max(bypassTarget, bypassMix - bypassStep);
            if (control-- <= 0) {                             // control rate: retune only on change
                control = 31;
                if (std::abs(bs - eqBias) > 1e-4 || (bias.target == 0 && eqBias != 0 && std::abs(bs) < 1e-4)) {
                    eqBias = std::abs(bs) < 1e-4 ? 0.0 : bs;
                    for (auto& c : ch) c.setBiasEq(fs * kOS, speed, eqBias);
                }
            }
            if (modeFade > 0) modeFade = std::max(0.0, modeFade - 1.0 / (0.02 * fs));
            for (auto& c : ch) applyMode(c);
            const double biasNow = std::abs(bs) < 1e-4 ? 0.0 : bs;
            const double wt = wetTrim.next();
            double em = eqOn.next(), lo = eqLo.next(), hi = eqHi.next();
            em = em < 1e-5 ? 0.0 : em > 1 - 1e-5 ? 1.0 : em;
            if (em > 0) {
                if (!eqWas) { for (auto& c : ch) c.resetCrossover(); setLo = -1; }
                if ((control == 31 || setLo < 0) && (std::abs(lo - setLo) > 0.5 || std::abs(hi - setHi) > 0.5)) {
                    setLo = lo; setHi = hi;
                    for (auto& c : ch) c.setCrossover(fs * kOS, lo, std::max(hi, lo * 1.5));
                }
            }
            eqWas = em > 0;
            const double hfAllowed = 1.0 - em * std::clamp((6000.0 - hi) / 2000.0, 0.0, 1.0);
            const double m = mix.next(), h = hiss.next(), w = wow.next();
            const double mon = monitor.next(), drv = drive.next();
            // slew limit avoids clicks when the speed selector is switched
            mod += std::clamp(transportDelay() * w * mon - mod, -0.01, 0.01); // samples, shared: one tape
            Sample* io[2] = { left, right };
            for (int c = 0; c < 2; ++c) {
                if (io[c] == nullptr) continue;
                auto& chn = ch[(size_t) c];
                double in = io[c][i];
                if (!std::isfinite(in)) in = 0;
                chn.dry.push(in);
                double y = chn.tapeSample(in * g[c], drv, mon, biasNow, st < 1e-4 ? 0.0 : st, em, hfAllowed);
                y += mon * h * whiteNoise() * kRefPeak * 0.7071 * std::pow(10.0, -kSnrDb[tape] / 20) * 1.732;
                chn.line.push(y);
                y = chn.line.read(std::max(1.0, baseDelay + mod));
                vu[(size_t) c] += vuA * (std::abs(y) - vu[(size_t) c]);
                const double d = chn.dry.at(latency);
                const double processed = (d + m * (y * wt - d)) * out[c];
                io[c][i] = (Sample) (bypassMix <= 0 ? processed : bypassMix >= 1 ? d : processed + bypassMix * (d - processed));
            }
        }
    }

private:
    void applyMode(Channel& c) {
        c.mode = satMode; c.oldMode = oldMode; c.modeFade = modeFade;
        const double air = 3.5 * ((satMode == 4 ? 1.0 - modeFade : 0.0) + (oldMode == 4 ? modeFade : 0.0));
        if (std::abs(air - c.airDb) > 0.05 || (air == 0 && c.airDb != 0)) {
            c.airDb = air;
            c.air.highShelf(fs * kOS, 5000.0, air);
        }
    }
    std::array<Smoother*, 12> smoothers() { return { &wetTrim, &gL, &gR, &gOut, &gOutR, &mix, &hiss, &wow, &monitor, &drive, &bias, &sat }; }
    double whiteNoise() {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (double) rng / 2147483648.0 - 1.0;
    }
    // Delay modulation from the transport: one synchronous motor -> belt/idler ->
    // stepped flywheel (capstan) -> take-up belt. Rotation rates are estimates;
    // only the total RMS speed error comes from the manual.
    double transportDelay() {
        static constexpr double ratio[3] = { 1.0, 0.5, 0.25 };
        const double v = ratio[speed];
        const double hz[5]    = { 0.7, 7.0 * v, 11.0 * std::sqrt(v), 25.0, 1.9 * v + 0.2 }; // reel, capstan, idler, motor, belt
        const double share[5] = { 0.45, 0.65, 0.40, 0.25, 0.38 };
        double d = 0;
        for (int k = 0; k < 5; ++k) {
            phase[(size_t) k] += hz[k] / fs;
            if (phase[(size_t) k] >= 1) phase[(size_t) k] -= 1;
            // delay amplitude that gives this component's share of the RMS speed error
            d += kWowRms[speed] * share[k] * std::sqrt(2.0) / (2 * kPi * hz[k]) * fs * std::sin(2 * kPi * phase[(size_t) k]);
        }
        const double a = 1.0 - std::exp(-2 * kPi * 3.0 / fs);
        noise1 += a * (whiteNoise() - noise1);
        noise2 += a * (noise1 - noise2);
        d += noise2 * kWowRms[speed] * fs * 0.6;
        const double lim = baseDelay - 2.0;
        return std::clamp(d, -lim, lim);
    }

    double fs = 48000, vuA = 0, noise1 = 0, noise2 = 0, mod = 0;
    int latency = 0, baseDelay = 0, speed = -1, tape = -1;
    bool first = true;
    std::uint32_t rng = 0x1234567u;
    std::array<double, 5> phase{};
    std::array<double, 2> vu{};
    std::array<Channel, 2> ch;
    Smoother wetTrim, eqOn, eqLo, eqHi;
    double setLo = -1, setHi = -1;
    bool eqWas = false;
    int satMode = -1, oldMode = 0;
    double modeFade = 0;
    Smoother gL, gR, gOut, gOutR, mix, hiss, wow, monitor, drive, bias, sat;
    double bypassMix = 0, bypassTarget = 0, bypassStep = 0, eqBias = 99;
    int control = 0;
};

} // namespace studio
