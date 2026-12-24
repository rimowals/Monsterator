/* settings.h - ustawienia, ktore przezywaja wylaczenie zasilania. */
#ifndef SETTINGS_H
#define SETTINGS_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int16_t main_db; } settings_t;

/* false: nic jeszcze nie zapisano, *s bez zmian */
bool settings_load(settings_t *s);
/* Tylko z petli glownej. Zwykle ponizej 1 ms; co 512. zapis takze kasowanie sektora. Dzwiek gra dalej. */
bool settings_save(const settings_t *s);

/* Mapa MIDI learn, SETTINGS_MAP slow, w osobnych sektorach. Zapisy poprzednich wersji (32 i 288 slow) wczytuja sie same. */
#define SETTINGS_MAP 320u          /* 288 slow mapy MIDI, 20 slow ulubionych, 1 slowo przelacznikow, reszta 0 */
bool settings_load_map(uint32_t map[SETTINGS_MAP]);
bool settings_save_map(const uint32_t map[SETTINGS_MAP]);
#ifdef __cplusplus
}
#endif
#endif
