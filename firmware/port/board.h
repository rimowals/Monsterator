/* board.h - sprzet widziany przez program (LED-y, przycisk, ekran, dotyk). */
#ifndef BOARD_H
#define BOARD_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define BOARD_LED_COUNT  4u      /* LD1 zielona, LD2 pomaranczowa, LD3 czerwona, LD4 niebieska */
#define BOARD_FB_W       800u
#define BOARD_FB_H       480u
#define BOARD_TOUCH_MAX  5u
typedef struct { uint8_t id; int16_t x, y; } board_touch_t;

void      board_init(void);
void      board_midi_start(void);        /* MIDI IN na UART7 (Arduino D0), bajty ida do app_midi() */
void      board_led(uint8_t idx, bool on);
bool      board_button(void);
uint16_t *board_fb(void);                /* NULL: brak ekranu albo poprzednia klatka jeszcze czeka */
void      board_fb_flush(void);
int       board_touch(board_touch_t t[BOARD_TOUCH_MAX]);
uint32_t  board_midi_errors(void);         /* bledy wejscia MIDI IN (UART) */
void     *board_psram(void);             /* pamiec za buforami ekranu, 28 MB */
#ifdef __cplusplus
}
#endif
#endif
