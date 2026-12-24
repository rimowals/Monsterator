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
/* Kazde zdarzenie MIDI, takze z przerwania. port liczony od 1. use = false: port, ktorego nie gramy
 * (moze jednak sterowac polem przez MIDI learn). */
void app_midi_event(uint8_t from, uint8_t port, uint8_t status, uint8_t d1, uint8_t d2, bool use);
/* Opis urzadzenia USB-MIDI na ekran: typ i rozmiar wejscia, okres, liczba portow, szybkosc (0 pelna, 2 wysoka), hub. */
void app_usb_device(uint8_t idx, bool on, uint16_t vid, uint16_t pid, uint8_t type, uint16_t size, uint8_t ports, uint8_t speed, bool hub);
void app_usb_status(bool vbus, uint8_t devices, uint8_t midi);
#ifdef __cplusplus
}
#endif
#endif
