#include "midi_map.h"
#include <cstdio>

namespace midimap {
volatile uint32_t map[Count];
static struct { int last = -1; int sum = 0; } arrow[2];
constexpr uint32_t kKind = 7u << 24;

uint32_t pack(uint8_t from, uint8_t port, uint8_t st, uint8_t num) {
    if ((st & 0xF0u) == 0x80u) st = uint8_t(st | 0x10u);                 // note off to ta sama kontrolka
    return 0x80000000u | uint32_t(from & 15u) << 20 | uint32_t(port & 15u) << 16 | uint32_t(st) << 8 | (num & 0x7Fu);
}
void describe(uint32_t c, char* out, int size) {
    static const char* const note[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int num = int(c & 0x7Fu), ch = int(c >> 8 & 15u) + 1;
    if (!c) snprintf(out, size_t(size), "-");
    else if ((c >> 12 & 15u) == 0xBu) snprintf(out, size_t(size), kindOf(c) == Button ? "CC%d k%d" : "CC%d <>", num, ch);
    else if ((c >> 12 & 15u) == 0xCu) snprintf(out, size_t(size), "PC%d k%d", num + 1, ch);
    else if ((c >> 12 & 15u) == 0xFu) snprintf(out, size_t(size), "MMC %d", num);
    else snprintf(out, size_t(size), "%s%d k%d", note[num % 12], num / 12 - 1, ch);
}
int steps(int t, uint8_t v) {
    auto& a = arrow[t == Next];
    const int prev = a.last; a.last = v;
    Kind k = kindOf(map[t]);
    // Enkoder powtarza te sama wartosc, galka nigdy, guzik zna tylko 0 i 127 (albo jedna sile nacisku i 0).
    const auto mid = [](int x) { return x > 0 && x < 127; };
    if (k != Relative && k != Relative64 && mid(v) && v == prev) k = v > 56 && v < 72 ? Relative64 : Relative;
    else if (k == Button && mid(v) && mid(prev) && v != prev) { k = Knob; a.sum = 0; }
    if (k != kindOf(map[t])) map[t] = (map[t] & ~kKind) | uint32_t(k) << 24;
    switch (k) {
    case Relative:   return v == 0 ? 0 : v < 64 ? 1 : -1;
    case Relative64: return v == 64 ? 0 : v > 64 ? 1 : -1;
    case Knob: {
        if (prev < 0) return 0;
        a.sum += v - prev;
        const int n = a.sum / 3; a.sum -= n * 3;
        return n;
    }
    default: return v >= 64 && (prev < 64 || v == prev) ? (t == Next ? 1 : -1) : 0;
    }
}
void assign(int t, uint32_t c) {
    if (c) for (auto& m : map) if ((m & ~kKind) == c) m = 0;
    if (t == Prev || t == Next) arrow[t == Next] = {};
    map[t] = c;
}
int find(uint32_t c) { for (int i = 0; i < Count; ++i) if ((map[i] & ~kKind) == c) return i; return -1; }
}
