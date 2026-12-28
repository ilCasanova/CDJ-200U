/* led.h - LED RGB della scheda (WS2812 su GP16): spento fuori da USB, rosso senza chiavetta o con errori,
 * blu lampeggiante durante il caricamento, blu fisso altrimenti. */
#pragma once
#include <stdint.h>
void led_init(void);
void led_set(uint32_t rgb);   /* 0x00RRGGBB, ordine RGB di questo LED; scrive solo se cambia */
