// app.cpp - start, bank brzmien, MIDI, petla glowna.
#include "app.h"
#include "audio.h"
#include "board.h"
#include "engine.h"
#include "settings.h"
#include "main.h"
#include "ui.h"
extern "C" {
#include "usb_host.h"
}
#include <cstring>

using engine::Ev;

namespace {
// bank.bin (tools/make_bank.py), wgrywany osobno pod ten adres: 'MONB', liczba, parametry, 0, potem rekordy.
struct Record { char name[36]; float raw[mon::kRawParams]; };
struct BankHeader { char magic[4]; uint32_t count, params, reserved; };
const auto* const kHeader = reinterpret_cast<const BankHeader*>(0x71000000u);
const auto* const kRecords = reinterpret_cast<const Record*>(0x71000010u);

constexpr int kWantInit = -2;
volatile int wanted = -1;                    // program do wczytania (takze z przerwania MIDI)
volatile uint8_t bankMsb, bankLsb;
volatile uint32_t notes, offs;
struct Edit { volatile bool dirty; volatile float v; };
Edit arpEdits[engine::ArpKnobs];             // nanoKONTROL na ekranie ARP
Edit edits[engine::ParamCount];              // zmiany z MIDI do pokazania na ekranie
volatile uint32_t favs[kPrograms / 32];       // ulubione, bit na program
uint32_t favChanged; bool favDirty;
volatile int wantedSteps;                    // zmiana brzmienia ze strzalek, galek i enkoderow
volatile uint8_t rawMidi[256]; volatile bool rawDirty[256], rawAny;   // galki MIDI przypisane do pol EDIT
volatile uint8_t uiButtons[midimap::Total]; volatile bool uiAny;  // nacisniecia z MIDI learn, wykonuje petla glowna
Edit mainEdit;
volatile uint32_t clkCount, clkFirst, clkLastMs; volatile float clkBpm;
volatile uint8_t clkFrom; volatile bool clkRun, clkAlive;

void clockTick() {                           // MIDI Clock: srednia z 24 impulsow (cwiercnuta)
    const uint32_t now = DWT->CYCCNT, ms = HAL_GetTick();
    if (ms - clkLastMs > 500u) clkCount = 0;
    clkLastMs = ms;
    if (clkCount == 0) { clkFirst = now; clkCount = 1; return; }
    if (++clkCount == 25) {
        const float bpm = 60.f * float(SystemCoreClock) / float(now - clkFirst);
        clkFirst = now; clkCount = 1;
        if (bpm > 25.f && bpm < 310.f) {     // srednia tlumi drzenie zegara, wieksza zmiana wchodzi od razu
            static float avg;
            const float d = bpm - avg;
            avg = d > 2.f || d < -2.f ? bpm : avg + 0.25f * d;
            const float e = avg - clkBpm;
            if (e > 0.15f || e < -0.15f) { clkBpm = avg; engine::push(Ev::Tempo, 0, avg); }
        }
    }
}

void setFromMidi(int i, uint8_t v) {
    const float x = float(v) / 127.f;
    engine::push(Ev::Param, uint8_t(i), x);
    edits[i].v = x; edits[i].dirty = true;
}
} // namespace

static bool isUser(int n) { return n >= kUserBase; }
bool programUsed(int n) { return n >= 0 && (isUser(n) ? user::used(n - kUserBase) : n < model.count); }
const char* programName(int n) {
    static char s[37];
    if (!programUsed(n)) return "";
    memcpy(s, isUser(n) ? user::name(n - kUserBase) : kRecords[n].name, 36); s[36] = 0;
    return s;
}
void programCode(int n, char* out) {
    out[0] = isUser(n) ? 'U' : char('A' + n / 128); out[1] = ' ';
    const int k = n % 128 + 1; out[2] = char('0' + k / 100); out[3] = char('0' + k / 10 % 10); out[4] = char('0' + k % 10); out[5] = 0;
}
static void programRaw(int n, float* raw) {
    if (!programUsed(n)) engine::rawInit(raw);
    else if (isUser(n)) memcpy(raw, user::raw(n - kUserBase), sizeof(float) * engine::kRaw);
    else engine::rawFromBank(kRecords[n].raw, raw);
}
void selectProgram(int n) { if (programUsed(n)) wanted = n; }
bool isFavorite(int n) { return n >= 0 && n < kPrograms && (favs[n / 32] >> (n % 32) & 1u); }
void toggleFavorite(int n) { if (n < 0 || n >= kPrograms) return; favs[n / 32] = favs[n / 32] ^ 1u << (n % 32); favDirty = true; favChanged = HAL_GetTick(); }
int favorites() { int c = 0; for (int i = 0; i < kPrograms; ++i) if (!favs[i / 32]) i |= 31; else c += isFavorite(i) && programUsed(i); return c; }
void setFavOnly(bool on) { model.favOnly = on; favDirty = true; favChanged = HAL_GetTick(); }
void setListen(int ch) {
    if (ch < 0 || ch > 16 || ch == model.listen) return;
    model.listen = uint8_t(ch); favDirty = true; favChanged = HAL_GetTick();
    engine::push(Ev::Panic);                                              // note off ze starego kanalu juz nie dojdzie
    engine::push(Ev::Bend, 0, 0.f); engine::push(Ev::Mod, 0, 0.f); engine::push(Ev::Touch, 0, 0.f);
}
void stepProgram(int d) {
    const int from = wanted >= 0 ? wanted : model.program;
    // Na ekranie BANK strzalki ida po liscie, wszedzie indziej moga skakac po ulubionych. Bez ulubionych: po wszystkich.
    for (int only = model.favOnly && model.page != kPageBank ? 1 : 0; only >= 0; --only) {
        int n = from; bool any = false;
        for (int i = 0; i < kPrograms; ++i) {
            n = (n + d + kPrograms) % kPrograms;
            if (!programUsed(n) || (only && !isFavorite(n))) continue;
            if (n == from) { any = true; continue; }                      // jedyne ulubione juz gra
            wanted = n; return;
        }
        if (any) return;
    }
}
void editParam(int i, float v) { model.edited = true; engine::rawParam(model.raw, i, v); engine::setParam(model.patch, i, v); engine::push(Ev::Param, uint8_t(i), v); }
void editRaw(int i, float v) { model.edited = true; model.raw[i] = v; (void)mon::setRaw(model.patch, i, v); engine::push(Ev::Raw, uint8_t(i), v);
    if (i == 148) editArp(engine::ArpTime, model.raw[11]);                // to samo pokretlo znaczy teraz nuty albo sekundy
}
void initPatch() { wanted = kWantInit; }
void editSwitch(int i, bool on) { model.edited = true; engine::rawSwitch(model.raw, i, on); engine::setSw(model.patch, i, on); engine::push(Ev::Switch, uint8_t(i), on ? 1.f : 0.f); }

void openSave(int slot) {
    const char* n = model.patch.name; size_t k = 0;
    while (*n == ' ') ++n;
    for (; k < sizeof model.saveName - 1 && n[k]; ++k) model.saveName[k] = n[k] >= 32 && n[k] < 127 ? n[k] : '_';
    while (k && model.saveName[k - 1] == ' ') --k;
    model.saveName[k] = 0;
    const int f = user::firstFree();
    model.saveSlot = slot >= 0 ? slot : isUser(model.program) ? model.program - kUserBase : f < 0 ? 0 : f;
    model.confirm = false; model.saveNote = ""; model.page = kPageSave;
}
void savePatch() {
    if (!model.saveName[0]) strcpy(model.saveName, "Bez nazwy");
    if (!user::save(model.saveSlot, model.saveName, model.raw)) { model.saveNote = "BŁĄD: nie zapisano. Sprawdź kartę SD."; model.confirm = false; return; }
    model.program = kUserBase + model.saveSlot;
    memset(model.patch.name, 0, sizeof model.patch.name); strcpy(model.patch.name, model.saveName);
    model.edited = false; model.confirm = false; model.page = kPagePlay;
}
// Mapa MIDI i ulubione: jeden zapis w pamieci plytki, tylko gdy cos sie zmienilo.
static bool saveMap() {
    static_assert(SETTINGS_MAP >= midimap::Total + kPrograms / 32 + 1, "za maly zapis");
    static uint32_t m[SETTINGS_MAP], old[SETTINGS_MAP];
    memset(m, 0, sizeof m); memset(old, 0, sizeof old);
    for (int i = 0; i < midimap::Total; ++i) m[i] = midimap::map[i];
    for (int i = 0; i < kPrograms / 32; ++i) m[midimap::Total + i] = favs[i];
    m[midimap::Total + kPrograms / 32] = uint32_t(model.favOnly) | uint32_t(model.listen) << 8;
    const bool had = settings_load_map(old);
    return (had && memcmp(m, old, sizeof m) == 0) || settings_save_map(m);
}
void setLearn(bool on) {
    if (model.learn && !on && saveMap()) favDirty = false;
    model.learnSel = -1; model.learnDone = false; model.learn = on;
}

MidiLog midiLog[kMidiLog]; volatile uint32_t midiLogCount;
static void logMidi(uint8_t from, uint8_t port, uint8_t st, uint8_t a, uint8_t b, bool used) {
    if (st == 0xF8u || st == 0xFEu) return;
    const uint32_t m = __get_PRIMASK(); __disable_irq();
    const uint32_t i = midiLogCount; midiLogCount = i + 1;
    midiLog[i % kMidiLog] = {HAL_GetTick(), from, port, st, a, b, used};
    __set_PRIMASK(m);
}
static void playMidi(uint8_t from, uint8_t st, uint8_t a, uint8_t b);

// MIDI learn: true, gdy zdarzenie nalezy do przypisanej kontrolki albo wlasnie ja przypisalo.
static bool mapMidi(uint8_t from, uint8_t port, uint8_t st, uint8_t a, uint8_t b) {
    using namespace midimap;
    const uint8_t type = st & 0xF0u;
    if (type != 0xB0u && type != 0x90u && type != 0x80u && type != 0xC0u && st != 0xF0u) return false;
    const uint32_t c = pack(from, port, st, a);
    static uint8_t last[Total];
    bool on = type == 0xC0u || type == 0xF0u || (type == 0x90u && b != 0u);
    const int sel = model.learnSel;
    if (model.learn && sel >= 0 && !model.learnDone && ((type == 0xB0u && a < 120u) || (on && (isButton(sel) || isPick(sel))))) {
        assign(sel, c); last[sel] = b; model.learnDone = true;
        if (type == 0xB0u && (sel == Prev || sel == Next)) (void)steps(sel, b);
        if (type == 0xB0u && isPick(sel)) (void)pickIsKnob(sel, b);
        return true;
    }
    const int t = find(c);
    if (t < 0) return false;
    const bool arrow = t == Prev || t == Next;
    const bool knob = type == 0xB0u && isPick(t) && pickIsKnob(t, b);      // lista: galka wybiera, pad i guzik daja nastepna
    if (type == 0xB0u && (isButton(t) || isPick(t)) && !knob) {                                   // przejscie przez 64, zeby galka nie przelaczala bez konca
        on = b >= 64u && (last[t] < 64u || (b == 127u && last[t] == 127u));
        last[t] = b;
    }
    const int n = !arrow ? 0 : type == 0xB0u ? steps(t, b) : on ? (t == Next ? 1 : -1) : 0;
    if (model.learn && t == sel) return true;                             // reszta ruchu galki podczas nauki nic nie zmienia
    if (arrow) { if (n) { const uint32_t m = __get_PRIMASK(); __disable_irq(); wantedSteps = wantedSteps + n; __set_PRIMASK(m); } }
    else if (isButton(t) || (isPick(t) && !knob)) { if (on) { uiButtons[t] = uint8_t(uiButtons[t] + 1u); uiAny = true; } }
    else if (type == 0xB0u) {
        if (t < Switches) setFromMidi(t, b);
        else if (t >= Raw) {
            const int i = t - Raw;
            engine::push(Ev::Raw, uint8_t(i), rawFromMidi(i, b));
            rawMidi[i] = b; rawDirty[i] = true; rawAny = true;
        }
        else if (t == MainOut) { mainEdit.v = float(b); mainEdit.dirty = true; }
        else { arpEdits[t - ArpKnobs].v = float(b) / 127.f; arpEdits[t - ArpKnobs].dirty = true; }
    }
    return true;
}
extern "C" void app_midi_event(uint8_t from, uint8_t port, uint8_t st, uint8_t a, uint8_t b, bool use) {
    const bool mapped = st <= 0xF0u && mapMidi(from, port, st, a & 0x7Fu, b & 0x7Fu);
    // Listen channel dotyczy grania. Kontrolki z LEARN maja wlasny kanal, nanoKONTROL to pulpit, zegar nie ma kanalu.
    if (use && st < 0xF0u && model.listen && (st & 15u) + 1u != model.listen && from != MIDI_FROM_NANO1 && from != MIDI_FROM_NANO2) use = false;
    logMidi(from, port, st, a, b, use || mapped);
    if (use && !mapped && st != 0xF0u) playMidi(from, st, a, b);
}
UsbDevice usbDevice[2];
extern "C" void app_usb_device(uint8_t idx, bool on, uint16_t vid, uint16_t pid, uint8_t type, uint16_t size, uint8_t ports, uint8_t speed, bool hub) {
    if (idx < 2) usbDevice[idx] = {on, hub, vid, pid, size, type, ports, speed};
}
uint32_t nowMs() { return HAL_GetTick(); }

void editArp(int k, float v) { model.edited = true; engine::rawArp(model.raw, k, v); engine::setArp(model.patch, k, v); engine::push(Ev::Arp, uint8_t(k), v); }
void editStep(int step, int field, int v) {
    const int sf = step | field << 4;
    model.edited = true; engine::rawStep(model.raw, sf, float(v)); engine::setStep(model.patch, sf, float(v)); engine::push(Ev::ArpStep, uint8_t(sf), float(v));
}
void restoreArp() {
    static mon::Patch p; static float raw[engine::kRaw];
    programRaw(model.program, raw); engine::decode(raw, "", p);
    for (int k = 0; k < engine::ArpKnobs; ++k) editArp(k, engine::arp(p, k));
    editArp(engine::ArpModeSel, engine::arp(p, engine::ArpModeSel)); editArp(engine::ArpLatch, engine::arp(p, engine::ArpLatch));
    for (int i = 0; i < 16; ++i) {
        editStep(i, engine::StepVelocity, p.arp.pattern[i].velocity);
        editStep(i, engine::StepTranspose, p.arp.pattern[i].transpose);
        editStep(i, engine::StepHold, p.arp.pattern[i].hold);
    }
}

extern "C" void app_usb_status(bool vbus, uint8_t devices, uint8_t midi) { model.vbus = vbus; model.usbDevices = devices; model.usbMidi = midi; }

static void playMidi(uint8_t from, uint8_t st, uint8_t a, uint8_t b) {
    if (st == 0xF2u || st >= 0xF8u) {         // zegar bierzemy z jednego zrodla, inne dopiero gdy ono zamilknie
        if (st == 0xFEu || st == 0xFFu) return;
        if (from != clkFrom && from != MIDI_FROM_DIN && HAL_GetTick() - clkLastMs < 500u) return;   // DIN ma pierwszenstwo
        clkFrom = from;
        switch (st) {
        case 0xF8: clockTick(); clkAlive = true; engine::push(Ev::Clock, engine::Pulse); break;
        case 0xFA: engine::push(Ev::Clock, engine::Start); clkRun = true; break;
        case 0xFB: engine::push(Ev::Clock, engine::Continue); clkRun = true; break;
        case 0xFC: engine::push(Ev::Clock, engine::Stop); clkRun = false; break;
        case 0xF2: engine::push(Ev::Clock, engine::Locate, float(int(b & 0x7Fu) << 7 | (a & 0x7Fu))); break;
        default: break;
        }
        return;
    }
    a &= 0x7Fu; b &= 0x7Fu;
    if (from == MIDI_FROM_NANO1 || from == MIDI_FROM_NANO2) {           // fabryczna scena Korga
        if ((st & 0xF0u) != 0xB0u) return;
        const int k = int(a) - (from == MIDI_FROM_NANO2 ? 16 : 14);
        if (k >= 0 && k < 8) {
            if (model.page == kPageArp) { arpEdits[k].v = float(b) / 127.f; arpEdits[k].dirty = true; } else setFromMidi(k, b);
            return;
        }
        const int prev = from == MIDI_FROM_NANO2 ? 43 : 47;
        if (b && a == prev) stepProgram(-1);
        if (b && a == prev + 1) stepProgram(1);
        return;
    }
    switch (st & 0xF0u) {
    case 0x90: if (b) { notes = notes + 1; engine::push(Ev::NoteOn, a, float(b)); break; } [[fallthrough]];
    case 0x80: offs = offs + 1; engine::push(Ev::NoteOff, a); break;
    case 0xE0: engine::push(Ev::Bend, 0, float((int(b) << 7 | a) - 8192) / 8192.f); break;
    case 0xD0: engine::push(Ev::Touch, 0, float(a) / 127.f); break;
    case 0xC0: { const int k = bankLsb ? bankLsb : bankMsb; selectProgram((k > 4 ? k & 3 : k) * 128 + a); } break;
    case 0xB0:
        switch (a) {
        case 0:   bankMsb = b; break;
        case 32:  bankLsb = b; break;
        case 1:   engine::push(Ev::Mod, 0, float(b) / 127.f); break;
        case 7:   engine::push(Ev::Param, engine::Volume, float(b) / 127.f); break;
        case 64:  engine::push(Ev::Sustain, b >= 64u); break;
        case 74:  setFromMidi(engine::Cutoff, b); break;
        case 71:  setFromMidi(engine::Reso, b); break;
        case 73:  setFromMidi(engine::Attack, b); break;
        case 75:  setFromMidi(engine::Decay, b); break;
        case 72:  setFromMidi(engine::Release, b); break;
        case 76:  setFromMidi(engine::LfoGain, b); break;
        case 94:  setFromMidi(engine::DelayWet, b); break;
        case 91:  setFromMidi(engine::ReverbWet, b); break;
        case 120: case 123: engine::push(Ev::Panic); break;
        default: break;
        }
        break;
    default: break;
    }
}

static uint32_t mainChanged;
void editMain(int db) {
    db = db > 0 ? 0 : db < kMainMin - 1 ? kMainMin - 1 : db;
    if (db == model.mainDb) return;
    model.mainDb = db;
    audio_set_main(db < kMainMin ? -99 : db);
    model.save = Model::Pending; mainChanged = HAL_GetTick();
}

extern "C" void app_init(void) {
    board_init();                            // LED-y, MIDI, ekran (i PLL3 dla audio)
    board_led(3, true);
    engine::init();
    model.audioOk = audio_init();
    settings_t set = {};
    if (settings_load(&set) && set.main_db <= 0 && set.main_db >= kMainMin - 1) model.mainDb = set.main_db;
    audio_set_main(model.mainDb < kMainMin ? -99 : model.mainDb);
    if (memcmp(kHeader->magic, "MONB", 4) == 0 && kHeader->params == uint32_t(mon::kRawParams) && kHeader->count <= 512u) model.count = int(kHeader->count);
    programRaw(0, model.raw); engine::decode(model.raw, model.count ? programName(0) : "INIT Supersaw", model.patch);
    static uint32_t map[SETTINGS_MAP];
    if (settings_load_map(map)) {
        for (int i = 0; i < midimap::Total; ++i) midimap::map[i] = map[i];
        for (int i = 0; i < kPrograms / 32; ++i) favs[i] = map[midimap::Total + i];
        const uint32_t flags = map[midimap::Total + kPrograms / 32];
        model.favOnly = flags & 1u;
        model.listen = (flags >> 8 & 31u) <= 16u ? uint8_t(flags >> 8 & 31u) : uint8_t(0);
    }
    user::init(static_cast<uint8_t*>(board_psram()) + (4u << 20));
    engine::load(model.patch);
    audio_start();
    usb_host_init();
    board_midi_start();
    board_led(3, false);
}

extern "C" void app_poll(void) {
    static uint32_t loopLast, loopMax;          // najdluzszy obieg petli: tyle potrafi trwac rysowanie
    { const uint32_t t = HAL_GetTick(); if (t - loopLast > loopMax) loopMax = t - loopLast; loopLast = t; }
    usb_host_task();
    ui::touch();

    if (model.save == Model::Pending && HAL_GetTick() - mainChanged > 1500u) {     // zapis, gdy palec juz puscil
        const settings_t set = {int16_t(model.mainDb)};
        model.save = settings_save(&set) ? Model::Saved : Model::Failed;
    }

    if (favDirty && !model.learn && HAL_GetTick() - favChanged > 1500u) { if (saveMap()) favDirty = false; else favChanged = HAL_GetTick(); }

    model.card = user::poll();
    if (uiAny) { uiAny = false; for (int t = 0; t < midimap::Total; ++t) {                                     // przyciski z MIDI learn
        const uint32_t m = __get_PRIMASK(); __disable_irq();
        const int n = uiButtons[t]; uiButtons[t] = 0;
        __set_PRIMASK(m);
        if (!n) continue;
        if (midimap::isPick(t)) {                                                  // pad na liscie: nastepna wartosc
            const int i = t - midimap::Raw, top = midimap::rawPick(i);
            editRaw(i, float((int(model.raw[i] * float(top) + 0.5f) + n) % (top + 1)) / float(top));
        } else if (t >= midimap::Raw) { if (n & 1) editRaw(t - midimap::Raw, model.raw[t - midimap::Raw] >= 0.5f ? 0.f : 1.f); }
        else if (n & 1) { if (t == midimap::FavOnly) setFavOnly(!model.favOnly); else if (t == midimap::Latch) editArp(engine::ArpLatch, model.patch.arp.hold ? 0.f : 1.f); else editSwitch(t - midimap::Switches, !engine::sw(model.patch, t - midimap::Switches)); }
    } }
    {
        const uint32_t m = __get_PRIMASK(); __disable_irq();
        int n = wantedSteps; wantedSteps = 0;
        __set_PRIMASK(m);
        for (; n > 0; --n) stepProgram(1);
        for (; n < 0; ++n) stepProgram(-1);
    }
    if (mainEdit.dirty) { mainEdit.dirty = false; editMain(kMainMin - 1 + int(mainEdit.v * float(1 - kMainMin) / 127.f + 0.5f)); }

    static bool button;
    const bool b = board_button();
    if (b && !button) stepProgram(1);
    button = b;

    const int w = wanted;
    if (w >= 0 || w == kWantInit) {
        static mon::Patch p; static float raw[engine::kRaw];
        if (w >= 0) programRaw(w, raw);
        else {                                       // puste brzmienie: jedna pila, otwarty filtr, bez efektow
            engine::rawInit(raw);
            raw[81] = 0.f; raw[90] = 1.f / 8.f; raw[102] = 0.f;
            raw[42] = 0.8f; raw[45] = 0.f; raw[2] = raw[6] = 0.2f; raw[220] = raw[224] = 0.f;
        }
        engine::decode(raw, w >= 0 ? programName(w) : "INIT", p);
        if (engine::load(p)) { model.patch = p; memcpy(model.raw, raw, sizeof raw); model.program = w >= 0 ? w : -1; model.edited = w < 0; if (wanted == w) wanted = -1; }
    }
    for (int i = 0; i < engine::ParamCount; ++i) if (edits[i].dirty) { edits[i].dirty = false; const float v = edits[i].v; engine::rawParam(model.raw, i, v); engine::setParam(model.patch, i, v); model.edited = true; }
    if (rawAny) {
        rawAny = false;
        for (int i = 0; i < 256; ++i) if (rawDirty[i]) {
            rawDirty[i] = false;
            const float v = rawFromMidi(i, rawMidi[i]);
            model.raw[i] = v; (void)mon::setRaw(model.patch, i, v); model.edited = true;
        }
    }
    for (int k = 0; k < engine::ArpKnobs; ++k) if (arpEdits[k].dirty) { arpEdits[k].dirty = false; editArp(k, arpEdits[k].v); }

    static uint32_t last;
    const uint32_t now = HAL_GetTick();
    model.midiSeen = notes; model.midiOff = offs; model.dinErrors = board_midi_errors();
    model.extClock = clkBpm > 0.f && now - clkLastMs < 1000u;
    if (clkAlive && now - clkLastMs > 500u) { clkAlive = clkRun = false; engine::push(Ev::Clock, engine::Lost); }
    model.running = clkRun;
    if (clkBpm > 0.f) model.bpm = clkBpm;
    if (now - last >= 200u) {
        last = now;
        model.stats = engine::stats();
        model.usbLoad = usb_host_load();
        model.usbXact = usb_host_xact_errors(); model.usbToggle = usb_host_toggle_errors();
        model.loopMs = loopMax; loopMax = 0;
        board_led(0, model.stats.voices > 0);                    // zielona: gra
        board_led(2, model.stats.peak > 0.93f);                  // czerwona: za malo procesora
    }
    ui::draw();
}
