#include "../Source/TapeEngine.h"
#include <chrono>
#include <cstdio>
using namespace reel;

static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  [%s] %s\n", ok ? "OK" : "FAIL", what); if (!ok) ++fails; }

static std::vector<double> run(Params p, double fs, double f, double amp, int n) {
    Engine e; e.prepare(fs); e.setParams(p);
    std::vector<double> l((size_t) n), r((size_t) n);
    for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = amp * std::sin(2 * kPi * f * i / fs);
    for (int i = 0; i < n; i += 512) e.process(l.data() + i, r.data() + i, std::min(512, n - i));
    return l;
}
// amplitude of one frequency over the last N samples (Hann window)
static double tone(const std::vector<double>& x, double fs, double f, int N) {
    double re = 0, im = 0, ws = 0;
    for (int i = 0; i < N; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * kPi * i / N), v = w * x[x.size() - (size_t) N + (size_t) i];
        re += v * std::cos(2 * kPi * f * i / fs); im += v * std::sin(2 * kPi * f * i / fs); ws += w;
    }
    return 2 * std::sqrt(re * re + im * im) / ws;
}
static double db(double x) { return 20 * std::log10(x + 1e-15); }

int main() {
    const double fs = 48000; const int N = 48000;
    Params clean; clean.wow = 0; clean.hiss = 0;

    std::printf("Response re 1 kHz (dB), -20 dB below 0 VU, fs 96k\n");
    for (int t = 0; t < 2; ++t) for (int s = 0; s < 3; ++s) {
        Params p = clean; p.tape = t; p.speed = s;
        const double a = kRefPeak * 0.1, f96 = 96000;
        const double ref = tone(run(p, f96, 1000, a, 2 * 96000), f96, 1000, 96000);
        auto rel = [&](double f) { return db(tone(run(p, f96, f, a, 2 * 96000), f96, f, 96000) / ref); };
        const double lf = rel(kLfLimit[t][s]), hf = rel(kHfLimit[t][s]);
        std::printf("  %s speed %d: %5.0f Hz %6.2f | %5.0f Hz %6.2f\n", t ? "SPECIAL" : "NORMAL ", s, kLfLimit[t][s], lf, kHfLimit[t][s], hf);
        check(std::abs(lf) <= 3.5 && hf <= 0.5 && hf >= -3.5, "within about 3 dB of limits");
    }

    std::printf("THD at 0 VU, 1 kHz\n");
    for (int t = 0; t < 2; ++t) {
        Params p = clean; p.tape = t;
        auto y = run(p, fs, 1000, kRefPeak, 2 * N);
        double h = 0; for (int k = 2; k <= 8; ++k) h += std::pow(tone(y, fs, 1000.0 * k, N), 2);
        const double thd = 100 * std::sqrt(h) / tone(y, fs, 1000, N);
        std::printf("  %s: %.2f %%\n", t ? "SPECIAL" : "NORMAL", thd);
        check(thd > 0.7 && thd < 1.7, "near 1.2 %");
    }

    std::printf("Aliasing: 7 kHz driven +12 dB over 0 VU\n");
    {
        Params p = clean; p.inGainL = p.inGainR = 4.0;
        auto y = run(p, fs, 7000, kRefPeak, 2 * N);
        const double f0 = tone(y, fs, 7000, N);
        double worst = -300;
        // 5th and 7th harmonics (35k, 49k) would fold to 13k and 1k without oversampling
        for (double f : { 13000.0, 1000.0, 6000.0, 8000.0 }) worst = std::max(worst, db(tone(y, fs, f, N) / f0));
        std::printf("  worst alias: %.1f dBc\n", worst);
        check(worst < -60, "aliases below -60 dBc");
    }

    std::printf("Wow & flutter (unweighted RMS, 3 kHz tone, 20 s)\n");
    for (int s = 0; s < 3; ++s) {
        Params p = clean; p.wow = 1; p.speed = s;
        auto y = run(p, fs, 3000, kRefPeak * 0.3, 21 * N);
        std::vector<double> z;                                   // rising zero crossings
        for (size_t i = (size_t) N; i < y.size(); ++i)
            if (y[i - 1] < 0 && y[i] >= 0) z.push_back((double) i - 1 + y[i - 1] / (y[i - 1] - y[i]));
        double sum = 0; int cnt = 0;
        for (size_t i = 8; i < z.size(); i += 8) { const double d = 8 * fs / (z[i] - z[i - 8]) / 3000 - 1; sum += d * d; ++cnt; }
        const double rms = std::sqrt(sum / cnt);
        std::printf("  speed %d: %.3f %% (manual limit %.2f %%)\n", s, 100 * rms, 100 * kWowRms[s]);
        check(rms > 0.6 * kWowRms[s] && rms < 1.3 * kWowRms[s], "near manual figure");
    }

    std::printf("Latency\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 }) {
        Engine e; e.prepare(sr); Params p = clean; p.tapeMonitor = false; e.setParams(p);
        std::vector<double> l(4096, 0), r(4096, 0); l[0] = r[0] = 0.01;
        e.process(l.data(), r.data(), 4096);
        int pk = 0; for (int i = 1; i < 4096; ++i) if (std::abs(l[(size_t) i]) > std::abs(l[(size_t) pk])) pk = i;
        std::printf("  %.0f Hz: reported %d, measured %d\n", sr, e.getLatency(), pk);
        check(pk == e.getLatency(), "latency matches");
    }

    std::printf("Source vs Tape level at 0 VU\n");
    {
        Params a = clean, b = clean; b.tapeMonitor = false;
        const double d = db(tone(run(a, fs, 1000, kRefPeak, 2 * N), fs, 1000, N) / tone(run(b, fs, 1000, kRefPeak, 2 * N), fs, 1000, N));
        std::printf("  difference: %.2f dB\n", d);
        check(std::abs(d) < 0.5, "level matched");
    }

    std::printf("Robustness and CPU\n");
    {
        Engine e; e.prepare(fs); Params p; e.setParams(p);
        std::vector<float> l(512), r(512); bool finite = true;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < 938; ++b) {           // ~10 s of audio
            if (b % 50 == 0) { p.speed = (b / 50) % 3; p.tape = (b / 50) % 2; p.tapeMonitor = (b / 100) % 2; p.inGainL = p.inGainR = 8; e.setParams(p); }
            for (int i = 0; i < 512; ++i) l[(size_t) i] = r[(size_t) i] = (float) std::sin(0.05 * i);
            e.process(l.data(), r.data(), 512);
            for (float v : l) finite = finite && std::isfinite(v) && std::abs(v) < 8;
        }
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  %.1f %% of one core (this Linux box, 48k stereo)\n", sec / 10.0 * 100);
        check(finite, "no NaN/blow-up while switching");
    }
    auto thdAt = [&](Params p, double amp, double* h2, double* h3) {
        auto y = run(p, fs, 1000, amp, 2 * N);
        const double f0 = tone(y, fs, 1000, N);
        double h = 0; for (int k = 2; k <= 8; ++k) h += std::pow(tone(y, fs, 1000.0 * k, N), 2);
        if (h2) *h2 = db(tone(y, fs, 2000, N) / f0);
        if (h3) *h3 = db(tone(y, fs, 3000, N) / f0);
        return 100 * std::sqrt(h) / f0;
    };

    std::printf("Bias (-100 / 0 / +100) at 0 VU\n");
    {
        double thd[3], h2[3], h3[3], hf[3]; int i = 0;
        for (double b : { -1.0, 0.0, 1.0 }) {
            Params p = clean; p.bias = b;
            thd[i] = thdAt(p, kRefPeak, &h2[i], &h3[i]);
            hf[i] = db(tone(run(p, fs, 10000, kRefPeak * 0.1, 2 * N), fs, 10000, N) / tone(run(p, fs, 1000, kRefPeak * 0.1, 2 * N), fs, 1000, N));
            std::printf("  bias %+4.0f: THD %.2f %%  H2 %.1f dB  H3 %.1f dB  10 kHz %.2f dB\n", 100 * b, thd[i], h2[i], h3[i], hf[i]);
            ++i;
        }
        check(hf[0] > hf[1] + 1.5 && hf[2] < hf[1] - 1.5, "under-bias brighter, over-bias darker");
        check(thd[0] > thd[1] && h3[0] > h3[1], "under-bias adds odd-order distortion");
        check(h2[2] - h3[2] > h2[1] - h3[1], "over-bias leans even");
    }

    std::printf("Saturation 0 / 50 / 100\n");
    {
        double last = 0, comp[3]; bool rising = true; int i = 0;
        for (double s : { 0.0, 0.5, 1.0 }) {
            Params p = clean; p.sat = s;
            const double thd = thdAt(p, kRefPeak, nullptr, nullptr);
            comp[i] = db(tone(run(p, fs, 1000, kRefPeak * 4, 2 * N), fs, 1000, N) / (4 * kRefPeak));
            std::printf("  sat %3.0f: THD %.2f %%, gain at +12 VU %.2f dB\n", 100 * s, thd, comp[i]);
            rising = rising && thd > last; last = thd; ++i;
        }
        check(rising && comp[2] < comp[0] - 2, "more saturation: more THD and more compression");
    }

    std::printf("Aliasing at extreme settings (7 kHz, +12 VU, sat 100, bias -100 / +100)\n");
    for (double b : { -1.0, 1.0 }) {
        Params p = clean; p.inGainL = p.inGainR = 4.0; p.sat = 1; p.bias = b;
        auto y = run(p, fs, 7000, kRefPeak, 2 * N);
        const double f0 = tone(y, fs, 7000, N); double worst = -300;
        for (double f : { 13000.0, 1000.0, 6000.0, 8000.0, 15000.0 }) worst = std::max(worst, db(tone(y, fs, f, N) / f0));
        std::printf("  bias %+4.0f: worst alias %.1f dBc\n", 100 * b, worst);
        check(worst < -50, "aliases below -50 dBc");
    }

    auto block = [](Engine& e, std::vector<double>& l, std::vector<double>& r, int from, int n) { e.process(l.data() + from, r.data() + from, n); };

    std::printf("True bypass\n");
    {
        Engine e; e.prepare(fs); Params p; p.bypass = true; p.outGain = p.outGainR = 0.5; p.sat = 1; p.inGainL = 4; e.setParams(p);
        std::vector<double> l(8192), r(8192);
        for (int i = 0; i < 8192; ++i) { l[(size_t) i] = std::sin(0.05 * i) * 0.7; r[(size_t) i] = std::cos(0.031 * i) * 0.3; }
        auto il = l, ir = r; block(e, l, r, 0, 8192);
        bool exact = true; const int d = e.getLatency();
        for (int i = d; i < 8192; ++i) exact = exact && l[(size_t) i] == il[(size_t) (i - d)] && r[(size_t) i] == ir[(size_t) (i - d)];
        check(exact, "bit-exact delayed input, ignores trims and drive");
    }

    std::printf("Independent outputs and stereo phase\n");
    {
        Engine e; e.prepare(fs); Params p = clean; p.wow = 1; p.outGain = 1.0; p.outGainR = 0.5; e.setParams(p);
        std::vector<double> l(N), r(N);
        for (int i = 0; i < N; ++i) l[(size_t) i] = r[(size_t) i] = kRefPeak * std::sin(2 * kPi * 1000 * i / fs);
        block(e, l, r, 0, N);
        double worst = 0; for (int i = 4000; i < N; ++i) worst = std::max(worst, std::abs(r[(size_t) i] - 0.5 * l[(size_t) i]));
        check(worst < 1e-9, "R trim independent, channels stay in phase");
    }

    std::printf("DC offset (worst-case settings)\n");
    for (double b : { -1.0, 1.0 }) {
        Params p = clean; p.sat = 1; p.bias = b; p.inGainL = p.inGainR = 8;
        auto y = run(p, fs, 1000, kRefPeak, 2 * N); double m = 0;
        for (int i = N; i < 2 * N; ++i) m += y[(size_t) i];
        m /= N; std::printf("  bias %+4.0f: %.6f\n", 100 * b, m);
        check(std::abs(m) < 0.002, "DC removed");
    }

    std::printf("Impulse and sweep, all speeds/tapes, extremes\n");
    {
        bool ok = true;
        for (int s = 0; s < 3; ++s) for (int t = 0; t < 2; ++t) for (double b : { -1.0, 1.0 }) for (double sr : { 44100.0, 96000.0, 192000.0 }) {
            Engine e; e.prepare(sr); Params p; p.speed = s; p.tape = t; p.bias = b; p.sat = 1; e.setParams(p);
            std::vector<double> l(8192, 0), r(8192, 0); l[10] = r[10] = 1.0;
            double ph = 0; for (int i = 4096; i < 8192; ++i) { ph += 2 * kPi * (20 + (i - 4096) / 4096.0 * 19000) / sr; l[(size_t) i] = r[(size_t) i] = std::sin(ph); }
            l[100] = std::nan(""); r[101] = INFINITY;
            block(e, l, r, 0, 8192);
            for (int i = 0; i < 8192; ++i) ok = ok && std::isfinite(l[(size_t) i]) && std::isfinite(r[(size_t) i]) && std::abs(l[(size_t) i]) < 8;
        }
        check(ok, "no NaN/Inf, bounded (also with NaN/Inf at the input)");
    }

    std::printf("Automation smoothness (jumps every 100 ms on a 200 Hz tone)\n");
    {
        auto maxStep = [&](bool automate) {
            Engine e; e.prepare(fs); Params p = clean; e.setParams(p);
            std::vector<double> l(N), r(N);
            for (int i = 0; i < N; ++i) l[(size_t) i] = r[(size_t) i] = kRefPeak * std::sin(2 * kPi * 200 * i / fs);
            for (int i = 0; i < N; i += 480) {
                if (automate && i % 4800 == 0) { const int k = i / 4800; p.bias = k % 2 ? 1 : -1; p.sat = k % 3 / 2.0; p.bypass = k % 4 == 3; p.outGainR = k % 2 ? 0.7 : 1.0; e.setParams(p); }
                block(e, l, r, i, 480);
            }
            double m = 0; for (int i = 2000; i < N; ++i) m = std::max(m, std::abs(r[(size_t) i] - r[(size_t) i - 1]));
            return m;
        };
        const double still = maxStep(false), moving = maxStep(true);
        std::printf("  largest sample step: static %.5f, automated %.5f\n", still, moving);
        check(moving < 2.0 * still, "no clicks");
    }

    std::printf("%s\n", fails ? "SOME TESTS FAILED" : "ALL TESTS PASSED");
    return fails != 0;
}
