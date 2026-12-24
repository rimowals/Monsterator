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

volatile int wanted = -1;                    // program do wczytania (takze z przerwania MIDI)
volatile uint8_t bankMsb, bankLsb;
volatile uint32_t notes, offs;
struct Edit { volatile bool dirty; volatile float v; };
Edit arpEdits[engine::ArpKnobs];             // nanoKONTROL na ekranie ARP
Edit edits[engine::ParamCount];              // zmiany z MIDI do pokazania na ekranie
volatile uint32_t clkCount, clkFirst, clkLastMs; volatile float clkBpm;
volatile uint8_t clkFrom; volatile bool clkRun, clkAlive;

void initPatch(mon::Patch& p) {              // gdy nie ma banku: supersaw przez filtr
    p = mon::Patch{};
    strcpy(p.name, "INIT Supersaw");
    p.osc[0].voices = 8; p.osc[0].detune = 0.45f; p.osc[1].voices = 8; p.osc[1].detune = 0.4f; p.osc[1].level = 0.5f; p.tune[1].octave = 1;
    p.osc[2].voices = p.osc[3].voices = 0;
    p.cutoff[0] = 0.6f; p.reso[0] = 0.2f; p.keyTrack = 0.3f; p.amp[0].r = 0.35f;
    p.filter[1].type = mon::FilterType::Bypass;
    p.polyphony = 8;
    p.fx.delay = p.fx.reverb = true; p.fx.dlBeatsL = 0.5f; p.fx.dlBeatsR = 0.75f;
}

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

const char* programName(int n) { static char s[37]; memcpy(s, kRecords[n].name, 36); s[36] = 0; return s; }
void selectProgram(int n) { if (model.count) wanted = (n + model.count) % model.count; }
void editParam(int i, float v) { model.edited = true; engine::setParam(model.patch, i, v); engine::push(Ev::Param, uint8_t(i), v); }
void editSwitch(int i, bool on) { model.edited = true; engine::setSw(model.patch, i, on); engine::push(Ev::Switch, uint8_t(i), on ? 1.f : 0.f); }

MidiLog midiLog[kMidiLog]; volatile uint32_t midiLogCount;
extern "C" void app_midi_log(uint8_t from, uint8_t port, uint8_t st, uint8_t a, uint8_t b, bool used) {
    if (st == 0xF8u || st == 0xFEu) return;
    const uint32_t m = __get_PRIMASK(); __disable_irq();
    const uint32_t i = midiLogCount; midiLogCount = i + 1;
    midiLog[i % kMidiLog] = {HAL_GetTick(), from, port, st, a, b, used};
    __set_PRIMASK(m);
}
UsbDevice usbDevice[2];
extern "C" void app_usb_device(uint8_t idx, bool on, uint16_t vid, uint16_t pid, uint8_t type, uint16_t size, uint8_t ports, uint8_t speed, bool hub) {
    if (idx < 2) usbDevice[idx] = {on, hub, vid, pid, size, type, ports, speed};
}
uint32_t nowMs() { return HAL_GetTick(); }

void editArp(int k, float v) { model.edited = true; engine::setArp(model.patch, k, v); engine::push(Ev::Arp, uint8_t(k), v); }
void editStep(int step, int field, int v) {
    const int sf = step | field << 4;
    model.edited = true; engine::setStep(model.patch, sf, float(v)); engine::push(Ev::ArpStep, uint8_t(sf), float(v));
}
void restoreArp() {
    static mon::Patch p;
    if (model.count) mon::decodePatch(kRecords[model.program].raw, kRecords[model.program].name, p); else initPatch(p);
    for (int k = 0; k < engine::ArpKnobs; ++k) editArp(k, engine::arp(p, k));
    editArp(engine::ArpModeSel, engine::arp(p, engine::ArpModeSel));
    for (int i = 0; i < 16; ++i) {
        editStep(i, engine::StepVelocity, p.arp.pattern[i].velocity);
        editStep(i, engine::StepTranspose, p.arp.pattern[i].transpose);
        editStep(i, engine::StepHold, p.arp.pattern[i].hold);
    }
}

extern "C" void app_usb_status(bool vbus, uint8_t devices, uint8_t midi) { model.vbus = vbus; model.usbDevices = devices; model.usbMidi = midi; }

extern "C" void app_midi(uint8_t from, uint8_t st, uint8_t a, uint8_t b) {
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
        if (b && a == prev) selectProgram(model.program - 1);
        if (b && a == prev + 1) selectProgram(model.program + 1);
        return;
    }
    switch (st & 0xF0u) {
    case 0x90: if (b) { notes = notes + 1; engine::push(Ev::NoteOn, a, float(b)); break; } [[fallthrough]];
    case 0x80: offs = offs + 1; engine::push(Ev::NoteOff, a); break;
    case 0xE0: engine::push(Ev::Bend, 0, float((int(b) << 7 | a) - 8192) / 8192.f); break;
    case 0xD0: engine::push(Ev::Touch, 0, float(a) / 127.f); break;
    case 0xC0: selectProgram(((bankLsb ? bankLsb : bankMsb) & 3) * 128 + a); break;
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
    if (model.count) mon::decodePatch(kRecords[0].raw, kRecords[0].name, model.patch); else initPatch(model.patch);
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

    static bool button;
    const bool b = board_button();
    if (b && !button) selectProgram(model.program + 1);
    button = b;

    const int w = wanted;
    if (w >= 0 && w < model.count) {
        static mon::Patch p;
        mon::decodePatch(kRecords[w].raw, kRecords[w].name, p);
        if (engine::load(p)) { model.patch = p; model.program = w; model.edited = false; if (wanted == w) wanted = -1; }
    }
    for (int i = 0; i < engine::ParamCount; ++i) if (edits[i].dirty) { edits[i].dirty = false; engine::setParam(model.patch, i, edits[i].v); model.edited = true; }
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
