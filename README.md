# Monsterator

Własny syntezator VA (virtual analog) na **STM32H7S78-DK**, zasilony moją bazą brzmień
(512 presetów, FactoryBank1.fxb).

- Silnik i arpeggiator to własny kod. Nic nie jest dekompilowane.
- Bank brzmień konwertuję lokalnie z plików presetów, które sam zapisuję. **Bank nie trafia do repozytorium.**
- Sterowanie z SeqH7 po MIDI: Bank Select (podbanki A–D) i Program Change (0–127).

## Struktura

| Folder | Zawartość |
|---|---|
| `core/` | przenośny C++17 (bez alokacji i OS): arpeggiator, głos, filtr, efekty |
| `tests/` | testy jednostkowe uruchamiane na PC |
| `tools/` | narzędzia na PC: `fxbinfo.py` (odczyt i porównanie .fxp/.fxb), `make_bank.py` (bank dla płytki), pomiary na próbkach |
| `host/` | `monrender`: render z linii poleceń do porównań |
| `firmware/` | program na płytkę, opis i wgrywanie: `firmware/README.md` |
| `docs/` | architektura, decyzje, projekt UI |
| `bank/` | lokalnie: Twój .fxb i presety testowe (ignorowane przez Git) |

## Testy

Linux, WSL lub MinGW:

```
g++ -std=c++17 -O2 -Wall -Wextra -Icore/include core/src/*.cpp tests/test_arp.cpp -o test_arp && ./test_arp
g++ -std=c++17 -O2 -Wall -Wextra -Icore/include core/src/*.cpp tests/test_dsp.cpp -o test_dsp && ./test_dsp
g++ -std=c++17 -O2 -Wall -Wextra -Icore/include core/src/*.cpp tests/test_fx.cpp -o test_fx && ./test_fx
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
- [x] Pełny głos: obwiednie, LFO, modulacje, mono legato, portamento; bank gra: `tools/render_bank.py`
- [x] Efekty: distortion, phaser, chorus, EQ, delay, reverb, kompresor, dostrojone na 110 próbkach
- [x] Firmware: WM8904, MIDI IN, USB host, ekran 800×480 z dotykiem; budowanie sprawdzone
- [ ] Pierwsze uruchomienie na płytce i pomiar cykli (ekran INFO)
- [ ] Edycja wszystkich parametrów i zapis własnych brzmień
