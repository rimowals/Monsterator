// Monsterator - brzmienie po rozkodowaniu (silnik zna tylko ten format)
#pragma once
#include "mon/arp.h"
#include "mon/env.h"
#include "mon/filter.h"
#include "mon/fx.h"
#include "mon/osc.h"

namespace mon {

enum class ModSrc : uint8_t { None, Velocity, ModWheel, KeyTrack, AmpEnvA, AmpEnvB, ModEnv1, ModEnv2, Lfo1, Lfo2, Aftertouch, StepVelocity, Count };
enum class ModDst : uint8_t {
    None, VolumeA, VolumeB, VolumeAB, PitchA, PitchB, PitchAB, PhaseA, PhaseB, PhaseAB, PanA, PanB, PanAB,
    CutoffA, CutoffB, CutoffAB, ResoA, ResoB, ResoAB, PhaserFreq, MixA, MixB, MixAB,
    Lfo1Rate, Lfo1Gain, Lfo2Rate, Lfo2Gain, DistAmount, Count
};
enum class LfoWave : uint8_t { Sine, Saw, Ramp, Triangle, Pulse, HPulse, QPulse, TriSaw, Lorenz, SampleHold, Random, Count };

struct ModSlot { ModSrc src = ModSrc::None; ModDst dst = ModDst::None; float amount = 0.f; };   // -10..10
struct LfoParams { LfoWave wave = LfoWave::Sine; float rate = 0.f, gain = 0.f, offset = 0.f; bool free = false; };
struct OscTune { int octave = 0, note = 0; float fine = 0.f; float semis() const { return float(12 * octave + note) + fine; } };

struct Patch {
    char name[36] = {};
    OscParams osc[4];                    // A1, A2, B1, B2
    OscTune tune[4];
    FilterParams filter[2];              // cutoffHz liczy glos, tu typ, nachylenie i drive
    float cutoff[2] = {}, reso[2] = {};  // pokretla 0..1
    uint8_t input[2] = {};               // 0 = wlasne oscylatory, 1 = obie czesci, 2 = nic
    float ctlCutoff = 0.5f, ctlReso = 0.f, keyTrack = 0.f;
    EnvParams amp[2], modEnv[2];
    LfoParams lfo[2];
    ModSlot mod[16];
    float mainVol = 0.5f, mix[2] = {0.5f, 0.5f};
    int polyphony = 16;
    bool mono = false, sync = true, portaAlways = false;
    float portaTime = 0.f;               // s
    int bendRange = 2;
    bool arpOn = false;
    ArpParams arp;
    FxParams fx;
};

constexpr int kRawParams = 244;
// Rozkodowanie 244 surowych wartosci z banku (mapa: docs/PARAMETERS.md).
void decodePatch(const float* raw, const char* name, Patch& out);
// Zmiana jednej wartosci (oscylatory, filtry, obwiednie, glos, modulacje z obwiedni). Wynik jak po pelnym rozkodowaniu.
// Zwraca, czego wymagaja brzmiace glosy.
enum class Edit : uint8_t { None, Live, Smooth, Jump, Reset, Sync };   // Sync: efekty i arpeggiator, Live: nic, Smooth: odswiez, Jump: odswiez bez trzasku, Reset: ucisz
Edit setRaw(Patch& p, int index, float v);

// Dlugosc okresu w cwiercnutach dla parametrow rytmicznych (Sync wlaczony).
float lfoBeats(float v);
float arpBeats(float v);
float arpSeconds(float v);         // Sync wylaczony
float delayBeats(float v);

} // namespace mon
