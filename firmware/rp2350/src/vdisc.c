/* vdisc.c - disco virtuale: TOC, comandi del lettore, blocchi PCM a 75 al secondo, anello del CDJ basso. */
#include "vdisc.h"
#include "pcmz.h"
#include <string.h>
uint8_t g_vd_zok;
#include "engine.h"
#include "app.h"
#include "dsp.h"
#include "link.h"
#include "proto.h"
#include "wave.h"

vdisc_t g_vd;
static dsp_t    dsp;
static srcblk_t blk;
static uint8_t  have_blk;
static uint8_t  pay[6 + 2352] __attribute__((aligned(4)));
static uint32_t test_t0; static uint32_t test_n;

/* settori preparati dei cue (vd_pre): lettura del brano interrotta, da riprendere a next/media; cut = interrotta a meta' */
static struct { uint32_t xt; uint8_t on, x, slot, i, n, cut, qslot, go, sv, svs; uint32_t lba, next, qlba, hold, run, last, svl, svt; double media; } PF;   /* x: aggiunta (vd_extra), mandata fino all'ora xt; go: cue letto come brano; hold: letto il seguito del cue lanciato; run: blocchi del brano mandati di seguito, fino a last; sv: il CDJ si tiene i primi di svl nel posto svs */
/* 2.66t129: CUE tenuto in play (patch >= 238). Il CDJ ha gia' 42 settori del cue: finche' bastano la linea porta ancora il brano (al massimo SG_ROOM
 * blocchi, da seq). Il seguito, lba, si cerca all'ora at con la lettura gen; intanto escono i blocchi del brano gia' decodificati, e col seguito
 * pronto in coda si passa quando sono finiti, al massimo a at + ms (stima della ricerca) + more: SQ_SPARE prima che il seguito manchi. Senza segno (ms = 0) la ricerca e' lunga: si passa al suo primo blocco.
 * res: CUE lasciato durante la ricerca: il core 1 riprende il brano dove l'aveva lasciato, senza buttare i blocchi decodificati.
 * next: prossimo blocco del brano mentre la linea porta il cue, 0 = brano in linea */
static struct { uint32_t lba, at, gen, res, next; uint16_t seq; uint8_t ms, more; } SG;
static uint32_t gen_top;        /* ultima lettura chiesta al core 1 */
static uint32_t back_lba;       /* primo blocco dell'ultimo ritorno al brano */
static uint16_t sent_ms[32];    /* ora d'uscita degli ultimi blocchi del brano, per lba */
static uint32_t dsp_src;        /* prossimo frame della traccia dsp_trk da dare al DSP */
static uint8_t  dsp_trk;
static struct { uint32_t lba, src, gen, disc; uint8_t trk; } SV;   /* brano messo da parte (dsp_keep) al passaggio al seguito: prossimo blocco, 0 = niente; lettura del seguito gen */
#define SG_WAIT 40              /* oltre alla ricerca: lettura in corso del core 1 */
#define SG_LONG 250             /* ricerca lunga: i blocchi decodificati durano ~200 ms */
#define SG_ROOM 64              /* posto lasciato dal CDJ nell'anello oltre la riserva */
#define SG_FLY 24               /* al ritorno il blocco che manca al CDJ e' ancora in viaggio se e' uscito da poco: due buffer sulla linea, 4 blocchi per giro di vd_poll = ~90 ms */
#define SG_LOST 120             /* uscito da piu' ms: perso, si rimanda subito */
#define LEAD_LOST 300           /* il seguito che diventa il brano: il CDJ chiude l'attesa solo quando ne ha letto il primo blocco, e la richiesta puo' essersi incrociata */
#define SG_STEP 4               /* blocchi del brano da mandare dopo un ritorno, prima di cercare il seguito di un altro cue (al massimo stay ms in piu') */
#define SG_BLK 13               /* ms per blocco sulla linea al minimo (78 al secondo) */
#define SG_STAY 60              /* brano non ancora ripartito dopo il ritorno: il seguito aspetta ancora more - 10 ms, al massimo questi */
/* T_ALIVE per gli MP3 VBR letti da una stima. est (bit 1): nel CDJ possono esserci blocchi stimati; si spegne al primo blocco di un salto (F_CUT) o dopo EST_OUT
 * blocchi esatti, piu' di cio' che il CDJ puo' avere. num (bit 2): i blocchi del brano da qui in poi hanno i numeri che il CDJ aspetta: 1 per il seguito di un
 * cue (F_CUE), anche messo a orecchio; il ritorno (F_BACK) ha quello del brano lasciato. flow: che cosa comincia col prossimo blocco */
#define EST_OUT 900
enum { F_CUT = 1, F_CUE, F_BACK };
static struct { uint16_t n, blk; uint8_t flow, cue, song, seg, sseg, want; uint32_t lo, slo; } EN;   /* blk: flags degli ultimi campioni; cue: flusso di un cue; seg, lo: numeri
 * (SB_SEG) e primo settore del flusso; song, sseg, slo: num, seg e lo del brano lasciato per un cue; want: seg della prossima lettura, 0 = libera */
static uint32_t lead_lba, lead_ms;                             /* vd_lead: seguito che sta diventando il brano, 0 = da allora la linea ha preso un'altra strada; ms: uscita del suo primo blocco */
static uint8_t en_seg(void) { return EN.flow == F_BACK ? EN.sseg : EN.flow ? 0 : EN.seg; }   /* il flusso in corso, se e' cominciato */
static void sg_off(void) { SG.lba = SG.gen = SG.res = SG.next = 0; }
static void en_save(void)                                      /* la linea sta per lasciare il brano per un cue */
{
    if (SG.next || EN.flow == F_BACK) return;
    EN.sseg = en_seg(); EN.song = g_vd.num; EN.slo = EN.lo;
}
static void pf_save(void) { if (PF.x) { g_vd.pre_xn = PF.i; PF.xt = plat_ms(); } else g_vd.pre_n[PF.slot] = PF.i; }
static void pf_cut(void)                                       /* i settori gia' mandati restano buoni: si riprende da li' */
{
    if (!PF.on && !PF.hold) return;
    if (PF.on) pf_save();
    PF.on = 0; PF.hold = PF.qlba = 0; PF.cut = 1; g_vd.next_lba = PF.next; g_vd.media = PF.media;
}

#define KEEP_BLOCKS 6           /* blocchi lasciati nell'anello del CDJ a un cambio di velocita' (80 ms) */

void vd_init(void)
{
    memset(&g_vd, 0, sizeof g_vd);
    g_vd.pre_back = PRE_BACK_237; g_vd.speed = 1.0; g_vd.target_fill = 200;   /* il CDJ conta anche ~14 settori dell anello: ~26 blocchi avanti nella FIFO da 64 della patch, ~38 restano come storia per i seek indietro del decoder */
    dsp_reset(&dsp, 44100, 0);
}

int vd_track_of(uint32_t lba)
{
    for (int t = 0; t < g_lib.ntracks; t++)
        if (lba >= g_lib.tracks[t].start && lba < g_lib.tracks[t].start + g_lib.tracks[t].sectors) return t;
    return -1;
}
uint32_t vd_media_lba(void) { return (uint32_t)(g_vd.media / 588.0); }

void vd_toc(int fix)
{
    uint8_t toc[5 + 3 * MAX_TRACKS + 1];
    int n = g_lib.ntracks;
    toc[0] = (uint8_t)n; wr32le(toc + 1, g_lib.leadout);
    for (int t = 0; t < n; t++) wr24le(toc + 5 + 3 * t, g_lib.tracks[t].start);
    toc[5 + 3 * n] = 0x5A;
    link_send(T_TOC, toc, (uint16_t)(5 + 3 * n + (fix != 0)));
}
void vd_disc_loaded(void)
{
    int n = g_lib.ntracks;
    vd_toc(0);
    vd_pre_reset(); PF.cut = 0; sg_off();
    g_vd.pre_on = 0; g_vd.pre_end = 0; g_vd.est = 0; g_vd.num = 1; memset(&EN, 0, sizeof EN);
    g_vd.loaded = n > 0; g_vd.streaming = 0; g_vd.gen = ++gen_top; memset(g_vd.lb_tag, 0xFF, sizeof g_vd.lb_tag);
    /* 2.66t75: posizione all'inizio del disco, come il salto (DRV 3, 0) del caricamento: se quel messaggio manca, il
     * PLAY ripartiva dalla posizione del disco di prima e il CDJ scartava i blocchi finche' non risaltava (~12 s) */
    g_vd.media = n > 0 ? (double)g_lib.tracks[0].start * 588.0 : 0;
    c1_send(C1_STOP, 0, 0, 0, g_vd.gen);
}

/* 2.66t129: a frequenza diversa da 44,1 kHz si legge DSP_PRE frame prima del punto: il ricampionatore partiva con degli zeri al posto dei campioni di
 * prima, e i primi ~10 campioni uscivano piu' bassi (il primo del 27%): uno scatto a ogni salto e a ogni giunzione dei cue */
static uint32_t src_at(double media, uint32_t *pre)            /* punto nel file della traccia; pre: frame da leggere prima */
{
    const track_t *tr = &g_lib.tracks[vd_track_of((uint32_t)(media / 588.0))];
    uint32_t src = (uint32_t)((media - (double)tr->start * 588.0) * tr->rate / 44100.0);   /* frame a 44,1 kHz dall'inizio della traccia */
    *pre = tr->rate == 44100 || g_vd.mt ? 0 : src < DSP_PRE ? src : DSP_PRE;
    return src;
}
static void dsp_at(double media)                               /* inizio di una lettura chiesta con c1_play */
{
    uint32_t pre, src = src_at(media, &pre);
    dsp_reset(&dsp, g_lib.tracks[vd_track_of((uint32_t)(media / 588.0))].rate, g_vd.mt); dsp.rd = pre;
    dsp_trk = (uint8_t)vd_track_of((uint32_t)(media / 588.0)); dsp_src = src - pre;
}
_Static_assert(2 + VD_PRE_SLOTS * VD_PRE_N - 1 < C1_EXACT, "a di C1_PLAY");
static void c1_play(double media, uint8_t a, uint32_t gen, uint32_t fl)   /* fl: C1_REST_EX o 0 */
{
    uint32_t pre, src = src_at(media, &pre);
    c1_send(C1_PLAY, a, (uint32_t)vd_track_of((uint32_t)(media / 588.0)) | (uint32_t)EN.want << 8 | fl, src - pre, gen); EN.want = 0;
}
static uint8_t ex;                                             /* la prossima restart_at e' un hot cue */
static uint8_t hot;                                            /* il seguito chiesto e' di un cue pronto di un MP3 VBR: posizione esatta, mai i numeri di un tratto stimato */
static uint8_t mute;                                           /* vd_mute: i campioni restano in coda, cosi' il core 1 non decodifica e scandisce */
static void restart_at(double media)
{
    g_vd.restarts++; mute = 0;
    uint32_t lba = (uint32_t)(media / 588.0);
    int t = vd_track_of(lba);
    g_vd.gen = ++gen_top; SG.gen = SG.res = 0; have_blk = 0; g_vd.pre_on = 0;
    if (t < 0) { g_vd.streaming = 0; c1_send(C1_STOP, 0, 0, 0, g_vd.gen); return; }
    if (PF.on && !PF.x) g_vd.pre_mk[PF.slot] = PF.lba + PF.n - KEEP_BACK;
    int vb = g_lib.tracks[t].vbr;                              /* gli altri file: comandi al core 1 come sempre */
    c1_play(media, PF.on ? PF.x ? vb ? C1_EXACT : 0 : (uint8_t)(2 + PF.slot * VD_PRE_N + PF.n - PF.i - 1) : ex && vb ? C1_EXACT : g_vd.fast, g_vd.gen, 0);
    ex = 0; dsp_at(media);
    g_vd.media = media; g_vd.streaming = 1; g_vd.next_lba = (uint32_t)(media / 588.0 + 0.5);
    test_t0 = plat_ms(); test_n = 0;
}
/* 2.66t95: cambio traccia. Il firmware salta 52 settori prima dell'inizio e la patch ne chiede altri 24 di storia: ~1 s della
 * traccia precedente che non si sente mai (il DSP legge dall'inizio della traccia) ma costava una ricerca in fondo al file
 * di prima e 76 blocchi di linea. Al loro posto silenzio (compresso quasi a zero): si apre subito la traccia nuova. */
#define PRE_MIN 70                                             /* 76 +/- 6 */
#define PRE_MAX 82
/* 2.66t110: settori preparati dei cue (patch 224, PLAY sulla pagina dei cue): i primi VD_PRE_N di un punto vanno in uno dei 3 posti del CDJ
 * (T_PCM/T_PCMZ con il bit 31 nell'lba, indice e posto al posto di seq). Si interrompe la lettura del brano, che riprende dal blocco
 * dopo: intanto suona la riserva del CDJ. Una richiesta del CDJ (vd_seek) ha la precedenza. */
int vd_pre_busy(uint32_t *lba) { if (PF.on && lba) *lba = PF.lba; return PF.on; }
static uint8_t pf_len(uint32_t lba, int t)
{
    uint32_t left = g_lib.tracks[t].start + g_lib.tracks[t].sectors - lba;
    return (uint8_t)(left < VD_PRE_N ? left : VD_PRE_N);
}
int vd_pre_ready(uint8_t slot)                                 /* settori sufficienti per il passaggio */
{
    int t = vd_track_of(g_vd.pre_slot[slot]); uint8_t n = t < 0 ? 0 : pf_len(g_vd.pre_slot[slot], t);
    return t >= 0 && g_vd.pre_n[slot] >= (n < VD_PRE_OK ? n : VD_PRE_OK);
}
static int pf_start(uint8_t slot, uint32_t lba)                /* PF.next e PF.media: ripresa del brano, gia' scelti */
{
    int t = vd_track_of(lba);
    if (t < 0) return 0;
    if (g_vd.pre_slot[slot] != lba || g_vd.pre_n[slot] >= pf_len(lba, t)) g_vd.pre_n[slot] = 0;
    g_vd.pre_slot[slot] = lba;
    PF.on = 1; PF.x = 0; PF.slot = slot; PF.lba = lba; PF.i = g_vd.pre_n[slot]; PF.n = pf_len(lba, t);
    restart_at((double)(lba + PF.i) * 588.0);
    g_vd.next_lba = PF.next; g_vd.media = PF.media;
    return 1;
}
/* MP3 VBR: 1 = i settori di un hot cue da lba in poi si possono cercare senza stime (g_lib.exact) */
int vd_exact(uint32_t lba)
{
    int t = vd_track_of(lba); if (t < 0) return 0;
    const track_t *tr = &g_lib.tracks[t]; uint32_t n = lba + VD_PRE_X + 4 - tr->start, e = g_lib.exact;
    if (!tr->vbr) return 1;
    return g_lib.exact_trk == t && (e == 0xFFFFFFFFu || (uint64_t)(n < tr->sectors ? n : tr->sectors) * 588 * tr->rate / 44100 <= e);
}
int vd_pre(uint8_t slot, uint32_t lba)
{
    if (!vd_exact(lba) || !g_vd.pre_ok || !g_vd.streaming || g_vd.pre_on || g_vd.fast || PF.hold || slot >= VD_PRE_SLOTS) return 0;
    if (PF.on) pf_save();                                      /* un altro punto: la ripresa resta quella */
    else { PF.next = g_vd.next_lba; PF.media = g_vd.media; }
    PF.qlba = 0;
    return pf_start(slot, lba);
}
/* 2.66t129: aggiunta (patch >= 238), settori 42-58 di un solo cue, gia' completo nel suo posto: col CUE tenuto lasciano il tempo di cercare il
 * seguito anche nei file lenti (FLAC 96/24 poco compressi). 1 = avviata */
int vd_extra(uint8_t slot)
{
    uint32_t lba = g_vd.pre_slot[slot]; int t = vd_track_of(lba);
    if (!VD_EXTRA || !g_vd.streaming || g_vd.pre_on || g_vd.fast || PF.on || PF.hold || t < 0 || g_lib.tracks[t].start + g_lib.tracks[t].sectors - lba < VD_PRE_X) return 0;
    if (g_vd.pre_x != lba) { g_vd.pre_x = lba; g_vd.pre_xn = VD_PRE_N; }
    if (g_vd.pre_xn >= VD_PRE_X) return 0;
    PF.next = g_vd.next_lba; PF.media = g_vd.media; PF.qlba = 0;
    PF.on = PF.x = 1; PF.slot = slot; PF.lba = lba; PF.i = g_vd.pre_xn; PF.n = VD_PRE_X;
    restart_at((double)(lba + PF.i) * 588.0);
    g_vd.next_lba = PF.next; g_vd.media = PF.media;
    vd_keep(VD_PRE_SLOTS, lba + VD_PRE_X);
    return 1;
}
void vd_xlost(uint32_t lba)                                    /* lanciato coi 42 settori: se l'aggiunta doveva esserci, al CDJ manca un blocco e si rimanda */
{
    if (g_vd.pre_x == lba && g_vd.pre_xn >= VD_PRE_X && plat_ms() - PF.xt > 200) g_vd.pre_xn = VD_PRE_N;
}
/* 2.66t117: PLAY su un cue non pronto (patch >= 231): si legge come brano, dal primo settore, dietro ai blocchi che il CDJ ha gia'. Il CDJ
 * passa appena ne ha 12 e trova il seguito nella sua FIFO: una ricerca sola, niente DRV_SEEK. */
int vd_sent(uint32_t lba)                                      /* cue tra gli ultimi blocchi mandati di seguito (o il prossimo): il CDJ passa su quelli */
{
    uint32_t nx = PF.on ? PF.next : g_vd.next_lba;
    return nx == PF.last + 1 && nx - lba <= PF.run && nx - lba <= 200;
}
static uint8_t mark_rd;                                        /* vd_keep chiamato da vd_mark: se il segno manca si rilegge */
void vd_keep(uint8_t slot, uint32_t end)
{
    int t = vd_track_of(end - 1); track_t *tr = &g_lib.tracks[t]; g_vd.pre_mk[slot] = end - KEEP_BACK;
    if (t >= 0) c1_send(C1_KEEP, slot, (uint32_t)t, (uint32_t)((uint64_t)(end - tr->start) * 588 * tr->rate / 44100), mark_rd);
}
/* Posto completo ma senza uno dei due segni (file riaperto, cue partito dalla FIFO, preparazione finita prima del blocco dopo): si rifa' da solo, cosi' il lancio non
 * fa mai una ricerca lunga. Al massimo 3 volte di fila: vicino alla fine del file il segno non si completa */
int vd_mark(void)
{
    static uint32_t ms, who[KEEP_2]; static uint8_t n[KEEP_2], mk_i = KEEP_2;
    if (!g_vd.streaming || g_vd.pre_on || g_vd.fast || PF.on || PF.hold || PF.sv) return 0;
    if (mk_i < KEEP_2 && plat_ms() - ms < 400 && !(g_lib.kept_ms[mk_i] && g_lib.kept_ms[mk_i + KEEP_2])) return 1;   /* in lettura */
    mk_i = KEEP_2;
    for (uint8_t i = 0; i < KEEP_2; i++) {
        uint32_t lba = i < VD_PRE_SLOTS ? g_vd.pre_slot[i] : g_vd.pre_x; int t = vd_track_of(lba); if (t < 0 || t != vd_track_of(g_vd.next_lba) || !vd_exact(lba)) continue;
        if (who[i] != lba) { who[i] = lba; n[i] = 0; }
        uint32_t len = i < VD_PRE_SLOTS ? pf_len(lba, t) : VD_PRE_X;
        if ((i < VD_PRE_SLOTS ? g_vd.pre_n[i] : g_vd.pre_xn) < len) { n[i] = 0; continue; }
        if (g_vd.pre_mk[i] == lba + len - KEEP_BACK && g_lib.kept_ms[i] && g_lib.kept_ms[i + KEEP_2]) { n[i] = 0; continue; }
        if (n[i] >= 3) continue;
        n[i]++; mk_i = i; ms = plat_ms(); mark_rd = 1; vd_keep(i, lba + len); mark_rd = 0; return 1;
    }
    return 0;
}
int vd_go(uint8_t slot, uint32_t lba)
{
    if (!g_vd.streaming || g_vd.pre_on || g_vd.fast || vd_track_of(lba) < 0 || (slot < VD_PRE_SLOTS && !vd_exact(lba))) return 0;
    int sent = !SG.gen && !SG.res && !g_lib.est && !g_vd.est && vd_sent(lba);
    en_save(); sg_off(); lead_lba = 0;
    PF.sv = slot < VD_PRE_SLOTS && !(sent && PF.last - lba > 120);   /* il CDJ copia dalla FIFO al posto, un settore per giro del servo */
    if (PF.sv) {
        uint8_t q[7] = { 254, slot }; wr32le(q + 2, lba | 0x80000000u); link_send(T_PCMZ, q, sizeof q);
        PF.svs = slot; PF.svl = lba; PF.svt = 0;
        if (g_vd.pre_slot[slot] != lba) { g_vd.pre_slot[slot] = lba; g_vd.pre_n[slot] = 0; }
    }
    if (sent) vd_pre_abort();                                  /* tornare indietro raddoppierebbe i blocchi: si continua il brano */
    else { pf_cut(); PF.cut = 0; ex = slot < VD_PRE_SLOTS; restart_at((double)lba * 588.0); EN.flow = F_CUE; }
    PF.go = 1; if (PF.sv) vd_keep(slot, lba + pf_len(lba, vd_track_of(lba)));
    return 1;
}
static void vd_kept(void)                                      /* i settori del cue lanciato sono tutti nel suo posto */
{
    int t = vd_track_of(PF.svl); uint32_t d = PF.last + 1 - PF.svl;
    if (t < 0 || g_vd.pre_slot[PF.svs] != PF.svl) { PF.sv = 0; return; }
    if (!PF.svt) { if (d >= pf_len(PF.svl, t) && d <= PF.run) PF.svt = (plat_ms() + 500) | 1; }
    else if ((int32_t)(plat_ms() - PF.svt) >= 0) { g_vd.pre_n[PF.svs] = pf_len(PF.svl, t); PF.sv = 0; }
}
void vd_pre_next(uint8_t slot, uint32_t lba) { PF.qslot = slot; PF.qlba = PF.on && lba && vd_exact(lba) ? lba : 0; }   /* da preparare subito dopo quello in corso, 0 = niente */
int vd_pre_left(void) { return PF.on ? PF.n - PF.i : 0; }
void vd_pre_abort(void)                                        /* la scorta del brano sta finendo: si torna li' */
{
    if (!PF.on) return;
    pf_cut(); PF.cut = 0; EN.want = en_seg();
    restart_at(g_vd.media); g_vd.next_lba = PF.next;
}
void vd_pre_reset(void)                                        /* posti vuoti, qui e nel CDJ */
{
    PF.sv = 0;
    if (!g_vd.pre_ok) return;
    uint8_t q[7] = { 255, 0, 0, 0, 0, 0x80, 0 };
    pf_cut(); c1_send(C1_KEEP, 255, 0, 0, 0); g_vd.pre_x = 0xFFFFFFFFu;
    for (int i = 0; i < VD_PRE_SLOTS; i++) { g_vd.pre_slot[i] = 0xFFFFFFFFu; g_vd.pre_n[i] = 0; q[1] = (uint8_t)i; link_send(T_PCMZ, q, sizeof q); }
}
/* Solo con la linea sul brano, dentro la traccia t o prima, e niente in corso: gli inizi delle tracce dopo cambiano insieme qui e nel CDJ.
 * LEN_NEAR: oltre a cio' che il core 1 ha gia' letto e il DSP tiene */
#define LEN_NEAR 1000
int vd_fix_len(int t, uint32_t frames)
{
    track_t *tr = &g_lib.tracks[t]; uint32_t n = (uint32_t)(((uint64_t)frames * 44100 / tr->rate + 587) / 588), end = tr->start + tr->sectors;
    if (n < 75) n = 75;
    int32_t d = (int32_t)(n - tr->sectors); uint32_t e = d < 0 ? end + (uint32_t)d : end;
    if (g_vd.next_lba + LEN_NEAR > e || SG.lba || SG.gen || SG.res || SG.next || PF.on || PF.sv || PF.hold || PF.cut || g_vd.pre_on || g_vd.pre_go || g_vd.fast) return 0;
    tr->frames = frames;
    if (!d) return 1;
    int far = g_vd.pre_x != 0xFFFFFFFFu && g_vd.pre_x >= e;
    for (int i = 0; i < VD_PRE_SLOTS; i++) far |= g_vd.pre_slot[i] != 0xFFFFFFFFu && g_vd.pre_slot[i] >= e;
    if (far) vd_pre_reset();                                   /* cue pronti di una traccia che si sposta */
    SV.lba = 0;
    for (int i = 0; i < 256; i++) if (g_vd.lb_tag[i] >= e) g_vd.lb_tag[i] = 0xFFFFFFFFu;
    for (int i = t + 1; i < g_lib.ntracks; i++) g_lib.tracks[i].start += (uint32_t)d;
    g_lib.leadout += (uint32_t)d; tr->sectors = n;
    vd_toc(1);
    return 1;
}
static int track_pre(uint32_t lba)
{
    for (int t = 1; t < g_lib.ntracks; t++) {
        uint32_t s = g_lib.tracks[t].start;
        if (lba < s && s - lba <= PRE_MAX) return (g_vd.pre_end == s || s - lba >= PRE_MIN) ? t : -1;   /* ritentativi del decoder */
    }
    return -1;
}
static void seek_to(uint32_t lba)
{
    if (!ex && g_vd.streaming && g_vd.lb_tag[lba & 255] == lba && (uint32_t)(g_vd.next_lba - lba) <= 200) {
        restart_at((double)g_vd.lb_media[lba & 255]);       /* blocco gia' mandato: stessa posizione nel file (conta col pitch) */
        g_vd.next_lba = lba;
        return;
    }
    restart_at((double)lba * 588.0);
}
#define FOLLOW 64                                              /* settori: il firmware chiede vicino alla lettura, al massimo poco oltre cio' che e' gia' uscito */
static uint8_t near;                                           /* vd_follow */
void vd_seek(uint32_t lba)
{
    if (!g_vd.loaded) return;
    if (!near) lead_lba = 0;
    int gone = SG.gen || SG.res; PF.go = PF.sv = 0; sg_off();       /* gone: il core 1 ha gia' lasciato il brano */
    if (PF.hold && lba == g_vd.next_lba) { PF.hold = 0; PF.cut = 0; return; }   /* il seguito del cue, gia' in lettura */
    pf_cut();
    int cut = PF.cut | gone; PF.cut = 0;
    int p = g_vd.fast ? -1 : track_pre(lba);
    if (p > 0) {
        restart_at((double)g_lib.tracks[p].start * 588.0);
        g_vd.pre_end = g_lib.tracks[p].start; g_vd.pre_on = 1;
        g_vd.next_lba = lba; g_vd.media = (double)lba * 588.0; EN.flow = F_CUT;
        return;
    }
    if (lba < g_vd.pre_end || lba > g_vd.pre_end + 300) g_vd.pre_end = 0;
    if (g_vd.streaming && lba == g_vd.next_lba && !cut && !ex) return;   /* e' gia' il prossimo blocco */
    if (near) EN.want = en_seg();
    seek_to(lba); if (!near) EN.flow = F_CUT;
}
int vd_follow(uint32_t lba)
{
    uint32_t n = vd_song();
    if (!g_vd.streaming || SG.lba || SG.next || PF.hold || g_vd.pre_on || g_vd.fast || !en_seg() || lba + FOLLOW < EN.lo || lba > n + FOLLOW || vd_track_of(lba) != vd_track_of(n)) return 0;
    near = 1; vd_seek(lba); near = 0;
    return 1;
}
void vd_seek_exact(uint32_t lba) { ex = 1; vd_seek(lba); ex = 0; }
void vd_mute(uint32_t lba)
{
    pf_cut(); PF.cut = PF.go = PF.sv = 0; PF.hold = 0; sg_off(); g_vd.pre_end = 0; ex = 0;
    restart_at((double)g_lib.tracks[vd_track_of(lba)].start * 588.0);   /* il file dev'essere aperto (dopo STOP non lo e') */
    mute = 1; g_vd.streaming = 0; g_vd.next_lba = lba; g_vd.media = (double)lba * 588.0;
}
/* ---- CUE tenuto in play (SG) ---- */
uint32_t vd_song(void) { return SG.next ? SG.next : PF.on || PF.hold ? PF.next : g_vd.next_lba; }   /* prossimo blocco del brano */
void vd_lead(uint32_t lba) { EN.flow = F_CUE; lead_lba = lba; }
void vd_hot(int on) { hot = (uint8_t)on; }
void vd_cue_song(uint32_t song) { SG.next = song; }
void vd_cue(uint32_t lba) { en_save(); uint32_t n = vd_song(); int sv = SV.lba == n && SV.gen == g_vd.gen; ex = hot; vd_seek(lba); ex = 0; EN.flow = F_CUE; SG.next = n; if (sv) SV.gen = g_vd.gen; }   /* seguito del cue adesso */
static int sg_fly(uint32_t lba)                                /* blocco in arrivo da solo: ancora da mandare, o in viaggio */
{
    uint32_t n = g_vd.next_lba - lba;
    return n + 10 <= 10 || (n <= SG_FLY && (uint16_t)((uint16_t)plat_ms() - sent_ms[lba & 31]) < SG_LOST);
}
/* Alla scadenza (SG.at): il brano e' gia' passato sul seguito dopo la richiesta, o ci arriva da solo nel tempo che resta (ricerca e
 * SG.more; il primo blocco e il margine restano). Per il CDJ quei blocchi valgono per tutti e due: niente ricerca, e il brano non perde niente */
static int sg_self(void)
{
    if (g_lib.est || g_vd.est) return 0;                       /* tempi stimati: non sono i settori del cue */
    int32_t k = (int32_t)(SG.lba - g_vd.next_lba);
    if (k <= 0) return -k <= (uint16_t)(g_vd.seq - SG.seq);
    return g_vd.next_lba - back_lba >= SG_STEP && k * SG_BLK <= (SG.ms ? SG.ms : 100) + SG.more;
}
/* contatori (cuestat_t). gen: ricerca del seguito del tocco in corso, 0 = nessuna; go: passaggio della linea, 0 = non ancora; ms: stima */
cuestat_t g_cs = { .err = INT16_MIN, .min = INT16_MAX };
static struct { uint32_t gen, go; uint8_t ms; } CT;
static void ct_go(uint32_t gen, uint32_t now) { CT.gen = gen; CT.go = now; g_cs.seek++; }
void vd_cue_stat(uint32_t due)
{
    if (!CT.gen) return;
    int ok = g_lib.sk_gen == CT.gen; uint32_t at = ok ? g_lib.sk_end : plat_ms();
    if (ok && CT.ms) { int d = g_lib.sk_ms - CT.ms; if (d > g_cs.err) g_cs.err = (int16_t)d; if (d > 0) g_cs.over++; }
    if (ok && (int32_t)(CT.go - at) > 0) at = CT.go;           /* pronto prima del passaggio */
    int32_t m = (int32_t)(due - at);
    if (ok ? CT.go != 0 : m < 0) { if (m < g_cs.min) g_cs.min = (int16_t)(m < INT16_MIN ? INT16_MIN : m); if (m < 0) g_cs.late++; }
    CT.gen = 0;
}
void vd_later(uint32_t lba, uint32_t at, int ms, int more)
{
    g_cs.asked++; CT.gen = 0; CT.ms = (uint8_t)ms;
    /* brano non in linea: niente da guadagnare; aggiunta in corso: la scorta c'e' e tornare al brano sarebbe una ricerca in piu'; gia' in cerca di un
     * altro seguito: si rifa' */
    if (SG.next || (PF.on && PF.x) || PF.hold || !g_vd.streaming || vd_track_of(lba) < 0 || (SG.gen && lba != SG.lba)) { vd_cue(lba); ct_go(g_vd.gen, plat_ms()); return; }
    if (g_vd.next_lba - lba - 1 < SG_FLY && sg_fly(lba)) { at = plat_ms(); more = 0; }   /* appena uscito come brano: se il CDJ l'ha avuto prima del CUE non gli serve piu'. Si cerca e si passa subito, i doppioni li scarta */
    SG.lba = lba; SG.at = at; SG.seq = g_vd.seq; SG.ms = (uint8_t)ms; SG.more = (uint8_t)more;
}
uint32_t vd_wait(void) { return SG.lba; }
void vd_sooner(uint32_t at) { if ((int32_t)(at - SG.at) < 0) SG.at = at; }
void vd_cue_stays(void) { SV.lba = 0; if (SG.lba) { ex = hot; vd_seek(SG.lba); ex = 0; EN.flow = F_CUE; } SG.next = 0; }        /* PLAY col CUE premuto: il cue diventa il brano */
static int sg_due(void)                                       /* 1 = la linea e' passata al cue */
{
    int32_t d = (int32_t)(plat_ms() - SG.at);
    if (!SG.lba || d < 0) return 0;
    if (PF.on && PF.next == SG.lba && !hot) { vd_pre_abort(); ct_go(g_vd.gen, plat_ms()); return 1; }
    if (PF.on || !g_vd.streaming) { vd_cue(SG.lba); ct_go(g_vd.gen, plat_ms()); return 1; }
    if (SG.ms && !SG.gen && g_vd.next_lba - back_lba < SG_STEP && d < (SG.more > SG_STAY + 10 ? SG_STAY : SG.more - 10)) return 0;   /* ritorno ancora in cerca: tagliarlo ora lo ripeterebbe uguale a ogni CUE, e la riserva calerebbe */
    if (!SG.gen && sg_self()) { g_cs.song++; sg_off(); return 0; }
    if (!SG.gen) { SG.gen = ++gen_top; ct_go(SG.gen, 0); c1_play((double)SG.lba * 588.0, C1_REST, SG.gen, hot ? C1_REST_EX : 0); }
    int have = have_blk && blk.gen == SG.gen;
    int last = SG.ms && SG.ms + SG_WAIT < SG_LONG ? SG.ms + SG_WAIT : SG_LONG;
    if (g_vd.next_lba == SG.lba && d < last) return 0;         /* il brano e' proprio al seguito: il CDJ lo prenderebbe come brano, prima esce questo blocco */
    if (!have) { if (d < last) return 0; }
    else if (d < (SG.ms ? SG.ms + SG.more : 0) && dsp_pending(&dsp) > dsp.rate / 75 + dsp.hist) return 0;   /* il brano gia' decodificato esce tutto */
    uint32_t lba = SG.lba, n = g_vd.next_lba;
    SV.lba = !g_vd.pre_on && dsp_keep(&dsp) ? n : 0; SV.src = dsp_src; SV.trk = dsp_trk; SV.gen = SG.gen; SV.disc = g_lib.disc_seq;
    en_save(); g_vd.gen = SG.gen; sg_off(); lead_lba = 0; SG.next = n; EN.flow = F_CUE; CT.go = plat_ms(); if (!have) have_blk = 0;
    dsp_at((double)lba * 588.0);
    g_vd.next_lba = lba; g_vd.media = (double)lba * 588.0; g_vd.pre_on = 0; g_vd.restarts++;
    return 1;
}
/* La patch 238 ripete anche il seguito che diventa il brano (ogni 1,5 s): 1 = si sta ancora cercando o e' appena uscito. Uscito da piu' di LEAD_LOST e' perso */
int vd_lead_again(uint32_t lba) { return lba && lead_lba == lba && g_vd.streaming && (EN.flow == F_CUE || plat_ms() - lead_ms < LEAD_LOST); }
int vd_again(uint32_t lba)                                     /* seguito chiesto di nuovo: 1 = sta gia' arrivando */
{
    if (SG.lba) { if (lba != SG.lba) return 0; vd_sooner(plat_ms()); return 1; }
    return g_vd.streaming && !PF.on && !PF.hold && !g_vd.est && sg_fly(lba);
}
/* Il brano riprende dov'era rimasto: i campioni messi da parte al passaggio, e il core 1 dal blocco dopo. Prima ne rileggeva uno a ogni CUE. Vale solo se da
 * allora la linea ha portato il seguito e basta: ogni salto, STOP, caricamento o cambio di master tempo cambia g_vd.gen */
static int sv_back(uint32_t lba)
{
    if (!SV.lba || lba != SV.lba || SV.gen != g_vd.gen || !g_vd.streaming || SV.disc != g_lib.disc_seq || g_vd.mt) return 0;
    const track_t *tr = &g_lib.tracks[SV.trk]; uint32_t src = SV.src; int t = SV.trk;
    if (src >= (uint32_t)((uint64_t)tr->sectors * 588 * tr->rate / 44100)) {   /* traccia gia' letta tutta: si continua con la prossima, come decode_step */
        src = 0; if (++t >= g_lib.ntracks || g_lib.tracks[t].rate != tr->rate) return 0;
    }
    if (!dsp_back(&dsp)) return 0;
    SV.lba = 0; dsp_src = src; dsp_trk = (uint8_t)t; have_blk = 0;
    g_vd.gen = ++gen_top; g_vd.restarts++; g_vd.pre_on = 0;
    g_vd.next_lba = lba; g_vd.media = (double)lba * 588.0;
    c1_send(C1_PLAY, 0, (uint32_t)t | (uint32_t)EN.sseg << 8, src, g_vd.gen);
    return 1;
}
/* CUE lasciato: il CDJ aspetta il blocco lba (+-2) del brano. Col brano ancora in linea arriva da solo (SG.res), altrimenti si riparte (sv_back) */
void vd_back(uint32_t lba, int lost)
{
    int fly = lost ? g_vd.next_lba - lba + 10 <= 10 : sg_fly(lba);   /* lost: conta solo se deve ancora uscire */
    if (SG.lba && g_vd.streaming && !PF.on && fly) {
        if (SG.gen) { uint32_t g = SG.res ? SG.res : g_vd.gen; SG.res = ++gen_top; c1_send(C1_BACK, 0, SG.gen, g, SG.res); back_lba = g_vd.next_lba; }
        SG.lba = SG.gen = 0; return;
    }
    /* CUE breve, o cue partito dalla FIFO: la linea non ha mai lasciato il brano */
    if (!SG.next && !SG.gen && (!SG.res || lost) && !PF.on && !PF.hold && g_vd.streaming && fly) { if (!SG.res) sg_off(); return; }
    sg_off(); lead_lba = 0;
    pf_cut(); PF.cut = PF.go = PF.sv = 0;
    if (!sv_back(lba)) { EN.want = EN.sseg; seek_to(lba); }
    EN.flow = F_BACK;
    back_lba = g_vd.next_lba;
}

void vd_drv(uint8_t op, uint32_t arg)
{
    switch (op) {
    case DRV_PLAY: if (arg != 0xFFFFFFFFu) vd_seek(arg); else if (!g_vd.streaming) vd_seek(vd_media_lba()); break;
    case DRV_SEEK: vd_seek(arg); break;
    case DRV_PAUSE: break;                                     /* l'anello del CDJ resta pieno: niente da fare */
    case DRV_STOP: case DRV_FLUSH:
        pf_cut(); PF.cut = 0; sg_off();
        g_vd.streaming = 0; g_vd.gen = ++gen_top; c1_send(C1_STOP, 0, 0, 0, g_vd.gen); break;
    case DRV_SCAN: break;                                      /* ricerca con audio: la fa il firmware dall'anello */
    }
}

void vd_ring(const uint8_t *p, uint16_t n)
{
    if (n < 4) return;
    g_vd.cdj_free = rd16le(p); g_vd.cdj_fill = rd16le(p + 2);
    g_vd.cdj_read_seq = n >= 6 ? rd16le(p + 4) : (uint16_t)(g_vd.seq - g_vd.cdj_fill);
    g_vd.cdj_ring_seen = 1; g_vd.ring_ms = plat_ms(); g_vd.sent_since_ring = 0;
}

void vd_set_speed(double speed, uint8_t mt)
{
    if (speed == g_vd.speed && mt == g_vd.mt) return;
    uint8_t oldmt = g_vd.mt;
    g_vd.speed = speed; g_vd.mt = mt;
    if (!g_vd.streaming) return;
    if ((PF.on || PF.hold) && mt != oldmt) { pf_cut(); PF.cut = 0; }
    /* Solo pitch: i blocchi nuovi escono alla velocita' nuova, senza tagliare ne' ripartire. Il ritardo e' l'audio gia'
     * avanti nel CDJ: ~14 blocchi nella FIFO della patch + ~22 nella memoria del firmware (~0,5 s, misurato t47).
     * Tagliare la FIFO guadagnerebbe al massimo 0,19 s ma una ricerca nel FLAC costa 0,25-0,47 s: non conviene. */
    if (mt == oldmt) return;
    if (g_vd.cdj_ring_seen && g_vd.cdj_fill > KEEP_BLOCKS) {
        /* l'audio gia' nell'anello del CDJ e' alla velocita' vecchia: si tagliano i blocchi dopo i prossimi KEEP */
        uint16_t from = (uint16_t)(g_vd.cdj_read_seq + KEEP_BLOCKS);
        uint8_t q[2]; wr16le(q, from);
        link_send(T_TRIM, q, 2);
        double media = (double)g_vd.hist_media[from & 255]; uint32_t flba = g_vd.hist_lba[from & 255];
        g_vd.seq = from;
        g_vd.sent_since_ring = 0; g_vd.cdj_fill = KEEP_BLOCKS; g_vd.ring_ms = plat_ms();
        EN.want = en_seg(); restart_at(media); g_vd.next_lba = flba;
    } else { EN.want = en_seg(); restart_at(g_vd.media); }     /* master tempo: altra catena, si riparte qui */
}

void vd_resume(void)
{
    pf_cut(); PF.cut = 0;
    uint32_t next = g_vd.next_lba;                             /* i blocchi nuovi si attaccano all'ultimo mandato */
    EN.want = en_seg(); restart_at(g_vd.media); g_vd.next_lba = next;
}

static int can_send(void)
{
    if (!g_vd.streaming || !link_dma() || PF.hold) return 0;
    if (g_vd.test) {                                           /* prova: tempo reale, 75 blocchi al secondo, 0,3 s di anticipo */
        uint32_t due = (plat_ms() - test_t0) * 75 / 1000 + 24;
        return test_n < due;
    }
    if (!g_vd.cdj_ring_seen || (SG.lba && (uint16_t)(g_vd.seq - SG.seq) >= SG_ROOM)) return 0;   /* col CUE la FIFO risulta vuota: conta il posto nell'anello */
    uint32_t el = plat_ms() - g_vd.ring_ms;
    int32_t est = (int32_t)g_vd.cdj_fill + g_vd.sent_since_ring - (int32_t)(el * 75 / 1000);
    if (!g_vd.pre_go) PF.go = 0;
    return (PF.go || est < g_vd.target_fill) && g_vd.cdj_free > g_vd.sent_since_ring;   /* cue in lancio: anche nei 55 posti sopra la scorta */
}

static uint8_t zb[6 + 2352];
static int     zk;
uint8_t *vd_scratch(void) { return zb; }                       /* prova della linea dalla console: solo in modo CD, senza lettura */
/* comprime pay + 6 (588 campioni stereo) mentre esce il blocco prima; in VINYL intanto legge la jog. 0 = un salto del CDJ nel frattempo: blocco da buttare */
static int pack_block(void)
{
    uint32_t g = g_vd.gen; uint8_t on = PF.on;
    zk = g_vd_zok ? pcmz_encode((int16_t *)(pay + 6), zb + 6) : -1;   /* compresso: la linea a 1,84 Mbaud porta ~78 blocchi/s grezzi */
    if (app_vinyl(0)) { link_drain(); app_vinyl(1); }
    return g == g_vd.gen && on == PF.on && g_vd.streaming;
}
static void send_block(uint16_t seq, uint32_t lba)
{
    int16_t *pcm = (int16_t *)(pay + 6);
    wr16le(pay, seq); wr32le(pay + 2, lba);
    if (zk > 0) { memcpy(zb, pay, 6); g_vd.zbytes += (uint32_t)zk; g_vd.zblocks++; link_send(T_PCMZ, zb, (uint16_t)(6 + zk)); return; }
    uint8_t *b = (uint8_t *)pcm;                               /* l'anello del CDJ tiene i campioni a 16 bit big-endian */
    for (int i = 0; i < 2352; i += 2) { uint8_t t = b[i]; b[i] = b[i + 1]; b[i + 1] = t; }
    link_send(T_PCM, pay, sizeof pay);
}

/* blk e' della traccia dopo, a un'altra frequenza: 1 = tocca a lei, 0 = prima esce la coda di quella di prima, spinta da zeri. Azzerando subito il
 * DSP la coda si perdeva e la traccia nuova usciva in anticipo sul suo lba (1-3 blocchi): cue e ritorni non cadevano dove si era sentito */
static int rate_due(void)
{
    return blk.pos || (PF.on ? (PF.lba + PF.i) * 588.0 : g_vd.media) >= g_lib.tracks[blk.track].start * 588.0 - 0.5;
}
static int render(int16_t *pcm)
{
    return !(have_blk && blk.gen == g_vd.gen && blk.rate != dsp.rate && rate_due()) && dsp_render(&dsp, pcm, g_vd.speed);
}
__attribute__((weak)) void app_alive(void) { }
static void en_due(uint32_t lba)                               /* prima di ogni blocco del brano */
{
    uint8_t e = !g_vd.pre_on && (EN.blk & SB_EST), est = g_vd.est, num = g_vd.num;
    if (EN.flow == F_CUE) { EN.cue = 1; EN.lo = lba; lead_ms = plat_ms(); EN.n = 0; num = 1; }
    else if (EN.flow == F_BACK) { EN.cue = 0; EN.n = 0; num = EN.song; EN.lo = EN.slo; }
    else if (EN.flow == F_CUT) { if (g_vd.pre_on) return; EN.cue = 0; est = 0; num = 1; EN.lo = lba; }   /* prima della traccia c'e' silenzio: vale dal primo blocco vero */
    EN.flow = 0; if (!g_vd.pre_on) EN.seg = (uint8_t)(EN.blk >> SB_SEG);
    if (e) est = 1;
    if (e && !EN.cue) num = EN.n = 0;
    if (SG.next) EN.n = 0;
    else if (++EN.n > EST_OUT) { EN.n = 0; EN.cue = 0; if (!e) est = 0; }
    int ch = est != g_vd.est || (est && num != g_vd.num);
    g_vd.est = est; g_vd.num = num;
    if (ch) { app_alive(); app_alive(); }                      /* due copie: persa l'unica, il CDJ butterebbe i primi blocchi */
}
void vd_poll(void)
{
    static uint8_t nodata;
    link_idle_sample(nodata);
    if (PF.sv) vd_kept();
    if (SG.lba && !g_vd.streaming) SG.at = plat_ms();          /* fine del disco: il brano e' gia' tutto nel CDJ */
    sg_due();
    for (;;) {                                                 /* campioni dal core 1, finche' c'e' posto nel DSP (con un
                                                                * tetto di 8 blocchi da 256 per giro e ~21 giri/s, con la linea
                                                                * piena, entravano solo ~43000 frame/s: 73 blocchi/s < 75) */
        if (!have_blk) { if (mute || !spsc_pop(&g_srcq, &blk)) break; have_blk = 1; }
        if (SG.gen && blk.gen == SG.gen) break;                /* il seguito del cue e' gia' pronto: aspetta il suo momento */
        if (SG.res && blk.gen == SG.res) { g_vd.gen = SG.res; SG.res = 0; }   /* il brano, di seguito */
        if (blk.gen != g_vd.gen) { have_blk = 0; g_vd.drops++; continue; }
        EN.blk = blk.flags;
        if (blk.rate != dsp.rate) {
            if (!rate_due()) { if (dsp_space(&dsp) >= SRC_FRAMES) dsp_push(&dsp, 0, SRC_FRAMES); break; }
            dsp_reset(&dsp, blk.rate, g_vd.mt);
        }
        if (dsp_space(&dsp) < blk.n) break;
        dsp_push(&dsp, blk.pcm, blk.n); dsp_src = blk.pos + blk.n; dsp_trk = blk.track;
        have_blk = 0;
    }
    for (int k = 0; k < 4 && PF.on && link_dma() && !sg_due(); k++) {   /* settori preparati di un cue */
        int16_t *pcm = (int16_t *)(pay + 6);
        if (!render(pcm)) return;
        if (!pack_block()) return;
        send_block((uint16_t)(PF.i | PF.slot << 8), PF.lba | 0x80000000u);
        if (!PF.on) break;                                     /* 2.66t111: un salto del CDJ arrivato durante l'invio */
        int go = g_vd.pre_go == PF.lba && !PF.x;                        /* PLAY gia' premuto: bastano i primi 40, poi il CDJ chiede il seguito, non il brano */
        if (++PF.i < PF.n && !(go && PF.i == VD_PRE_OK)) continue;
        pf_save(); PF.on = 0;
        if (go && PF.i > PRE_BACK) {
            en_save(); ex = 1; restart_at((double)(PF.lba + PF.i - PRE_BACK) * 588.0); EN.flow = F_CUE; PF.hold = plat_ms() | 1;
        }
        else if (SG.lba) { g_vd.next_lba = PF.next; vd_cue(SG.lba); }   /* CUE tenuto: niente ritorno al brano per pochi blocchi */
        else if (PF.qlba && pf_start(PF.qslot, PF.qlba)) PF.qlba = 0;   /* un altro cue senza tornare al brano */
        else { EN.want = en_seg(); restart_at(PF.media); g_vd.next_lba = PF.next; }
    }
    if (PF.hold && (int32_t)(plat_ms() - PF.hold) > 700) { pf_cut(); PF.cut = EN.flow = 0; uint32_t nx = g_vd.next_lba; EN.want = EN.sseg; restart_at(g_vd.media); g_vd.next_lba = nx; }
    for (int k = 0; k < 4 && !PF.on && !sg_due() && can_send(); k++) {
        if (g_vd.media >= (double)g_lib.leadout * 588.0) { g_vd.streaming = 0; break; }
        int16_t *pcm = (int16_t *)(pay + 6);
        if (g_vd.pre_on && g_vd.next_lba >= g_vd.pre_end) g_vd.pre_on = 0;
        if (g_vd.pre_on) memset(pcm, 0, 2352);
        else if (!render(pcm)) { g_vd.underruns++; nodata = 1; break; }
        nodata = 0;
        if (!pack_block()) break;
        uint32_t lba = g_vd.next_lba++;
        g_vd.hist_media[g_vd.seq & 255] = (uint32_t)g_vd.media; g_vd.hist_lba[g_vd.seq & 255] = lba;
        g_vd.lb_tag[lba & 255] = lba; g_vd.lb_media[lba & 255] = (uint32_t)g_vd.media;
        PF.run = lba == PF.last + 1 ? PF.run + 1 : 1; PF.last = lba;
        en_due(lba);
        send_block(g_vd.seq, lba); sent_ms[lba & 31] = (uint16_t)plat_ms();
        g_vd.seq++; g_vd.sent_since_ring++; g_vd.blocks++; test_n++;
        g_vd.media += 588.0 * g_vd.speed;
    }
}
