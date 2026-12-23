// Testy oscylatora i filtra: strojenie, aliasing, charakterystyka, stabilnosc.
#include "mon/filter.h"
#include "mon/osc.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mon;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static constexpr float SR = 48000.f;
static WaveTables wt;

// Amplituda skladowej o czestotliwosci f (okno Blackmana-Harrisa).
static double amp(const std::vector<float>& x, double f) {
    double re = 0, im = 0, ws = 0; const double N = double(x.size());
    for (size_t i = 0; i < x.size(); ++i) {
        const double p = 2 * M_PI * double(i) / N;
        const double w = 0.35875 - 0.48829 * std::cos(p) + 0.14128 * std::cos(2 * p) - 0.01168 * std::cos(3 * p);
        re += w * x[i] * std::cos(2 * M_PI * f * double(i) / SR); im += w * x[i] * std::sin(2 * M_PI * f * double(i) / SR); ws += w;
    }
    return 2 * std::sqrt(re * re + im * im) / ws;
}
static double dB(double a) { return 20 * std::log10(a + 1e-12); }

static std::vector<float> osc(const OscParams& p, float hz, int n, int block = 32) {
    UnisonOsc o; o.init(&wt, SR, 1234); o.setParams(p); o.setFrequency(hz); o.noteOn();
    std::vector<float> l(size_t(n), 0.f), r(size_t(n), 0.f);
    for (int i = 0; i < n; i += block) o.render(&l[size_t(i)], &r[size_t(i)], (n - i) < block ? (n - i) : block);
    return l;
}

static double gainAt(const FilterParams& fp, double f, float level = 0.05f) {
    StereoFilter flt; flt.init(SR); flt.set(fp);
    std::vector<float> l(24000), r(24000);
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = level * float(std::sin(2 * M_PI * f * double(i) / SR));
    for (size_t i = 0; i < l.size(); i += 32) flt.process(&l[i], &r[i], 32);
    return dB(amp(std::vector<float>(l.begin() + 8000, l.end()), f) / level);
}

static void test(const char* name, void (*fn)()) { int f0 = fails; fn(); std::printf("%s %s\n", fails == f0 ? "ok  " : "FAIL", name); }

int main() {
    wt.build();

    test("Pila: strojenie i widmo 1/k", [] {
        OscParams p; p.retrig = true;
        auto x = osc(p, 440.f, 48000);
        const double a1 = amp(x, 440);
        CHECK(std::fabs(a1 - 0.63662) < 0.005);                    // 2/pi
        CHECK(std::fabs(dB(amp(x, 880) / a1) + 6.02) < 0.1);
        CHECK(std::fabs(dB(amp(x, 4400) / a1) + 20.0) < 0.2);
    });
    test("Prostokat bez parzystych harmonicznych", [] {
        OscParams p; p.wave = Wave::Pulse; p.retrig = true;
        auto x = osc(p, 440.f, 48000);
        CHECK(dB(amp(x, 880) / amp(x, 440)) < -80);
        CHECK(std::fabs(dB(amp(x, 1320) / amp(x, 440)) + 9.54) < 0.1);
    });
    test("Aliasing pily ponizej 15 kHz < -60 dB", [] {
        OscParams p; p.retrig = true;
        double worst = -200, worstF0 = 0;
        for (float f0 : {110.7f, 523.3f, 1046.5f, 2093.f, 3951.1f, 6271.9f}) {
            auto x = osc(p, f0, 16384);
            const double ref = amp(x, f0);
            for (double f = 60; f < 15000; f += 23.0) {
                const double k = std::round(f / f0);
                if (k >= 0 && std::fabs(f - k * f0) < 24.0) continue;  // samo widmo sygnalu
                const double a = dB(amp(x, f) / ref);
                if (a > worst) { worst = a; worstF0 = f0; }
            }
        }
        std::printf("     najgorszy prazek: %.1f dB (nuta %.0f Hz)\n", worst, worstF0);
        CHECK(worst < -60);
    });
    test("Gora pasma: pila siega co najmniej 14 kHz", [] {
        OscParams p; p.retrig = true;
        for (float f0 : {65.4f, 130.8f, 200.f, 440.f, 700.f, 1000.f}) {
            auto x = osc(p, f0, 48000);
            const double k = std::floor(14000 / f0);
            CHECK(std::fabs(dB(amp(x, k * f0) / amp(x, f0)) + 20 * std::log10(k)) < 3.0);
        }
    });
    test("Unisono: glosnosc 0.4 + 1.6/n, skrajne glosy w lewo i w prawo", [] {
        for (int v : {2, 4, 8}) {
            UnisonOsc o; o.init(&wt, SR, 1); OscParams p; p.voices = uint8_t(v); p.detune = 0.5f; p.stereo = 1; p.wave = Wave::Sine;
            o.setParams(p); o.setFrequency(220); o.noteOn();
            std::vector<float> l(96000, 0.f), r(96000, 0.f); o.render(l.data(), r.data(), 96000);
            double e = 0; for (float x : l) e += x * x;
            const double g = 0.4 + 1.6 / v, want = std::sqrt(v / 2 * g * g / 2);
            CHECK(std::fabs(dB(std::sqrt(e / 96000) / want)) < 0.7);
        }
    });
    test("Oscylator: wynik nie zalezy od rozmiaru bloku", [] {
        OscParams p; p.voices = 7; p.detune = 0.5f;
        CHECK(osc(p, 330, 6000, 32) == osc(p, 330, 6000, 111));
    });

    test("LP24: -12 dB na cutoffie, -24 dB/okt", [] {
        FilterParams f; f.cutoffHz = 1000;
        CHECK(std::fabs(gainAt(f, 50)) < 0.2);
        CHECK(std::fabs(gainAt(f, 1000) + 12.0) < 0.3);
        CHECK(std::fabs(gainAt(f, 8000) - gainAt(f, 4000) + 24.0) < 3.0);
    });
    test("LP12, HP24, BP", [] {
        FilterParams f; f.cutoffHz = 1000; f.slope24 = false;
        CHECK(std::fabs(gainAt(f, 8000) - gainAt(f, 4000) + 12.0) < 1.5);
        f.slope24 = true; f.type = FilterType::HighPass;
        CHECK(std::fabs(gainAt(f, 18000)) < 0.6 && gainAt(f, 125) < -60);
        f.type = FilterType::BandPass;
        CHECK(gainAt(f, 1000) > -6 && gainAt(f, 100) < -30 && gainAt(f, 10000) < -30);
    });
    test("Skala cutoffu: 1548 Hz na srodku, 1 jednostka modulacji = oktawa", [] {
        CHECK(std::fabs(StereoFilter::cutoffHz(.5f, .5f, 0, 60, 0) - 1548) < 1);
        CHECK(std::fabs(StereoFilter::cutoffHz(.3f, .5f, 0, 60, 1) / StereoFilter::cutoffHz(.3f, .5f, 0, 60, 0) - 2) < .01);
    });
    test("Rezonans podbija cutoff", [] {
        FilterParams f; f.cutoffHz = 1000; f.resonance = 1.f;
        const double g = gainAt(f, 1000, 0.01f) - gainAt(f, 50, 0.01f);
        std::printf("     rezonans 10: %+.1f dB\n", g);
        CHECK(g > 10);
    });
    test("Stabilnosc: skrajne ustawienia i skoki cutoffu", [] {
        for (int t = 1; t <= 3; ++t) for (bool s : {false, true}) {
            StereoFilter flt; flt.init(SR);
            uint32_t r = 7; float peak = 0; bool finite = true;
            float l[32], q[32];
            for (int b = 0; b < 6000; ++b) {
                FilterParams f; f.type = FilterType(t); f.slope24 = s; f.resonance = 1; f.drive = float(b % 3) * 0.5f;
                r = r * 1664525u + 1013904223u; f.cutoffHz = 20.f * std::exp2(float(r >> 16) / 65536.f * 10.f);
                flt.set(f);
                for (int i = 0; i < 32; ++i) { r = r * 1664525u + 1013904223u; l[i] = q[i] = 4.f * (float(r >> 16) / 32768.f - 1.f); }
                flt.process(l, q, 32);
                for (float v : l) { finite = finite && std::isfinite(v); peak = std::fmax(peak, std::fabs(v)); }
            }
            CHECK(finite); CHECK(peak < 371);   // granica: 16 (wagi HP24) * prog nasycenia przy drive 0
        }
    });

    std::printf(fails ? "\n%d bledow\n" : "\nwszystko OK\n", fails);
    return fails ? 1 : 0;
}
