// Monsterator - obwiednia ADSR o ksztalcie i czasach zmierzonych na probkach wzorcowych
#pragma once
#include <cmath>

namespace mon {

struct EnvParams { float a = 0.f, d = 0.f, s = 1.f, r = 0.f; };   // pokretla 0..1

class Envelope {
public:
    // Czas etapu w sekundach: v=0.5 to ok. 1 s (atak) / 1.3 s (opadanie).
    static float attackTime(float v) { return 0.0320f * (std::exp2(10.f * v) - 1.f); }
    static float decayTime(float v)  { return 0.0410f * (std::exp2(10.f * v) - 1.f); }

    void set(const EnvParams& p) { p_ = p; }
    void gateOn(bool restart)  { if (restart || st_ == Idle) { from_ = v_; u_ = 0.f; st_ = Attack; } }
    void gateOff()             { if (st_ != Idle) { from_ = v_; u_ = 0.f; st_ = Release; } }
    void reset()               { st_ = Idle; v_ = 0.f; }
    bool active() const        { return st_ != Idle; }
    float value() const        { return v_; }            // poziom; glosnosc to jego kwadrat

    void advance(float dt) {
        switch (st_) {
        case Attack: {
            const float T = kMin + attackTime(p_.a);
            u_ = T > dt ? u_ + dt / T : 1.f;
            if (u_ >= 1.f) { v_ = 1.f; u_ = 0.f; st_ = Decay; break; }
            const float q = 1.f - u_;
            v_ = from_ + (1.f - from_) * (1.f - q * q);
            break;
        }
        case Decay:
            step(decayTime(p_.d), dt, 1.f, p_.s);
            break;
        case Release:
            step(3.f * kMin + decayTime(p_.r), dt, from_, 0.f);
            if (u_ >= 1.f) { st_ = Idle; v_ = 0.f; }
            break;
        default: break;
        }
    }

private:
    static constexpr float kMin = 0.0007f;              // zerowy atak i release bez trzasku
    enum St { Idle, Attack, Decay, Release };
    void step(float T, float dt, float from, float to) {
        u_ = T > dt ? u_ + dt / T : 1.f;
        if (u_ > 1.f) u_ = 1.f;
        const float q = 1.f - u_;
        v_ = to + (from - to) * q * q * q;
    }
    EnvParams p_;
    St st_ = Idle;
    float v_ = 0.f, u_ = 0.f, from_ = 0.f;
};

} // namespace mon
