/*
 * usb_host.c - USB host on connector CN18 (USB1 OTG HS) of the STM32H7S78-DK.
 *
 * What it does:
 *   1. Supplies 5 V VBUS on CN18. The board switches VBUS with a TCPP03
 *      protection chip (I2C1 PB6/PB9, address 0x34, enable PM9). We put it
 *      in normal mode and close the "provider" gate. No USB Power Delivery
 *      stack: a hub or a device on a C-to-A adapter only needs VBUS.
 *   2. Clocks the internal HS PHY from the 24 MHz HSE (Boot runs on HSI).
 *   3. Runs TinyUSB as host: hub and USB-MIDI. Messages go to app_midi().
 *
 * The TinyUSB task runs in its own low priority interrupt (below audio, above the main loop): a small keyboard
 * buffer overflows and notes get lost if the next read waits until the screen has been drawn.
 */
#include "usb_host.h"
#include "main.h"
#include "tusb.h"
#include "app.h"
#include "i2c1.h"

/* ---- TCPP03 over I2C1 (shared with the audio codec, see i2c1.c) ---------- */

#define TCPP_ADDR7          0x34u
#define TCPP_REG_CTRL       0x00u
#define TCPP_REG_ACK        0x01u
#define TCPP_GDP_CLOSED     0x04u   /* provider gate: VBUS out on    */
#define TCPP_GDC_OPEN       0x08u   /* consumer gate: VBUS in off    */
#define TCPP_MODE_NORMAL    0x10u

static bool tcpp_write(uint8_t reg, uint8_t val)
{
    const uint8_t b[2] = { reg, val };
    return i2c1_write(TCPP_ADDR7, b, 2u);
}

static bool tcpp_read(uint8_t reg, uint8_t *val)
{
    return i2c1_read_reg(TCPP_ADDR7, reg, val, 1u);
}

#define TCPP_REG_FLAG       0x02u
#define TCPP_CTRL_SOURCE    (TCPP_MODE_NORMAL | TCPP_GDC_OPEN | TCPP_GDP_CLOSED)
#define VBUS_CHECK_MS       50u

static uint32_t vbus_rearms;              /* how often the TCPP03 had to be re-armed */
static uint8_t  vbus_last_flags;          /* last fault flags read (for the debugger) */

/* (Re)arm the source path. After a fault (over-current at plug-in from the
 * hub's capacitors, over-voltage) the TCPP03 opens the gate and pulls FLGn
 * (PM8) low; reading the flag register clears it, then we close it again. */
static bool vbus_arm(void)
{
    uint8_t ack = 0;
    (void)tcpp_read(TCPP_REG_FLAG, &vbus_last_flags);
    if (!tcpp_write(TCPP_REG_CTRL, TCPP_MODE_NORMAL | TCPP_GDC_OPEN)) return false;
    HAL_Delay(2);
    if (!tcpp_write(TCPP_REG_CTRL, TCPP_CTRL_SOURCE)) return false;
    HAL_Delay(2);
    return tcpp_read(TCPP_REG_ACK, &ack) && (ack & TCPP_GDP_CLOSED) != 0u;
}

static bool vbus_on(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOM_CLK_ENABLE();
    g.Pin = GPIO_PIN_9;                       /* TCPP03 EN */
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOM, &g);
    HAL_GPIO_WritePin(GPIOM, GPIO_PIN_9, GPIO_PIN_SET);
    g.Pin = GPIO_PIN_8;                       /* TCPP03 FLGn, open drain, low = fault */
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOM, &g);
    HAL_Delay(5);

    i2c1_init();
    return vbus_arm();
}

/* ---- clocks and power of the HS PHY ------------------------------------- */

/* The USB HS PHY needs an accurate 24 MHz reference: the HSE (X3, a 24 MHz
 * oscillator on this board). Boot runs everything on HSI and leaves the XSPI
 * clock protection (RCC_CKPROTR.XSPICKP) set, which blocks HSEON - writes to
 * it are silently ignored. We drop the protection only for the moment of
 * starting HSE (XSPI clocks are not touched) and put it back. */
static bool hse_start(void)
{
    if ((RCC->CR & RCC_CR_HSERDY) != 0u) {
        return true;
    }
    uint32_t prot = RCC->CKPROTR & RCC_CKPROTR_XSPICKP;
    RCC->CKPROTR &= ~RCC_CKPROTR_XSPICKP;
    RCC->CR |= RCC_CR_HSEON;
    uint32_t t0 = HAL_GetTick();
    bool ok = true;
    while ((RCC->CR & RCC_CR_HSERDY) == 0u) {
        if ((HAL_GetTick() - t0) > HSE_STARTUP_TIMEOUT) {
            ok = false;
            break;
        }
    }
    RCC->CKPROTR |= prot;
    return ok;
}

static bool phy_clock_init(void)
{
    if (!hse_start()) {
        return false;
    }
    __HAL_RCC_USBPHYC_CONFIG(RCC_USBPHYCCLKSOURCE_HSE);   /* 24 MHz reference (USBREFCKSEL = 24 MHz, reset value) */
    __HAL_RCC_USB_OTG_HS_CLK_ENABLE();
    __HAL_RCC_USBPHYC_CLK_ENABLE();
    HAL_PWREx_EnableUSBVoltageDetector();     /* already on (port M LEDs), harmless */
    HAL_PWREx_EnableUSBHSregulator();
    return true;
}

/* ---- state for the display ---------------------------------------------- */

static bool     vbus_ok;
static uint8_t  dev_count;
static uint8_t  midi_count;
static uint8_t  kind[CFG_TUH_MIDI];           /* MIDI_FROM_... */
static bool     own_clock[CFG_TUH_MIDI];      /* M-Audio Oxygen: sends its own clock all the time, not a master */

static void publish(void) { app_usb_status(vbus_ok, dev_count, midi_count); }

/* ---- public ------------------------------------------------------------- */

bool usb_host_init(void)
{
    vbus_ok = vbus_on();
    bool clk = phy_clock_init();
    publish();
    if (!clk) {
        return false;
    }
    HAL_NVIC_SetPriority(OTG_HS_IRQn, 5, 0);  /* below TIM2 / UART7 (0): timing first */
    const tusb_rhport_init_t rh = { .role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_HIGH };
    tusb_init(BOARD_TUH_RHPORT, &rh);
    HAL_NVIC_SetPriority(TIM7_IRQn, 15, 0);
    HAL_NVIC_EnableIRQ(TIM7_IRQn);
    return vbus_ok;
}

/* Watch the TCPP03: re-arm after a fault, keep the red square honest. */
static void vbus_watch(void)
{
    static uint32_t last;
    uint32_t now = HAL_GetTick();
    if ((now - last) < VBUS_CHECK_MS) return;
    last = now;

    uint8_t ack = 0;
    bool fault = HAL_GPIO_ReadPin(GPIOM, GPIO_PIN_8) == GPIO_PIN_RESET;
    bool closed = tcpp_read(TCPP_REG_ACK, &ack) && (ack & TCPP_GDP_CLOSED) != 0u;
    if (fault || !closed) {
        vbus_rearms++;
        closed = vbus_arm();
    }
    if (closed != vbus_ok) {
        vbus_ok = closed;
        publish();
    }
}

void usb_host_task(void)
{
    vbus_watch();
}

/* An idle MIDI device answers every poll with NAK and stock TinyUSB (slave mode) polls again at once from the
 * interrupt; two devices took most of the CPU. Our patch in hcd_dwc2.c parks such a channel and
 * hcd_dwc2_nak_tick() polls it again 1 ms later. Transactions in progress are never held up. */
void hcd_dwc2_nak_tick(uint8_t rhport);
static volatile uint32_t isr_cycles, isr_last;
static volatile bool     nak_tick;

void OTG_HS_IRQHandler(void)
{
    const uint32_t t = DWT->CYCCNT;
    if (nak_tick) { nak_tick = false; hcd_dwc2_nak_tick(BOARD_TUH_RHPORT); }
    tuh_int_handler(BOARD_TUH_RHPORT, true);
    isr_cycles += DWT->CYCCNT - t;
    NVIC_SetPendingIRQ(TIM7_IRQn);
}

/* TIM7 itself is not used, only its interrupt line. */
void TIM7_IRQHandler(void) { tuh_task(); }

void usb_host_tick(void)                      /* SysTick, 1 kHz */
{
    isr_last = isr_cycles;
    isr_cycles = 0;
    if (NVIC_GetEnableIRQ(OTG_HS_IRQn)) {     /* enabled once TinyUSB runs */
        nak_tick = true;
        NVIC_SetPendingIRQ(OTG_HS_IRQn);  /* this also runs the task every 1 ms */
    }
}

extern volatile uint32_t hcd_dwc2_xact_errors, hcd_dwc2_toggle_errors;
uint32_t usb_host_xact_errors(void)   { return hcd_dwc2_xact_errors; }
uint32_t usb_host_toggle_errors(void) { return hcd_dwc2_toggle_errors; }

float usb_host_load(void) { return (float)isr_last * 1000.f / (float)SystemCoreClock; }

uint32_t tusb_time_millis_api(void)
{
    return HAL_GetTick();
}

/* ---- TinyUSB callbacks: devices ----------------------------------------- */

void tuh_mount_cb(uint8_t daddr)
{
    (void)daddr;
    dev_count++;
    publish();
}

void tuh_umount_cb(uint8_t daddr)
{
    (void)daddr;
    if (dev_count) dev_count--;
    publish();
}

/* ---- USB-MIDI ------------------------------------------------------------- */

static uint8_t  ep_type[CFG_TUH_MIDI];
static uint16_t ep_size[CFG_TUH_MIDI];
void tuh_midi_descriptor_cb(uint8_t idx, const tuh_midi_descriptor_cb_t *d)
{
    if (idx >= CFG_TUH_MIDI || d->desc_epin == NULL) return;
    ep_type[idx] = d->desc_epin->bmAttributes.xfer;
    ep_size[idx] = tu_edpt_packet_size(d->desc_epin);
}

void tuh_midi_mount_cb(uint8_t idx, const tuh_midi_mount_cb_t *info)
{
    uint16_t vid = 0, pid = 0;
    if (idx >= CFG_TUH_MIDI) return;
    (void)tuh_vid_pid_get(info->daddr, &vid, &pid);
    kind[idx] = vid != 0x0944u ? MIDI_FROM_KEYS : pid == 0x0117u ? MIDI_FROM_NANO2 : MIDI_FROM_NANO1;
    own_clock[idx] = vid == 0x0763u;
    tuh_bus_info_t bus = { 0 };
    (void)tuh_bus_info_get(info->daddr, &bus);
    app_usb_device(idx, true, vid, pid, ep_type[idx], ep_size[idx], info->rx_cable_count, bus.speed, bus.hub_addr != 0u);
    midi_count++;
    publish();
}

void tuh_midi_umount_cb(uint8_t idx)
{
    app_usb_device(idx, false, 0, 0, 0, 0, 0, 0, false);
    if (midi_count) midi_count--;
    publish();
}

void tuh_midi_rx_cb(uint8_t idx, uint32_t xferred_bytes)
{
    (void)xferred_bytes;
    uint8_t pkt[64];
    uint32_t n;
    while ((n = tuh_midi_packet_read_n(idx, pkt, sizeof pkt)) > 0u) {
        for (uint32_t i = 0; i + 4u <= n; i += 4u) {
            uint8_t cin = pkt[i] & 0x0Fu;
            const uint8_t cable = pkt[i] >> 4, st = pkt[i + 1];
            const bool rt = (cin == 0x3u && st == 0xF2u) || (cin == 0xFu && st >= 0xF8u);
            const uint8_t from = idx < CFG_TUH_MIDI ? kind[idx] : MIDI_FROM_KEYS;
            /* MMC (F0 7F id 06 cmd F7): transport buttons of some keyboards, only for MIDI learn. */
            static bool mmc[CFG_TUH_MIDI + 1];
            const uint8_t dev = idx < CFG_TUH_MIDI ? idx : CFG_TUH_MIDI;
            if (cin == 0x4u) { mmc[dev] = st == 0xF0u && pkt[i + 2] == 0x7Fu; continue; }
            if (cin == 0x7u && mmc[dev] && st == 0x06u) app_midi_event(from, (uint8_t)(cable + 1u), 0xF0u, pkt[i + 2] & 0x7Fu, 127u, false);
            if (cin >= 0x5u && cin <= 0x7u) mmc[dev] = false;
            if (!rt && (cin < 0x8u || cin > 0xEu)) continue;
            /* Port 1 has the keys. The others of e.g. an Oxygen Pro are DAW control and also look like notes. */
            const bool use = cable == 0u && !(rt && idx < CFG_TUH_MIDI && own_clock[idx]);
            app_midi_event(from, (uint8_t)(cable + 1u), st, pkt[i + 2], pkt[i + 3], use);
        }
    }
}
