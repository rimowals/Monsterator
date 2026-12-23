// ui.h - ekran 800x480: PLAY, BANK, INFO. Rysuje tylko to, co sie zmienilo.
#pragma once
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
    int octave = 48;                 // najnizsza nuta klawiatury ekranowej
    int page = 0, bankPage = 0;
};
extern Model model;

namespace ui {
void draw();                         // wolac w petli
void touch();
}
// Dzialania dostarczane przez app.cpp
void selectProgram(int n);
const char* programName(int n);
void editParam(int i, float v);
void editSwitch(int i, bool on);
