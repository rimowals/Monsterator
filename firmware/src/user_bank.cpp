// user_bank.cpp - patrz user_bank.h.
// Zapis idzie do U001.NEW, a dopiero gotowy plik zastepuje U001.MON: zanik zasilania nie zniszczy starego brzmienia.
#include "user_bank.h"
#include "main.h"
#include <cstdio>
#include <cstring>
extern "C" {
#include "ff.h"
#include "sd_h7s78.h"
}

namespace user {
namespace {
struct File { char magic[4]; uint32_t version, params, check; char name[36]; float raw[engine::kRaw]; };
File* bank;
bool has[kSlots];
File tmp;
FATFS fs; FIL file; DIR dir; FILINFO info;
Card state = Card::None;

uint32_t checkOf(const File& f) {            // FNV-1a po nazwie i wartosciach
    uint32_t h = 2166136261u;
    const auto* p = reinterpret_cast<const uint8_t*>(f.name);
    for (uint32_t i = 0; i < sizeof f.name + sizeof f.raw; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}
const char* path(int slot, const char* ext) { static char p[2][32]; static int k; k ^= 1; snprintf(p[k], sizeof p[k], "MONSTER/U%03d.%s", slot + 1, ext); return p[k]; }

bool read(const char* p, File& f) {
    UINT n = 0;
    if (f_open(&file, p, FA_READ) != FR_OK) return false;
    const bool ok = f_read(&file, &f, sizeof f, &n) == FR_OK && n == sizeof f;
    (void)f_close(&file);
    if (!ok || memcmp(f.magic, "MONP", 4) != 0 || f.version != 1u || f.params != uint32_t(engine::kRaw) || f.check != checkOf(f)) return false;
    for (float& v : f.raw) if (!(v >= 0.f && v <= 1.f)) v = 0.f;         // takze NaN
    f.name[35] = 0;
    return true;
}
void loadAll() {
    static uint8_t seen[kSlots];             // bit 0: .MON, bit 1: .NEW
    memset(seen, 0, sizeof seen); memset(has, 0, sizeof has);
    if (f_opendir(&dir, "MONSTER") != FR_OK) return;
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        const char* f = info.fname;                                       // U001.MON
        if (strlen(f) != 8 || (f[0] | 32) != 'u' || f[4] != '.') continue;
        int n = 0;
        for (int i = 1; i < 4; ++i) n = f[i] >= '0' && f[i] <= '9' ? n * 10 + f[i] - '0' : 9999;
        if (n < 1 || n > kSlots) continue;
        if ((f[5] | 32) == 'm') seen[n - 1] |= 1; else if ((f[5] | 32) == 'n') seen[n - 1] |= 2;
    }
    (void)f_closedir(&dir);
    for (int i = 0; i < kSlots; ++i) {
        if (!seen[i]) continue;
        bool ok = (seen[i] & 1) && read(path(i, "MON"), tmp);
        if (!ok && (seen[i] & 2)) ok = read(path(i, "NEW"), tmp);         // przerwany zapis: nowy plik byl juz gotowy
        if (ok) { memcpy(&bank[i], &tmp, sizeof tmp); has[i] = true; }
    }
}
bool mount() {
    for (int i = 0; i < 2; ++i) {            // styki czasem lapia za drugim razem
        if (!sd_start() || f_mount(&fs, "", 1) != FR_OK) continue;
        const FRESULT r = f_mkdir("MONSTER");
        if (r == FR_OK || r == FR_EXIST) return true;
    }
    sd_stop(); (void)f_unmount("");
    return false;
}
} // namespace

void init(void* psram) { bank = static_cast<File*>(psram); }

Card poll() {
    static uint32_t last; static bool first = true, was = false;
    const uint32_t now = HAL_GetTick();
    if (!first && now - last < 500u) return state;
    last = now;
    const bool in = sd_present();
    if (!in) {
        if (state != Card::None) { sd_stop(); (void)f_unmount(""); state = Card::None; }     // brzmienia zostaja w pamieci
    } else if ((state == Card::None && (was || first)) || (state == Card::Ready && !sd_ok())) {
        state = mount() ? Card::Ready : Card::Error;
        if (state == Card::Ready) loadAll();
    }
    was = in; first = false;
    return state;
}

bool used(int s) { return s >= 0 && s < kSlots && has[s]; }
const char* name(int s) { return bank[s].name; }
const float* raw(int s) { return bank[s].raw; }
int firstFree() { for (int i = 0; i < kSlots; ++i) if (!has[i]) return i; return -1; }

bool save(int slot, const char* name, const float* raw) {
    if (state != Card::Ready || slot < 0 || slot >= kSlots) return false;
    memset(&tmp, 0, sizeof tmp);
    memcpy(tmp.magic, "MONP", 4); tmp.version = 1; tmp.params = uint32_t(engine::kRaw);
    strncpy(tmp.name, name, sizeof tmp.name - 1); memcpy(tmp.raw, raw, sizeof tmp.raw);
    tmp.check = checkOf(tmp);
    UINT n = 0;
    if (f_open(&file, path(slot, "NEW"), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    bool ok = f_write(&file, &tmp, sizeof tmp, &n) == FR_OK && n == sizeof tmp;
    ok = f_close(&file) == FR_OK && ok && read(path(slot, "NEW"), tmp);   // sprawdzenie przez odczyt
    if (!ok) return false;
    const FRESULT r = f_unlink(path(slot, "MON"));
    if (r != FR_OK && r != FR_NO_FILE) return false;
    if (f_rename(path(slot, "NEW"), path(slot, "MON")) != FR_OK) return false;
    has[slot] = false; memcpy(&bank[slot], &tmp, sizeof tmp); has[slot] = true;
    return true;
}
} // namespace user
