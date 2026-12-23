# Monsterator

Własny syntezator VA (virtual analog) na **STM32H7S78-DK**, zasilony moją bazą brzmień
(512 presetów, FactoryBank1.fxb).

- Silnik i arpeggiator to własny kod. Nic nie jest dekompilowane.
- Bank brzmień konwertuję lokalnie z plików presetów, które sam zapisuję. **Bank nie trafia do repozytorium.**
- Sterowanie z SeqH7 po MIDI: Bank Select (podbanki A–D) i Program Change (0–127).

## Struktura

| Folder | Zawartość |
|---|---|
| `core/` | przenośny C++17 (bez alokacji i OS): arpeggiator, potem silnik DSP |
| `tests/` | testy jednostkowe uruchamiane na PC |
| `tools/` | narzędzia na PC: `fxbinfo.py` (odczyt i porównanie .fxp/.fxb), potem konwerter banku |
| `host/` | symulator na Windows (audio + MIDI), w przygotowaniu |
| `firmware/` | projekt STM32CubeIDE, w przygotowaniu |
| `docs/` | architektura, decyzje, projekt UI |
| `bank/` | lokalnie: Twój .fxb i presety testowe (ignorowane przez Git) |

## Testy

Linux, WSL lub MinGW:

```
g++ -std=c++17 -O2 -Wall -Wextra -Icore/include core/src/*.cpp tests/test_arp.cpp -o test_arp && ./test_arp
g++ -std=c++17 -O2 -Wall -Wextra -Icore/include core/src/*.cpp tests/test_dsp.cpp -o test_dsp && ./test_dsp
```

Windows z CMake (Visual Studio lub MinGW):

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

## Stan

- [x] Arpeggiator: 10 trybów, oktawy, wrap, gate, swing, 16 kroków (velocity, transpozycja, legato), hold, czas co do próbki
- [x] `fxbinfo.py`: odczyt kontenera FXP/FXB, porównywanie presetów
- [x] Odczyt banku i statystyka brzmień: `tools/bankdump.py`
- [x] Mapa parametrów (`docs/PARAMETERS.md`); podgląd brzmienia: `bankdump.py ... --show NR`
- [x] Skale fizyczne zmierzone na próbkach (`tools/render_reference.py`), porównanie: `tools/compare_reference.py`
- [x] Oscylator unisono i filtr 12/24 dB w `core/`, render z linii poleceń: `host/monrender.cpp`
- [ ] Pomiar na płytce: program gotowy w `firmware/bench/`, czeka na uruchomienie
- [x] Pełny głos: obwiednie, LFO, modulacje, mono legato, portamento; bank gra: `tools/render_bank.py`
- [ ] Efekty: distortion, phaser, chorus, EQ, delay, reverb, kompresor
- [ ] Symulator na żywo w `host/` (audio + MIDI)
- [ ] Firmware: I2S/WM8904, MIDI IN, ekran 800×480
