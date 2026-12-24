// Monsterator - arpeggiator
// Przenosny C++17: bez alokacji, bez OS, bez wyjatkow. Ten sam kod na STM32 i w symulatorze na Windows.
#pragma once
#include <cstdint>

namespace mon {

// Kolejnosc jak w banku brzmien (numer = parametr 9 * 9).
enum class ArpMode : uint8_t {
    Up, Down, UpDown, UpDown2, DownUp, DownUp2, Random, Ordered, Step, Chord, Count
};

// Kolejnosc jak w banku (numer = parametr 12 * 4). Hold i Step (1, 2) to nazwy jeszcze niepotwierdzone.
enum class VelocitySource : uint8_t {
    Key,       // velocity granego klawisza
    Hold,      // velocity ostatnio wcisnietego klawisza, wspolna dla wszystkich nut
    Step,      // velocity z kroku wzoru
    StepKey,   // krok * klawisz / 127   TODO(weryfikacja): sposob laczenia
    StepHold   // krok * hold / 127
};

struct ArpStep {
    uint8_t velocity  = 100;  // 0 = pauza
    int8_t  transpose = 0;    // polton
    bool    hold      = false; // nuta trwa az do nastepnego kroku (legato), gate nie dziala
};

struct ArpParams {
    ArpMode mode      = ArpMode::Up;
    uint8_t octaves   = 1;      // 1..4
    uint8_t wrap      = 0;      // 0 = wylaczone; N = po N nutach wzor zaczyna sie od nowa
    float   rateBeats = 0.25f;  // dlugosc kroku w cwiercnutach (1/16 = 0.25)
    float   rateSeconds = 0.f;  // >0: czas kroku niezalezny od tempa (Sync wylaczony)
    float   gate      = 0.5f;   // 0..1 dlugosci kroku
    float   swing     = 0.0f;   // opoznienie co drugiego kroku (ulamek kroku); oryginal: procent / 300
    uint8_t steps     = 16;     // 1..16
    VelocitySource velSource = VelocitySource::Key;
    bool    hold      = false;  // latch: gra dalej po puszczeniu klawiszy
    int8_t  transpose = 0;
    ArpStep pattern[16];
};

class NoteSink {
public:
    virtual void noteOn(uint32_t frame, uint8_t note, uint8_t velocity) = 0;
    virtual void noteOff(uint32_t frame, uint8_t note) = 0;
protected:
    ~NoteSink() = default;
};

// Polozenie w takcie wedlug zegara MIDI (24 impulsy na cwiercnute). Impulsy drza, wiec polozenie plynie rownym
// tempem i jest tylko lagodnie dociagane do nich.
class MidiClock {
public:
    void start()    { count_ = -1; armed_ = true; }      // zero wypada na najblizszym impulsie
    void resume()   { armed_ = true; }
    void stop()     { running_ = armed_ = false; }
    void locate(int sixteenths) { count_ = sixteenths * 6 - 1; }
    void lost()     { locked_ = running_ = armed_ = false; }
    bool pulse() {                                       // true: wlasnie ruszyl transport
        ++count_;
        const double b = count_ / 24.0, e = b - pos_;
        const bool go = armed_;
        if (go || !locked_ || e > 0.25 || e < -0.25) pos_ = b; else pos_ += 0.12 * e;
        locked_ = true;
        if (go) { armed_ = false; running_ = true; }
        return go;
    }
    void advance(double beats) { if (locked_) pos_ += beats; }
    bool locked() const  { return locked_; }
    bool running() const { return running_; }
    double pos() const   { return pos_; }                // cwiercnuty
private:
    int count_ = -1;
    double pos_ = 0;
    bool locked_ = false, running_ = false, armed_ = false;
};

class Arpeggiator {
public:
    static constexpr int kMaxHeld = 16;
    static constexpr int kMaxSeq  = kMaxHeld * 4 * 2;
    static constexpr int kMaxOffs = 48;

    void setSampleRate(float sr) { sr_ = sr; }
    void setTempo(float bpm)     { bpm_ = bpm < 20.f ? 20.f : bpm; }
    ArpParams&       params()       { dirty_ = true; return p_; }
    const ArpParams& params() const { return p_; }

    // Zdarzenia z klawiatury, wywolywane przed process().
    void noteOn(uint8_t note, uint8_t velocity);
    void noteOff(uint8_t note);

    // Przesuwa czas o 'frames' probek i wysyla nuty do 'out' z dokladnoscia do probki.
    void process(uint32_t frames, NoteSink& out);

    // Przed kazdym process(): polozenie zegara. Gdy sekwencer gra, kroki leza na jego siatce;
    // gdy tylko nadaje zegar, siatka zaczyna sie od nacisnietego klawisza, ale nie rozjezdza sie z zegarem.
    void sync(const MidiClock& c) { locked_ = c.locked(); onGrid_ = c.running(); beat_ = c.pos(); }
    void restart() { running_ = false; }                 // Start w sekwencerze: wzor od poczatku

    void allNotesOff(uint32_t frame, NoteSink& out);
    void reset();

    int currentStep() const { return running_ ? shown_ : -1; }   // krok wzoru, ktory wlasnie gra (do pokazania)
    int sequenceLength() const { return seqLen_; }

private:
    struct Held { uint8_t note, vel; };
    struct Off  { double t; uint8_t note; };

    double stepLength() const { return p_.rateSeconds > 0.f ? double(sr_) * double(p_.rateSeconds) : double(sr_) * 60.0 / double(bpm_) * double(p_.rateBeats); }
    void rebuild();
    void tick(double t, uint32_t frame, NoteSink& out);
    void emitNote(double t, uint32_t frame, int note, uint8_t vel, double dur, NoteSink& out);
    void flushOffFor(uint8_t note, uint32_t frame, NoteSink& out);
    uint32_t rnd();

    ArpParams p_;
    float sr_ = 48000.f, bpm_ = 120.f;

    Held held_[kMaxHeld]; int heldCount_ = 0;
    uint8_t holdVel_ = 100;
    bool down_[128] = {}; int physDown_ = 0;
    bool late_[128] = {}, fresh_ = false;                // puszczone, zanim zagral pierwszy krok
    void drop(uint8_t note);

    Held seq_[kMaxSeq]; int seqLen_ = 0;
    Held sorted_[kMaxHeld];

    Off offs_[kMaxOffs]; int offCount_ = 0;

    uint64_t now_ = 0;
    double gridTime_ = 0, nextTick_ = 0;
    double beat_ = 0, origin_ = 0; bool locked_ = false, onGrid_ = false, wasLocked_ = false;
    bool running_ = false, dirty_ = true;
    int shown_ = 0;
    int stepIdx_ = 0, seqIdx_ = 0, wrapCount_ = 0, chordOct_ = 0;
    uint32_t tickCount_ = 0, rng_ = 0x12345678u;
};

} // namespace mon
