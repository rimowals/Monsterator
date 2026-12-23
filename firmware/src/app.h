/* app.h - wejscia programu wolane z main.c, USB i UART. */
#ifndef APP_H
#define APP_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { MIDI_FROM_DIN, MIDI_FROM_KEYS, MIDI_FROM_NANO1, MIDI_FROM_NANO2 };
void app_init(void);
void app_poll(void);
void app_midi(uint8_t from, uint8_t status, uint8_t d1, uint8_t d2);   /* takze z przerwania */
void app_usb_status(bool vbus, uint8_t devices, uint8_t midi);
#ifdef __cplusplus
}
#endif
#endif
