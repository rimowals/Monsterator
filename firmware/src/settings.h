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
#ifdef __cplusplus
}
#endif
#endif
