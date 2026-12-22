# Mapa parametrów banku

Źródła: wyłącznie pliki presetów (6 banków, 3072 brzmienia) i zrzuty panelu dla brzmień 001, 004, 010, 167, 293
z banku 1 (Sylenth1 v3.073) oraz stron efektów i list dla 010. Bez dekompilacji. Podgląd brzmienia: `tools/bankdump.py bank/FactoryBank1.fxb --show 1`.

## Układ pliku

- FXB `FBCh`, plugin `syl1`. Blok danych: `1lys` + wersja (uint32 LE, 3045) + strumień zlib.
- Po rozpakowaniu: 20 B nagłówka (`1lys`, wersja, 512 programów, 244 parametry, pole nieznane),
  potem 512 rekordów po 1012 B: 244 × float32 LE (0..1) + 36 B nazwy zakończonej NUL.
- Przełączniki: włączone od 0,5 (w banku zdarza się dokładnie 0,5 i panel pokazuje wtedy „włączone”).
- Część wartości skokowych leży poza siatką: zaokrąglać do najbliższej pozycji.

## Pewność

**P** = zgodne z panelem, **M** = mocna hipoteza, **?** = do ustalenia. „0–10” to skala pokrętła, nie jednostka fizyczna.

| Nr | Znaczenie | Kodowanie | |
|---|---|---|---|
| 0–3 | Amp Env A: A, D, R, S | 0–10 | P |
| 4–7 | Amp Env B: A, D, R, S | 0–10 | M |
| 8 | ARP Gate | 0–10 | P |
| 9 | ARP Mode | ×9: Up, Down, Up/Down, Up/Down2, Down/Up, Down/Up2, Random, Ordered, Step, Chord | P |
| 10 | ARP Octave | ×3 + 1 | P |
| 11 | ARP Time | 0–10, wartości rytmiczne nieznane | P |
| 12 | ARP Velocity | ×4: Key, Hold, Step, Step+Key, Step+Hold | P |
| 13 | ARP Wrap | ×16, 0 = „-” | P |
| 14–20 | Chorus: delay, depth, dry/wet, feedback, dual mode, rate, width | 0–10, dual 0/1 | P |
| 21–24 | Compressor: attack, ratio, release, threshold | 0–10 | P |
| 25–34 | Delay: dry/wet, feedback, high cut, low cut, ping pong, smear, spread, delay L, delay R, width | 0–10, ping pong 0/1 | P |
| 35–37 | Distort: amount, dry/wet, type | type ×4: OverDrive, FoldBack, Clip, Decimate, BitCrush | P |
| 38–41 | EQ: bass, bass freq, treble, treble freq | 0–10 | P |
| 42–47 | Filtr A: cutoff, drive, input, resonance, typ, nachylenie | input ×2: A, AB, B; typ ×3: bypass, LP, BP?, HP?; nachylenie 0 = 24 dB, 1 = 12 dB | P |
| 48–53 | Filtr B: jak filtr A | | M |
| 54–57 | Filter Control: cutoff, key track, resonance, warm drive | | P |
| 58–62 | LFO 1: free, gain, offset, rate, wave | wave ×10: Sine, Saw, Ramp, Triangle, Pulse, Half Pulse, Quarter Pulse, TriSaw, Lorenz, Sample And Hold, Random | P |
| 63–67 | LFO 2: jak LFO 1 | | M |
| 68–70 | Mixer: Main Vol, Mix A, Mix B | 0–10 | P |
| 71–74 | Mod Env 1: A, D, R, S | 0–10 | P |
| 75–78 | Mod Env 2: A, D, R, S | 0–10 | P |
| 79 | Mod Wheel (pozycja)? | | ? |
| 80 | Mono Legato | wymusza 1 nutę niezależnie od polifonii | P |
| 81–92 | OSC A1 | niżej | P |
| 93–104 | OSC A2 | niżej | P |
| 105–116 | OSC B1 | niżej | M |
| 117–128 | OSC B2 | niżej | M |
| 129–136 | Phaser: center freq, dry/wet, feedback, LFO gain, LFO rate, LR offset, spread, width | 0–10, LR offset ±10 | P |
| 137 | Pitch bend (pozycja) | stałe 0,5 | M |
| 138 | Bend range | ×23 + 1 | P |
| 139 | Polifonia | ×16 | P |
| 140 | Portamento mode | 1 = N, 0 = S | P |
| 141 | Portamento | 0–10 | P |
| 142–146 | Reverb: damp, dry/wet, predelay, size, width | 0–10 | P |
| 147 | Solo | | M |
| 148 | Sync | | M |
| 149–164 | ARP kroki 1–16: Hold | 0/1 | P |
| 165–180 | ARP kroki 1–16: Transpose | (v − 0,5) × 48 półtonów | P |
| 181–196 | ARP kroki 1–16: Velocity | ×127 | P |
| 197–204 | Ilości modulacji: Mod Env 1, Mod Env 2, LFO 1, LFO 2 (po 2) | (v − 0,5) × 20 | P (LFO 2: M) |
| 205–210 | Misc 1: ilość 1, 2, źródło 1, ilość 3, 4, źródło 2 | źródło ×11 | P |
| 211–216 | Misc 2: jak Misc 1 | | P (214–216: M) |
| 217–224 | Włączniki: Arp, Chorus, Compress, Delay, Distort, EQ, Phaser, Reverb | 0/1 | P (Phaser: M) |
| 225–240 | Cele modulacji, w kolejności ilości | ×32 | P |
| 241, 242 | przełączniki; jeden z nich to EQ Mode (1-Pole / 2-Pole) | | ? |
| 243 | ARP Swing? | w całym banku 1 równe 0 | ? |

Źródła modulacji (×11): 0 brak, 1 Velocity, 2 Mod Wheel, 3 KeyTrack, 4 Amp Env A, 5 Amp Env B, 6 Mod Env 1,
7 Mod Env 2, 8 LFO 1, 9 LFO 2, 10 Aftertouch, 11 Step Velocity.

Cele (×32, używane 0–27):

| 0–12 oscylatory | 13–18 filtry | 19–27 pozostałe |
|---|---|---|
| 0 brak | 13 Cutoff A | 19 Phaser Frequency |
| 1–3 Volume A, B, AB | 14 Cutoff B | 20–22 Mix A, B, AB |
| 4–6 Pitch A, B, AB | 15 Cutoff AB | 23, 24 LFO1 Rate, Gain |
| 7–9 Phase A, B, AB | 16 Resonance A | 25, 26 LFO2 Rate, Gain |
| 10–12 Pan A, B, AB | 17, 18 Resonance B, AB | 27 Distortion Amount |

### Blok oscylatora

| +0 | +1 | +2 | +3 | +4 | +5 | +6 | +7 | +8 | +9 | +10 | +11 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| detune | fine | invert | note | octave | pan | phase | retrig | stereo | voices | volume | wave |

- voices ×8 (0 = wyłączony), octave (v − 0,5) × 6, note (v − 0,5) × 14, phase × 360°
- wave ×7: 0 Sine, 1 Saw, 2 Triangle?, 3 Pulse, 4 HPulse?, 5 QPulse?, 6 TriSaw?, 7 Noise
