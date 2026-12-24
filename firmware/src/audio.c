/*
 * audio.c - wyjscie audio przez kodek WM8904 (gniazdo sluchawkowe), ze sprawdzonych ustawien SeqH7.
 *
 *   I2S6 master TX, Philips, 16 bit stereo: MCK PA3, CK PA5, WS PA4, SDO PB5
 *   PLL3Q 50 MHz / 4 = MCLK 12.5 MHz = 256 fs -> fs = 48828.125 Hz (PLL3 ustawia lcd_init)
 *
 * Przerwanie SPI6 (priorytet 2) tylko przepisuje probki z bufora do FIFO. Gdy zwolni sie blok,
 * zglasza PendSV (niski priorytet), w ktorym liczy silnik: audio_fill() z engine.cpp.
 */
#include "audio.h"
#include "main.h"
#include "i2c1.h"
#include "wm8904/wm8904.h"

#define FIFO_PACKET 2u                     /* FTHLV: polslowa na zadanie (para L/R) */
#define RING        (AUDIO_BLOCK * 4u)     /* 4 bloki = 5.2 ms */

static int16_t ring[RING * 2u] __attribute__((section(".dtcm")));
static volatile uint32_t wr, rd;           /* w ramkach, rosna bez konca */
static volatile uint32_t underruns;
static volatile bool     running;

uint32_t audio_underruns(void) { return underruns; }

void SPI6_IRQHandler(void)
{
    volatile uint16_t *txdr = (volatile uint16_t *)&SPI6->TXDR;
    while (SPI6->SR & SPI_SR_TXP) {
        uint32_t r = rd;
        if (r != wr) {
            const int16_t *p = &ring[(r % RING) * 2u];
            *txdr = (uint16_t)p[0];
            *txdr = (uint16_t)p[1];
            rd = r + 1u;
            if ((r + 1u) % AUDIO_BLOCK == 0u) SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
        } else {
            *txdr = 0u;
            *txdr = 0u;
            if (running) { underruns++; SCB->ICSR = SCB_ICSR_PENDSVSET_Msk; }
        }
    }
    if (SPI6->SR & SPI_SR_UDR) SPI6->IFCR = SPI_IFCR_UDRC;
}

void audio_render_isr(void)                /* PendSV */
{
    while (running && RING - (wr - rd) >= AUDIO_BLOCK) {
        audio_fill(&ring[(wr % RING) * 2u]);
        __DMB();
        wr += AUDIO_BLOCK;
    }
}

void audio_start(void)
{
    running = true;
    SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
}

/* ---- I2S6 ----------------------------------------------------------------- */

static void i2s_start(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    g.Pin = GPIO_PIN_3;               g.Alternate = GPIO_AF5_SPI6; HAL_GPIO_Init(GPIOA, &g);
    g.Pin = GPIO_PIN_4 | GPIO_PIN_5;  g.Alternate = GPIO_AF8_SPI6; HAL_GPIO_Init(GPIOA, &g);
    g.Pin = GPIO_PIN_5;               g.Alternate = GPIO_AF8_SPI6; HAL_GPIO_Init(GPIOB, &g);

    __HAL_RCC_PLL3CLKOUT_ENABLE(RCC_PLL_QCLK);
    MODIFY_REG(RCC->CCIPR4, RCC_CCIPR4_SPI6SEL, RCC_SPI6CLKSOURCE_PLL3Q);
    __HAL_RCC_SPI6_CLK_ENABLE();

    SPI6->CR1 = 0;
    SPI6->I2SCFGR = SPI_I2SCFGR_I2SMOD |
                    (2u << SPI_I2SCFGR_I2SCFG_Pos) |      /* master transmit  */
                    (0u << SPI_I2SCFGR_I2SSTD_Pos) |      /* Philips          */
                    (0u << SPI_I2SCFGR_DATLEN_Pos) |      /* 16 bit data      */
                    (2u << SPI_I2SCFGR_I2SDIV_Pos) |      /* /4 with ODD = 0  */
                    SPI_I2SCFGR_MCKOE;
    SPI6->CFG1 = (FIFO_PACKET - 1u) << SPI_CFG1_FTHLV_Pos;
    SPI6->CFG2 = SPI_CFG2_AFCNTR;                         /* keep driving the pins */
    SPI6->IER = SPI_IER_TXPIE;
    SPI6->CR1 = SPI_CR1_SPE;
    SPI6_IRQHandler();                                    /* prefill the FIFO */
    SPI6->CR1 = SPI_CR1_SPE | SPI_CR1_CSTART;

    HAL_NVIC_SetPriority(PendSV_IRQn, 14, 0);           /* nizej jest tylko zadanie USB (15) */
    HAL_NVIC_SetPriority(SPI6_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(SPI6_IRQn);
}

/* ---- WM8904 bus glue for ST's component driver ---------------------------- */

#define WM8904_ADDR7  0x1Au                               /* 8-bit 0x34 */

static int32_t io_init(void)    { i2c1_init(); return 0; }
static int32_t io_deinit(void)  { return 0; }
static int32_t io_tick(void)    { return (int32_t)HAL_GetTick(); }

static int32_t io_write(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t len)
{
    (void)addr;
    uint8_t b[3] = { (uint8_t)reg, data[0], len > 1u ? data[1] : 0u };
    return i2c1_write(WM8904_ADDR7, b, (uint32_t)len + 1u) ? 0 : -1;
}

static int32_t io_read(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t len)
{
    (void)addr;
    return i2c1_read_reg(WM8904_ADDR7, (uint8_t)reg, data, len) ? 0 : -1;
}

static WM8904_Object_t codec;

void audio_set_main(int db)
{
    uint16_t v = db < -57 ? 0x100u : (uint16_t)((db > 0 ? 0 : db) + 57);      /* 1 dB na krok, bit 8 = wyciszenie */
    (void)wm8904_write_reg(&codec.Ctx, WM8904_ANALOG_OUTPUT1_LEFT, &v, 2u);
    v |= 0x80u;                                                               /* oba kanaly zmieniaja sie naraz */
    (void)wm8904_write_reg(&codec.Ctx, WM8904_ANALOG_OUTPUT1_RIGHT, &v, 2u);
}

bool audio_init(void)
{
    i2s_start();                      /* MCLK must run for the codec's DC servo */
    HAL_Delay(5);

    const WM8904_IO_t io = { io_init, io_deinit, (uint16_t)(WM8904_ADDR7 << 1), io_write, io_read, io_tick };
    if (WM8904_RegisterBusIO(&codec, &io) != WM8904_OK) {
        return false;
    }
    uint8_t id[2] = { 0, 0 };         /* register 0 reads 0x8904 (ST's ReadID does not return it) */
    if (!i2c1_read_reg(WM8904_ADDR7, 0x00u, id, 2u) || ((id[0] << 8) | id[1]) != 0x8904) {
        return false;
    }
    WM8904_Init_t init = {
        .InputDevice  = WM8904_IN_NONE,
        .OutputDevice = WM8904_OUT_HEADPHONE,
        .Frequency    = WM8904_FREQUENCY_48K,
        .Resolution   = WM8904_RESOLUTION_16B,
        .Volume       = 20u,          /* cicho, dopoki audio_set_main() nie ustawi zapisanej */
    };
    if (WM8904_Init(&codec, &init) != WM8904_OK) {
        return false;
    }
    if (WM8904_Play(&codec) != WM8904_OK) {
        return false;
    }
    return true;
}
