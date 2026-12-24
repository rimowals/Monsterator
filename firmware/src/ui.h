// ui.h - ekran 800x480: PLAY, BANK, INFO. Rysuje tylko to, co sie zmienilo.
#pragma once
#include <cstdint>
#include "engine.h"
#include "mon/patch.h"

struct Model {                       // stan petli glownej, pokazywany na ekranie
    mon::Patch patch;
    int  program = 0, count = 0;     // count = 0: brak banku w pamieci
    float bpm = 120.f; bool extClock = false, running = false;
    bool audioOk = false, vbus = false; int usbDevices = 0, usbMidi = 0;
    uint32_t midiOff = 0, dinErrors = 0, usbXact = 0, usbToggle = 0, loopMs = 0;
    uint32_t midiSeen = 0;           // rosnie z kazda nuta
    engine::Stats stats{}; float usbLoad = 0.f;
    bool edited = false;             // brzmienie zmienione od wczytania
    int octave = 48;                 // najnizsza nuta klawiatury ekranowej
    int page = 0, bankPage = 0;
    int mainDb = -20; enum Save : uint8_t { Saved, Pending, Failed } save = Saved;
};
extern Model model;
enum Page { kPagePlay, kPageBank, kPageInfo, kPageMidi = 4, kPageArp };

namespace ui {
void draw();                         // wolac w petli
void touch();
}
constexpr uint32_t kMidiLog = 32;
struct MidiLog { uint32_t ms; uint8_t from, port, st, a, b; bool used; };
extern MidiLog midiLog[kMidiLog]; extern volatile uint32_t midiLogCount;
struct UsbDevice { bool on, hub; uint16_t vid, pid, size; uint8_t type, ports, speed; };
extern UsbDevice usbDevice[2];
uint32_t nowMs();
// Dzialania dostarczane przez app.cpp
void selectProgram(int n);
const char* programName(int n);
void editParam(int i, float v);
void editSwitch(int i, bool on);
constexpr int kMainMin = -50;        // ponizej: cisza
void editMain(int db);
void editArp(int knob, float v);
void editStep(int step, int field, int v);
void restoreArp();                   // arpeggiator z banku, reszta zmian zostaje
