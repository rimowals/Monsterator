#include "midi_map.h"
#include <cstdio>

namespace midimap {
volatile uint32_t map[Count];

uint32_t pack(uint8_t from, uint8_t port, uint8_t st, uint8_t num) {
    if ((st & 0xF0u) == 0x80u) st = uint8_t(st | 0x10u);                 // note off to ta sama kontrolka
    return 0x80000000u | uint32_t(from & 15u) << 20 | uint32_t(port & 15u) << 16 | uint32_t(st) << 8 | (num & 0x7Fu);
}
void describe(uint32_t c, char* out, int size) {
    static const char* const note[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int num = int(c & 0x7Fu), ch = int(c >> 8 & 15u) + 1;
    if (!c) snprintf(out, size_t(size), "-");
    else if ((c >> 12 & 15u) == 0xBu) snprintf(out, size_t(size), "CC%d k%d", num, ch);
    else snprintf(out, size_t(size), "%s%d k%d", note[num % 12], num / 12 - 1, ch);
}
void assign(int t, uint32_t c) {
    if (c) for (auto& m : map) if (m == c) m = 0;
    map[t] = c;
}
int find(uint32_t c) { for (int i = 0; i < Count; ++i) if (map[i] == c) return i; return -1; }
}
