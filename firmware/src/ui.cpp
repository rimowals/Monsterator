#include "ui.h"
extern "C" {
#include "board.h"
#include "gfx.h"
}
#include <cmath>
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
constexpr int kNavs = 7;
const Nav kNav[kNavs] = {{"PLAY", kPagePlay}, {"EDIT", kPageEdit}, {"ARP", kPageArp}, {"BANK", kPageBank}, {"INFO", kPageInfo}, {"MIDI", kPageMidi}, {"PANIC", -1}};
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
bool learnBox(const Rect& r, int t, const char* shown = nullptr);
// Gwiazdka 22 x 22: srodek (x, y).
void star(int x, int y, bool full, uint16_t c) {
    constexpr int N = 22; static uint32_t row[N], edge[N]; static bool ready;
    if (!ready) {
        float px[10], py[10];
        for (int i = 0; i < 10; ++i) { const float a = 0.6283185f * float(i), q = i & 1 ? 4.6f : 11.f; px[i] = 10.5f + q * std::sin(a); py[i] = 11.5f - q * std::cos(a); }
        for (int v = 0; v < N; ++v) for (int u = 0; u < N; ++u) {
            bool in = false;
            for (int i = 0, j = 9; i < 10; j = i++) if ((py[i] > float(v)) != (py[j] > float(v)) && float(u) < (px[j] - px[i]) * (float(v) - py[i]) / (py[j] - py[i]) + px[i]) in = !in;
            if (in) row[v] |= 1u << u;
        }
        for (int v = 0; v < N; ++v) { const uint32_t up = v ? row[v - 1] : 0, dn = v < N - 1 ? row[v + 1] : 0; edge[v] = row[v] & ~(row[v] << 1 & row[v] >> 1 & up & dn); }
        ready = true;
    }
    for (int v = 0; v < N; ++v) for (int u = 0; u < N;) {
        const uint32_t m = (full ? row[v] : edge[v]) >> u;
        if (!(m & 1u)) { ++u; continue; }
        int w = 0; while (m >> w & 1u) ++w;
        gfx_rect(x - N / 2 + u, y - N / 2 + v, w, 1, c); u += w;
    }
}
void dStar(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, PANEL);
    if (model.program >= 0) star(r.x + r.w / 2, r.y + r.h / 2, isFavorite(model.program), isFavorite(model.program) ? YELLOW : DIM);
}
void dArrow(const Rect& r, int i) { if (learnBox(r, i < 0 ? midimap::Prev : midimap::Next)) return; box(r, PANEL, LINE); label(r, i < 0 ? "<" : ">", 32, model.favOnly && model.page != kPageBank ? YELLOW : TEXT); }
const char* const kTarget[midimap::Count] = {"CUTOFF", "RESO", "ATTACK", "DECAY", "RELEASE", "LFO1", "DELAY", "REVERB", "ARP", "DIST", "PHASER", "CHORUS", "EQ", "DELAY ON", "REVERB ON", "COMP",
    "TIME", "GATE", "OCTAVE", "WRAP", "SWING", "VELO", "STEPS", "TRANSP", "MAIN OUT", "POPRZ.", "NAST.", "HOLD", "ULUBIONE"};
void targetName(int t, char* out, size_t size, bool full);     // full: takze czesc brzmienia, np. "OSC A1 DETUNE"
void dName(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, model.learn ? 0x1A2B : PANEL);
    if (model.learn) {
        const int t = model.learnSel;
        gfx_text(r.x + 8, r.y + 8, 16, CYAN, GFX_LEFT, 0, "MIDI LEARN");
        char name[28]; if (t >= 0) targetName(t, name, sizeof name, true);
        if (t < 0) strcpy(buf, "Dotknij pola na ekranie");
        else if (model.learnDone) { char c[20]; midimap::describe(midimap::map[t], c, sizeof c); snprintf(buf, sizeof buf, "%s = %s", name, c); }
        else snprintf(buf, sizeof buf, "%s: %s", name, t >= midimap::Raw ? (midimap::isPick(t) ? "gałka lub pad" : midimap::isButton(t) ? "naciśnij pad" : "rusz gałką") : t == midimap::Prev || t == midimap::Next ? "guzik lub obrót w prawo" : midimap::isButton(t) ? "naciśnij pad lub guzik" : "rusz gałką");
        gfx_text(r.x + 8, r.y + 32, 16, C_WHITE, GFX_LEFT, 0, buf);
        return;
    }
    if (programUsed(model.program)) programCode(model.program, buf); else strcpy(buf, "INIT");
    gfx_text(r.x + 8, r.y + 4, 16, DIM, GFX_LEFT, 0, buf);
    if (model.edited) gfx_text(r.x + 128, r.y + 4, 16, YELLOW, GFX_LEFT, 0, "ZMIENIONE");
    if (model.patch.mono) gfx_text(r.x + 72, r.y + 4, 16, AMBER, GFX_LEFT, 0, "MONO");
    const bool big = strlen(model.patch.name) <= 20;
    gfx_text(r.x + 8, r.y + (big ? 24 : 30), big ? 24 : 16, C_WHITE, GFX_LEFT, 30, model.patch.name);
}
void dSave(const Rect& r, int) { box(r, model.edited ? 0x39A2 : PANEL, model.edited ? YELLOW : LINE); label(r, "SAVE", 16, model.edited ? YELLOW : TEXT); }
void dLearnBtn(const Rect& r, int) { box(r, model.learn ? CYAN : PANEL, model.learn ? CYAN : LINE); label(r, "LEARN", 16, model.learn ? BG : TEXT); }
// Pole podczas MIDI learn: nazwa i przypisana kontrolka.
bool learnBox(const Rect& r, int t, const char* shown) {
    if (!model.learn) return false;
    const bool sel = model.learnSel == t; const uint32_t c = midimap::map[t];
    box(r, sel ? CYAN : BG, sel ? C_WHITE : c ? CYAN : LINE);
    char d[20], name[28]; midimap::describe(c, d, sizeof d); targetName(t, name, sizeof name, false);
    const int y = r.y + (r.h - 34) / 2;
    gfx_text(r.x + r.w / 2, y, 16, sel ? BG : DIM, GFX_CENTER, 0, shown ? shown : name);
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
    box(r, on ? AMBER : full ? PANEL : BG, on ? C_WHITE : LINE);                 // wybrane: pelne wypelnienie, ciemny tekst
    const int y = r.y + (r.h - 16) / 2;
    programCode(n, buf); gfx_text(r.x + 8, y, 16, on ? BG : DIM, GFX_LEFT, 0, buf);
    gfx_text(r.x + 60, y, 16, on ? BG : full ? TEXT : OFF, GFX_LEFT, 31, full ? programName(n) : "wolne");
    if (full) { const bool f = isFavorite(n); star(r.x + r.w - 22, r.y + r.h / 2, f, on ? BG : f ? YELLOW : LINE); }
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

// Podglad MIDI: najnowsze na gorze. Odrzucone (inne porty niz 1, inny kanal) sa przygaszone.
constexpr int kLogRows = 11;
Rect listenR(int i) { return i ? Rect{int16_t(116 + i * 40), 98, 38, 42} : Rect{76, 98, 76, 42}; }       // 0 = OMNI
void dListen(const Rect& r, int i) {
    const bool on = model.listen == i;
    if (i) snprintf(buf, sizeof buf, "%d", i); else strcpy(buf, "OMNI");
    box(r, on ? AMBER : PANEL, on ? C_WHITE : LINE); label(r, buf, i ? 24 : 16, on ? BG : TEXT);
}
void dUsbDevice(const Rect& r, int i) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    const UsbDevice d = usbDevice[i];
    if (d.on) snprintf(buf, sizeof buf, "USB %d: %04X:%04X  %s %d B  porty %d  %s  %s", i + 1, d.vid, d.pid, d.type == 3 ? "INTERRUPT" : d.type == 2 ? "BULK" : "?", d.size, d.ports, d.speed == 2 ? "480 Mb/s" : "12 Mb/s", d.hub ? "przez hub" : "bez huba");
    else snprintf(buf, sizeof buf, "USB %d: brak", i + 1);
    gfx_text(r.x + 12, r.y + 4, 16, d.on ? CYAN : OFF, GFX_LEFT, 0, buf);
}
void dMidiHead(const Rect& r, int) {
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    gfx_text(r.x + 12, r.y + 4, 24, AMBER, GFX_LEFT, 0, "LISTEN CHANNEL");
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

constexpr Rect kMain{624, 62, 176, 96}, kFavOnly{624, 162, 176, 46};
void dMain(const Rect& r, int) {
    if (learnBox(r, midimap::MainOut)) return;
    const bool mute = model.mainDb < kMainMin;
    box(r, PANEL, LINE);
    gfx_text(r.x + 8, r.y + 5, 16, DIM, GFX_LEFT, 0, "MAIN OUT");
    const bool bad = !model.audioOk || !model.count || model.save == Model::Failed;
    const char* t = !model.audioOk ? "BŁĄD AUDIO" : !model.count ? "BRAK BANKU" : model.save == Model::Failed ? "BŁĄD" : model.save == Model::Pending ? "..." : "";
    gfx_text(r.x + r.w - 8, r.y + 5, 16, bad ? RED : DIM, GFX_RIGHT, 0, t);
    if (mute) strcpy(buf, "CISZA"); else snprintf(buf, sizeof buf, "%d dB", model.mainDb);
    gfx_text(r.x + r.w / 2, r.y + 24, 32, mute ? RED : C_WHITE, GFX_CENTER, 0, buf);
    const int w = r.w - 24, k = w * (model.mainDb - kMainMin + 1) / (1 - kMainMin);
    gfx_rect(r.x + 12, r.y + 72, w, 8, LINE); gfx_rect(r.x + 12, r.y + 72, k, 8, AMBER);
    gfx_rect(r.x + 12 + k - 7, r.y + 62, 14, 28, C_WHITE);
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
void dFavOnly(const Rect& r, int) {
    if (learnBox(r, midimap::FavOnly)) return;
    const bool on = model.favOnly; const int n = favorites();
    box(r, on ? 0x39A2 : PANEL, on ? YELLOW : LINE); star(r.x + 22, r.y + r.h / 2, on, on ? YELLOW : DIM);
    gfx_text(r.x + 42, r.y + 6, 16, on ? YELLOW : TEXT, GFX_LEFT, 0, "TYLKO ULUBIONE");
    if (n) snprintf(buf, sizeof buf, "wybrane: %d", n); else strcpy(buf, "nic nie wybrano");
    gfx_text(r.x + 42, r.y + 24, 16, DIM, GFX_LEFT, 0, buf);
}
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
// ---- EDIT: kazde pole to jedna wartosc z banku (model.raw) ----
enum Fmt : uint8_t { Ten, Int, Bipolar, Cents, Degrees, Percent, AttackT, DecayT, PortaT, Target, Source, RateHz, RateNote, EchoT, Hertz, Decibel, Ratio, Millis };
struct Field { const char* name; Fmt f; int8_t top = 0, lo = 0, hi = 0, zero = 0; };      // top > 0: wartosc skokowa 0..top, pokazywana jako i - zero
const char* const kDst[28] = {"-", "VOL A", "VOL B", "VOL AB", "PITCH A", "PITCH B", "PITCH AB", "PHASE A", "PHASE B", "PHASE AB", "PAN A", "PAN B", "PAN AB",
    "CUTOFF A", "CUTOFF B", "CUTOFF AB", "RESO A", "RESO B", "RESO AB", "PHASER", "MIX A", "MIX B", "MIX AB", "LFO1 RATE", "LFO1 GAIN", "LFO2 RATE", "LFO2 GAIN", "DIST"};
const char* const kSrc[12] = {"-", "VELOCITY", "MOD WHEEL", "KEYTRACK", "AMP ENV A", "AMP ENV B", "MOD ENV 1", "MOD ENV 2", "LFO 1", "LFO 2", "AFTERTOUCH", "STEP VELO"};
const uint8_t kAmountRaw[16] = {197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 208, 209, 211, 212, 214, 215}, kSourceRaw[4] = {207, 210, 213, 216};
constexpr int kSync = 148;
// Efekty w kolejnosci toru: przelacznik silnika, wartosci na dwa rzedy.
struct FxPage { const char* name; uint8_t sw, count, at[9]; };
const FxPage kFx[7] = {
    {"DIST", engine::SwDist, 2, {35, 36}}, {"PHASER", engine::SwPhaser, 8, {133, 129, 135, 134, 132, 131, 136, 130}}, {"CHORUS", engine::SwChorus, 6, {14, 19, 15, 17, 20, 16}},
    {"EQ", engine::SwEq, 4, {38, 39, 40, 41}}, {"DELAY", engine::SwDelay, 9, {32, 33, 26, 31, 25, 27, 28, 30, 34}}, {"REVERB", engine::SwReverb, 5, {144, 145, 142, 146, 143}}, {"COMP", engine::SwComp, 4, {24, 22, 21, 23}}};
Field field(int i) {
    if (i >= 81 && i <= 128) switch ((i - 81) % 12) {
        case 0: return {"DETUNE", Ten}; case 1: return {"FINE", Cents}; case 3: return {"NOTE", Int, 14, 0, 14, 7}; case 4: return {"OCTAVE", Int, 6, 0, 6, 3};
        case 5: return {"PAN", Bipolar}; case 6: return {"PHASE", Degrees}; case 8: return {"STEREO", Percent}; case 9: return {"VOICES", Int, 8, 0, 8, 0}; default: return {"LEVEL", Ten};
    }
    if (i < 8 || (i >= 71 && i < 79)) switch ((i < 8 ? i : i - 71) % 4) {
        case 0: return {"ATTACK", AttackT}; case 1: return {"DECAY", DecayT}; case 2: return {"RELEASE", DecayT}; default: return {"SUSTAIN", Ten};
    }
    if (i >= 58 && i < 68) switch ((i - 58) % 5) {
        case 1: return {"GAIN", Ten}; case 2: return {"OFFSET", Bipolar};
        default: if (model.raw[kSync] >= 0.5f) return {"RATE", RateNote, 35, 0, 35, 0}; return {"RATE", RateHz};
    }
    switch (i) {
    case 14: return {"DELAY", Millis}; case 15: return {"DEPTH", Ten}; case 16: case 25: case 36: case 130: case 143: return {"WET", Ten};
    case 17: case 26: case 131: return {"FEEDBACK", Ten}; case 19: return {"RATE", Hertz}; case 20: case 34: case 136: case 146: return {"WIDTH", Ten};
    case 21: return {"ATTACK", Millis}; case 22: return {"RATIO", Ratio}; case 23: return {"RELEASE", Millis}; case 24: return {"THRESHOLD", Decibel};
    case 27: return {"HI CUT", Hertz}; case 28: return {"LOW CUT", Hertz}; case 30: return {"SMEAR", Ten}; case 31: case 135: return {"SPREAD", Ten};
    case 32: case 33: { const char* n = i == 32 ? "TIME L" : "TIME R"; if (model.raw[kSync] >= 0.5f) return {n, EchoT, 15, 0, 15, 0}; return {n, EchoT}; }
    case 35: return {"AMOUNT", Ten}; case 38: return {"BASS", Decibel}; case 39: return {"BASS FREQ", Hertz}; case 40: return {"TREBLE", Decibel}; case 41: return {"TREBLE FREQ", Hertz};
    case 129: return {"CENTER", Ten}; case 132: return {"LFO GAIN", Ten}; case 133: return {"LFO RATE", RateNote, 35, 0, 35, 0}; case 134: return {"L/R OFFSET", Bipolar};
    case 142: return {"DAMP", Ten}; case 144: return {"PREDELAY", Millis}; case 145: return {"SIZE", Ten};
    default: break;
    }
    for (int k : kSourceRaw) if (i == k) return {"SOURCE", Source, 11, 0, 11, 0};
    if (i >= 197 && i <= 215) return {"AMOUNT", Bipolar};
    if (i >= 225 && i <= 240) return {"TARGET", Target, 32, 0, 27, 0};
    switch (i) {
    case 42: case 48: return {"CUTOFF", Ten}; case 43: case 49: return {"DRIVE", Ten}; case 45: case 51: return {"RESO", Ten};
    case 54: return {"CUTOFF A+B", Ten}; case 55: return {"KEYTRACK", Ten}; case 56: return {"RESO A+B", Ten};
    case 68: return {"VOLUME", Ten}; case 69: return {"MIX A", Ten}; case 70: return {"MIX B", Ten};
    case 138: return {"BEND", Int, 23, 0, 23, -1}; case 139: return {"POLYPHONY", Int, 16, 1, 16, 0}; default: return {"PORTAMENTO", PortaT};
    }
}
int stepOf(int i, const Field& f) { const int s = int(model.raw[i] * float(f.top) + 0.5f); return s < f.lo ? f.lo : s > f.hi ? f.hi : s; }
bool centered(const Field& f) { return f.f == Bipolar || f.f == Cents || (f.f == Int && f.zero > 0); }
void seconds(float s) {
    const int ms = int(s * 1000.f + 0.5f);
    if (ms < 1000) snprintf(buf, sizeof buf, "%d ms", ms); else snprintf(buf, sizeof buf, "%d.%02d s", ms / 1000, ms / 10 % 100);
}
void dRaw(const Rect& r, int i) {
    if (learnBox(r, midimap::ofRaw(i), field(i).name)) return;
    const Field f = field(i); const float v = model.raw[i];
    const bool b = (i >= 105 && i <= 128) || (i >= 4 && i < 8) || (i >= 48 && i < 54) || i == 70; const uint16_t c = b ? CYAN : AMBER;
    box(r, PANEL, LINE);
    const int tall = r.h > 80, y = r.y + (tall ? (r.h - 78) / 2 : 5);
    gfx_text(r.x + r.w / 2, y, 16, DIM, GFX_CENTER, 0, f.name);
    const int k = int(v * 1000.f + 0.5f), z = int(std::fabs(2.f * v - 1.f) * 1000.f + 0.5f); const char* sign = z == 0 ? "" : v < 0.5f ? "-" : "+";
    switch (f.f) {
    case Ten:     snprintf(buf, sizeof buf, "%d.%02d", k / 100, k % 100); break;
    case Int:     snprintf(buf, sizeof buf, f.zero > 0 && stepOf(i, f) != f.zero ? "%+d" : "%d", stepOf(i, f) - f.zero); break;
    case Bipolar: snprintf(buf, sizeof buf, "%s%d.%02d", sign, z / 100, z % 100); break;
    case Cents:   snprintf(buf, sizeof buf, "%s%d ct", sign, (z + 5) / 10); break;
    case Degrees: snprintf(buf, sizeof buf, "%d deg", int(v * 360.f + 0.5f)); break;
    case Percent: snprintf(buf, sizeof buf, "%d%%", int(v * 100.f + 0.5f)); break;
    case AttackT: seconds(mon::Envelope::attackTime(v)); break;
    case DecayT:  seconds(mon::Envelope::decayTime(v)); break;
    case PortaT:  if (v < 0.2f) strcpy(buf, "OFF"); else seconds(3.f * v * v * v * v * v); break;
    case Source:  strcpy(buf, kSrc[stepOf(i, f)]); break;
    case RateHz: {
        const float hz = 0.0416667f * std::exp(8.43555f * v); const int h = int(hz * 100.f + 0.5f);
        if (hz < 10.f) snprintf(buf, sizeof buf, "%d.%02d Hz", h / 100, h % 100); else snprintf(buf, sizeof buf, "%d Hz", (h + 50) / 100);
        break;
    }
    case RateNote: {                             // 8/1D, 8/1, 4/1D, 8/1T, 4/1 ... jak mon::lfoBeats
        const int n = stepOf(i, f) - 1;
        if (n < 0) { strcpy(buf, "8/1D"); break; }
        const int e = n / 3 + (n % 3 == 1); const char* m = n % 3 == 1 ? "D" : n % 3 == 2 ? "T" : "";
        if (e <= 3) snprintf(buf, sizeof buf, "%d/1%s", 8 >> e, m); else snprintf(buf, sizeof buf, "1/%d%s", 1 << (e - 3), m);
        break;
    }
    case EchoT: {
        if (!f.top) { seconds(model.patch.fx.*(i == 32 ? &mon::FxParams::dlSecL : &mon::FxParams::dlSecR)); break; }
        const int n = 15 - stepOf(i, f); snprintf(buf, sizeof buf, "1/%d%s", 2 << (n / 3 + (n % 3 == 1)), n % 3 == 1 ? "D" : n % 3 == 2 ? "T" : "");
        break;
    }
    case Hertz: {
        const mon::FxParams& x = model.patch.fx; const float hz = i == 19 ? x.chRateHz : i == 27 ? x.dlHighCutHz : i == 28 ? x.dlLowCutHz : i == 39 ? x.eqBassHz : x.eqTrebleHz;
        if (hz >= 1000.f) snprintf(buf, sizeof buf, "%d.%d kHz", int(hz / 1000.f), int(hz / 100.f) % 10); else if (hz >= 10.f) snprintf(buf, sizeof buf, "%d Hz", int(hz + 0.5f));
        else snprintf(buf, sizeof buf, "%d.%02d Hz", int(hz), int(hz * 100.f) % 100);
        break;
    }
    case Decibel: { const int d = int(std::fabs(i == 24 ? 30.f * v : 15.f * v) * 10.f + 0.5f); snprintf(buf, sizeof buf, "%s%d.%d dB", d == 0 ? "" : i == 24 ? "-" : "+", d / 10, d % 10); break; }
    case Ratio:   { const int d = int(model.patch.fx.cpRatio * 10.f + 0.5f); snprintf(buf, sizeof buf, "%d.%d:1", d / 10, d % 10); break; }
    case Millis:  {
        const mon::FxParams& x = model.patch.fx; const float m = i == 14 ? x.chDelayMs : i == 21 ? x.cpAttackMs : i == 23 ? x.cpReleaseMs : x.rvPredelayMs;
        if (m < 10.f) snprintf(buf, sizeof buf, "%d.%d ms", int(m), int(m * 10.f) % 10); else snprintf(buf, sizeof buf, "%d ms", int(m + 0.5f));
        break;
    }
    default:      strcpy(buf, kDst[stepOf(i, f)]); break;
    }
    { const int size = int(strlen(buf)) * 12 > r.w - 6 ? 16 : 24; gfx_text(r.x + r.w / 2, y + (tall ? 24 : 18) + (24 - size) / 2, size, C_WHITE, GFX_CENTER, 0, buf); }
    const int w = r.w - 16, h = tall ? 8 : 5, x = r.x + 8, by = tall ? y + 62 : r.y + r.h - 9;
    const float q = f.top ? float(stepOf(i, f) - f.lo) / float(f.hi - f.lo) : v; const int e = int(float(w) * (q < 0.f ? 0.f : q > 1.f ? 1.f : q));
    gfx_rect(x, by, w, h, LINE);
    if (!centered(f)) gfx_rect(x, by, e, h, c);
    else { const int m = w / 2; gfx_rect(x + (e < m ? e : m), by, (e < m ? m - e : e - m) + 2, h, c); }
}
// Wybor jednej z wartosci: arg = numer | wartosc << 8 | top << 16
constexpr int pickArg(int i, int v, int top) { return i | v << 8 | top << 16; }
int  picked(int i, int top) { return int(model.raw[i] * float(top) + 0.5f); }
uint16_t partColor(int i) { return (i >= 105 && i <= 128) || (i >= 48 && i < 54) ? CYAN : AMBER; }
// Podczas nauki cala grupa przyciskow to jedno pole: kolor mowi, czy wybrane (wypelnienie) i czy przypisane (ramka).
bool learnGroup(const Rect& r, int i, const char* t) {
    if (!model.learn) return false;
    const int g = midimap::ofRaw(i); const bool sel = model.learnSel == g;
    box(r, sel ? CYAN : BG, sel ? C_WHITE : midimap::map[g] ? CYAN : LINE); label(r, t, 16, sel ? BG : midimap::map[g] ? C_WHITE : DIM);
    return true;
}
void dPick(const Rect& r, int a) {
    const int i = a & 255, v = a >> 8 & 255, top = a >> 16; const bool on = picked(i, top) == v; const uint16_t c = partColor(i);
    static const char* const in[2][3] = {{"A", "A+B", "OFF"}, {"B", "A+B", "OFF"}};
    static const char* const dist[5] = {"OVERDRIVE", "FOLDBACK", "CLIP", "DECIMATE", "BITCRUSH"};
    const char* const t = i == 37 ? dist[v] : i == 46 || i == 52 ? kFilter[v] : i == 47 || i == 53 ? (v ? "12 dB" : "24 dB") : in[i == 50][v];
    if (learnGroup(r, i, t)) return;
    button(r, t, on, c, c == CYAN ? 0x1A2B : DARKA);
}
void dWave(const Rect& r, int a) {
    static const char* const lfo[11] = {"SINE", "SAW", "RAMP", "TRI", "PULSE", "HPULSE", "QPULSE", "TRISAW", "LORENZ", "S+H", "RANDOM"};
    enum { Fall = 8, Lorenz, Hold, Rand };
    static const uint8_t shape[11] = {0, Fall, 1, 2, 3, 4, 5, 6, Lorenz, Hold, Rand};
    const int i = a & 255, v = a >> 8 & 255, top = a >> 16, kind = top == 10 ? shape[v] : v; const bool on = picked(i, top) == v; const uint16_t c = on ? partColor(i) : DIM;
    if (learnGroup(r, i, top == 10 ? lfo[v] : kWave[v])) return;
    box(r, on ? (c == CYAN ? 0x1A2B : DARKA) : BG, on ? c : LINE);
    gfx_text(r.x + r.w / 2, r.y + r.h - 18, 16, c, GFX_CENTER, 0, top == 10 ? lfo[v] : kWave[v]);
    static const int8_t sine[16] = {0, 38, 71, 92, 100, 92, 71, 38, 0, -38, -71, -92, -100, -92, -71, -38};
    static const int8_t rnds[9] = {-20, 85, -70, 30, -95, 60, 10, -50, 90}, lorenz[17] = {10, 45, 70, 40, 65, 35, 75, 20, -60, -35, -70, -25, -80, 5, 60, 30, 55};
    const int w = r.w - 14 < 64 ? r.w - 14 : 64; constexpr int half = 9; int last = 0; uint32_t rnd = 77;
    for (int x = 0; x < w; ++x) {
        const int p = x * 200 / w; int y;                                    // p: 0..199 = dwa okresy po 100
        const int q = p % 100;
        switch (kind) {
        case Fall: y = 100 - 2 * q; break;
        case Hold: y = rnds[p / 25]; break;
        case Rand: y = rnds[p / 25] + (rnds[p / 25 + 1] - rnds[p / 25]) * (p % 25) / 25; break;
        case Lorenz: y = lorenz[p * 2 / 25] + (lorenz[p * 2 / 25 + 1] - lorenz[p * 2 / 25]) * (p * 2 % 25) / 25; break;
        case 0: y = sine[q * 16 / 100]; break;
        case 1: y = q < 50 ? 2 * q : 2 * q - 200; break;
        case 2: y = q < 25 ? 4 * q : q < 75 ? 200 - 4 * q : 4 * q - 400; break;
        case 3: y = q < 50 ? 100 : -100; break;
        case 4: y = q < 25 ? 100 : -100; break;
        case 5: y = q < 13 ? 100 : -100; break;
        case 6: y = q < 50 ? 100 - 2 * q : 2 * q - 200; break;
        default: rnd = rnd * 1103515245u + 12345u; y = int(rnd >> 16 & 255u) * 200 / 255 - 100; break;
        }
        const int cy = r.y + 13 - y * half / 100, prev = x ? last : cy, t = cy < prev ? cy : prev, b = cy < prev ? prev : cy;
        gfx_rect(r.x + (r.w - w) / 2 + x, t, 1, b - t + 2, c); last = cy;
    }
}
const char* toggleName(int i) {
    const int k = i >= 81 && i <= 128 ? (i - 81) % 12 : -1;
    return k == 7 ? "RETRIG" : k == 2 ? "INVERT" : i == 57 ? "WARM DRIVE" : i == 58 || i == 63 ? "FREE" : i == 18 ? "DUAL" : i == 29 ? "PING PONG" : i == 242 ? "2-POLE" : i == kSync ? "TEMPO SYNC" : i == 80 ? "MONO" : i == 47 || i == 53 ? "12/24 dB" : "PORTA";
}
void dToggle(const Rect& r, int i) {
    if (learnBox(r, midimap::ofRaw(i))) return;
    const bool on = model.raw[i] >= 0.5f;
    button(r, i == kSync && !on ? "SYNC OFF" : i == 80 && !on ? "POLY" : i == 140 ? (on ? "PORTA: ZAWSZE" : "PORTA: LEGATO") : toggleName(i), on, partColor(i), DARKA);
}
void targetName(int t, char* out, size_t size, bool full) {
    if (t < midimap::Count) { snprintf(out, size, "%s", kTarget[t]); return; }
    const int i = t - midimap::Raw, top = midimap::rawPick(i);
    const char* n = midimap::rawToggle(i) ? toggleName(i) : !top ? field(i).name : i == 44 || i == 50 ? "INPUT" : i == 46 || i == 52 || i == 37 ? "TYPE" : "WAVE";
    static const char* const osc[4] = {"OSC A1 ", "OSC A2 ", "OSC B1 ", "OSC B2 "}; static const char* const env[4] = {"AMP A ", "AMP B ", "MOD 1 ", "MOD 2 "};
    const char* p = "";
    char num[8];
    if (i >= 81 && i <= 128) p = osc[(i - 81) / 12];
    else if (i < 8) p = env[i / 4];
    else if (i >= 71 && i < 79) p = env[2 + (i - 71) / 4];
    else if (i >= 42 && i < 54) p = i < 48 ? "FILTER A " : "FILTER B ";
    else if (i >= 58 && i < 68) p = i < 63 ? "LFO1 " : "LFO2 ";
    else if (i >= 197 && i <= 240) {                                                     // numer miejsca w macierzy: ENV 1-4, LFO 5-8, MOD 9-16
        int k = i >= 225 ? i - 225 : -1;
        for (int m = 0; m < 16; ++m) if (kAmountRaw[m] == i) k = m;
        for (int m = 0; m < 4; ++m) if (kSourceRaw[m] == i) k = 8 + 2 * m;
        snprintf(num, sizeof num, "M%d ", k + 1); p = num;
    } else if (i == 18) p = "CHORUS ";
    else if (i == 29) p = "DELAY ";
    else if (i == 242) p = "EQ ";
    else for (const FxPage& f : kFx) for (int k = 0; k < f.count; ++k) if (f.at[k] == i) p = f.name;
    const bool gap = p[0] && p[strlen(p) - 1] != ' ';
    snprintf(out, size, "%s%s%s", full ? p : "", full && gap ? " " : "", n);
}
void dTab(const Rect& r, int i) { static const char* const t[kTabs] = {"OSC", "FILTER", "ENV", "LFO", "MOD", "FX", "VOICE"}; const bool on = model.editTab == i; box(r, on ? 0x2987 : BG, on ? DIM : LINE); label(r, t[i], 16, on ? C_WHITE : DIM); }
void dInit(const Rect& r, int) { box(r, model.initAsk ? 0x4000 : PANEL, model.initAsk ? RED : LINE); label(r, model.initAsk ? "SKASOWAĆ ZMIANY?" : "INIT", 16, model.initAsk ? RED : TEXT); }
void dOscSel(const Rect& r, int i) {
    static const char* const n[4] = {"A1", "A2", "B1", "B2"};
    const mon::OscParams& o = model.patch.osc[i]; const bool sel = model.editOsc == i; const uint16_t c = i < 2 ? AMBER : CYAN;
    box(r, sel ? (i < 2 ? DARKA : 0x1A2B) : BG, sel ? c : LINE);
    gfx_text(r.x + 10, r.y + 9, 24, sel ? c : DIM, GFX_LEFT, 0, n[i]);
    if (o.voices) snprintf(buf, sizeof buf, "%s x%d", kWave[int(o.wave)], o.voices); else strcpy(buf, "OFF");
    gfx_text(r.x + 50, r.y + 14, 16, o.voices ? TEXT : OFF, GFX_LEFT, 0, buf);
}
void dLfoSel(const Rect& r, int i) { button(r, i ? "LFO 2" : "LFO 1", model.editLfo == i, AMBER, DARKA); }
void dFxSel(const Rect& r, int i) {
    const bool on = engine::sw(model.patch, kFx[i].sw), sel = model.editFx == i;
    box(r, sel ? DARKA : BG, sel ? AMBER : LINE); label({int16_t(r.x + 8), r.y, int16_t(r.w - 8), r.h}, kFx[i].name, 16, sel ? AMBER : on ? TEXT : DIM);
    gfx_rect(r.x + 8, r.y + r.h / 2 - 4, 8, 8, on ? GREEN : LINE);
}
void dFxOn(const Rect& r, int i) { if (learnBox(r, midimap::Switches + kFx[i].sw)) return; const bool on = engine::sw(model.patch, kFx[i].sw); snprintf(buf, sizeof buf, "%s %s", kFx[i].name, on ? "ON" : "OFF"); button(r, buf, on, GREEN, DARKG); }
const char* const kEnv[4] = {"AMP A", "AMP B", "MOD 1", "MOD 2"};
const int kEnvRaw[4] = {0, 4, 71, 75};
void dEnvSel(const Rect& r, int i) { button(r, kEnv[i], model.editEnv == i, i == 1 ? CYAN : AMBER, i == 1 ? 0x1A2B : DARKA); }
void dEnv(const Rect& r, int i) {                // szerokosc odcinka = pokretlo, ksztalt jak w silniku
    const float* e = model.raw + kEnvRaw[i]; const uint16_t c = i == 1 ? CYAN : AMBER;
    box(r, BG, LINE);
    const int full = r.w - 16, a = int(e[0] * float(full) * 0.28f) + 2, d = int(e[1] * float(full) * 0.28f) + 2, rel = int(e[2] * float(full) * 0.28f) + 2, hold = full - a - d - rel;
    const int bottom = r.y + r.h - 6, high = r.h - 16; int last = bottom;
    for (int x = 0; x < a + d + hold + rel; ++x) {
        float v;
        if (x < a) { const float q = 1.f - float(x) / float(a); v = 1.f - q * q; }
        else if (x < a + d) { const float q = 1.f - float(x - a) / float(d); v = e[3] + (1.f - e[3]) * q * q * q; }
        else if (x < a + d + hold) v = e[3];
        else { const float q = 1.f - float(x - a - d - hold) / float(rel); v = e[3] * q * q * q; }
        const int y = bottom - int(v * float(high)), t = y < last ? y : last, b = y < last ? last : y;
        gfx_rect(r.x + 8 + x, y, 1, bottom - y, i == 1 ? 0x1A2B : DARKA); gfx_rect(r.x + 8 + x, t, 1, b - t + 2, c); last = y;
    }
}
void dFilterHead(const Rect& r, int i) {
    const bool on = model.patch.filter[i].type != mon::FilterType::Bypass; const uint16_t c = i ? CYAN : AMBER;
    gfx_rect(r.x, r.y, r.w, r.h, BG);
    gfx_text(r.x + 4, r.y + 1, 16, c, GFX_LEFT, 0, i ? "FILTER B" : "FILTER A");
    const int hz = int(mon::StereoFilter::cutoffHz(model.patch.cutoff[i], model.patch.ctlCutoff, model.patch.keyTrack, 60.f, 0.f));
    if (!on) strcpy(buf, "wejście:"); else if (hz >= 1000) snprintf(buf, sizeof buf, "C4 %d.%dk", hz / 1000 > 22 ? 22 : hz / 1000, hz / 100 % 10); else snprintf(buf, sizeof buf, "C4 %d Hz", hz);
    gfx_text(r.x + 4, r.y + 18, 16, DIM, GFX_LEFT, 0, buf);
}
Rect tabR(int i) { return {int16_t(76 + i * 80), 62, 76, 34}; }
constexpr Rect kInit{640, 62, 160, 34};
template <class A> void buildEdit(A add) {
    for (int i = 0; i < kTabs; ++i) add(tabR(i), dTab, i);
    add(kInit, dInit, 0);
    auto cell = [](int i, int n, int y, int h) { const int p = 728 / n; return Rect{int16_t(76 + i * p), int16_t(y), int16_t(p - 4), int16_t(h)}; };
    switch (model.editTab) {
    case kTabOsc: {
        const int o = 81 + 12 * model.editOsc;
        static const uint8_t at[9] = {9, 10, 4, 3, 1, 0, 8, 5, 6};
        for (int i = 0; i < 4; ++i) add(cell(i, 4, 100, 42), dOscSel, i);
        for (int i = 0; i < 8; ++i) add(cell(i, 8, 146, 48), dWave, pickArg(o + 11, i, 7));
        for (int i = 0; i < 9; ++i) add(cell(i % 5, 5, 198 + i / 5 * 97, 93), dRaw, o + at[i]);
        Rect r = cell(4, 5, 295, 45); add(r, dToggle, o + 7); r.y = 343; add(r, dToggle, o + 2);
        break;
    }
    case kTabFilter:
        for (int f = 0; f < 2; ++f) {
            const int q = 42 + 6 * f; const int16_t x = int16_t(76 + f * 364);
            add({x, 102, 104, 36}, dFilterHead, f);
            for (int i = 0; i < 3; ++i) add({int16_t(x + 108 + i * 84), 100, 80, 40}, dPick, pickArg(q + 2, i, 2));
            for (int i = 0; i < 4; ++i) add({int16_t(x + i * 72), 144, 68, 42}, dPick, pickArg(q + 4, i, 3));
            add({int16_t(x + 288), 144, 72, 42}, dPick, pickArg(q + 5, model.raw[q + 5] >= 0.5f, 1));
            static const uint8_t at[3] = {0, 3, 1};
            for (int i = 0; i < 3; ++i) add({int16_t(x + i * 121), 190, 118, 98}, dRaw, q + at[i]);
        }
        for (int i = 0; i < 3; ++i) add(cell(i, 4, 294, 94), dRaw, i == 0 ? 54 : i == 1 ? 56 : 55);
        add(cell(3, 4, 294, 94), dToggle, 57);
        break;
    case kTabEnv: {
        const int e = model.editEnv, q = kEnvRaw[e]; const bool mod = e >= 2;
        for (int i = 0; i < 4; ++i) add(cell(i, 4, 100, 42), dEnvSel, i);
        add({76, 146, int16_t(mod ? 360 : 724), 144}, dEnv, e);
        if (mod) for (int i = 0; i < 2; ++i) { const int s = 2 * (e - 2) + i; add(cell(2, 4, 146 + i * 74, 70), dRaw, 225 + s); add(cell(3, 4, 146 + i * 74, 70), dRaw, 197 + s); }
        static const uint8_t at[4] = {0, 1, 3, 2};
        for (int i = 0; i < 4; ++i) add(cell(i, 4, 295, 93), dRaw, q + at[i]);
        break;
    }
    case kTabLfo: {
        const int l = model.editLfo, q = 58 + 5 * l;
        for (int i = 0; i < 2; ++i) add(cell(i, 4, 100, 42), dLfoSel, i);
        add(cell(2, 4, 100, 42), dToggle, q); add(cell(3, 4, 100, 42), dToggle, kSync);
        for (int i = 0; i < 11; ++i) add(cell(i, 11, 146, 48), dWave, pickArg(q + 4, i, 10));
        add(cell(0, 3, 198, 93), dRaw, q + 3); add(cell(1, 3, 198, 93), dRaw, q + 1); add(cell(2, 3, 198, 93), dRaw, q + 2);
        for (int i = 0; i < 2; ++i) { const int m = 4 + 2 * l + i; add(cell(2 * i, 4, 295, 93), dRaw, 225 + m); add(cell(2 * i + 1, 4, 295, 93), dRaw, kAmountRaw[m]); }
        break;
    }
    case kTabMod:
        for (int k = 0; k < 4; ++k) {
            const int y = 100 + k * 73; add(cell(0, 5, y, 69), dRaw, kSourceRaw[k]);
            for (int i = 0; i < 2; ++i) { const int m = 8 + 2 * k + i; add(cell(1 + 2 * i, 5, y, 69), dRaw, 225 + m); add(cell(2 + 2 * i, 5, y, 69), dRaw, kAmountRaw[m]); }
        }
        break;
    case kTabFx: {
        const int x = model.editFx; const FxPage& p = kFx[x];
        for (int i = 0; i < 7; ++i) add(cell(i, 7, 100, 42), dFxSel, i);
        add(cell(0, 4, 146, 48), dFxOn, x);
        if (x == 0) for (int i = 0; i < 5; ++i) add({int16_t(258 + i * 109), 146, 105, 48}, dPick, pickArg(37, i, 4));
        if (x == 2) add(cell(1, 4, 146, 48), dToggle, 18);
        if (x == 3) add(cell(1, 4, 146, 48), dToggle, 242);
        if (x == 4) { add(cell(1, 4, 146, 48), dToggle, 29); add(cell(2, 4, 146, 48), dToggle, kSync); }
        const int first = p.count > 5 ? (p.count + 1) / 2 : p.count, cols = first < 4 ? (first == 2 ? 2 : 3) : first;
        for (int i = 0; i < p.count; ++i) add(cell(i < first ? i : i - first, cols, i < first ? 198 : 295, 93), dRaw, p.at[i]);
        break;
    }
    default: {
        static const uint8_t at[6] = {69, 70, 68, 139, 138, 141};
        for (int i = 0; i < 6; ++i) add(cell(i % 3, 3, 100 + i / 3 * 118, 114), dRaw, at[i]);
        add(cell(0, 2, 338, 50), dToggle, 80); add(cell(1, 2, 338, 50), dToggle, 140);
        break;
    }
    }
}
// ---- MIDI learn: pole pod palcem ----
int learnTarget(int x, int y);

constexpr Rect kPrev{0, 0, 60, 56}, kName{62, 0, 296, 56}, kNameShort{62, 0, 252, 56}, kStar{314, 0, 44, 56}, kSave{360, 0, 60, 56}, kLearn{422, 0, 60, 56}, kNext{484, 0, 60, 56};
Rect navR(int i)    { return {0, int16_t(64 + i * 60), 70, 56}; }
Rect oscR(int i)    { return {int16_t(76 + (i % 2) * 180), int16_t(62 + (i / 2) * 74), 176, 72}; }
Rect filterR(int i) { return {436, int16_t(62 + i * 74), 184, 72}; }
Rect paramR(int i)  { return {int16_t(76 + i * 90), 326, 88, 60}; }
Rect switchR(int i) { return {int16_t(76 + i * 90), 284, 88, 38}; }
Rect rowR(int i)    { return {int16_t(76 + (i / kRows) * 364), int16_t(110 + (i % kRows) * 37), 358, 35}; }
Rect bankR(int i)   { return {int16_t(76 + i * 104), 62, 100, 44}; }

int build(Widget* w) {
    int n = 0;
    auto add = [&](Rect r, Draw d, int a) { w[n++] = {r, d, a}; };
    add(kPrev, dArrow, -1); if (model.learn) add(kName, dName, 0); else { add(kNameShort, dName, 0); add(kStar, dStar, 0); }
    add(kSave, dSave, 0); add(kLearn, dLearnBtn, 0); add(kNext, dArrow, 1); add({548, 0, 110, 56}, dTempo, 0); add({662, 0, 138, 56}, dCpu, 0);
    for (int i = 0; i < kNavs; ++i) add(navR(i), dNav, i);
    if (model.page == 0) {
        for (int i = 0; i < 4; ++i) add(oscR(i), dOsc, i);
        for (int i = 0; i < 2; ++i) add(filterR(i), dFilter, i);
        add(kMain, dMain, 0); add(kFavOnly, dFavOnly, 0);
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
    } else if (model.page == kPageEdit) {
        buildEdit(add);
        add({kKeysX, kKeysY, kWhite * kKeyW, kKeysH}, dKeys, 0);
        add({752, kKeysY, 48, 42}, dOctave, 1); add({752, kKeysY + 46, 48, 42}, dOctave, -1);
    } else if (model.page == kPageSave) {
        add(kField, dField, 0); add(kSlotDn, dSlotArrow, -1); add(kSlot, dSlot, 0); add(kSlotUp, dSlotArrow, 1);
        for (int i = 0; i < 40; ++i) add(charR(i), dChar, i);
        add(kShift, dEditKey, 0); add(kSpace, dEditKey, 1); add(kDel, dEditKey, 2); add(kClear, dEditKey, 3); add(kCancel, dCancel, 0); add(kStore, dStore, 0);
    } else if (model.page == kPageMidi) {
        add({76, 62, 724, 34}, dMidiHead, 0);
        for (int i = 0; i < 2; ++i) add({76, int16_t(144 + i * 24), 724, 24}, dUsbDevice, i);
        for (int i = 0; i < 17; ++i) add(listenR(i), dListen, i);
        for (int i = 0; i < kLogRows; ++i) add({76, int16_t(200 + i * 24), 724, 24}, dMidiRow, i);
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
        if (kFavOnly.in(x, y)) return FavOnly;
    } else if (model.page == kPageArp) {
        for (int i = 0; i < 8; ++i) if (knobR(i).in(x, y)) return ArpKnobs + i;
        if (kArpOn.in(x, y)) return Switches + engine::SwArp;
        if (kLatch.in(x, y)) return Latch;
    } else if (model.page == kPageEdit) {
        int t = -1;
        buildEdit([&](Rect r, Draw d, int a) {
            if (!r.in(x, y)) return;
            if (d == dRaw || d == dToggle || d == dPick || d == dWave) t = ofRaw(a & 255);
            else if (d == dFxOn) t = Switches + kFx[a].sw;
        });
        return t;
    }
    return -1;
}
bool keysDown(int k, int x, int y) {             // klawiatura i oktawa na dole ekranu
    if (y < kKeysY) return false;
    if (x >= 752) { const int o = model.octave + (y < kKeysY + 44 ? 12 : -12); if (o >= 12 && o <= 96) model.octave = o; return true; }
    const int n = keyAt(x, y);
    if (n >= 0) { fingers[k].zone = 2; keyDown[k] = n; engine::push(Ev::NoteOn, uint8_t(n), 100.f); }
    return true;
}
void editDown(Finger& f, int x, int y) {
    static uint32_t tapMs; static int tapAt = -1;
    const bool ask = model.initAsk; model.initAsk = false;
    if (kInit.in(x, y)) { if (model.edited && !ask) model.initAsk = true; else initPatch(); return; }
    for (int i = 0; i < kTabs; ++i) if (tabR(i).in(x, y)) { model.editTab = i; return; }
    buildEdit([&](Rect r, Draw d, int a) {
        if (f.zone == -1 || !r.in(x, y)) return;
        const int i = a & 255;
        if (d == dRaw) {
            f.zone = 8; f.arg = a; f.v0 = model.raw[a]; const Field t = field(a);
            if (tapAt == a && nowMs() - tapMs < 350u && centered(t)) { editRaw(a, 0.5f); f.zone = -1; tapAt = -1; }     // dwa dotkniecia = zero
            else { tapAt = a; tapMs = nowMs(); }
            if (t.top && f.zone == 8) f.v0 = float(stepOf(a, t)) / float(t.top);
            return;
        }
        f.zone = -1; tapAt = -1;
        if (d == dPick || d == dWave) {
            const int top = a >> 16; int v = a >> 8 & 255;
            if (top == 1) v ^= 1;                 // nachylenie: jeden przycisk
            if (picked(i, top) != v) editRaw(i, float(v) / float(top));
        } else if (d == dToggle) editRaw(i, model.raw[i] >= 0.5f ? 0.f : 1.f);
        else if (d == dOscSel) model.editOsc = a;
        else if (d == dEnvSel) model.editEnv = a;
        else if (d == dFxSel) model.editFx = a;
        else if (d == dFxOn) editSwitch(kFx[a].sw, !engine::sw(model.patch, kFx[a].sw));
        else if (d == dLfoSel) model.editLfo = a;
    });
}
void down(int k, int x, int y) {                 // zone: 1 = pokretlo, 2 = klawisz, 3 = main out
    Finger& f = fingers[k]; f = {true, 0, 0, x, y, 0.f, x, y}; keyDown[k] = -1;
    if (kLearn.in(x, y)) { setLearn(!model.learn); if (model.learn && model.page != kPageArp && model.page != kPageEdit) model.page = kPagePlay; return; }
    if (model.learn) {
        const int t = learnTarget(x, y);
        if (t >= 0) {                             // drugie dotkniecie wybranego pola usuwa przypisanie
            if (t == model.learnSel) { midimap::assign(t, 0); model.learnSel = -1; }
            else { model.learnSel = -1; model.learnDone = false; model.learnSel = t; }
            return;
        }
        const bool keys = (model.page == kPagePlay || model.page == kPageEdit) && y >= kKeysY, nav = x < 70 && y >= 64;
        if (!keys && !nav) {                      // na EDIT nadal zmienia sie zakladki, oscylator, obwiednie, LFO i efekt
            if (model.page == kPageEdit && y >= 60 && !kInit.in(x, y)) editDown(f, x, y);
            return;
        }
    }
    if (model.page == kPageSave && y < 60) return;       // podczas zapisu brzmienie sie nie zmienia
    if (kStar.in(x, y)) { toggleFavorite(model.program); return; }
    if (kSave.in(x, y)) { openSave(-1); return; }
    if (kPrev.in(x, y)) { stepProgram(-1); return; }
    if (kNext.in(x, y)) { stepProgram(1); return; }
    for (int i = 0; i < kNavs; ++i) if (navR(i).in(x, y)) {
        if (kNav[i].page < 0) engine::push(Ev::Panic); else { { model.page = kNav[i].page; if (model.page == kPageBank && model.program >= 0) model.bankPage = pageOf(model.program); } }
        return;
    }
    if (model.page == kPageSave) { saveDown(x, y); return; }
    if (model.page == kPageMidi) { for (int i = 0; i < 17; ++i) if (listenR(i).in(x, y)) setListen(i); return; }
    if (model.page == kPageEdit) { if (!keysDown(k, x, y)) editDown(f, x, y); return; }
    if (model.page == 0) {
        for (int i = 0; i < 4; ++i) if (oscR(i).in(x, y)) { model.page = kPageEdit; model.editTab = kTabOsc; model.editOsc = i; return; }
        for (int i = 0; i < 2; ++i) if (filterR(i).in(x, y)) { model.page = kPageEdit; model.editTab = kTabFilter; return; }
        if (y >= 210 && y < 280 && x >= 76) { model.page = kPageArp; return; }      // dotkniecie panelu arpeggiatora
        if (kFavOnly.in(x, y)) { setFavOnly(!model.favOnly); return; }
        if (kMain.in(x, y)) { f.zone = 3; f.v0 = float(model.mainDb); return; }
        for (int i = 0; i < 8; ++i) {
            if (switchR(i).in(x, y)) { editSwitch(i, !engine::sw(model.patch, i)); return; }
            if (paramR(i).in(x, y)) { f.zone = 1; f.arg = i; f.v0 = engine::param(model.patch, i); return; }
        }
        (void)keysDown(k, x, y);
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
            if (programUsed(n) && x >= rowR(i).x + rowR(i).w - 46) toggleFavorite(n);
            else if (programUsed(n)) selectProgram(n); else if (n >= kUserBase) openSave(n - kUserBase);    // wolne miejsce: zapisz tu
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
    } else if (f.zone == 8) {                     // EDIT: skokowe co najmniej 10 pikseli na krok
        const Field t = field(f.arg); const float d = float((f.y0 - y) + (x - f.x0));
        if (t.top) {
            const float px = t.top > 25 ? 10.f : 250.f / float(t.top); int s = int(f.v0 * float(t.top) + d / px + 100.5f) - 100;
            s = s < t.lo ? t.lo : s > t.hi ? t.hi : s;
            if (s != stepOf(f.arg, t)) editRaw(f.arg, float(s) / float(t.top));
        } else {
            float v = f.v0 + d / 250.f; v = v < 0.f ? 0.f : v > 1.f ? 1.f : v;
            if (v != model.raw[f.arg]) editRaw(f.arg, v);
        }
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

float rawFromMidi(int i, uint8_t v) {
    if (const int top = midimap::rawPick(i)) return float((int(v) * top + 63) / 127) / float(top);
    const Field f = field(i);
    if (f.top) return float(f.lo + (int(v) * (f.hi - f.lo) + 63) / 127) / float(f.top);
    if (centered(f)) return v < 64 ? float(v) / 128.f : 0.5f + float(v - 64) / 126.f;       // 64 to dokladnie srodek
    return float(v) / 127.f;
}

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
    // BANK zawsze otwiera sie na stronie grajacego brzmienia i idzie za nim. PREV/NEXT przegladaja, nie zmieniajac brzmienia.
    static int lastPage = -1, lastProgram = -1;
    if (model.page == kPageBank && model.program >= 0 && (lastPage != kPageBank || lastProgram != model.program)) model.bankPage = pageOf(model.program);
    lastPage = model.page; lastProgram = model.program;
    uint16_t* fb = board_fb();
    if (!fb) return;
    int s = fbs[0] == fb ? 0 : fbs[1] == fb ? 1 : !fbs[0] ? 0 : 1;
    if (fbs[s] != fb) { fbs[s] = fb; seenPage[s] = -1; }
    bool any = false;
    const int key = (model.learn ? 1000 : 0) + (model.page != kPageEdit ? model.page : 100 + model.editTab * 2 + (model.editTab == kTabEnv && model.editEnv >= 2) + (model.editTab == kTabFx ? 100 + model.editFx : 0));
    if (seenPage[s] != key) {
        gfx_begin(fb, 0, 0, 800, 480); gfx_rect(0, 0, 800, 480, BG);
        for (uint32_t& h : seen[s]) h = 0;
        seenPage[s] = key; any = true;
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
