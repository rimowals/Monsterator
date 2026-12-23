// Render z pliku zadan (tworza go narzedzia w tools/). Kazde zadanie:
//   job <plik.f32> <sekundy> <bpm>
//   raw <244 liczby>
//   note <nuta> <velocity> <start s> <koniec s>   (dowolnie wiele)
//   end
// Wynik: surowe float32 stereo, 48 kHz.
#include "mon/synth.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("uzycie: monrender zadania.txt"); return 2; }
    std::ifstream in(argv[1]);
    auto wt = std::make_unique<mon::WaveTables>(); wt->build();
    auto syn = std::make_unique<mon::Synth>();
    auto fx = std::make_unique<mon::FxMemory>();
    struct Ev { long at; int note, vel; };
    std::string line, file; double dur = 1, bpm = 120, total = 0, cpu = 0;
    std::vector<float> raw; std::vector<Ev> ev;
    while (std::getline(in, line)) {
        std::istringstream s(line); std::string k; s >> k;
        if (k == "job") { s >> file >> dur >> bpm; raw.clear(); ev.clear(); }
        else if (k == "raw") { float x; while (s >> x) raw.push_back(x); }
        else if (k == "note") { int n, v; double a, b; s >> n >> v >> a >> b; ev.push_back({long(a * 48000), n, v}); ev.push_back({long(b * 48000), n, 0}); }
        else if (k == "end") {
            if (raw.size() != size_t(mon::kRawParams)) { std::printf("zle dane: %s\n", file.c_str()); return 1; }
            std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.at < b.at; });
            mon::Patch p; mon::decodePatch(raw.data(), "", p);
            syn->init(wt.get(), fx.get(), 48000.f); syn->setTempo(float(bpm)); syn->setPatch(p);
            const long N = long(dur * 48000); std::vector<float> l(size_t(N), 0.f), r(size_t(N), 0.f);
            size_t e = 0;
            const auto t0 = std::chrono::steady_clock::now();
            for (long i = 0; i < N;) {
                while (e < ev.size() && ev[e].at <= i) { ev[e].vel ? syn->noteOn(ev[e].note, ev[e].vel) : syn->noteOff(ev[e].note); ++e; }
                long n = std::min(N - i, 256L); if (e < ev.size()) n = std::min(n, ev[e].at - i);
                syn->render(&l[size_t(i)], &r[size_t(i)], int(n)); i += n;
            }
            cpu += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); total += dur;
            std::ofstream o(file, std::ios::binary);
            for (long i = 0; i < N; ++i) { o.write(reinterpret_cast<char*>(&l[size_t(i)]), 4); o.write(reinterpret_cast<char*>(&r[size_t(i)]), 4); }
        }
    }
    std::printf("%.0f s dzwieku w %.1f s\n", total, cpu);
    return 0;
}
