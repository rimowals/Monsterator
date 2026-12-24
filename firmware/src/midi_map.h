// midi_map.h - MIDI learn: jedna galka lub pad na jedno pole ekranu.
#pragma once
#include <cstdint>

namespace midimap {
// 0..7 pokretla PLAY, 8..15 przelaczniki, 16..23 pokretla ARP, dalej:
enum Target : int { Params = 0, Switches = 8, ArpKnobs = 16, MainOut = 24, Prev, Next, Latch, Count };
inline bool isButton(int t) { return (t >= Switches && t < ArpKnobs) || t >= Prev; }

// Kontrolka: bit 31 = zajete, zrodlo 20..23, port 16..19, status 8..15 (CC albo note on, z kanalem), numer 0..6.
uint32_t pack(uint8_t from, uint8_t port, uint8_t status, uint8_t number);
void describe(uint32_t c, char* out, int size);          // np. "CC 21 k1", "C#3 k10"

extern volatile uint32_t map[Count];
void assign(int target, uint32_t control);               // zabiera kontrolke poprzedniemu polu
int  find(uint32_t control);                             // -1: brak
}
