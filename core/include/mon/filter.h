// Monsterator - stereofoniczna drabinka 4-biegunowa (bez opoznienia w petli) z odczepami LP/BP/HP 12 i 24 dB
#pragma once
#include <cstdint>

namespace mon {

enum class FilterType : uint8_t { Bypass, LowPass, BandPass, HighPass };   // numery jak w banku

struct FilterParams {
    FilterType type = FilterType::LowPass;
    bool  slope24   = true;
    float cutoffHz  = 20000.f;
    float resonance = 0.f;   // 0..1
    float drive     = 0.f;   // 0..1
    bool  warm      = false;
};

class StereoFilter {
public:
    void init(float sampleRate) { sr_ = sampleRate; reset(); set(FilterParams{}); }
    void reset() { for (auto& c : z_) for (float& v : c) v = 0.f; }
    void set(const FilterParams& p);                      // raz na blok (16-32 probki)
    void process(float* left, float* right, int frames);  // w miejscu

    // Skala pokretel (0..1) zmierzona na probkach: 'key' to numer nuty MIDI, 'octaves' to modulacja.
    static float cutoffHz(float cutoff, float control, float keyTrack, float key, float octaves);

private:
    void run(float* x, int frames, float* z);

    float sr_ = 48000.f;
    FilterType type_ = FilterType::LowPass;
    float G_ = 0.f, lift_ = 0.f, G4_ = 0.f, a_ = 0.f, k_ = 0.f, norm_ = 1.f;
    float in_ = 1.f, out_ = 1.f;
    float mix_[5] = {0.f, 0.f, 0.f, 0.f, 1.f};            // wagi odczepow: wejscie petli i 4 stopnie
    float z_[2][4] = {};
};

} // namespace mon
