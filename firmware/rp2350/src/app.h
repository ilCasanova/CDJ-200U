/* app.h - core 0: logica del lettore USB (modo, ricerca, testi, pitch, rekordbox, modo sicuro, aggiornamento). */
#ifndef APP_H
#define APP_H
#include "common.h"

typedef struct {
    uint8_t  pstate, data_mode, mt, keys[3], leds[6], fx[4], loop[3];
    uint16_t range, slider, bpm, bpm_shown;
    uint32_t lba, n;
    uint8_t  cuest, cuesel;            /* multicue: bit 7 lista attiva, bit 1 caricamento, bit 0 selezione aperta; cue scelto */
    uint8_t  valid;
} cdjstate_t;

typedef struct {
    uint8_t  hello_seen, acked, cdj_mode, safe, armed;
    uint16_t cdj_ver;
    uint8_t  usb_state, usb_err;
    cdjstate_t st;
    uint32_t n_hello, n_state, n_panel, n_pong;
    uint8_t  verbose;
    uint8_t  vinyl;
} app_t;
extern app_t g_app;

void app_init(void);
void app_poll(void);
int  app_vinyl(int go);             /* VINYL durante l'invio dei blocchi (vd_poll) */
uint32_t app_led(uint32_t now);    /* colore del LED RGB (0x00RRGGBB) secondo lo stato */
void app_console(int c);              /* comandi dalla console USB-C */
void app_status(void);

/* dalla piattaforma */
void plat_console_flush(void);
extern const uint8_t cdj_hex[], cdj_hex_end[];   /* firmware CDJ contenuto nel .uf2 (riserva se la chiavetta non lo ha) */

#endif
