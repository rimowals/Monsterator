// Monsterator - sekcja efektow: Distort, Phaser, Chorus, EQ, Delay, Reverb, Compressor (kolejnosc z panelu oryginalu)
#pragma once
#include <cstdint>

namespace mon {

struct FxParams {      // wartosci fizyczne po rozkodowaniu, a gdzie skala nieznana: 0..1
    bool dist = false, phaser = false, chorus = false, eq = false, delay = false, reverb = false, comp = false;
    uint8_t distType = 0;                                // OverDrive, FoldBack, Clip, Decimate, BitCrush
    float distAmount = 0.f, distWet = 1.f;
    float phCenter = .5f, phSpread = .5f, phOffset = 0.f, phWidth = 1.f, phRate = .19f, phGain = .3f, phFeedback = .3f, phWet = .5f;
    float chDelayMs = 8.f, chDepth = .5f, chRateHz = .3f, chFeedback = 0.f, chWidth = 1.f, chWet = .5f; bool chDual = true;
    float eqBassDb = 0.f, eqBassHz = 110.f, eqTrebleDb = 0.f, eqTrebleHz = 3520.f; bool eq2 = false;
    float dlBeatsL = .5f, dlBeatsR = .5f, dlSecL = .25f, dlSecR = .25f, dlHighCutHz = 20000.f, dlLowCutHz = 3.f, dlSmear = 0.f, dlSpread = .5f, dlFeedback = .4f, dlWidth = 1.f, dlWet = .3f; bool dlPingPong = false;
    float rvPredelayMs = 0.f, rvDamp = .5f, rvSize = .5f, rvWidth = 1.f, rvWet = .3f;
    float cpRatio = 1.f, cpThresholdDb = 0.f, cpAttackMs = 1.f, cpReleaseMs = 100.f;
    bool sync = true;
};

// Bufory w dwoch czesciach: szybka do SRAM (180 KB), duza do zewnetrznej PSRAM.
struct FxFast {
    static constexpr int kChorus = 1 << 12;
    static constexpr int kSmear = 1 << 10;
    static constexpr int kReverb = 14001;                // suma dlugosci grzebieni i wszechprzepustow
    float chorus[2][kChorus];
    float smear[2][4][kSmear];
    float reverb[2][kReverb];
};
struct FxSlow {
    static constexpr int kDelay = 1 << 17;               // 2.7 s: 1/2 nuty od 45 BPM w gore
    static constexpr int kPre = 1 << 14;
    float delay[2][kDelay];
    float pre[2][kPre];
};
struct FxMemory { FxFast fast; FxSlow slow; };           // wygodne na PC

class Effects {
public:
    void init(FxFast* fast, FxSlow* slow, float sampleRate);
    void set(const FxParams& p);                          // w trakcie grania: plynnie, bez trzaskow
    void setTempo(float bpm) { bpm_ = bpm; }
    void reset();
    void modulate(float distAmount, float phaserFreq) { modDist_ = distAmount; modPhaser_ = phaserFreq; }   // -1..1
    void process(float* l, float* r, int n);             // n <= 32

private:
    void snap();
    void glide(int n);
    void clear(int effect);
    void distort(float* l, float* r, int n);
    void phaser(float* l, float* r, int n);
    void chorus(float* l, float* r, int n);
    void equalizer(float* l, float* r, int n);
    void delay(float* l, float* r, int n);
    void reverb(float* l, float* r, int n);
    void compressor(float* l, float* r, int n);

    FxFast* m_ = nullptr;
    FxSlow* big_ = nullptr;
    FxParams p_, want_;                                   // teraz i cel
    float mix_[7] = {}, mixTo_[7] = {};                   // wlaczanie efektow: 0..1 w 5 ms
    bool moving_ = false, fresh_ = true;
    float chBase_ = -1.f, chDepth_ = 0.f, pre_ = -1.f, dlIn_ = 1.f, rvIn_ = 1.f;   // wejscie echa i poglosu narasta po wlaczeniu
    float sr_ = 48000.f, bpm_ = 120.f, modDist_ = 0.f, modPhaser_ = 0.f;
    float hold_[2] = {}, holdPh_ = 1.f;
    float ap_[2][6] = {}, phFb_[2] = {}, phLfo_ = 0.f;
    float chLfo_ = 0.f; uint32_t chW_ = 0;
    float eqZ_[2][4] = {};
    float dlLen_[2] = {}, dlOld_[2] = {}; int dlFade_ = 0; float dlLp_[2] = {}, dlHp_[2] = {}; uint32_t dlW_ = 0, dlAge_ = 0, preAge_ = 0;   // wiek = probki od resetu: starsze czytamy jako cisze
    int combPos_[2][8] = {}, apPos_[2][4] = {}; float combLp_[2][8] = {}; uint32_t preW_ = 0;
    float env_ = 0.f, cpGain_ = 1.f, distZ_[2] = {};
};

} // namespace mon
