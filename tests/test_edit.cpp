// Edycja na zywo: setRaw musi dac to samo co pelne rozkodowanie, a zmiana w trakcie nuty nie moze trzaskac.
#include "mon/synth.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <random>
#include <vector>
using namespace mon;
static bool same(float a, float b) { return std::fabs(a - b) < 1e-6f; }
static bool same(const EnvParams& a, const EnvParams& b) { return a.a == b.a && a.d == b.d && a.s == b.s && a.r == b.r; }
static bool same(const FxParams& a, const FxParams& b) {
    return a.distType == b.distType && a.distAmount == b.distAmount && a.distWet == b.distWet && a.phCenter == b.phCenter && a.phSpread == b.phSpread && a.phOffset == b.phOffset && a.phWidth == b.phWidth && a.phRate == b.phRate
        && a.phGain == b.phGain && a.phFeedback == b.phFeedback && a.phWet == b.phWet && a.chDelayMs == b.chDelayMs && a.chDepth == b.chDepth && a.chRateHz == b.chRateHz && a.chFeedback == b.chFeedback && a.chWidth == b.chWidth && a.chWet == b.chWet && a.chDual == b.chDual
        && a.eqBassDb == b.eqBassDb && a.eqBassHz == b.eqBassHz && a.eqTrebleDb == b.eqTrebleDb && a.eqTrebleHz == b.eqTrebleHz && a.eq2 == b.eq2 && a.dlBeatsL == b.dlBeatsL && a.dlBeatsR == b.dlBeatsR && a.dlSecL == b.dlSecL && a.dlSecR == b.dlSecR
        && a.dlHighCutHz == b.dlHighCutHz && a.dlLowCutHz == b.dlLowCutHz && a.dlSmear == b.dlSmear && a.dlSpread == b.dlSpread && a.dlFeedback == b.dlFeedback && a.dlWidth == b.dlWidth && a.dlWet == b.dlWet && a.dlPingPong == b.dlPingPong
        && a.rvPredelayMs == b.rvPredelayMs && a.rvDamp == b.rvDamp && a.rvSize == b.rvSize && a.rvWidth == b.rvWidth && a.rvWet == b.rvWet && a.cpRatio == b.cpRatio && a.cpThresholdDb == b.cpThresholdDb && a.cpAttackMs == b.cpAttackMs && a.cpReleaseMs == b.cpReleaseMs
        && a.dist == b.dist && a.phaser == b.phaser && a.chorus == b.chorus && a.eq == b.eq && a.delay == b.delay && a.reverb == b.reverb && a.comp == b.comp && a.sync == b.sync;
}
static bool same(const Patch& a, const Patch& b) {
    bool ok = a.ctlCutoff == b.ctlCutoff && a.ctlReso == b.ctlReso && a.keyTrack == b.keyTrack && a.mainVol == b.mainVol && a.mono == b.mono && a.portaAlways == b.portaAlways
        && a.polyphony == b.polyphony && a.bendRange == b.bendRange && same(a.portaTime, b.portaTime);
    for (int i = 0; i < 4; ++i) {
        const OscParams &x = a.osc[i], &y = b.osc[i];
        ok = ok && x.wave == y.wave && x.voices == y.voices && x.detune == y.detune && x.stereo == y.stereo && same(x.pan, y.pan) && x.level == y.level && x.phase == y.phase && x.retrig == y.retrig && x.invert == y.invert
            && a.tune[i].octave == b.tune[i].octave && a.tune[i].note == b.tune[i].note && same(a.tune[i].fine, b.tune[i].fine);
    }
    for (int i = 0; i < 2; ++i) ok = ok && a.filter[i].type == b.filter[i].type && a.filter[i].slope24 == b.filter[i].slope24 && a.filter[i].drive == b.filter[i].drive && a.filter[i].warm == b.filter[i].warm
        && a.cutoff[i] == b.cutoff[i] && a.reso[i] == b.reso[i] && a.input[i] == b.input[i] && a.mix[i] == b.mix[i] && same(a.amp[i], b.amp[i]) && same(a.modEnv[i], b.modEnv[i]);
    ok = ok && a.sync == b.sync && same(a.fx, b.fx) && (a.arp.rateSeconds > 0.f) == (b.arp.rateSeconds > 0.f);
    for (int i = 0; i < 2; ++i) ok = ok && a.lfo[i].wave == b.lfo[i].wave && a.lfo[i].rate == b.lfo[i].rate && a.lfo[i].gain == b.lfo[i].gain && same(a.lfo[i].offset, b.lfo[i].offset) && a.lfo[i].free == b.lfo[i].free;
    for (int i = 0; i < 16; ++i) ok = ok && a.mod[i].src == b.mod[i].src && a.mod[i].dst == b.mod[i].dst && same(a.mod[i].amount, b.mod[i].amount);
    return ok;
}
int main(int, char** v) {
    std::ifstream f(v[1], std::ios::binary); std::vector<char> bank(std::istreambuf_iterator<char>(f), {});
    if (bank.size() != 518160) { puts("brak bank.bin"); return 1; }
    int bad = 0; std::mt19937 rng(5); std::vector<int> idx;
    Patch probe; for (int i = 0; i < kRawParams; ++i) if (setRaw(probe, i, 0.5f) != Edit::None) idx.push_back(i);
    for (int n = 0; n < 512; ++n) {
        float raw[kRawParams]; memcpy(raw, &bank[size_t(16 + n * 1012 + 36)], sizeof raw);
        Patch p, q; decodePatch(raw, "", p);
        for (int e = 0; e < 40; ++e) { const int i = idx[rng() % idx.size()]; raw[i] = float(rng() % 1001) / 1000.f; setRaw(p, i, raw[i]); }
        decodePatch(raw, "", q); bad += !same(p, q);
    }
    printf("setRaw: %d wartosci, 512 brzmien, roznych %d\n", int(idx.size()), bad);

    // Sinus 220 Hz przez otwarty filtr. Trzask = duza druga roznica w chwili zmiany.
    auto wt = std::make_unique<WaveTables>(); wt->build();
    auto run = [&](int i, float from, float to, bool raw) {
        auto s = std::make_unique<Synth>(); s->init(wt.get(), nullptr, nullptr, 48828.125f);
        float r[kRawParams]; for (float& x : r) x = 0.f;
        for (int m : {197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 208, 209, 211, 212, 214, 215}) r[m] = 0.5f;
        for (int o = 0; o < 4; ++o) { float* q = r + 81 + 12 * o; q[1] = q[3] = q[4] = q[5] = 0.5f; q[7] = 1.f; q[10] = 1.f; }
        r[90] = 1.f / 8.f; r[42] = 0.9f; r[46] = 1.f / 3.f; r[3] = r[7] = 1.f; r[2] = 0.3f; r[54] = r[68] = r[69] = r[70] = 0.5f; r[139] = 0.5f;
        r[i] = from; Patch p; decodePatch(r, "", p); s->setPatch(p); s->noteOn(57, 100);
        float l[64], q[64]; std::vector<float> out;
        for (int b = 0; b < 400; ++b) {
            if (b == 200) { const Edit e = setRaw(s->live(), i, to); if (!raw && e != Edit::Live) s->applyVoices(e == Edit::Jump); }
            s->render(l, q, 64); out.insert(out.end(), l, l + 64);
        }
        float worst = 0.f; for (size_t k = 200 * 64 - 2; k < 200 * 64 + 400; ++k) worst = std::max(worst, std::fabs(out[k + 1] - 2.f * out[k] + out[k - 1]));
        float after = 0.f; for (size_t k = 300 * 64; k < out.size() - 1; ++k) after = std::max(after, std::fabs(out[k + 1] - 2.f * out[k] + out[k - 1]));
        float peak = 0.f; for (size_t k = 300 * 64; k < out.size(); ++k) peak = std::max(peak, std::fabs(out[k]));
        printf("  zmiana %3d %.2f->%.2f: w chwili zmiany %.4f, potem %.4f, poziom %.2f\n", i, from, to, worst, after, peak);
        return worst;
    };
    bad += run(83, 0.f, 1.f, false) > 0.02f;                 // invert: najgorszy przypadek
    bad += run(90, 1.f / 8.f, 2.f / 8.f, false) > 0.02f;     // liczba glosow
    bad += run(92, 0.f, 2.f / 7.f, false) > 0.02f;           // sinus -> trojkat
    bad += run(47, 0.f, 1.f, false) > 0.02f;                 // nachylenie filtra
    bad += run(46, 1.f / 3.f, 1.f, false) > 0.02f;           // LP -> HP
    bad += run(3, 1.f, 0.7f, false) > 0.02f;                 // sustain
    // Efekty: sinus 220 Hz, zmiana w trakcie. Porownanie z ta sama zmiana wprowadzona skokiem nie jest potrzebne, liczy sie prog.
    auto mem = std::make_unique<FxMemory>();
    auto fxRun = [&](const char* what, void (*before)(FxParams&), void (*after)(FxParams&), float limit) {
        Effects fx; fx.init(&mem->fast, &mem->slow, 48828.125f);
        FxParams p; p.sync = false; p.dlSecL = p.dlSecR = 0.05f; before(p); fx.set(p);
        std::vector<float> out; double ph = 0;
        for (int b = 0; b < 3000; ++b) {
            if (b == 1500) { after(p); fx.set(p); }
            float l[32], r[32]; for (int i = 0; i < 32; ++i) { l[i] = r[i] = 0.2f * float(std::sin(ph)); ph += 6.283185307 * 220. / 48828.125; }
            fx.process(l, r, 32); out.insert(out.end(), l, l + 32);
        }
        auto worst = [&](size_t a, size_t b) { float w = 0.f; for (size_t k = a; k < b; ++k) w = std::max(w, std::fabs(out[k + 1] - 2.f * out[k] + out[k - 1])); return w; };
        const float w = worst(48000 - 2, 48000 + 6000), base = std::max(worst(40000, 47990), worst(80000, 95990));
        printf("  %-18s zmiana %.4f, normalnie %.4f\n", what, w, base); bad += w > base + limit;
    };
#define P [](FxParams& p)
    fxRun("dist wl.", P { p.distAmount = 0.2f; }, P { p.dist = true; }, 0.004f);
    fxRun("dist rodzaj", P { p.dist = true; p.distAmount = 0.2f; }, P { p.distType = 1; }, 0.004f);
    fxRun("phaser wl.", P { (void)p; }, P { p.phaser = true; }, 0.002f);
    fxRun("chorus wl.", P { (void)p; }, P { p.chorus = true; }, 0.002f);
    fxRun("chorus delay", P { p.chorus = true; }, P { p.chDelayMs = 12.f; }, 0.002f);
    fxRun("chorus dual", P { p.chorus = true; }, P { p.chDual = false; }, 0.002f);
    fxRun("eq bas", P { p.eq = true; }, P { p.eqBassDb = 12.f; }, 0.005f);
    fxRun("eq 2-pole", P { p.eq = true; p.eqBassDb = 6.f; }, P { p.eq2 = true; }, 0.002f);
    fxRun("chorus depth", P { p.chorus = true; }, P { p.chDepth = 0.6f; }, 0.002f);
    fxRun("delay wl.", P { p.dlFeedback = 0.6f; }, P { p.delay = true; }, 0.002f);
    fxRun("reverb wl.", P { (void)p; }, P { p.reverb = true; }, 0.002f);
    fxRun("delay wyl.", P { p.delay = true; }, P { p.delay = false; }, 0.002f);
    fxRun("delay wet", P { p.delay = true; }, P { p.dlWet = 0.8f; }, 0.002f);
    fxRun("delay czas", P { p.delay = true; }, P { p.dlSecL = p.dlSecR = 0.08f; }, 0.002f);
    fxRun("reverb wyl.", P { p.reverb = true; }, P { p.reverb = false; }, 0.002f);
    fxRun("reverb predelay", P { p.reverb = true; }, P { p.rvPredelayMs = 10.f; }, 0.002f);
    fxRun("comp wl.", P { p.cpRatio = 8.f; p.cpThresholdDb = -20.f; }, P { p.comp = true; }, 0.002f);
    puts(bad ? "BLAD" : "wszystko OK"); return bad != 0;
}
