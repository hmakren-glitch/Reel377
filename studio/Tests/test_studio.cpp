#include "../Source/StudioDsp.h"
#include "../../Source/TapeEngine.h"      // v1, read only: reference for the null test
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>
#include <vector>

static long allocations = 0;
static bool counting = false;
void* operator new(std::size_t n) { if (counting) ++allocations; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace studio;
using Buf = std::vector<double>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  [%s] %s\n", ok ? "OK" : "FAIL", what); if (!ok) ++fails; }
static double db(double x) { return 20 * std::log10(std::max(1e-12, x)); }
static const double fs = 48000;

static double tone(const Buf& y, double f, int from, int n) {
    double re = 0, im = 0, norm = 0;
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * kPi * i / n), a = 2 * kPi * f * i / fs;
        re += w * y[(size_t) (from + i)] * std::cos(a); im += w * y[(size_t) (from + i)] * std::sin(a); norm += w;
    }
    return 2 * std::sqrt(re * re + im * im) / norm;
}
static Buf sine(double f, double amp, int n) { Buf x((size_t) n); for (int i = 0; i < n; ++i) x[(size_t) i] = amp * std::sin(2 * kPi * f * i / fs); return x; }
static StudioParams clean() { StudioParams p; p.tape.hiss = 0; p.tape.wow = 0; return p; }
static Buf run(StudioEngine& e, const StudioParams& p, Buf x) { Buf r = x; e.process(p, x.data(), r.data(), (int) x.size()); return x; }
static Buf render(const StudioParams& p, const Buf& x) { auto e = std::make_unique<StudioEngine>(); e->prepare(fs); return run(*e, p, x); }
static double thd(const Buf& y, double f) {
    const int n = 24000, from = (int) y.size() - n; double h = 0;
    for (int k = 2; k <= 6; ++k) h += std::pow(tone(y, f * k, from, n), 2);
    return 100 * std::sqrt(h) / tone(y, f, from, n);
}

int main() {
    std::printf("New modules off = v1, sample for sample\n");
    {
        long long diff = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0 }) {
            auto a = std::make_unique<StudioEngine>(); reel::Engine b; a->prepare(rate); b.prepare(rate);
            std::mt19937 g(7); std::uniform_real_distribution<double> u(0, 1);
            StudioParams p; reel::Params q;
            std::vector<float> l(333), r(333), l2, r2;
            for (int blk = 0; blk < 1500; ++blk) {
                if (blk % 30 == 0) {
                    q.inGainL = u(g) * 4; q.inGainR = u(g) * 4; q.outGain = u(g) * 2; q.outGainR = u(g) * 2; q.speed = (int) (u(g) * 3); q.tape = u(g) > .5;
                    q.tapeMonitor = u(g) > .3; q.mix = u(g); q.hiss = u(g) * 2; q.wow = u(g) * 2; q.bias = u(g) * 2 - 1; q.sat = u(g); q.bypass = u(g) > .85;
                    auto& t = p.tape; t.inGainL = q.inGainL; t.inGainR = q.inGainR; t.outGain = q.outGain; t.outGainR = q.outGainR; t.speed = q.speed; t.tape = q.tape;
                    t.tapeMonitor = q.tapeMonitor; t.mix = q.mix; t.hiss = q.hiss; t.wow = q.wow; t.bias = q.bias; t.sat = q.sat; t.bypass = q.bypass;
                }
                for (int i = 0; i < 333; ++i) { l[(size_t) i] = (float) (u(g) * .8 - .4); r[(size_t) i] = (float) (u(g) * .8 - .4); }
                l2 = l; r2 = r;
                // v1 handles 333 samples in one call, Studio in chunks
                b.setParams(q); b.process(l2.data(), r2.data(), 333);
                a->process(p, l.data(), r.data(), 333);
                for (int i = 0; i < 333; ++i) if (std::abs(l[(size_t) i] - l2[(size_t) i]) > 1e-6f || std::abs(r[(size_t) i] - r2[(size_t) i]) > 1e-6f) ++diff;
            }
        }
        std::printf("  samples differing by more than -120 dBFS: %lld\n", diff);
        check(diff == 0, "identical to v1");
    }

    std::printf("Echo\n");
    {
        StudioParams p = clean(); p.echo.mode = 1; p.echo.seconds = 0.25; p.echo.feedback = 0; p.echo.wear = 0; p.echo.mix = 1;
        Buf x(48000, 0); x[1000] = 0.5;
        auto y = render(p, x); StudioParams q = clean(); auto dryOnly = render(q, x);
        int best = 0; double m = 0; for (int i = 6000; i < 20000; ++i) { const double d = std::abs(y[(size_t) i] - dryOnly[(size_t) i]); if (d > m) { m = d; best = i; } }
        std::printf("  repeat at %.1f ms after the dry hit\n", (best - 1000 - 224) / fs * 1000);
        check(std::abs((best - 1000 - 224) / fs - 0.25) < 0.002, "delay time");
        for (int mode : { 1, 2 }) {
            p.echo.mode = mode; p.echo.feedback = 5.0; p.echo.wear = 1; p.echo.lowCut = 20; p.echo.highCut = 16000;
            auto e = std::make_unique<StudioEngine>(); e->prepare(fs); double peak = 0, last = 0;
            for (int s = 0; s < 40; ++s) { auto out = run(*e, p, s < 3 ? sine(220, 0.9, 48000) : Buf(48000, 0)); last = 0; for (double v : out) last = std::max(last, std::abs(v)); peak = std::max(peak, last); }
            std::printf("  mode %d, maximum feedback: peak %.2f, after 37 s of silence %.4f\n", mode, peak, last);
            check(peak < 4 && last < 0.5, "feedback cannot run away");
        }
        auto e = std::make_unique<StudioEngine>(); auto f = std::make_unique<StudioEngine>(); e->prepare(fs); f->prepare(fs);
        p.echo.mode = 2; run(*e, p, sine(220, 0.2, 48000)); run(*f, q, sine(220, 0.2, 48000));
        run(*e, q, Buf(48000, 0)); run(*f, q, Buf(48000, 0));
        auto a = run(*e, q, sine(330, 0.2, 24000)), b = run(*f, q, sine(330, 0.2, 24000));
        double diff = 0; for (size_t i = 0; i < a.size(); ++i) diff = std::max(diff, std::abs(a[i] - b[i]));
        check(diff < 1e-6, "switching echo off leaves no tail behind");
    }

    std::printf("Tape EQ (band-split saturation)\n");
    {
        StudioParams off = clean(), on = off; on.tape.tapeEq = true; on.tape.eqLo = 500; on.tape.eqHi = 4000;
        double worst = 0;
        for (double f : { 60.0, 200.0, 500.0, 1000.0, 2000.0, 4000.0, 6000.0, 10000.0 }) {
            const Buf x = sine(f, 0.002, 48000);
            const double d = db(tone(render(on, x), f, 24000, 24000) / tone(render(off, x), f, 24000, 24000));
            worst = std::max(worst, std::abs(d));
        }
        std::printf("  level change with EQ on, quiet tones 60 Hz-10 kHz: %.3f dB worst\n", worst);
        check(worst < 0.25, "no hole or bump at the crossovers");
        off.tape.sat = on.tape.sat = 1; off.tape.inGainL = off.tape.inGainR = on.tape.inGainL = on.tape.inGainR = 2;
        on.tape.eqLo = 1000; on.tape.eqHi = 5000;
        const double out1 = thd(render(off, sine(100, kRefPeak, 96000)), 100), out2 = thd(render(on, sine(100, kRefPeak, 96000)), 100);
        const double in1 = thd(render(off, sine(2200, kRefPeak, 96000)), 2200), in2 = thd(render(on, sine(2200, kRefPeak, 96000)), 2200);
        std::printf("  band 1-5 kHz: THD 100 Hz %.2f -> %.2f %%, 2.2 kHz %.2f -> %.2f %%\n", out1, out2, in1, in2);
        check(out2 < 0.3 * out1 && in2 > 0.5 * in1, "outside the band stays clean, inside is saturated");
    }

    std::printf("Reel touch\n");
    {
        StudioParams p = clean(); p.speed.on = true; p.speed.ratio = 0.5;
        auto y = render(p, sine(1000, 0.1, 96000));
        check(tone(y, 500, 60000, 24000) > 10 * tone(y, 1000, 60000, 24000), "half speed: one octave down");
        p.speed.ratio = 0; y = render(p, sine(1000, 0.1, 96000));
        double m = 0; for (size_t i = 60000; i < y.size(); ++i) m = std::max(m, std::abs(y[i]));
        check(m < 1e-3, "tape stop is silent, no DC");
        auto e = std::make_unique<StudioEngine>(); auto f = std::make_unique<StudioEngine>(); e->prepare(fs); f->prepare(fs);
        p.speed.ratio = -0.8; run(*e, p, sine(700, 0.1, 48000)); run(*f, clean(), sine(700, 0.1, 48000));
        p.speed.ratio = 1; run(*e, p, sine(700, 0.1, 48000)); run(*f, clean(), sine(700, 0.1, 48000));
        auto a = run(*e, p, sine(700, 0.1, 24000)), b = run(*f, clean(), sine(700, 0.1, 24000));
        double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max(d, std::abs(a[i] - b[i]));
        check(d < 1e-9, "after release it is back on the live signal");
    }

    std::printf("Listen / Adapt and drive presets\n");
    {
        StudioParams p = clean(); p.adapt.listen = true; p.adapt.amount = 1; p.adapt.instrument = 0;
        auto e = std::make_unique<StudioEngine>(); e->prepare(fs);
        run(*e, p, sine(400, 0.03, (int) (5 * fs)));
        const auto m = e->analyzer.get(); const auto o = profileOffsets(p.adapt, m);
        std::printf("  quiet vocal: measured %.1f dBFS RMS -> drive %+.1f dB, sat +%.0f %%\n", m.rmsDb, o.driveDb, o.sat * 100);
        check(m.valid && o.driveDb > 8, "capture measures and aims for the profile");
        run(*e, p, sine(400, 0.5, (int) (2 * fs)));
        check(std::abs(e->analyzer.get().rmsDb - m.rmsDb) < 0.01, "capture freezes its result");
        p.adapt.amount = 0; const auto z = profileOffsets(p.adapt, m);
        check(z.driveDb == 0 && z.sat == 0 && z.bias == 0, "amount 0 changes nothing");
        StudioParams d = clean(); d.drivePreset = 2;
        const double heavy = thd(render(d, sine(220, kRefPeak, 96000)), 220);
        d.drivePreset = 1; const double light = thd(render(d, sine(220, kRefPeak, 96000)), 220);
        std::printf("  THD: CleanTape %.2f %%, GuitarDistortion %.1f %%\n", light, heavy);
        check(light < 1.0 && heavy > 10, "presets do what they say");
        d.drivePreset = 2; auto y = render(d, sine(7000, kRefPeak, 96000));
        double worst = -300; for (double f : { 1000.0, 6000.0, 8000.0, 13000.0, 15000.0 }) worst = std::max(worst, db(tone(y, f, 48000, 24000) / tone(y, 7000, 48000, 24000)));
        std::printf("  distortion preset, worst alias %.1f dBc\n", worst);
        check(worst < -40, "aliasing below -40 dBc at 7 kHz");
    }

    std::printf("Everything on at once\n");
    {
        StudioParams p; p.tape.tapeEq = true; p.tape.sat = 1; p.tape.bias = -1; p.drivePreset = 2;
        p.echo.mode = 2; p.echo.feedback = 0.95; p.speed.on = true; p.speed.driftCents = 50;
        p.adapt.listen = true; p.adapt.continuous = true; p.adapt.amount = 1;
        auto e = std::make_unique<StudioEngine>(); e->prepare(fs);
        std::mt19937 g(3); std::uniform_real_distribution<double> u(0, 1);
        std::vector<float> l(512), r(512); bool ok = true; allocations = 0;
        for (int blk = 0; blk < 3000; ++blk) {
            if (blk % 20 == 0) {
                p.speed.ratio = u(g) * 3 - 1; p.echo.seconds = 0.02 + u(g) * 2; p.echo.mode = (int) (u(g) * 3); p.tape.tapeEq = u(g) > .3;
                p.tape.eqLo = 20 + u(g) * 2000; p.tape.eqHi = 1000 + u(g) * 15000; p.tape.speed = (int) (u(g) * 3); p.tape.bypass = u(g) > .9; p.drivePreset = (int) (u(g) * 3);
            }
            for (int i = 0; i < 512; ++i) { l[(size_t) i] = (float) (u(g) - .5); r[(size_t) i] = (float) (u(g) - .5); }
            if (blk == 100) { l[3] = NAN; r[4] = INFINITY; }
            counting = true; e->process(p, l.data(), r.data(), 1 + blk % 512); counting = false;
            for (int i = 0; i < 1 + blk % 512; ++i) ok = ok && std::isfinite(l[(size_t) i]) && std::abs(l[(size_t) i]) < 30;
        }
        check(ok, "finite and bounded, random automation");
        check(allocations == 0, "no memory allocation while processing");
        p.tape.bypass = true;
        auto f = std::make_unique<StudioEngine>(); f->prepare(fs); const Buf x = sine(123, 0.4, 20000); auto y = run(*f, p, x);
        bool exact = true; for (int i = 224; i < 20000; ++i) exact = exact && y[(size_t) i] == x[(size_t) (i - 224)];
        check(exact && f->getLatency() == 224, "true bypass with everything on; latency 224 as in v1");
    }
    std::printf("%s\n", fails ? "SOME TESTS FAILED" : "ALL TESTS PASSED");
    return fails != 0;
}
