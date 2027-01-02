// Eliya Tape 2.3: the wrapper around the 2.2 engine.
#include "../Source/Extras.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>
using namespace studio;

static long allocs = 0; static bool counting = false;
void* operator new(std::size_t n) { if (counting) ++allocs; if (auto* p = std::malloc(n)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static int failures = 0;
static void check(bool ok, const char* what) { printf("  [%s] %s\n", ok ? "OK" : "FAIL", what); if (!ok) ++failures; }

static StudioParams randomParams(std::mt19937& g) {
    std::uniform_real_distribution<double> u(0, 1); StudioParams p; auto& t = p.tape;
    t.inGainL = 0.25 + 3 * u(g); t.inGainR = 0.25 + 3 * u(g); t.outGain = 0.3 + u(g); t.outGainR = 0.3 + u(g);
    t.speed = (int) (3 * u(g)) % 3; t.tape = u(g) > 0.5; t.tapeMonitor = u(g) > 0.2; t.mix = u(g); t.hiss = u(g); t.wow = 2 * u(g);
    t.bias = 2 * u(g) - 1; t.sat = u(g); t.satMode = (int) (6 * u(g)) % 6; t.machine = (int) (4 * u(g)) % 4; t.lowMidDb = 12 * u(g);
    t.tapeEq = u(g) > 0.6; t.bypass = u(g) > 0.9; p.driveDb = 30 * u(g) - 12;
    p.echo.mode = (int) (3 * u(g)) % 3; p.echo.mix = u(g); p.echo.feedback = 0.9 * u(g); p.echo.seconds = 0.02 + u(g);
    p.speed.on = u(g) > 0.7; p.speed.ratio = u(g); p.speed.driftCents = 20 * u(g);
    return p;
}

template <typename Sample> static long differences(double fs, int block) {
    auto a = std::make_unique<StudioEngine>(); auto b = std::make_unique<TapeChain>(); a->prepare(fs); b->prepare(fs);
    std::mt19937 g(5); std::uniform_real_distribution<float> u(-0.7f, 0.7f);
    long diff = 0; StudioParams p = randomParams(g);
    for (int k = 0; k < 600; ++k) {
        if (k % 17 == 0) p = randomParams(g);
        std::vector<Sample> l((size_t) block), r((size_t) block);
        for (int i = 0; i < block; ++i) { l[(size_t) i] = u(g); r[(size_t) i] = u(g); }
        auto l2 = l, r2 = r;
        a->process(p, l.data(), r.data(), block);
        b->process(p, msStereo, false, l2.data(), r2.data(), block);
        for (int i = 0; i < block; ++i) diff += l[(size_t) i] != l2[(size_t) i] || r[(size_t) i] != r2[(size_t) i];
    }
    return diff;
}

// RMS of the last second of a 1 kHz tone pair
static void run(TapeChain& c, const StudioParams& p, int ms, bool ag, double ampL, double ampR, int seconds, std::vector<double>& in, std::vector<double>& outL, std::vector<double>& outR) {
    const int n = 48000 * seconds; in.resize((size_t) n); outL.resize((size_t) n); outR.resize((size_t) n);
    for (int i = 0; i < n; ++i) { const double s = std::sin(2 * kPi * 1000.0 * i / 48000); in[(size_t) i] = s; outL[(size_t) i] = ampL * s; outR[(size_t) i] = ampR * s; }
    for (int d = 0; d < n; d += 256) c.process(p, ms, ag, outL.data() + d, outR.data() + d, std::min(256, n - d));
}
static double rmsDb(const std::vector<double>& v) { double s = 0; for (size_t i = v.size() - 48000; i < v.size(); ++i) s += v[i] * v[i]; return 10 * std::log10(s / 48000 + 1e-30); }

int main() {
    printf("Identity with the 2.2 engine (Stereo, Auto Gain off)\n");
    check(differences<float>(48000, 256) == 0, "float, 48 kHz: 0 samples differ, random settings");
    check(differences<float>(44100, 1024) == 0, "float, 44.1 kHz, block 1024: 0 samples differ");
    check(differences<double>(96000, 333) == 0, "double, 96 kHz: 0 samples differ");

    printf("Mid / Side\n");
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) { auto c = std::make_unique<TapeChain>(); c->prepare(fs); printf("  latency at %6.0f Hz: %d samples\n", fs, c->getLatency()); }
    for (int mode : { msMid, msSide }) {
        auto c = std::make_unique<TapeChain>(); c->prepare(48000);
        StudioParams p; p.tape.hiss = 0; p.tape.sat = 0.8; p.tape.inGainL = p.tape.inGainR = 2;
        std::mt19937 g(2); std::uniform_real_distribution<double> u(-0.4, 0.4);
        const int n = 48000; std::vector<double> l(n), r(n), sl(n), sr(n);
        for (int i = 0; i < n; ++i) { sl[(size_t) i] = u(g); sr[(size_t) i] = u(g); } l = sl; r = sr;
        for (int d = 0; d < n; d += 256) c->process(p, mode, false, l.data() + d, r.data() + d, std::min(256, n - d));
        double worst = 0;
        for (int i = 1000; i < n; ++i) {
            const double got = mode == msMid ? 0.5 * (l[(size_t) i] - r[(size_t) i]) : 0.5 * (l[(size_t) i] + r[(size_t) i]);
            const double want = mode == msMid ? 0.5 * (sl[(size_t) (i - 224)] - sr[(size_t) (i - 224)]) : 0.5 * (sl[(size_t) (i - 224)] + sr[(size_t) (i - 224)]);
            worst = std::max(worst, std::abs(got - want));
        }
        printf("  untouched channel, largest error: %.2g\n", worst);
        check(worst < 1e-12, mode == msMid ? "MID: the side passes unchanged, delayed 224" : "SIDE: the mid passes unchanged, delayed 224");
    }
    {   // switching while playing must not click
        auto c = std::make_unique<TapeChain>(); c->prepare(48000); StudioParams p; p.tape.hiss = 0; p.tape.wow = 0;
        double last = 0, step = 0, plain = 0;
        for (int k = 0; k < 900; ++k) {
            double l[128], r[128];
            for (int i = 0; i < 128; ++i) { const double t = (k * 128 + i) / 48000.0; l[i] = 0.3 * std::sin(2 * kPi * 220 * t); r[i] = 0.2 * std::sin(2 * kPi * 330 * t); }
            c->process(p, k < 150 ? 0 : (k / 40) % 3, false, l, r, 128);
            for (int i = 0; i < 128; ++i) { const double d = std::abs(l[i] - last); last = l[i]; if (k > 20 && k < 150) plain = std::max(plain, d); if (k >= 150) step = std::max(step, d); }
        }
        printf("  largest sample step: steady %.4f, while switching %.4f\n", plain, step);
        check(step < plain * 1.5, "no click when the mode changes");
    }

    printf("Auto Gain\n");
    std::vector<double> in, l, r;
    for (double drive : { 0.0, 12.0, -10.0 }) {
        StudioParams p; p.tape.hiss = 0; p.tape.wow = 0; p.driveDb = drive; p.tape.lowMidDb = drive > 0 ? 8 : 0; p.tape.inGainL = p.tape.inGainR = drive > 0 ? 2.5 : 0.8;
        auto off = std::make_unique<TapeChain>(); off->prepare(48000); run(*off, p, 0, false, 0.125, 0.125, 5, in, l, r); const double a = rmsDb(l);
        auto on = std::make_unique<TapeChain>(); on->prepare(48000); run(*on, p, 0, true, 0.125, 0.125, 5, in, l, r); const double b = rmsDb(l);
        const double dry = 20 * std::log10(0.125 / std::sqrt(2.0));
        printf("  drive %+5.1f dB: input %.2f, off %.2f, on %.2f dBFS\n", drive, dry, a, b);
        check(std::abs(b - dry) < 0.25, "matched within 0.25 dB");
    }
    {
        StudioParams p; p.tape.hiss = 0; p.tape.wow = 0; p.tape.outGain = p.tape.outGainR = 0.5;
        auto c = std::make_unique<TapeChain>(); c->prepare(48000); run(*c, p, 0, true, 0.125, 0.125, 5, in, l, r);
        check(std::abs(rmsDb(l) - (20 * std::log10(0.125 / std::sqrt(2.0)) - 6.02)) < 0.3, "Output knob still works (-6 dB stays -6 dB)");
        const double held = c->autoGainDb(); run(*c, p, 0, true, 0, 0, 3, in, l, r);
        check(std::abs(c->autoGainDb() - held) < 0.1, "silence: the gain holds, no noise pumping");
        p.tape.bypass = true; run(*c, p, 0, true, 0.125, 0.125, 2, in, l, r);
        check(std::abs(c->autoGainDb()) < 1e-9, "bypass: no extra gain");
    }

    printf("Robustness\n");
    {
        bool finite = true; std::mt19937 g(9); std::uniform_real_distribution<float> u(-1, 1);
        for (double fs : { 22050.0, 48000.0, 192000.0 }) {
            auto c = std::make_unique<TapeChain>(); c->prepare(fs);
            std::vector<float> l(4096), r(4096);
            for (int k = 0; k < 1500; ++k) {
                const auto p = randomParams(g); const int n = 1 + (int) (g() % 4096);
                for (int i = 0; i < n; ++i) { l[(size_t) i] = u(g); r[(size_t) i] = u(g); }
                if (k % 300 == 7) { l[0] = std::nanf(""); r[0] = 1e30f; }
                const bool mono = k % 11 == 0; const int ms = (int) (g() % 3); const bool ag = g() % 2;
                counting = true; c->process(p, ms, ag, l.data(), mono ? nullptr : r.data(), n); counting = false;
                for (int i = 0; i < n; ++i) finite = finite && std::isfinite(l[(size_t) i]) && std::isfinite(r[(size_t) i]);
            }
        }
        check(finite, "4500 random blocks, 22-192 kHz, mono/stereo, NaN input: output finite");
        check(allocs == 0, "no memory allocation while processing");
    }
    printf(failures ? "\n%d FAILED\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
