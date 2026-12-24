/* settings.c - zapis w ostatnim sektorze wewnetrznej pamieci flash (8 KB od 0x0800E000).
 *
 * Boot zajmuje ok. 37 z 64 KB, a program i bank sa w zewnetrznej pamieci, wiec zapis nie zatrzymuje kodu ani dzwieku.
 * Kazdy zapis to nowe 16 bajtow, sektor jest kasowany dopiero po 512 zapisach: starczy na miliony zmian.
 * Przerwany zapis psuje najwyzej ostatni wpis (suma kontrolna), poprzedni zostaje. */
#include "settings.h"
#include "main.h"

#define BASE    0x0800E000u
#define SECTOR  7u
#define SLOTS   512u
#define MAGIC   0x314E4F4Du              /* "MON1" */

typedef struct { uint32_t magic, seq, data, check; } entry_t;

static uint32_t next_slot, last_seq;

static uint32_t check_of(const entry_t *e) { return ~(e->magic ^ (e->seq * 2654435761u) ^ (e->data * 40503u)); }

/* An entry cut off by power loss may give a double ECC error, which is a bus fault: read it with faults ignored. */
static entry_t read_at(uint32_t address)
{
    const volatile uint32_t *p = (const volatile uint32_t *)address;
    const uint32_t mask = __get_FAULTMASK();
    __disable_fault_irq();
    SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;
    __DSB(); __ISB();
    entry_t e = { p[0], p[1], p[2], p[3] };
    __DSB(); __ISB();
    SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;
    __set_FAULTMASK(mask);
    return e;
}

static entry_t read_slot(uint32_t i) { return read_at(BASE + i * 16u); }

bool settings_load(settings_t *s)
{
    bool found = false;
    next_slot = 0;
    for (uint32_t i = 0; i < SLOTS; i++) {
        const entry_t e = read_slot(i);
        if ((e.magic & e.seq & e.data & e.check) == 0xFFFFFFFFu) continue;     /* pusty */
        next_slot = i + 1u;
        if (e.magic != MAGIC || e.check != check_of(&e)) continue;
        if (found && e.seq < last_seq) continue;
        found = true;
        last_seq = e.seq;
        s->main_db = (int16_t)(e.data & 0xFFFFu);
    }
    SCB->CFSR = SCB_CFSR_BUSFAULTSR_Msk;       /* slady po ewentualnym uszkodzonym wpisie */
    return found;
}

bool settings_save(const settings_t *s)
{
    entry_t e = { MAGIC, last_seq + 1u, (uint16_t)s->main_db, 0u };
    e.check = check_of(&e);

    bool ok = HAL_FLASH_Unlock() == HAL_OK;
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (ok && next_slot >= SLOTS) {
        FLASH_EraseInitTypeDef er = { .TypeErase = FLASH_TYPEERASE_SECTORS, .Sector = SECTOR, .NbSectors = 1u };
        uint32_t bad;
        ok = HAL_FLASHEx_Erase(&er, &bad) == HAL_OK;
        if (ok) next_slot = 0;
    }
    if (ok) {
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, BASE + next_slot * 16u, (uint32_t)&e) == HAL_OK;
        SCB_InvalidateDCache_by_Addr((void *)BASE, (int32_t)(SLOTS * 16u));
        if (ok) {
            const entry_t r = read_slot(next_slot);
            ok = r.magic == e.magic && r.seq == e.seq && r.data == e.data && r.check == e.check;
        }
        next_slot++;
        if (ok) last_seq = e.seq;
    }
    (void)HAL_FLASH_Lock();
    return ok;
}

/* ---- mapa MIDI: sektory 5 i 6 na zmiane, zapis = 1280 bajtow danych i na koncu 16 bajtow naglowka ----
 * Kasowany jest zawsze sektor bez najnowszej mapy, wiec poprzednia przetrwa zanik zasilania w dowolnej chwili. */
#define MAP_BASE   0x0800A000u
#define MAP_SECTOR 5u
#define MAP_BYTES  (SETTINGS_MAP * 4u)
#define MAP_SIZE   (MAP_BYTES + 16u)
#define MAP_PER    (8192u / MAP_SIZE)        /* zapisow w sektorze */
#define MAP_SLOTS  (2u * MAP_PER)
#define MAP_AT(s)  (MAP_BASE + (s) / MAP_PER * 8192u + (s) % MAP_PER * MAP_SIZE)
#define MAP_MAGIC  0x344E4F4Du           /* "MON4"; wczesniej "MON3" (288 slow) i "MON2" (32 slowa) */

static uint32_t map_next, map_seq;

static uint32_t map_check(const uint32_t *m, uint32_t words, uint32_t seq)
{
    uint32_t h = 2166136261u ^ seq;
    for (uint32_t i = 0; i < words; i++) h = (h ^ m[i]) * 16777619u;
    return h;
}

static bool map_read_at(uint32_t at, uint32_t words, uint32_t magic, uint32_t *m, uint32_t *seq, bool *blank)
{
    *blank = true;
    for (uint32_t i = 0; i < words; i += 4u) {
        const entry_t e = read_at(at + i * 4u);
        m[i] = e.magic; m[i + 1u] = e.seq; m[i + 2u] = e.data; m[i + 3u] = e.check;
        if ((e.magic & e.seq & e.data & e.check) != 0xFFFFFFFFu) *blank = false;
    }
    const entry_t h = read_at(at + words * 4u);
    if ((h.magic & h.seq & h.data & h.check) != 0xFFFFFFFFu) *blank = false;
    *seq = h.seq;
    return h.magic == magic && h.check == map_check(m, words, h.seq);
}

static bool map_read(uint32_t slot, uint32_t *m, uint32_t *seq, bool *blank)
{
    return map_read_at(MAP_AT(slot), SETTINGS_MAP, MAP_MAGIC, m, seq, blank);
}

static uint32_t work[SETTINGS_MAP];          /* tylko petla glowna */

/* Zapisy poprzednich wersji: nowy pojdzie do drugiego sektora, wiec stary zostaje az do jego potwierdzenia. */
static bool load_old(uint32_t *map)
{
    static const struct { uint32_t magic, words; } old[2] = { { 0x334E4F4Du, 288u }, { 0x324E4F4Du, 32u } };
    bool found = false, blank;
    uint32_t seq;
    for (uint32_t v = 0; v < 2u; v++) {
        const uint32_t size = old[v].words * 4u + 16u, per = 8192u / size;
        for (uint32_t k = 0; k < 2u * per; k++) {
            if (!map_read_at(MAP_BASE + k / per * 8192u + k % per * size, old[v].words, old[v].magic, work, &seq, &blank) || (found && seq < map_seq)) continue;
            found = true;
            map_seq = seq;
            map_next = k < per ? MAP_PER : 0u;
            for (uint32_t i = 0; i < SETTINGS_MAP; i++) map[i] = i < old[v].words ? work[i] : 0u;
        }
    }
    return found;
}

bool settings_load_map(uint32_t map[SETTINGS_MAP])
{
    bool found = false, blank;
    uint32_t *const m = work, seq, best = MAP_SLOTS - 1u;
    for (uint32_t k = 0; k < MAP_SLOTS; k++) {
        if (!map_read(k, m, &seq, &blank) || (found && seq < map_seq)) continue;
        found = true;
        map_seq = seq;
        best = k;
        for (uint32_t i = 0; i < SETTINGS_MAP; i++) map[i] = m[i];
    }
    map_next = (best + 1u) % MAP_SLOTS;                          /* pomin przerwane zapisy; poczatek sektora i tak bedzie skasowany */
    while (map_next % MAP_PER != 0u) {
        (void)map_read(map_next, m, &seq, &blank);
        if (blank) break;
        map_next = (map_next + 1u) % MAP_SLOTS;
    }
    if (!found) found = load_old(map);
    SCB->CFSR = SCB_CFSR_BUSFAULTSR_Msk;
    return found;
}

bool settings_save_map(const uint32_t map[SETTINGS_MAP])
{
    bool ok = HAL_FLASH_Unlock() == HAL_OK;
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (ok && map_next % MAP_PER == 0u) {
        FLASH_EraseInitTypeDef er = { .TypeErase = FLASH_TYPEERASE_SECTORS, .Sector = MAP_SECTOR + map_next / MAP_PER, .NbSectors = 1u };
        uint32_t bad;
        ok = HAL_FLASHEx_Erase(&er, &bad) == HAL_OK;
    }
    if (ok) {
        const uint32_t at = MAP_AT(map_next);
        for (uint32_t i = 0; ok && i < SETTINGS_MAP; i += 4u)
            ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, at + i * 4u, (uint32_t)&map[i]) == HAL_OK;
        const entry_t h = { MAP_MAGIC, map_seq + 1u, 0u, map_check(map, SETTINGS_MAP, map_seq + 1u) };
        if (ok) ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, at + MAP_BYTES, (uint32_t)&h) == HAL_OK;
        SCB_InvalidateDCache_by_Addr((void *)MAP_BASE, 16384);
        uint32_t seq;
        bool blank;
        if (ok) ok = map_read(map_next, work, &seq, &blank) && seq == h.seq;
        map_next = (map_next + 1u) % MAP_SLOTS;
        if (ok) map_seq = h.seq;
    }
    (void)HAL_FLASH_Lock();
    return ok;
}
