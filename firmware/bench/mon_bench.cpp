#include "mon_bench.h"
#include "mon/filter.h"
#include "mon/osc.h"

// Sekcja w DTCM. Musi istniec w skrypcie linkera (.ld), patrz README w tym folderze.
#ifndef MON_DTCM
#define MON_DTCM __attribute__((section(".dtcm_bss")))
#endif

using namespace mon;

volatile mon_bench_result g_mon_bench;

namespace {
constexpr int kBlock = 32;
constexpr int kRuns = 200;

MON_DTCM WaveTables s_tables;
MON_DTCM float s_l[kBlock];
MON_DTCM float s_r[kBlock];
UnisonOsc s_osc[4];          // maja wartosci poczatkowe, wiec zwykly RAM (przez D-Cache)
StereoFilter s_flt[2];

// Rejestry rdzenia Cortex-M7 (adresy z ARMv7-M ARM), bez zaleznosci od CMSIS.
inline volatile uint32_t& reg(uint32_t a) { return *reinterpret_cast<volatile uint32_t*>(a); }
inline uint32_t cycles() { return reg(0xE0001004u); }
void cyclesInit() {
    reg(0xE000EDFCu) = reg(0xE000EDFCu) | (1u << 24);   // DEMCR.TRCENA
    reg(0xE0001FB0u) = 0xC5ACCE55u;                     // DWT_LAR: odblokowanie
    reg(0xE0001004u) = 0;
    reg(0xE0001000u) = reg(0xE0001000u) | 1u;           // CYCCNTENA
}

// Najmniejszy wynik z wielu prob: bez przerwan i zimnego cache.
template <class F> float measure(F&& f) {
    uint32_t best = 0xFFFFFFFFu;
    for (int i = 0; i < kRuns; ++i) {
        const uint32_t t0 = cycles();
        f();
        const uint32_t dt = cycles() - t0;
        if (dt < best) best = dt;
    }
    return float(best) / float(kBlock);
}

void clear() { for (int i = 0; i < kBlock; ++i) s_l[i] = s_r[i] = 0.f; }

void setVoices(UnisonOsc& o, int v, float hz) {
    OscParams p; p.voices = uint8_t(v); p.detuneCents = 15.f;
    o.setParams(p); o.setFrequency(hz); o.noteOn();
}
} // namespace

extern "C" void mon_bench_run(void) {
    cyclesInit();
    uint32_t t0 = cycles();
    s_tables.build();
    g_mon_bench.table_ms = float(cycles() - t0) / 600000.f;

    for (int i = 0; i < 4; ++i) s_osc[i].init(&s_tables, 48000.f, 1000u + uint32_t(i));
    for (auto& f : s_flt) f.init(48000.f);

    auto oscCost = [](int v) { setVoices(s_osc[0], v, 220.f); return measure([] { s_osc[0].render(s_l, s_r, kBlock); }); };
    clear();
    g_mon_bench.osc1 = oscCost(1);
    const float o2 = oscCost(2), o8 = oscCost(8);
    g_mon_bench.osc2 = o2; g_mon_bench.osc8 = o8;
    g_mon_bench.per_voice = (o8 - o2) / 6.f;

    FilterParams fp; fp.cutoffHz = 2000.f; fp.resonance = 0.4f; fp.drive = 0.3f;
    auto fltCost = [&fp](bool s24) { fp.slope24 = s24; s_flt[0].set(fp); return measure([] { s_flt[0].process(s_l, s_r, kBlock); }); };
    g_mon_bench.filter12 = fltCost(false);
    g_mon_bench.filter24 = fltCost(true);

    for (int i = 0; i < 4; ++i) setVoices(s_osc[i], 8, 110.f * float(i + 1));
    s_flt[1].set(fp);
    g_mon_bench.note_heavy = measure([] {
        for (int part = 0; part < 2; ++part) {
            clear();
            s_osc[2 * part].render(s_l, s_r, kBlock);
            s_osc[2 * part + 1].render(s_l, s_r, kBlock);
            s_flt[part].process(s_l, s_r, kBlock);
        }
    });
    g_mon_bench.checksum = s_l[0] + s_r[kBlock - 1];
}
