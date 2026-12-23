#include "mon/patch.h"
#include <cmath>

namespace mon {

namespace {
int pick(float v, int maxIndex) { const int i = int(v * float(maxIndex) + 0.5f); return i < 0 ? 0 : (i > maxIndex ? maxIndex : i); }
bool on(float v) { return v >= 0.5f; }
// Kolejne wartosci rytmiczne od 'whole' cwiercnut w dol: x, x/2 z kropka, x triola, x/2...
float rhythm(float whole, int i) {
    static const float k[3] = {1.f, 0.75f, 2.f / 3.f};
    float b = whole * k[i % 3];
    for (int o = i / 3; o > 0; --o) b *= 0.5f;
    return b;
}
} // namespace

float arpBeats(float v) { return rhythm(4.f, pick(v, 18)); }                                 // 1/1 .. 1/64
float lfoBeats(float v) { const int i = pick(v, 35); return i == 0 ? 48.f : rhythm(32.f, i - 1); }   // 8/1D .. 1/256T

void decodePatch(const float* p, const char* name, Patch& o) {
    o = Patch{};
    for (int i = 0; i < 35 && name && name[i]; ++i) o.name[i] = name[i];

    static const int kOsc[4] = {81, 93, 105, 117};
    for (int i = 0; i < 4; ++i) {
        const float* q = p + kOsc[i];
        OscParams& s = o.osc[i];
        s.detune = q[0];
        s.invert = on(q[2]);
        s.pan = 2.f * q[5] - 1.f;
        s.phase = q[6];
        s.retrig = on(q[7]);
        s.stereo = q[8];
        s.voices = uint8_t(pick(q[9], 8));
        s.level = q[10];
        s.wave = Wave(pick(q[11], 7));
        o.tune[i].fine = 2.f * q[1] - 1.f;
        o.tune[i].note = pick(q[3], 14) - 7;
        o.tune[i].octave = pick(q[4], 6) - 3;
    }
    for (int f = 0; f < 2; ++f) {
        const float* q = p + (f ? 48 : 42);
        o.cutoff[f] = q[0];
        o.filter[f].drive = q[1];
        o.input[f] = uint8_t(pick(q[2], 2));
        o.reso[f] = q[3];
        o.filter[f].type = FilterType(pick(q[4], 3));
        o.filter[f].slope24 = !on(q[5]);
        o.filter[f].warm = on(p[57]);
        const float* a = p + 4 * f;
        o.amp[f] = {a[0], a[1], a[3], a[2]};
        const float* m = p + 71 + 4 * f;
        o.modEnv[f] = {m[0], m[1], m[3], m[2]};
        const float* l = p + 58 + 5 * f;
        o.lfo[f].free = on(l[0]);
        o.lfo[f].gain = l[1];
        o.lfo[f].offset = 2.f * l[2] - 1.f;
        o.lfo[f].rate = l[3];
        o.lfo[f].wave = LfoWave(pick(l[4], 10));
    }
    o.ctlCutoff = p[54]; o.keyTrack = p[55]; o.ctlReso = p[56];
    o.mainVol = p[68]; o.mix[0] = p[69]; o.mix[1] = p[70];
    o.mono = on(p[80]);
    o.bendRange = pick(p[138], 23) + 1;
    o.polyphony = pick(p[139], 16);
    if (o.polyphony < 1) o.polyphony = 1;
    o.portaAlways = on(p[140]);                                     // Normal; Slide = tylko przy legato
    const float t = p[141];
    o.portaTime = 3.f * t * t * t * t * t;
    o.sync = on(p[148]);

    static const int kAmount[16] = {197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 208, 209, 211, 212, 214, 215};
    static const int kSource[4] = {207, 210, 213, 216};
    for (int i = 0; i < 16; ++i) {
        ModSlot& s = o.mod[i];
        s.src = i < 8 ? ModSrc(int(ModSrc::ModEnv1) + i / 2) : ModSrc(pick(p[kSource[(i - 8) / 2]], 11));
        const int d = pick(p[225 + i], 32);
        s.dst = d < int(ModDst::Count) ? ModDst(d) : ModDst::None;
        s.amount = 20.f * p[kAmount[i]] - 10.f;
    }

    o.arpOn = on(p[217]);
    ArpParams& a = o.arp;
    a.gate = p[8];
    a.mode = ArpMode(pick(p[9], 9));
    a.octaves = uint8_t(pick(p[10], 3) + 1);
    a.rateBeats = arpBeats(p[11]);
    a.rateSeconds = o.sync ? 0.f : 0.2523f * std::exp(-4.387f * (p[11] - 0.5f));   // zmierzone
    a.velSource = VelocitySource(pick(p[12], 4));
    a.wrap = uint8_t(pick(p[13], 16));
    a.swing = p[243] * 2.f / 3.f;
    for (int i = 0; i < 16; ++i) {
        a.pattern[i].hold = on(p[149 + i]);
        a.pattern[i].transpose = int8_t(pick(p[165 + i], 48) - 24);
        a.pattern[i].velocity = uint8_t(pick(p[181 + i], 127));
    }
}

} // namespace mon
