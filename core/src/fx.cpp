#include "mon/fx.h"
#include "mon/patch.h"
#include <cmath>

namespace mon {

namespace {
constexpr float kTau = 6.2831853f;
inline float clamp(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
// Proporcje dry/wet zmierzone z probek: dry = cos, wet = 1 - cos (delay, reverb) albo sin (chorus).
struct Mix { float dry, wet; };
inline Mix mixCos(float w) { const float c = std::cos(0.25f * kTau * w); return {c, 1.f - c}; }
inline Mix mixSin(float w) { return {std::cos(0.25f * kTau * w), std::sin(0.25f * kTau * w)}; }
template <int N> inline float table(const float (&t)[N], float v) {
    const float x = clamp(v, 0.f, 1.f) * float(N - 1); int i = int(x); if (i > N - 2) i = N - 2;
    return t[i] + (x - float(i)) * (t[i + 1] - t[i]);
}
inline float pole(float hz, float sr) { return 1.f - std::exp(-kTau * clamp(hz, 1.f, 0.49f * sr) / sr); }
// Dlugosci z Freeverb (domena publiczna, Jezar), przeliczone z 44.1 na 48 kHz.
constexpr int kComb[8] = {1215, 1293, 1390, 1476, 1548, 1623, 1695, 1760};
constexpr int kAllpass[4] = {605, 480, 371, 245};
constexpr int kStereo = 25;
constexpr int reverbSize() {
    int n = 12 * kStereo;
    for (int v : kComb) n += v;
    for (int v : kAllpass) n += v;
    return n;
}
static_assert(reverbSize() <= FxFast::kReverb, "bufor poglosu za krotki");
}

void Effects::init(FxFast* fast, FxSlow* slow, float sr) { m_ = fast; big_ = slow; sr_ = sr; reset(); }

// Kolejnosc jak w process().
static bool FxParams::* const kOn[7] = {&FxParams::dist, &FxParams::phaser, &FxParams::chorus, &FxParams::eq, &FxParams::delay, &FxParams::reverb, &FxParams::comp};
static float FxParams::* const kGlide[] = {
    &FxParams::distAmount, &FxParams::distWet, &FxParams::phCenter, &FxParams::phSpread, &FxParams::phOffset, &FxParams::phWidth, &FxParams::phGain, &FxParams::phFeedback, &FxParams::phWet,
    &FxParams::chDelayMs, &FxParams::chDepth, &FxParams::chRateHz, &FxParams::chFeedback, &FxParams::chWidth, &FxParams::chWet, &FxParams::eqBassDb, &FxParams::eqBassHz, &FxParams::eqTrebleDb, &FxParams::eqTrebleHz,
    &FxParams::dlHighCutHz, &FxParams::dlLowCutHz, &FxParams::dlSmear, &FxParams::dlSpread, &FxParams::dlFeedback, &FxParams::dlWidth, &FxParams::dlWet,
    &FxParams::rvPredelayMs, &FxParams::rvDamp, &FxParams::rvSize, &FxParams::rvWidth, &FxParams::rvWet, &FxParams::cpRatio, &FxParams::cpThresholdDb, &FxParams::cpAttackMs, &FxParams::cpReleaseMs};

void Effects::snap() {
    p_ = want_; moving_ = false; chBase_ = pre_ = -1.f; dlIn_ = rvIn_ = 1.f;
    for (int k = 0; k < 7; ++k) mix_[k] = mixTo_[k] = p_.*kOn[k] ? 1.f : 0.f;
}
void Effects::set(const FxParams& p) {
    want_ = p;
    if (fresh_) { snap(); return; }
    // Dlugosc echa ma wlasne przejscie w delay(), reszta wchodzi w glide().
    p_.dlBeatsL = p.dlBeatsL; p_.dlBeatsR = p.dlBeatsR; p_.dlSecL = p.dlSecL; p_.dlSecR = p.dlSecR; p_.dlPingPong = p.dlPingPong; p_.sync = p.sync; p_.phRate = p.phRate;
    moving_ = true;
}
void Effects::glide(int n) {
    for (int k = 0; k < 7; ++k) mix_[k] = mixTo_[k];
    if (!moving_) return;
    bool busy = false;
    const float a = 1.f - std::exp(-float(n) / (0.02f * sr_)), step = float(n) / (0.005f * sr_);
    for (auto f : kGlide) {
        const float to = want_.*f, d = to - p_.*f;
        if (std::fabs(d) <= 1e-4f * (std::fabs(to) + 0.01f)) p_.*f = to; else { p_.*f += a * d; busy = true; }
    }
    for (int k = 0; k < 7; ++k) {
        // Rodzaj znieksztalcenia, Dual i 2-Pole zmieniaja sie przy wyciszonym efekcie.
        const bool other = (k == 0 && p_.distType != want_.distType) || (k == 2 && p_.chDual != want_.chDual) || (k == 3 && p_.eq2 != want_.eq2);
        if (other && mix_[k] <= 0.f) {
            if (k == 0) p_.distType = want_.distType; else if (k == 2) p_.chDual = want_.chDual; else p_.eq2 = want_.eq2;
        }
        const float goal = want_.*kOn[k] && !(other && mix_[k] > 0.f) ? 1.f : 0.f;
        if (mix_[k] <= 0.f && goal > 0.f) clear(k);
        const float d = goal - mix_[k];
        mixTo_[k] = d > step ? mix_[k] + step : d < -step ? mix_[k] - step : goal;
        if (other || mixTo_[k] != goal) busy = true;
        p_.*kOn[k] = want_.*kOn[k];
    }
    moving_ = busy;
}
// Stan efektu sprzed wylaczenia nie moze wrocic po wlaczeniu.
void Effects::clear(int k) {
    auto zero = [](void* p, unsigned bytes) { float* f = static_cast<float*>(p); for (unsigned i = 0; i < bytes / sizeof(float); ++i) f[i] = 0.f; };
    for (int c = 0; c < 2; ++c) switch (k) {
        case 0: hold_[c] = distZ_[c] = 0.f; holdPh_ = 1.f; break;
        case 1: zero(ap_[c], sizeof ap_[c]); phFb_[c] = 0.f; break;
        case 2: chBase_ = -1.f; break;                    // bufor zapisuje sie zawsze
        case 3: zero(eqZ_[c], sizeof eqZ_[c]); break;
        case 4: zero(m_->smear[c], sizeof m_->smear[c]); dlLp_[c] = dlHp_[c] = dlLen_[c] = 0.f; dlAge_ = 0; dlFade_ = 0; dlIn_ = 0.f; break;
        case 5: zero(m_->reverb[c], sizeof m_->reverb[c]); zero(combLp_[c], sizeof combLp_[c]); preAge_ = 0; pre_ = -1.f; rvIn_ = 0.f; break;
        default: env_ = 0.f; cpGain_ = 1.f; break;
    }
}

void Effects::reset() {
    fresh_ = true; snap();
    if (!m_) return;
    float* f = reinterpret_cast<float*>(m_);
    for (unsigned i = 0; i < sizeof(FxFast) / sizeof(float); ++i) f[i] = 0.f;
    for (int c = 0; c < 2; ++c) {
        for (float& v : ap_[c]) v = 0.f;
        for (float& v : eqZ_[c]) v = 0.f;
        for (float& v : combLp_[c]) v = 0.f;
        for (int& v : combPos_[c]) v = 0;
        for (int& v : apPos_[c]) v = 0;
        hold_[c] = phFb_[c] = dlLen_[c] = dlLp_[c] = dlHp_[c] = 0.f;
    }
    dlAge_ = preAge_ = 0; dlFade_ = 0;                                 // bufory w PSRAM zostaja, ale liczy sie tylko to, co nowe
    env_ = phLfo_ = chLfo_ = distZ_[0] = distZ_[1] = 0.f; cpGain_ = holdPh_ = 1.f;
}

void Effects::process(float* l, float* r, int n) {
    auto run = [&](int k) {
        switch (k) {
        case 0: distort(l, r, n); break;
        case 1: phaser(l, r, n); break;
        case 2: chorus(l, r, n); break;
        case 3: equalizer(l, r, n); break;
        case 4: delay(l, r, n); break;
        case 5: reverb(l, r, n); break;
        default: compressor(l, r, n); break;
        }
    };
    fresh_ = false;
    glide(n);
    for (int k = 0; k < 7; ++k) {
        const float a0 = mix_[k], a1 = mixTo_[k];
        if (a0 <= 0.f && a1 <= 0.f) {
            if (k == 2 && m_) for (int i = 0; i < n; ++i, ++chW_) { m_->chorus[0][chW_ & (FxFast::kChorus - 1)] = l[i]; m_->chorus[1][chW_ & (FxFast::kChorus - 1)] = r[i]; }
            continue;
        }
        if (a0 >= 1.f && a1 >= 1.f) { run(k); continue; }
        float dl[32], dr[32];
        for (int i = 0; i < n; ++i) { dl[i] = l[i]; dr[i] = r[i]; }
        run(k);
        const float d = (a1 - a0) / float(n); float a = a0;
        for (int i = 0; i < n; ++i) { a += d; l[i] = dl[i] + a * (l[i] - dl[i]); r[i] = dr[i] + a * (r[i] - dr[i]); }
    }
}

void Effects::distort(float* l, float* r, int n) {
    const float a = clamp(p_.distAmount + modDist_, 0.f, 1.f), wet = p_.distWet, dry = 1.f - wet;
    float* ch[2] = {l, r};
    switch (p_.distType) {
    case 0: case 1: case 2: {                             // wzmocnienie i sufit zmierzone dla 5 polozen galki
        const float g = 0.7f * (1.f + 315.f * a * a * a), top = 0.162f + 0.838f * std::exp(-a / 0.156f), k = wet * top;
        const int type = p_.distType;
        for (float* x : ch) for (int i = 0; i < n; ++i) {
            // Dwie probki na jedna (srednia srodka i konca odcinka): mniej aliasingu przy duzym wzmocnieniu.
            float& z = distZ_[x == r];
            const float in = x[i]; float y = 0.f;
            const float at[2] = {0.5f * (in + z) * g, in * g};
            for (float v : at)
                y += type == 0 ? v / std::sqrt(1.f + v * v) : type == 1 ? v / (1.f + 0.25f * v * v) : clamp(v, -1.f, 1.f);
            z = in;
            x[i] = dry * in + 0.5f * k * y;
        }
        break;
    }
    case 3: {                                             // zmniejszona czestotliwosc probkowania: do 21.5 Hz
        const float hz = 88200.f * std::exp2(-12.f * a);
        const float inc = clamp(hz / sr_, 0.f, 1.f), k = 0.7f * wet;
        for (int i = 0; i < n; ++i) {
            holdPh_ += inc;
            if (holdPh_ >= 1.f) { holdPh_ -= 1.f; hold_[0] = l[i]; hold_[1] = r[i]; }
            l[i] = dry * l[i] + k * hold_[0]; r[i] = dry * r[i] + k * hold_[1];
        }
        break;
    }
    default: {                                            // mniej bitow: krok rosnie 5.7 raza na 1/4 obrotu
        const float q = 0.0277f * std::exp2(10.f * (a - 0.5f)), iq = 1.f / q, k = 0.7f * wet * q;
        for (float* x : ch) for (int i = 0; i < n; ++i) x[i] = dry * x[i] + k * std::floor(x[i] * iq + 0.5f);
    }
    }
}

void Effects::phaser(float* l, float* r, int n) {
    const float hz = bpm_ / 60.f / lfoBeats(p_.phRate);
    phLfo_ += hz * float(n) / sr_; phLfo_ -= std::floor(phLfo_);
    float* ch[2] = {l, r};
    const float fb = 0.95f * p_.phFeedback;
    static const float kDry[5] = {1.f, 0.78f, 0.605f, 0.53f, 0.48f}, kWet[5] = {0.f, 0.36f, 0.5f, 0.49f, 0.48f};
    static const float kCenter[5] = {-9.f, -6.5f, 0.f, 4.87f, 8.7f}, kSpread[3] = {0.f, 2.27f, 2.85f};   // oktawy, zmierzone
    const float wet = table(kWet, p_.phWet), dry = table(kDry, p_.phWet), step = table(kSpread, p_.phSpread);
    float wl[32], wr[32]; float* w[2] = {wl, wr};
    for (int c = 0; c < 2; ++c) {
        const float lfo = std::sin(kTau * phLfo_);
        const float oct = table(kCenter, p_.phCenter + modPhaser_ + 0.5f * p_.phGain * lfo + (c ? 0.2f * p_.phOffset : 0.f));
        float k[6];
        for (int s = 0; s < 6; ++s) {                     // spread rozsuwa bieguny wokol srodka
            const float f = 449.f * std::exp2(oct + (float(s) - 2.5f) * step);
            const float t = std::tan(3.14159265f * clamp(f, 1.f, 0.458f * sr_) / sr_);
            k[s] = (t - 1.f) / (t + 1.f);
        }
        for (int i = 0; i < n; ++i) {
            float x = ch[c][i] + fb * phFb_[c];
            for (int s = 0; s < 6; ++s) { const float y = k[s] * x + ap_[c][s]; ap_[c][s] = x - k[s] * y; x = y; }
            phFb_[c] = x;
            w[c][i] = x;
        }
    }
    for (int i = 0; i < n; ++i) {
        const float mid = 0.5f * (wl[i] + wr[i]), s = 0.5f * (wl[i] - wr[i]) * p_.phWidth;
        l[i] = dry * l[i] + wet * (mid + s); r[i] = dry * r[i] + wet * (mid - s);
    }
}

void Effects::chorus(float* l, float* r, int n) {
    constexpr uint32_t M = FxFast::kChorus - 1;
    const float baseTo = p_.chDelayMs * 0.001f * sr_, inc = p_.chRateHz / sr_;
    const float depthTo = 0.974f * baseTo * (std::exp(5.06f * p_.chDepth) - 1.f) / 156.6f;   // zmierzone dla 0.5 i 1
    if (chBase_ < 0.f) { chBase_ = baseTo; chDepth_ = depthTo; }
    float base = chBase_, depth = chDepth_; const float db = (baseTo - base) / float(n), dd = (depthTo - depth) / float(n);
    chBase_ = baseTo; chDepth_ = depthTo;
    const float cfb = p_.chFeedback * (p_.chDual ? 0.636f : 0.9f);                  // dwa odczepy razem: petla ponizej 1
    const Mix mx = mixSin(p_.chWet); const float wet = mx.wet, dry = mx.dry;
    auto tap = [&](const float* b, float d) {
        d = clamp(d, 1.f, float(FxFast::kChorus - 4));
        const int di = int(d); const float f = d - float(di);
        const float a = b[(chW_ - uint32_t(di)) & M], c = b[(chW_ - uint32_t(di) - 1u) & M];
        return a + f * (c - a);
    };
    float s0 = std::sin(kTau * chLfo_), c0 = std::cos(kTau * chLfo_);
    chLfo_ += inc * float(n); chLfo_ -= std::floor(chLfo_);
    const float ds = (std::sin(kTau * chLfo_) - s0) / float(n), dc = (std::cos(kTau * chLfo_) - c0) / float(n);
    for (int i = 0; i < n; ++i) {
        s0 += ds; c0 += dc; base += db; depth += dd;
        float a = tap(m_->chorus[0], base + depth * s0), b = tap(m_->chorus[1], base + depth * c0);
        if (p_.chDual) { a = 0.7071f * (a + tap(m_->chorus[0], base - depth * s0)); b = 0.7071f * (b + tap(m_->chorus[1], base - depth * c0)); }
        m_->chorus[0][chW_ & M] = l[i] + cfb * a;
        m_->chorus[1][chW_ & M] = r[i] + cfb * b;
        ++chW_;
        const float mid = 0.5f * (a + b), s = 0.5f * (a - b) * p_.chWidth;
        l[i] = dry * l[i] + wet * (mid + s); r[i] = dry * r[i] + wet * (mid - s);
    }
}

void Effects::equalizer(float* l, float* r, int n) {
    // Polka: sygnal + wzmocnione pasmo z filtra 1-biegunowego, a calosc sciszona (zmierzone). 2-Pole = dwie takie sekcje.
    const float gb = std::exp2(p_.eqBassDb / 6.0206f) - 1.f, gt = std::exp2(p_.eqTrebleDb / 6.0206f) - 1.f;
    const float kb = pole(p_.eqBassHz, sr_), kt = pole(p_.eqTrebleHz, sr_);
    const float out = std::exp2(-(p_.eqBassDb + p_.eqTrebleDb) * (p_.eq2 ? 1.f : 0.375f) / 6.0206f);
    const float norm = (1.f - 0.5f * kt) / (1.f - kt);      // gorne pasmo rowne 1 przy polowie probkowania
    float* ch[2] = {l, r};
    for (int c = 0; c < 2; ++c) {
        float* z = eqZ_[c];
        for (int i = 0; i < n; ++i) {
            float x = ch[c][i];
            for (int k = 0; k < (p_.eq2 ? 4 : 2); k += 2) {
                z[k] += kb * (x - z[k]); z[k + 1] += kt * (x - z[k + 1]);
                x += gb * z[k] + gt * norm * (x - z[k + 1]);
            }
            ch[c][i] = out * x;
        }
    }
}

void Effects::delay(float* l, float* r, int n) {
    constexpr uint32_t M = FxSlow::kDelay - 1, S = FxFast::kSmear - 1;
    const float spb = 60.f / bpm_ * sr_;
    const float want[2] = {clamp(p_.sync ? p_.dlBeatsL * spb : p_.dlSecL * sr_, 32.f, float(M - 2)), clamp(p_.sync ? p_.dlBeatsR * spb : p_.dlSecR * sr_, 32.f, float(M - 2))};
    // Zmiana dlugosci (drzacy zegar MIDI, inne tempo) to przejscie miedzy dwoma odczytami w 20 ms, nigdy skok.
    constexpr int kFade = 1024;
    if (dlLen_[0] <= 0.f) { dlLen_[0] = want[0]; dlLen_[1] = want[1]; }
    else if (dlFade_ == 0 && (std::fabs(dlLen_[0] - want[0]) >= 1.f || std::fabs(dlLen_[1] - want[1]) >= 1.f))
        for (int c = 0; c < 2; ++c) { dlOld_[c] = dlLen_[c]; dlLen_[c] = want[c]; dlFade_ = kFade; }
    const uint32_t dL = uint32_t(dlLen_[0]), dR = uint32_t(dlLen_[1]), oL = uint32_t(dlOld_[0]), oR = uint32_t(dlOld_[1]);
    auto at = [&](int c, uint32_t d) { return dlAge_ >= d ? big_->delay[c][(dlW_ - d) & M] : 0.f; };
    const float kl = clamp(kTau * p_.dlHighCutHz / sr_, 0.f, 1.f), kh = clamp(kTau * p_.dlLowCutHz / sr_, 0.f, 1.f);
    const float fb = 0.99f * p_.dlFeedback, sm = p_.dlSmear;
    const Mix mx = mixCos(p_.dlWet); const float wet = mx.wet, dry = mx.dry, sp = p_.dlSpread;
    static const uint32_t ap[2][4] = {{113, 241, 397, 683}, {127, 229, 421, 661}};
    for (int i = 0; i < n; ++i, ++dlW_) {
        float y[2] = {at(0, dL), at(1, dR)};
        if (dlFade_ > 0) {
            const float k = float(dlFade_--) / float(kFade);
            y[0] += k * (at(0, oL) - y[0]); y[1] += k * (at(1, oR) - y[1]);
        }
        if (dlAge_ < M) ++dlAge_;
        for (int c = 0; c < 2; ++c) {                     // filtry i rozmycie siedza w petli
            dlLp_[c] += kl * (y[c] - dlLp_[c]);
            dlHp_[c] += kh * (dlLp_[c] - dlHp_[c]);
            y[c] = dlLp_[c] - dlHp_[c];
            if (sm > 0.001f) {                            // rozmycie: domieszka krotkiego rozproszenia, suma wag 1 (petla stabilna)
                float x = y[c];
                for (int k = 0; k < 4; ++k) {
                    float* b = m_->smear[c][k];
                    const float d = b[(dlW_ - ap[c][k]) & S], v = x - 0.55f * d;
                    b[dlW_ & S] = v; x = d + 0.55f * v;
                }
                y[c] = (1.f - 0.65f * sm) * y[c] + 0.65f * sm * x;
            }
        }
        float il = l[i], ir = r[i];
        if (dlIn_ < 1.f) { il *= dlIn_; ir *= dlIn_; dlIn_ += 1.f / 512.f; if (dlIn_ > 1.f) dlIn_ = 1.f; }
        if (p_.dlPingPong) {
            big_->delay[0][dlW_ & M] = 0.5f * (il + sp * (il + ir)) + fb * y[1];
            big_->delay[1][dlW_ & M] = 0.5f * (1.f - sp) * ir + fb * y[0];
        } else {
            big_->delay[0][dlW_ & M] = il + fb * y[0];
            big_->delay[1][dlW_ & M] = ir + fb * y[1];
        }
        const float mid = 0.5f * (y[0] + y[1]), s = 0.5f * (y[0] - y[1]) * p_.dlWidth;
        l[i] = dry * l[i] + wet * (mid + s); r[i] = dry * r[i] + wet * (mid - s);
    }
}

void Effects::reverb(float* l, float* r, int n) {
    constexpr uint32_t P = FxSlow::kPre - 1;
    const float preTo = clamp(p_.rvPredelayMs * 0.001f * sr_, 0.f, float(P - 1));
    if (pre_ < 0.f) pre_ = preTo;
    float preNow = pre_; const float dp = (preTo - pre_) / float(n); pre_ = preTo;
    static const float kLoop[5] = {0.395f, 0.736f, 0.883f, 0.953f, 0.9942f};     // z tempa zaniku w probkach
    const float fb = table(kLoop, p_.rvSize), damp = 0.4f * p_.rvDamp;
    const Mix mx = mixCos(p_.rvWet); const float wet = mx.wet, dry = mx.dry;
    for (int i = 0; i < n; ++i, ++preW_) {
        preNow += dp; const uint32_t pre = dp == 0.f ? uint32_t(preTo) : uint32_t(clamp(preNow, 0.f, float(P - 1)));
        const float in = 0.0164f * rvIn_;
        if (rvIn_ < 1.f && (rvIn_ += 1.f / 512.f) > 1.f) rvIn_ = 1.f;
        big_->pre[0][preW_ & P] = in * l[i]; big_->pre[1][preW_ & P] = in * r[i];
        const bool ready = preAge_ >= pre;
        if (preAge_ < P) ++preAge_;
        float y[2];
        for (int c = 0; c < 2; ++c) {
            const float x = ready ? big_->pre[c][(preW_ - pre) & P] : 0.f;     // kanaly osobno, jak w probkach
            float* b = m_->reverb[c]; float s = 0.f;
            for (int k = 0; k < 8; ++k) {
                const int len = kComb[k] + c * kStereo; int& q = combPos_[c][k];
                const float o = b[q];
                float& lp = combLp_[c][k]; lp = o + damp * (lp - o);
                b[q] = x + fb * lp;
                if (++q >= len) q = 0;
                s += o; b += len;
            }
            for (int k = 0; k < 4; ++k) {
                const int len = kAllpass[k] + c * kStereo; int& q = apPos_[c][k];
                const float o = b[q];
                b[q] = s + 0.5f * o; s = o - s;
                if (++q >= len) q = 0;
                b += len;
            }
            y[c] = s;
        }
        const float mid = 0.5f * (y[0] + y[1]), s = 0.5f * (y[0] - y[1]) * p_.rvWidth;
        l[i] = dry * l[i] + wet * (mid + s); r[i] = dry * r[i] + wet * (mid - s);
    }
}

void Effects::compressor(float* l, float* r, int n) {
    // Czujnik mierzy moc (1.5 x RMS), a attack i release wygladzaja samo sciszanie. Wyrownanie glosnosci: zmierzone.
    const float slope = 1.f - 1.f / p_.cpRatio, full = -slope * p_.cpThresholdDb, makeup = 1.f + 0.00302f * full * full;
    const float th = std::exp2(p_.cpThresholdDb / 6.0206f);
    float e = env_; const float k = 1.f - std::exp(-1.f / (0.005f * sr_));
    for (int i = 0; i < n; ++i) e += k * (1.125f * (l[i] * l[i] + r[i] * r[i]) - e);
    env_ = e;
    const float lev = std::sqrt(e), want = lev > th ? std::pow(th / lev, slope) : 1.f;
    const float ms = want < cpGain_ ? p_.cpAttackMs : p_.cpReleaseMs;
    const float g0 = cpGain_, g1 = g0 + (1.f - std::exp(-float(n) / (ms * 0.001f * sr_))) * (want - g0), d = (g1 - g0) / float(n);
    cpGain_ = g1;
    float g = g0;
    for (int i = 0; i < n; ++i) { g += d; l[i] *= g * makeup; r[i] *= g * makeup; }
}

} // namespace mon
