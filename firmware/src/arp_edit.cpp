// arp_edit.cpp - pokretla i kroki arpeggiatora: ta sama zmiana dla silnika i dla ekranu.
#include "engine.h"
#include <cmath>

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

} // namespace engine
