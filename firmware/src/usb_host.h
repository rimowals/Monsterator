/*
 * usb_host.h - USB host on CN18: hub, MIDI controller, HID keyboard.
 */
#ifndef USB_HOST_H
#define USB_HOST_H

#include <stdbool.h>
#include <stdint.h>

/* Power VBUS on CN18, start the HS PHY and TinyUSB. Returns false when
 * VBUS could not be switched on (TCPP03 did not answer). */
bool usb_host_init(void);

/* Call from the main loop. */
void usb_host_task(void);

/* Call every 1 ms (SysTick): polls idle USB devices again. */
void usb_host_tick(void);

/* Share of the CPU used by the USB interrupt in the last millisecond, 0..1. */
float usb_host_load(void);

/* Transfer errors since power on: no answer or damaged, and a repeated packet that had to be dropped. */
uint32_t usb_host_xact_errors(void);
uint32_t usb_host_toggle_errors(void);

#endif /* USB_HOST_H */
