// Monsterator - oscylator VA z unisono (tablice fal o ograniczonym pasmie, mipmapy co oktawe)
#pragma once
#include <cstdint>

namespace mon {

// Kolejnosc wlasna. Mapowanie numerow fal z banku robi konwerter.
enum class Wave : uint8_t { Sine, Saw, Triangle, Pulse, HPulse, QPulse, TriSaw, Noise, Count };

// Wspolne tablice fal. Na STM32 trzymac w DTCM (ok. 144 KB).
class WaveTables {
public:
    static constexpr int kBits   = 11;             // 2048 probek na poziomie 0
    static constexpr int kSize   = 1 << kBits;
    static constexpr int kLevels = 9;              // 512, 256, ... 2 harmoniczne
    static constexpr int kWaves  = 7;              // Noise nie ma tablicy
    static constexpr int kMinBits = 8;             // krotsze tablice daja slyszalne bledy interpolacji

    void build();                                  // raz, przy starcie

    static int harmonics(int level) { return (kSize / 4) >> level; }
    static constexpr int bits(int level) { return kBits - level > kMinBits ? kBits - level : kMinBits; }
    const float* table(Wave w, int level) const { return data_[int(w)] + offset(level); }
    static int levelFor(float freq, float sampleRate);

private:
    static constexpr int offset(int level) {       // kazdy poziom ma dodatkowa probke ochronna
        int o = 0;
        for (int i = 0; i < level; ++i) o += (1 << bits(i)) + 1;
        return o;
    }
    float data_[kWaves][5120 + kLevels];
};

struct OscParams {
    Wave    wave        = Wave::Saw;
    uint8_t voices      = 1;      // 0 = wylaczony, 1..8
    float   detune      = 0.f;    // 0..1, prawo szescienne (zmierzone)
    float   stereo      = 1.f;    // 0..1; przy 1 glosy sa skrajnie w lewo i w prawo
    float   pan         = 0.f;    // -1..1
    float   level       = 1.f;
    float   phase       = 0.f;    // 0..1
    bool    retrig      = false;
    bool    invert      = false;
};

class UnisonOsc {
public:
    static constexpr int kMaxVoices = 8;

    void init(const WaveTables* wt, float sampleRate, uint32_t seed);
    void setParams(const OscParams& p);
    void noteOn();                                 // fazy: retrig albo losowe
    void setFrequency(float hz);                   // raz na blok
    void setLevelPan(float level, float pan);      // modulacja glosnosci i panoramy
    void render(float* left, float* right, int frames);  // DODAJE do buforow

private:
    void updateIncrements();
    void updateGains();

    const WaveTables* wt_ = nullptr;
    OscParams p_;
    float sr_ = 48000.f, hz_ = 440.f;
    uint32_t rng_ = 1;
    uint32_t phase_[kMaxVoices] = {}, inc_[kMaxVoices] = {};
    float ratio_[kMaxVoices] = {}, gl_[kMaxVoices] = {}, gr_[kMaxVoices] = {};
};

static_assert(sizeof(WaveTables) < 160 * 1024, "tablice maja sie miescic w DTCM");

} // namespace mon
