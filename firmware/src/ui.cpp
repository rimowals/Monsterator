#include "ui.h"
extern "C" {
#include "board.h"
#include "gfx.h"
}
#include <cstdio>
#include <cstring>

Model model;

namespace {
using engine::Ev;
// Kolory projektu: Part A bursztyn, Part B blekit
constexpr uint16_t BG = 0x0882, PANEL = 0x18E4, LINE = 0x3228, TEXT = 0xE75D, DIM = 0x94D3, OFF = 0x5AEB;
constexpr uint16_t AMBER = 0xF529, CYAN = 0x4E1C, GREEN = 0x6E91, YELLOW = 0xF60B, RED = 0xFBCD, DARKA = 0x39A2, DARKG = 0x19A5;

const char* const kParam[8] = {"CUTOFF", "RESO", "ATTACK", "DECAY", "RELEASE", "LFO1", "DELAY", "REVERB"};
const char* const kSwitch[8] = {"ARP", "DIST", "PHAS", "CHOR", "EQ", "DLY", "REV", "COMP"};
struct Nav { const char* name; int page; };
const Nav kNav[6] = {{"PLAY", kPagePlay}, {"ARP", kPageArp}, {"BANK", kPageBank}, {"INFO", kPageInfo}, {"MIDI", kPageMidi}, {"PANIC", -1}};
const char* const kWave[8] = {"SINE", "SAW", "TRI", "PULSE", "HPULSE", "QPULSE", "TRISAW", "NOISE"};
const char* const kMode[10] = {"Up", "Down", "Up/Down", "Up/Down2", "Down/Up", "Down/Up2", "Random", "Ordered", "Step", "Chord"};
const char* const kFilter[4] = {"BYPASS", "LP", "BP", "HP"};

struct Rect { int16_t x, y, w, h; bool in(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };
using Draw = void (*)(const Rect&, int);
struct Widget { Rect r; Draw d; int arg; };
char buf[80];
int keyDown[BOARD_TOUCH_MAX];                    // nuta pod palcem, -1 = brak

void box(const Rect& r, uint16_t fill, uint16_t line) { gfx_rect(r.x, r.y, r.w, r.h, fill); gfx_frame(r.x, r.y, r.w, r.h, 1, line); }
void label(const Rect& r, const char* t, int size, uint16_t c) { gfx_text(r.x + r.w / 2, r.y + (r.h - size) / 2, size, c, GFX_CENTER, 0, t); }

void dNav(const Rect& r, int i) {
    const bool on = model.page == kNav[i].page;
    box(r, on ? 0x2987 : BG, on ? DIM : LINE); label(r, kNav[i].name, 16, kNav[i].page < 0 ? RED : on ? C_WHITE : DIM);
}
bool learnBox(const Rect& r, int t);
void dArrow(const Rect& r, int i) { if (learnBox(r, i < 0 ? midimap::Prev : midimap::Next)) return; box(r, PANEL, LINE); label(r, i < 0 ? "<" : ">", 32, TEXT); }
const char* const kTarget[midimap::Count] = {"CUTOFF", "RESO", "ATTACK", "DECAY", "RELEASE", "LFO1", "DELAY", "REVERB", "ARP", "DIST", "PHASER", "CHORUS", "EQ", "DELAY ON", "REVERB ON", "COMP",
    "TIME", "GATE", "OCTAVE", "WRAP", "SWING", "VELO", "STEPS", "TRANSP", "MAIN OUT", "POPRZ.", "NAST.", "HOLD"};
void dName(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, model.learn ? 0x1A2B : PANEL);
    if (model.learn) {
        const int t = model.learnSel;
        gfx_text(r.x + 8, r.y + 8, 16, CYAN, GFX_LEFT, 0, "MIDI LEARN");
        if (t < 0) strcpy(buf, "Dotknij pola na ekranie");
        else if (model.learnDone) { char c[20]; midimap::describe(midimap::map[t], c, sizeof c); snprintf(buf, sizeof buf, "%s = %s", kTarget[t], c); }
        else snprintf(buf, sizeof buf, "%s: %s", kTarget[t], t == midimap::Prev || t == midimap::Next ? "guzik lub obrót w prawo" : midimap::isButton(t) ? "naciśnij pad lub guzik" : "rusz gałką");
        gfx_text(r.x + 8, r.y + 32, 16, C_WHITE, GFX_LEFT, 0, buf);
        return;
    }
    if (programUsed(model.program)) programCode(model.program, buf); else strcpy(buf, "INIT");
    gfx_text(r.x + 8, r.y + 4, 16, DIM, GFX_LEFT, 0, buf);
    if (model.edited) gfx_text(r.x + 128, r.y + 4, 16, YELLOW, GFX_LEFT, 0, "ZMIENIONE");
    if (model.patch.mono) gfx_text(r.x + 72, r.y + 4, 16, AMBER, GFX_LEFT, 0, "MONO");
    const bool big = strlen(model.patch.name) <= 23;
    gfx_text(r.x + 8, r.y + (big ? 24 : 30), big ? 24 : 16, C_WHITE, GFX_LEFT, 35, model.patch.name);
}
void dSave(const Rect& r, int) { box(r, model.edited ? 0x39A2 : PANEL, model.edited ? YELLOW : LINE); label(r, "SAVE", 16, model.edited ? YELLOW : TEXT); }
void dLearnBtn(const Rect& r, int) { box(r, model.learn ? CYAN : PANEL, model.learn ? CYAN : LINE); label(r, "LEARN", 16, model.learn ? BG : TEXT); }
// Pole podczas MIDI learn: nazwa i przypisana kontrolka.
bool learnBox(const Rect& r, int t) {
    if (!model.learn) return false;
    const bool sel = model.learnSel == t; const uint32_t c = midimap::map[t];
    box(r, sel ? CYAN : BG, sel ? C_WHITE : c ? CYAN : LINE);
    char d[20]; midimap::describe(c, d, sizeof d);
    const int y = r.y + (r.h - 34) / 2;
    gfx_text(r.x + r.w / 2, y, 16, sel ? BG : DIM, GFX_CENTER, 0, kTarget[t]);
    gfx_text(r.x + r.w / 2, y + 18, 16, sel ? BG : c ? C_WHITE : OFF, GFX_CENTER, 0, sel && !model.learnDone ? "..." : d);
    return true;
}
void dTempo(const Rect& r, int) {
    box(r, PANEL, LINE);
    snprintf(buf, sizeof buf, "%d.%d", int(model.bpm), int(model.bpm * 10.f) % 10);
    gfx_text(r.x + 6, r.y + 6, 16, DIM, GFX_LEFT, 0, "BPM"); gfx_text(r.x + r.w - 6, r.y + 6, 16, model.extClock ? GREEN : DIM, GFX_RIGHT, 0, !model.extClock ? "INT" : model.running ? "PLAY" : "EXT");
    gfx_text(r.x + r.w / 2, r.y + 24, 24, TEXT, GFX_CENTER, 0, buf);
}
void dCpu(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, PANEL);
    const int pct = int(model.stats.load * 100.f + .5f); const uint16_t c = pct > 85 ? RED : pct > 65 ? YELLOW : GREEN;
    snprintf(buf, sizeof buf, "VOICES %d/%d", model.stats.voices, model.stats.limit < model.patch.polyphony ? model.stats.limit : model.patch.polyphony);
    gfx_text(r.x + 4, r.y + 4, 16, DIM, GFX_LEFT, 0, buf);
    snprintf(buf, sizeof buf, "CPU %d%% (%d)", pct, int(model.stats.peak * 100.f + .5f)); gfx_text(r.x + 4, r.y + 22, 16, c, GFX_LEFT, 0, buf);
    gfx_rect(r.x + 4, r.y + 44, r.w - 8, 6, LINE); gfx_rect(r.x + 4, r.y + 44, (r.w - 8) * (pct > 100 ? 100 : pct) / 100, 6, c);
}
void dOsc(const Rect& r, int i) {
    const mon::OscParams& o = model.patch.osc[i]; const mon::OscTune& t = model.patch.tune[i];
    const bool on = o.voices > 0; const uint16_t c = i < 2 ? AMBER : CYAN;
    static const char* const n[4] = {"OSC A1", "OSC A2", "OSC B1", "OSC B2"};
    box(r, on ? PANEL : BG, on ? c : LINE);
    gfx_text(r.x + 8, r.y + 6, 16, on ? c : OFF, GFX_LEFT, 0, n[i]);
    if (!on) { gfx_text(r.x + 8, r.y + 30, 24, OFF, GFX_LEFT, 0, "OFF"); return; }
    snprintf(buf, sizeof buf, "%s x%d", kWave[int(o.wave)], o.voices); gfx_text(r.x + 8, r.y + 28, 24, TEXT, GFX_LEFT, 0, buf);
    snprintf(buf, sizeof buf, "oct %+d  st %+d", t.octave, t.note); gfx_text(r.x + 8, r.y + 53, 16, DIM, GFX_LEFT, 0, buf);
}
void dFilter(const Rect& r, int i) {
    const mon::FilterParams& f = model.patch.filter[i]; const bool on = f.type != mon::FilterType::Bypass; const uint16_t c = i ? CYAN : AMBER;
    box(r, on ? PANEL : BG, on ? c : LINE);
    gfx_text(r.x + 8, r.y + 6, 16, on ? c : OFF, GFX_LEFT, 0, i ? "FILTER B" : "FILTER A");
    if (on) snprintf(buf, sizeof buf, "%s %d", kFilter[int(f.type)], f.slope24 ? 24 : 12); else strcpy(buf, "BYPASS");
    gfx_text(r.x + 8, r.y + 28, 24, on ? TEXT : OFF, GFX_LEFT, 0, buf);
    if (!on) return;
    const int hz = int(mon::StereoFilter::cutoffHz(model.patch.cutoff[i], model.patch.ctlCutoff, model.patch.keyTrack, 60.f, 0.f));
    if (hz >= 1000) snprintf(buf, sizeof buf, "C4: %d.%d kHz", hz / 1000 > 22 ? 22 : hz / 1000, hz / 100 % 10); else snprintf(buf, sizeof buf, "C4: %d Hz", hz);
    gfx_text(r.x + 8, r.y + 53, 16, DIM, GFX_LEFT, 0, buf);
}
void dArp(const Rect& r, int) {
    const bool on = model.patch.arpOn; const mon::ArpParams& a = model.patch.arp;
    box(r, on ? DARKA : BG, on ? AMBER : LINE);
    gfx_text(r.x + 8, r.y + 4, 16, on ? AMBER : OFF, GFX_LEFT, 0, "ARPEGGIATOR");
    gfx_text(r.x + 8, r.y + 22, 24, on ? TEXT : OFF, GFX_LEFT, 0, kMode[int(a.mode)]);
    snprintf(buf, sizeof buf, "oct %d  wrap %d  gate %d%%", a.octaves, a.wrap, int(a.gate * 100.f)); gfx_text(r.x + 8, r.y + 49, 16, DIM, GFX_LEFT, 0, buf);
    if (a.mode != mon::ArpMode::Step && a.mode != mon::ArpMode::Chord) return;
    for (int s = 0; s < 16; ++s) {                // podglad wzoru: wysokosc = velocity, blekit = hold
        const int h = a.pattern[s].velocity * 54 / 127, x = r.x + r.w - 16 * 14 - 8 + s * 14;
        gfx_rect(x, r.y + 62 - h, 11, h, a.pattern[s].hold ? CYAN : AMBER);
        gfx_rect(x, r.y + 64, 11, 2, LINE);
    }
}
void dSwitch(const Rect& r, int i) {
    if (learnBox(r, midimap::Switches + i)) return;
    const bool on = engine::sw(model.patch, i);
    box(r, on ? DARKG : BG, on ? GREEN : LINE); label(r, kSwitch[i], 16, on ? GREEN : DIM);
}
void dParam(const Rect& r, int i) {
    if (learnBox(r, midimap::Params + i)) return;
    const int v = int(engine::param(model.patch, i) * 1000.f + .5f);
    box(r, PANEL, LINE);
    gfx_text(r.x + r.w / 2, r.y + 5, 16, DIM, GFX_CENTER, 0, kParam[i]);
    snprintf(buf, sizeof buf, "%d.%02d", v / 100, v % 100); gfx_text(r.x + r.w / 2, r.y + 22, 24, TEXT, GFX_CENTER, 0, buf);
    gfx_rect(r.x + 6, r.y + r.h - 10, r.w - 12, 5, LINE); gfx_rect(r.x + 6, r.y + r.h - 10, (r.w - 12) * v / 1000, 5, i < 2 ? AMBER : TEXT);
}
void dOctave(const Rect& r, int i) { box(r, PANEL, LINE); label(r, i < 0 ? "OCT-" : "OCT+", 16, TEXT); }

constexpr int kKeysX = 76, kKeysY = 392, kKeyW = 48, kKeysH = 88, kWhite = 14;
const int8_t kWhiteNote[7] = {0, 2, 4, 5, 7, 9, 11}, kBlackNote[7] = {1, 3, -1, 6, 8, 10, -1};
bool pressed(int n) { for (int k : keyDown) if (k == n) return true; return false; }
void dKeys(const Rect& r, int) {
    for (int i = 0; i < kWhite; ++i) {
        const int n = model.octave + 12 * (i / 7) + kWhiteNote[i % 7];
        gfx_rect(r.x + i * kKeyW, r.y, kKeyW - 2, r.h, pressed(n) ? AMBER : 0xDEFB);
        if (i % 7 == 0) { snprintf(buf, sizeof buf, "C%d", n / 12 - 1); gfx_text(r.x + i * kKeyW + kKeyW / 2, r.y + r.h - 20, 16, 0x4208, GFX_CENTER, 0, buf); }
    }
    for (int i = 0; i < kWhite; ++i) if (kBlackNote[i % 7] >= 0) {
        const int n = model.octave + 12 * (i / 7) + kBlackNote[i % 7];
        gfx_rect(r.x + (i + 1) * kKeyW - 16, r.y, 30, 52, pressed(n) ? AMBER : 0x1082);
    }
}
int keyAt(int x, int y) {
    x -= kKeysX; y -= kKeysY;
    if (x < 0 || y < 0 || x >= kWhite * kKeyW) return -1;
    if (y < 52) { const int i = (x + 16) / kKeyW - 1, o = (x + 16) % kKeyW; if (i >= 0 && i < kWhite && o < 30 && kBlackNote[i % 7] >= 0) return model.octave + 12 * (i / 7) + kBlackNote[i % 7]; }
    const int i = x / kKeyW; return model.octave + 12 * (i / 7) + kWhiteNote[i % 7];
}

constexpr int kRows = 10, kPerPage = 2 * kRows;
constexpr int kBankPages = (128 + kPerPage - 1) / kPerPage, kAllPages = 5 * kBankPages;
int rowProgram(int i) { const int k = model.bankPage % kBankPages * kPerPage + i; return k < 128 ? model.bankPage / kBankPages * 128 + k : -1; }
int pageOf(int n) { return n / 128 * kBankPages + n % 128 / kPerPage; }
void dRow(const Rect& r, int i) {
    const int n = rowProgram(i);
    if (n < 0 || (n < kUserBase && !programUsed(n))) { gfx_rect(r.x, r.y, r.w, r.h, BG); return; }
    const bool on = n == model.program, full = programUsed(n);
    box(r, on ? DARKA : full ? PANEL : BG, on ? AMBER : LINE);
    programCode(n, buf); gfx_text(r.x + 8, r.y + (r.h - 16) / 2, 16, DIM, GFX_LEFT, 0, buf);
    gfx_text(r.x + 60, r.y + (r.h - 16) / 2, 16, !full ? OFF : on ? C_WHITE : TEXT, GFX_LEFT, 35, full ? programName(n) : "wolne");
}
void dBank(const Rect& r, int i) {
    static const char* const t[7] = {"A", "B", "C", "D", "USER", "PREV", "NEXT"};
    const bool on = i < 5 && model.bankPage / kBankPages == i;
    box(r, on ? DARKA : PANEL, on ? AMBER : LINE); label(r, t[i], 24, on ? AMBER : TEXT);
}
void dInfo(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    const engine::Bench& b = engine::bench();
    int y = r.y + 4;
    auto line = [&](const char* k, const char* v, uint16_t c = TEXT) { gfx_text(r.x + 12, y, 16, DIM, GFX_LEFT, 0, k); gfx_text(r.x + 420, y, 16, c, GFX_LEFT, 0, v); y += 24; };
    auto cyc = [&](const char* k, float v) { snprintf(buf, sizeof buf, "%d.%d", int(v), int(v * 10.f) % 10); line(k, buf); };
    gfx_text(r.x + 12, y, 24, AMBER, GFX_LEFT, 0, "POMIAR (cykle na próbkę, budżet 12288)"); y += 34;
    cyc("Oscylator, 1 głos", b.osc1); cyc("Oscylator, 2 głosy", b.osc2); cyc("Oscylator, 8 głosów", b.osc8);
    cyc("Filtr stereo", b.filter); cyc("Najcięższa nuta (32 głosy, 2 filtry)", b.heavyNote); cyc("Wszystkie efekty", b.fxAll); y += 6;
    gfx_text(r.x + 12, y, 24, AMBER, GFX_LEFT, 0, "STAN"); y += 34;
    snprintf(buf, sizeof buf, "%d%%, szczyt %d%%, USB %d%%", int(model.stats.load * 100.f + .5f), int(model.stats.peak * 100.f + .5f), int(model.usbLoad * 100.f + .5f)); line("Procesor", buf);
    snprintf(buf, sizeof buf, "%d%%", int((1.f - model.stats.limiter) * 100.f + .5f)); line("Ogranicznik ścisza o", buf);
    line("Kodek audio", model.audioOk ? "OK" : "NIE ODPOWIADA", model.audioOk ? GREEN : RED);
    snprintf(buf, sizeof buf, "%d", int(model.stats.underruns)); line("Zgubione próbki audio", buf, TEXT);
    snprintf(buf, sizeof buf, "%s, urządzeń %d, MIDI %d", model.vbus ? "zasilanie OK" : "brak zasilania", model.usbDevices, model.usbMidi); line("USB (CN18)", buf);
    snprintf(buf, sizeof buf, "%d brzmień", model.count); line("Bank", model.count ? buf : "brak, wgraj bank.bin", model.count ? GREEN : RED);
    snprintf(buf, sizeof buf, "%u wł., %u wył., ekran %u ms", unsigned(model.midiSeen), unsigned(model.midiOff), unsigned(model.loopMs)); line("Nuty MIDI", buf);
    snprintf(buf, sizeof buf, "%u / %u / %u", unsigned(model.usbXact), unsigned(model.usbToggle), unsigned(model.dinErrors)); line("Błędy MIDI: USB / powtórki / DIN", buf, model.usbXact + model.usbToggle + model.dinErrors ? YELLOW : TEXT);
}

// Podglad MIDI: najnowsze na gorze. Odrzucone (inne porty niz 1) sa przygaszone.
constexpr int kLogRows = 13;
void dUsbDevice(const Rect& r, int i) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    const UsbDevice d = usbDevice[i];
    if (d.on) snprintf(buf, sizeof buf, "USB %d: %04X:%04X  %s %d B  porty %d  %s  %s", i + 1, d.vid, d.pid, d.type == 3 ? "INTERRUPT" : d.type == 2 ? "BULK" : "?", d.size, d.ports, d.speed == 2 ? "480 Mb/s" : "12 Mb/s", d.hub ? "przez hub" : "bez huba");
    else snprintf(buf, sizeof buf, "USB %d: brak", i + 1);
    gfx_text(r.x + 12, r.y + 4, 16, d.on ? CYAN : OFF, GFX_LEFT, 0, buf);
}
void dMidiHead(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    gfx_text(r.x + 12, r.y + 4, 24, AMBER, GFX_LEFT, 0, "PODGLĄD MIDI");
    snprintf(buf, sizeof buf, "wł. %u   wył. %u   błędy %u/%u/%u", unsigned(model.midiSeen), unsigned(model.midiOff), unsigned(model.usbXact), unsigned(model.usbToggle), unsigned(model.dinErrors));
    gfx_text(r.x + r.w - 8, r.y + 10, 16, DIM, GFX_RIGHT, 0, buf);
}
void dMidiRow(const Rect& r, int i) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    const uint32_t n = midiLogCount;
    if (uint32_t(i) >= n) return;
    const MidiLog e = midiLog[(n - 1u - uint32_t(i)) % kMidiLog];
    static const char* const src[4] = {"DIN", "USB", "nano1", "nano2"};
    static const char* const note[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int type = e.st >> 4; const bool on = type == 9 && e.b;
    const uint16_t c = !e.used ? OFF : on ? GREEN : type == 8 || type == 9 ? YELLOW : TEXT;
    snprintf(buf, sizeof buf, "%u.%03u", unsigned(e.ms / 1000u), unsigned(e.ms % 1000u)); gfx_text(r.x + 100, r.y + 4, 16, DIM, GFX_RIGHT, 0, buf);
    snprintf(buf, sizeof buf, "%s port %d", src[e.from & 3], e.port); gfx_text(r.x + 124, r.y + 4, 16, e.used ? DIM : OFF, GFX_LEFT, 0, buf);
    if (type == 8 || type == 9) snprintf(buf, sizeof buf, "%s %s%d  velocity %d", on ? "NOTE ON " : "NOTE OFF", note[e.a % 12], e.a / 12 - 1, e.b);
    else if (type == 0xB) snprintf(buf, sizeof buf, "CC %d = %d", e.a, e.b);
    else if (type == 0xE) snprintf(buf, sizeof buf, "PITCH BEND %d", (int(e.b) << 7 | e.a) - 8192);
    else if (type == 0xC) snprintf(buf, sizeof buf, "PROGRAM %d", e.a + 1);
    else if (type == 0xD) snprintf(buf, sizeof buf, "AFTERTOUCH %d", e.a);
    else if (e.st == 0xF0) snprintf(buf, sizeof buf, "MMC %d", e.a);
    else snprintf(buf, sizeof buf, "%s", e.st == 0xFA ? "START" : e.st == 0xFB ? "CONTINUE" : e.st == 0xFC ? "STOP" : e.st == 0xF2 ? "POZYCJA" : "INNE");
    gfx_text(r.x + 270, r.y + 4, 16, c, GFX_LEFT, 0, buf);
    if (type < 0xF) { snprintf(buf, sizeof buf, "kanał %d", (e.st & 15) + 1); gfx_text(r.x + 560, r.y + 4, 16, e.used ? DIM : OFF, GFX_LEFT, 0, buf); }
    if (!e.used) gfx_text(r.x + r.w - 8, r.y + 4, 16, OFF, GFX_RIGHT, 0, "pominięte");
}

constexpr Rect kMain{624, 62, 176, 146};
void dMain(const Rect& r, int) {
    if (learnBox(r, midimap::MainOut)) return;
    const bool mute = model.mainDb < kMainMin;
    box(r, PANEL, LINE);
    gfx_text(r.x + 8, r.y + 6, 16, DIM, GFX_LEFT, 0, "MAIN OUT");
    if (mute) strcpy(buf, "CISZA"); else snprintf(buf, sizeof buf, "%d dB", model.mainDb);
    gfx_text(r.x + r.w / 2, r.y + 32, 32, mute ? RED : C_WHITE, GFX_CENTER, 0, buf);
    const int w = r.w - 24, k = w * (model.mainDb - kMainMin + 1) / (1 - kMainMin);
    gfx_rect(r.x + 12, r.y + 88, w, 8, LINE); gfx_rect(r.x + 12, r.y + 88, k, 8, AMBER);
    gfx_rect(r.x + 12 + k - 7, r.y + 76, 14, 32, C_WHITE);
    const char* t = !model.audioOk ? "Audio: BŁĄD" : !model.count ? "Brak banku" : model.save == Model::Failed ? "nie zapisano" : model.save == Model::Pending ? "..." : "zapisane";
    gfx_text(r.x + r.w / 2, r.y + 122, 16, !model.audioOk || !model.count || model.save == Model::Failed ? RED : OFF, GFX_CENTER, 0, t);
}

// ---- ARP ----
constexpr int kStepY = 140, kVelH = 146, kTrY = kStepY + kVelH + 4, kHoldY = kTrY + 36, kStepW = 45;
Rect modeR(int i)  { return {int16_t(76 + (i % 5) * 98), int16_t(62 + (i / 5) * 37), 95, 34}; }
Rect stepR(int i)  { return {int16_t(78 + i * kStepW), kStepY, kStepW - 3, 218}; }
Rect knobR(int i)  { return {int16_t(76 + i * 90), 388, 88, 88}; }
constexpr Rect kArpOn{570, 62, 112, 34}, kLatch{686, 62, 114, 34}, kRestore{570, 99, 230, 34};
bool usesPattern() { return model.patch.arp.mode == mon::ArpMode::Step || model.patch.arp.mode == mon::ArpMode::Chord; }
bool usesStepVel() { return model.patch.arp.velSource >= mon::VelocitySource::Step; }
void button(const Rect& r, const char* t, bool on, uint16_t c, uint16_t dark) { box(r, on ? dark : BG, on ? c : LINE); label(r, t, 16, on ? c : DIM); }
void dMode(const Rect& r, int i) { button(r, kMode[i], int(model.patch.arp.mode) == i, AMBER, DARKA); }
void dArpOn(const Rect& r, int) { if (learnBox(r, midimap::Switches + engine::SwArp)) return; button(r, model.patch.arpOn ? "ARP ON" : "ARP OFF", model.patch.arpOn, GREEN, DARKG); }
void dLatch(const Rect& r, int) { if (learnBox(r, midimap::Latch)) return; button(r, "HOLD", model.patch.arp.hold, CYAN, 0x1A2B); }
void dRestore(const Rect& r, int) { box(r, PANEL, LINE); label(r, "PRZYWRÓĆ Z BANKU", 16, TEXT); }
void dStep(const Rect& r, int i) {
    const mon::ArpParams& a = model.patch.arp; const mon::ArpStep& s = a.pattern[i];
    const bool used = i < a.steps, play = used && i == engine::arpStep(), pat = used && usesPattern(), vel = used && usesStepVel();
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    gfx_rect(r.x, r.y, r.w, kVelH, PANEL); gfx_frame(r.x, r.y, r.w, kVelH, 1, play ? C_WHITE : i % 4 == 0 ? OFF : LINE);
    const int h = (kVelH - 4) * s.velocity / 127;
    gfx_rect(r.x + 2, r.y + kVelH - 2 - h, r.w - 4, h, play && vel ? C_WHITE : vel ? AMBER : 0x4A49);
    snprintf(buf, sizeof buf, "%d", i + 1); gfx_text(r.x + r.w / 2, r.y + 4, 16, play ? C_WHITE : used ? DIM : OFF, GFX_CENTER, 0, buf);
    if (vel && s.velocity == 0) gfx_text(r.x + r.w / 2, r.y + kVelH - 22, 16, DIM, GFX_CENTER, 0, "-");
    const Rect t{r.x, int16_t(kTrY), r.w, 33}, d{r.x, int16_t(kHoldY), r.w, 28};
    box(t, PANEL, LINE); if (s.transpose) snprintf(buf, sizeof buf, "%+d", s.transpose); else strcpy(buf, "0");
    label(t, buf, 16, !pat ? OFF : s.transpose ? C_WHITE : DIM);
    box(d, s.hold ? (pat ? CYAN : 0x4A49) : PANEL, LINE); if (s.hold) label(d, "H", 16, BG);
}
void dArpHint(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    const char* t = !model.patch.arpOn ? "Arpeggiator jest wyłączony" : !usesPattern() && !usesStepVel() ? "Kroki są nieaktywne: transpozycja i hold działają w Step i Chord, a velocity przy VELO = STEP"
        : !usesPattern() ? "Transpozycja i hold działają w trybach Step i Chord" : !usesStepVel() ? "Velocity z kroków działa przy VELO = STEP, ST*KEY lub ST*HLD" : "Velocity 0 = pauza.  H = nuta trwa do następnego kroku";
    gfx_text(r.x + 4, r.y + 2, 16, DIM, GFX_LEFT, 0, t);
}
void dKnob(const Rect& r, int k) {
    if (learnBox(r, midimap::ArpKnobs + k)) return;
    static const char* const name[8] = {"TIME", "GATE", "OCTAVE", "WRAP", "SWING", "VELO", "STEPS", "TRANSP"};
    static const char* const src[5] = {"KEY", "HOLD", "STEP", "ST*KEY", "ST*HLD"};
    const mon::ArpParams& a = model.patch.arp; const float v = engine::arp(model.patch, k);
    box(r, PANEL, LINE); gfx_text(r.x + r.w / 2, r.y + 8, 16, DIM, GFX_CENTER, 0, name[k]);
    switch (k) {
    case engine::ArpTime:
        if (a.rateSeconds > 0.f) snprintf(buf, sizeof buf, "%dms", int(a.rateSeconds * 1000.f + .5f));
        else { const int i = int(v * 18.f + .5f); const int d = 1 << (i / 3 + (i % 3 == 1)); snprintf(buf, sizeof buf, "1/%d%s", d, i % 3 == 1 ? "D" : i % 3 == 2 ? "T" : ""); }
        break;
    case engine::ArpGate:   snprintf(buf, sizeof buf, "%d%%", int(a.gate * 100.f + .5f)); break;
    case engine::ArpOctave: snprintf(buf, sizeof buf, "%d", a.octaves); break;
    case engine::ArpWrap:   if (a.wrap) snprintf(buf, sizeof buf, "%d", a.wrap); else strcpy(buf, "OFF"); break;
    case engine::ArpSwing:  snprintf(buf, sizeof buf, "%d%%", int(a.swing * 300.f + .5f)); break;
    case engine::ArpVelo:   strcpy(buf, src[int(a.velSource)]); break;
    case engine::ArpSteps:  snprintf(buf, sizeof buf, "%d", a.steps); break;
    default:                snprintf(buf, sizeof buf, a.transpose ? "%+d" : "%d", a.transpose); break;
    }
    const int size = strlen(buf) > 6 || (k == engine::ArpVelo && strlen(buf) > 4) ? 16 : 24;
    gfx_text(r.x + r.w / 2, r.y + 34 + (24 - size) / 2, size, TEXT, GFX_CENTER, 0, buf);
    gfx_rect(r.x + 6, r.y + r.h - 16, r.w - 12, 6, LINE); gfx_rect(r.x + 6, r.y + r.h - 16, int(float(r.w - 12) * v), 6, AMBER);
}

// ---- SAVE ----
const char* const kKeysRow[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_./"};
Rect charR(int i) { return {int16_t(76 + (i % 10) * 72), int16_t(172 + (i / 10) * 52), 70, 49}; }
constexpr Rect kField{76, 62, 724, 48}, kSlotDn{76, 116, 60, 48}, kSlot{140, 116, 596, 48}, kSlotUp{740, 116, 60, 48};
constexpr Rect kShift{76, 380, 118, 46}, kSpace{198, 380, 350, 46}, kDel{552, 380, 122, 46}, kClear{678, 380, 122, 46}, kCancel{76, 432, 220, 46}, kStore{300, 432, 500, 46};
char keyChar(int i) { const char c = kKeysRow[i / 10][i % 10]; return !model.shift && c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
void dField(const Rect& r, int) {
    box(r, BG, AMBER); gfx_text(r.x + 12, r.y + 16, 16, DIM, GFX_LEFT, 0, "NAZWA");
    snprintf(buf, sizeof buf, "%s_", model.saveName); gfx_text(r.x + 80, r.y + 12, 24, C_WHITE, GFX_LEFT, 0, buf);
}
void dSlot(const Rect& r, int) {
    const bool full = user::used(model.saveSlot); box(r, PANEL, full ? YELLOW : LINE);
    programCode(kUserBase + model.saveSlot, buf); gfx_text(r.x + 12, r.y + 12, 24, C_WHITE, GFX_LEFT, 0, buf);
    if (full) snprintf(buf, sizeof buf, "zajęte: %s", user::name(model.saveSlot)); else strcpy(buf, "wolne");
    gfx_text(r.x + 100, r.y + 16, 16, full ? YELLOW : GREEN, GFX_LEFT, 0, buf);
}
void dSlotArrow(const Rect& r, int i) { box(r, PANEL, LINE); label(r, i < 0 ? "<" : ">", 32, TEXT); }
void dChar(const Rect& r, int i) { box(r, PANEL, LINE); const char t[2] = {keyChar(i), 0}; label(r, t, 24, TEXT); }
void dEditKey(const Rect& r, int i) {
    static const char* const t[4] = {"SHIFT", "SPACJA", "USUŃ", "WYCZYŚĆ"};
    const bool on = i == 0 && model.shift; box(r, on ? DARKA : PANEL, on ? AMBER : LINE); label(r, t[i], 16, on ? AMBER : TEXT);
}
void dCancel(const Rect& r, int) { box(r, PANEL, LINE); label(r, "ANULUJ", 24, TEXT); }
void dStore(const Rect& r, int) {
    const bool ok = model.card == user::Card::Ready;
    const char* t = !ok ? (model.card == user::Card::None ? "WŁÓŻ KARTĘ SD" : "NIE CZYTAM TEJ KARTY SD") : model.confirm ? "NADPISAĆ? DOTKNIJ PONOWNIE" : "ZAPISZ";
    const uint16_t c = !ok || model.confirm ? RED : GREEN;
    if (model.saveNote[0] && ok && !model.confirm) t = model.saveNote;
    box(r, ok && !model.confirm ? DARKG : BG, c); label(r, t, strlen(t) > 30 ? 16 : 24, c);
}
void saveDown(int x, int y) {
    if (kStore.in(x, y)) {
        if (model.card != user::Card::Ready) return;
        if (user::used(model.saveSlot) && !model.confirm) { model.confirm = true; return; }
        savePatch(); return;
    }
    model.confirm = false; model.saveNote = "";
    size_t n = strlen(model.saveName);
    auto put = [&](char c) { if (n + 1 < sizeof model.saveName) { model.saveName[n] = c; model.saveName[n + 1] = 0; } };
    if (kCancel.in(x, y)) model.page = kPagePlay;
    else if (kSlotDn.in(x, y)) model.saveSlot = (model.saveSlot + user::kSlots - 1) % user::kSlots;
    else if (kSlotUp.in(x, y)) model.saveSlot = (model.saveSlot + 1) % user::kSlots;
    else if (kShift.in(x, y)) model.shift = !model.shift;
    else if (kSpace.in(x, y)) { if (n) { put(' '); model.shift = true; } }
    else if (kDel.in(x, y)) { if (n) model.saveName[n - 1] = 0; }
    else if (kClear.in(x, y)) { model.saveName[0] = 0; model.shift = true; }
    else for (int i = 0; i < 40; ++i) if (charR(i).in(x, y)) { put(keyChar(i)); if (i >= 10) model.shift = false; break; }
}
// ---- MIDI learn: pole pod palcem ----
int learnTarget(int x, int y);

constexpr Rect kPrev{0, 0, 60, 56}, kName{62, 0, 296, 56}, kSave{360, 0, 60, 56}, kLearn{422, 0, 60, 56}, kNext{484, 0, 60, 56};
Rect navR(int i)    { return {0, int16_t(64 + i * 69), 70, 64}; }
Rect paramR(int i)  { return {int16_t(76 + i * 90), 326, 88, 60}; }
Rect switchR(int i) { return {int16_t(76 + i * 90), 284, 88, 38}; }
Rect rowR(int i)    { return {int16_t(76 + (i / kRows) * 364), int16_t(110 + (i % kRows) * 37), 358, 35}; }
Rect bankR(int i)   { return {int16_t(76 + i * 104), 62, 100, 44}; }

int build(Widget* w) {
    int n = 0;
    auto add = [&](Rect r, Draw d, int a) { w[n++] = {r, d, a}; };
    add(kPrev, dArrow, -1); add(kName, dName, 0); add(kSave, dSave, 0); add(kLearn, dLearnBtn, 0); add(kNext, dArrow, 1); add({548, 0, 110, 56}, dTempo, 0); add({662, 0, 138, 56}, dCpu, 0);
    for (int i = 0; i < 6; ++i) add(navR(i), dNav, i);
    if (model.page == 0) {
        for (int i = 0; i < 4; ++i) add({int16_t(76 + (i % 2) * 180), int16_t(62 + (i / 2) * 74), 176, 72}, dOsc, i);
        for (int i = 0; i < 2; ++i) add({436, int16_t(62 + i * 74), 184, 72}, dFilter, i);
        add(kMain, dMain, 0);
        add({76, 210, 724, 70}, dArp, 0);
        for (int i = 0; i < 8; ++i) { add(switchR(i), dSwitch, i); add(paramR(i), dParam, i); }
        add({kKeysX, kKeysY, kWhite * kKeyW, kKeysH}, dKeys, 0);
        add({752, kKeysY, 48, 42}, dOctave, 1); add({752, kKeysY + 46, 48, 42}, dOctave, -1);
    } else if (model.page == 1) {
        for (int i = 0; i < 7; ++i) add(bankR(i), dBank, i);
        for (int i = 0; i < kPerPage; ++i) add(rowR(i), dRow, i);
    } else if (model.page == kPageArp) {
        for (int i = 0; i < 10; ++i) add(modeR(i), dMode, i);
        add(kArpOn, dArpOn, 0); add(kLatch, dLatch, 0); add(kRestore, dRestore, 0);
        for (int i = 0; i < 16; ++i) add(stepR(i), dStep, i);
        add({76, 362, 724, 22}, dArpHint, 0);
        for (int i = 0; i < 8; ++i) add(knobR(i), dKnob, i);
    } else if (model.page == kPageSave) {
        add(kField, dField, 0); add(kSlotDn, dSlotArrow, -1); add(kSlot, dSlot, 0); add(kSlotUp, dSlotArrow, 1);
        for (int i = 0; i < 40; ++i) add(charR(i), dChar, i);
        add(kShift, dEditKey, 0); add(kSpace, dEditKey, 1); add(kDel, dEditKey, 2); add(kClear, dEditKey, 3); add(kCancel, dCancel, 0); add(kStore, dStore, 0);
    } else if (model.page == kPageMidi) {
        add({76, 62, 724, 34}, dMidiHead, 0);
        for (int i = 0; i < 2; ++i) add({76, int16_t(96 + i * 24), 724, 24}, dUsbDevice, i);
        for (int i = 0; i < kLogRows; ++i) add({76, int16_t(150 + i * 24), 724, 24}, dMidiRow, i);
    } else add({76, 62, 724, 418}, dInfo, 0);
    return n;
}
constexpr int kMaxW = 80;
uint32_t seen[2][kMaxW]; int seenPage[2] = {-1, -1}; const uint16_t* fbs[2];

int stepAt(int x) { const int i = (x - 78) / kStepW; return i < 0 ? 0 : i > 15 ? 15 : i; }
void paintVel(int x, int y) {                    // malowanie palcem po slupkach; sam dol = pauza
    int v = (kStepY + kVelH - 4 - y) * 127 / (kVelH - 14); v = v < 4 ? 0 : v > 127 ? 127 : v;
    const int s = stepAt(x); if (model.patch.arp.pattern[s].velocity != v) editStep(s, engine::StepVelocity, v);
}
struct Finger { bool on; int zone, arg; int x0, y0; float v0; int px, py; } fingers[BOARD_TOUCH_MAX];

int learnTarget(int x, int y) {
    using namespace midimap;
    if (kPrev.in(x, y)) return Prev;
    if (kNext.in(x, y)) return Next;
    if (model.page == kPagePlay) {
        for (int i = 0; i < 8; ++i) { if (switchR(i).in(x, y)) return Switches + i; if (paramR(i).in(x, y)) return Params + i; }
        if (kMain.in(x, y)) return MainOut;
    } else if (model.page == kPageArp) {
        for (int i = 0; i < 8; ++i) if (knobR(i).in(x, y)) return ArpKnobs + i;
        if (kArpOn.in(x, y)) return Switches + engine::SwArp;
        if (kLatch.in(x, y)) return Latch;
    }
    return -1;
}
void down(int k, int x, int y) {                 // zone: 1 = pokretlo, 2 = klawisz, 3 = main out
    Finger& f = fingers[k]; f = {true, 0, 0, x, y, 0.f, x, y}; keyDown[k] = -1;
    if (kLearn.in(x, y)) { setLearn(!model.learn); if (model.learn && model.page != kPageArp) model.page = kPagePlay; return; }
    if (model.learn) {
        const int t = learnTarget(x, y);
        if (t >= 0) {                             // drugie dotkniecie wybranego pola usuwa przypisanie
            if (t == model.learnSel) { midimap::assign(t, 0); model.learnSel = -1; }
            else { model.learnSel = -1; model.learnDone = false; model.learnSel = t; }
            return;
        }
        const bool keys = model.page == kPagePlay && y >= kKeysY, nav = x < 70 && y >= 64;
        if (!keys && !nav) return;
    }
    if (model.page == kPageSave && y < 60) return;       // podczas zapisu brzmienie sie nie zmienia
    if (kSave.in(x, y)) { openSave(-1); return; }
    if (kPrev.in(x, y)) { stepProgram(-1); return; }
    if (kNext.in(x, y)) { stepProgram(1); return; }
    for (int i = 0; i < 6; ++i) if (navR(i).in(x, y)) {
        if (kNav[i].page < 0) engine::push(Ev::Panic); else { model.page = kNav[i].page; if (model.page == kPageBank) model.bankPage = pageOf(model.program); }
        return;
    }
    if (model.page == kPageSave) { saveDown(x, y); return; }
    if (model.page == 0) {
        if (y >= 210 && y < 280 && x >= 76) { model.page = kPageArp; return; }      // dotkniecie panelu arpeggiatora
        if (kMain.in(x, y)) { f.zone = 3; f.v0 = float(model.mainDb); return; }
        for (int i = 0; i < 8; ++i) {
            if (switchR(i).in(x, y)) { editSwitch(i, !engine::sw(model.patch, i)); return; }
            if (paramR(i).in(x, y)) { f.zone = 1; f.arg = i; f.v0 = engine::param(model.patch, i); return; }
        }
        if (x >= 752 && y >= kKeysY) { const int o = model.octave + (y < kKeysY + 44 ? 12 : -12); if (o >= 12 && o <= 96) model.octave = o; return; }
        const int n = keyAt(x, y);
        if (n >= 0) { f.zone = 2; keyDown[k] = n; engine::push(Ev::NoteOn, uint8_t(n), 100.f); }
    } else if (model.page == kPageArp) {
        for (int i = 0; i < 10; ++i) if (modeR(i).in(x, y)) { editArp(engine::ArpModeSel, float(i)); return; }
        if (kArpOn.in(x, y)) { editSwitch(engine::SwArp, !model.patch.arpOn); return; }
        if (kLatch.in(x, y)) { editArp(engine::ArpLatch, model.patch.arp.hold ? 0.f : 1.f); return; }
        if (kRestore.in(x, y)) { restoreArp(); return; }
        for (int i = 0; i < 8; ++i) if (knobR(i).in(x, y)) { f.zone = 7; f.arg = i; f.v0 = engine::arp(model.patch, i); return; }
        if (x < 78 || y < kStepY || y >= kHoldY + 28) return;
        const int s = f.arg = stepAt(x); const mon::ArpStep& st = model.patch.arp.pattern[s];
        if (y < kStepY + kVelH) { f.zone = 4; paintVel(x, y); }
        else if (y < kHoldY) { f.zone = 5; f.v0 = float(st.transpose); }
        else { f.zone = 6; f.v0 = st.hold ? 0.f : 1.f; editStep(s, engine::StepHold, int(f.v0)); }
    } else if (model.page == 1) {
        for (int i = 0; i < 7; ++i) if (bankR(i).in(x, y)) {
            const int p = i < 5 ? i * kBankPages : model.bankPage + (i == 5 ? -1 : 1);
            model.bankPage = p < 0 ? 0 : p >= kAllPages ? kAllPages - 1 : p; return;
        }
        for (int i = 0; i < kPerPage; ++i) if (rowR(i).in(x, y)) {
            const int n = rowProgram(i);
            if (programUsed(n)) selectProgram(n); else if (n >= kUserBase) openSave(n - kUserBase);    // wolne miejsce: zapisz tu
            return;
        }
    }
}
void move(int k, int x, int y) {
    Finger& f = fingers[k];
    if (f.zone == 1) {                            // przeciaganie w gore albo w prawo; 250 pikseli = caly zakres
        float v = f.v0 + float((f.y0 - y) + (x - f.x0)) / 250.f;
        editParam(f.arg, v < 0.f ? 0.f : v > 1.f ? 1.f : v);
    } else if (f.zone == 3) {                     // suwak idzie za palcem, samo dotkniecie nic nie zmienia
        editMain(int(f.v0 + float(x - f.x0) * float(1 - kMainMin) / float(kMain.w - 24) + 100.5f) - 100);
    } else if (f.zone == 4) {                     // szybki ruch nie omija krokow po drodze
        const int a = stepAt(f.px), b = stepAt(x), d = b > a ? 1 : -1;
        for (int s = a; s != b; s += d) paintVel(78 + s * kStepW + kStepW / 2, f.py + (y - f.py) * (s - a) / (b - a));
        paintVel(x, y); f.px = x; f.py = y;
    }
    else if (f.zone == 5) {                       // 9 pikseli = polton, w gore lub w prawo
        int t = int(f.v0) + ((f.y0 - y) + (x - f.x0)) / 9; t = t < -24 ? -24 : t > 24 ? 24 : t;
        if (t != model.patch.arp.pattern[f.arg].transpose) editStep(f.arg, engine::StepTranspose, t);
    } else if (f.zone == 6) {
        const int b = stepAt(x), a = stepAt(f.px), d = b > a ? 1 : -1; f.px = x;
        for (int s = a;; s += d) { if (model.patch.arp.pattern[s].hold != (f.v0 > 0.5f)) editStep(s, engine::StepHold, int(f.v0)); if (s == b) break; }
    } else if (f.zone == 7) {
        float v = f.v0 + float((f.y0 - y) + (x - f.x0)) / 250.f; v = v < 0.f ? 0.f : v > 1.f ? 1.f : v;
        mon::Patch& p = model.patch; const float was = engine::arp(p, f.arg); mon::ArpParams keep = p.arp;
        engine::setArp(p, f.arg, v); const bool same = engine::arp(p, f.arg) == was; p.arp = keep;
        if (!same) editArp(f.arg, v);             // pokretla skokowe wysylaja tylko prawdziwe zmiany
    } else if (f.zone == 2) {
        const int n = keyAt(x, y);
        if (n != keyDown[k]) {
            if (keyDown[k] >= 0) engine::push(Ev::NoteOff, uint8_t(keyDown[k]));
            keyDown[k] = n;
            if (n >= 0) engine::push(Ev::NoteOn, uint8_t(n), 100.f);
        }
    }
}
void up(int k) {
    if (keyDown[k] >= 0) engine::push(Ev::NoteOff, uint8_t(keyDown[k]));
    keyDown[k] = -1; fingers[k].on = false;
}
} // namespace

namespace ui {

void touch() {
    static bool first = true;
    if (first) { for (int& k : keyDown) k = -1; first = false; }
    board_touch_t t[BOARD_TOUCH_MAX];
    const int n = board_touch(t);
    if (n < 0) return;
    bool here[BOARD_TOUCH_MAX] = {};
    for (int i = 0; i < n; ++i) {
        const int k = t[i].id; if (k < 0 || k >= int(BOARD_TOUCH_MAX)) continue;
        here[k] = true;
        if (!fingers[k].on) down(k, t[i].x, t[i].y); else move(k, t[i].x, t[i].y);
    }
    for (int k = 0; k < int(BOARD_TOUCH_MAX); ++k) if (fingers[k].on && !here[k]) up(k);
}

void draw() {
    uint16_t* fb = board_fb();
    if (!fb) return;
    int s = fbs[0] == fb ? 0 : fbs[1] == fb ? 1 : !fbs[0] ? 0 : 1;
    if (fbs[s] != fb) { fbs[s] = fb; seenPage[s] = -1; }
    bool any = false;
    if (seenPage[s] != model.page) {
        gfx_begin(fb, 0, 0, 800, 480); gfx_rect(0, 0, 800, 480, BG);
        for (uint32_t& h : seen[s]) h = 0;
        seenPage[s] = model.page; any = true;
    }
    static Widget w[kMaxW];
    const int n = build(w);
    for (int i = 0; i < n && i < kMaxW; ++i) {
        const Rect& r = w[i].r;
        gfx_begin(nullptr, r.x, r.y, r.w, r.h); w[i].d(r, w[i].arg);
        const uint32_t h = gfx_hash() | 1u;
        if (h == seen[s][i]) continue;
        gfx_begin(fb, r.x, r.y, r.w, r.h); w[i].d(r, w[i].arg);
        seen[s][i] = h; any = true;
    }
    if (any) board_fb_flush();
}

} // namespace ui
