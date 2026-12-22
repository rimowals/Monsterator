// Demo odsluchowe: arpeggiator + 2 oscylatory unisono + filtr -> WAV 48 kHz stereo.
// Prowizoryczny glos z prosta obwiednia, wylacznie do oceny brzmienia oscylatora i filtra.
#include "mon/arp.h"
#include "mon/filter.h"
#include "mon/osc.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mon;
static WaveTables wt;
static constexpr float SR = 48000.f;
static constexpr int B = 32;

struct Voice {
    UnisonOsc o1, o2; StereoFilter f;
    int note = -1; bool gate = false; float env = 0, fenv = 0, vel = 0;
    void init(uint32_t s) {
        o1.init(&wt, SR, s); o2.init(&wt, SR, s * 7919u + 1u); f.init(SR);
        OscParams p; p.wave = Wave::Saw; p.voices = 8; p.detuneCents = 14; o1.setParams(p);
        p.detuneCents = 9; p.level = 0.6f; o2.setParams(p);
    }
    void on(int n, int v) {
        note = n; gate = true; env = 0; fenv = 1; vel = float(v) / 127.f; f.reset();
        const float hz = 440.f * std::exp2(float(n - 69) / 12.f);
        o1.setFrequency(hz); o2.setFrequency(hz * 2.f); o1.noteOn(); o2.noteOn();
    }
    void render(float* L, float* R, float cutoff, float reso, float rel) {
        if (note < 0) return;
        float l[B] = {}, r[B] = {};
        o1.render(l, r, B); o2.render(l, r, B);
        FilterParams p; p.cutoffHz = cutoff * std::exp2(3.f * fenv * vel); p.resonance = reso; p.drive = 0.15f;
        f.set(p); f.process(l, r, B);
        const float ka = 1.f - std::exp(-1.f / (0.004f * SR)), kr = std::exp(-1.f / (rel * SR));
        for (int i = 0; i < B; ++i) {
            env = gate ? env + ka * (1.f - env) : env * kr;
            L[i] += l[i] * env * vel; R[i] += r[i] * env * vel;
        }
        fenv *= std::exp(-float(B) / (0.12f * SR));
        if (!gate && env < 1e-4f) note = -1;
    }
};

struct Bank : NoteSink {
    Voice v[16]; int next = 0;
    void noteOn(uint32_t, uint8_t n, uint8_t vel) override { v[next].on(n, vel); next = (next + 1) % 16; }
    void noteOff(uint32_t, uint8_t n) override { for (auto& x : v) if (x.note == n && x.gate) { x.gate = false; break; } }
};

int main(int argc, char** argv) {
    wt.build();
    static Bank bank;
    for (int i = 0; i < 16; ++i) bank.v[i].init(uint32_t(i) + 1u);
    Arpeggiator arp; arp.setSampleRate(SR); arp.setTempo(128);
    arp.params().mode = ArpMode::UpDown; arp.params().octaves = 2; arp.params().gate = 0.6f;
    arp.params().velSource = VelocitySource::Step;
    const uint8_t vels[16] = {127, 70, 90, 70, 120, 75, 100, 60, 127, 70, 90, 70, 120, 100, 80, 110};
    for (int i = 0; i < 16; ++i) arp.params().pattern[i].velocity = vels[i];

    const int chords[4][3] = {{57, 60, 64}, {53, 57, 60}, {48, 52, 55}, {55, 59, 62}};
    const int bar = int(SR * 60 / 128 * 4) / B * B;
    std::vector<float> L, R;
    auto seg = [&](int frames, bool useArp, float c0, float c1, float reso, float rel) {
        for (int i = 0; i < frames; i += B) {
            if (useArp) arp.process(B, bank);
            float l[B] = {}, r[B] = {};
            const float x = float(i) / float(frames), c = c0 * std::pow(c1 / c0, x);
            for (auto& v : bank.v) v.render(l, r, c, reso, rel);
            L.insert(L.end(), l, l + B); R.insert(R.end(), r, r + B);
        }
    };
    for (int k = 0; k < 4; ++k) {                          // 4 takty arpeggio, filtr sie otwiera
        for (int n : chords[k]) arp.noteOn(uint8_t(n), 100);
        seg(bar, true, 220.f * float(1 << k), 440.f * float(1 << k), 0.45f, 0.12f);
        for (int n : chords[k]) arp.noteOff(uint8_t(n));
    }
    for (int k = 0; k < 2; ++k) {                          // 2 akordy supersaw
        for (int n : chords[k * 2]) { bank.noteOn(0, uint8_t(n), 100); bank.noteOn(0, uint8_t(n + 12), 80); }
        seg(bar * 3 / 4, false, 900.f, 5000.f, 0.1f, 0.25f);
        for (int n : chords[k * 2]) { bank.noteOff(0, uint8_t(n)); bank.noteOff(0, uint8_t(n + 12)); }
        seg(bar / 4 / B * B, false, 5000.f, 3000.f, 0.1f, 0.25f);
    }
    seg(int(SR) / B * B, false, 3000.f, 1500.f, 0.1f, 0.25f);

    float pk = 1e-6f; for (size_t i = 0; i < L.size(); ++i) pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i])));
    const float g = 0.89f / pk;
    std::FILE* f = std::fopen(argc > 1 ? argv[1] : "demo.wav", "wb"); if (!f) return 1;
    auto u32 = [f](uint32_t v) { for (int i = 0; i < 4; ++i) std::fputc(int(v >> (8 * i)) & 255, f); };
    auto u16 = [f](uint32_t v) { std::fputc(int(v & 255), f); std::fputc(int(v >> 8) & 255, f); };
    const uint32_t bytes = uint32_t(L.size() * 4);
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2);
    u32(48000); u32(48000 * 4); u16(4); u16(16); std::fwrite("data", 1, 4, f); u32(bytes);
    for (size_t i = 0; i < L.size(); ++i) { u16(uint32_t(int(L[i] * g * 32767)) & 0xFFFF); u16(uint32_t(int(R[i] * g * 32767)) & 0xFFFF); }
    std::fclose(f);
    std::printf("%.1f s, szczyt przed normalizacja %.2f\n", double(L.size()) / 48000, double(pk));
    return 0;
}
