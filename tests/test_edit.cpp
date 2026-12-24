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
    ok = ok && a.sync == b.sync && a.fx.sync == b.fx.sync && (a.arp.rateSeconds > 0.f) == (b.arp.rateSeconds > 0.f);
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
    puts(bad ? "BLAD" : "wszystko OK"); return bad != 0;
}
