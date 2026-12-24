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
const int kAmount[16] = {197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 208, 209, 211, 212, 214, 215};
const int kSource[4] = {207, 210, 213, 216};
} // namespace

float arpBeats(float v) { return rhythm(4.f, pick(v, 18)); }                                 // 1/1 .. 1/64
float arpSeconds(float v) { return 0.2523f * std::exp(-4.387f * (v - 0.5f)); }                // zmierzone
float lfoBeats(float v) { const int i = pick(v, 35); return i == 0 ? 48.f : rhythm(32.f, i - 1); }   // 8/1D .. 1/256T
float delayBeats(float v) { return rhythm(2.f, 15 - pick(v, 15)); }                          // 1/64 .. 1/2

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
    a.rateSeconds = o.sync ? 0.f : arpSeconds(p[11]);
    a.velSource = VelocitySource(pick(p[12], 4));
    a.wrap = uint8_t(pick(p[13], 16));
    a.swing = p[243] * 2.f / 3.f;
    for (int i = 0; i < 16; ++i) {
        a.pattern[i].hold = on(p[149 + i]);
        a.pattern[i].transpose = int8_t(pick(p[165 + i], 48) - 24);
        a.pattern[i].velocity = uint8_t(pick(p[181 + i], 127));
    }

    // Efekty: jednostki wedlug opisow samej wtyczki (bank/ref/params.csv).
    FxParams& f = o.fx;
    auto expo = [](float lo, float hi, float v) { return lo * std::pow(hi / lo, v); };
    f.sync = o.sync;
    f.chorus = on(p[218]); f.comp = on(p[219]); f.delay = on(p[220]); f.dist = on(p[221]);
    f.eq = on(p[222]); f.phaser = on(p[223]); f.reverb = on(p[224]);
    f.chDelayMs = 1.f + 39.f * p[14]; f.chDepth = p[15]; f.chWet = p[16]; f.chFeedback = p[17]; f.chDual = on(p[18]);
    f.chRateHz = expo(0.0134f, 27.5f, p[19]); f.chWidth = p[20];
    f.cpAttackMs = 0.1f + 299.9f * p[21]; f.cpReleaseMs = 1.f + 499.f * p[23]; f.cpThresholdDb = -30.f * p[24];
    f.cpRatio = 1.f / (1.f - 0.99f * p[22]);
    f.dlWet = p[25]; f.dlFeedback = p[26]; f.dlHighCutHz = expo(21120.f, 82.5f, p[27]); f.dlLowCutHz = expo(3.23f, 26483.f, p[28]);
    f.dlPingPong = on(p[29]); f.dlSmear = p[30]; f.dlSpread = p[31]; f.dlBeatsL = delayBeats(p[32]); f.dlBeatsR = delayBeats(p[33]);
    f.dlSecL = 0.031f * std::exp2(5.f * p[32]); f.dlSecR = 0.031f * std::exp2(5.f * p[33]); f.dlWidth = p[34];
    f.distAmount = p[35]; f.distWet = p[36]; f.distType = uint8_t(pick(p[37], 4));
    f.eqBassDb = 15.f * p[38]; f.eqBassHz = expo(13.75f, 880.f, p[39]); f.eqTrebleDb = 15.f * p[40]; f.eqTrebleHz = expo(440.f, 28160.f, p[41]);
    f.eq2 = on(p[242]);
    f.phCenter = p[129]; f.phWet = p[130]; f.phFeedback = p[131]; f.phGain = p[132]; f.phRate = p[133];
    f.phOffset = 2.f * p[134] - 1.f; f.phSpread = p[135]; f.phWidth = p[136];
    f.rvDamp = p[142]; f.rvWet = p[143]; f.rvPredelayMs = 200.f * p[144]; f.rvSize = p[145]; f.rvWidth = p[146];
}

Edit setRaw(Patch& p, int i, float v) {
    if (i >= 81 && i <= 128) {
        OscParams& s = p.osc[(i - 81) / 12]; OscTune& t = p.tune[(i - 81) / 12];
        switch ((i - 81) % 12) {
        case 0:  s.detune = v; return Edit::Smooth;
        case 1:  t.fine = 2.f * v - 1.f; return Edit::Live;
        case 2:  s.invert = on(v); return Edit::Jump;
        case 3:  t.note = pick(v, 14) - 7; return Edit::Live;
        case 4:  t.octave = pick(v, 6) - 3; return Edit::Live;
        case 5:  s.pan = 2.f * v - 1.f; return Edit::Live;
        case 6:  s.phase = v; return Edit::Live;                      // faza i retrig licza sie od nastepnej nuty
        case 7:  s.retrig = on(v); return Edit::Live;
        case 8:  s.stereo = v; return Edit::Smooth;
        case 9:  s.voices = uint8_t(pick(v, 8)); return Edit::Jump;
        case 10: s.level = v; return Edit::Live;
        default: s.wave = Wave(pick(v, 7)); return Edit::Jump;
        }
    }
    if ((i >= 0 && i < 8) || (i >= 71 && i < 79)) {
        EnvParams& e = i < 8 ? p.amp[i / 4] : p.modEnv[(i - 71) / 4];
        switch ((i < 8 ? i : i - 71) % 4) { case 0: e.a = v; break; case 1: e.d = v; break; case 2: e.r = v; break; default: e.s = v; break; }
        return Edit::Smooth;
    }
    if (i >= 42 && i < 54) {
        const int f = (i - 42) / 6;
        switch ((i - 42) % 6) {
        case 0:  p.cutoff[f] = v; return Edit::Live;
        case 1:  p.filter[f].drive = v; return Edit::Live;
        case 2:  p.input[f] = uint8_t(pick(v, 2)); return Edit::Jump;
        case 3:  p.reso[f] = v; return Edit::Live;
        case 4:  p.filter[f].type = FilterType(pick(v, 3)); return Edit::Jump;
        default: p.filter[f].slope24 = !on(v); return Edit::Jump;
        }
    }
    if (i >= 58 && i < 68) {
        LfoParams& l = p.lfo[(i - 58) / 5];
        switch ((i - 58) % 5) {
        case 0:  l.free = on(v); break;
        case 1:  l.gain = v; break;
        case 2:  l.offset = 2.f * v - 1.f; break;
        case 3:  l.rate = v; break;
        default: l.wave = LfoWave(pick(v, 10)); break;
        }
        return Edit::Live;
    }
    for (int k = 0; k < 16; ++k) if (i == kAmount[k]) { p.mod[k].amount = 20.f * v - 10.f; return Edit::Live; }
    for (int k = 0; k < 4; ++k) if (i == kSource[k]) { p.mod[8 + 2 * k].src = p.mod[9 + 2 * k].src = ModSrc(pick(v, 11)); return Edit::Live; }
    if (i >= 225 && i <= 240) { const int d = pick(v, 32); p.mod[i - 225].dst = d < int(ModDst::Count) ? ModDst(d) : ModDst::None; return Edit::Live; }
    switch (i) {
    case 54:  p.ctlCutoff = v; return Edit::Live;
    case 55:  p.keyTrack = v; return Edit::Live;
    case 56:  p.ctlReso = v; return Edit::Live;
    case 57:  p.filter[0].warm = p.filter[1].warm = on(v); return Edit::Jump;
    case 68:  p.mainVol = v; return Edit::Live;
    case 69:  p.mix[0] = v; return Edit::Live;
    case 70:  p.mix[1] = v; return Edit::Live;
    case 80:  p.mono = on(v); return Edit::Reset;
    case 138: p.bendRange = pick(v, 23) + 1; return Edit::Live;
    case 139: p.polyphony = pick(v, 16) < 1 ? 1 : pick(v, 16); return Edit::Live;
    case 140: p.portaAlways = on(v); return Edit::Live;
    case 141: p.portaTime = 3.f * v * v * v * v * v; return Edit::Live;
    case 148: p.sync = p.fx.sync = on(v); p.arp.rateSeconds = p.sync ? 0.f : arpSeconds(0.5f); return Edit::Sync;   // tempo arpeggiatora ustawia potem wolajacy
    default:  return Edit::None;
    }
}

} // namespace mon
