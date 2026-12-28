/* beatgrid.c - pagina "beat display" della TEXT MODE: posizione in battiti, regola del CDJ-350, disegno sui 10 caratteri 5x7. */
#include "beatgrid.h"
#include <math.h>

float bg_beats(const trackinfo_t *ti, uint32_t ms)
{
    static int i;                                             /* ultimo battito trovato: la posizione si sposta di poco */
    int n = ti->nbeats;
    if (i >= n) i = 0;
    while (i + 1 < n && ti->beats[i + 1].ms <= ms) i++;
    while (i > 0 && ti->beats[i].ms > ms) i--;
    const beat_t *b = &ti->beats[i];
    float d = (float)(int32_t)(ms - b->ms);
    if (d >= 0 && i + 1 < n) return (float)i + d / (float)(b[1].ms - b->ms);
    return (float)i + d * b->bpm100 / 6000000.f;              /* prima e dopo la griglia: tempo del battito piu' vicino */
}

float bg_bar(const trackinfo_t *ti, uint32_t ms)
{
    float b = bg_beats(ti, ms), f = floorf(b);
    int i = (int)f, k = i < 0 ? 0 : i < ti->nbeats ? i : ti->nbeats - 1;   /* fuori dalla griglia si continua a contare */
    return (float)((ti->beats[k].num - 1 + i - k) & 3) + (b - f);
}
void bg_rule(bgview_t *v, float b, int still)
{
    static int8_t half = -1;                                  /* si riparte da meta' battito: la posizione resta li' fino al seguente */
    float f = floorf(b);
    int beat = (int)f & 3;
    if (still) {
        int k = (int)ceilf((b - f) * 10.f);
        if (k < 1) k = 1;
        v->cell = half = (int8_t)(2 * beat + (k - 1) / 5);
        v->fill = (uint8_t)(10 * beat + k);
    } else {
        if (half >> 1 != beat) half = -1;
        v->cell = half >= 0 ? half : (int8_t)(2 * beat);
        v->fill = 0;
    }
}

/* Riga 0 in alto, colonna 0 a sinistra (bit 4). Tacche nelle righe 0-3, posizione nelle righe 5-6 (anche sul CUE), larghe 5 punti.
 * Nel carattere 0 la scritta: L loop, C CUE. */
static const uint8_t HERE[7]  = { 0, 0, 0, 0, 0, 0x1F, 0x1F };
static const uint8_t SIGN_L[7] = { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1E };
static const uint8_t SIGN_C[7] = { 0x0C, 0x12, 0x10, 0x10, 0x10, 0x12, 0x0C };
enum { CELL0 = 2 };                                           /* celle attaccate come sul 350: caratteri 2-9, la scritta nello 0 */

/* Un carattere = 5 byte, 35 punti dal basso a destra, dal bit 3 del primo byte; i 4 bit alti del primo byte sono dei LED della jog,
 * l'ultimo bit e' la scritta sopra il carattere (TRK, M, S, F). */
static void put(uint8_t *set, int c, const uint8_t *g)
{
    for (int k = 0; k < 35; k++) if (g[6 - k / 5] >> (k % 5) & 1) set[5 * c + (k + 4) / 8] |= (uint8_t)(0x80 >> ((k + 4) % 8));
}
/* Numero di traccia (caratteri 1 e 2, cifre del font del CDJ) sopra quello del firmware; il resto del display non si tocca. */
void bg_trk(uint8_t *o, int n)
{
    static const uint8_t D[10][7] = {
        { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E },
        { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E },
        { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F },
        { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E },
        { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 },
        { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },
        { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E },
        { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },
        { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },
        { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } };
    memset(o, 0, 131);
    o[0] = 1;
    for (int c = 1; c <= 2; c++) {
        o[66 + 5 * c] = 0x0F; memset(o + 67 + 5 * c, 0xFF, 3); o[70 + 5 * c] = 0xFE;   /* non la scritta TRK */
        put(o + 1, c, D[c == 1 ? n / 10 % 10 : n % 10]);
    }
}
/* Pagina dei cue: un carattere tutto acceso per punto, con la lettera (hot cue A-H) o la cifra (memory cue) spenta, 3 x 5 al centro.
 * Quello scelto alterna negativo e positivo (inv). lab: 'A'-'H' o '0'-'9', al massimo 10. Il gruppo sta al centro, come la barra rossa. */
void bg_cues(uint8_t *o, const char *lab, int n, int sel, int inv)
{
    static const uint16_t G[18] = {                           /* 5 righe da 3 punti, dall'alto; A-H, 0-9 */
        025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755,
        075557, 026227, 061247, 061216, 055711, 074616, 034757, 071122, 075757, 075716 };
    memset(o, 0, 131);
    o[0] = 1;
    for (int c = 0; c < 10; c++) { o[66 + 5 * c] = 0x0F; memset(o + 67 + 5 * c, 0xFF, 4); }
    for (int c = 0; c < n && c < 10; c++) {
        uint16_t g = G[lab[c] >= 'A' ? lab[c] - 'A' : 8 + lab[c] - '0'];
        uint8_t r[7];
        for (int y = 0; y < 7; y++) {
            uint8_t b = y >= 1 && y <= 5 ? (uint8_t)((g >> (3 * (5 - y)) & 7) << 1) : 0;
            r[y] = c == sel && inv ? b : (uint8_t)(b ^ 0x1F);
        }
        put(o + 1, c + (n < 10 ? (10 - n) / 2 : 0), r);
    }
}
void bg_draw(uint8_t *o, const bgview_t *v)
{
    uint8_t *set = o + 1, *clr = o + 66;
    memset(o, 0, 131);
    o[0] = 1;
    for (int c = 0; c < 10; c++) { clr[5 * c] = 0x0F; memset(clr + 5 * c + 1, 0xFF, 4); }
    for (int i = 0; i < 8; i++) {
        int n = v->fill - 5 * i;                              /* decimi pieni in questa cella: uno per colonna */
        uint8_t bar = n <= 0 ? 0 : n >= 5 ? 0x1F : (uint8_t)(0x1F << (5 - n) & 0x1F);
        uint8_t stem = i & 1 ? 0 : i == 0 ? 0x18 : 0x10;   /* battito 1 sempre spesso */
        uint8_t g[7] = { stem, v->tall ? stem | bar : stem, stem | bar, 0x1F };
        if (v->dash) { memset(g, 0, sizeof g); g[2] = 0x1F; }
        put(set, CELL0 + i, g);
    }
    if (v->cell >= 0) put(set, CELL0 + v->cell, HERE);
    if (v->sign) put(set, 0, v->sign == 'L' ? SIGN_L : SIGN_C);
}
