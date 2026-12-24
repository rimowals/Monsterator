// arp_edit.cpp - pokretla i kroki arpeggiatora: ta sama zmiana dla silnika, dla ekranu i dla zapisu.
#include "engine.h"
#include <cmath>
#include <initializer_list>

using namespace mon;

namespace engine {

static int pick(float v, int top) { const int i = int(v * float(top) + 0.5f); return i < 0 ? 0 : i > top ? top : i; }

float arp(const Patch& p, int k) {
    const ArpParams& a = p.arp;
    switch (k) {
    case ArpTime:
        if (a.rateSeconds > 0.f) { const float v = 0.5f - std::log(a.rateSeconds / arpSeconds(0.5f)) / 4.387f; return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }
        for (int i = 0; i < 18; ++i) if (a.rateBeats > 0.5f * (arpBeats(float(i) / 18.f) + arpBeats(float(i + 1) / 18.f))) return float(i) / 18.f;
        return 1.f;
    case ArpGate:    return a.gate;
    case ArpOctave:  return float(a.octaves - 1) / 3.f;
    case ArpWrap:    return float(a.wrap) / 16.f;
    case ArpSwing:   return a.swing * 1.5f;
    case ArpVelo:    return float(int(a.velSource)) / 4.f;
    case ArpSteps:   return float(a.steps - 1) / 15.f;
    case ArpTransp:  return float(a.transpose + 24) / 48.f;
    case ArpModeSel: return float(int(a.mode));
    case ArpLatch:   return a.hold ? 1.f : 0.f;
    default:         return 0.f;
    }
}

void setArp(Patch& p, int k, float v) {
    ArpParams& a = p.arp;
    switch (k) {
    case ArpTime:    if (a.rateSeconds > 0.f) a.rateSeconds = arpSeconds(v); else a.rateBeats = arpBeats(v); break;
    case ArpGate:    a.gate = v; break;
    case ArpOctave:  a.octaves = uint8_t(pick(v, 3) + 1); break;
    case ArpWrap:    a.wrap = uint8_t(pick(v, 16)); break;
    case ArpSwing:   a.swing = v / 1.5f; break;
    case ArpVelo:    a.velSource = VelocitySource(pick(v, 4)); break;
    case ArpSteps:   a.steps = uint8_t(pick(v, 15) + 1); break;
    case ArpTransp:  a.transpose = int8_t(pick(v, 48) - 24); break;
    case ArpModeSel: a.mode = ArpMode(int(v)); break;
    case ArpLatch:   a.hold = v > 0.5f; break;
    default: break;
    }
}

void setStep(Patch& p, int sf, float v) {
    ArpStep& s = p.arp.pattern[sf & 15];
    switch (sf >> 4) {
    case StepVelocity:  s.velocity = uint8_t(v); break;
    case StepTranspose: s.transpose = int8_t(v); break;
    default:            s.hold = v > 0.5f; break;
    }
}

// ---- surowe wartosci (numery: docs/PARAMETERS.md) ----
enum Extra { XSteps = kRawParams, XTransp, XLatch };

void rawFromBank(const float* bank, float* raw) {
    for (int i = 0; i < kRaw; ++i) raw[i] = i < kRawParams ? bank[i] : 0.f;
    raw[XSteps] = 1.f; raw[XTransp] = 0.5f;
}
void decode(const float* raw, const char* name, Patch& p) {
    decodePatch(raw, name, p);
    setArp(p, ArpSteps, raw[XSteps]); setArp(p, ArpTransp, raw[XTransp]); setArp(p, ArpLatch, raw[XLatch]);
}
void rawParam(float* raw, int i, float v) {
    static const uint8_t at[ParamCount][2] = {{54, 54}, {56, 56}, {0, 4}, {1, 5}, {2, 6}, {59, 59}, {25, 25}, {143, 143}};
    if (i < ParamCount) raw[at[i][0]] = raw[at[i][1]] = v;
}
void rawSwitch(float* raw, int i, bool on) {
    static const uint8_t at[SwitchCount] = {217, 221, 223, 218, 222, 220, 224, 219};
    raw[at[i]] = on ? 1.f : 0.f;
}
void rawArp(float* raw, int k, float v) {
    switch (k) {
    case ArpTime:    raw[11] = v; break;
    case ArpGate:    raw[8] = v; break;
    case ArpOctave:  raw[10] = v; break;
    case ArpWrap:    raw[13] = v; break;
    case ArpSwing:   raw[243] = v; break;
    case ArpVelo:    raw[12] = v; break;
    case ArpSteps:   raw[XSteps] = v; break;
    case ArpTransp:  raw[XTransp] = v; break;
    case ArpModeSel: raw[9] = v / 9.f; break;
    case ArpLatch:   raw[XLatch] = v; break;
    default: break;
    }
}
void rawStep(float* raw, int sf, float v) {
    const int s = sf & 15;
    switch (sf >> 4) {
    case StepVelocity:  raw[181 + s] = v / 127.f; break;
    case StepTranspose: raw[165 + s] = (v + 24.f) / 48.f; break;
    default:            raw[149 + s] = v; break;
    }
}
void rawInit(float* raw) {
    for (int i = 0; i < kRaw; ++i) raw[i] = 0.f;
    raw[XSteps] = 1.f; raw[XTransp] = 0.5f;
    for (int o = 0; o < 4; ++o) {                                              // detune, fine, invert, note, octave, pan, faza, retrig, stereo, glosy, poziom, fala
        float* q = raw + 81 + 12 * o;
        q[0] = o ? 0.4f : 0.45f; q[1] = q[3] = q[5] = 0.5f; q[4] = o == 1 ? 4.f / 6.f : 0.5f; q[8] = 1.f;
        q[9] = o < 2 ? 1.f : 0.f; q[10] = o ? 0.5f : 1.f; q[11] = 1.f / 7.f;
    }
    raw[42] = 0.6f; raw[45] = 0.2f; raw[46] = 1.f / 3.f;                       // filtr A: LP 24
    raw[48] = 0.6f;                                                            // filtr B: BYPASS
    for (int e : {3, 7, 74, 78}) raw[e] = 1.f;                                 // sustain
    raw[2] = raw[6] = 0.35f;
    raw[54] = 0.5f; raw[55] = 0.3f;
    raw[60] = raw[65] = 0.5f; raw[61] = raw[66] = 0.5f;                        // LFO
    raw[68] = raw[69] = raw[70] = 0.5f;
    raw[138] = 1.f / 23.f; raw[139] = 0.5f; raw[148] = 1.f;
    for (int i : {197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 208, 209, 211, 212, 214, 215}) raw[i] = 0.5f;
    raw[8] = 0.5f; raw[11] = 12.f / 18.f;                                      // arp: gate, 1/16
    for (int i = 0; i < 16; ++i) { raw[165 + i] = 0.5f; raw[181 + i] = 100.f / 127.f; }
    raw[220] = raw[224] = 1.f; raw[25] = raw[143] = 0.3f; raw[26] = 0.4f; raw[28] = 0.3f; raw[31] = 0.5f;
    raw[32] = 9.f / 15.f; raw[33] = 10.f / 15.f; raw[34] = 1.f;
    raw[142] = raw[145] = 0.5f; raw[146] = 1.f;
}

} // namespace engine
