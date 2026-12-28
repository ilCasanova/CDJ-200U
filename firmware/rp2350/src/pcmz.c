#include "pcmz.h"
/* 2.66t123: in RAM (SCRATCH_X, il resto e' libero). In flash la velocita' dipendeva da dove cadeva il codice: la cache XIP (16 KB, 2 vie) e' dei due
 * core, e nella t122 il ciclo del core 1 la contendeva alla compressione: 72 blocchi/s invece di 88, ne servono 75 (buchi). */
#ifdef PICO_BUILD
#include "pico.h"
#define HOT      __scratch_x("pcmz")
#define HOT_DATA __scratch_x("pcmz_dati")
#define IN       static inline __attribute__((always_inline))
#else
#define HOT
#define HOT_DATA
#define IN static
#endif

#define NS   588
#define NP   8
#define KMAX 24
#define QK   24                                             /* q + k <= 24: q + 1 + k <= 25 bit */
static const int HOT_DATA psz[NP] = { 74, 73, 74, 73, 74, 73, 74, 73 };

typedef struct { int o, k[NP]; uint32_t bits; } plan_t;

IN void chan(const int16_t *lr, int c, int32_t *x)      /* 0 L, 1 R, 2 M, 3 S */
{
    for (int i = 0; i < NS; i++) {
        int32_t l = lr[2 * i], r = lr[2 * i + 1];
        x[i] = c == 0 ? l : c == 1 ? r : c == 2 ? (l + r) >> 1 : l - r;
    }
}
IN uint32_t zres(const int32_t *x, int i, int o)        /* residuo a zigzag */
{
    int32_t r = o == 0 ? x[i] : o == 1 ? x[i] - x[i - 1] : x[i] - 2 * x[i - 1] + x[i - 2];
    return (uint32_t)(r << 1) ^ (uint32_t)(r >> 31);
}
/* k migliore per una partizione (cerca vicino a log2 della media, rispettando q + k <= QK): bit spesi, k in *kout */
IN uint32_t part(const int32_t *x, int a, int b, int o, int *kout)
{
    uint32_t sum = 0, mx = 0;
    for (int i = a; i < b; i++) { uint32_t u = zres(x, i, o); sum += u; if (u > mx) mx = u; }
    int n = b - a, kmin = 0, k0 = 0;
    while ((mx >> kmin) + (uint32_t)kmin > QK) kmin++;
    if (n) { uint32_t m = sum / (uint32_t)n; while (k0 < KMAX && (2u << k0) <= m) k0++; }
    uint32_t best = 0xFFFFFFFFu;
    for (int k = k0 - 1; k <= k0 + 1; k++) {
        int kk = k < kmin ? kmin : k > KMAX ? KMAX : k;
        uint32_t c = 5 + (uint32_t)n * (uint32_t)(kk + 1);
        for (int i = a; i < b; i++) c += zres(x, i, o) >> kk;
        if (c < best) { best = c; *kout = kk; }
    }
    return best;
}
IN void plan(const int32_t *x, plan_t *p)
{
    p->bits = 0xFFFFFFFFu;
    for (int o = 0; o <= 2; o++) {
        plan_t t; t.o = o; t.bits = 2 + 17u * (uint32_t)o;
        for (int j = 0, a = 0; j < NP; a += psz[j], j++) t.bits += part(x, a ? a : o, a + psz[j], o, &t.k[j]);
        if (t.bits < p->bits) *p = t;
    }
}

typedef struct { uint8_t *p; uint64_t acc; int n; } bw_t;
IN void put(bw_t *b, uint32_t v, int w)                 /* w <= 25 */
{
    b->acc = (b->acc << w) | (v & ((1u << w) - 1)); b->n += w;
    while (b->n >= 8) { b->n -= 8; *b->p++ = (uint8_t)(b->acc >> b->n); }
}
IN void write_ch(bw_t *b, const int32_t *x, const plan_t *p)
{
    put(b, (uint32_t)p->o, 2);
    for (int i = 0; i < p->o; i++) put(b, (uint32_t)x[i] & 0x1FFFF, 17);
    for (int j = 0, a = 0; j < NP; a += psz[j], j++) {
        int k = p->k[j]; put(b, (uint32_t)k, 5);
        for (int i = a ? a : p->o; i < a + psz[j]; i++) {
            uint32_t u = zres(x, i, p->o);
            put(b, 1, (int)(u >> k) + 1);
            if (k) put(b, u, k);
        }
    }
}

int HOT pcmz_encode(const int16_t *lr, uint8_t *out)
{
    static int32_t x[2][NS];
    static const uint8_t HOT_DATA pair[4][2] = { { 0, 1 }, { 0, 3 }, { 1, 3 }, { 2, 3 } };
    plan_t pl[4];
    for (int c = 0; c < 4; c++) { chan(lr, c, x[0]); plan(x[0], &pl[c]); }
    int m = 0; uint32_t best = 0xFFFFFFFFu;
    for (int k = 0; k < 4; k++) { uint32_t c = pl[pair[k][0]].bits + pl[pair[k][1]].bits; if (c < best) { best = c; m = k; } }
    int bytes = (int)((2 + best + 7) / 8);
    if (bytes > 2352 - 16) return -1;                       /* non conviene: il blocco va grezzo */
    bw_t b = { out, 0, 0 };
    put(&b, (uint32_t)m, 2);
    for (int k = 0; k < 2; k++) { chan(lr, pair[m][k], x[k]); write_ch(&b, x[k], &pl[pair[m][k]]); }
    if (b.n) put(&b, 0, 8 - b.n);
    return (int)(b.p - out);
}

#ifndef PICO_BUILD
typedef struct { const uint8_t *p; int n, pos; } br_t;      /* lettore di riferimento: un bit alla volta */
static uint32_t get(br_t *b, int w)
{
    uint32_t v = 0;
    while (w--) { int bit = b->pos < 8 * b->n ? (b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1 : 0; b->pos++; v = (v << 1) | (uint32_t)bit; }
    return v;
}
static int read_ch(br_t *b, int32_t *x)
{
    int o = (int)get(b, 2);
    if (o > 2) return -1;
    for (int i = 0; i < o; i++) x[i] = (int32_t)(get(b, 17) << 15) >> 15;
    for (int j = 0, a = 0; j < NP; a += psz[j], j++) {
        int k = (int)get(b, 5);
        if (k > KMAX) return -1;
        for (int i = a ? a : o; i < a + psz[j]; i++) {
            uint32_t q = 0;
            while (!get(b, 1)) if (++q + (uint32_t)k > QK) return -1;
            uint32_t u = (q << k) | get(b, k);
            int32_t r = (int32_t)(u >> 1) ^ -(int32_t)(u & 1);
            x[i] = r + (o == 0 ? 0 : o == 1 ? x[i - 1] : 2 * x[i - 1] - x[i - 2]);
        }
    }
    return 0;
}
int pcmz_decode(const uint8_t *in, int n, int16_t *lr)
{
    static int32_t A[NS], B[NS];
    br_t b = { in, n, 0 };
    int m = (int)get(&b, 2);
    if (read_ch(&b, A) || read_ch(&b, B) || (b.pos + 7) / 8 != n) return -1;
    for (int i = 0; i < NS; i++) {
        int32_t l, r;
        if (m == 0) { l = A[i]; r = B[i]; }
        else if (m == 1) { l = A[i]; r = A[i] - B[i]; }
        else if (m == 2) { r = A[i]; l = A[i] + B[i]; }
        else { int32_t mm = (A[i] * 2) | (B[i] & 1); l = (mm + B[i]) >> 1; r = (mm - B[i]) >> 1; }
        lr[2 * i] = (int16_t)l; lr[2 * i + 1] = (int16_t)r;
    }
    return 0;
}
#endif
