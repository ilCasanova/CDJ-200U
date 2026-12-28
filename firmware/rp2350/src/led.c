/* led.c - WS2812 su GP16 con un programma PIO di 4 istruzioni su PIO2 (PIO0/PIO1 servono all'host USB-A) */
#include "led.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"

#define LED_PIN 16
static const uint16_t ws2812_insn[] = {   /* programma ws2812 del pico-sdk (side-set 1, T1 3, T2 3, T3 4) */
    0x6321,                               /* 0: out x, 1        side 0 [3] */
    0x1223,                               /* 1: jmp !x, 3       side 1 [2] */
    0x1200,                               /* 2: jmp 0           side 1 [2] */
    0xa242,                               /* 3: nop             side 0 [2] */
};
static const pio_program_t ws2812_prog = { .instructions = ws2812_insn, .length = 4, .origin = -1 };
static int sm = -1; static uint32_t cur = 0xFFFFFFFFu;

void led_init(void)
{
    sm = pio_claim_unused_sm(pio2, false);
    if (sm < 0) return;
    uint off = pio_add_program(pio2, &ws2812_prog);
    pio_gpio_init(pio2, LED_PIN);
    pio_sm_set_consecutive_pindirs(pio2, (uint)sm, LED_PIN, 1, true);
    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_wrap(&c, off, off + 3);
    sm_config_set_sideset(&c, 1, false, false);
    sm_config_set_sideset_pins(&c, LED_PIN);
    sm_config_set_out_shift(&c, false, true, 24);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (800000.f * 10.f));
    pio_sm_init(pio2, (uint)sm, off, &c);
    pio_sm_set_enabled(pio2, (uint)sm, true);
    led_set(0);
}
void led_set(uint32_t rgb)
{
    if (sm < 0 || rgb == cur || pio_sm_is_tx_fifo_full(pio2, (uint)sm)) return;
    cur = rgb;
    pio_sm_put(pio2, (uint)sm, rgb << 8u);
}
