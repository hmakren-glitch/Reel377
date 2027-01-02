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

static void eliyaTests() {
    std::printf("Saturation modes\n");
    const char* names[] = { "TC-377 Warm", "Tape Drive", "Soft Tube", "Hard/Console", "Crisp 80s" };
    for (int mode = 0; mode < 5; ++mode) {
        StudioParams p = clean(); p.tape.satMode = mode;
        const double quiet = db(tone(render(p, sine(400, 0.002, 48000)), 400, 24000, 24000) / 0.002);
        const auto loud = render(p, sine(220, kRefPeak * 2, 96000));
        const auto high = render(p, sine(7000, kRefPeak * 2, 96000));
        double alias = 0;                                   // 5th harmonic of 7 kHz folds to 13 kHz
        for (double f : { 1000.0, 13000.0 }) alias = std::max(alias, tone(high, f, 72000, 24000));
        std::printf("  %-13s small-signal gain %+.2f dB, THD at +6 VU %5.2f %%, 2nd %.1f dB, 3rd %.1f dB, alias %.1f dBc\n",
                    names[mode], quiet, thd(loud, 220), db(tone(loud, 440, 72000, 24000) / tone(loud, 220, 72000, 24000)),
                    db(tone(loud, 660, 72000, 24000) / tone(loud, 220, 72000, 24000)), db(alias / tone(high, 7000, 72000, 24000)));
        check(std::abs(quiet) < 2.5, "no level jump between modes");
    }
    {
        StudioParams p = clean(); auto e = std::make_unique<StudioEngine>(); e->prepare(fs);
        auto prev = run(*e, p, sine(200, 0.1, 4800)); double worst = 0, normal = 0;
        for (size_t i = 1; i < prev.size(); ++i) normal = std::max(normal, std::abs(prev[i] - prev[i - 1]));
        double last = prev.back(); Buf x = sine(200, 0.1, 48000);
        for (int blk = 0; blk < 100; ++blk) {
            p.tape.satMode = blk % 5; Buf part(x.begin() + blk * 480, x.begin() + (blk + 1) * 480);
            for (double v : run(*e, p, part)) { worst = std::max(worst, std::abs(v - last)); last = v; }
        }
        std::printf("  switching while playing: largest step %.4f (steady %.4f)\n", worst, normal);
        check(worst < 2.5 * normal, "mode switching does not click");
    }
    std::printf("Stability\n");
    {
        StudioParams p = clean(); p.echo.mode = 2; p.echo.feedback = 0.9; p.tape.tapeEq = true;
        auto e = std::make_unique<StudioEngine>(); e->prepare(fs);
        Buf x = sine(300, 0.2, 4800); x[10] = std::nan(""); x[20] = INFINITY; x[30] = -INFINITY; x[40] = 1e300;
        run(*e, p, x); auto y = run(*e, p, sine(300, 0.2, 96000)); bool fine = true; double pk = 0;
        for (double v : y) { fine = fine && std::isfinite(v); pk = std::max(pk, std::abs(v)); }
        check(fine && pk > 0.05 && pk < 4, "NaN/Inf/huge input does not kill the audio");
        bool ok = true; std::mt19937 g(3); std::uniform_real_distribution<double> u(0, 1);
        for (double rate : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 }) {
            e->prepare(rate);
            for (int blk = 0; blk < 600; ++blk) {
                StudioParams q; auto& t = q.tape;
                t.inGainL = u(g) * 16; t.inGainR = u(g) * 16; t.sat = u(g); t.bias = u(g) * 2 - 1; t.satMode = (int) (u(g) * 6); t.machine = (int) (u(g) * 4); t.lowMidDb = u(g) * 12; t.speed = (int) (u(g) * 3); t.tape = u(g) > .5;
                t.tapeEq = u(g) > .5; t.eqLo = 20 + u(g) * 1980; t.eqHi = 1000 + u(g) * 15000; t.bypass = u(g) > .9; t.mix = u(g);
                q.echo.mode = (int) (u(g) * 3); q.echo.seconds = u(g) * 4; q.echo.feedback = u(g); q.echo.mix = u(g);
                q.speed.on = u(g) > .5; q.speed.ratio = u(g) * 3 - 1; q.speed.driftCents = u(g) * 50;
                q.driveDb = u(g) * 30 - 12; q.drivePreset = (int) (u(g) * 3);
                const int n = u(g) > .9 ? 1 : 1 + (int) (u(g) * 4096);
                std::vector<float> l((size_t) n), r((size_t) n);
                for (int i = 0; i < n; ++i) { l[(size_t) i] = (float) (u(g) * 4 - 2); r[(size_t) i] = (float) (u(g) * 4 - 2); }
                e->process(q, l.data(), u(g) > .8 ? nullptr : r.data(), n);
                for (float v : l) ok = ok && std::isfinite(v) && std::abs(v) < 100;
            }
        }
        check(ok, "3600 random blocks, 22-192 kHz, 1-4096 samples, mono and stereo: finite output");
        std::printf("  internal NaN recoveries: %d\n", e->recoveries);
    }
}

static void machineTests() {
    std::printf("Tape machines\n");
    const char* names[] = { "TC-377 Classic", "Dirty / Lo-Fi", "Master Studio", "Vintage Console" };
    double thdAt[4], top[4], floorDb[4];
    for (int m = 0; m < 4; ++m) {
        StudioParams p = clean(); p.tape.machine = m;
        const auto y = render(p, sine(220, kRefPeak, 96000));
        thdAt[m] = thd(y, 220);
        const double second = db(tone(y, 440, 72000, 24000) / tone(y, 220, 72000, 24000));
        auto level = [&](double f) { return db(tone(render(p, sine(f, 0.01, 48000)), f, 24000, 24000) / 0.01); };
        const double ref = level(1000); top[m] = level(12000) - ref;
        StudioParams q = p; q.tape.hiss = 0.5;
        const auto quiet = render(q, Buf(96000, 0)); double e = 0;
        for (size_t i = 48000; i < quiet.size(); ++i) e += quiet[i] * quiet[i];
        floorDb[m] = db(std::sqrt(e / 48000));
        const auto hot = render(p, sine(220, 0.7, 96000));
        std::printf("  %-16s THD 0 VU %5.2f %% (2nd %.1f dB) | 30 Hz %+5.1f, 60 Hz %+5.1f, 12 kHz %+5.1f dB | noise %.1f dBFS | -3 dBFS in -> %.1f dBFS\n",
                    names[m], thdAt[m], second, level(30) - ref, level(60) - ref, top[m], floorDb[m], db(tone(hot, 220, 72000, 24000)));
    }
    check(thdAt[2] < 0.5 * thdAt[0] && thdAt[1] > 1.5 * thdAt[0], "Master cleaner, Dirty dirtier than Classic");
    check(top[1] < top[0] - 3 && top[2] >= top[0] - 0.2, "Dirty darker, Master open");
    check(floorDb[2] < floorDb[0] - 15 && floorDb[1] > floorDb[0] + 5, "noise floors differ as intended");
    {
        StudioParams p = clean(); auto e = std::make_unique<StudioEngine>(); e->prepare(fs);
        run(*e, p, sine(200, 0.1, 9600));
        Buf x = sine(200, 0.1, 96000); double last = 0, worst = 0; bool first = true;
        for (int blk = 0; blk < 200; ++blk) {
            p.tape.machine = (blk / 20) % 4; Buf part(x.begin() + blk * 480, x.begin() + (blk + 1) * 480);
            for (double v : run(*e, p, part)) { if (!first) worst = std::max(worst, std::abs(v - last)); last = v; first = false; }
        }
        std::printf("  switching machines while playing: largest step %.4f (a clean 200 Hz sine has about 0.0026)\n", worst);
        check(worst < 0.01, "machine switching does not click or drop out");
    }
    std::printf("Low-Mid Beef\n");
    {
        StudioParams off = clean(), on = off; on.tape.lowMidDb = 8;
        auto gain = [&](double f) { return db(tone(render(on, sine(f, 0.005, 48000)), f, 24000, 24000) / tone(render(off, sine(f, 0.005, 48000)), f, 24000, 24000)); };
        const double a = gain(40), b = gain(240), c = gain(3000), d = gain(10000);
        std::printf("  +8 dB: 40 Hz %+.2f, 240 Hz %+.2f, 3 kHz %+.2f, 10 kHz %+.2f dB\n", a, b, c, d);
        check(b > 5 && std::abs(a) < 0.6 && std::abs(c) < 0.3 && std::abs(d) < 0.3, "lifts only the low-mid band");
    }
    std::printf("Echo 100 %% wet\n");
    {
        StudioParams p = clean(); p.echo.mode = 1; p.echo.seconds = 0.5; p.echo.mix = 1; p.echo.feedback = 0;
        const auto y = render(p, sine(300, 0.2, 48000)); double early = 0, late = 0;
        for (int i = 2400; i < 20000; ++i) early = std::max(early, std::abs(y[(size_t) i]));
        for (int i = 30000; i < 48000; ++i) late = std::max(late, std::abs(y[(size_t) i]));
        std::printf("  before the first repeat %.5f, after %.3f\n", early, late);
        check(early < 1e-3 && late > 0.05, "no dry signal at 100 %");
    }
    std::printf("Varispeed limits\n");
    {
        StudioParams p = clean(); p.speed.on = true; p.speed.ratio = 0.5;
        auto e = std::make_unique<StudioEngine>(); e->prepare(fs);
        Buf x((size_t) (10 * 48000), 0); for (int i = 0; i < 48000 * 10; ++i) x[(size_t) i] = (i < 48000 * 3 ? 0.2 : 0.0) * std::sin(2 * kPi * 500 * i / fs);
        const auto y = run(*e, p, x); double stale = 0;
        for (size_t i = (size_t) (6.0 * 48000); i < y.size(); ++i) stale = std::max(stale, std::abs(y[i]));
        check(stale < 1e-3, "never plays more than 2 s behind live");
        p.speed.ratio = 2.0; const auto a = render(p, sine(1000, 0.1, 48000)), b = render(clean(), sine(1000, 0.1, 48000));
        double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max(d, std::abs(a[i] - b[i]));
        check(d < 1e-9, "values above 1.0x are ignored");
    }
}

int main() {
    eliyaTests();
    machineTests();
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
        int best = 0; double m = 0; for (int i = 6000; i < 20000; ++i) { const double d = std::abs(y[(size_t) i]); if (d > m) { m = d; best = i; } }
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
        const auto m = e->analyzer.get(); const auto c = calibrate(p.adapt, m);
        std::printf("  quiet vocal: %.1f dBFS RMS -> input %+.1f dB, output %+.1f dB, sat %.0f %%\n", m.rmsDb, c.inDb, c.outDb, c.sat * 100);
        check(m.valid && c.inDb > 8 && std::abs(c.inDb + c.outDb) < 1e-9, "raises a quiet input and compensates the output");
        run(*e, p, sine(400, 0.5, (int) (2 * fs)));
        check(std::abs(e->analyzer.get().rmsDb - m.rmsDb) < 0.01 && e->analyzer.resultCount() > 0, "capture freezes its result");
        Measurement hot; hot.valid = true; hot.rmsDb = -30; hot.crestDb = 28;
        check(calibrate(p.adapt, hot).inDb <= -1.0 + 1e-9, "peaks are kept under -3 dBFS");
        p.adapt.amount = 0; const auto z = calibrate(p.adapt, m);
        check(z.inDb == 0 && z.driveDb == 0 && z.sat == 0 && z.bias == 0, "amount 0 changes nothing");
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
