/* board.c - GPIO, MIDI IN i ekran plytki STM32H7S78-DK. Ustawienia z SeqH7 (sprawdzone na sprzecie). */
#include "board.h"
#include "app.h"
#include "main.h"
#include "lcd_h7s78.h"
#include "touch_gt911.h"

extern UART_HandleTypeDef huart7;

typedef struct { GPIO_TypeDef *port; uint16_t pin; bool active_low; } pin_t;
static const pin_t leds[BOARD_LED_COUNT] = {
    { GPIOO, GPIO_PIN_1, false }, { GPIOO, GPIO_PIN_5, false },
    { GPIOM, GPIO_PIN_2, true  }, { GPIOM, GPIO_PIN_3, true  },
};
static bool lcd_ok;

void board_led(uint8_t i, bool on)
{
    if (i < BOARD_LED_COUNT) HAL_GPIO_WritePin(leds[i].port, leds[i].pin, (leds[i].active_low ? !on : on) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool board_button(void) { return HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_SET; }

void board_init(void)
{
    GPIO_InitTypeDef g = { 0 };
    HAL_PWREx_EnableXSPIM1();                            /* zasilanie portu O (LD1, LD2) */
    if (HAL_PWREx_EnableUSBVoltageDetector() == HAL_OK) { /* zasilanie portu M (LD3, LD4) */
        uint32_t t0 = HAL_GetTick();
        while ((PWR->CSR2 & PWR_CSR2_USB33RDY) == 0u && (HAL_GetTick() - t0) < 100u) { }
    }
    __HAL_RCC_GPIOO_CLK_ENABLE();
    __HAL_RCC_GPIOM_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
    for (uint8_t i = 0; i < BOARD_LED_COUNT; i++) {
        board_led(i, false);
        g.Pin = leds[i].pin;
        HAL_GPIO_Init(leds[i].port, &g);
    }
    g.Pin = GPIO_PIN_13; g.Mode = GPIO_MODE_INPUT; g.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOC, &g);
    g.Pin = GPIO_PIN_8; g.Mode = GPIO_MODE_AF_OD; g.Pull = GPIO_NOPULL; g.Alternate = GPIO_AF7_UART7;   /* MIDI OUT, na razie cisza */
    HAL_GPIO_Init(GPIOE, &g);
    g.Pin = GPIO_PIN_7; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_PULLUP; g.Alternate = GPIO_AF7_UART7;   /* MIDI IN */
    HAL_GPIO_Init(GPIOE, &g);
    lcd_ok = lcd_init();                                 /* ustawia tez PLL3 dla kodeka */
}

uint16_t *board_fb(void)       { return lcd_ok ? lcd_back_buffer() : 0; }
void      board_fb_flush(void) { if (lcd_ok) lcd_present(); }
int       board_touch(board_touch_t t[BOARD_TOUCH_MAX]) { return lcd_ok ? gt911_touches(t) : -1; }
void     *board_psram(void)    { return (void *)0x90400000u; }

/* ---- MIDI IN ---- */
static uint8_t rx_byte, status, data1;
static bool    have1;
static volatile uint32_t rx_errors;
uint32_t board_midi_errors(void) { return rx_errors; }

static void rx_next(void) { (void)HAL_UART_Receive_IT(&huart7, &rx_byte, 1u); }
void board_midi_start(void) { rx_next(); }

static void din(uint8_t st, uint8_t a, uint8_t b)
{
    app_midi_log(MIDI_FROM_DIN, 1u, st, a, b, true);
    app_midi(MIDI_FROM_DIN, st, a, b);
}

static void midi_byte(uint8_t b)
{
    if (b >= 0xF8u) { din(b, 0, 0); return; }   /* zegar moze wpasc w srodek komunikatu */
    if (b >= 0x80u) { status = (b < 0xF0u || b == 0xF2u) ? b : 0u; have1 = false; return; }
    if (status == 0u) return;
    if ((status & 0xE0u) == 0xC0u) { din(status, b, 0); return; }
    if (!have1) { data1 = b; have1 = true; return; }
    have1 = false;
    din(status, data1, b);
    if (status == 0xF2u) status = 0u;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
    if (h->Instance != UART7) return;
    midi_byte(rx_byte);
    rx_next();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
    if (h->Instance != UART7) return;
    have1 = false;
    rx_errors++;
    if (h->RxState == HAL_UART_STATE_READY) rx_next();
}
