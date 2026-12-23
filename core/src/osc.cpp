#include "mon/osc.h"
#include <cmath>

namespace mon {

namespace {
constexpr float kPi = 3.14159265358979f;

inline uint32_t xorshift(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

// Wspolczynniki Fouriera harmonicznej k: x(t) = suma a*cos + b*sin
void harmonic(Wave w, int k, float& a, float& b) {
    a = b = 0.f;
    const float fk = float(k);
    auto pulse = [&](float duty) {               // skladowa stala usunieta
        const float s = std::sin(kPi * fk * duty), c = std::cos(kPi * fk * duty);
        a = 4.f / (kPi * fk) * s * c;
        b = 4.f / (kPi * fk) * s * s;
    };
    const float saw = ((k & 1) ? 2.f : -2.f) / (kPi * fk);          // rosnie od 0, skok w polowie okresu
    const float tri = (k & 1) ? 8.f / (kPi * kPi * fk * fk) * ((k & 2) ? -1.f : 1.f) : 0.f;
    switch (w) {
    case Wave::Sine:     b = (k == 1) ? 1.f : 0.f; break;
    case Wave::Saw:      b = saw; break;
    case Wave::Triangle: b = tri; break;
    // Ksztalty i polaryzacja zmierzone na probkach wzorcowych.
    case Wave::Pulse:    pulse(0.5f);   a = -a; b = -b; break;
    case Wave::HPulse:   pulse(0.25f);  a = -a; b = -b; break;
    case Wave::QPulse:   pulse(0.125f); a = -a; b = -b; break;
    case Wave::TriSaw:   // opadajaca rampa, w drugiej polowie okresu odwrocona: tylko nieparzyste harmoniczne
        if (k & 1) { b = 0.96f * 2.f / (kPi * fk); a = 4.f / (kPi * kPi * fk * fk); }
        break;
    default: break;
    }
}
} // namespace

void WaveTables::build() {
    static_assert(offset(kLevels) == 5120 + kLevels, "rozmiar tablicy");
    // Tablica sinusa 2048 powstaje najpierw i sluzy do syntezy pozostalych.
    float* sine = data_[int(Wave::Sine)];
    for (int i = 0; i < kSize; ++i) sine[i] = std::sin(2.f * kPi * float(i) / float(kSize));

    for (int w = kWaves - 1; w >= 0; --w) {      // sinus (0) na koncu, bo jest zrodlem
        for (int lv = 0; lv < kLevels; ++lv) {
            const int n = 1 << bits(lv), step = kSize / n;
            float* t = data_[w] + offset(lv);
            if (w == int(Wave::Sine)) {
                if (lv) for (int i = 0; i < n; ++i) t[i] = sine[i * step];
            } else {
                for (int i = 0; i < n; ++i) t[i] = 0.f;
                for (int k = 1; k <= harmonics(lv); ++k) {
                    float a, b; harmonic(Wave(w), k, a, b);
                    if (a == 0.f && b == 0.f) continue;
                    for (int i = 0; i < n; ++i) {
                        const int ph = (i * step * k) & (kSize - 1);
                        t[i] += b * sine[ph] + a * sine[(ph + kSize / 4) & (kSize - 1)];
                    }
                }
            }
            t[n] = t[0];                         // probka ochronna dla interpolacji
        }
    }
}

int WaveTables::levelFor(float freq, float sr) {
    // Najwyzsza harmoniczna moze siegac 0.66*fs: jej odbicie laduje powyzej 0.34*fs (16 kHz przy 48 kHz).
    // Dzieki temu gora pasma nie ciemnieje przy zmianie poziomu.
    const float limit = 0.66f * sr;
    int lv = 0;
    while (lv < kLevels - 1 && freq * float(harmonics(lv)) > limit) ++lv;
    return lv;
}

void UnisonOsc::init(const WaveTables* wt, float sr, uint32_t seed) {
    wt_ = wt; sr_ = sr; rng_ = seed ? seed : 1u;
    setParams(p_);
}

// Strona, na ktora trafia kolejny glos unisono (od najnizszego): zmierzone na probkach. 0 = srodek.
static const int8_t kSide[9][8] = {
    {0}, {0}, {-1, 1}, {-1, 0, 1}, {-1, 1, -1, 1}, {-1, 1, 0, -1, 1},
    {-1, 1, 1, -1, -1, 1}, {-1, 1, -1, 0, 1, -1, 1}, {-1, 1, 1, -1, 1, -1, -1, 1}};

void UnisonOsc::setParams(const OscParams& p) {
    p_ = p;
    if (p_.voices > kMaxVoices) p_.voices = kMaxVoices;
    const int n = p_.voices;
    for (int i = 0; i < n; ++i) {
        const float x = (n > 1) ? 2.f * float(i) / float(n - 1) - 1.f : 0.f;   // -1..1
        ratio_[i] = 1.f + x * 0.0294f * float(n) * p_.detune * p_.detune * p_.detune;
    }
    updateGains();
    updateIncrements();
}

void UnisonOsc::setLevelPan(float level, float pan) { p_.level = level; p_.pan = pan; updateGains(); }

void UnisonOsc::updateGains() {
    const int n = p_.voices;
    if (n == 0) return;
    // Panorama liniowa: na srodku oba kanaly maja 1, skrajnie jeden ma 2. Glosnosc: 0.4 + 1.6/n (zmierzone).
    const float g = (p_.invert ? -0.5f : 0.5f) * p_.level * (n > 1 ? 0.4f + 1.6f / float(n) : 2.f);
    for (int i = 0; i < n; ++i) {
        float pan = p_.pan + float(kSide[n][i]) * p_.stereo;
        pan = pan < -1.f ? -1.f : (pan > 1.f ? 1.f : pan);
        gl_[i] = g * (1.f - pan);
        gr_[i] = g * (1.f + pan);
    }
}

void UnisonOsc::noteOn() {
    const uint32_t base = uint32_t(int64_t(double(p_.phase) * 4294967296.0));
    for (int i = 0; i < kMaxVoices; ++i) phase_[i] = p_.retrig ? base : base + xorshift(rng_);
}

void UnisonOsc::setFrequency(float hz) { hz_ = hz; updateIncrements(); }

void UnisonOsc::updateIncrements() {
    const float k = 4294967296.f / sr_;
    for (int i = 0; i < p_.voices; ++i) {
        float f = hz_ * ratio_[i];
        const float top = 0.4994f * sr_;
        if (f > top) f = top;
        inc_[i] = uint32_t(f * k);
    }
}

void UnisonOsc::render(float* __restrict left, float* __restrict right, int frames) {
    if (p_.voices == 0 || !wt_) return;

    if (p_.wave == Wave::Noise) {                // jeden generator niezaleznie od liczby glosow
        uint32_t s = rng_;
        const float k = 3.34f * 4.6566e-10f;           // poziom szumu wzgledem pily (zmierzony)
        const float gl = gl_[0] * k, gr = gr_[0] * k;
        for (int n = 0; n < frames; ++n) {
            const float x = float(int32_t(xorshift(s)));
            left[n] += x * gl; right[n] += x * gr;
        }
        rng_ = s;
        return;
    }

    const int lv = WaveTables::levelFor(hz_, sr_);
    const float* __restrict t = wt_->table(p_.wave, lv);
    const int shift = 32 - WaveTables::bits(lv);
    const uint32_t mask = (1u << shift) - 1u;
    const float fscale = 1.f / float(1u << shift);

    // Po dwa glosy naraz: polowa odczytow i zapisow buforow mniej.
    int v = 0;
    for (; v + 1 < p_.voices; v += 2) {
        uint32_t pa = phase_[v], pb = phase_[v + 1];
        const uint32_t ia = inc_[v], ib = inc_[v + 1];
        const float la = gl_[v], ra = gr_[v], lb = gl_[v + 1], rb = gr_[v + 1];
        for (int n = 0; n < frames; ++n) {
            const float* ta = t + (pa >> shift);
            const float* tb = t + (pb >> shift);
            const float fa = float(int32_t(pa & mask)) * fscale;
            const float fb = float(int32_t(pb & mask)) * fscale;
            const float a = ta[0] + fa * (ta[1] - ta[0]);
            const float b = tb[0] + fb * (tb[1] - tb[0]);
            left[n]  += a * la + b * lb;
            right[n] += a * ra + b * rb;
            pa += ia; pb += ib;
        }
        phase_[v] = pa; phase_[v + 1] = pb;
    }
    if (v < p_.voices) {
        uint32_t pa = phase_[v];
        const uint32_t ia = inc_[v];
        const float la = gl_[v], ra = gr_[v];
        for (int n = 0; n < frames; ++n) {
            const float* ta = t + (pa >> shift);
            const float fa = float(int32_t(pa & mask)) * fscale;
            const float a = ta[0] + fa * (ta[1] - ta[0]);
            left[n] += a * la; right[n] += a * ra;
            pa += ia;
        }
        phase_[v] = pa;
    }
}

} // namespace mon
