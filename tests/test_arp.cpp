// Testy arpeggiatora: g++ (Makefile) albo CMake (cel test_arp).
#include "mon/arp.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mon;

struct Ev { uint64_t t; bool on; int note; int vel; };

struct Rec : NoteSink {
    std::vector<Ev> ev; uint64_t base = 0;
    void noteOn(uint32_t f, uint8_t n, uint8_t v) override { ev.push_back({base + f, true, n, v}); }
    void noteOff(uint32_t f, uint8_t n) override { ev.push_back({base + f, false, n, 0}); }
    std::vector<int> ons() const { std::vector<int> r; for (auto& e : ev) if (e.on) r.push_back(e.note); return r; }
    std::vector<uint64_t> onTimes() const { std::vector<uint64_t> r; for (auto& e : ev) if (e.on) r.push_back(e.t); return r; }
};

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const uint32_t kStep = 6000;   // 48 kHz, 120 BPM, 1/16

static void run(Arpeggiator& a, Rec& r, uint32_t total, uint32_t block = 64) {
    for (uint32_t done = 0; done < total;) {
        const uint32_t n = (total - done) < block ? (total - done) : block;
        a.process(n, r); r.base += n; done += n;
    }
}

static Arpeggiator make(ArpMode m, std::initializer_list<int> notes, int oct = 1) {
    Arpeggiator a; a.setSampleRate(48000); a.setTempo(120);
    a.params().mode = m; a.params().octaves = uint8_t(oct);
    for (int n : notes) a.noteOn(uint8_t(n), 100);
    return a;
}

static std::vector<int> first(const std::vector<int>& v, size_t n) { return {v.begin(), v.begin() + (v.size() < n ? v.size() : n)}; }

static void test(const char* name, void (*fn)()) { int f0 = fails; fn(); std::printf("%s %s\n", fails == f0 ? "ok  " : "FAIL", name); }

int main() {
    test("Up C-E-G, czasy i gate", [] {
        auto a = make(ArpMode::Up, {60, 64, 67}); Rec r; run(a, r, kStep * 6);
        CHECK(first(r.ons(), 6) == (std::vector<int>{60, 64, 67, 60, 64, 67}));
        auto t = r.onTimes(); CHECK(t.size() >= 2 && t[0] == 0 && t[1] == kStep);
        CHECK(!r.ev[1].on && r.ev[1].t == kStep / 2);       // gate 50%
    });
    test("Down", [] {
        auto a = make(ArpMode::Down, {60, 64, 67}); Rec r; run(a, r, kStep * 3);
        CHECK(first(r.ons(), 3) == (std::vector<int>{67, 64, 60}));
    });
    test("UpDown (skrajne raz)", [] {
        auto a = make(ArpMode::UpDown, {60, 64, 67}); Rec r; run(a, r, kStep * 8);
        CHECK(first(r.ons(), 8) == (std::vector<int>{60, 64, 67, 64, 60, 64, 67, 64}));
    });
    test("UpDown2 (skrajne dwa razy)", [] {
        auto a = make(ArpMode::UpDown2, {60, 64, 67}); Rec r; run(a, r, kStep * 6);
        CHECK(first(r.ons(), 6) == (std::vector<int>{60, 64, 67, 67, 64, 60}));
    });
    test("DownUp", [] {
        auto a = make(ArpMode::DownUp, {60, 64, 67}); Rec r; run(a, r, kStep * 4);
        CHECK(first(r.ons(), 4) == (std::vector<int>{67, 64, 60, 64}));
    });
    test("Ordered (kolejnosc nacisniecia)", [] {
        auto a = make(ArpMode::Ordered, {67, 60, 64}); Rec r; run(a, r, kStep * 3);
        CHECK(first(r.ons(), 3) == (std::vector<int>{67, 60, 64}));
    });
    test("Octave 2", [] {
        auto a = make(ArpMode::Up, {60, 64, 67}, 2); Rec r; run(a, r, kStep * 6);
        CHECK(first(r.ons(), 6) == (std::vector<int>{60, 64, 67, 72, 76, 79}));
    });
    test("Wrap 4 przy 2 oktawach", [] {
        auto a = make(ArpMode::Up, {60, 64, 67}, 2); a.params().wrap = 4; Rec r; run(a, r, kStep * 8);
        CHECK(first(r.ons(), 8) == (std::vector<int>{60, 64, 67, 72, 60, 64, 67, 72}));
    });
    test("Pauza (velocity 0) tylko przy zrodle z kroku, nie zjada nuty", [] {
        for (auto src : {VelocitySource::Key, VelocitySource::Step}) {
            auto a = make(ArpMode::Up, {60, 64, 67}); a.params().velSource = src; a.params().pattern[1].velocity = 0;
            Rec r; run(a, r, kStep * 3);
            auto t = r.onTimes(); CHECK(t.size() >= 2 && t[1] == (src == VelocitySource::Key ? 1u : 2u) * kStep);
            CHECK(first(r.ons(), 2) == (std::vector<int>{60, 64}));
        }
    });
    test("Step: ostatni klawisz, transpozycja, oktawa po calym wzorze", [] {
        auto a = make(ArpMode::Step, {60, 64}, 2); a.params().pattern[1].transpose = 7; Rec r; run(a, r, kStep * 17);
        auto o = r.ons(); CHECK(o.size() == 17 && o[0] == 64 && o[1] == 71 && o[15] == 64 && o[16] == 76);
    });
    test("Up ignoruje hold i transpozycje krokow", [] {
        auto a = make(ArpMode::Up, {60, 64}); a.params().pattern[1].transpose = 7; a.params().pattern[1].hold = true;
        Rec r; run(a, r, kStep * 3);
        CHECK(first(r.ons(), 3) == (std::vector<int>{60, 64, 60}));
        for (auto& e : r.ev) if (!e.on && e.note == 64) { CHECK(e.t == kStep + kStep / 2); break; }
    });
    test("Hold w kroku: wlasna nuta trwa do nastepnego kroku, z zakladka", [] {
        auto a = make(ArpMode::Step, {60}); a.params().pattern[1].hold = true; a.params().pattern[1].transpose = 4;
        Rec r; run(a, r, kStep * 3);
        CHECK(first(r.ons(), 3) == (std::vector<int>{60, 64, 60}));
        for (auto& e : r.ev) if (!e.on && e.note == 64) { CHECK(e.t == 2 * kStep + 1); break; }
    });
    test("Velocity z kroku", [] {
        auto a = make(ArpMode::Up, {60}); a.params().velSource = VelocitySource::Step;
        a.params().pattern[0].velocity = 40; Rec r; run(a, r, kStep);
        CHECK(!r.ev.empty() && r.ev[0].vel == 40);
    });
    test("Zrodla velocity: Key, Hold, Step, Step+Key, Step+Hold", [] {
        const int want[5] = {50, 50, 64, 25, 25};       // druga nuta: klawisz 50 (takze ostatni wcisniety), krok 64
        for (int s = 0; s < 5; ++s) {
            Arpeggiator a; a.setSampleRate(48000); a.setTempo(120);
            a.params().velSource = VelocitySource(s); a.params().pattern[1].velocity = 64;
            a.noteOn(60, 100); a.noteOn(64, 50);
            Rec r; run(a, r, kStep * 2);
            std::vector<int> v; for (auto& e : r.ev) if (e.on) v.push_back(e.vel);
            CHECK(v.size() == 2 && v[1] == want[s]);
        }
    });
    test("Zegar MIDI: 10 minut bez rozjazdu, drzenie tlumione", [] {
        // Prawdziwe tempo 120.1, arpeggiator mysli, ze 120. Impulsy drza o +/- 1.5 ms.
        for (int run = 0; run < 2; ++run) {
            Arpeggiator a; a.setSampleRate(48000); a.setTempo(120); a.params().rateBeats = 0.25f;
            MidiClock c; const double pulse = 48000 * 60 / 120.1 / 24; double next = 0; uint32_t rng = 1;
            if (run) c.start();
            long now = 0, worst = 0, count = 0; bool down = false; long origin = 0;
            while (now < 48000L * 600) {
                rng = rng * 1664525u + 1013904223u;
                while (next + double(rng >> 16) / 65536.0 * 144 - 72 <= double(now)) { if (c.pulse()) a.restart(); next += pulse; }
                if (!down && now > 48000) { a.noteOn(60, 100); down = true; origin = now; }
                Rec r; a.sync(c); a.process(32, r); c.advance(32 * 120.0 / (60 * 48000.0));
                for (auto& e : r.ev) if (e.on) {
                    const double x = (double(now + long(e.t)) - (run ? 0 : double(origin))) / (pulse * 6);
                    const long d = long(std::fabs(x - std::floor(x + .5)) * pulse * 6); if (count > 8 && d > worst) worst = d; ++count;
                }
                now += 32;
            }
            CHECK(count > 4790 && count < 4815); std::printf("     %s: %ld krokow, najgorsze odchylenie %.2f ms\n", run ? "transport gra" : "sam zegar", count, double(worst) / 48.0); CHECK(worst < 120);      // 2.5 ms po 10 minutach
        }
    });
    test("Krotkie dotkniecie gra raz i sie konczy", [] {
        Arpeggiator a; a.setSampleRate(48000); a.setTempo(120);
        a.noteOn(60, 100); a.noteOff(60);
        Rec r; run(a, r, kStep * 4); CHECK(r.ons() == (std::vector<int>{60})); CHECK(r.ev.size() == 2);
        a.noteOn(62, 100); a.noteOn(65, 100); a.noteOff(65); run(a, r, kStep * 3);
        a.noteOff(62); const size_t k = r.ev.size(); run(a, r, kStep * 3); CHECK(k > 4 && r.ev.size() <= k + 1);
    });
    test("Numery trybow zgodne z bankiem", [] {
        CHECK(int(ArpMode::DownUp) == 4 && int(ArpMode::Random) == 6 && int(ArpMode::Ordered) == 7);
        CHECK(int(ArpMode::Step) == 8 && int(ArpMode::Chord) == 9);
    });
    test("Chord", [] {
        auto a = make(ArpMode::Chord, {60, 64, 67}); Rec r; run(a, r, kStep);
        CHECK(first(r.ons(), 3) == (std::vector<int>{60, 64, 67}));
        auto t = r.onTimes(); CHECK(t.size() == 3 && t[0] == 0 && t[2] == 0);
    });
    test("Swing 25%", [] {
        auto a = make(ArpMode::Up, {60, 64}); a.params().swing = 0.25f; Rec r; run(a, r, kStep * 3);
        auto t = r.onTimes(); CHECK(t.size() >= 3 && t[1] == kStep + kStep / 4 && t[2] == 2 * kStep);
    });
    test("Hold (latch) gra po puszczeniu, nowy akord zastepuje", [] {
        auto a = make(ArpMode::Up, {60, 64}); a.params().hold = true;
        Rec r; run(a, r, kStep);
        a.noteOff(60); a.noteOff(64); run(a, r, kStep * 2);
        CHECK(first(r.ons(), 3) == (std::vector<int>{60, 64, 60}));
        a.noteOn(70, 100); Rec r2; run(a, r2, kStep * 2);
        auto o = r2.ons(); CHECK(!o.empty() && o[0] == 70);
    });
    test("Bez hold: puszczenie zatrzymuje i nie zostawia wiszacych nut", [] {
        auto a = make(ArpMode::Up, {60, 64}); Rec r; run(a, r, kStep);
        a.noteOff(60); a.noteOff(64); run(a, r, kStep * 3);
        int on = 0, off = 0; for (auto& e : r.ev) (e.on ? on : off)++;
        CHECK(on == 1 && off == 1);
    });
    test("Wynik nie zalezy od rozmiaru bloku", [] {
        auto a = make(ArpMode::UpDown, {60, 63, 67}, 2); a.params().swing = 0.2f;
        auto b = make(ArpMode::UpDown, {60, 63, 67}, 2); b.params().swing = 0.2f;
        Rec ra, rb; run(a, ra, kStep * 20, 32); run(b, rb, kStep * 20, 500);
        CHECK(ra.ons() == rb.ons() && ra.onTimes() == rb.onTimes());
    });

    std::printf(fails ? "\n%d bledow\n" : "\nwszystko OK\n", fails);
    return fails ? 1 : 0;
}
