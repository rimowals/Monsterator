// Monsterator - stereofoniczny filtr 12/24 dB (dwa stopnie SVF, calkowanie trapezowe) z nasyceniem
#pragma once
#include <cstdint>

namespace mon {

enum class FilterType : uint8_t { Bypass, LowPass, BandPass, HighPass };

struct FilterParams {
    FilterType type = FilterType::LowPass;
    bool  slope24   = true;
    float cutoffHz  = 20000.f;
    float resonance = 0.f;   // 0..1
    float drive     = 0.f;   // 0..1
};

class StereoFilter {
public:
    void init(float sampleRate) { sr_ = sampleRate; reset(); set(FilterParams{}); }
    void reset() { for (auto& c : z_) for (float& v : c) v = 0.f; }
    void set(const FilterParams& p);               // raz na blok (16-32 probki)
    void process(float* left, float* right, int frames);  // w miejscu

private:
    struct Coef { float k, a1, a2, a3; };
    template <FilterType T, bool S24> void run(float* x, int frames, float* z);

    float sr_ = 48000.f;
    FilterType type_ = FilterType::LowPass;
    bool s24_ = true;
    Coef c1_{}, c2_{};
    float in_ = 1.f, out_ = 1.f;
    float z_[2][4] = {};
};

} // namespace mon
