// user_bank.h - 128 wlasnych brzmien: jedno brzmienie = jeden plik MONSTER/U001.MON na karcie SD.
#pragma once
#include <cstdint>
#include "engine.h"

namespace user {
constexpr int kSlots = 128;
enum class Card : uint8_t { None, Ready, Error };

void init(void* psram);                      // miejsce na brzmienia (ok. 140 KB)
Card poll();                                 // z petli glownej; po wlozeniu karty wczytuje brzmienia
bool used(int slot);
const char* name(int slot);
const float* raw(int slot);                  // engine::kRaw wartosci
bool save(int slot, const char* name, const float* raw);
int  firstFree();                            // -1: wszystkie zajete
}
