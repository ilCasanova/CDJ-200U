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
static struct { uint8_t on, slot, i, n, cut, qslot, go, sv, svs; uint32_t lba, next, qlba, hold, run, last, svl, svt; double media; } PF;   /* go: cue letto come brano; hold: letto il seguito del cue lanciato; run: blocchi del brano mandati di seguito, fino a last; sv: il CDJ si tiene i primi di svl nel posto svs */
static void pf_cut(void)                                       /* i settori gia' mandati restano buoni: si riprende da li' */
{
    if (!PF.on && !PF.hold) return;
    if (PF.on) g_vd.pre_n[PF.slot] = PF.i;
    PF.on = 0; PF.hold = PF.qlba = 0; PF.cut = 1; g_vd.next_lba = PF.next; g_vd.media = PF.media;
}

#define PRE_BACK 9              /* il seguito di un cue viene chiesto 9 settori prima della fine di quelli pronti */
#define KEEP_BLOCKS 6           /* blocchi lasciati nell'anello del CDJ a un cambio di velocita' (80 ms) */

void vd_init(void)
{
    memset(&g_vd, 0, sizeof g_vd);
    g_vd.speed = 1.0; g_vd.target_fill = 200;   /* il CDJ conta anche ~14 settori dell anello: ~26 blocchi avanti nella FIFO da 64 della patch, ~38 restano come storia per i seek indietro del decoder */
    dsp_reset(&dsp, 44100, 0);
}

int vd_track_of(uint32_t lba)
{
    for (int t = 0; t < g_lib.ntracks; t++)
        if (lba >= g_lib.tracks[t].start && lba < g_lib.tracks[t].start + g_lib.tracks[t].sectors) return t;
    return -1;
}
uint32_t vd_media_lba(void) { return (uint32_t)(g_vd.media / 588.0); }

void vd_disc_loaded(void)
{
    uint8_t toc[5 + 3 * MAX_TRACKS];
    int n = g_lib.ntracks;
    toc[0] = (uint8_t)n; wr32le(toc + 1, g_lib.leadout);
    for (int t = 0; t < n; t++) wr24le(toc + 5 + 3 * t, g_lib.tracks[t].start);
    link_send(T_TOC, toc, (uint16_t)(5 + 3 * n));
    vd_pre_reset(); PF.cut = 0;
    g_vd.pre_on = 0; g_vd.pre_end = 0;
    g_vd.loaded = n > 0; g_vd.streaming = 0; g_vd.gen++; memset(g_vd.lb_tag, 0xFF, sizeof g_vd.lb_tag);
    /* 2.66t75: posizione all'inizio del disco, come il salto (DRV 3, 0) del caricamento: se quel messaggio manca, il
     * PLAY ripartiva dalla posizione del disco di prima e il CDJ scartava i blocchi finche' non risaltava (~12 s) */
    g_vd.media = n > 0 ? (double)g_lib.tracks[0].start * 588.0 : 0;
    c1_send(C1_STOP, 0, 0, 0, g_vd.gen);
}

static void restart_at(double media)
{
    g_vd.restarts++;
    uint32_t lba = (uint32_t)(media / 588.0);
    int t = vd_track_of(lba);
    g_vd.gen++; have_blk = 0; g_vd.pre_on = 0;
    if (t < 0) { g_vd.streaming = 0; c1_send(C1_STOP, 0, 0, 0, g_vd.gen); return; }
    track_t *tr = &g_lib.tracks[t];
    double rel = media - (double)tr->start * 588.0;            /* frame a 44,1 kHz dall'inizio della traccia */
    uint32_t src = (uint32_t)(rel * tr->rate / 44100.0);
    c1_send(C1_PLAY, g_vd.fast, (uint32_t)t, src, g_vd.gen);
    dsp_reset(&dsp, tr->rate, g_vd.mt);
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
    PF.on = 1; PF.slot = slot; PF.lba = lba; PF.i = g_vd.pre_n[slot]; PF.n = pf_len(lba, t);
    restart_at((double)(lba + PF.i) * 588.0);
    g_vd.next_lba = PF.next; g_vd.media = PF.media;
    return 1;
}
int vd_pre(uint8_t slot, uint32_t lba)
{
    if (!g_vd.pre_ok || !g_vd.streaming || g_vd.pre_on || g_vd.fast || PF.hold || slot >= VD_PRE_SLOTS) return 0;
    if (PF.on) g_vd.pre_n[PF.slot] = PF.i;                     /* un altro punto: la ripresa resta quella */
    else { PF.next = g_vd.next_lba; PF.media = g_vd.media; }
    PF.qlba = 0;
    return pf_start(slot, lba);
}
/* 2.66t117: PLAY su un cue non pronto (patch >= 231): si legge come brano, dal primo settore, dietro ai blocchi che il CDJ ha gia'. Il CDJ
 * passa appena ne ha 12 e trova il seguito nella sua FIFO: una ricerca sola, niente DRV_SEEK. */
int vd_sent(uint32_t lba)                                      /* cue tra gli ultimi blocchi mandati di seguito (o il prossimo): il CDJ passa su quelli */
{
    uint32_t nx = PF.on ? PF.next : g_vd.next_lba;
    return nx == PF.last + 1 && nx - lba <= PF.run && nx - lba <= 200;
}
int vd_go(uint8_t slot, uint32_t lba)
{
    if (!g_vd.streaming || g_vd.pre_on || g_vd.fast || vd_track_of(lba) < 0) return 0;
    int sent = vd_sent(lba);
    PF.sv = slot < VD_PRE_SLOTS && !(sent && PF.last - lba > 120);   /* il CDJ copia dalla FIFO al posto, un settore per giro del servo */
    if (PF.sv) {
        uint8_t q[7] = { 254, slot }; wr32le(q + 2, lba | 0x80000000u); link_send(T_PCMZ, q, sizeof q);
        PF.svs = slot; PF.svl = lba; PF.svt = 0;
        if (g_vd.pre_slot[slot] != lba) { g_vd.pre_slot[slot] = lba; g_vd.pre_n[slot] = 0; }
    }
    if (sent) { vd_pre_abort(); PF.go = 1; return 1; }  /* tornare indietro raddoppierebbe i blocchi: si continua il brano */
    pf_cut(); PF.cut = 0;
    restart_at((double)lba * 588.0); PF.go = 1;
    return 1;
}
static void vd_kept(void)                                      /* i settori del cue lanciato sono tutti nel suo posto */
{
    int t = vd_track_of(PF.svl); uint32_t d = PF.last + 1 - PF.svl;
    if (t < 0 || g_vd.pre_slot[PF.svs] != PF.svl) { PF.sv = 0; return; }
    if (!PF.svt) { if (d >= pf_len(PF.svl, t) && d <= PF.run) PF.svt = (plat_ms() + 500) | 1; }
    else if ((int32_t)(plat_ms() - PF.svt) >= 0) { g_vd.pre_n[PF.svs] = pf_len(PF.svl, t); PF.sv = 0; }
}
void vd_pre_next(uint8_t slot, uint32_t lba) { PF.qslot = slot; PF.qlba = PF.on ? lba : 0; }   /* da preparare subito dopo quello in corso, 0 = niente */
int vd_pre_left(void) { return PF.on ? PF.n - PF.i : 0; }
void vd_pre_abort(void)                                        /* la scorta del brano sta finendo: si torna li' */
{
    if (!PF.on) return;
    pf_cut(); PF.cut = 0;
    restart_at(g_vd.media); g_vd.next_lba = PF.next;
}
void vd_pre_reset(void)                                        /* posti vuoti, qui e nel CDJ */
{
    PF.sv = 0;
    if (!g_vd.pre_ok) return;
    uint8_t q[7] = { 255, 0, 0, 0, 0, 0x80, 0 };
    pf_cut();
    for (int i = 0; i < VD_PRE_SLOTS; i++) { g_vd.pre_slot[i] = 0xFFFFFFFFu; g_vd.pre_n[i] = 0; q[1] = (uint8_t)i; link_send(T_PCMZ, q, sizeof q); }
}
static int track_pre(uint32_t lba)
{
    for (int t = 1; t < g_lib.ntracks; t++) {
        uint32_t s = g_lib.tracks[t].start;
        if (lba < s && s - lba <= PRE_MAX) return (g_vd.pre_end == s || s - lba >= PRE_MIN) ? t : -1;   /* ritentativi del decoder */
    }
    return -1;
}
void vd_seek(uint32_t lba)
{
    if (!g_vd.loaded) return;
    PF.go = PF.sv = 0;
    if (PF.hold && lba == g_vd.next_lba) { PF.hold = 0; PF.cut = 0; return; }   /* il seguito del cue, gia' in lettura */
    pf_cut();
    int cut = PF.cut; PF.cut = 0;
    int p = g_vd.fast ? -1 : track_pre(lba);
    if (p > 0) {
        restart_at((double)g_lib.tracks[p].start * 588.0);
        g_vd.pre_end = g_lib.tracks[p].start; g_vd.pre_on = 1;
        g_vd.next_lba = lba; g_vd.media = (double)lba * 588.0;
        return;
    }
    if (lba < g_vd.pre_end || lba > g_vd.pre_end + 300) g_vd.pre_end = 0;
    if (g_vd.streaming && lba == g_vd.next_lba && !cut) return;   /* e' gia' il prossimo blocco */
    if (g_vd.streaming && g_vd.lb_tag[lba & 255] == lba && (uint32_t)(g_vd.next_lba - lba) <= 200) {
        restart_at((double)g_vd.lb_media[lba & 255]);       /* blocco gia' mandato: stessa posizione nel file (conta col pitch) */
        g_vd.next_lba = lba;
        return;
    }
    restart_at((double)lba * 588.0);
}

void vd_drv(uint8_t op, uint32_t arg)
{
    switch (op) {
    case DRV_PLAY: if (arg != 0xFFFFFFFFu) vd_seek(arg); else if (!g_vd.streaming) vd_seek(vd_media_lba()); break;
    case DRV_SEEK: vd_seek(arg); break;
    case DRV_PAUSE: break;                                     /* l'anello del CDJ resta pieno: niente da fare */
    case DRV_STOP: case DRV_FLUSH:
        pf_cut(); PF.cut = 0;
        g_vd.streaming = 0; g_vd.gen++; c1_send(C1_STOP, 0, 0, 0, g_vd.gen); break;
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
        restart_at(media); g_vd.next_lba = flba;
    } else restart_at(g_vd.media);                             /* master tempo: altra catena, si riparte qui */
}

void vd_resume(void)
{
    pf_cut(); PF.cut = 0;
    uint32_t next = g_vd.next_lba;                             /* i blocchi nuovi si attaccano all'ultimo mandato */
    restart_at(g_vd.media); g_vd.next_lba = next;
}

static int can_send(void)
{
    if (!g_vd.streaming || !link_dma() || PF.hold) return 0;
    if (g_vd.test) {                                           /* prova: tempo reale, 75 blocchi al secondo, 0,3 s di anticipo */
        uint32_t due = (plat_ms() - test_t0) * 75 / 1000 + 24;
        return test_n < due;
    }
    if (!g_vd.cdj_ring_seen) return 0;
    uint32_t el = plat_ms() - g_vd.ring_ms;
    int32_t est = (int32_t)g_vd.cdj_fill + g_vd.sent_since_ring - (int32_t)(el * 75 / 1000);
    if (!g_vd.pre_go) PF.go = 0;
    return (PF.go || est < g_vd.target_fill) && g_vd.cdj_free > g_vd.sent_since_ring;   /* cue in lancio: anche nei 55 posti sopra la scorta */
}

static uint8_t zb[6 + 2352];
static int     zk;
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

void vd_poll(void)
{
    static uint8_t nodata;
    link_idle_sample(nodata);
    if (PF.sv) vd_kept();
    for (;;) {                                                 /* campioni dal core 1, finche' c'e' posto nel DSP (con un
                                                                * tetto di 8 blocchi da 256 per giro e ~21 giri/s, con la linea
                                                                * piena, entravano solo ~43000 frame/s: 73 blocchi/s < 75) */
        if (!have_blk) { if (!spsc_pop(&g_srcq, &blk)) break; have_blk = 1; }
        if (blk.gen != g_vd.gen) { have_blk = 0; g_vd.drops++; continue; }
        if (blk.rate != dsp.rate) dsp_reset(&dsp, blk.rate, g_vd.mt);   /* traccia a un'altra frequenza */
        if (dsp_space(&dsp) < blk.n) break;
        dsp_push(&dsp, blk.pcm, blk.n);
        have_blk = 0;
    }
    for (int k = 0; k < 4 && PF.on && link_dma(); k++) {       /* settori preparati di un cue */
        int16_t *pcm = (int16_t *)(pay + 6);
        if (!dsp_render(&dsp, pcm, g_vd.speed)) return;
        if (!pack_block()) return;
        send_block((uint16_t)(PF.i | PF.slot << 8), PF.lba | 0x80000000u);
        if (!PF.on) break;                                     /* 2.66t111: un salto del CDJ arrivato durante l'invio */
        int go = g_vd.pre_go == PF.lba;                        /* PLAY gia' premuto: bastano i primi 40, poi il CDJ chiede il seguito, non il brano */
        if (++PF.i < PF.n && !(go && PF.i == VD_PRE_OK)) continue;
        g_vd.pre_n[PF.slot] = PF.i; PF.on = 0;
        if (go && PF.i > PRE_BACK) {
            restart_at((double)(PF.lba + PF.i - PRE_BACK) * 588.0); PF.hold = plat_ms() | 1;
        }
        else if (PF.qlba && pf_start(PF.qslot, PF.qlba)) PF.qlba = 0;   /* un altro cue senza tornare al brano */
        else { restart_at(PF.media); g_vd.next_lba = PF.next; }
    }
    if (PF.hold && (int32_t)(plat_ms() - PF.hold) > 700) { pf_cut(); PF.cut = 0; uint32_t nx = g_vd.next_lba; restart_at(g_vd.media); g_vd.next_lba = nx; }
    for (int k = 0; k < 4 && !PF.on && can_send(); k++) {
        if (g_vd.media >= (double)g_lib.leadout * 588.0) { g_vd.streaming = 0; break; }
        int16_t *pcm = (int16_t *)(pay + 6);
        if (g_vd.pre_on && g_vd.next_lba >= g_vd.pre_end) g_vd.pre_on = 0;
        if (g_vd.pre_on) memset(pcm, 0, 2352);
        else if (!dsp_render(&dsp, pcm, g_vd.speed)) { g_vd.underruns++; nodata = 1; break; }
        nodata = 0;
        if (!pack_block()) break;
        uint32_t lba = g_vd.next_lba++;
        g_vd.hist_media[g_vd.seq & 255] = (uint32_t)g_vd.media; g_vd.hist_lba[g_vd.seq & 255] = lba;
        g_vd.lb_tag[lba & 255] = lba; g_vd.lb_media[lba & 255] = (uint32_t)g_vd.media;
        PF.run = lba == PF.last + 1 ? PF.run + 1 : 1; PF.last = lba;
        send_block(g_vd.seq, lba);
        g_vd.seq++; g_vd.sent_since_ring++; g_vd.blocks++; test_n++;
        g_vd.media += 588.0 * g_vd.speed;
    }
}
