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

MIDI: Bank Select (CC0 lub CC32: 0–3 = A–D, 4 = własne) i Program Change, pitch bend, CC1, aftertouch, CC64, CC7 głośność,
CC74 cutoff, CC71 rezonans, CC73/75/72 attack/decay/release, CC76 LFO1, CC94 delay, CC91 reverb, MIDI Clock.
nanoKONTROL (scena fabryczna): 8 gałek = 8 pokręteł z ekranu, poprzedni/następny utwór = zmiana brzmienia.

LISTEN CHANNEL na ekranie MIDI: OMNI (domyślnie) albo jeden kanał 1–16, zapamiętywany na płytce. Dotyczy nut, pitch bend,
CC, aftertouch i Program Change. Kontrolki przypisane w LEARN, nanoKONTROL i zegar działają niezależnie od niego.

Zegar MIDI: przy sygnale Start arpeggiator zaczyna wzór od początku i trzyma się siatki sekwencera (na ekranie PLAY).
Klawisz naciśnięty tuż po kroku gra od razu, później czeka na następny krok. Przy samym zegarze (EXT) gra od razu
po naciśnięciu i nie rozjeżdża się z zegarem. Zegar bierze z jednego urządzenia naraz.

Ekran ARP: słupki to velocity (można malować palcem, sam dół = pauza), pod nimi transpozycja (przeciąganie) i hold
(dotknięcie). nanoKONTROL steruje tu ośmioma pokrętłami z dołu ekranu. Zmiany działają od razu, ale znikają po wybraniu
innego brzmienia, jeśli ich nie zapiszesz.

Ekran EDIT: OSC (cztery oscylatory), FILTER, ENV (dwie obwiednie głośności i dwie modulacji z celami), LFO, MOD (cztery źródła, każde do dwóch
celów), FX (siedem efektów w kolejności toru), VOICE (miks,
polifonia, mono, portamento, zakres pitch bend). Dotknięcie oscylatora lub filtra na PLAY otwiera jego edycję.
Przeciągaj w górę lub w prawo; dwa dotknięcia zerują pola z zerem pośrodku. PHASE działa tylko z RETRIG.
TEMPO SYNC jest wspólny dla LFO, arpeggiatora i delaya. FREE: LFO biegnie bez przerwy, wspólne dla wszystkich nut.
INIT zaczyna od pustego brzmienia: jedna piła, otwarty filtr, bez efektów.

**SAVE** zapisuje bieżące brzmienie w banku USER (U 001–128) na karcie SD (FAT32 lub FAT16): plik `MONSTER/U001.MON`
i następne. Bank fabryczny się nie zmienia. Nowy plik zastępuje stary dopiero po sprawdzeniu odczytem. Brzmienia
wczytują się po włożeniu karty. Wolne miejsce na ekranie BANK > USER też otwiera zapis.

**Ulubione:** gwiazdka obok nazwy brzmienia albo na liście BANK dodaje i usuwa. TYLKO ULUBIONE na PLAY sprawia, że
strzałki (także z MIDI) chodzą tylko po ulubionych, wszędzie poza ekranem BANK, gdzie idą po kolei. Ulubione i ten
przełącznik są zapisane w pamięci płytki.

**LEARN** (ekrany PLAY, ARP i EDIT): dotknij pola, rusz gałką albo naciśnij pad, dotknij następnego pola; LEARN kończy
i zapisuje mapę w pamięci płytki. Dwa dotknięcia tego samego pola usuwają przypisanie. Na EDIT zakładki,
oscylatory, obwiednie, LFO i efekty przełącza się w trakcie nauki normalnie. Przypisania są wspólne dla wszystkich brzmień.
Klawisze i pady działają z przełącznikami, strzałkami i listami (fala, typ filtra, wejście, rodzaj zniekształcenia):
pad daje następną pozycję, gałka wybiera z całej listy. Strzałkom można dać guzik, pad, Program Change, guzik transportu (MMC) albo jedną
gałkę lub enkoder na oba kierunki: przypisz do dowolnej strzałki, obracając w prawo o kilka kroków. Kontrolka przypisana w LEARN traci swoją zwykłą funkcję. Przełączniki reagują
na wartość 64 i większą, więc guzik CC ustaw jako chwilowy (momentary).

## Pliki

| Plik | Rola |
|---|---|
| `src/engine.cpp` | kolejka zdarzeń, render w PendSV, pomiar obciążenia, automatyczny limit głosów |
| `src/app.cpp` | start, bank, MIDI, pętla główna |
| `src/ui.cpp` | ekrany PLAY, EDIT, ARP, BANK, SAVE, INFO, MIDI |
| `src/settings.c` | wewnętrzna flash: głośność MAIN OUT (0x0800E000), mapa MIDI, ulubione i listen channel (0x0800A000–0x0800DFFF); Boot kończy się wcześniej |
| `src/user_bank.cpp`, `midi_map.cpp` | własne brzmienia na karcie SD, przypisania MIDI learn |
| `src/audio.c`, `board.c`, `usb_host.c`, `port/` | sterowniki z SeqH7 |
| `vendor/` | HAL i CMSIS (ST, ARM), FatFs, TinyUSB z poprawką w `hcd_dwc2.c` (szukaj „Monsterator”) |

Ekran INFO pokazuje cykle zmierzone przy starcie: oscylator, filtr, najcięższa nuta, wszystkie efekty.
