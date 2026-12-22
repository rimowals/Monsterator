#include "mon/filter.h"
#include <cmath>

namespace mon {

namespace {
// Miekkie nasycenie szescienne: nachylenie 1 w zerze, granica +/-1, bez dzielenia.
inline float sat(float x) {
    x = x < -1.5f ? -1.5f : (x > 1.5f ? 1.5f : x);
    return x - (4.f / 27.f) * x * x * x;
}
}

void StereoFilter::set(const FilterParams& p) {
    type_ = p.type; s24_ = p.slope24;
    float fc = p.cutoffHz;
    fc = fc < 16.f ? 16.f : (fc > 0.45f * sr_ ? 0.45f * sr_ : fc);
    const float r = p.resonance < 0.f ? 0.f : (p.resonance > 1.f ? 1.f : p.resonance);
    const float g = std::tan(3.14159265f * fc / sr_);
    auto coef = [g](float k) {
        Coef c; c.k = k;
        c.a1 = 1.f / (1.f + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
        return c;
    };
    // Rezonans 0 = Butterworth. Rosnie tylko dobroc drugiego (rezonujacego) stopnia.
    const float q = (1.f - r) * (1.f - r);
    c1_ = coef(1.8478f);
    c2_ = coef(0.02f + ((s24_ ? 0.7654f : 1.4142f) - 0.02f) * q);
    // Drive podnosi poziom na wejsciu nasycenia i czesciowo kompensuje go na wyjsciu.
    in_  = 0.25f * (1.f + 7.f * p.drive);          // zapas 12 dB przy drive = 0
    out_ = 4.f / std::sqrt(1.f + 7.f * p.drive);
}

template <FilterType T, bool S24>
void StereoFilter::run(float* __restrict x, int frames, float* z) {
    float s1 = z[0], s2 = z[1], s3 = z[2], s4 = z[3];
    const Coef c1 = c1_, c2 = c2_;
    const float in = in_, out = out_;
    auto pick = [](float v0, float v1, float v2, float k) {
        if constexpr (T == FilterType::LowPass)       return v2;
        else if constexpr (T == FilterType::BandPass) return k * v1;
        else                                          return v0 - k * v1 - v2;
    };
    for (int n = 0; n < frames; ++n) {
        float v0 = sat(x[n] * in);
        if constexpr (S24) {
            const float v3 = v0 - s2;
            const float v1 = c1.a1 * s1 + c1.a2 * v3;
            const float v2 = s2 + c1.a2 * s1 + c1.a3 * v3;
            s1 = 2.f * v1 - s1; s2 = 2.f * v2 - s2;
            v0 = pick(v0, v1, v2, c1.k);
        }
        const float v3 = v0 - s4;
        const float v1 = c2.a1 * s3 + c2.a2 * v3;
        const float v2 = s4 + c2.a2 * s3 + c2.a3 * v3;
        s3 = sat(2.f * v1 - s3);                     // ogranicza rezonans jak w ukladzie analogowym
        s4 = 2.f * v2 - s4;
        x[n] = out * pick(v0, v1, v2, c2.k);
    }
    z[0] = s1; z[1] = s2; z[2] = s3; z[3] = s4;
}

void StereoFilter::process(float* left, float* right, int frames) {
    float* ch[2] = {left, right};
    for (int c = 0; c < 2; ++c) {
        switch (type_) {
        case FilterType::LowPass:
            s24_ ? run<FilterType::LowPass, true>(ch[c], frames, z_[c]) : run<FilterType::LowPass, false>(ch[c], frames, z_[c]); break;
        case FilterType::BandPass:
            s24_ ? run<FilterType::BandPass, true>(ch[c], frames, z_[c]) : run<FilterType::BandPass, false>(ch[c], frames, z_[c]); break;
        case FilterType::HighPass:
            s24_ ? run<FilterType::HighPass, true>(ch[c], frames, z_[c]) : run<FilterType::HighPass, false>(ch[c], frames, z_[c]); break;
        default: break;
        }
    }
}

} // namespace mon
