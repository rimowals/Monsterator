# Architektura

## Zasady

1. **Jeden kod w dwóch miejscach.** `core/` kompiluje się bez zmian na STM32 i na PC.
   Bez `new`/`malloc`, wyjątków, RTTI i zależności od OS.
2. **Testy na PC, granie na płytce.** Każdy moduł ma testy i porównanie z próbkami; symulatora na żywo nie będzie.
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
- Zachowanie sprawdzone na próbkach z oryginału nuta po nucie: kolejność w trybach, oktawy, wrap, gate, swing, hold.
- Hold i transpozycja kroków działają w trybach Step i Chord. Step gra ostatni klawisz, oktawa zmienia się po całym wzorze.
- Velocity 0 pauzuje tylko wtedy, gdy źródło velocity obejmuje krok.

### Do potwierdzenia (druga paczka próbek)

- Łączenie krok + klawisz w velocity, Step przy różnej kolejności klawiszy, wrap w trybie Step.
- Kształty LFO S&H, Random i Lorenz (losowe, więc nieporównywalne wprost), chorus Dual, górne położenia centrum phasera.
- Czy obwiednia głośności stoi przed filtrem (dziś: tak).

## Bank brzmień

1. Format odczytany, mapa w `docs/PARAMETERS.md`, raport: `tools/bankdump.py bank/FactoryBank1.fxb`.
2. Skale zmierzone; porównanie silnika z oryginałem: `tools/compare_reference.py`.
3. Konwerter → `Patch` (własny format, wersjonowany) + raport polifonii dla każdego brzmienia.

## Zmierzone na drugiej turze próbek

- KeyTrack jako źródło: (nuta − 9) / 120. Wyjście LFO: 0,5 · gain · (fala + offset). Modulacja Mix: 0,06 na jednostkę.
- Velocity „Hold” arpeggiatora to ostatnio wciśnięty klawisz. Filtr z wejściem A+B używa obwiedni swojej części.
- Main Volume stoi za efektami. Dry/wet: cos i 1 − cos (delay, reverb), cos i sin (chorus), liniowo (distortion).
- Distortion: wzmocnienie 1 + 315a³; OverDrive x/√(1+x²), FoldBack x/(1+x²/4). Decimate: 88,2 kHz · 2^(−12a).
- EQ: półka 1-biegunowa ze ściszeniem całości; 2-Pole to dwie takie sekcje. Kompresor: czujnik RMS i wyrównanie głośności.
- Reverb: osobne kanały L i R, pętle dobrane do zmierzonego czasu zaniku. Długości linii są własne (Freeverb).
