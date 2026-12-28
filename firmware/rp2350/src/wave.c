/* wave.c - waveform scorrevole sul display del CDJ: picchi per settore dall'audio mandato, disegno con T_DISPRAW. */
#include "wave.h"
#include "wave_map.h"
#include <math.h>

#define NPK 8192
static uint8_t pk[NPK];          /* altezza 1..7 (0 = sconosciuto) per lba % NPK */
static uint8_t pt[NPK];          /* (lba / NPK) + 1 */

void wave_clear(void) { memset(pk, 0, sizeof pk); memset(pt, 0, sizeof pt); }

static uint8_t level(int p)      /* picco 0..32768 -> 1..7 (0 dB = 7, 8 dB per riga) */
{
    if (p < 1) p = 1;
    float db = 20.0f * log10f((float)p / 32768.0f);
    int h = (int)((db + 56.0f) / 8.0f) + 1;
    return (uint8_t)(h < 1 ? 1 : h > 7 ? 7 : h);
}

void wave_block(uint32_t lba, const int16_t *pcm, int frames)
{
    int p = 0;
    for (int i = 0; i < frames * 2; i += 4) { int a = pcm[i]; if (a < 0) a = -a; if (a > p) p = a; }
    uint8_t h = level(p), t = (uint8_t)(lba / NPK + 1); uint32_t i = lba % NPK;
    if (pt[i] != t || h > pk[i]) { pk[i] = h; pt[i] = t; }
}

static int col_h(uint32_t a)     /* altezza (1..7) della colonna che parte dal settore a, 0 = sconosciuta */
{
    int h = 0;
    for (int k = 0; k < WAVE_K; k++) {
        uint32_t l = a + (uint32_t)k, i = l % NPK;
        if (pt[i] == (uint8_t)(l / NPK + 1) && pk[i] > h) h = pk[i];
    }
    return h;
}

void wave_draw(uint8_t *o, uint32_t pos, uint32_t ts, uint32_t ref, uint32_t per, const uint8_t *xclr)
{
    memset(o, 0, 131);
    o[0] = 1;
    uint8_t *set = o + 1, *clr = o + 66;
    for (int b = 0; b < 6; b++) for (int r = 0; r < 7; r++) for (int c = 0; c < 5; c++) if (WMAP[b * 7 + r][c][0] != 255) clr[WMAP[b * 7 + r][c][0]] |= WMAP[b * 7 + r][c][1];
    /* legende spente (numero = bit della scansione D, byte = bit / 8, bit 0): 72 TRK, 32, 232, 312, 392 (min, sec, folder) */
    clr[4] |= 0x01; clr[9] |= 0x01; clr[29] |= 0x01; clr[39] |= 0x01; clr[49] |= 0x01;
    if (xclr) for (int i = 0; i < 65; i++) clr[i] |= xclr[i];
    for (int x = 0; x < WAVE_COLS; x++) {
        int64_t a64 = (int64_t)pos + (int64_t)(x - WAVE_CTR) * WAVE_K;
        int b = x / 5, c = x % 5;
        uint8_t lit = 0;                                      /* bit riga 0..6 */
        if (x == WAVE_CTR) lit = 0x3F;                        /* marker: righe della forma d'onda */
        else if (a64 >= 0) {
            int h = col_h((uint32_t)a64);
            if (h > 0) { h--; int hh = h > 6 ? 6 : h; int st = (6 - hh) / 2; for (int r = st; r < st + hh; r++) lit |= (uint8_t)(1u << r); if (!hh) lit |= 1u << 3; }
        }
        if (per && a64 >= 0) {                                /* battito nella colonna */
            int64_t rel = a64 - (int64_t)ts, p100 = rel * 100;
            int64_t n = p100 <= (int64_t)ref ? 0 : (p100 - (int64_t)ref + (int64_t)per - 1) / (int64_t)per;
            int64_t bs = ((int64_t)ref + n * (int64_t)per) / 100;
            if (bs >= rel && bs < rel + WAVE_K) lit |= 0x40;
        }
        for (int r = 0; r < 7; r++) if ((lit >> r & 1) && WMAP[b * 7 + r][c][0] != 255) set[WMAP[b * 7 + r][c][0]] |= WMAP[b * 7 + r][c][1];
    }
}
