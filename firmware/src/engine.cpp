#include "engine.h"
#include "audio.h"
#include "board.h"
#include "main.h"
#include "mon/synth.h"
#include <cmath>
#include <new>

using namespace mon;

namespace {
#define DTCM __attribute__((section(".dtcm")))
alignas(8) DTCM uint8_t synthMem[sizeof(Synth)];           // stan glosow w najszybszej pamieci
alignas(32) uint8_t tableMem[sizeof(WaveTables)];
alignas(32) uint8_t fastMem[sizeof(FxFast)];
DTCM float bufL[AUDIO_BLOCK];
DTCM float bufR[AUDIO_BLOCK];
float outL[AUDIO_BLOCK], outR[AUDIO_BLOCK];                 // poprzedni blok, czeka na ogranicznik
Synth* syn;
WaveTables* tables;

struct Msg { engine::Ev e; uint8_t a; float v; };
constexpr uint32_t kQueue = 256;
Msg q[kQueue];
volatile uint32_t qw, qr;

Patch staged;
volatile bool stagedFull;
bool held[128], sustained[128], pedal;
uint32_t block, onBlock[128];               // w ktorym bloku zaczela sie nuta
float volume = 0.7f;
volatile float vLoad, vPeak, vGain = 1.f;
volatile int vVoices, vLimit = 16;
float calm;
engine::Bench result;

inline uint32_t cycles() { return DWT->CYCCNT; }

void noteOff(int n) {
    if (pedal) { sustained[n] = true; return; }
    held[n] = false; syn->noteOff(n);
}

void handle(const Msg& m) {
    using engine::Ev;
    switch (m.e) {
    case Ev::NoteOn:
        if (held[m.a]) syn->noteOff(m.a);
        held[m.a] = true; sustained[m.a] = false; onBlock[m.a] = block;
        syn->noteOn(m.a, int(m.v));
        break;
    case Ev::NoteOff:                                      // nuta trwa co najmniej jeden blok
        if (held[m.a] && onBlock[m.a] == block) engine::push(Ev::NoteOff, m.a);
        else if (held[m.a]) noteOff(m.a);
        break;
    case Ev::Bend:    syn->controllers.bend = m.v; break;
    case Ev::Mod:     syn->controllers.modWheel = m.v; break;
    case Ev::Touch:   syn->controllers.aftertouch = m.v; break;
    case Ev::Sustain:
        pedal = m.a != 0;
        if (!pedal) for (int i = 0; i < 128; ++i) if (sustained[i]) { sustained[i] = false; held[i] = false; syn->noteOff(i); }
        break;
    case Ev::Tempo:   syn->setTempo(m.v); break;
    case Ev::Param:
        if (m.a == engine::Volume) { volume = m.v; break; }
        engine::setParam(syn->live(), m.a, m.v);
        if (m.a >= engine::Attack && m.a <= engine::Release) syn->applyVoices(false); else syn->applyLive();
        break;
    case Ev::Switch:
        if (m.a == engine::SwArp) {                       // przelaczenie arpeggiatora: bez wiszacych nut
            syn->allNotesOff();
            for (bool& h : held) h = false;
        }
        engine::setSw(syn->live(), m.a, m.v > 0.5f); syn->applyLive();
        break;
    case Ev::Load:
        syn->setVoiceLimit(Synth::kVoices); vLimit = Synth::kVoices;
        syn->setPatch(staged);
        for (bool& h : held) h = false;
        stagedFull = false;
        break;
    case Ev::Clock:
        switch (m.a) {
        case engine::Pulse:    syn->clockPulse(); break;
        case engine::Start:    syn->clock.start(); break;
        case engine::Continue: syn->clock.resume(); break;
        case engine::Stop:     syn->clock.stop(); break;
        case engine::Lost:     syn->clock.lost(); break;
        case engine::Locate:   syn->clock.locate(int(m.v)); break;
        default: break;
        }
        break;
    case Ev::Arp:     engine::setArp(syn->live(), m.a, m.v); syn->applyArp(); break;
    case Ev::ArpStep: engine::setStep(syn->live(), m.a, m.v); syn->applyArp(); break;
    case Ev::Raw: {
        const Edit e = setRaw(syn->live(), m.a, m.v);
        if (e == Edit::Smooth || e == Edit::Jump) syn->applyVoices(e == Edit::Jump);
        else if (e == Edit::Sync) syn->applyLive();
        else if (e == Edit::Reset) { syn->allNotesOff(); for (bool& h : held) h = false; }
        break;
    }
    case Ev::Panic:
        syn->allNotesOff();
        for (int i = 0; i < 128; ++i) held[i] = sustained[i] = false;
        pedal = false;
        break;
    }
}

// Najkrotszy z wielu przebiegow, na probke.
template <class F> float measure(F&& f) {
    uint32_t best = 0xFFFFFFFFu;
    for (int i = 0; i < 60; ++i) { const uint32_t t = cycles(); f(); const uint32_t d = cycles() - t; if (d < best) best = d; }
    return float(best) / 32.f;
}

void runBench(FxFast* fast, FxSlow* slow) {
    static UnisonOsc o[4]; static StereoFilter f[2]; static Effects fx;
    for (int i = 0; i < 4; ++i) o[i].init(tables, AUDIO_FS, 77u + uint32_t(i));
    for (auto& x : f) x.init(AUDIO_FS);
    auto voices = [](UnisonOsc& x, int v, float hz) { OscParams p; p.voices = uint8_t(v); p.detune = 0.4f; x.setParams(p); x.setFrequency(hz); x.noteOn(); };
    auto osc = [&](int v) { voices(o[0], v, 220.f); return measure([] { o[0].render(bufL, bufR, 32); }); };
    for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) bufL[i] = bufR[i] = 0.f;
    result.osc1 = osc(1); result.osc2 = osc(2); result.osc8 = osc(8);
    for (float& x : bufL) x = 0.1f;
    FilterParams fp; fp.cutoffHz = 2000.f; fp.resonance = 0.4f; fp.drive = 0.3f;
    for (auto& x : f) x.set(fp);
    result.filter = measure([] { f[0].process(bufL, bufR, 32); });
    for (int i = 0; i < 4; ++i) voices(o[i], 8, 110.f * float(i + 1));
    result.heavyNote = measure([] {
        for (int p = 0; p < 2; ++p) {
            for (int i = 0; i < 32; ++i) bufL[i] = bufR[i] = 0.f;
            o[2 * p].render(bufL, bufR, 32); o[2 * p + 1].render(bufL, bufR, 32); f[p].process(bufL, bufR, 32);
        }
    });
    FxParams xp; xp.dist = xp.phaser = xp.chorus = xp.eq = xp.delay = xp.reverb = xp.comp = true; xp.dlSmear = 0.3f; xp.cpRatio = 3.f; xp.cpThresholdDb = -10.f;
    fx.init(fast, slow, AUDIO_FS); fx.set(xp);
    result.fxAll = measure([] { fx.process(bufL, bufR, 32); });
}
} // namespace

namespace engine {

void init() {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55u;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    FPU->FPDSCR |= FPU_FPDSCR_FZ_Msk;                      // liczby zdenormalizowane = 0, takze w przerwaniach
    __set_FPSCR(__get_FPSCR() | FPU_FPDSCR_FZ_Msk);

    const uint32_t t0 = cycles();
    tables = new (tableMem) WaveTables; tables->build();
    result.tableMs = float(cycles() - t0) / (float(SystemCoreClock) / 1000.f);
    auto* fast = reinterpret_cast<FxFast*>(fastMem);
    auto* slow = static_cast<FxSlow*>(board_psram());
    runBench(fast, slow);
    syn = new (synthMem) Synth;
    syn->init(tables, fast, slow, AUDIO_FS);
    syn->setTempo(120.f);
}

void push(Ev e, uint8_t a, float v) {
    const uint32_t m = __get_PRIMASK(); __disable_irq();   // dwa zrodla: petla glowna i UART
    if (qw - qr < kQueue) { q[qw % kQueue] = {e, a, v}; __DMB(); ++qw; }
    __set_PRIMASK(m);
}

bool load(const Patch& p) {
    if (stagedFull) return false;
    staged = p; __DMB(); stagedFull = true;
    push(Ev::Load);
    return true;
}

Stats stats() {
    Stats s{vLoad, vPeak, vGain, vVoices, vLimit, audio_underruns()};
    vPeak = 0.f; vGain = 1.f;
    return s;
}
const Bench& bench() { return result; }

float param(const Patch& p, int i) {
    switch (i) {
    case Cutoff:    return p.ctlCutoff;
    case Reso:      return p.ctlReso;
    case Attack:    return p.amp[0].a;
    case Decay:     return p.amp[0].d;
    case Release:   return p.amp[0].r;
    case LfoGain:   return p.lfo[0].gain;
    case DelayWet:  return p.fx.dlWet;
    case ReverbWet: return p.fx.rvWet;
    default:        return 0.f;
    }
}
void setParam(Patch& p, int i, float v) {
    switch (i) {
    case Cutoff:    p.ctlCutoff = v; break;
    case Reso:      p.ctlReso = v; break;
    case Attack:    p.amp[0].a = p.amp[1].a = v; break;
    case Decay:     p.amp[0].d = p.amp[1].d = v; break;
    case Release:   p.amp[0].r = p.amp[1].r = v; break;
    case LfoGain:   p.lfo[0].gain = v; break;
    case DelayWet:  p.fx.dlWet = v; break;
    case ReverbWet: p.fx.rvWet = v; break;
    default: break;
    }
}
static bool* swPtr(Patch& p, int i) {
    bool* t[SwitchCount] = {&p.arpOn, &p.fx.dist, &p.fx.phaser, &p.fx.chorus, &p.fx.eq, &p.fx.delay, &p.fx.reverb, &p.fx.comp};
    return t[i];
}
bool sw(const Patch& p, int i) { return *swPtr(const_cast<Patch&>(p), i); }
void setSw(Patch& p, int i, bool on) { *swPtr(p, i) = on; }

int arpStep() { return syn->arpStep(); }

} // namespace engine

// Ogranicznik z wyprzedzeniem jednego bloku (1.3 ms): wzmocnienie schodzi, zanim nadejdzie szczyt,
// wiec nic nie jest obcinane ani znieksztalcane. Powrot w ok. 0.1 s.
static void limiter(int16_t* lr) {
    static float need = 1.f, gain = 1.f;
    const float g = volume;
    float peak = 0.f;
    for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
        const float a = std::fabs(bufL[i] *= g), b = std::fabs(bufR[i] *= g);
        if (a > peak) peak = a;
        if (b > peak) peak = b;
    }
    const float needNew = peak > 0.97f ? 0.97f / peak : 1.f;
    float end = gain + 0.013f * (1.f - gain);
    if (need < end) end = need;
    if (needNew < end) end = needNew;
    const float step = (end - gain) / float(AUDIO_BLOCK);
    float x = gain;
    for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
        x += step;
        lr[2u * i] = int16_t(outL[i] * x * 32700.f); lr[2u * i + 1u] = int16_t(outR[i] * x * 32700.f);
        outL[i] = bufL[i]; outR[i] = bufR[i];
    }
    gain = end; need = needNew;
    if (end < vGain) vGain = end;
}

extern "C" void audio_fill(int16_t* lr) {
    const uint32_t t0 = cycles();
    ++block;
    for (const uint32_t end = qw; qr != end;) { const Msg m = q[qr % kQueue]; ++qr; handle(m); }
    syn->render(bufL, bufR, int(AUDIO_BLOCK));
    limiter(lr);
    const float budget = float(SystemCoreClock) / AUDIO_FS * float(AUDIO_BLOCK);
    const float load = float(cycles() - t0) / budget;
    vLoad = vLoad + 0.02f * (load - vLoad);
    if (load > vPeak) vPeak = load;
    vVoices = syn->activeVoices();

    // Pojedynczy ciezki blok pokrywa zapas w buforze (3 bloki). Glosy ubywaja dopiero, gdy zapas naprawde maleje.
    static float debt;
    debt += load - 1.f; if (debt < 0.f) debt = 0.f;
    if (debt > 1.2f && vVoices > 1) { syn->setVoiceLimit(vVoices - 1); calm = 0.f; debt = 0.6f; }
    else if (vLoad < 0.8f && syn->voiceLimit() < Synth::kVoices) {
        calm += float(AUDIO_BLOCK) / AUDIO_FS;
        if (calm > 0.5f) { syn->setVoiceLimit(syn->voiceLimit() + 1); calm = 0.f; }
    }
    vLimit = syn->voiceLimit();
}
