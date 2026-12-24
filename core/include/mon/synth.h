// Monsterator - silnik: do 16 glosow, modulacje, arpeggiator, efekty
#pragma once
#include "mon/patch.h"

namespace mon {

class Lfo {
public:
    void start(uint32_t seed) { ph_ = 0.f; rng_ = seed | 1u; a_ = b_ = 0.f; x_ = 0.1f; y_ = 0.f; z_ = 20.f; }
    float advance(LfoWave w, float hz, float dt);        // -1..1
private:
    float rnd();
    float ph_ = 0.f, a_ = 0.f, b_ = 0.f, x_ = 0.1f, y_ = 0.f, z_ = 20.f;
    uint32_t rng_ = 1;
};

class Voice {
public:
    void init(const WaveTables* wt, float sr, uint32_t seed);
    void start(const Patch& p, int note, int vel, float fromPitch, bool glide, bool legato);
    void release();
    void kill() { cut(); on_ = fading_ = false; fade_ = 1.f; note_ = -1; amp_[0].reset(); amp_[1].reset(); }
    // Ostatnia wartosc ucietego glosu; silnik wygasza ja w ok. 3 ms zamiast skoku do zera.
    // Zmiana brzmienia w trakcie nuty; jump: stara wartosc cichnie w tle, nowa wchodzi w ok. 3 ms.
    void refresh(const Patch& p, bool jump);
    void takeCut(float& l, float& r) { l += cut_[0]; r += cut_[1]; cut_[0] = cut_[1] = 0.f; }
    void render(const Patch& p, float* l, float* r, int n, const struct Controllers& c, float bpm, const float* freeLfo);
    int note() const { return note_; }
    bool gate() const { return gate_; }
    bool active() const { return on_; }
    void fadeOut() { gate_ = false; fading_ = true; }    // szybkie wyciszenie w ok. 8 ms, potem glos jest wolny
    bool fading() const { return fading_; }
    float pitch() const { return pitch_; }
    float distMod() const { return distMod_; }
    float phaserMod() const { return phaserMod_; }
    uint32_t age = 0;

private:
    void cut() { for (int c = 0; c < 2; ++c) { cut_[c] += last_[c]; last_[c] = 0.f; } }
    float last_[2] = {}, cut_[2] = {};
    UnisonOsc osc_[4];
    StereoFilter flt_[2];
    Envelope amp_[2], mod_[2];
    Lfo lfo_[2];
    float lfoOut_[2] = {}, lfoRateMod_[2] = {}, lfoGainMod_[2] = {};
    float ampPrev_[2] = {}, distMod_ = 0.f, phaserMod_ = 0.f;
    float sr_ = 48000.f, pitch_ = 60.f, target_ = 60.f, slope_ = 0.f, vel_ = 0.f;
    int note_ = -1;
    uint32_t seed_ = 1;
    bool gate_ = false, on_ = false, fading_ = false;
    float fade_ = 1.f, rise_ = 1.f;
};

struct Controllers { float bend = 0.f, modWheel = 0.f, aftertouch = 0.f; };   // -1..1, 0..1, 0..1

class Synth final : NoteSink {
public:
    static constexpr int kVoices = 16;
    static constexpr int kBlock = 32;

    void init(const WaveTables* wt, FxFast* fast, FxSlow* slow, float sampleRate);
    void init(const WaveTables* wt, FxMemory* m, float sampleRate) { init(wt, m ? &m->fast : nullptr, m ? &m->slow : nullptr, sampleRate); }
    void setPatch(const Patch& p);
    void setTempo(float bpm) { bpm_ = bpm; arp_.setTempo(bpm); fx_.setTempo(bpm); }
    void noteOn(int note, int vel);
    void noteOff(int note);
    void render(float* l, float* r, int frames);         // nadpisuje bufory
    void allNotesOff();
    int  activeVoices() const;
    void setVoiceLimit(int n);                           // przy przeciazeniu procesora: nadmiarowe glosy znikaja
    int  voiceLimit() const { return limit_; }
    Patch& live() { return p_; }                         // zmiany podczas grania (ten sam watek co render)
    void applyArp()  { arp_.params() = p_.arp; }
    void applyLive() { fx_.set(p_.fx); arp_.params() = p_.arp; }
    void applyVoices(bool jump) { for (auto& v : v_) if (v.active()) v.refresh(p_, jump); }
    int arpStep() const { return p_.arpOn ? arp_.currentStep() : -1; }
    Controllers controllers;
    MidiClock clock;
    void clockPulse() { if (clock.pulse()) arp_.restart(); }

private:
    void noteOn(uint32_t f, uint8_t n, uint8_t v) override;   // zdarzenia z arpeggiatora
    void noteOff(uint32_t f, uint8_t n) override;
    void playOn(int note, int vel);
    void playOff(int note);
    void renderVoices(float* l, float* r, int n);

    struct Ev { uint16_t frame; uint8_t note, vel; bool on; };
    Ev ev_[64]; int evCount_ = 0;
    Patch p_;
    Arpeggiator arp_;
    Effects fx_;
    bool useFx_ = false;
    Voice* pickVictim();
    Voice v_[kVoices];
    Lfo freeLfo_[2];
    int stack_[16] = {}; int stackVel_[16] = {}; int stackN_ = 0;
    float sr_ = 48000.f, bpm_ = 120.f, lastPitch_ = -1.f;
    float tail_[2] = {};
    uint32_t clock_ = 0;
    int limit_ = kVoices;
};

} // namespace mon
