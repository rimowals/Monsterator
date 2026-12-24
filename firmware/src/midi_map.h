// midi_map.h - MIDI learn: jedna galka lub pad na jedno pole ekranu.
#pragma once
#include <cstdint>

namespace midimap {
// 0..7 pokretla PLAY, 8..15 przelaczniki, 16..23 pokretla ARP, dalej:
enum Target : int { Params = 0, Switches = 8, ArpKnobs = 16, MainOut = 24, Prev, Next, Latch, FavOnly, Count, Raw = 32, Total = Raw + 256 };
// Raw + numer: dowolna wartosc brzmienia z ekranu EDIT. Pola obecne tez na PLAY maja jedno wspolne przypisanie.
int  ofRaw(int raw);
bool rawToggle(int raw);                                 // wlacz/wylacz
int  rawPick(int raw);                                   // wybor z listy 0..n (fala, typ filtra...): n, inaczej 0
inline bool isPick(int t) { return t >= Raw && rawPick(t - Raw) > 0; }
inline bool isButton(int t) { return (t >= Switches && t < ArpKnobs) || (t >= Prev && t < Count) || (t >= Raw && rawToggle(t - Raw)); }

// Rodzaj kontrolki CC przypisanej do strzalki, rozpoznawany po kolejnych wartosciach (bity 24..26).
enum Kind : uint32_t { Button = 0, Knob = 1, Relative = 2, Relative64 = 3 };   // guzik, galka 0..127, enkoder +1 = 1, enkoder +1 = 65
inline Kind kindOf(uint32_t c) { return Kind(c >> 24 & 7u); }
bool pickIsKnob(int target, uint8_t v);                  // CC v dla pola z lista: galka (true) czy guzik
int  steps(int target, uint8_t v);                       // CC v dla Prev/Next: o ile brzmien, z rozpoznaniem rodzaju

// Kontrolka: bit 31 = zajete, zrodlo 20..23, port 16..19, status 8..15 (CC, note on, program change z kanalem albo F0 = MMC), numer 0..6.
uint32_t pack(uint8_t from, uint8_t port, uint8_t status, uint8_t number);
void describe(uint32_t c, char* out, int size);          // np. "CC 21 k1", "C#3 k10"

extern volatile uint32_t map[Total];
void assign(int target, uint32_t control);               // zabiera kontrolke poprzedniemu polu
int  find(uint32_t control);                             // -1: brak
}
