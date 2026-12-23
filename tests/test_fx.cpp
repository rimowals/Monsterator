// Testy efektow: czasy echa, granica petli, neutralnosc, stabilnosc.
#include "mon/patch.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace mon;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static auto mem = std::make_unique<FxMemory>();

static std::vector<float> run(const FxParams& p, std::vector<float> in, float bpm = 120) {
    Effects fx; fx.init(&mem->fast, &mem->slow, 48000); fx.set(p); fx.setTempo(bpm);
    std::vector<float> r = in;
    for (size_t i = 0; i + 32 <= in.size(); i += 32) fx.process(&in[i], &r[i], 32);
    return in;
}
static std::vector<float> click(int n) { std::vector<float> x(size_t(n), 0.f); x[0] = 1; return x; }
static void test(const char* name, void (*fn)()) { int f0 = fails; fn(); std::printf("%s %s\n", fails == f0 ? "ok  " : "FAIL", name); }

int main() {
    test("Wartosci rytmiczne delay i LFO", [] {
        CHECK(std::fabs(delayBeats(0) - 0.0625f) < 1e-5 && std::fabs(delayBeats(.6f) - 0.5f) < 1e-5 && delayBeats(1) == 2.f);
        CHECK(lfoBeats(0) == 48.f && std::fabs(lfoBeats(.45f) - 1.f) < 1e-5 && std::fabs(arpBeats(.5f) - .5f) < 1e-5);
    });
    test("Delay 1/8 przy 120 BPM: echo po 250 ms, drugie po 500", [] {
        FxParams p; p.delay = true; p.dlWet = 1; p.dlFeedback = .5f; p.dlLowCutHz = 1; auto y = run(p, click(48000));
        int a = 0; for (int i = 1; i < 18000; ++i) if (std::fabs(y[size_t(i)]) > std::fabs(y[size_t(a)])) a = i;
        int b = 18000; for (int i = 18000; i < 30000; ++i) if (std::fabs(y[size_t(i)]) > std::fabs(y[size_t(b)])) b = i;
        CHECK(a == 12000 && b == 24000 && y[size_t(b)] < y[size_t(a)]);
    });
    test("Delay: drzace tempo nie trzaska", [] {
        FxParams p; p.delay = true; p.dlWet = 1; p.dlFeedback = .5f;
        Effects fx; fx.init(&mem->fast, &mem->slow, 48000); fx.set(p); fx.setTempo(120);
        float d = 0, last = 0, l[32], r[32];
        for (int b = 0; b < 6000; ++b) {
            if (b % 200 == 0) fx.setTempo(120.f + .15f * float(b / 200 % 3 - 1));
            for (int i = 0; i < 32; ++i) l[i] = r[i] = .3f * float(std::sin(double(b * 32 + i) * .02));
            fx.process(l, r, 32);
            for (float v : l) { if (b > 1200) d = std::fmax(d, std::fabs(v - last)); last = v; }
        }
        CHECK(d < .02f);
    });
    test("Wylaczone efekty nie zmieniaja sygnalu", [] {
        std::vector<float> x(4800); for (size_t i = 0; i < x.size(); ++i) x[i] = float(std::sin(double(i) * .05));
        CHECK(run(FxParams{}, x) == x);
    });
    test("EQ bez podbicia i kompresor ponizej progu sa neutralne", [] {
        std::vector<float> x(9600); for (size_t i = 0; i < x.size(); ++i) x[i] = .1f * float(std::sin(double(i) * .05));
        FxParams p; p.eq = p.comp = true; p.cpRatio = 4; p.cpThresholdDb = 0; auto y = run(p, x);
        float d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::fmax(d, std::fabs(x[i] - y[i])); CHECK(d < 1e-5f);
    });
    test("Wszystko na maksimum: skonczone i ograniczone", [] {
        FxParams p; p.dist = p.phaser = p.chorus = p.delay = p.reverb = true;
        p.phFeedback = p.chFeedback = p.dlFeedback = p.dlSmear = p.rvSize = p.phGain = p.chDepth = 1; p.dlWet = p.rvWet = p.chWet = .5f; p.chRateHz = 27; p.dlPingPong = true;
        for (int t = 0; t < 5; ++t) {
            p.distType = uint8_t(t); p.distAmount = .7f;
            std::vector<float> x(480000); uint32_t s = 1; for (float& v : x) { s = s * 1664525u + 1013904223u; v = float(s >> 16) / 32768.f - 1.f; }
            float pk = 0; bool ok = true; for (float v : run(p, x)) { ok = ok && std::isfinite(v); pk = std::fmax(pk, std::fabs(v)); }
            CHECK(ok && pk < 200);
        }
    });
    std::printf(fails ? "\n%d bledow\n" : "\nwszystko OK\n", fails);
    return fails ? 1 : 0;
}
