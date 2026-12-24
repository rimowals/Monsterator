#include "mon/synth.h"
#include <cmath>

namespace mon {

namespace {
inline float clamp(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float hzOf(float note) { return 440.f * std::exp2((note - 69.f) / 12.f); }
constexpr float kFadeStep = 1.f / 384.f, kRiseStep = 1.f / 160.f;
constexpr float kMaster = 0.468f;       // poziom pily przy pelnych suwakach (zmierzony)
}

// ---------------------------------------------------------------- LFO
float Lfo::rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return float(int32_t(rng_)) * 4.6566e-10f; }

float Lfo::advance(LfoWave w, float hz, float dt) {
    ph_ += hz * dt;
    if (w == LfoWave::Lorenz) {                          // TODO(strojenie): predkosc i skala
        float h = clamp(hz * dt * 2.f, 0.f, 0.02f);
        const float dx = 10.f * (y_ - x_), dy = x_ * (28.f - z_) - y_, dz = x_ * y_ - 2.6667f * z_;
        x_ += h * dx; y_ += h * dy; z_ += h * dz;
        return clamp(x_ / 20.f, -1.f, 1.f);
    }
    if (ph_ >= 1.f) { ph_ -= std::floor(ph_); a_ = b_; b_ = rnd(); }
    const float x = ph_;
    switch (w) {
    case LfoWave::Sine:     return std::sin(6.2831853f * x);
    case LfoWave::Saw:      return 1.f - 2.f * x;
    case LfoWave::Ramp:     return x < 0.5f ? 2.f * x : 2.f * x - 2.f;
    case LfoWave::Triangle: return x < 0.25f ? 4.f * x : (x < 0.75f ? 2.f - 4.f * x : 4.f * x - 4.f);
    case LfoWave::Pulse:    return x < 0.5f ? 1.f : -1.f;
    case LfoWave::HPulse:   return x < 0.25f ? 1.f : -1.f;
    case LfoWave::QPulse:   return x < 0.125f ? 1.f : -1.f;
    case LfoWave::TriSaw:   return x < 0.5f ? 1.f - 2.f * x : 2.f * x - 2.f;
    case LfoWave::SampleHold: return b_;
    case LfoWave::Random:   return a_ + (b_ - a_) * x;
    default: return 0.f;
    }
}

static float lfoHz(const LfoParams& l, bool sync, float bpm, float rateMod) {
    const float r = clamp(l.rate + rateMod, 0.f, 1.f);
    return sync ? bpm / 60.f / lfoBeats(r) : 0.0416667f * std::exp(8.43555f * r);
}

// ---------------------------------------------------------------- glos
void Voice::init(const WaveTables* wt, float sr, uint32_t seed) {
    sr_ = sr; seed_ = seed;
    for (int i = 0; i < 4; ++i) osc_[i].init(wt, sr, seed * 31u + uint32_t(i) * 7919u + 1u);
    for (auto& f : flt_) f.init(sr);
    kill();
}

void Voice::start(const Patch& p, int note, int vel, float fromPitch, bool glide, bool legato) {
    note_ = note; gate_ = true; target_ = float(note); vel_ = float(vel) / 127.f;
    if (glide && fromPitch >= 0.f && p.portaTime > 0.001f) {
        pitch_ = fromPitch; slope_ = (target_ - fromPitch) / p.portaTime;
    } else { pitch_ = target_; slope_ = 0.f; }
    if (legato && on_) return;
    const bool fresh = !on_;
    fading_ = false; fade_ = rise_ = 1.f;
    cut();
    on_ = true;
    for (int i = 0; i < 4; ++i) { osc_[i].setParams(p.osc[i]); osc_[i].noteOn(); }
    for (int i = 0; i < 2; ++i) {
        amp_[i].set(p.amp[i]); mod_[i].set(p.modEnv[i]);
        amp_[i].reset(); mod_[i].reset();
        amp_[i].gateOn(true); mod_[i].gateOn(true);
        if (fresh) flt_[i].reset();
        ampPrev_[i] = 0.f;
        seed_ = seed_ * 1664525u + 1013904223u;
        lfo_[i].start(seed_);
        lfoOut_[i] = lfoRateMod_[i] = lfoGainMod_[i] = 0.f;
    }
}

void Voice::refresh(const Patch& p, bool jump) {
    if (jump) { cut(); rise_ = 0.f; }
    for (int i = 0; i < 4; ++i) osc_[i].setParams(p.osc[i]);
    for (int i = 0; i < 2; ++i) { amp_[i].set(p.amp[i]); mod_[i].set(p.modEnv[i]); }
}

void Voice::release() {
    gate_ = false;
    for (int i = 0; i < 2; ++i) { amp_[i].gateOff(); mod_[i].gateOff(); }
}

void Voice::render(const Patch& p, float* outL, float* outR, int n, const Controllers& c, float bpm, const float* freeLfo) {
    const float dt = float(n) / sr_;
    if (slope_ != 0.f) {
        pitch_ += slope_ * dt;
        if ((slope_ > 0.f) == (pitch_ >= target_)) { pitch_ = target_; slope_ = 0.f; }
    }
    for (int i = 0; i < 2; ++i) {
        amp_[i].advance(dt); mod_[i].advance(dt);
        const LfoParams& l = p.lfo[i];
        const float raw = l.free ? freeLfo[i] : lfo_[i].advance(l.wave, lfoHz(l, p.sync, bpm, lfoRateMod_[i]), dt);
        lfoOut_[i] = 0.5f * clamp(l.gain + lfoGainMod_[i], 0.f, 1.f) * (raw + l.offset);   // gain skaluje tez offset (zmierzone)
    }

    // Zrodla: 1.0 * ilosc 1 = 12 poltonow albo 1 oktawa cutoffu (zmierzone).
    const float src[int(ModSrc::Count)] = {
        0.f, vel_, c.modWheel, (pitch_ - 9.f) / 120.f,
        amp_[0].value(), amp_[1].value(), mod_[0].value(), mod_[1].value(), lfoOut_[0], lfoOut_[1], c.aftertouch, vel_};
    float m[int(ModDst::Count)] = {};
    for (const ModSlot& s : p.mod) m[int(s.dst)] += s.amount * src[int(s.src)];
    auto ab = [&m](ModDst a, int part) { return m[int(a) + part] + m[int(a) + 2]; };
    lfoRateMod_[0] = 0.1f * m[int(ModDst::Lfo1Rate)]; lfoGainMod_[0] = 0.1f * m[int(ModDst::Lfo1Gain)];
    lfoRateMod_[1] = 0.1f * m[int(ModDst::Lfo2Rate)]; lfoGainMod_[1] = 0.1f * m[int(ModDst::Lfo2Gain)];

    distMod_ = 0.1f * m[int(ModDst::DistAmount)]; phaserMod_ = 0.1f * m[int(ModDst::PhaserFreq)];

    // Oscylatory obu czesci. Obwiednia glosnosci stoi przed filtrem.
    float bl[2][32], br[2][32];
    bool used[2] = {false, false};
    for (int part = 0; part < 2; ++part) {
        for (int i = 0; i < n; ++i) bl[part][i] = br[part][i] = 0.f;
        for (int k = 2 * part; k < 2 * part + 2; ++k) {
            const OscParams& o = p.osc[k];
            if (o.voices == 0) continue;
            const float lev = clamp(o.level + 0.1f * ab(ModDst::VolumeA, part), 0.f, 1.f);
            if (lev <= 0.f) continue;
            osc_[k].setLevelPan(lev, clamp(o.pan + 0.1f * ab(ModDst::PanA, part), -1.f, 1.f));
            osc_[k].setFrequency(hzOf(pitch_ + p.tune[k].semis() + 12.f * ab(ModDst::PitchA, part) + c.bend * float(p.bendRange)));
            osc_[k].render(bl[part], br[part], n);
            used[part] = true;
        }
    }

    last_[0] = last_[1] = 0.f;
    for (int part = 0; part < 2; ++part) {
        const int in = p.input[part], other = 1 - part;
        if (in == 2 || (!used[part] && !(in == 1 && used[other]))) continue;
        float fl[32], fr[32];
        for (int i = 0; i < n; ++i) {
            fl[i] = bl[part][i] + (in == 1 ? bl[other][i] : 0.f);
            fr[i] = br[part][i] + (in == 1 ? br[other][i] : 0.f);
        }
        const float e = amp_[part].value(), a1 = e * e, step = (a1 - ampPrev_[part]) / float(n);
        float a = ampPrev_[part];                        // obwiednia tej czesci, ktorej filtr dostaje dzwiek
        for (int i = 0; i < n; ++i) { a += step; fl[i] *= a; fr[i] *= a; }
        ampPrev_[part] = a1;
        if (p.filter[part].type != FilterType::Bypass) {
            FilterParams f = p.filter[part];
            f.cutoffHz = StereoFilter::cutoffHz(p.cutoff[part], p.ctlCutoff, p.keyTrack, pitch_, ab(ModDst::CutoffA, part));
            f.resonance = p.reso[part] + p.ctlReso + 0.1f * ab(ModDst::ResoA, part);
            flt_[part].set(f);
            flt_[part].process(fl, fr, n);
        }
        const float g = kMaster * 0.5f * clamp(p.mix[part] + 0.06f * ab(ModDst::MixA, part), 0.f, 2.f);
        float k = fade_;
        for (int i = 0; i < n; ++i) { fl[i] *= k; fr[i] *= k; if (fading_) k = k > kFadeStep ? k - kFadeStep : 0.f; }
        if (rise_ < 1.f) { float q = rise_; for (int i = 0; i < n; ++i) { fl[i] *= q; fr[i] *= q; if ((q += kRiseStep) > 1.f) q = 1.f; } }
        for (int i = 0; i < n; ++i) { outL[i] += g * fl[i]; outR[i] += g * fr[i]; }
        last_[0] += g * fl[n - 1]; last_[1] += g * fr[n - 1];
    }
    if (rise_ < 1.f && (rise_ += kRiseStep * float(n)) > 1.f) rise_ = 1.f;
    if (fading_ && (fade_ -= kFadeStep * float(n)) <= 0.f) kill();
    if (!amp_[0].active() && !amp_[1].active()) kill();
}

// ---------------------------------------------------------------- silnik
void Synth::init(const WaveTables* wt, FxFast* fast, FxSlow* slow, float sr) {
    useFx_ = fast && slow; if (useFx_) fx_.init(fast, slow, sr);
    sr_ = sr; arp_.setSampleRate(sr); arp_.setTempo(bpm_);
    for (int i = 0; i < kVoices; ++i) v_[i].init(wt, sr, uint32_t(i) + 1u);
    freeLfo_[0].start(11); freeLfo_[1].start(23);
}

void Synth::setPatch(const Patch& p) {
    float drop = 0.f;
    for (auto& v : v_) { v.kill(); v.takeCut(drop, drop); }
    tail_[0] = tail_[1] = 0.f;
    p_ = p; stackN_ = 0; evCount_ = 0; lastPitch_ = -1.f;
    arp_.reset(); arp_.params() = p.arp;
    if (useFx_) { fx_.set(p.fx); fx_.reset(); }
}

Voice* Synth::pickVictim() {                             // najpierw puszczone, potem najstarsze
    Voice* best = nullptr;
    for (auto& v : v_) if (v.active() && !v.fading() && (!best || (best->gate() && !v.gate()) || (best->gate() == v.gate() && v.age < best->age))) best = &v;
    return best;
}

int Synth::activeVoices() const { int n = 0; for (auto& v : v_) n += v.active() && !v.fading(); return n; }

void Synth::setVoiceLimit(int n) {
    limit_ = n < 1 ? 1 : (n > kVoices ? kVoices : n);
    for (int k = activeVoices(); k > limit_; --k) if (Voice* v = pickVictim()) v->fadeOut();
}

void Synth::allNotesOff() {
    for (auto& v : v_) v.kill();
    stackN_ = 0; arp_.reset();
}

void Synth::noteOn(int note, int vel) {
    if (p_.arpOn) arp_.noteOn(uint8_t(note), uint8_t(vel)); else playOn(note, vel);
}
void Synth::noteOff(int note) {
    if (p_.arpOn) arp_.noteOff(uint8_t(note)); else playOff(note);
}
void Synth::noteOn(uint32_t f, uint8_t n, uint8_t v)  { if (evCount_ < 64) ev_[evCount_++] = {uint16_t(f), n, v, true}; }
void Synth::noteOff(uint32_t f, uint8_t n)            { if (evCount_ < 64) ev_[evCount_++] = {uint16_t(f), n, 0, false}; }

void Synth::playOn(int note, int vel) {
    if (p_.mono) {
        const bool legato = stackN_ > 0;
        for (int i = 0; i < stackN_; ++i)
            if (stack_[i] == note) { for (int j = i + 1; j < stackN_; ++j) { stack_[j - 1] = stack_[j]; stackVel_[j - 1] = stackVel_[j]; } --stackN_; break; }
        if (stackN_ < 16) { stack_[stackN_] = note; stackVel_[stackN_++] = vel; }
        v_[0].start(p_, note, vel, v_[0].active() ? v_[0].pitch() : lastPitch_, p_.portaAlways || legato, legato);
        lastPitch_ = float(note);
        return;
    }
    Voice* best = nullptr; int busy = 0;
    for (auto& v : v_) { if (!v.active()) { if (!best) best = &v; } else if (!v.fading()) ++busy; }
    if (busy >= (p_.polyphony < limit_ ? p_.polyphony : limit_)) {
        Voice* old = pickVictim();
        if (old && best) old->fadeOut();                 // stary glos cichnie w tle, nowy dostaje wolny
        else if (old) best = old;
    }
    if (!best) for (auto& v : v_) if (v.fading()) { best = &v; break; }
    if (!best) best = &v_[0];
    best->age = ++clock_;
    best->start(p_, note, vel, lastPitch_, p_.portaAlways, false);
    lastPitch_ = float(note);
}

void Synth::playOff(int note) {
    if (p_.mono) {
        int i = 0; while (i < stackN_ && stack_[i] != note) ++i;
        if (i == stackN_) return;
        const bool top = i == stackN_ - 1;
        for (int j = i + 1; j < stackN_; ++j) { stack_[j - 1] = stack_[j]; stackVel_[j - 1] = stackVel_[j]; }
        --stackN_;
        if (!top) return;
        if (stackN_ == 0) v_[0].release();
        else { v_[0].start(p_, stack_[stackN_ - 1], stackVel_[stackN_ - 1], v_[0].pitch(), true, true); lastPitch_ = float(stack_[stackN_ - 1]); }
        return;
    }
    for (auto& v : v_) if (v.active() && v.gate() && v.note() == note) { v.release(); return; }
}

void Synth::renderVoices(float* l, float* r, int n) {
    float fl[2];
    for (int i = 0; i < 2; ++i) fl[i] = freeLfo_[i].advance(p_.lfo[i].wave, lfoHz(p_.lfo[i], p_.sync, bpm_, 0.f), float(n) / sr_);
    for (auto& v : v_) {
        v.takeCut(tail_[0], tail_[1]);
        if (v.active()) v.render(p_, l, r, n, controllers, bpm_, fl);
    }
    if (std::fabs(tail_[0]) + std::fabs(tail_[1]) > 1e-6f) for (int i = 0; i < n; ++i) {
        l[i] += tail_[0]; r[i] += tail_[1]; tail_[0] *= 0.993f; tail_[1] *= 0.993f;
    } else tail_[0] = tail_[1] = 0.f;
}

void Synth::render(float* l, float* r, int frames) {
    for (int i = 0; i < frames; ++i) l[i] = r[i] = 0.f;
    for (int pos = 0; pos < frames;) {
        const int n = frames - pos < kBlock ? frames - pos : kBlock;
        evCount_ = 0;
        if (p_.arpOn) { arp_.sync(clock); arp_.process(uint32_t(n), *this); }
        clock.advance(double(n) * double(bpm_) / (60.0 * double(sr_)));
        int at = 0;
        for (int e = 0; e < evCount_; ++e) {             // blok dzielony dokladnie w miejscu zdarzenia
            if (ev_[e].frame > at) { renderVoices(l + pos + at, r + pos + at, ev_[e].frame - at); at = ev_[e].frame; }
            ev_[e].on ? playOn(ev_[e].note, ev_[e].vel) : playOff(ev_[e].note);
        }
        if (at < n) renderVoices(l + pos + at, r + pos + at, n - at);
        if (useFx_) {                                    // modulacje efektow bierze ostatnio zagrany glos
            const Voice* last = nullptr;
            for (auto& v : v_) if (v.active() && (!last || v.age > last->age)) last = &v;
            if (last) fx_.modulate(last->distMod(), last->phaserMod());
            fx_.process(l + pos, r + pos, n);
        }
        const float mv = 2.f * p_.mainVol;               // glowny suwak stoi za efektami
        for (int i = 0; i < n; ++i) { l[pos + i] *= mv; r[pos + i] *= mv; }
        pos += n;
    }
}

} // namespace mon
