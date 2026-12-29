/* dsp.c - varispeed cubico e master tempo (WSOLA). Tutto in virgola mobile singola (FPU del Cortex-M33). */
#include "dsp.h"
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define IM (DSP_IN - 1)
#define MM (DSP_MID - 1)

/* nucleo sinc con finestra di Kaiser (beta 8,6, circa 90 dB), mezza larghezza DSP_Z passaggi per zero, DSP_TS campioni per unita' */
#define DSP_Z  10
#define DSP_TS 128
#define DSP_HWMAX 128
static float ktab[DSP_Z * DSP_TS + 2];
static uint8_t ktab_ok;
static double bessel_i0(double x)
{
    double s = 1, t = 1, q = x * x / 4;
    for (int k = 1; k < 40; k++) { t *= q / ((double)k * k); s += t; }
    return s;
}
static double kern(double x, double zz)               /* sinc * Kaiser, x in passaggi per zero, zz = mezza larghezza */
{
    const double beta = 8.6;
    static double i0b;
    if (i0b == 0) i0b = bessel_i0(beta);
    if (x >= zz) return 0;
    double r = x / zz, w = bessel_i0(beta * sqrt(1 - r * r)) / i0b;
    return (x > 1e-9 ? sin(M_PI * x) / (M_PI * x) : 1.0) * w;
}
static void ktab_init(void)
{
    if (ktab_ok) return;
    for (int i = 0; i < DSP_Z * DSP_TS + 2; i++) ktab[i] = (float)kern((double)i / DSP_TS, DSP_Z);
    ktab_ok = 1;
}

/* Tabella a fasi esatte: rapporto fisso rate/44100 = R/Q (ridotto), Q fasi, 2*hw punti ciascuna, pesi normalizzati a somma 1. */
#define PTAB_MAX 4096
static float ptab[PTAB_MAX];
static uint32_t pt_rate, pt_R, pt_Q, pt_taps; static int pt_hw;
static float vt_c = -1;                                  /* tabella del rapporto variabile: usa lo stesso buffer (RAM) */
static uint32_t gcd32(uint32_t a, uint32_t b) { while (b) { uint32_t t = a % b; a = b; b = t; } return a; }
static int ptab_build(uint32_t rate)
{
    if (pt_rate == rate) return pt_Q != 0;
    pt_rate = rate; pt_Q = 0; vt_c = -1;
    uint32_t g = gcd32(rate, 44100), R = rate / g, Q = 44100 / g;
    double c = R > Q ? (double)Q / R : 1.0;
    double zz = DSP_Z; int hw;
    hw = (int)ceil(zz / c);                                  /* se la tabella non entra (96 kHz e oltre) si usa il filtro generale, stessa qualita' */
    if (hw > DSP_HWMAX || (uint64_t)Q * 2 * hw > PTAB_MAX) return 0;
    uint32_t taps = (uint32_t)(2 * hw);
    for (uint32_t q = 0; q < Q; q++) {
        double t = (double)q / Q, sum = 0; float *w = ptab + (size_t)q * taps;
        double tmp[2 * DSP_HWMAX];
        for (int k = 0; k < (int)taps; k++) { int n = -hw + 1 + k; double u = fabs((double)n - t) * c; tmp[k] = c * kern(u, zz); sum += tmp[k]; }
        for (int k = 0; k < (int)taps; k++) w[k] = (float)(tmp[k] / sum);
    }
    pt_R = R; pt_Q = Q; pt_taps = taps; pt_hw = hw; return 1;
}

void dsp_reset(dsp_t *d, uint32_t rate, uint8_t mt)
{
    ktab_init();
    pt_rate = 0;
    d->hist = DSP_Z + 2; memset(d->in, 0, sizeof d->in);
    if (mt) { memset(d->mid, 0, sizeof d->mid); d->k_rate = 0; }
    d->rate = rate ? rate : 44100; d->mt = mt;
    d->in_w = 0; d->mid_w = 0; d->rd = 0;
    uint32_t w = (uint32_t)(1024.0 * d->rate / 44100.0 + 0.5) & ~1u;
    if (w > 2048) w = 2048;
    if (w < 256) w = 256;
    d->ws_win = w; d->ws_hop = w / 2;
    d->ws_nom = 0; d->ws_prev = 0; d->ws_started = 0;
    memset(d->ws_tail, 0, sizeof d->ws_tail);
}

static uint64_t in_low(const dsp_t *d)
{
    double lo = d->mt ? d->ws_nom - d->ws_win / 4.0 : d->rd;
    if (d->mt && d->ws_started && (double)d->ws_prev < lo) lo = (double)d->ws_prev;
    lo -= (double)d->hist;
    return lo < 0 ? 0 : (uint64_t)lo;
}
uint32_t dsp_space(const dsp_t *d)
{
    uint64_t lo = in_low(d), used = d->in_w > lo ? d->in_w - lo : 0;   /* lettura che parte piu' avanti dell'inizio (rd > 0): ancora vuoto */
    if (!lo) used += d->hist;                                 /* gli zeri prima dell'inizio: durante i blocchi di silenzio l'anello si riempiva sopra, e il primo blocco della traccia usciva sporco */
    return used >= DSP_IN ? 0 : (uint32_t)(DSP_IN - used);
}
/* Lettura messa da parte: ingresso e posizione esatta. Sta in mid, che senza master tempo non si usa (dsp_reset col master tempo la butta) */
int dsp_keep(dsp_t *d)
{
    if (d->mt) return 0;
    memcpy(d->mid, d->in, sizeof d->mid);
    d->k_rate = d->rate; d->k_hist = d->hist; d->k_w = d->in_w; d->k_rd = d->rd;
    return 1;
}
int dsp_back(dsp_t *d)
{
    if (d->mt || !d->k_rate) return 0;
    dsp_reset(d, d->k_rate, 0);
    memcpy(d->in, d->mid, sizeof d->in);
    d->hist = d->k_hist; d->in_w = d->k_w; d->rd = d->k_rd; d->k_rate = 0;
    return 1;
}
uint32_t dsp_pending(const dsp_t *d)
{
    double c = d->mt ? d->ws_nom : d->rd;
    return d->in_w > c ? (uint32_t)(d->in_w - (uint64_t)c) : 0;
}
void dsp_push(dsp_t *d, const int16_t *pcm, uint32_t n)
{
    if (!pcm) for (uint32_t i = 0; i < n; i++) d->in[(d->in_w + i) & IM][0] = d->in[(d->in_w + i) & IM][1] = 0;      /* silenzio */
    else for (uint32_t i = 0; i < n; i++) { d->in[(d->in_w + i) & IM][0] = pcm[2 * i]; d->in[(d->in_w + i) & IM][1] = pcm[2 * i + 1]; }
    d->in_w += n;
}

/* --- WSOLA: un segmento (meta' finestra di uscita) --- */
static inline float monoin(const dsp_t *d, uint64_t i) { return (float)d->in[i & IM][0] + (float)d->in[i & IM][1]; }
/* 2.66t47: finestra di Hann in tabella (prima cosf per campione) e ricerca grossa su copie mono decimate
 * (prima conversione e somma dei due canali a ogni prodotto): a 96 kHz circa 4 volte meno lavoro. */
static float ws_hann[1024]; static uint32_t ws_hann_w;
static float ws_ma[256], ws_mb[520];
static int ws_step(dsp_t *d, double tempo)
{
    uint32_t W = d->ws_win, H = d->ws_hop, D = W / 4;
    double nom = d->ws_nom;
    if (nom < D) nom = D;                                      /* margine per la ricerca all'inizio */
    uint64_t p0 = (uint64_t)(nom + 0.5);
    if (p0 + D + W + 2 > d->in_w) return 0;                    /* servono altri campioni */
    if ((d->mid_w - (uint64_t)(d->rd > 2 ? d->rd - 2 : 0)) + H > DSP_MID) return 0;   /* uscita piena */
    uint64_t p = p0;
    if (d->ws_started) {
        uint64_t c = d->ws_prev + H;                           /* continuazione naturale del segmento precedente */
        uint32_t L = H;
        float best = -1e30f; int bd = 0;
        uint32_t dec = ((d->rate + 22050) / 44100) * 4;        /* passo della ricerca grossa: ~4 campioni a 44,1 kHz */
        if (dec < 4) dec = 4;
        uint32_t na = L / dec, nb = (2 * D + L) / dec + 1;
        if (na > 256) na = 256;
        if (nb > 520) nb = 520;
        uint64_t qb = p0 - D;
        for (uint32_t i = 0; i < na; i++) ws_ma[i] = monoin(d, c + (uint64_t)i * dec);
        for (uint32_t i = 0; i < nb; i++) ws_mb[i] = monoin(d, qb + (uint64_t)i * dec);
        for (uint32_t j = 0; j * dec <= 2 * D && j + na <= nb; j++) {   /* ricerca grossa */
            float s = 0; const float *b = ws_mb + j;
            for (uint32_t i = 0; i < na; i++) s += ws_ma[i] * b[i];
            if (s > best) { best = s; bd = (int)(j * dec) - (int)D; }
        }
        int lo = bd - (int)dec + 1, hi = bd + (int)dec - 1;
        if (lo < -(int)D) lo = -(int)D;
        if (hi > (int)D) hi = (int)D;
        best = -1e30f;
        for (int del = lo; del <= hi; del++) {                 /* rifinitura */
            float s = 0; uint64_t q = p0 + del;
            for (uint32_t n = 0; n < L; n += 2) s += monoin(d, c + n) * monoin(d, q + n);
            if (s > best) { best = s; bd = del; }
        }
        p = p0 + bd;
    }
    if (ws_hann_w != W) {
        const float k = 6.2831853f / (float)W;
        for (uint32_t n = 0; n < H && n < 1024; n++) ws_hann[n] = 0.5f - 0.5f * cosf(k * n);
        ws_hann_w = W;
    }
    for (uint32_t n = 0; n < H; n++) {
        float w1 = ws_hann[n], w2 = 1.0f - w1;                 /* Hann: w(n) + w(n+H) = 1 */
        for (int ch = 0; ch < 2; ch++) {
            float v = d->ws_tail[n][ch] + w1 * (float)d->in[(p + n) & IM][ch];
            if (v > 32767.f) v = 32767.f;
            if (v < -32768.f) v = -32768.f;
            d->mid[(d->mid_w + n) & MM][ch] = (int16_t)lrintf(v);
            d->ws_tail[n][ch] = w2 * (float)d->in[(p + H + n) & IM][ch];
        }
    }
    d->mid_w += H;
    d->ws_prev = p; d->ws_started = 1;
    d->ws_nom = nom + tempo * H;
    return 1;
}

/* Tabella polifase per il rapporto variabile (pitch): VP_P fasi + 1, 2*hw pesi ciascuna (normalizzati a somma 1),
 * dipende solo dal taglio c = 1/step (step > 1) e si ricostruisce quando c cambia di oltre l'1%. Per campione:
 * interpolazione lineare tra due fasi vicine e 2*hw prodotti per canale (prima: kernel calcolato a ogni passaggio). */
#define VP_P 64
#define VP_TAPMAX 62                                     /* (VP_P + 1) * 62 <= PTAB_MAX: passo fino a ~3,1 (96 kHz a +40%) */
#define vtab ptab                                        /* 2.66t46: buffer in comune (con 25 KB in piu' l'heap non bastava al FLAC) */
static int vt_hw, vt_taps;
static float ktab_at(float u)
{
    float fi = u * DSP_TS; int k = (int)fi; float fr = fi - (float)k;
    return ktab[k] + (ktab[k + 1] - ktab[k]) * fr;
}
static int vtab_build(double step)
{
    float c = step > 1.0 ? (float)(1.0 / step) : 1.0f;
    if (vt_c > 0 && fabsf(c - vt_c) <= 0.01f * vt_c) return vt_taps != 0;
    vt_c = c; vt_taps = 0; pt_rate = 0;
    int hw = (int)ceilf((float)DSP_Z / c);
    if (2 * hw > VP_TAPMAX) return 0;
    for (int ph = 0; ph <= VP_P; ph++) {
        float t = (float)ph / VP_P, sum = 0, *w = vtab + ph * 2 * hw;
        for (int k = 0; k < 2 * hw; k++) {
            float u = fabsf((float)(k - hw + 1) - t) * c;
            w[k] = u < (float)DSP_Z ? c * ktab_at(u) : 0.f; sum += w[k];
        }
        for (int k = 0; k < 2 * hw; k++) w[k] /= sum;
    }
    vt_hw = hw; vt_taps = 2 * hw;
    return 1;
}

/* Un campione ricampionato alla posizione rd: sinc con finestra, taglio a 1/step della frequenza della sorgente quando step > 1. */
static void resample_at(const int16_t (*src)[2], uint64_t mask, uint64_t i0, double rd, double step, float *l, float *r)
{
    uint64_t i = (uint64_t)rd; float t = (float)(rd - (double)i); i += i0;
    float c = step > 1.0 ? (float)(1.0 / step) : 1.0f;
    if (c == 1.0f && t == 0.f) { *l = src[i & mask][0]; *r = src[i & mask][1]; return; }
    float zz = (float)DSP_Z;
    int hw = (int)ceilf(zz / c); if (hw > DSP_HWMAX) { hw = DSP_HWMAX; zz = (float)hw * c; }
    float sl = 0, sr = 0, sw = 0;
    for (int n = -hw + 1; n <= hw; n++) {
        float u = fabsf((float)n - t) * c;
        if (u >= zz) continue;
        float fi = u * DSP_TS; int k = (int)fi; float fr = fi - (float)k;
        float w = c * (ktab[k] + (ktab[k + 1] - ktab[k]) * fr);
        uint64_t p = (i + (uint64_t)(int64_t)n) & mask;
        sl += w * (float)src[p][0]; sr += w * (float)src[p][1]; sw += w;
    }
    float inv = sw > 1e-6f ? 1.0f / sw : 1.0f;
    *l = sl * inv; *r = sr * inv;
}

int dsp_render(dsp_t *d, int16_t *out, double speed)
{
    if (speed < 0.01) speed = 0.01;
    if (speed > 4.0) speed = 4.0;
    double step = (d->mt ? 1.0 : speed) * (double)d->rate / 44100.0;
    int hw = (int)ceil(DSP_Z * (step > 1.0 ? step : 1.0)); if (hw > DSP_HWMAX) hw = DSP_HWMAX;
    d->hist = (uint32_t)hw + 2;
    double need = d->rd + step * CD_FRAMES + hw + 2;
    if (d->mt) {
        while ((double)d->mid_w < need) if (!ws_step(d, speed)) return 0;
    } else if ((double)d->in_w < need) return 0;
    const int16_t (*src)[2] = d->mt ? (const int16_t (*)[2])d->mid : (const int16_t (*)[2])d->in;
    uint64_t mask = d->mt ? MM : IM;
    double rd = d->rd;
    if ((d->mt || speed == 1.0) && ptab_build(d->rate)) {      /* rapporto fisso: fasi esatte */
        uint64_t pos = (uint64_t)llround(rd * pt_Q);
        d->hist = (uint32_t)pt_hw + 2;
        for (int j = 0; j < CD_FRAMES; j++) {
            uint64_t i = pos / pt_Q; uint32_t q = (uint32_t)(pos % pt_Q);
            float l, r;
            if (pt_Q == 1 && pt_R == 1) { l = src[i & mask][0]; r = src[i & mask][1]; }
            else {
                const float *w = ptab + (size_t)q * pt_taps; float sl = 0, sr = 0;
                uint64_t p0 = i + 1 - (uint64_t)pt_hw;                      /* i < hw all'inizio: l'indice si avvolge su zeri */
                for (uint32_t k = 0; k < pt_taps; k++) { const int16_t *x = src[(p0 + k) & mask]; sl += w[k] * (float)x[0]; sr += w[k] * (float)x[1]; }
                l = sl; r = sr;
            }
            float v[2] = { l, r };
            for (int ch = 0; ch < 2; ch++) {
                if (v[ch] > 32767.f) v[ch] = 32767.f;
                if (v[ch] < -32768.f) v[ch] = -32768.f;
                out[2 * j + ch] = (int16_t)lrintf(v[ch]);
            }
            pos += pt_R;
        }
        d->rd = (double)pos / pt_Q;
        return 1;
    }
    /* Conto dall'inizio del blocco, che a velocita' 1 cade su 1/75 di frame: sommando i passi all'infinito l'arrotondamento dipendeva da quanto si era
     * gia' ascoltato, e dopo un salto lo stesso punto usciva diverso di 1 LSB (96 kHz) */
    uint64_t i0 = (uint64_t)rd; rd -= (double)i0;
    if (speed == 1.0) rd = (double)llround(rd * 75.0) / 75.0;
    if (vtab_build(step)) {                                   /* rapporto variabile: tabella polifase */
        const int taps = vt_taps;
        d->hist = (uint32_t)vt_hw + 2;
        for (int j = 0; j < CD_FRAMES; j++) {
            uint64_t i = (uint64_t)rd; float fp = (float)(rd - (double)i) * VP_P; int ph = (int)fp; float fr = fp - (float)ph;
            const float *w0 = vtab + ph * taps, *w1 = w0 + taps; float sl = 0, sr = 0;
            uint64_t p0 = i0 + i + 1 - (uint64_t)vt_hw;
            for (int k = 0; k < taps; k++) {
                float w = w0[k] + (w1[k] - w0[k]) * fr; const int16_t *x = src[(p0 + (uint64_t)k) & mask];
                sl += w * (float)x[0]; sr += w * (float)x[1];
            }
            float v[2] = { sl, sr };
            for (int ch = 0; ch < 2; ch++) {
                if (v[ch] > 32767.f) v[ch] = 32767.f;
                if (v[ch] < -32768.f) v[ch] = -32768.f;
                out[2 * j + ch] = (int16_t)lrintf(v[ch]);
            }
            rd += step;
        }
        d->rd = (double)i0 + rd;
        return 1;
    }
    for (int j = 0; j < CD_FRAMES; j++) {
        float l, r; resample_at(src, mask, i0, rd, step, &l, &r);
        float v[2] = { l, r };
        for (int ch = 0; ch < 2; ch++) {
            if (v[ch] > 32767.f) v[ch] = 32767.f;
            if (v[ch] < -32768.f) v[ch] = -32768.f;
            out[2 * j + ch] = (int16_t)lrintf(v[ch]);
        }
        rd += step;
    }
    d->rd = (double)i0 + rd;
    return 1;
}
