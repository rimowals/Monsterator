# Pomiar wydajności na STM32H7S78-DK

Cel: zastąpić szacunki prawdziwą liczbą cykli na próbkę. Nie wymaga audio, MIDI ani ekranu.

1. W STM32CubeIDE weź działający projekt płytki (C++), np. kopię szablonu z SeqH7, z zegarem CPU 600 MHz.
2. Dodaj do kompilacji `core/src/osc.cpp`, `core/src/filter.cpp`, `firmware/bench/mon_bench.cpp`,
   a do ścieżek nagłówków `core/include` i `firmware/bench`.
3. Opcje kompilatora C++: `-O3 -ffast-math -std=c++17 -fno-exceptions -fno-rtti`. **Nie mierz w konfiguracji Debug (-O0).**
4. W skrypcie linkera dodaj w `SECTIONS` (nazwa regionu DTCM zależy od Twojego pliku .ld; potrzeba ok. 145 KB):

```
.dtcm_bss (NOLOAD) : { . = ALIGN(8); *(.dtcm_bss*) . = ALIGN(8); } >DTCM
```

   Jeśli DTCM jest za mały lub zajęty, zdefiniuj `MON_DTCM` jako puste. Tablice trafią do zwykłego SRAM, wynik będzie gorszy.
   Sekcja jest NOLOAD: leżą w niej tylko tablice i bufory, które program sam wypełnia.
5. W `main.c`, po `SystemClock_Config()` i włączeniu I-Cache i D-Cache:

```c
#include "mon_bench.h"
mon_bench_run();
```

6. Zatrzymaj debugger za tym wywołaniem i odczytaj `g_mon_bench`.

## Oczekiwania (analiza statyczna, bez opóźnień pamięci)

| Pole | Szacunek |
|---|---|
| `per_voice` | ok. 25 cykli |
| `filter24` | ok. 170 cykli |
| `note_heavy` | ok. 1100 cykli |

Budżet: 12 500 cykli na próbkę przy 600 MHz i 48 kHz, bezpiecznie 8 750.
