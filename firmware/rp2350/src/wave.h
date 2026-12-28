#ifndef WAVE_H
#define WAVE_H
#include "common.h"
/* waveform scorrevole sui blocchi a punti 0-5 del display (30 colonne x 7 righe): righe 0-5 forma d'onda, riga 6 battiti, colonna 15 marker */
#define WAVE_COLS 30
#define WAVE_CTR  15
#define WAVE_K    8                      /* settori per colonna (107 ms) */
void     wave_block(uint32_t lba, const int16_t *pcm, int frames);   /* picco di un blocco mandato al CDJ */
void     wave_clear(void);
/* disegna: pos = lba attuale del CDJ; ref/per = griglia (1/100 di frame dall'inizio della traccia, per 0 = nessuna) con inizio traccia ts; blocca in out (131 byte per T_DISPRAW) */
void     wave_draw(uint8_t *out, uint32_t pos, uint32_t ts, uint32_t ref, uint32_t per, const uint8_t *extra_clr);
#endif
