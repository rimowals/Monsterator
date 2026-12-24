#include "midi_map.h"
#include <cstdio>

namespace midimap {
volatile uint32_t map[Total];
static struct { int last = -1; int sum = 0; } arrow[2];
constexpr uint32_t kKind = 7u << 24;

int ofRaw(int raw) {
    switch (raw) {
    case 54: return Params + 0; case 56: return Params + 1; case 59: return Params + 5; case 25: return Params + 6; case 143: return Params + 7;
    default: return Raw + raw;
    }
}
bool rawToggle(int i) {
    if (i >= 81 && i <= 128) return (i - 81) % 12 == 2 || (i - 81) % 12 == 7;
    switch (i) { case 18: case 29: case 47: case 53: case 57: case 58: case 63: case 80: case 140: case 148: case 242: return true; default: return false; }
}
int rawPick(int i) {
    if (i >= 81 && i <= 128) return (i - 81) % 12 == 11 ? 7 : 0;
    switch (i) { case 44: case 50: return 2; case 46: case 52: return 3; case 62: case 67: return 10; case 37: return 4; default: return 0; }
}
bool pickIsKnob(int t, uint8_t v) {
    if (kindOf(map[t]) == Button && v > 0 && v < 127) map[t] = (map[t] & ~kKind) | uint32_t(Knob) << 24;
    return kindOf(map[t]) == Knob;
}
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
int find(uint32_t c) { for (int i = 0; i < Total; ++i) if ((map[i] & ~kKind) == c) return i; return -1; }
}
