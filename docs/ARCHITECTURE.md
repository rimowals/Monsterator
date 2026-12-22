# Architektura

## Zasady

1. **Jeden kod w dwóch miejscach.** `core/` kompiluje się bez zmian na STM32 i na PC.
   Bez `new`/`malloc`, wyjątków, RTTI i zależności od OS.
2. **Najpierw na PC.** Każdy moduł ma testy i działa w symulatorze, zanim trafi na płytkę.
3. **Bank konwertowany raz, na PC.** Płytka zna wyłącznie własny format brzmienia (`Patch`), nie format .fxb.
4. **Mierzalna wierność.** Arpeggiator porównujemy nuta po nucie z nagraniami MIDI z oryginału,
   a brzmienie przez porównanie renderów.

## Przepływ sygnału (cel)

```
MIDI IN / USB ──► wejście nut ──► Arpeggiator ──► przydział głosów ──► Głos ×N
                                                                     │
               Part A: OSC A1, A2 (unisono ≤8) ─► Filtr A ─┐         │
               Part B: OSC B1, B2 (unisono ≤8) ─► Filtr B ─┴► AMP ◄──┘
                                                               │
                                     Master FX: DIST, CHO, PHA, EQ, DLY, REV, CMP ─► I2S (WM8904)
```

## Budżet CPU (szacunek do potwierdzenia pomiarem)

48 kHz → 12 500 cykli na próbkę przy 600 MHz, z czego bezpiecznie ok. 70% dla audio.
Polifonia dynamiczna: lekkie brzmienia do 16 nut, ciężkie 6–8. Konwerter oznacza brzmienia,
które trzeba odchudzić (np. unisono 8 → 6).

## Arpeggiator (`core/include/mon/arp.h`)

- Wejście: noteOn/noteOff i tempo. Wyjście: zdarzenia nut z pozycją w buforze (`NoteSink`).
- Wynik nie zależy od rozmiaru bloku audio (jest na to test).
- Kolejność zdarzeń w tej samej chwili: najpierw note-off, potem note-on.
- Pauza (velocity 0) zużywa krok, ale nie przesuwa kolejności nut.
- Legato (`hold` w kroku): poprzednia nuta trwa przez kolejne kroki z hold, a gate liczy się w ostatnim z nich.

### Do potwierdzenia na nagraniach z oryginału

- Tryb Step: czy bierze najniższą trzymaną nutę i jak w nim działają oktawy.
- Wrap: czy zeruje też licznik oktaw.
- Start: natychmiast po naciśnięciu czy na siatce tempa (dziś: natychmiast).
- Latch: zachowanie przy dogrywaniu nut do trzymanego akordu.
- Swing: czy oryginał go ma (jeśli nie, zostaje jako rozszerzenie).

## Bank brzmień

1. `tools/fxbinfo.py info bank.fxb`: format kontenera, rozmiar bloku danych, czy jest kompresja.
2. Presety różniące się jednym parametrem → `fxbinfo.py diff` → mapa parametrów.
3. Konwerter → `Patch` (własny format, wersjonowany) + raport polifonii dla każdego brzmienia.
