# Firmware (STM32H7S78-DK)

Program działa z zewnętrznej pamięci flash (0x70000000). Uruchamia go Boot z SeqH7, który zostaje w pamięci
wewnętrznej. Bank brzmień to osobny plik pod adresem 0x71000000, więc nie trafia ani do ELF-a, ani do repozytorium.

**Monsterator zastępuje na płytce SeqH7.** Powrót: Debug projektu SeqH7 w STM32CubeIDE.

## Wgranie

1. `python tools/make_bank.py bank/FactoryBank1.fxb` robi `bank/bank.bin` (raz).
2. Podłącz ST-LINK i uruchom `firmware/flash.bat`.

## Budowanie

```
cmake -S firmware -B build/fw -DCMAKE_TOOLCHAIN_FILE=arm-gcc.cmake
cmake --build build/fw
```

Potrzebny `arm-none-eabi-gcc` (jest w STM32CubeIDE). Wynik `build/fw/monsterator.bin` skopiuj do `build/`.

## Złącza i sterowanie

| Co | Gdzie |
|---|---|
| Słuchawki / wyjście | gniazdo audio (WM8904), 48 828 Hz |
| MIDI IN | Arduino D0 (PE7), przez transoptor |
| Klawiatura USB-MIDI, nanoKONTROL | USB CN18, także przez hub |
| Następne brzmienie | przycisk USER |

MIDI: Bank Select (CC0 lub CC32, 0–3) i Program Change, pitch bend, CC1, aftertouch, CC64, CC7 głośność,
CC74 cutoff, CC71 rezonans, CC73/75/72 attack/decay/release, CC76 LFO1, CC94 delay, CC91 reverb, MIDI Clock.
nanoKONTROL (scena fabryczna): 8 gałek = 8 pokręteł z ekranu, poprzedni/następny utwór = zmiana brzmienia.

Zegar MIDI: przy sygnale Start arpeggiator zaczyna wzór od początku i trzyma się siatki sekwencera (na ekranie PLAY).
Klawisz naciśnięty tuż po kroku gra od razu, później czeka na następny krok. Przy samym zegarze (EXT) gra od razu
po naciśnięciu i nie rozjeżdża się z zegarem. Zegar bierze z jednego urządzenia naraz.

Ekran ARP: słupki to velocity (można malować palcem, sam dół = pauza), pod nimi transpozycja (przeciąganie) i hold
(dotknięcie). nanoKONTROL steruje tu ośmioma pokrętłami z dołu ekranu. Zmiany działają od razu, ale znikają po wybraniu
innego brzmienia: zapisu własnych brzmień jeszcze nie ma.

## Pliki

| Plik | Rola |
|---|---|
| `src/engine.cpp` | kolejka zdarzeń, render w PendSV, pomiar obciążenia, automatyczny limit głosów |
| `src/app.cpp` | start, bank, MIDI, pętla główna |
| `src/ui.cpp` | ekrany PLAY, BANK, INFO |
| `src/settings.c` | głośność MAIN OUT w ostatnim sektorze wewnętrznej flash (0x0800E000, Boot go nie używa) |
| `src/audio.c`, `board.c`, `usb_host.c`, `port/` | sterowniki z SeqH7 |
| `vendor/` | HAL i CMSIS (ST, ARM), TinyUSB z poprawką w `hcd_dwc2.c` (szukaj „Monsterator”) |

Ekran INFO pokazuje cykle zmierzone przy starcie: oscylator, filtr, najcięższa nuta, wszystkie efekty.
