// ui.h - ekran 800x480: PLAY, BANK, INFO. Rysuje tylko to, co sie zmienilo.
#pragma once
#include <cstdint>
#include "engine.h"
#include "mon/patch.h"
#include "midi_map.h"
#include "user_bank.h"

struct Model {                       // stan petli glownej, pokazywany na ekranie
    mon::Patch patch;
    float raw[engine::kRaw] = {};     // to samo brzmienie w postaci do zapisu
    int  program = 0, count = 0;     // count = 0: brak banku w pamieci
    float bpm = 120.f; bool extClock = false, running = false;
    bool audioOk = false, vbus = false; int usbDevices = 0, usbMidi = 0;
    uint32_t midiOff = 0, dinErrors = 0, usbXact = 0, usbToggle = 0, loopMs = 0;
    uint32_t midiSeen = 0;           // rosnie z kazda nuta
    engine::Stats stats{}; float usbLoad = 0.f;
    // MIDI learn
    bool learn = false; volatile int learnSel = -1; volatile bool learnDone = false;
    // ekran SAVE
    user::Card card = user::Card::None;
    char saveName[24] = {}; int saveSlot = 0; bool shift = true, confirm = false; const char* saveNote = "";
    bool edited = false;             // brzmienie zmienione od wczytania
    int editTab = 0, editOsc = 0, editEnv = 0, editLfo = 0, editFx = 0; bool initAsk = false;      // ekran EDIT
    int octave = 48;                 // najnizsza nuta klawiatury ekranowej
    int page = 0, bankPage = 0; volatile uint8_t listen = 0;     // kanal MIDI: 0 = OMNI, 1..16
    volatile bool favOnly = false;      // strzalki tylko po ulubionych (poza BANK)
    int mainDb = -20; enum Save : uint8_t { Saved, Pending, Failed } save = Saved;
};
extern Model model;
enum Page { kPagePlay, kPageBank, kPageInfo, kPageMidi = 4, kPageArp, kPageSave, kPageEdit };
enum EditTab { kTabOsc, kTabFilter, kTabEnv, kTabLfo, kTabMod, kTabFx, kTabVoice, kTabs };
constexpr int kUserBase = 512, kPrograms = kUserBase + user::kSlots;   // 0..511 bank, 512.. wlasne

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
void stepProgram(int d);              // nastepne lub poprzednie zajete
bool isFavorite(int n);
void toggleFavorite(int n);
int  favorites();                     // ile da sie teraz wybrac
void setFavOnly(bool on);
void setListen(int channel);          // 0 = OMNI
bool programUsed(int n);
void programCode(int n, char* out);   // "A 001" .. "U 128"
void openSave(int slot);              // -1: zaproponuj miejsce
void savePatch();
void setLearn(bool on);
const char* programName(int n);
void editParam(int i, float v);
void editSwitch(int i, bool on);
void editRaw(int index, float v);     // jedna wartosc z banku (docs: patch.cpp)
float rawFromMidi(int index, uint8_t v);   // 0..127 na wartosc pola, wartosci skokowe trafiaja w kroki
void initPatch();                     // puste brzmienie
constexpr int kMainMin = -50;        // ponizej: cisza
void editMain(int db);
void editArp(int knob, float v);
void editStep(int step, int field, int v);
void restoreArp();                   // arpeggiator z banku, reszta zmian zostaje
