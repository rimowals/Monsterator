// engine.h - silnik na plytce: kolejka zdarzen, render w PendSV, pomiar obciazenia, pomiar cykli.
#pragma once
#include <cstdint>
#include "mon/patch.h"

namespace engine {

enum class Ev : uint8_t { NoteOn, NoteOff, Bend, Mod, Touch, Sustain, Tempo, Param, Switch, Load, Panic, Clock, Arp, ArpStep, Raw };         // Raw: a = numer wartosci z banku
enum ClockMsg : uint8_t { Pulse, Start, Continue, Stop, Lost, Locate };   // Locate: v = szesnastki
enum Param : uint8_t { Cutoff, Reso, Attack, Decay, Release, LfoGain, DelayWet, ReverbWet, ParamCount, Volume = 32 };
enum Switch : uint8_t { SwArp, SwDist, SwPhaser, SwChorus, SwEq, SwDelay, SwReverb, SwComp, SwitchCount };

void init();                                   // tablice fal, pamiec, pomiar
void push(Ev e, uint8_t a = 0, float v = 0);   // z petli glownej i z przerwan
bool load(const mon::Patch& p);                // false: poprzednie brzmienie jeszcze nie przejete

struct Stats { float load, peak, limiter; int voices, limit; uint32_t underruns; };
int arpStep();                                 // grany krok albo -1
Stats stats();                                 // peak = najwyzsze od poprzedniego odczytu

struct Bench { float osc1, osc2, osc8, filter, heavyNote, fxAll, tableMs; };   // cykle na probke stereo
const Bench& bench();

float param(const mon::Patch& p, int i);       // 0..1
void  setParam(mon::Patch& p, int i, float v);
bool  sw(const mon::Patch& p, int i);
void  setSw(mon::Patch& p, int i, bool on);

// Brzmienie do zapisu: 244 wartosci jak w banku i nasze dodatki (kroki, transpozycja i hold arpeggiatora).
constexpr int kRaw = 256;
void  rawFromBank(const float* bank, float* raw);
void  rawInit(float* raw);                                                    // INIT Supersaw
void  decode(const float* raw, const char* name, mon::Patch& p);
void  rawParam(float* raw, int i, float v);
void  rawSwitch(float* raw, int i, bool on);

// Arpeggiator. Osiem pokretel (0..1) jak na ekranie ARP, tryb i hold osobno.
enum ArpKnob : uint8_t { ArpTime, ArpGate, ArpOctave, ArpWrap, ArpSwing, ArpVelo, ArpSteps, ArpTransp, ArpKnobs, ArpModeSel = 16, ArpLatch };
enum StepField : uint8_t { StepVelocity, StepTranspose, StepHold };           // Ev::ArpStep: a = krok | pole << 4
float arp(const mon::Patch& p, int k);
void  setArp(mon::Patch& p, int k, float v);
void  setStep(mon::Patch& p, int stepAndField, float v);
void  rawArp(float* raw, int k, float v);
void  rawStep(float* raw, int stepAndField, float v);

} // namespace engine
