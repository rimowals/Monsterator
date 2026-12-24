#include "mon/arp.h"
#include <cmath>

namespace mon {

namespace {
inline int clampNote(int n) { return n < 0 ? 0 : (n > 127 ? 127 : n); }
}

void Arpeggiator::noteOn(uint8_t note, uint8_t vel) {
    note &= 0x7F;
    late_[note] = false;
    if (!running_) fresh_ = true;
    // Latch: nowy akord po puszczeniu wszystkich klawiszy zastepuje zapamietany.
    if (p_.hold && physDown_ == 0) heldCount_ = 0;
    if (!down_[note]) { down_[note] = true; ++physDown_; }
    for (int i = 0; i < heldCount_; ++i)
        if (held_[i].note == note) { held_[i].vel = vel; dirty_ = true; return; }
    holdVel_ = vel;                               // ostatnio wcisniety klawisz (zmierzone)
    if (heldCount_ < kMaxHeld) held_[heldCount_++] = {note, vel};
    dirty_ = true;
}

void Arpeggiator::noteOff(uint8_t note) {
    note &= 0x7F;
    if (down_[note]) { down_[note] = false; --physDown_; }
    if (p_.hold) return;
    if (fresh_) { late_[note] = true; return; }          // krotkie dotkniecie tez ma zagrac
    drop(note);
}

void Arpeggiator::drop(uint8_t note) {
    for (int i = 0; i < heldCount_; ++i)
        if (held_[i].note == note) {
            for (int j = i + 1; j < heldCount_; ++j) held_[j - 1] = held_[j];
            --heldCount_;
            dirty_ = true;
            return;
        }
}

void Arpeggiator::reset() {
    heldCount_ = physDown_ = seqLen_ = offCount_ = 0;
    for (bool& d : down_) d = false;
    for (bool& d : late_) d = false;
    fresh_ = false;
    running_ = false; dirty_ = true;
}

void Arpeggiator::allNotesOff(uint32_t frame, NoteSink& out) {
    for (int i = 0; i < offCount_; ++i) out.noteOff(frame, offs_[i].note);
    offCount_ = 0;
}

uint32_t Arpeggiator::rnd() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return rng_;
}

void Arpeggiator::rebuild() {
    dirty_ = false;
    // Hold wylaczony w trakcie: zostaja tylko fizycznie trzymane klawisze.
    if (!p_.hold) {
        int k = 0;
        for (int i = 0; i < heldCount_; ++i) if (down_[held_[i].note] || late_[held_[i].note]) held_[k++] = held_[i];
        heldCount_ = k;
    }

    for (int i = 0; i < heldCount_; ++i) sorted_[i] = held_[i];
    for (int i = 1; i < heldCount_; ++i) {             // insertion sort, max 16 elementow
        Held h = sorted_[i]; int j = i - 1;
        while (j >= 0 && sorted_[j].note > h.note) { sorted_[j + 1] = sorted_[j]; --j; }
        sorted_[j + 1] = h;
    }

    const int oct = p_.octaves < 1 ? 1 : (p_.octaves > 4 ? 4 : p_.octaves);
    const Held* src = (p_.mode == ArpMode::Ordered) ? held_ : sorted_;

    Held up[kMaxHeld * 4]; int U = 0;
    for (int o = 0; o < oct; ++o)
        for (int i = 0; i < heldCount_; ++i)
            up[U++] = {uint8_t(clampNote(src[i].note + 12 * o)), src[i].vel};

    seqLen_ = 0;
    auto push = [&](const Held& h) { seq_[seqLen_++] = h; };
    switch (p_.mode) {
    case ArpMode::Down:
        for (int i = U - 1; i >= 0; --i) push(up[i]);
        break;
    case ArpMode::UpDown:   // skrajne nuty raz: C E G E
        for (int i = 0; i < U; ++i) push(up[i]);
        for (int i = U - 2; i >= 1; --i) push(up[i]);
        break;
    case ArpMode::UpDown2:  // skrajne nuty dwa razy: C E G G E C
        for (int i = 0; i < U; ++i) push(up[i]);
        for (int i = U - 1; i >= 0; --i) push(up[i]);
        break;
    case ArpMode::DownUp:
        for (int i = U - 1; i >= 0; --i) push(up[i]);
        for (int i = 1; i <= U - 2; ++i) push(up[i]);
        break;
    case ArpMode::DownUp2:
        for (int i = U - 1; i >= 0; --i) push(up[i]);
        for (int i = 0; i < U; ++i) push(up[i]);
        break;
    default:                // Up, Ordered, Random, Step, Chord
        for (int i = 0; i < U; ++i) push(up[i]);
        break;
    }
    // seqIdx_ zostaje: dogrywanie klawiszy w trakcie nie cofa wzoru (zmierzone).
}

void Arpeggiator::flushOffFor(uint8_t note, uint32_t frame, NoteSink& out) {
    for (int i = 0; i < offCount_; ++i)
        if (offs_[i].note == note) {
            out.noteOff(frame, note);
            offs_[i] = offs_[--offCount_];
            return;
        }
}

void Arpeggiator::emitNote(double t, uint32_t frame, int note, uint8_t vel, double dur, NoteSink& out) {
    const uint8_t n = uint8_t(clampNote(note));
    flushOffFor(n, frame, out);                  // ta sama nuta jeszcze brzmi: najpierw off
    out.noteOn(frame, n, vel ? vel : 1);
    const double g = dur < 1.0 ? 1.0 : dur;
    if (offCount_ < kMaxOffs) offs_[offCount_++] = {t + g, n};
}

void Arpeggiator::tick(double t, uint32_t frame, NoteSink& out) {
    const double len = stepLength();
    const int steps = p_.steps < 1 ? 1 : (p_.steps > 16 ? 16 : p_.steps);
    const ArpStep& st = p_.pattern[stepIdx_ % steps];
    shown_ = stepIdx_ % steps;

    // Nastepny krok: siatka + swing na co drugim takcie.
    gridTime_ += len;
    ++tickCount_;
    stepIdx_ = (stepIdx_ + 1) % steps;
    nextTick_ = gridTime_ + ((tickCount_ & 1u) ? double(p_.swing) * len : 0.0);

    if (seqLen_ == 0) return;
    // Hold i transpozycja kroku dzialaja tylko w Step i Chord, a velocity 0 pauzuje tylko przy zrodlach z kroku.
    const bool pattern = p_.mode == ArpMode::Step || p_.mode == ArpMode::Chord;
    const bool stepVel = p_.velSource >= VelocitySource::Step;
    const bool lastStep = p_.wrap > 0 ? ++wrapCount_ >= p_.wrap : stepIdx_ == 0;   // koniec wzoru
    auto advance = [&] {
        if (!lastStep) return;
        if (pattern) ++chordOct_;
        if (p_.wrap > 0) { wrapCount_ = 0; seqIdx_ = 0; stepIdx_ = 0; }
    };
    if (stepVel && st.velocity == 0) { advance(); return; }                        // pauza
    // Hold: do nastepnego kroku plus 1 probka zakladki, zeby glos mono przeszedl legato.
    const double noteLen = (pattern && st.hold) ? (nextTick_ - t) + 1.0 : (nextTick_ - t) * double(p_.gate);

    const int tr = (pattern ? st.transpose : 0) + p_.transpose;
    const int oct = p_.octaves < 1 ? 1 : (p_.octaves > 4 ? 4 : p_.octaves);

    auto velFor = [&](uint8_t keyVel) -> uint8_t {
        switch (p_.velSource) {
        case VelocitySource::Hold:     return holdVel_;
        case VelocitySource::Step:     return st.velocity;
        case VelocitySource::StepKey:  return uint8_t((keyVel * st.velocity) / 127);
        case VelocitySource::StepHold: return uint8_t((holdVel_ * st.velocity) / 127);
        default:                       return keyVel;
        }
    };

    switch (p_.mode) {
    case ArpMode::Chord:                          // oktawa zmienia sie po calym wzorze
        for (int i = 0; i < heldCount_; ++i)
            emitNote(t, frame, sorted_[i].note + 12 * (chordOct_ % oct) + tr, velFor(sorted_[i].vel), noteLen, out);
        break;
    case ArpMode::Step: {                         // ostatnio nacisniety klawisz (wzorzec: ostatni albo najwyzszy)
        const Held& h = held_[heldCount_ - 1];
        emitNote(t, frame, h.note + 12 * (chordOct_ % oct) + tr, velFor(h.vel), noteLen, out);
        break;
    }
    case ArpMode::Random: {
        const Held& h = seq_[rnd() % uint32_t(seqLen_)];
        emitNote(t, frame, h.note + tr, velFor(h.vel), noteLen, out);
        break;
    }
    default: {
        if (seqIdx_ >= seqLen_) seqIdx_ = 0;
        const Held& h = seq_[seqIdx_];
        emitNote(t, frame, h.note + tr, velFor(h.vel), noteLen, out);
        ++seqIdx_;
        break;
    }
    }

    advance();
}

void Arpeggiator::process(uint32_t frames, NoteSink& out) {
    if (dirty_) rebuild();

    const bool lock = locked_ && p_.rateSeconds <= 0.f;
    const double spb = double(sr_) * 60.0 / double(bpm_), rate = double(p_.rateBeats);
    if (!running_ && heldCount_ > 0) {
        running_ = true;
        gridTime_ = nextTick_ = double(now_);
        origin_ = beat_;                         // sam zegar: start od razu, siatka od tej chwili
        if (lock && onGrid_) {                   // sekwencer gra: tuz po linii gramy od razu, inaczej na nastepnej
            const double x = beat_ / rate, late = x - std::floor(x);
            origin_ = 0.0;
            gridTime_ -= late * rate * spb;
            if (late > 0.35) gridTime_ += rate * spb;
            nextTick_ = gridTime_;
        }
        stepIdx_ = seqIdx_ = wrapCount_ = chordOct_ = 0;
        tickCount_ = 0;
    } else if (running_ && heldCount_ == 0) {
        running_ = false;                        // zaplanowane note-off i tak dojda
    }

    if (running_ && lock) {                      // dociagniecie siatki do zegara
        const double g = beat_ + (gridTime_ - double(now_)) / spb;
        if (!wasLocked_) origin_ = onGrid_ ? 0.0 : g;
        const double x = (g - origin_) / rate, err = (std::floor(x + 0.5) - x) * rate * spb;
        gridTime_ += err; nextTick_ += err;
    }
    wasLocked_ = lock;

    const double start = double(now_);
    const double end = start + frames;
    for (;;) {
        int oi = -1; double ot = 1e300;
        for (int i = 0; i < offCount_; ++i) if (offs_[i].t < ot) { ot = offs_[i].t; oi = i; }
        const double tt = running_ ? nextTick_ : 1e300;
        const double t = ot <= tt ? ot : tt;
        if (t >= end) break;
        uint32_t f = t <= start ? 0u : uint32_t(t - start);
        if (f >= frames) f = frames - 1;
        if (ot <= tt) {                          // przy rownym czasie najpierw off
            out.noteOff(f, offs_[oi].note);
            offs_[oi] = offs_[--offCount_];
        } else {
            tick(t, f, out);
            if (fresh_) {
                fresh_ = false;
                for (int n = 0; n < 128; ++n) if (late_[n]) { late_[n] = false; drop(uint8_t(n)); }
                if (dirty_) rebuild();
                if (heldCount_ == 0) running_ = false;
            }
        }
    }
    now_ += frames;
}

} // namespace mon
