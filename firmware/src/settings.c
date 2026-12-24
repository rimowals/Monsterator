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
static entry_t read_slot(uint32_t i)
{
    const volatile uint32_t *p = (const volatile uint32_t *)(BASE + i * 16u);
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
