#include "mon/filter.h"
#include <cmath>

namespace mon {

namespace {
// Miekkie nasycenie szescienne: nachylenie 1 w zerze, granica +/-1, bez dzielenia.
inline float sat(float x) {
    x = x < -1.5f ? -1.5f : (x > 1.5f ? 1.5f : x);
    return x - (4.f / 27.f) * x * x * x;
}
// Odczepy drabinki: [wejscie petli, y1, y2, y3, y4]
const float kMix[4][2][5] = {
    {{1, 0, 0, 0, 0}, {1, 0, 0, 0, 0}},
    {{0, 0, 1, 0, 0}, {0, 0, 0, 0, 1}},                  // LP12, LP24
    {{0, 1.26f, -1.26f, 0, 0}, {0, 0, 2.33f, -4.66f, 2.33f}},   // BP12, BP24: poziomy zmierzone
    {{1.12f, -2.24f, 1.12f, 0, 0}, {1, -4, 6, -4, 1}}};              // HP12, HP24
}

float StereoFilter::cutoffHz(float cutoff, float control, float keyTrack, float key, float octaves) {
    const float e = 9.97f * (cutoff + control - 1.f) + 0.693147f * (octaves + keyTrack * (key - 9.f) / 12.f);
    return 1548.f * std::exp(e > 4.f ? 4.f : e);
}

void StereoFilter::set(const FilterParams& p) {
    type_ = p.type;
    float fc = p.cutoffHz;
    fc = fc < 8.f ? 8.f : (fc > 0.45f * sr_ ? 0.45f * sr_ : fc);
    const float r = p.resonance < 0.f ? 0.f : (p.resonance > 1.f ? 1.f : p.resonance);
    const float g = std::tan(3.14159265f * fc / sr_);
    a_ = 1.f / (1.f + g);
    G_ = g * a_;
    G4_ = G_ * G_ * G_ * G_;
    k_ = 3.4f * r;
    norm_ = 1.f / (1.f + k_ * G4_);
    // Drive: wzmocnienie rosnie, a prog nasycenia spada (dopasowane do probek 0, 2.5, 5, 10).
    const float d = p.drive < 0.f ? 0.f : (p.drive > 1.f ? 1.f : p.drive);
    const float gain = 1.f + 3.1f * (1.f - std::exp(-4.3f * d));
    const float ceil = 1.8f / std::pow(d < 0.05f ? 0.05f : d, 0.8f) * (p.warm ? 0.9f : 1.f);
    in_ = gain / ceil;
    out_ = ceil * (1.f + 0.17f * (r > 0.25f ? 1.f : 4.f * r));
    const float* m = kMix[int(p.type)][p.slope24 ? 1 : 0];
    for (int i = 0; i < 5; ++i) mix_[i] = m[i];
}

void StereoFilter::run(float* __restrict x, int frames, float* z) {
    float s1 = z[0], s2 = z[1], s3 = z[2], s4 = z[3];
    const float G = G_, a = a_, k = k_, norm = norm_, in = in_;
    const float m0 = mix_[0] * out_, m1 = mix_[1] * out_, m2 = mix_[2] * out_, m3 = mix_[3] * out_, m4 = mix_[4] * out_;
    for (int n = 0; n < frames; ++n) {
        const float S = a * (s4 + G * (s3 + G * (s2 + G * s1)));
        const float u = sat((x[n] * in - k * S) * norm);
        float v = (u - s1) * G;  const float y1 = v + s1;  s1 = y1 + v;
        v = (y1 - s2) * G;       const float y2 = v + s2;  s2 = y2 + v;
        v = (y2 - s3) * G;       const float y3 = v + s3;  s3 = y3 + v;
        v = (y3 - s4) * G;       const float y4 = v + s4;  s4 = y4 + v;
        x[n] = m0 * u + m1 * y1 + m2 * y2 + m3 * y3 + m4 * y4;
    }
    z[0] = s1; z[1] = s2; z[2] = s3; z[3] = s4;
}

void StereoFilter::process(float* left, float* right, int frames) {
    if (type_ == FilterType::Bypass) return;
    run(left, frames, z_[0]);
    run(right, frames, z_[1]);
}

} // namespace mon
