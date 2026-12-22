# Monsterator

Własny syntezator VA (virtual analog) na **STM32H7S78-DK**, zasilony moją bazą brzmień
(512 presetów, jeden bank .fxb).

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
g++ -std=c++17 -O2 -Wall -Wextra -Icore/include core/src/arp.cpp tests/test_arp.cpp -o test_arp && ./test_arp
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
- [ ] Mapa parametrów banku (z porównań presetów)
- [ ] Statystyka 512 brzmień: unisono, filtry, modulacje, efekty
- [ ] Test wydajności na płytce: 1 oscylator × 8 unisono + filtr
- [ ] Silnik DSP w `core/` + symulator `host/`
- [ ] Firmware: I2S/WM8904, MIDI IN, ekran 800×480
