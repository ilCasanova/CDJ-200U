/* app.c - core 0: il lettore USB visto dal CDJ. Riceve HELLO, PANEL, STATE, DRV, RING, RESUME, UPD_STAT;
 * manda HELLO_ACK, MODE, MASK, TEXT, INJECT_KEY, TOC, PCM, ALIVE, BPM_SET, GRID, CUE_LIST, PITCH_SHOW.
 * Comportamento: protocollo §7, §22, §24-§28. */
#include "app.h"
#include "engine.h"
#include "link.h"
#include "proto.h"
#include "vdisc.h"
#include "cdj_update.h"
#include "midi.h"
#include "wave.h"
#include "beatgrid.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

app_t g_app;
#define SCR_VER 231                                     /* patch con l'audio all'indietro (VSPEED bit 14): scratch nei due versi, anche da fermo */
#define RS_VER 233                                      /* patch col ricampionatore (T_SCRATCH): scratch, frenata e partenza a DSP fisso, fino a 4x */
#define LOOP_VER 236                                    /* patch col ricampionatore anche nei loop fino a 15 s (stato, cuest bit 5) */
#define CYR_VER 241                                     /* patch con le lettere cirilliche nel font (codici 0x80-0x94) */
#define VINYL_VER 218                                   /* patch con VSPEED assoluto e DSP fino a ~0 (VINYL come l 800MK2) */

/* ---------------- invio ---------------- */
static uint8_t cur_mask = 0xFF;
static uint8_t credit_on;                            /* 2.66t91: credit (JET/ZIP/WAH tenuti 2 s) in corso: gli altri testi aspettano */
static uint8_t bg_on;                                /* pagina beat grid: 0 no, 1 aperta, 2 disegno acceso, 3 attesa del CUE; ogni altro testo la toglie */
static void bg_off(void) { if (bg_on == 2) { uint8_t z = 0; link_send(T_DISPRAW, &z, 1); } bg_on = 0; }
/* 2.66t117: al caricamento il firmware mostra 00 e 01 per ~2 s, finche' il DSP non suona la traccia scelta: sopra si disegna subito
 * il suo numero. Solo disegno: 0x3005DA38 non si scrive (il firmware la usa per la logica delle tracce). */
#define TK_ADDR 0x3005DA38u
static struct { uint8_t n, wait, ok; uint32_t t0, sent; } TK;
static void trk_off(void) { if (TK.n) { uint8_t z = 0; TK.n = 0; link_send(T_DISPRAW, &z, 1); } }
static uint8_t ver_on;                               /* schermata versioni del CDJ aperta: gli altri testi aspettano */
static uint8_t midi_tx;                              /* sul display c'e' "MIDI MODE"; ogni altro testo la toglie */
static void text_raw(const char *s)
{
    trk_off(); bg_off(); midi_tx = 0;
    uint8_t p[2 + 48]; int n = (int)strlen(s); if (n > 48) n = 48;
    p[0] = 0; p[1] = (uint8_t)n; memcpy(p + 2, s, (size_t)n);
    if (g_app.cdj_ver < CYR_VER) for (int i = 2; i < 2 + n; i++) if (p[i] >= 0x80 && p[i] < 0xA0) p[i] = '?';   /* li' sarebbero spazi */
    link_send(T_TEXT, p, (uint16_t)(2 + n));
}
static void send_text(const char *s) { if (!credit_on && !ver_on) text_raw(s); }
static void text_release(void) { uint8_t p[2] = { 0, 0 }; if (!credit_on && !ver_on) { bg_off(); midi_tx = 0; link_send(T_TEXT, p, 2); } }
static void send_mask(uint8_t m) { cur_mask = m; link_send(T_MASK, &m, 1); }
static void send_ack(void) { uint8_t a[3] = { 1, g_app.usb_state, g_app.usb_err }; link_send(T_HELLO_ACK, a, 3); }
static int disc_req = -1;                                     /* ultimo disco chiesto al core 1 (-1 nessuno dal montaggio) */
static void ask_disc(int d) { disc_req = d; c1_send(C1_DISC, 0, (uint32_t)d, 0, 0); }
/* 2.66t84: in modo CD nessun tasto nascosto (prima restava la maschera dell'USB: EJECT, FOLDER, MT, HOLD non andavano) */
static void send_mode(uint8_t m) { link_send(T_MODE, &m, 1); g_app.cdj_mode = m; if (!m) send_mask(0); }
static void flash(uint8_t n, uint16_t ms) { uint8_t p[3] = { n, (uint8_t)ms, (uint8_t)(ms >> 8) }; link_send(T_FLASH, p, 3); }

/* iniezione di tasti in coda (uno ogni 200 ms) */
typedef struct { uint8_t k[3]; } inj_t;
static inj_t    injq[64]; static uint8_t inj_h, inj_t_; static uint32_t inj_next;
static void inject(uint8_t b1, uint8_t b2, uint8_t b3)
{
    if ((uint8_t)(inj_h - inj_t_) >= 64) return;
    injq[inj_h & 63].k[0] = b1; injq[inj_h & 63].k[1] = b2; injq[inj_h & 63].k[2] = b3; inj_h++;
}
static void inject_poll(uint32_t now)
{
    if (inj_h == inj_t_ || (int32_t)(now - inj_next) < 0) return;
    const uint8_t *k = injq[inj_t_++ & 63].k;
    link_send(T_INJECT, k, 3); inj_next = now + (k[0] | k[1] | k[2] ? 200 : 40);   /* tre zeri = rilascio (VINYL) */
}

/* ---------------- tasti ---------------- */
enum { B1_EJECT = 0x80, B1_RANGE = 0x40, B1_MT = 0x20, B1_AUTOCUE = 0x10, B1_TIME = 0x08, B1_TEXT = 0x04 };
enum { B2_BEATLOOP = 0x01, B2_RELOOP = 0x02, B2_OUT = 0x04, B2_IN = 0x08, B2_JET = 0x10, B2_ZIP = 0x20, B2_WAH = 0x40, B2_HOLD = 0x80 };
enum { B3_CUE = 0x01, B3_PLAY = 0x02, B3_SREV = 0x04, B3_SFWD = 0x08, B3_TRM = 0x10, B3_TRP = 0x20, B3_FOM = 0x40, B3_FOP = 0x80 };
static uint8_t keys[3];
static uint32_t down_ms[24];        /* istante di pressione per bit (B1 0..7, B2 8..15, B3 16..23) */

static int usb_mode(void) { return g_app.cdj_mode & 1; }
static int playing(void) { return g_app.st.pstate == 3 || g_app.st.pstate == 4; }
static void cdr(const char *c)   /* 2.66t73: comando 0x9F al CDJ (CD <-> USB), nel log con i dettagli */
{
    link_send(T_CDRESET, (const uint8_t *)c, 4);
    if (g_app.verbose) plog("-> %.4s (stato %u, lba %lu)\n", c, g_app.st.pstate, (unsigned long)g_app.st.lba);
}
/* modo del display del CDJ seguito dai tasti, come il firmware (nessuna lettura: il collegamento non ha margine,
   letture periodiche = glitch, 2.66t28-t30). TEXT MODE (0x30016AE4): fuori dal testo entra (0x3005D858 = 1), dentro
   fa girare la pagina 0x3005D978 0-2. TIME MODE (0x3001603C): dal testo torna al tempo. */
static struct { uint8_t on, page; } CT;
/* pagine dei cue in TIME MODE (cp_*): pagina aperta, vista dalla patch, punti, scelto, ultimo scelto dalla patch, positivo/negativo */
enum { CP_OFF, CP_HOT, CP_MEM, CP_PAGES };
#define CUE_BACK 100                                           /* cuesel: punto lasciato alla pressione di CUE (patch >= 233) */
static struct { uint8_t on, seen, n, sel, st_sel, inv, went; char lab[MAX_CUES]; uint32_t f[MAX_CUES], sel_ms; uint32_t sent, jog_ms, tmode, lost, again; float acc; int dir; uint32_t gof, sk_ms, here, ret; uint8_t run, nogo, back, load; uint32_t ld_ms; } CP;   /* here/ret: dov'era il brano prima del lancio */
static uint32_t rx_ms, rx_gap;                   /* ultimo pacchetto del CDJ e pausa piu' lunga (spegnimento) */
static uint32_t cd_pend;                         /* TEXT MODE lungo in play: modo CD dopo la pausa */
static int fx_on(void) { return g_app.st.fx[0] || g_app.st.fx[1] || g_app.st.fx[2]; }

/* ---------------- ricerca (track/folder search, §7 e §24) ---------------- */
static struct {
    uint8_t  on;
    int      disc, track;
    uint32_t last_ms, folder_show_until, browse_seq;
    /* jog */
    float    acc; int dir, speed; uint32_t last_pkt, last_move;
    int8_t   queue[64]; uint8_t qh, qt; uint32_t next_out;
    int      scroll; uint32_t scroll_next;
    uint8_t  cue_down; uint32_t cue_ms; uint8_t forced;
} S;
static int entries(void) { return g_lib.ndiscs + (g_lib.source == 0 && g_lib.has_rb ? 1 : 0); }
static const char *entry_name(int i)
{
    if (i >= g_lib.ndiscs) return "REKORDBOX";
    return disc_name(i);
}
static int s_ntracks(void)
{
    if (S.disc == g_lib.disc) return g_lib.ntracks;
    if (S.disc == g_lib.browse_disc) return g_lib.browse_n;
    return 0;
}
static const char *s_title(int t)
{
    if (S.disc == g_lib.disc && t < g_lib.ntracks) return g_lib.tracks[t].title;
    if (S.disc == g_lib.browse_disc && t < g_lib.browse_n) return g_lib.browse[t];
    return S.disc >= g_lib.ndiscs ? "PLAYLISTS" : "...";
}
static void s_show(int scroll)
{
    char buf[11]; const char *t = s_title(S.track);
    int len = (int)strlen(t);
    if (scroll > len - 10) scroll = len > 10 ? len - 10 : 0;
    snprintf(buf, sizeof buf, "%s", t + scroll);
    send_text(buf);
}
static void s_show_folder(void) { char b[11]; snprintf(b, sizeof b, "%s", entry_name(S.disc)); send_text(b); S.folder_show_until = plat_ms() + 800; }
static uint8_t v_still;                           /* 2.66t95: VINYL, disco fermo: pausa vera, la jog va al firmware (ricerca; non con SCR_VER) */
static uint8_t v_rest, v_cue;                    /* 2.66t122: scratch da fermo in corso (firmware in play); CUE premuto li': 1 = aspetta la pausa, 2 = dato, fino al rilascio */
static void s_mask(void)
{
    uint8_t m = MASK_FOLDER | MASK_EJECT | MASK_MT | MASK_HOLD;   /* HOLD: la patch lo nasconde solo con JET/ZIP/WAH spenti */
    if (S.on) m |= MASK_TRACK | MASK_JOG | MASK_CUE;
    if (CP.on) m |= MASK_JOG;
    else if (g_app.vinyl && (v_rest || v_cue)) m |= MASK_CUE;                   /* per il firmware sarebbe un CUE dal play: tornerebbe al cue */
    if (g_app.vinyl) m |= MASK_PLAY;
    if (g_app.vinyl && g_app.cdj_ver >= VINYL_VER && (!v_still || g_app.cdj_ver >= SCR_VER)) m |= MASK_JOG;   /* VINYL: col motore acceso la jog e' il piatto, niente pitch bend */
    if (ver_on) m &= (uint8_t)~MASK_HOLD;                      /* HOLD/RESET cambia la voce */
    if (m != cur_mask) send_mask(m);
}
static void s_browse(void)
{
    if (S.disc < g_lib.ndiscs && S.disc != g_lib.disc && S.disc != g_lib.browse_disc) c1_send(C1_BROWSE, 0, (uint32_t)S.disc, 0, 0);
}
static void s_enter(int disc_delta)
{
    if (g_lib.mount != MNT_READY || !g_lib.ndiscs) { send_text("NO USB"); return; }
    S.on = 1; S.last_ms = plat_ms(); S.qh = S.qt = 0; S.acc = 0; S.speed = 0; S.dir = 0; S.scroll = -1; S.last_move = plat_ms();
    S.disc = g_lib.disc >= 0 ? g_lib.disc : 0;
    int cur = vd_track_of(g_app.st.lba);
    S.track = (S.disc == g_lib.disc && cur >= 0) ? cur : 0;
    if (disc_delta) {
        S.disc += disc_delta;
        if (S.disc < 0) S.disc = 0;
        if (S.disc >= entries()) S.disc = entries() - 1;
        S.track = 0; s_browse(); s_show_folder();
    } else s_show(0);
    s_mask();
}
static void s_exit(void) { S.on = 0; text_release(); s_mask(); }
static void cds_reset(void);
static uint8_t frgt_rel;                           /* 2.66t71: PLAY al rilascio di TEXT MODE, poi FRGT (frgt_ms) */
static uint32_t frgt_ms;
static uint32_t cdpre_ms, cdout_ms, cdx_ms;        /* uscita dall'USB: pausa data (CDOUT tra poco), CDOUT mandato (modo CD tra
                                                    * poco), CDOUT per il ritardo del riavvio (2.66t64-t68) */
static void text_long(uint32_t now)              /* TEXT MODE tenuto: cambio modo */
{
    if (!usb_mode()) {
        /* 2.66t70: cambio alla pressione. 2.66t71 (patch >= 204): il CD si toglie con FRGT; se suonava, prima PLAY (pausa
         * vera, silenziosa) al rilascio di TEXT MODE (col tasto tenuto il firmware ignora PLAY) */
        if (g_app.cdj_ver >= 197) cdr("SNAP");   /* 2.66t64: stato del lettore vero */
        if (g_app.cdj_ver >= 205) cdr("MUTE");   /* 2.66t72: CD muto subito */
        send_mode(1); cds_reset();
        if (g_app.cdj_ver >= 204) {
            if (playing()) frgt_rel = 1;
            else cdr("FRGT");
        }
    }
    else if (g_app.cdj_ver >= 196) {                 /* 2.66t63: senza riavvio. Il drive virtuale si spegne e il CDJ
                                                      * rilegge il lettore vero (CD: cue; vuoto: NO DISC), poi modo CD */
        g_vd.streaming = 0; S.on = 0; cd_pend = 0;
        if (playing()) { inj_t_ = inj_h; inj_next = 0; inject(0, 0, B3_PLAY); inject_poll(now); }   /* 2.66t64: audio fermo subito */
        send_text("CD MODE"); cdpre_ms = now ? now : 1;   /* "CD MODE" nel passaggio (come "USB MODE"), poi lo stato del CDJ */
    }
    else if (playing()) { inject(0, 0, B3_PLAY); cd_pend = now ? now : 1; }
    else { send_mode(0); S.on = 0; }
}

/* caricamento confermato: disco (se diverso) poi traccia con TRACK iniettati */
/* 2.66t95: chiavetta tolta col brano in play (modo sicuro, BUFFER nn). Se torna finche' la memoria del CDJ suona ancora, lo
 * stesso disco si ricarica senza mandare la TOC e senza aprire la ricerca, e i blocchi ripartono dal punto esatto.
 * 2.66t102: anche a memoria finita (NO USB) si aspetta la stessa chiavetta: il brano riparte da li' da solo (end = 2).
 * In pausa quando si toglie la chiavetta, o messo in pausa durante BUFFER (end = 1): la memoria resta (patch >= 221), ricaricato
 * e pronto resta in pausa; se riparte dalla memoria torna a end = 0. */
static struct { uint8_t st, end; int disc, ntracks; uint32_t leadout, blocks, sk, t0; char name[64]; } RS;
                                                               /* st: 0 no, 1 tolta, 2 disco chiesto, 3 blocchi, 4 altra chiavetta, 5 PLAY;
                                                                * sk: salto chiesto senza chiavetta + 1 */
#define LBA_CDJ 150                                            /* STATE.lba e' assoluto (MSF): 150 piu' della numerazione dei blocchi */
#define RS_END 45                                              /* fermo a meno di 45 settori dall'ultimo blocco mandato = memoria finita (la patch si
                                                                * ferma a 30) */
#define RS_PLAY_BLK 40                                         /* blocchi mandati prima del PLAY (in pausa vanno subito nell'anello: la FIFO resta vuota) */
static struct { int8_t active; int disc, track; uint32_t seq0, t0, t1, sk; uint8_t phase, tries, newdisc; } L;   /* sk: ultimo DRV_SEEK + 1 */
static uint8_t peek_buf[64]; static volatile uint32_t peek_seq, peek_at;   /* peek_at: indirizzo dell'ultima risposta */
static int peek_wait(uint32_t a, uint8_t n);
static void s_confirm(void)
{
    if (S.disc >= g_lib.ndiscs) {                              /* REKORDBOX / USB FOLDERS: cambio sorgente */
        disc_req = -1; c1_send(C1_SOURCE, 1, 0, 0, 0); s_exit(); return;
    }
    if (g_lib.source == 1 && S.disc == g_lib.ndiscs - 1) { disc_req = -1; c1_send(C1_SOURCE, 0, 0, 0, 0); s_exit(); return; }
    if (playing() && !S.forced) { flash(3, 100); return; }
    L.active = 1; L.disc = S.disc; L.track = S.track; L.t0 = plat_ms();
    L.newdisc = S.disc != g_lib.disc || !g_vd.loaded;          /* 2.66t64: tornati in USB lo stesso disco va ricaricato (TOC al CDJ) */
    if (L.newdisc) { L.phase = 0; L.seq0 = g_lib.disc_seq; ask_disc(S.disc); send_text("LOADING"); }
    else L.phase = 2;
    S.on = 0; s_mask();
}
/* 2.66t109: prima della prima TOC dopo l'ingresso in USB il CD nel lettore dev'essere fermo: col disco virtuale caricato il servo del
 * firmware non gira e nessuno controlla piu' il motore. FRGT lo ferma gia' all'ingresso (patch >= 223); qui si controlla
 * (0x305C8EC6 = 0, 0x305C8EC7 = 0xFF) e, se un CD e' stato messo dopo, si chiede di nuovo. Al massimo 6 s. */
#define CDS_ADDR 0x305C8EC6u
static struct { uint8_t ok, asked; uint32_t t0, ask; } CDS;
static void cds_reset(void) { memset(&CDS, 0, sizeof CDS); }
static int cd_stopped(uint32_t now)
{
    if (CDS.ok || g_app.cdj_ver < 223 || g_vd.loaded) return 1;
    if (!CDS.t0) { CDS.t0 = now ? now : 1; CDS.ask = now - 100; }
    if (now - CDS.t0 > 6000) { CDS.ok = 1; plog("CD nel lettore: arresto non confermato\n"); return 1; }
    if (now - CDS.t0 > 1500 && !CDS.asked) { CDS.asked = 1; link_send(T_CDSTOP, 0, 0); }
    if (now - CDS.ask >= 100) { CDS.ask = now; link_peek(CDS_ADDR, 2); }
    return 0;
}
/* Dopo un caricamento il firmware e' in play ma la posizione resta ferma: PLAY due volte (pausa e play), una volta sola. Non con VINYL:
 * li' la posizione puo' stare ferma perche' la tiene la mano. */
static struct { uint8_t on; uint32_t t0, lba, ms; } PW;
static uint8_t usbx_st;
static void play_watch(uint32_t now)
{
    uint8_t st = g_app.st.pstate;
    if (!PW.on) return;
    if (!usb_mode() || g_app.vinyl || g_app.safe || S.on || usbx_st || now - PW.t0 > 15000) { PW.on = 0; return; }
    if (PW.on == 2) {                                          /* pausa mandata: play appena il firmware e' fermo */
        if (st == 5 && now - PW.ms >= 200) { inject(0, 0, B3_PLAY); PW.on = 0; }
        else if (now - PW.ms > 1500) PW.on = 0;
        return;
    }
    if (st != 3 || L.active || g_app.st.lba != PW.lba || g_vd.cdj_fill < 10) { PW.lba = g_app.st.lba; PW.ms = now; return; }
    if (now - PW.ms < 1200) return;
    plog("caricamento: play fermo a lba %lu, PLAY due volte\n", (unsigned long)PW.lba);
    inject(0, 0, B3_PLAY); PW.on = 2; PW.ms = now;
}
static void load_poll(uint32_t now)
{
    if (!L.active) return;
    if (L.phase == 0) {                                        /* attesa del disco dal core 1 */
        if (g_lib.disc_seq != L.seq0 && !g_lib.scanning) {
            if (g_lib.disc != L.disc) { L.active = 0; send_text("READ ERROR"); return; }
            if (!cd_stopped(now)) return;
            vd_disc_loaded(); text_release(); L.phase = 1; L.t0 = now; L.sk = L.t1 = 0; PW.on = 1; PW.t0 = now;
            memset(&TK, 0, sizeof TK); TK.n = (uint8_t)(L.track + 1); TK.t0 = now;
            if (g_app.cdj_ver >= 179) { link_send(T_TMODE, 0, 0); CT.on = 0; }   /* 2.66t55: subito il tempo (prima "NO TEXT"
                                                                                * per tutto il caricamento) */
        } else if (now - L.t0 > 15000) { L.active = 0; send_text("READ ERROR"); }
        return;
    }
    if (L.phase == 1) {                                        /* il firmware legge il TOC */
        /* 2.66t120: il firmware ha letto il TOC quando chiede la traccia 1 (DRV_SEEK): GOTRK parte li', prima che vada in play (~200 ms).
         * A 300 ms fissi a volte arrivava a play appena partito e il DSP restava fermo (stato 3, tempo fermo a inizio traccia). */
        if (L.sk && !L.t1) L.t1 = now | 1;
        if (now - L.t0 < (g_app.cdj_ver >= 190 ? 300u : 800u) && !(g_app.cdj_ver >= 190 && L.sk && (int32_t)(now - L.t1) >= 60)) return;   /* con segno: t1 = now | 1 puo' essere 1 ms avanti */
        L.phase = 2;
    }
    /* 2.66t55: TRACK dalla traccia del firmware (0x3005DA38, 1..n: col disco nuovo resta quella di prima), poi si rilegge
     * ogni 0,3 s fino alla traccia scelta; dopo 1,5 s senza arrivarci si ripreme (al massimo 3 volte). Stesso disco a brano
     * avviato (oltre 2 s): il primo TRACK- torna all'inizio della traccia, come col CD, e se ne preme subito uno in piu'.
     * Con la patch >= 190 si manda prima GOTRK e i tasti restano solo come correzione. */
    if (L.phase == 2 && g_app.cdj_ver >= 190) {         /* 2.66t57: traccia scelta chiesta direttamente al firmware */
        uint8_t n = (uint8_t)(L.track + 1);
        link_send(T_GOTRK, &n, 1);
        L.phase = 3; L.tries = 1; L.t0 = now; L.t1 = now; L.sk = 0;
        return;
    }
    /* 2.66t95: il salto e' riuscito appena il firmware chiede i dati di quella traccia (DRV_SEEK poco prima dell'inizio).
     * 0x3005DA38 cambia solo quando il DSP la suona (> 1,5 s): il TRACK di correzione partiva a salto riuscito e portava
     * alla traccia dopo. */
    if (L.phase == 3 && L.sk) {
        uint32_t s0 = g_lib.tracks[L.track].start;
        if (L.sk - 1 < s0 + 75 && L.sk - 1 + 150 >= s0) {
            plog("caricamento: traccia %d agganciata in %lu ms (lba %lu)\n", L.track + 1, (unsigned long)(now - L.t0), (unsigned long)(L.sk - 1));
            L.active = 0; text_release();
            if (g_app.cdj_ver >= 179) { link_send(T_TMODE, 0, 0); CT.on = 0; }
            if (!TK.n) { memset(&TK, 0, sizeof TK); TK.n = (uint8_t)(L.track + 1); TK.t0 = now; }   /* stesso disco */
            return;
        }
    }
    if (L.phase == 2 || L.phase == 3) {
        if (L.phase == 3 && now - L.t1 < 300) return;
        L.t1 = now;
        int ft = -1, cur = vd_track_of(g_app.st.lba); if (cur < 0) cur = 0;
        if (peek_wait(0x3005DA38u, 2)) { ft = (peek_buf[0] << 8 | peek_buf[1]) - 1; if (ft >= 0 && ft < g_lib.ntracks) cur = ft; }
        int d = L.track - cur;
        if (L.phase == 3 && d && (int32_t)(now - L.t0) < 1500) return;   /* il numero cambia quando il firmware legge la traccia nuova */
        plog("caricamento: scelta %d, traccia del firmware %d, dalla posizione %d (lba %lu), TRACK %+d\n", L.track + 1,
             ft + 1, vd_track_of(g_app.st.lba) + 1, (unsigned long)g_app.st.lba, d);
        if (d && (L.phase == 2 || L.tries < 3)) {
            if (L.phase == 2) L.tries = 0;
            L.tries++;
            if (d < 0 && !L.newdisc && L.phase == 2 && g_app.st.lba >= g_lib.tracks[cur].start + 150) d--;   /* stesso disco, brano
                                                               * avviato. Col disco nuovo il firmware e' all'inizio della traccia
                                                               * (t55: il TRACK- in piu' faceva il giro fino all'ultima) */
            L.t0 = now + 200u * (uint32_t)(d < 0 ? -d : d);   /* i tasti iniettati partono ogni 200 ms */
            for (; d > 0; d--) inject(0, 0, B3_TRP);
            for (; d < 0; d++) inject(0, 0, B3_TRM);
            L.phase = 3;
            return;
        }
        L.active = 0; text_release();
        if (g_app.cdj_ver >= 179) { link_send(T_TMODE, 0, 0); CT.on = 0; }   /* traccia caricata: TIME, tempo trascorso */
    }
}

/* Jog sul lettore vero (prova del 15/12/2026): pacchetto 0x16 = campione nuovo dell'encoder (circa ogni 25 ms),
 * 0x1E = ripetizioni. B1 bit 7 = in movimento, bit 6 = orario; B2 = scatti dell'encoder dall'ultimo campione;
 * B3 = periodo tra due scatti (circa 0,2 ms per unita', 0xFF = lento). Una voce ogni JOG_DIV scatti:
 * 10 piano, 6 veloce (periodo < 0x50); il primo scatto dopo una pausa sposta subito di una voce. */
#define JOG_DIV_SLOW 10
#define JOG_DIV_FAST 6
static void s_jog(int dir, int ticks, int period)
{
    uint32_t now = plat_ms();
    S.last_ms = now;
    int div = period < 0x50 ? JOG_DIV_FAST : JOG_DIV_SLOW;
    if (dir != S.dir || now - S.last_move > 300) S.acc = (float)(div - 1);   /* ripartenza o cambio verso: risposta immediata */
    S.dir = dir; S.last_move = now; S.scroll = -1;
    S.acc += (float)ticks;
    while (S.acc >= (float)div) { S.acc -= (float)div; if ((uint8_t)(S.qh - S.qt) < 64) S.queue[S.qh++ & 63] = (int8_t)dir; }
}
static void s_tick(uint32_t now)
{
    static uint32_t t_prev; uint32_t dt = now - t_prev; t_prev = now;
    if (!S.on) return;
    if (g_vd.loaded && now - S.last_ms > 10000) { s_exit(); return; }   /* 10 s senza nulla (senza traccia resta aperta) */
    if (S.folder_show_until && (int32_t)(now - S.folder_show_until) >= 0) { S.folder_show_until = 0; s_show(0); }
    (void)dt;
    if (S.qh != S.qt && (int32_t)(now - S.next_out) >= 0) {
        int d = S.queue[S.qt++ & 63], n = s_ntracks();
        int nt = S.track + d; if (nt < 0) nt = 0; if (n && nt > n - 1) nt = n - 1;
        if (nt != S.track) { S.track = nt; s_show(0); S.next_out = now + 25; } else S.qt = S.qh;
    }
    if (S.qh == S.qt && now - S.last_move >= 500 && !S.folder_show_until) {   /* scorrimento del titolo */
        int len = (int)strlen(s_title(S.track));
        if (len > 10) {
            if (S.scroll < 0) { S.scroll = 0; S.scroll_next = now + 700; }
            else if ((int32_t)(now - S.scroll_next) >= 0) {
                if (S.scroll < len - 10) { S.scroll++; s_show(S.scroll); S.scroll_next = now + (S.scroll == len - 10 ? 700 : 250); }
                else { S.scroll = 0; s_show(0); S.scroll_next = now + 700; }
            }
        }
    }
    if (S.cue_down && !S.forced && now - S.cue_ms >= 1500) { S.forced = 1; s_confirm(); }
    /* titoli della voce sfogliata arrivati */
    if (g_lib.browse_seq != S.browse_seq) { S.browse_seq = g_lib.browse_seq; if (S.disc == g_lib.browse_disc && !S.folder_show_until) s_show(0); }
}

/* ---------------- pagine di testo (§27.2) ---------------- */
#define RB_LEFT 45                                             /* settori di scorta per leggere i dati rekordbox */
static struct { uint32_t wait; int track; uint32_t req_seq, got_seq; uint16_t bpm_sent; int seg; uint8_t sent_cues; } RB;
static struct { uint8_t page; uint32_t until; char txt[80]; int scroll; uint32_t next; uint8_t on; int track; } TP;   /* until 0 = pagina fissa */
#define SQ_VER 238                                             /* il brano arriva anche col CUE tenuto; aggiunta di un cue */
/* on: CUE dato in play e tenuto; ms: da quando, o ultimo ritorno; go_ms: ultimo lancio; find: stima della ricerca del seguito (ms); more: anticipo in piu' (ms);
 * dup: settori doppi. Seguito e ritorno li dice il CDJ nel DRV_SEEK: i tasti possono arrivare dopo, o mai */
static struct { uint32_t ms, go_ms, due; uint8_t on, find, more, dup; } SQ;   /* due: ora in cui il CDJ resta con SQ_STOP settori, 0 = seguito non chiesto */
static uint32_t cp_ret_at, cp_ret_g;                           /* CUE dato in play: lettura del brano al lancio, 0 = niente; punto lanciato */
static int sq_held(void)                                       /* CUE dato in play e ancora tenuto, o appena lasciato */
{
    uint32_t t = plat_ms() - SQ.ms;
    if (SQ.on && t > 500 && !(keys[2] & B3_CUE)) SQ.on = 0;    /* ritorno mai arrivato */
    return SQ.on || (SQ.ms && t < 200);
}
/* 2.66t57: a fine disco (lead-out, stato 9) la posizione resta fuori dalle tracce e i TRACK cambiano solo il numero del
 * firmware: titolo dalla traccia del firmware (0x3005DA38, letta al massimo ogni 300 ms; il flusso e' fermo). */
static int cur_track(void)
{
    static int fw = -1; static uint32_t fw_ms;
    int t = vd_track_of(g_app.st.lba);
    /* 2.66t121: in play dalla traccia prima, lba e' assoluto (LBA_CDJ): la traccia cambia 2 s dopo */
    if (t > 0 && RB.track == t - 1 && !L.active && playing() && g_app.st.lba < g_lib.tracks[t].start + LBA_CDJ) return t - 1;
    if (t >= 0 && t != RB.track && RB.track >= 0 && RB.track < g_lib.ntracks && !L.active && sq_held()) return RB.track;   /* il cue tenuto ha passato la fine della sua traccia */
    if (t >= 0 || !g_vd.loaded || g_app.cdj_ver < 179) { fw = -1; return t; }
    uint32_t now = plat_ms();
    if (fw < 0 || now - fw_ms >= 300) {
        fw_ms = now;
        if (peek_wait(0x3005DA38u, 2)) { int f = (peek_buf[0] << 8 | peek_buf[1]) - 1; fw = f >= 0 && f < g_lib.ntracks ? f : -1; }
    }
    return fw;
}
static int beats_to_cue(int *cue_no);
enum { TP_BEAT = 3, TP_PAGES };                               /* titolo, artista, tonalita'/BPM, beat grid */
static void bg_tick(uint32_t now);
static void tp_compose(void)                                  /* ogni pagina il suo contenuto, anche se manca */
{
    int t = cur_track(); TP.txt[0] = 0; TP.track = t;
    if (t < 0) return;
    track_t *tr = &g_lib.tracks[t];
    if (TP.page == 0) snprintf(TP.txt, sizeof TP.txt, "%s", tr->title);
    else if (TP.page == 1) snprintf(TP.txt, sizeof TP.txt, "%s", tr->artist[0] ? tr->artist : "NO ARTIST");
    else if (TP.page == TP_BEAT) snprintf(TP.txt, sizeof TP.txt, " ");   /* testo vuoto sotto il disegno */
    else if (tr->key[0] || tr->tempo) snprintf(TP.txt, sizeof TP.txt, "%s %u.%u", tr->key, tr->tempo / 100, (tr->tempo % 100) / 10);
    else snprintf(TP.txt, sizeof TP.txt, "NO KEY/BPM");
}
static void tp_show(uint32_t ms)
{
    if (S.on || L.active) return;
    tp_compose();
    if (!TP.txt[0]) return;
    char b[11]; snprintf(b, sizeof b, "%s", TP.txt); send_text(b);
    if (TP.page == TP_BEAT) bg_on = 1;
    TP.on = 1; TP.until = ms ? plat_ms() + ms : 0; TP.scroll = 0; TP.next = plat_ms() + 700;
}
/* Cue di rekordbox: due pagine in piu' di TIME MODE (trascorso -> rimanente -> hot cue -> memory cue -> trascorso; le vuote si saltano).
 * Un blocco per punto, in negativo; SEARCH -/+ o la jog scelgono, PLAY salta e prosegue, CUE si ferma sul punto, poi torna il tempo.
 * La lista della pagina aperta va al CDJ (CUELIST), la selezione e il salto li fa la patch (ct_mode); qui disegno, jog e TIME MODE. */
#define CP_VER 223
static int cp_ready(void) { int t = cur_track(); return t >= 0 && g_lib.tracks[t].rb && RB.track == t && g_tinfo.seq != RB.req_seq && g_tinfo.track == t; }
static int cp_is(const cue_t *c, int page) { return page == CP_HOT ? c->hot >= 1 && c->hot <= 8 : c->hot == 0; }
static int cp_any(int page) { for (int i = 0; i < g_tinfo.ncues; i++) if (cp_is(&g_tinfo.cues[i], page)) return 1; return 0; }
static void cp_sel(void) { uint8_t p[2] = { 1, CP.sel }; link_send(T_CUESEL, p, 2); }
/* 2.66t113: il CDJ (patch 230) tiene pronti i primi 42 settori di 6 cue: al PLAY passa subito li', da qualunque punto. Restano validi
 * dopo i salti: con tutti i cue pronti non si interrompe piu' il brano. */
#define PRE_VER 230
#define GO_VER 231                                             /* il CDJ passa anche a un cue letto come brano (vd_go) */
#define PRE_LEFT 128                                           /* scorta (settori mandati e non suonati) per interrompere il brano in play: due
                                                                * ricerche nel file + 42 blocchi = ~1,1 s, piu' il margine. cdj_fill non basta:
                                                                * conta l'anello del CDJ al massimo 14, in ascolto resta basso anche con 10 s di scorta */
#define PRE_IDLE 40                                            /* fermo da PRE_WAIT ms (fine traccia, dove PRE_LEFT non si raggiunge) */
#define PRE_WAIT 3000                                          /* 2.66t124: prima vale PRE_LEFT anche da fermo. Un cue appena caricato ha 42 settori: con 40 si
                                                                * preparavano subito gli altri non pronti e il CUE tenuto restava senza seguito */
#define PRE_LOW  48                                            /* sotto questa si torna subito al brano */
#define PRE_XLEFT 84                                           /* scorta per l'aggiunta: PRE_LOW, due ricerche e 17 blocchi, ~0,4 s nel caso peggiore */
#define PRE_XRUN 120                                           /* in play si parte da qui: con 84 e ricerche da 0,25 s si scendeva sotto PRE_LOW e l'aggiunta ricominciava */
#define PRE_XWAIT 500                                          /* dall'ultimo lancio: coi cue alternati l'aggiunta resta dov'e' */
static uint32_t cp_span(void) { return VD_EXTRA && g_app.cdj_ver >= SQ_VER ? VD_PRE_X : VD_PRE_N; }   /* dal cue al suo seguito, al massimo */
static int32_t rs_left(void);
/* 2.66t111: a pagina chiusa si preparano gia' i cue che la pagina chiede appena aperta (hot, o memory se non ce ne sono): il primo e i vicini */
static uint8_t usbx_st;
static struct { int track; uint32_t seq; uint8_t n[2]; uint32_t f[2][MAX_CUES]; } CQ = { .track = -1 };   /* hot e memory della traccia */
static int cp_list(int page, uint32_t *f)
{
    int n = 0;
    for (int i = 0; i < g_tinfo.ncues && n < MAX_CUES; i++) {
        if (!cp_is(&g_tinfo.cues[i], page)) continue;
        uint32_t a = g_lib.tracks[RB.track].start + (g_tinfo.cues[i].ms * 75 + 500) / 1000;
        if (!n || f[n - 1] != a) f[n++] = a;
    }
    return n;
}
/* Cue da tenere pronti, in ordine: quello scelto e i piu' vicini nella pagina, poi quelli dell'altra pagina */
static int cp_want(uint32_t *w)
{
    int pg = CP.on == CP_MEM || (!CP.on && !CQ.n[0]), k = 0;
    for (int p = 0; p < 2; p++, pg ^= 1) {
        int n = CQ.n[pg], sel = CP.on && !p && CP.sel < n ? CP.sel : 0;
        for (int i = 0; i < n && k < VD_PRE_SLOTS; i++) {
            uint32_t f = CQ.f[pg][(sel + (i & 1 ? (i + 1) / 2 : n - i / 2)) % n]; int j = 0;
            while (j < k && w[j] != f) j++;
            if (j == k) w[k++] = f;
        }
    }
    return k;
}
/* Posto per il cue f: il suo, o uno che non serve piu'. 0 = gia' pronto (o in arrivo), 1 = da preparare in *s */
static int cp_slot(uint32_t f, uint32_t busy, const uint32_t *w, int n, uint8_t *s)
{
    int v = -1;
    for (int i = 0; i < VD_PRE_SLOTS; i++) {
        uint32_t p = g_vd.pre_slot[i]; int j = 0;
        if (p == f) { *s = (uint8_t)i; return p != busy && !vd_pre_ready((uint8_t)i); }
        while (j < n && w[j] != p) j++;
        if (v < 0 && j == n && (p != busy || p == 0xFFFFFFFFu)) v = i;
    }
    *s = (uint8_t)v; return v >= 0;
}
/* Punto da cui rileggere il brano: 2 settori prima di dov'era, mai nella traccia di prima ne' 0 (= nessuno) */
static uint32_t cp_back(void)
{
    int t = vd_track_of(CP.here); uint32_t s = t < 0 ? 0 : g_lib.tracks[t].start, a = CP.here > s + 2 ? CP.here - 2 : s;
    return a ? a : 1;
}
/* Cue tutti pronti: l'aggiunta va a quello scelto nella pagina; a pagina chiusa resta dov'e', o va al primo che la pagina mostra */
static void cp_extra(int32_t left, const uint32_t *w, int n, uint32_t now)
{
    if (!VD_EXTRA || !n || g_app.cdj_ver < SQ_VER || left < (g_app.st.pstate == 3 ? PRE_XRUN : PRE_XLEFT) || now - CP.sel_ms < 100 || now - SQ.go_ms < PRE_XWAIT) return;
    int j = 0; while (j < n && w[j] != g_vd.pre_x) j++;
    uint32_t f = CP.on || j == n ? w[0] : w[j];
    uint8_t s = 0; while (s < VD_PRE_SLOTS && g_vd.pre_slot[s] != f) s++;
    if (s == VD_PRE_SLOTS) return;
    if (g_vd.pre_n[s] < VD_PRE_N) vd_pre(s, f); else vd_extra(s);   /* lanciato appena pronto: ha 40 settori, prima gli altri 2 */
}
static void cp_pre(uint32_t now)
{
    static uint8_t last; uint32_t busy = 0xFFFFFFFFu, w[VD_PRE_SLOTS]; uint8_t s;
    int go = g_app.st.cuest & 2;                               /* PLAY premuto: conta solo il cue in lancio */
    if (!go) { CP.went = CP.gof = CP.nogo = CP.back = 0; CP.run = g_app.st.pstate == 3; CP.here = g_app.st.lba - LBA_CDJ; }
    else if (!CP.gof && g_app.st.cuesel == CUE_BACK) { CP.gof = CP.ret; CP.back = 1; }   /* CUE lasciato dopo una tenuta lunga: si torna dov'era il brano */
    else if (!CP.gof && g_app.st.cuesel < CP.n) { CP.gof = CP.f[g_app.st.cuesel]; CP.ret = cp_back(); cp_ret_at = CP.run ? CP.here : 0; cp_ret_g = CP.gof; if (CP.run && g_app.cdj_ver >= SQ_VER && !(keys[2] & B3_PLAY)) {
        uint32_t b; SQ.on = 1; SQ.ms = now; SQ.due = 0;
        if (vd_pre_busy(&b) && vd_song() - CP.gof <= VD_PRE_X) vd_pre_abort();   /* il brano sta per arrivare al seguito: il CDJ puo' non chiederlo, e aspetta quello */
    } }   /* lo dice il CDJ: la jog puo' averne gia' scelto un altro */
    /* MP3 VBR non ancora scandito fin li': il lancio aspetta solo finche' il CDJ vuole quel cue. CUE lasciato o altro cue: non parte piu' in ritardo */
    if (go && CP.gof && !CP.went && !CP.back && !vd_exact(CP.gof)) {
        uint8_t c = g_app.st.cuesel;
        if (c == CUE_BACK || (c < CP.n && CP.f[c] != CP.gof)) CP.gof = 0;
        else if (SQ.on && !(keys[2] & B3_CUE)) CP.nogo = 1;
    }
    g_vd.pre_go = go ? CP.gof : 0;
    static uint32_t go0, rdy, idle; static uint8_t redo;
    if (g_app.st.pstate != 5 && g_app.st.pstate != 6) idle = now;
    if (!go) { go0 = rdy = now; redo = 0; }                    /* prima delle uscite qui sotto: tempi sempre freschi al PLAY */
    if (g_app.cdj_ver < PRE_VER || CP.went || g_app.safe || S.on || L.active || RS.st || credit_on || usbx_st || !usb_mode() || !cp_ready()) return;
    if (CQ.track != RB.track || CQ.seq != g_tinfo.seq) {
        CQ.track = RB.track; CQ.seq = g_tinfo.seq;
        CQ.n[0] = (uint8_t)cp_list(CP_HOT, CQ.f[0]); CQ.n[1] = (uint8_t)cp_list(CP_MEM, CQ.f[1]);
    }
    int n = cp_want(w), on = vd_pre_busy(&busy);
    if (go) {
        vd_pre_next(0, 0); SQ.go_ms = now;
        if (!CP.gof) return;
        int add = 1; if (CP.back) s = VD_PRE_SLOTS; else add = cp_slot(CP.gof, busy, w, n, &s);   /* il ritorno non usa posti: con 6 cue pronti non ce n'e' */
        /* Non pronto e mancano piu' di 12 settori: letto come brano arriva prima. Solo dal play: da fermo il firmware chiede ancora il brano */
        if (g_app.cdj_ver >= GO_VER && (CP.run || CP.back) && !CP.nogo && (add || (on && busy == CP.gof && !vd_pre_ready(s) && (vd_sent(CP.gof) || vd_pre_left() > VD_PRE_N - VD_PRE_OK + 12)))) {
            uint32_t n = vd_song();
            if (vd_go(s, CP.gof)) { CP.went = 1; if (SQ.on && !CP.back) vd_cue_song(n); return; }
        }
        if (add) vd_pre(s, CP.gof);
        if (s >= VD_PRE_SLOTS || !vd_pre_ready(s) || g_app.st.pstate != 3 || rs_left() < PRE_LOW) rdy = now;   /* da fermo o a scorta bassa il CDJ aspetta la lettura */
        else if (!redo && now - rdy > 800 && (int32_t)(CP.sk_ms - go0) < -300) {
            g_vd.pre_n[s] = 0; redo = 1;                       /* pronto ma il CDJ non passa: un blocco perso sulla linea. Si rimanda, i buoni restano */
        }
        return;
    }
    if (CP.sel != last) { last = CP.sel; CP.sel_ms = now; }
    if (vd_wait() || sq_held()) { SQ.go_ms = now; return; }    /* CUE tenuto o appena lasciato: niente altri cue */
    int32_t left = rs_left(); uint8_t st = g_app.st.pstate; int run = st == 3;
    if (on && st == 7 && left < PRE_LOW) { vd_pre_abort(); return; }              /* CUE tenuto: suona come in play */
    if (st < 3 || st > 6 || left > 1500) { if (on) vd_pre_next(0, 0); return; }   /* oltre 1500: posizione non ancora aggiornata */
    if (on && run && left < PRE_LOW) { vd_pre_abort(); return; }
    if (on && run) left -= vd_pre_left();                      /* quella che resta alla fine di questo */
    if (!on && g_app.cdj_ver >= SQ_VER && left >= (run || now - idle <= PRE_WAIT ? PRE_LEFT : PRE_IDLE) && vd_mark()) return;   /* cue pronto senza segno: prima dei cue da preparare */
    int k = 0; while (k < n && (!cp_slot(w[k], busy, w, n, &s) || !vd_exact(w[k]))) k++;
    int ok = k < n && now - CP.sel_ms >= 100 && left >= (run ? PRE_LEFT + (k ? 15 : 0) : now - idle > PRE_WAIT ? PRE_IDLE : PRE_LEFT);
    if (on) vd_pre_next(ok ? s : 0, ok ? w[k] : 0);
    else if (ok) vd_pre(s, w[k]);
    else if (k == n) cp_extra(left, w, n, now);
}
/* Ritorno dal CUE dato in play: il CDJ riprende il brano dove si era fermata la scrittura (al massimo 150 settori oltre la lettura;
 * la posizione dello STATO puo' essere vecchia o, a riserva finita, piu' avanti: finestra -60/+300) e chiede
 * 24 settori di storia che ha gia' nella sua memoria: 270 ms di linea a ogni CUE, e coi lanci ravvicinati la riserva finiva. Si parte 2 settori
 * prima del bersaglio, come fa il CDJ quando chiude l'attesa. Un salto solo per lancio; se il CDJ lo ripete, la storia c'e'. */
#define RET_HIST 22
static uint32_t cp_ret(uint32_t lba)
{
    if (!cp_ret_at || lba - cp_ret_g <= cp_span()) return lba;  /* il seguito del cue */
    int32_t d = (int32_t)(lba + RET_HIST + 2 - cp_ret_at); int t = vd_track_of(lba); cp_ret_at = 0;
    if (g_vd.fast || !lba || d < -60 || d > 300 || t < 0 || vd_track_of(lba + 110) != t) return lba;   /* vicino al cambio traccia: come prima */
    return lba + RET_HIST;
}
/* 2.66t129: CUE dato in play su un cue pronto (patch >= 238). Prima la linea portava subito il seguito del cue, che al rilascio si butta, e coi CUE
 * ravvicinati la riserva del brano finiva. Ora il brano continua finche' bastano i settori che il CDJ ha gia': left = quelli davanti alla lettura prima
 * del punto chiesto, al tempo vero (pitch), meno il tempo del CDJ per agganciare il seguito e la ricerca (vd_later). */
#define SQ_STOP 10                                             /* il firmware spegne l'uscita con questa scorta e la riaccende a 20 (0x30035236): ~120 ms di buco */
#define SQ_LAND 20                                             /* eta' dello STATO, consegna del primo blocco */
#define SQ_DUP 5                                               /* ms in piu' per ogni settore doppio (misurato sulla patch: seguito a cue + 33 buono fino a 371 ms, 290 a +16%) */
#define SQ_SPARE 80                                            /* lettura in corso del core 1 e primo blocco sulla linea. Il margine e' SQ.more */
#define SQ_SPDUP 90                                            /* in piu' coi soli settori doppi (ripieghi, cue + 31 e + 33): il tempo utile e' il piu' corto, 250 ms a +16% */
#define SQ_MIN 40                                              /* sempre: una lettura del doppio della stima, a riserva quasi vuota */
#define SQ_LOW 60                                              /* sopra questa scorta del brano (settori) il seguito si cerca prima: 4 ms per settore, */
#define SQ_MORE 160                                            /* al massimo questi. Regge una ricerca di piu' del doppio della stima, e la scorta resta */
static uint32_t sq_at(uint32_t left, uint32_t now)            /* SQ.find: ricerca del seguito, intanto il brano continua */
{
    int32_t v = 10000 + (int16_t)g_app.st.slider; if (v < 2500) v = 2500;
    int32_t t = (((int32_t)left + SQ.dup - SQ_STOP) * 400000 / (3 * v)) - SQ.dup * SQ_DUP - SQ_LAND;
    if (!SQ.due || (int32_t)(SQ.due - now) > 0) SQ.due = (now + (uint32_t)t) | 1;
    t -= SQ.find + SQ_SPARE + (SQ.dup ? SQ_SPDUP : 0) + SQ.more;
    return now + (uint32_t)(t > 0 ? t : 0);
}
/* DRV_SEEK del CDJ. Dalla patch 238 ha due byte in piu', h[0]: 1 = ritorno al brano, 2 = seguito di un cue tenuto, 3 = di un cue che diventa il brano, 0 = il
 * resto, bit 7 = richiesta ripetuta; h[1]: settori di storia prima del blocco che manca (ritorno), o dal cue (seguito, 255 = lontano) */
/* Hot cue di un MP3 VBR chiesto come un salto (da fermo) prima che la scansione ci arrivi: la risposta aspetta che il punto sia esatto. Il CDJ intanto e' fermo e
 * muto (la patch lo tiene cosi' fino a 120 s se l'RP e' vivo); un altro salto o STOP annulla, PLAY no: si parte appena il punto c'e'. La stessa richiesta puo' tornare: uguale
 * dalla patch (ogni 1,5 s), HS_FW settori dopo dal firmware (~8 s). Oltre HS_MAX si parte dalla stima */
#define HS_FW  50
#define HS_MAX 110000
static struct { uint32_t lba, cue, seq, ms; uint8_t on, lead; } HS;
static int hs_same(uint32_t lba) { return HS.on && (lba == HS.lba || lba == HS.lba + HS_FW); }
static uint32_t cp_hot(uint32_t lba)                           /* il cue chiesto con questo salto, 0 = nessuno */
{
    uint32_t g = CP.gof ? CP.gof : g_app.st.cuesel < CP.n ? CP.f[g_app.st.cuesel] : 0;
    if (g && (g_app.st.cuest & 2) && lba + 30 - g <= cp_span() + 30) return g;
    if (CQ.track >= 0 && CQ.track == RB.track) for (int p = 0; p < 2; p++) for (int i = 0; i < CQ.n[p]; i++) if (CQ.f[p][i] == lba) return lba;
    return 0;
}
static void hs_seek(uint32_t lba, int lead)                    /* lead: seguito di un cue che diventa il brano */
{
    if (hs_same(lba)) return;
    int t = vd_track_of(lba); uint32_t g = t >= 0 && g_lib.tracks[t].vbr ? cp_hot(lba) : 0;
    HS.on = 0;
    /* fine della finestra dell'anello: il firmware richiede da solo vicino a dove legge */
    if (!lead && (!g || (g_app.st.pstate == 3 && !(g_app.st.cuest & 2))) && vd_follow(lba)) return;
    if (!g) vd_seek(lba);
    else if (vd_exact(g)) vd_seek_exact(lba);
    else if (g_app.st.pstate == 3) vd_seek(lba);               /* in play il cue lo lancia cp_pre, il brano non si ferma */
    else { vd_mute(lba); HS.on = 1; HS.lead = (uint8_t)lead; HS.lba = lba; HS.cue = g; HS.seq = g_lib.disc_seq; HS.ms = plat_ms(); return; }
    if (lead) vd_lead(lba);
}
static void hs_poll(void)
{
    if (!HS.on) return;
    if (!g_vd.loaded || HS.seq != g_lib.disc_seq || g_vd.streaming) { HS.on = 0; return; }
    if (vd_exact(HS.cue)) vd_seek_exact(HS.lba);
    else if (plat_ms() - HS.ms > HS_MAX) vd_seek(HS.lba);
    else return;
    HS.on = 0; if (HS.lead) vd_lead(HS.lba);
}
static void cp_drv(uint32_t lba, const uint8_t *h, uint32_t now)
{
    if (!hs_same(lba)) HS.on = 0;
    if (!h) { hs_seek(cp_ret(lba), 0); return; }
    int what = h[0] & 0x7F;
    if (what == 1) {
        if (cp_ret_at) CP.here = cp_ret_at;                    /* ripremuto subito: lo STATO dice ancora la posizione nel cue */
        cp_ret_at = 0; SQ.on = 0; SQ.ms = now;
        if (SQ.due) vd_cue_stat(SQ.due);
        SQ.due = 0; vd_back(lba + h[1], h[0] >> 7);
        return;
    }
    if (what != 2) { cp_ret_at = 0; SQ.on = 0; if (what != 3 || !vd_lead_again(lba)) hs_seek(lba, what == 3); return; }
    SQ.on = 1; SQ.ms = now;
    if (h[0] & 0x80 || h[1] == 255) { if (!vd_again(lba)) vd_cue(lba); return; }   /* linea muta */
    uint32_t g = lba - h[1];
    if (!cp_ret_at) cp_ret_at = CP.here;
    cp_ret_g = CP.gof = g; CP.went = 1;                        /* lo STATO puo' avere ancora il cue di prima */
    uint8_t s = 0; while (s < VD_PRE_SLOTS && g_vd.pre_slot[s] != g) s++;
    int in = s < VD_PRE_SLOTS, t = vd_track_of(g); vd_hot(in && t >= 0 && g_lib.tracks[t].vbr);
    if (lba - g > VD_PRE_N) s = VD_PRE_SLOTS;                  /* dopo l'aggiunta */
    else vd_xlost(g);
    uint32_t mk = g_vd.pre_mk[s]; int rip = mk - lba - (KEEP_DUP - KEEP_BACK - 2) <= 2, seg = rip || lba - mk <= KEEP_BACK + 2; uint8_t k = rip ? s + KEEP_2 : s;   /* rip: ripiego, col suo segno */
    SQ.find = in && seg && g_lib.kept_ms[k] < 255 ? g_lib.kept_ms[k] : 0;
    /* settori doppi: anche nei ripieghi della 238 (cue + 31, 33, 50). Cue appena passato sulla linea: puo' essere partito dalla FIFO, con quelli soli */
    SQ.dup = PRE_BACK ? PRE_BACK : vd_song() - g > 100 && (lba - g < VD_PRE_OK || (lba - g > VD_PRE_N && lba - g < VD_PRE_X - 2)) ? PRE_BACK_237 : 0;
    int32_t m = ((int32_t)(vd_song() - cp_ret_at) - SQ_LOW) * 4; int lo = SQ_MIN;
    SQ.more = (uint8_t)(m < lo ? lo : m > SQ_MORE ? SQ_MORE : m);
    if (in && (seg ? !g_lib.kept_ms[k] : lba - g > 30)) vd_keep(s, (rip ? mk : lba) + KEEP_BACK);   /* ricerca lunga: subito, e dal prossimo lancio e' segnato. Da FIFO chiede a caso: il segno resta */
    SQ.due = 0; uint32_t at = sq_at(lba - g, now);
    vd_later(lba, SQ.find ? at : now, SQ.find, SQ.more);
}
/* Il CDJ e' passato al cue e chiede il seguito: basta preparazioni fino al rilascio di PLAY, la lettura e' del brano */
static void cp_seek(uint32_t lba)
{
    CP.sk_ms = plat_ms();
    if (!(g_app.st.cuest & 2)) return;
    uint32_t g = CP.gof ? CP.gof : g_app.st.cuesel < CP.n ? CP.f[g_app.st.cuesel] : 0;
    if (g && lba - g <= cp_span()) CP.went = 1;
    else if (g && CP.went && lba + 50 - g > 350) { CP.went = 0; CP.nogo = 1; }   /* il firmware vuole ancora il brano: il cue si prepara nel suo posto */
}
static void cp_draw(uint32_t now)
{
    int first = CP.sel > 9 ? CP.sel - 9 : 0;                  /* piu' di 10 punti: i blocchi scorrono */
    uint8_t p[131]; bg_cues(p, CP.lab + first, CP.n - first, CP.sel - first, CP.inv); link_send(T_DISPRAW, p, sizeof p); CP.sent = now;
}
static void cp_close(int tmode)                                /* tmode: di nuovo il tempo trascorso */
{
    static const uint8_t z[4] = { 0 };
    if (!CP.on) return;
    CP.on = 0; link_send(T_CUESEL, z, 2); link_send(T_DISPRAW, z, 1); s_mask();
    if (tmode) link_send(T_TMODE, 0, 0);
}
static void cp_open(int page, uint32_t now)
{
    uint8_t p[4 + 8 * MAX_CUES] = { (uint8_t)(RB.track + 1), 0, 0xFF, 0 }; int n = 0;   /* byte 2: nessun salto da solo */
    for (int i = 0; i < g_tinfo.ncues && n < MAX_CUES; i++) {
        const cue_t *c = &g_tinfo.cues[i];
        if (!cp_is(c, page)) continue;
        uint32_t f = (c->ms * 75 + 500) / 1000;
        if (n && rd32le(p + 4 + 8 * (n - 1)) == f) continue;  /* due nello stesso frame: vale il primo */
        wr32le(p + 4 + 8 * n, f); wr32le(p + 8 + 8 * n, (c->loop_ms * 75 + 500) / 1000); CP.f[n] = g_lib.tracks[RB.track].start + f;
        CP.lab[n] = page == CP_HOT ? (char)('A' + c->hot - 1) : (char)('0' + (n + 1) % 10); n++;
    }
    p[1] = (uint8_t)n;
    link_send(T_CUELIST, p, (uint16_t)(4 + 8 * n));
    CP.on = (uint8_t)page; CP.n = (uint8_t)n; CP.sel = CP.st_sel = CP.seen = CP.inv = 0; CP.tmode = CP.lost = 0; CP.again = now; CP.dir = 0; CP.load = 0;
    if (TP.on || bg_on) { TP.on = 0; text_release(); }
    cp_sel(); s_mask(); cp_draw(now);
    plog("pagina %s cue: traccia %d, %d punti\n", page == CP_HOT ? "hot" : "memory", RB.track + 1, n);
}
static void cp_time(uint32_t now)                              /* TIME MODE premuto (il firmware cambia intanto trascorso/rimanente) */
{
    if (!CP.on && !(g_app.st.cuest & 0x10)) return;            /* era il trascorso: il rimanente lo mette il firmware */
    if (g_app.cdj_ver < CP_VER || (g_app.st.cuest & 2) || g_app.safe || S.on || L.active || CP.tmode || !cp_ready() || g_app.st.pstate < 3 || g_app.st.pstate > 6) return;
    for (int p = CP.on + 1; p < CP_PAGES; p++) if (cp_any(p)) { cp_open(p, now); return; }
    if (CP.on) CP.tmode = now | 1;
}
static void cp_jog(int dir, int ticks, int period, uint32_t now)   /* stessa sensibilita' della scelta delle tracce */
{
    int div = period < 0x50 ? JOG_DIV_FAST : JOG_DIV_SLOW, n = 0;
    if (dir != CP.dir || now - CP.jog_ms > 300) CP.acc = (float)(div - 1);
    CP.dir = dir; CP.jog_ms = now; CP.acc += (float)ticks;
    while (CP.acc >= (float)div) { CP.acc -= (float)div; n++; }
    if (!n || !CP.n) return;
    n = (CP.sel + dir * n) % CP.n; CP.sel = (uint8_t)(n < 0 ? n + CP.n : n);
    CP.inv = 0; cp_sel(); cp_draw(now);
}
static int cp_tick(uint32_t now)
{
    const cdjstate_t *s = &g_app.st;
    if (!CP.on) return 0;
    if (s->cuest & 1) CP.seen = 1;
    if (!usb_mode() || g_app.safe || credit_on || S.on || L.active || (RB.track != cur_track() && !(s->cuest & 2))) { cp_close(0); return 0; }
    if (CP.tmode) {                                            /* dopo che il firmware ha gestito il suo TIME MODE */
        if ((int32_t)(now - CP.tmode) >= 60) { CP.tmode = 0; cp_close(1); return 0; }
    }
    else if (s->cuest & 3) CP.lost = 0;                        /* 2.66t112: anche durante il lancio: la pagina si chiude solo a mano */
    else if (!CP.lost || (int32_t)(now - CP.lost) < 800) {                /* stato del CDJ caduto un istante: si riapre */
        if (!CP.lost) CP.lost = now | 1;
        if (now - CP.again >= 60) { CP.again = now; cp_sel(); }
    }
    else { plog("pagina dei cue chiusa: stato %02x, lettore %u\n", s->cuest, s->pstate); cp_close(1); return 0; }
    if (CP.seen && s->cuesel != CP.st_sel && now - CP.jog_ms > 150) {   /* SEARCH: scelto dalla patch */
        CP.st_sel = s->cuesel;
        if (s->cuesel < CP.n && s->cuesel != CP.sel) { CP.sel = s->cuesel; CP.inv = 0; cp_draw(now); }
    }
    /* 2.66t122: punto caricato da fermo col CUE: pagina chiusa appena il lettore e' in attesa li' (o rinuncia) e il CUE e' rilasciato
     * (altrimenti il firmware lo vedrebbe premuto e suonerebbe) */
    if (CP.load) {
        if (s->cuest & 2) CP.load = 2;
        else if (!(keys[2] & B3_CUE) && (CP.load == 2 ? s->pstate == 6 || (int32_t)(now - CP.ld_ms) > 4500 : (int32_t)(now - CP.ld_ms) > 500)) {
            int done = CP.load == 2; CP.load = 0;
            if (done) { plog("punto caricato da fermo: pagina chiusa (lettore %u)\n", s->pstate); cp_close(1); return 0; }
        }
    }
    if (now - CP.sent >= 250) { CP.inv ^= 1; cp_draw(now); }   /* il disegno scade dopo 500 ms */
    return 1;
}
static void trk_tick(uint32_t now)
{
    if (!TK.n) return;
    if (CP.on || bg_on || TP.on) { TK.n = 0; return; }          /* il display e' gia' di un'altra pagina */
    if (!usb_mode() || S.on || credit_on || g_app.safe || usbx_st || now - TK.t0 > 5000 || (TK.ok && now - TK.t0 > 2500)) { trk_off(); return; }
    if (now - TK.sent < 200) return;                           /* il disegno scade dopo 500 ms */
    uint8_t p[131]; bg_trk(p, TK.n); link_send(T_DISPRAW, p, sizeof p); TK.sent = now;
    if (!L.active && now - TK.t0 > 1500) { TK.wait = 1; link_peek(TK_ADDR, 2); }
}
/* 2.66t127: modo MIDI, solo in modo CD: "MIDI MODE" fissa sul display finche' e' attivo (tranne durante il credit e "CD MODE") */
static void midi_show(void)
{
    if (!midi_on() || usb_mode() || cdpre_ms || cdout_ms) { if (midi_tx) text_release(); }
    else if (!midi_tx && !credit_on && !ver_on && !TP.on) { send_text("MIDI MODE"); midi_tx = 1; }
}
#define MIDI_VER 237
/* 2.66t128: in modo MIDI tasti, jog e slider non arrivano al lettore (patch >= 237: MASK in modo CD, valida 1,5 s). Tornano a tasti
 * rilasciati: il TIME MODE che lo spegne non deve cambiare il tempo */
static void midi_mask(uint32_t now)
{
    static uint32_t sent;
    if (usb_mode() || g_app.cdj_ver < MIDI_VER) return;
    if (midi_on() || (cur_mask && (keys[0] | keys[1] | keys[2]))) {
        if (!cur_mask || now - sent >= 400) { sent = now; send_mask(0xFF); }
    } else if (cur_mask) send_mask(0);
}
static void tp_tick(uint32_t now)
{
    cp_pre(now);
    if (cp_tick(now)) return;
    int want = usb_mode() && g_vd.loaded && CT.on && !S.on && !L.active;
    if (TP.on && TP.until) {                                   /* messaggio temporaneo (MIDI, VINYL) */
        if ((int32_t)(now - TP.until) < 0) return;
        TP.on = 0; if (!want) text_release();
    }
    if (!want) { bg_off(); if (TP.on) { TP.on = 0; if (!S.on && !L.active) text_release(); } return; }
    if (!TP.on || TP.page != CT.page || TP.track != cur_track()) { TP.page = CT.page; tp_show(0); if (!TP.on) return; }
    if (TP.page == TP_BEAT) { bg_tick(now); return; }
    int len = (int)strlen(TP.txt);
    if (len > 10 && (int32_t)(now - TP.next) >= 0) {         /* scorre all'infinito */
        TP.scroll = TP.scroll < len - 10 ? TP.scroll + 1 : 0;
        char b[11]; snprintf(b, sizeof b, "%s", TP.txt + TP.scroll); send_text(b);
        TP.next = now + (TP.scroll == 0 || TP.scroll == len - 10 ? 700 : 250);
    }
}

/* ---------------- rekordbox: BPM_SET, GRID, CUE_LIST (§25, §26) ---------------- */
/* ms nella traccia. 2.66t121: lba e' assoluto, prima erano 2 s in piu' (BPM e tratto della griglia in anticipo). Nei primi 150 settori di lba
 * la traccia vera e' ancora quella di prima (cur_track): 0 */
static uint32_t pos_ms(int t) { uint32_t s = g_lib.tracks[t].start + LBA_CDJ; return g_app.st.lba > s ? (uint32_t)((g_app.st.lba - s) * 1000ull / 75) : 0; }
static int seg_of(uint32_t ms)            /* indice del primo battito del tratto a tempo costante che contiene ms */
{
    int s = 0;
    for (int i = 1; i < g_tinfo.nbeats; i++) {
        if (g_tinfo.beats[i].ms > ms) break;
        if (g_tinfo.beats[i].bpm100 != g_tinfo.beats[i - 1].bpm100) s = i;
    }
    return s;
}
static int rb_grid(int s, uint32_t *ref_o, uint32_t *per_o)
{
    if (g_tinfo.nbeats < 2) return 0;
    int e = s; while (e + 1 < g_tinfo.nbeats && g_tinfo.beats[e + 1].bpm100 == g_tinfo.beats[s].bpm100) e++;
    double per_ms = e > s ? (double)(g_tinfo.beats[e].ms - g_tinfo.beats[s].ms) / (e - s) : 6000000.0 / g_tinfo.beats[s].bpm100;
    uint32_t ref = (uint32_t)lround(g_tinfo.beats[s].ms * 7.5), per = (uint32_t)lround(per_ms * 7.5);
    if (per < 1000 || per > 30000) return 0;
    *ref_o = ref; *per_o = per; return 1;
}
static void rb_send_grid(int t, int s)
{
    uint8_t p[10]; p[0] = (uint8_t)(t + 1); p[1] = 0; wr32le(p + 2, 0); wr32le(p + 6, 0);
    uint32_t ref, per;
    if (rb_grid(s, &ref, &per)) { p[1] = 1; wr32le(p + 2, ref); wr32le(p + 6, per); }
    link_send(T_GRID, p, 10);
}
static void rb_send_bpm(int t, uint16_t bpm)
{
    uint8_t p[4] = { (uint8_t)(bpm ? 1 : 0), (uint8_t)(t + 1), (uint8_t)bpm, (uint8_t)(bpm >> 8) };
    link_send(T_BPMSET, p, 4); RB.bpm_sent = bpm;
}
static void rb_log_cues(int t)                                 /* i cue vanno al CDJ solo aprendo la loro pagina (cp_open) */
{
    for (int i = 0; i < g_tinfo.ncues; i++) {
        const cue_t *c = &g_tinfo.cues[i];
        plog("traccia %d: %s cue %c a %lu.%03lu s%s\n", t + 1, c->hot ? "hot" : "memory", c->hot ? (char)('A' + c->hot - 1) : '-', (unsigned long)(c->ms / 1000),
             (unsigned long)(c->ms % 1000), c->loop_ms ? " (loop)" : "");
    }
}
static int beats_to_cue(int *cue_no)
{
    int t = cur_track(); if (t < 0) return -1;
    uint32_t ms = pos_ms(t);
    for (int i = 0; i < g_tinfo.ncues; i++) if (g_tinfo.cues[i].ms > ms + 5) {
        int n = 0;
        for (int b = 0; b < g_tinfo.nbeats; b++) if (g_tinfo.beats[b].ms > ms && g_tinfo.beats[b].ms <= g_tinfo.cues[i].ms + 5) n++;
        *cue_no = i + 1; return n;
    }
    return -1;
}
static void rb_poll(void)
{
    if (!usb_mode() || g_lib.disc < 0) return;
    int t = cur_track();
    if (t != RB.track) {                                       /* brano nuovo: dati rekordbox */
        if (RB.bpm_sent) rb_send_bpm(RB.track, 0);
        RB.track = t; RB.seg = -1; RB.sent_cues = 0;
        RB.req_seq = g_tinfo.seq; RB.wait = plat_ms() | 1;
    }
    if (t < 0 || !g_lib.tracks[t].rb) return;
    if (RB.wait) {                                             /* 2.66t111: il brano parte con ~0,2 s di scorta: la lettura di questi dati aspetta che
                                                                * ce ne sia di piu' (prima fermava la decodifica: buco di 150 ms appena partito) */
        int32_t left = rs_left();
        if (plat_ms() - RB.wait < 2000 && (left < RB_LEFT || left > 1500 || vd_track_of(g_app.st.lba - LBA_CDJ) != t)) return;
        RB.wait = 0; RB.req_seq = g_tinfo.seq; c1_send(C1_TRACKINFO, 0, (uint32_t)t, 0, 0);
    }
    if (g_tinfo.seq == RB.req_seq || g_tinfo.track != t) return;   /* dati non ancora arrivati */
    if (!RB.sent_cues) { RB.sent_cues = 1; rb_log_cues(t); }
    int s = g_tinfo.nbeats ? seg_of(pos_ms(t)) : 0;
    if (s != RB.seg) {
        RB.seg = s;
        uint16_t bpm = g_tinfo.nbeats ? g_tinfo.beats[s].bpm100 : g_lib.tracks[t].tempo;
        if (bpm >= 3000 && bpm <= 39999) rb_send_bpm(t, bpm);
        if (g_tinfo.nbeats) rb_send_grid(t, s);
    }
}

/* ---------------- pitch e vinile (§7, §28) ----------------
 * VINYL come il CDJ-800MK2 (fw 2.10, work/vinyl/NOTE.md), con la patch VINYL_VER (DSP che accetta 0):
 * - frenata (PLAY con motore acceso) e partenza/ripartenza (PLAY, rilascio della jog) sono rampe LINEARI della
 *   velocita' verso il bersaglio con la stessa pendenza, come il DSP dell'800 (P:0x6E9-0x731, bit 14 del controllo):
 *   1x -> 0 in V_RAMP_MS[rate]. rate 17..48 = VINYL SPEED ADJUST dell'800 (0x30019042: ((adc>>1)+64)>>2)+1),
 *   tabella Y:$D00 del DSP dell'800 (scritta dall'immagine 0x3005CCCC); 33 = centro e valore iniziale del DSP.
 * - senza jog touch il "tocco" e' l'inizio del movimento: >= V.touch_n scatti in V.touch_ms; la mano resta sulla
 *   jog finche' arrivano scatti; rilascio = nessuno scatto per V.rel_ms. Con la mano la velocita' e' quella della
 *   jog (800: stato 1, 0x300899F0 = vel% << 19 / 100, senza rampa); indietro = 0 (il DSP del 200 non va al contrario).
 * - fermo (2.66t95) = a fine frenata pausa vera del firmware, DSP a 0 (silenzio). La jog arriva al firmware, che cerca
 *   il punto nei due versi come in CD: 1 scatto = 1 frame, dal primo e senza soglie; il DSP va a 1x finche' gira.
 * - scratch (patch SCR_VER): la jog indietro da' velocita' negativa e la patch legge l'anello al contrario (VSPEED bit 14).
 * - ricampionatore (patch RS_VER): la velocita' (-4x..+4x) la fa la CPU del CDJ e il DSP resta fermo sul tempo del firmware. Un giro
 *   della jog = un giro di disco a 45 giri. Il disco insegue l'angolo della mano (V.err = scatti non ancora suonati), il periodo da'
 *   la velocita'. Jog ferma = mano via: il motore riprende il disco dalla velocita' che aveva, con la rampa (anche in discesa).
 *   All'inversione la velocita' cambia subito, senza lisciatura. Da fermo la jog e' sempre il piatto: il firmware va in play
 *   col DSP fermo (0xC000: riparte dal campione della pausa) e torna in pausa a disco fermo, V_REST_MS dopo il rilascio. */
enum { V_REST_MS = 1200, V_STILL_REL = 4 };               /* da fermo il rilascio e' 4 volte piu' lungo (scelta dell'utente): e' muto */
static const uint32_t v_tab[32] = {                     /* Y:$D00+17..48 del DSP dell'800 (pendenza della rampa) */
    0x400000, 0x2d413d, 0x200000, 0x16a09e, 0x100000, 0x0e411f, 0x0cb2ff, 0x0b504f, 0x0a1451, 0x08facd, 0x080000,
    0x072090, 0x065980, 0x05a828, 0x050a29, 0x047d67, 0x040000, 0x035d14, 0x02d414, 0x0260e0, 0x020000, 0x01ae8a,
    0x016a0a, 0x013070, 0x010000, 0x00d745, 0x00b505, 0x009838, 0x008000, 0x006ba2, 0x005a83, 0x004400 };
static float v_ramp_ms(int rate)                        /* 1x -> 0: 2^32 / tab campioni (passo tab >> 13, 1x = 2^19) a 44,1 kHz */
{
    if (rate < 17) rate = 17;
    if (rate > 48) rate = 48;
    return 4294967296.f / (float)v_tab[rate - 17] / 44.1f;
}
static struct {
    float    speed, jog, err, fix;      /* velocita' mandata (x del tempo) e della jog; scatti non ancora suonati e velocita' per recuperarli */
    float    vel, frac, wait;           /* v_hand_in: velocita' della mano (scatti/ms); sua posizione prevista dopo l'ultimo scatto contato; quanti scatti oltre il
                                         * prossimo puo' andare: 0 si sta fermando, 1 mano lenta, 2 campione non ancora in arrivo (libera), 3 = 2 al primo in play */
    int8_t   target;                    /* motore: 1 acceso (PLAY), 0 spento */
    uint8_t  hand, rate, touch_n, log;
    uint8_t  push;                      /* con hand: mano in avanti sul disco che gira a 1x = spinta, si somma al motore (patch RS_VER) */
    uint16_t touch_ms, rel_ms, tpr;     /* tocco: scatti in ms; rilascio: ms senza scatti; scatti per giro */
    uint32_t last, sent, jog_ms, first_ms, acc, press_ms, hand_ms;   /* hand_ms: ultimo istante con la mano sulla jog */
    uint32_t cal_ticks, cal_ms;         /* console z: taratura del giro */
    uint8_t  cal;
    uint8_t  fw, ok;                    /* firmware: 1 in play (stato atteso), atteso = visto */
} V = { .rate = 33, .touch_n = 1, .touch_ms = 60, .rel_ms = 150, .tpr = 200, .ok = 1 };
static uint8_t usbx_st;                 /* espulsione in corso: la pausa la fa usbx_poll */
static int v_new(void) { return g_app.cdj_ver >= VINYL_VER; }
static int v_scr(void) { return g_app.cdj_ver >= SCR_VER; }
static int v_rs(void) { return g_app.cdj_ver >= RS_VER; }
static int v_play(void)                                 /* il ricampionatore puo' suonare: brano in play, o loop se la patch dice che vale (cuest bit 5) */
{
    return g_app.st.pstate == 3 || (g_app.st.pstate == 4 && g_app.cdj_ver >= LOOP_VER && (g_app.st.cuest & 0x20));
}
static int v_run(uint32_t now)                          /* il firmware deve stare in play */
{
    return V.target || V.speed > 0.f || (v_scr() && (V.speed < 0.f || (!CP.on && (V.hand || now - V.hand_ms < V_REST_MS))));   /* pagina hot cue aperta: pausa subito */
}
static int v_state(void)                                /* 1 suona, 0 pausa o attesa cue, -1 altro (ricerca, cambio traccia) */
{
    return playing() ? 1 : g_app.st.pstate == 5 || g_app.st.pstate == 6 ? 0 : -1;
}
static void v_init(void)                                /* VINYL acceso o spento: si parte da quello che fa il firmware */
{
    V.target = (int8_t)playing(); V.speed = V.target; V.hand = 0;
    V.fw = (uint8_t)V.target; V.ok = 1; V.frac = 0.5f;
    v_still = g_app.vinyl && v_new() && !V.target;
    V.hand_ms = plat_ms() - V_REST_MS; v_rest = v_cue = 0;
}
static void v_key(uint32_t now) { inject(0, 0, B3_PLAY); V.fw ^= 1; V.ok = 0; V.press_ms = now; }
/* firmware in play finche' il disco gira, in pausa da fermo. Un tasto alla volta: il prossimo solo a stato visto (~40 ms).
 * Se il firmware cambia da solo (CUE, CUE tenuto, traccia caricata, fine disco) il disco lo segue. */
static void v_sync(int st, uint32_t now)
{
    if (st < 0 || usbx_st) return;
    if (st == V.fw) {
        if (!V.ok && inj_h == inj_t_) { inj_next = now; inject(0, 0, 0); }   /* visto: tasto rilasciato subito, il prossimo non aspetta */
        V.ok = 1;
    }
    else if (V.ok || now - V.press_ms >= 400) {
        if (V.ok || !st) { V.target = (int8_t)st; V.speed = (float)st; V.hand = 0; V.hand_ms = now - V_REST_MS; }   /* altrimenti pausa persa: si ripete */
        V.fw = (uint8_t)st; V.ok = 1;
    }
    if (V.ok && V.fw != v_run(now)) v_key(now);
}
/* 2.66t122: CUE durante lo scratch da fermo (il firmware e' in play a disco fermo fino a V_REST_MS dopo il rilascio): il tasto e' nascosto, il disco
 * si ferma, il firmware va in pausa e riceve il CUE da li': mette il punto dov'e' il disco, come dalla pausa. */
static void v_cue_tick(int st, int still)
{
    uint8_t old = v_rest || v_cue;
    if (V.target || st < 0 || (still && !st)) v_rest = 0;
    else if (v_scr() && V.hand) v_rest = 1;
    if (v_cue == 1 && (V.target || st < 0)) v_cue = 2;         /* PLAY o altro nel frattempo: niente punto */
    if (v_cue == 1 && !st && V.ok && !V.fw) { inject(0, 0, B3_CUE); inject(0, 0, 0); v_cue = 2; }
    if (v_cue == 2 && !(keys[2] & B3_CUE)) v_cue = 0;
    if (old != (v_rest || v_cue)) s_mask();
}
static void vinyl_press(void)
{
    if (!v_new()) {
        if (V.target == 0) { V.target = 1; if (!playing()) inject(0, 0, B3_PLAY); }
        else V.target = 0;
        return;
    }
    if (v_state() < 0 || (g_app.st.pstate == 4 && (keys[2] & B3_CUE))) { inject(0, 0, B3_PLAY); return; }   /* al firmware */
    V.target = !V.target; V.hand = 0;
}
/* jog (pacchetto 0x16 in movimento): p1 bit 6 = orario, p2 = scatti dall'ultimo campione (~20 ms), p3 = periodo di uno scatto in
 * unita' di ~0,2 ms (0 e FF = ignoto; il pannello lo rinnova ogni 2-3 campioni). 1x = V.tpr scatti in 1,333 s (45 giri). */
enum { V_HOLD_MS = 500, V_ERR_MS = 200, V_LATE_MS = 30, V_END_MS = 60 };   /* mano gia' sulla jog; recupero dell'angolo; ritardo normale di un campione */
static const float V_TICKS = 0.75f, V_MAX = 4.f, V_NEW = 2.5f, V_LIS = 0.3f;
static float v_lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static void v_free(void)                                /* jog ferma: il motore riprende il disco dalla velocita' che ha; a motore */
{                                                       /* spento il disco finisce l'angolo fatto e si ferma li' */
    if (V.target) V.hand = 0;
    V.jog = 0.f;
}
/* Inseguitore della mano (patch RS_VER). Tempi veri, misurati nei registri: un campione utile ogni ~34 ms (29 o 43), periodo in unita' di 1/3 ms, media di
 * un ciclo di 4 scatti e rinnovato una volta per ciclo. "Jog ferma" arriva al primo campione senza scatti: a mano lenta succede fra uno scatto e l'altro,
 * quindi non e' un arresto. La posizione prevista (V.frac) va avanti da sola fra i campioni e si corregge a ogni campione; il suono la insegue (V.err):
 * angolo della mano = angolo del disco. Senza limite solo finche' il campione dopo non e' atteso, poi ci si ferma allo scatto che non e' arrivato. */
enum { V_SAMP_MS = 34, V_GAP_MS = 45, V_FOLLOW_MS = 30, V_BACK_MS = 10, V_SOFT_MS = 50, V_OUT_MS = 10, V_GRAB_MS = 20 };
/* ms fra due campioni, di solito e al massimo; recupero dell'angolo; disco dietro alla mano (in frenata la supera meno); arrivo morbido allo scatto
 * dopo; filtro d'uscita, e in play al primo campione */
static const float V_POS = 0.2f, V_ERN = 0.6f;                    /* correzione della posizione a ogni campione; errore del conteggio (scatti) */
static const float V_FREE = 0.35f, V_LOST = 30.f, V_STOP = 1.2f;  /* arresto = rilascio (x); scatti recuperabili; scatti attesi in un campione */
static float v_tpms(void) { return (float)V.tpr * V_TICKS / 1000.f; }           /* scatti/ms a 1x */
static void v_hand_in(int dir, int ticks, int period, uint32_t now, int first)
{
    float n = (float)ticks, dt = first == 1 ? 25.f : v_lim((float)(now - V.jog_ms), 15.f, first ? 100.f : 250.f), v = n / dt;
    if (period && period != 0xFF) v = v_lim(3.f / (float)period, (n - V_ERN) / dt, (n + V_ERN) / v_lim(dt - 6.f, 15.f, 250.f));
    if (first == 1 && V.target) V.frac = 0.5f;                      /* presa in play: posizione ignota. Da fermo si continua da quella di prima */
    V.frac -= dir > 0 ? n : -n;
    float f = 0.5f * v_lim(v * V_SAMP_MS, 0.f, 1.f), r = (dir > 0 ? f : 1.f - f) - V.frac;   /* scatto avvenuto in media a meta' campione */
    if (dir < 0) v = -v;
    if (!first && v * V.vel > 0.f) r *= v_lim(V_POS + (1.f - V_POS) * ((r < 0.f ? -r : r) - 0.5f), V_POS, 1.f);   /* oltre mezzo scatto cresce, a 1,5 e' tutta; presa e inversione: subito */
    V.vel = v; V.frac += r; V.err = v_lim(V.err + r, -V_LOST, V_LOST); V.wait = first == 1 && V.target ? 3.f : 2.f;
    V.jog = v_lim(V.vel / v_tpms(), -V_MAX, V_MAX);
    if (first && V.target && V.jog > 0.f) V.err += (V.speed - V.jog) * V_GRAB_MS * v_tpms();   /* il tratto dal motore alla mano non si recupera */
}
static float v_hand_go(uint32_t now, float dt)                 /* la mano prevista avanza di dt ms -> velocita' (scatti/ms) */
{
    float w = V.vel;
    if (V.wait == 2.f && now - V.jog_ms > V_GAP_MS) V.wait = 1.f;
    if (V.wait < 2.f) {
        float room = v_lim((w > 0.f ? 1.f - V.frac : V.frac) + V.wait, 0.f, 10.f) / V_SOFT_MS;
        w = v_lim(w, -room, room);
    }
    V.frac += w * dt; V.err = v_lim(V.err + w * dt, -V_LOST, V_LOST);
    return w;
}
static uint32_t v_free_ms(void)                                /* motore acceso: senza scatti da 2,5 periodi la mano e' via (60 ms .. V.rel_ms) */
{
    float a = V.jog < 0.f ? -V.jog : V.jog, t = 2.5f / (a * v_tpms() + 0.001f);
    return t < 2 * V_LATE_MS ? 2 * V_LATE_MS : t > (float)V.rel_ms ? V.rel_ms : (uint32_t)t;
}
static void v_jog(int dir, int ticks, int period, uint32_t now)
{
    if (V.cal) { V.cal_ticks += (uint32_t)ticks; V.cal_ms = now; return; }
    if (v_cue) return;                                  /* CUE premuto da fermo: il disco sta li' */
    if (v_still && !v_scr()) {                          /* cerca il firmware. Dall'attesa cue ignora la jog: SEARCH + = pausa */
        V.jog_ms = now;                                 /* (senza passo), poi cerca */
        if (g_app.st.pstate == 6 && V.ok && now - V.press_ms > 300) { V.press_ms = now; inject(0, 0, B3_SFWD); }
        return;
    }
    int first = V.hand ? 0 : V.target && now - V.hand_ms <= V_HOLD_MS ? 2 : 1;   /* 1 presa, 2 ripresa poco dopo in play */
    float dt = v_lim((float)(now - V.jog_ms), 15.f, 250.f), k = 1.f / ((float)V.tpr * V_TICKS), old = V.jog;
    if (!V.hand) {                                      /* tocco: abbastanza scatti in poco tempo (non le vibrazioni) */
        if (now - V.first_ms > V.touch_ms) { V.first_ms = now; V.acc = 0; }
        V.acc += (uint32_t)ticks; old = 0.f;
        if (V.acc >= V.touch_n || (v_still && v_scr()) || (v_rs() && now - V.hand_ms < V_HOLD_MS)) {   /* da fermo o a scratch in corso basta uno scatto */
            if (V.target || v_scr()) { V.hand = 1; V.err = V.fix = 0.f; V.push = v_rs() && V.target && dir > 0 && V.speed >= 1.f; }
            else V.speed = 0.f;                         /* in frenata: fermo subito, poi ricerca */
        }
        dt = v_lim(dt, 15.f, 25.f);
    }
    if (dir < 0) V.push = 0;                            /* indietro: presa. Poi in avanti segue la mano finche' il motore non e' tornato a 1x */
    if (v_rs()) {
        if (V.hand) v_hand_in(dir, ticks, period, now, first);
        V.jog_ms = now;
        if (V.hand && V.jog * V.speed < 0.f) V.speed = V.jog;   /* inversione: subito */
        if (V.log) plog("VJ %c n%u p%02x -> x%.2f resto %.1f%s\n", dir > 0 ? '+' : '-', ticks, period, V.jog, V.err, V.hand ? " mano" : "");
        return;
    }
    V.jog_ms = now;
    float n = (float)ticks, tps = n * 1000.f / dt;      /* scatti/s dal conteggio (+-1), dal periodo se e' coerente */
    if (period && period != 0xFF) tps = v_lim(5000.f / (float)period, (n - 1.f) * 1000.f / dt, (n + 1.f) * 1000.f / dt);
    V.jog = v_lim(tps * k, 0.f, V_MAX);
    if (dir < 0) V.jog = v_scr() ? -V.jog : 0.f;
    if (V.jog * old < 0.f) V.err = 0.f;
    else if (V.jog * old > 0.f && V.jog < old * V_NEW && old < V.jog * V_NEW) V.jog = old + (V.jog - old) * V_LIS;   /* poca differenza: lisciata */
    V.err = v_lim(V.err + (dir < 0 ? -n : n), -6.f, 6.f); V.fix = V.err * k * (1000.f / V_ERR_MS);
    if (V.hand && V.jog * V.speed < 0.f) V.speed = V.jog;   /* inversione: subito */
    if (V.log) plog("VJ %c n%u p%02x dt%.0f -> x%.2f%s\n", dir > 0 ? '+' : '-', ticks, period, dt, V.jog, V.hand ? " mano" : "");
}
static void v_jog_stop(void)                            /* il pannello dice jog ferma (un campione senza scatti): mano via solo se era veloce */
{
    if (!V.hand || !v_rs()) return;
    float r = v_lim(V.frac, 0.f, 1.f) - V.frac;         /* nessuno scatto: la mano e' ancora fra i due di prima */
    V.frac += r; V.err += r;
    int one = V.wait == 3.f;                            /* un campione solo: urto, non mano */
    V.wait = V.vel * V_SAMP_MS > V_STOP || V.vel * V_SAMP_MS < -V_STOP ? 0.f : 1.f;   /* 0: ne erano attesi, si sta fermando */
    if (V.target && (one || V.jog > V_FREE || V.jog < -V_FREE)) v_free();
}
/* console y: prova della velocita' al DSP (VSPEED, patch >= 190): 3 s per passo, poi normale; a ogni passo si leggono
 * 0x305D1740 (valore al DSP) e 0x305D1677..79. Con la patch VINYL_VER anche 0,5/0,3/0,1x e 0 (0x8000 = assoluto 0). */
static const uint16_t ytest_k[] = { 230, 205, 192, 179, 166, 154, 141, 0, 282, 307, 320, 333, 346, 358, 0 };   /* 2.66t76: limiti fini (0,55-1,40x) */
static const uint16_t ytest_v[] = { 205, 128, 77, 26, 0x8000, 0, 0x8000 + 0x800, 0x8000, 0x9000, 0 };       /* VINYL: 0,8 0,5 0,3 0,1 0 */
static struct { int8_t step; uint32_t t; } Y = { -1, 0 };
static void ytest_poll(uint32_t now)
{
    const uint16_t *tk = v_new() ? ytest_v : ytest_k;
    int8_t nk = (int8_t)(v_new() ? sizeof ytest_v / sizeof *ytest_v : sizeof ytest_k / sizeof *ytest_k);
    if (Y.step < 0 || now - Y.t < (Y.step ? 3000u : 0u)) return;
    if (Y.step > 0) {
        uint32_t v = 0; uint8_t r[3] = { 0, 0, 0 };
        if (peek_wait(0x305D1740u, 4)) v = (uint32_t)peek_buf[0] << 24 | peek_buf[1] << 16 | peek_buf[2] << 8 | peek_buf[3];
        if (peek_wait(0x305D1677u, 3)) memcpy(r, peek_buf, 3);
        plog("prova velocita': k %04x -> DSP %06lx, risposta %02x %02x %02x\n", tk[Y.step - 1], (unsigned long)v, r[0], r[1], r[2]);
    }
    if (Y.step == nk) { Y.step = -1; plog("prova velocita' finita\n"); return; }
    uint16_t k = tk[Y.step]; uint8_t b[2] = { (uint8_t)(k >> 8), (uint8_t)k };
    link_send(T_VSPEED, b, 2); plog("prova velocita': k %04x\n", k);
    Y.step++; Y.t = now;
}
static void vinyl_tick(int st, uint32_t now, uint32_t dt)
{
    if (V.cal) {                                        /* taratura: un giro, poi 1 s ferma */
        if (V.cal_ticks && now - V.cal_ms > 1000) { V.tpr = (uint16_t)V.cal_ticks; V.cal = 0; plog("jog: %u scatti per giro\n", V.tpr); }
        return;
    }
    if (V.hand) V.hand_ms = now;
    uint32_t rel = V.target ? V.rel_ms : (uint32_t)V.rel_ms * V_STILL_REL;
    if (st != 1) {                                      /* la rampa parte col firmware in play */
        if (V.hand && !V.target && now - V.jog_ms > rel) V.hand = 0;
        if (V.hand && v_rs()) v_hand_go(now, (float)dt);   /* da fermo, PLAY in arrivo: la mano intanto si muove */
        if (st < 0 && V.speed < 0.f) V.speed = 0.f;     /* salto o cambio traccia: si riparte in avanti */
        return;
    }
    uint32_t q = now - V.jog_ms;                        /* rilascio: riparte la rampa dalla velocita' attuale */
    if (V.hand && q > rel) V.hand = 0;
    if (V.hand && v_rs() && V.target && q > v_free_ms()) v_free();
    if (V.hand && v_rs()) {                             /* il suono insegue la mano prevista; il recupero non inverte il verso */
        float w = v_hand_go(now, (float)dt), v = (w + (V.err - w * V_BACK_MS) / V_FOLLOW_MS) / v_tpms(), t = V.wait == 3.f ? V_GRAB_MS : V_OUT_MS;
        if (v * V.vel < 0.f) v = 0.f;
        if (V.push) { v = v_lim(1.f + w / v_tpms(), 1.f, v_play() ? V_MAX : 1.16f); V.err = 0.f; }   /* spinta: niente angolo da recuperare; mano
                                                         * ferma = 1x. Loop e CUE tenuto (T_VSPEED): non oltre il pitch, la patch li' non guarda la scorta */
        V.speed += (v_lim(v, -V_MAX, V_MAX) - V.speed) * (dt >= t ? 1.f : (float)dt / t);
        if (!V.push) V.err -= V.speed * (float)dt * v_tpms();
        return;
    }
    if (V.hand) {                                       /* velocita' della mano piu' il recupero dell'angolo; senza scatti al massimo 1/t */
        float k = 1.f / ((float)V.tpr * V_TICKS), v = V.jog, m = k * 1000.f / (float)(q + 1);
        if (q > V_LATE_MS) v = v_lim(v, -m, m);
        if (q > V_LATE_MS && V.jog == 0.f) V.fix = V.err * k * (1000.f / V_END_MS);   /* jog ferma: si finisce l'angolo */
        v = v_lim(v + V.fix, V.jog > 0.f ? 0.f : -V_MAX, V.jog < 0.f ? 0.f : V_MAX);   /* il recupero non inverte il verso */
        V.speed += (v - V.speed) * (dt >= 20 ? 1.f : (float)dt / 20.f);
        V.err -= V.speed * (float)dt / 1000.f / k;
        return;
    }
    float tgt = V.target ? 1.f : 0.f, step = (float)dt / v_ramp_ms(V.rate);
    if (V.speed < tgt) { V.speed += step; if (V.speed > tgt) V.speed = tgt; }
    else if (V.speed > tgt) { V.speed -= step; if (V.speed < tgt) V.speed = tgt; }
}
/* T_SCRATCH (patch RS_VER): bit 0 = attivo, bit 1 = al PLAY dal campione della pausa, bit 2 = da fermo; velocita' x 4096. 0 = normale. */
static void v_scratch(int flags, double f, uint32_t now)
{
    static int last = 0; static uint32_t sent;
    int v = flags ? (int)(f * 4096.0) : 0;
    if (v > 32767) v = 32767;
    if (v < -32767) v = -32767;
    int q = flags << 16 | (v & 0xFFFF);
    if (q == last || ((q ^ last) < 0x8000 && v && now - sent < 5)) return;   /* fermo, inversione e stato subito, il resto ogni 5 ms */
    uint8_t b[3] = { (uint8_t)flags, (uint8_t)(v >> 8), (uint8_t)v };
    link_send(T_SCRATCH, b, 3); last = q; sent = now;
}
static void speed_poll(uint32_t now)
{
    if (Y.step >= 0) { ytest_poll(now); return; }
    uint32_t dt = now - V.last; V.last = now;
    double f = 1.0;
    int keep = 0, rs = 0, quiet = 0;                           /* rs: la velocita' la fa il ricampionatore (brano in play); quiet: DSP fermo */
    if (g_app.vinyl && usb_mode()) {
        if (v_new()) {
            int st = v_state();
            vinyl_tick(st, now, dt);
            v_sync(st, now);
            uint8_t still = !v_run(now);
            if (still != v_still) { v_still = still; s_mask(); }
            v_cue_tick(st, still);
            f = st < 0 || (still && !st && !v_scr() && now - V.jog_ms < V.rel_ms) ? 1.0 : V.speed;   /* jog da fermo: frame udibile */
            if (f < 0.0 && !v_play()) f = 0.0;                 /* CUE tenuto e loop oltre 15 s: la patch non va indietro, muto come prima */
            keep = v_scr() && !st && !V.target && !still;      /* PLAY in arrivo per lo scratch da fermo */
            if (v_rs() && (v_play() || !st)) {                 /* CUE tenuto e loop oltre 15 s: ancora T_VSPEED */
                int go = !(g_app.st.cuest & 2) && (st ? V.hand || V.speed != 1.f : !still);   /* cue in lancio: normale */
                v_scratch(!go ? 0 : st ? 1 : keep ? 7 : 5, st ? V.speed : 0.0, now); rs = 1; f = 1.0; keep = 0;
                quiet = still || !st;                          /* 2.66t122: a disco fermo e in pausa silenzio (la t121 lasciava sentire i frame ripetuti) */
            }
        } else {                                               /* patch < VINYL_VER: come la 2.66t57 */
            if (V.target && V.speed < 1.f) { V.speed += (float)dt / 400.f; if (V.speed > 1.f) V.speed = 1.f; }
            else if (!V.target && V.speed > 0.f) { V.speed -= (float)dt / 1200.f; if (V.speed <= 0.f) { V.speed = 0.f; if (playing()) inject(0, 0, B3_PLAY); } }
            if (!V.target && !playing()) V.speed = 0.f;
            if (V.target && playing() && V.speed == 0.f) V.speed = 0.01f;
            f = V.speed < 0.02 ? 0.02 : V.speed;
        }
    }
    if (v_rs() && !rs) v_scratch(0, 0.0, now);
    /* 2.66t50 (patch 187): pitch, pitch bend e master tempo li fa il DSP del CDJ come col CD. 2.66t57 (patch >= 190):
     * frenata e partenza VINYL con T_VSPEED (k = x * 256 del tempo del firmware). VINYL_VER: k 0x8000 = fermo. */
    if (g_app.cdj_ver >= 190) {
        static int last_k = -1;
        int normal = !quiet && (rs || (f >= 1.0 && !V.hand)), back = f < 0.0;
        int k = normal || quiet ? 0 : (int)((back ? -f : f) * 256.0 + 0.5);
        if (!normal && k <= 0) k = v_new() ? 0x8000 : 1;      /* 2.66t90: solo se non normale (prima anche k = 0 diventava
                                                                * 0x8000: DSP fermo in USB con la VINYL spenta, 213/215) */
        else if (back) k |= 0x4000;
        if (keep) k = 0xC000;
        if ((g_app.st.cuest & 2) && !quiet) k = 0;              /* cue in lancio: normale, la jog riprende dopo il salto. Da fermo resta muto: la patch 234 passa anche a DSP fermo */
        if (k != last_k && (k == 0 || (k & 0x3FFF) == 0 || ((k ^ last_k) & 0x4000) || now - V.sent >= 5)) {
            uint8_t b[2] = { (uint8_t)(k >> 8), (uint8_t)k };
            link_send(T_VSPEED, b, 2); last_k = k; V.sent = now;
        }
        vd_set_speed(1.0, 0);
    } else vd_set_speed(f, 0);
}
/* 2.66t125: chiamata da vd_poll fra un blocco pronto e il suo invio. 1 = VINYL acceso; go: velocita' del disco adesso. Mentre la riserva si riempie il ciclo
 * principale dura ~48 ms (4 blocchi): la jog veniva letta a gruppi e il disco andava a scatti */
int app_vinyl(int go)
{
    int on = g_app.vinyl && usb_mode() && v_rs();
    if (on && go) speed_poll(plat_ms());
    return on;
}
static void vinyl_con(int c)                               /* console: taratura del vinile (valori solo in RAM) */
{
    switch (c) {
    case 'V': V.log ^= 1; break;
    case 'z': V.cal = 1; V.cal_ticks = 0; plog("jog: fai un giro esatto in avanti e fermala\n"); return;
    case 'f': if (V.rate > 17) V.rate--; break;
    case 'F': if (V.rate < 48) V.rate++; break;
    case 'i': if (V.rel_ms > 50) V.rel_ms -= 25; break;
    case 'I': if (V.rel_ms < 1000) V.rel_ms += 25; break;
    case 'o': if (V.touch_n > 1) V.touch_n--; break;
    case 'O': if (V.touch_n < 20) V.touch_n++; break;
    }
    plog("vinile: rampa %u (%.0f ms 1x->0), tocco %u scatti in %u ms, rilascio %u ms, %u scatti/giro, log %s\n",
         V.rate, v_ramp_ms(V.rate), V.touch_n, V.touch_ms, V.rel_ms, V.tpr, V.log ? "si" : "no");
}

/* ---------------- pagina beat grid (beat display del CDJ-350) ----------------
 * La posizione e' quella dell'audio dato al DSP (g_app.st.lba): pitch, pausa, CUE, loop e jog si seguono da soli.
 * Riferimento: punto CUE del firmware (0x305FE0DC, e' anche il LOOP IN), letto solo quando cambiano tasti o stato, mai a
 * intervalli. Si manda solo se il disegno cambia, piu' un rinnovo (la patch lo spegne dopo 500 ms senza). */
static uint8_t ln_wait;                                        /* len_poll: aspetta il CUE del CDJ */
enum { BG_KEEP = 240, BG_MIN = 40, BG_LEAD_MS = 20, BG_HALF_MS = 7, BG_SEEK_MS = 120, BG_JOG_MS = 300, BG_CUE_ADDR = 0x305FE0DC };   /* LEAD: ritardo di STATE e display, in play; HALF: mezzo frame, da fermi un cue arrotondato al frame prima vale per il suo battito */
static struct { uint32_t cue, sig, ask; uint8_t left, wait; } BG;
static void bg_cue_poll(uint32_t now)
{
    const cdjstate_t *s = &g_app.st;
    uint32_t sig = s->keys[0] | s->keys[1] << 8 | s->keys[2] << 16 | (uint32_t)(s->pstate & 15) << 24 | (uint32_t)!!s->loop[0] << 28 | (uint32_t)!!s->loop[1] << 29;
    if (sig != BG.sig) { BG.sig = sig; BG.ask = now + 30; BG.left = 3; }   /* tre letture: subito, a salto finito, a CUE memorizzato */
    if (!BG.left || (int32_t)(now - BG.ask) < 0) return;
    BG.ask = now + (--BG.left == 2 ? 300 : 1000); BG.wait = 1; link_peek(BG_CUE_ADDR, 4);
}
static float bg_free(uint32_t ref, uint16_t bpm10)            /* senza griglia: battiti contati dal riferimento col BPM misurato */
{
    static uint32_t r0, l0; static float b0; static uint16_t bpm;
    if (ref != r0 || g_app.st.loop[0]) { r0 = l0 = ref; b0 = 0; bpm = bpm10; }
    float b = b0 + (float)(int32_t)(g_app.st.lba - l0) * bpm / 45000.f;
    if (bpm != bpm10) { b0 = b; l0 = g_app.st.lba; bpm = bpm10; }          /* BPM corretto in corsa: si prosegue da qui */
    return b;
}
static void bg_view(bgview_t *v, int t, uint32_t now)
{
    static uint32_t seek_ms, seek_lba; static uint8_t seek_beat, seek_back;
    const cdjstate_t *s = &g_app.st; const track_t *tr = &g_lib.tracks[t];
    int st = s->pstate, hand = g_app.vinyl && V.hand && !V.push, still = st == 5 || st == 6 || hand, grid = tr->rb && g_tinfo.nbeats;
    memset(v, 0, sizeof *v); v->cell = -1;
    v->sign = s->loop[0] ? 'L' : st == 6 || st == 7 ? 'C' : 0;
    v->tall = hand || (g_app.vinyl && now - V.jog_ms < BG_JOG_MS);
    if (st == 8) {                                            /* SEARCH: passo fisso, non legato al BPM */
        if (now - seek_ms >= BG_SEEK_MS) {
            if (s->lba != seek_lba) seek_back = s->lba < seek_lba;
            seek_ms = now; seek_lba = s->lba; seek_beat = (seek_beat + (seek_back ? 3 : 1)) & 3;
        }
        v->cell = (int8_t)(2 * seek_beat);
        return;
    }
    if (s->lba < tr->start || (tr->rb && (RB.track != t || g_tinfo.seq == RB.req_seq || g_tinfo.track != t))) return;   /* dati in arrivo */
    if (st == 6 && !grid) { bg_rule(v, 0.f, 1); return; }     /* fermo sul CUE: battito 1 */
    uint32_t a = tr->start + LBA_CDJ; int cue_ok = BG.cue >= a && BG.cue < a + tr->sectors;   /* BG.cue e' assoluto come lba */
    uint32_t ms = pos_ms(t) + (st == 5 || st == 6 ? BG_HALF_MS : BG_LEAD_MS);
    float b;
    if (grid) b = bg_bar(&g_tinfo, ms);                       /* il CUE cambiato o letto in ritardo spostava la battuta (2.66t121) */
    else {
        v->dash = !s->bpm && !s->loop[0];
        b = bg_free(cue_ok ? BG.cue : a, s->bpm ? s->bpm : 1300);   /* BPM ignoto: 130, come il 350 */
    }
    bg_rule(v, b, still);
    seek_beat = (uint8_t)(v->cell >> 1);
}
static void bg_tick(uint32_t now)
{
    static bgview_t last; static uint32_t sent;
    if (!bg_on || credit_on) return;
    if (g_app.usb_state != 2 || g_app.safe) { if (bg_on == 2) { bg_off(); bg_on = 1; } return; }   /* chiavetta tolta: display della patch (BUFFER, NO USB) */
    if (bg_on == 1) { bg_on = 3; BG.wait = 1; BG.ask = now; BG.left = 0; link_peek(BG_CUE_ADDR, 4); }   /* prima del disegno serve il CUE */
    if (bg_on == 3 && BG.wait && now - BG.ask < 100) return;
    bg_cue_poll(now);
    if (bg_on == 2 && now - sent < BG_MIN) return;
    bgview_t v; bg_view(&v, TP.track, now);
    if (bg_on == 2 && !memcmp(&v, &last, sizeof v) && now - sent < BG_KEEP) return;
    uint8_t p[131]; bg_draw(p, &v); link_send(T_DISPRAW, p, sizeof p);
    bg_on = 2; last = v; sent = now;
}

/* ---------------- tasti ---------------- */
static void key_event(int byte, uint8_t bit, int down, uint32_t now)
{
    int idx = byte * 8 + __builtin_ctz(bit);
    uint32_t held = down ? 0 : now - down_ms[idx];
    if (down) down_ms[idx] = now;
    if (down && byte == 0 && bit == B1_TEXT) { if (CT.on) CT.page = (uint8_t)((CT.page + 1) % TP_PAGES); else CT.on = 1; }
    if (down && byte == 0 && bit == B1_TIME) { if (usb_mode() && !CT.on) cp_time(now); CT.on = 0; }
    if (down && byte == 0 && bit == B1_TEXT) cp_close(0);      /* TEXT MODE: dalle pagine dei cue al testo */
    if (cdju_active()) return;
    midi_key(byte, bit, down);
    if (byte == 0 && bit == B1_TEXT) {                         /* TEXT MODE: lungo = cambio modo; breve al firmware (pagine) */
        return;
    }
    if (!usb_mode()) return;
    if (byte == 0 && bit == B1_RANGE && g_app.cdj_ver >= 182) {  /* TEMPO RANGE (patch 182) */
        if (down) inject(B1_RANGE, 0, 0);                     /* la patch 182 lo nasconde col MASTER TEMPO: lo ripassa l'RP */
        return;
    }
    if (byte == 0 && bit == B1_MT) {                           /* MASTER TEMPO: breve = al firmware, 1,5 s = VINYL */
        if (!down && held < 1500) inject(B1_MT, 0, 0);
        return;
    }
    if (byte == 1 && bit == B2_HOLD && down) {
        if (fx_on()) return;                                   /* con un effetto attivo HOLD e' dell'effetto */
        if (S.on) s_exit(); else s_enter(0);
        return;
    }
    if (byte == 2) {
        if (CP.on && down && !(CP.load && bit == B3_CUE)) {    /* vedi cp_tick; CUE ripremuto durante il caricamento: resta quello di prima */
            CP.load = bit == B3_CUE && (g_app.st.pstate == 5 || g_app.st.pstate == 6); CP.ld_ms = now;
        }
        if (bit == B3_FOM || bit == B3_FOP) {
            if (!down) return;
            int d = bit == B3_FOP ? 1 : -1;
            if (!S.on) s_enter(d);
            else {
                S.last_ms = now; S.disc += d;
                if (S.disc < 0) S.disc = 0;
                if (S.disc >= entries()) S.disc = entries() - 1;
                S.track = 0; S.scroll = -1; s_browse(); s_show_folder();
            }
            return;
        }
        if (S.on && (bit == B3_TRM || bit == B3_TRP) && down) {
            int n = s_ntracks();
            S.last_ms = now; S.track += bit == B3_TRP ? 1 : -1;
            if (S.track < 0) S.track = 0;
            if (n && S.track > n - 1) S.track = n - 1;
            S.scroll = -1; S.last_move = now; s_show(0);
            return;
        }
        if (bit == B3_PLAY && down && SQ.on) { vd_cue_stays(); SQ.on = 0; }   /* PLAY col CUE tenuto */
        if (bit == B3_CUE && !down && SQ.on) SQ.ms = plat_ms();    /* i 500 ms di sq_held contano da qui: dal lancio, dopo una tenuta lunga il brano sembrava gia' ripreso */
        if (S.on && bit == B3_CUE) {
            if (down) { S.cue_down = 1; S.cue_ms = now; S.forced = 0; }
            else { if (S.cue_down && !S.forced) s_confirm(); S.cue_down = 0; }
            return;
        }
        if (bit == B3_CUE && down && !CP.on && v_rest && !v_cue) { v_cue = 1; V.hand = 0; V.speed = 0.f; V.hand_ms = now - V_REST_MS; return; }   /* fermo subito, poi v_cue_tick */
        if (g_app.vinyl && bit == B3_PLAY && down && !CP.on) { vinyl_press(); return; }
    }
}
static uint32_t mt_down_ms; static uint8_t mt_long_done;
static void scan_tick(uint32_t now);
static uint32_t credit_t0, credit_next; static int credit_pos;
static void text_back(uint32_t now)                  /* display com'era: la ricerca, o tp_tick lo rilascia o rimette la pagina di testo */
{
    if (S.on) s_show(S.scroll < 0 ? 0 : S.scroll);
    else { TP.on = 1; TP.until = now; TP.txt[0] = 0; }
}
static void credit_tick(uint32_t now)
{
    static const char txt[] = "          MADE BY CASANOVA          ";   /* 10 spazi, testo, 10 spazi: entra da destra ed esce a sinistra */
    enum { STEPS = sizeof txt - 1 - 10 + 1, CREDIT_STEP_MS = 230 };   /* 27 passi x 230 ms */
    if (!credit_on) return;
    if (now - credit_t0 >= (uint32_t)STEPS * CREDIT_STEP_MS) {
        credit_on = 0;
        text_back(now);
        return;
    }
    if ((int32_t)(now - credit_next) < 0) return;
    char b[11]; memcpy(b, txt + credit_pos, 10); b[10] = 0; text_raw(b);
    credit_pos = credit_pos + 1 < STEPS ? credit_pos + 1 : STEPS - 1;
    credit_next = now + CREDIT_STEP_MS;
}
/* 2.66t127: schermata versioni del CDJ (RELOOP/EXIT tenuto ~10 s): al posto dei valori Pioneer la versione della patch e, con HOLD/RESET,
 * quella dell'RP; oltre 10 caratteri scorre in tondo. 0x3005D88E = 1 aperta, 0x3005D89E = seconda voce: lette solo da RELOOP tenuto 5 s alla
 * chiusura. */
#define VER_ADDR 0x3005D88Eu
static struct { uint8_t wait, sel; int pos; uint32_t ask, next; } VS;
static void ver_state(int on, int sel, uint32_t now)
{
    if (on && !ver_on) { cp_close(0); CT.on = 0; bg_off(); trk_off(); VS.sel = 0xFF; }
    if (on && sel != VS.sel) { VS.sel = (uint8_t)sel; VS.pos = 0; VS.next = now; }
    if (on == ver_on) return;
    ver_on = (uint8_t)on; if (usb_mode()) s_mask();
    if (!on && !credit_on) text_back(now);
}
static void ver_tick(uint32_t now)
{
    if (!ver_on && !((keys[1] & B2_RELOOP) && now - down_ms[8 + __builtin_ctz(B2_RELOOP)] >= 5000)) return;
    if (now - VS.ask >= 100) { VS.ask = now; VS.wait = 1; link_peek(VER_ADDR, 17); }
    if (!ver_on || credit_on || (int32_t)(now - VS.next) < 0) return;
    char t[24], b[11];
    int n = VS.sel ? snprintf(t, sizeof t, "RP Ver %.4s", FW_VERSION_STR) : snprintf(t, sizeof t, "CDJpatch Ver %u.%02u", g_app.cdj_ver / 100, g_app.cdj_ver % 100);
    if (n > 10) { memcpy(t + n, "   ", 4); n += 3; }           /* stacco tra la fine e il nuovo inizio */
    for (int i = 0; i < 10; i++) b[i] = n > 10 ? t[(VS.pos + i) % n] : i < n ? t[i] : ' ';
    b[10] = 0; text_raw(b);
    VS.next = now + (VS.pos ? 250 : 1000); VS.pos = n > 10 ? (VS.pos + 1) % n : 0;
}
#define JOGLED_VER 216
static uint8_t jog_classic;                       /* 2.66t93: LED della jog in USB, 0 = giro (predefinito), 1 = classici */
static void send_jogled(void) { link_send(T_JOGLED, &jog_classic, 1); }
/* 2.66t95: espulsione della chiavetta (EJECT lungo): 1 anello azzerato, 2 in pausa, 3 smontata. Finche' dura niente ALIVE
 * e niente richieste del lettore virtuale: con la patch >= 219 USBZ spegne anche il controllo del modo sicuro. */
static uint32_t usbx_ms; static uint8_t usbx_st;
static void usbx_go(uint8_t st, uint32_t now) { usbx_st = st; usbx_ms = now; }
static void usbx_start(uint32_t now)
{
    send_text("USB OUT"); TP.on = 1; TP.until = now + 1500; TP.txt[0] = 0;   /* poi NO USB (patch, dallo stato della chiavetta) */
    vd_drv(DRV_STOP, 0);                                       /* flusso fermo: dopo USBZ non arriva piu' audio */
    if (g_app.cdj_ver >= 218) cdr("USBZ");
    V.target = 0; V.hand = 0;
    usbx_go(1, now);
}
static void usbx_poll(uint32_t now)
{
    uint32_t dt = now - usbx_ms;
    if (usbx_st == 1 && dt >= 80) {                            /* anello gia' a zero dove legge il DSP: la pausa ripete silenzio */
        /* il lettore sta cercando (salto, hot cue): PLAY adesso non lo ferma, e a ricerca finita suonerebbe l'anello a zero */
        if (usb_mode() && (g_app.st.pstate == 2 || g_app.st.pstate == 8) && dt < 4000) return;
        if (usb_mode() && playing()) { inj_t_ = inj_h; inj_next = 0; inject(0, 0, B3_PLAY); inject_poll(now); }
        usbx_go(2, now);
    } else if (usbx_st == 2 && (!playing() || dt >= 1500)) {
        c1_send(C1_EJECT, 0, 0, 0, 0); usbx_go(3, now);
    } else if (usbx_st == 3 && dt >= 300) {
        if (g_app.cdj_ver >= 218) cdr("USBZ");
        usbx_st = 0;
    }
}
static void keys_tick(uint32_t now)
{
    if (frgt_rel && !(keys[0] & B1_TEXT)) {
        frgt_rel = 0; inj_t_ = inj_h; inj_next = 0; inject(0, 0, B3_PLAY); inject_poll(now); frgt_ms = now ? now : 1;
    }
    if (frgt_ms && now - frgt_ms >= 300) { frgt_ms = 0; cdr("FRGT"); }
    if (cdpre_ms && now - cdpre_ms >= 30) {    /* 2.66t67: stacco come la t64; con la patch >= 200 il display resta in TEXT ("CD MODE") fino a TMOD */ cdpre_ms = 0; cdr("CD!!"); cdout_ms = cdx_ms = now ? now : 1; }
    if (cdout_ms && now - cdout_ms >= 1000) {
        cdout_ms = 0;
        if (g_app.cdj_ver >= 200) cdr("TMOD");
        text_release(); send_mode(0);
    }   /* via "CD MODE": lo stato del CDJ */
    /* pressioni lunghe mentre il tasto e' ancora giu' */
    static uint8_t text_long_done, eject_done, time_long_done, acue_long_done, acue_undo;
    if (usb_mode() && (keys[0] & B1_AUTOCUE)) {                 /* 2.66t93: AUTO CUE lungo (1,5 s, solo USB): LED della jog giro/classici */
        if (!acue_long_done && now - down_ms[__builtin_ctz(B1_AUTOCUE)] >= 1500 && g_app.cdj_ver >= JOGLED_VER && !cdju_active()) {
            acue_long_done = 1; jog_classic ^= 1; send_jogled();
            acue_undo = 1;                                     /* la pressione ha gia' cambiato l'AUTO CUE: al rilascio torna com'era */
            send_text(jog_classic ? "JOG FIXED" : "JOG ROTATE"); TP.on = 1; TP.until = now + 1500; TP.txt[0] = 0;
        }
    } else { acue_long_done = 0; if (acue_undo && !(keys[0] & B1_AUTOCUE)) { acue_undo = 0; inject(B1_AUTOCUE, 0, 0); } }
    if (keys[0] & B1_TIME) {                                   /* TIME MODE lungo (1 s), solo in modo CD: modo MIDI */
        if (!time_long_done && now - down_ms[__builtin_ctz(B1_TIME)] >= 1000 && !cdju_active()) {
            time_long_done = 1; if (!usb_mode()) midi_set(!midi_on());   /* la scritta: midi_show */
        }
    } else time_long_done = 0;
    if (keys[0] & B1_TEXT) {
        if (!text_long_done && now - down_ms[__builtin_ctz(B1_TEXT)] >= 1000 && !cdju_active() && !keys[1]) {   /* con JET: aggiornamento */
            text_long_done = 1; text_long(now);
        }
    } else text_long_done = 0;
    if (cd_pend && (!playing() || now - cd_pend > 1500)) { cd_pend = 0; send_mode(0); S.on = 0; }
    {   /* 2.66t91: JET, ZIP o WAH tenuto 2 s (modo CD e USB): "MADE BY CASANOVA" scorre una volta (~6 s), poi il display torna com'era */
        static uint8_t credit_done;
        uint8_t fx = keys[1] & (B2_JET | B2_ZIP | B2_WAH), hit = 0;
        for (uint8_t b = fx; b; b &= (uint8_t)(b - 1)) if (now - down_ms[8 + __builtin_ctz(b)] >= 2000) hit = 1;
        if (!fx) credit_done = 0;
        else if (hit && !credit_done && !credit_on && !cdju_active() && !(keys[0] & B1_TEXT)) { credit_done = 1; credit_on = 1; credit_t0 = credit_next = now; credit_pos = 0; }
    }
    if (usb_mode() && (keys[0] & B1_EJECT)) {
        if (!eject_done && now - down_ms[__builtin_ctz(B1_EJECT)] >= 1500) {   /* 2.66t105: 1,5 s (prima 2) */
            eject_done = 1;
            if (g_app.usb_state && !usbx_st) usbx_start(now);
        }
    } else eject_done = 0;
    usbx_poll(now);
    if (usb_mode() && (keys[0] & B1_MT)) {
        if (!mt_long_done && now - down_ms[__builtin_ctz(B1_MT)] >= 1500) {
            mt_long_done = 1; g_app.vinyl ^= 1; v_init(); s_mask();
            send_text(g_app.vinyl ? "VINYL ON" : "VINYL OFF"); TP.on = 1; TP.until = now + 1500; TP.txt[0] = 0;
            down_ms[__builtin_ctz(B1_MT)] = now - 100000;      /* il rilascio non e' una pressione breve */
        }
    } else mt_long_done = 0;
    (void)mt_down_ms;
}

static uint32_t n_jog; static uint8_t last_jog[6];
static void on_panel(const uint8_t *p, uint16_t n)
{
    if (n < 6) return;
    uint32_t now = plat_ms();
    uint8_t ty = p[0] & 0x1F;
    if (ty != 0x15 && ty != 0x17) {                            /* jog: contatore e ultimo pacchetto per la diagnosi */
        n_jog++; memcpy(last_jog, p, 6);
        if (g_app.verbose) plog("JOG %02x %02x %02x %02x %02x %02x%s\n", p[0], p[1], p[2], p[3], p[4], p[5], S.on ? "" : " (fuori ricerca)");
    }
    if (ty == 0x15) {
        for (int b = 0; b < 3; b++) {
            uint8_t ch = (uint8_t)(keys[b] ^ p[1 + b]);
            for (int i = 0; i < 8; i++) if (ch & (1u << i)) key_event(b, (uint8_t)(1u << i), (p[1 + b] >> i) & 1, now);
            keys[b] = p[1 + b];
        }
    } else if (ty == 0x16 && !(p[1] & 0x80)) v_jog_stop();
    else if (ty == 0x16 && p[2]) {
        midi_jog((p[1] & 0x40) ? 1 : -1, p[2]);
        if (S.on) s_jog((p[1] & 0x40) ? 1 : -1, p[2], p[3]);
        else if (CP.on) cp_jog((p[1] & 0x40) ? 1 : -1, p[2], p[3], now);
        else if (g_app.vinyl && usb_mode() && g_app.cdj_ver >= VINYL_VER) v_jog((p[1] & 0x40) ? 1 : -1, p[2], p[3], now);
    }
}

static void on_state(const uint8_t *p, uint16_t n)
{
    if (n < 27) return;
    cdjstate_t *s = &g_app.st;
    if (g_app.verbose && s->valid && p[0] != s->pstate)   /* 2.66t73: cambi di stato del CDJ nel log */
        plog("stato CDJ %u -> %u, lba %lu\n", s->pstate, p[0], (unsigned long)rd32be(p + 7));
    s->pstate = p[0]; s->data_mode = p[1]; s->mt = p[2];
    s->range = rd16be(p + 3); s->slider = rd16be(p + 5); s->lba = rd32be(p + 7);
    memcpy(s->keys, p + 11, 3); memcpy(s->leds, p + 14, 6); memcpy(s->fx, p + 20, 4); memcpy(s->loop, p + 24, 3);
    if (n >= 34) { s->bpm = rd16be(p + 30); s->bpm_shown = rd16be(p + 32); }
    if (n >= 37) {
        if (p[35] != s->cuest || ((p[35] & 1) && p[36] != s->cuesel)) plog("cue: stato %02x, scelto %u, lettore %u\n", p[35], p[36] + 1, p[0]);
        if ((p[35] & 2) && CP.load) CP.load = 2;               /* 2.66t123: lancio piu' corto di un giro del ciclo: cp_tick non lo vedeva e la pagina restava aperta */
        s->cuest = p[35]; s->cuesel = p[36];
    }
    uint32_t sq = vd_wait(), at = s->lba - LBA_CDJ;            /* settori del cue che restano davvero: pitch bend, passaggio visto tardi */
    if (sq && (s->cuest & 2) && at - cp_ret_g < cp_span()) vd_sooner(sq_at(sq > at ? sq - at : 0, plat_ms()));
    s->valid = 1; s->n++;          /* pitch nel DSP del CDJ (patch >= 182): lo slider non serve all'RP, niente taratura */
    midi_range(s->range);
}

/* ---------------- aggiornamento del CDJ (§21) ---------------- */
static int hex_stick_read(uint32_t off, uint8_t *buf, uint32_t n)
{
    uint32_t done = 0;
    while (done < n) {
        uint32_t m = n - done > sizeof g_hexbuf ? sizeof g_hexbuf : n - done;
        uint32_t s0 = g_lib.hex_seq;
        if (!c1_send(C1_HEXREAD, 0, off + done, m, 0)) return -1;
        uint32_t t0 = plat_ms();
        while (g_lib.hex_seq == s0) if (plat_ms() - t0 > 3000) return -1;
        if (g_lib.hex_got <= 0) return done ? (int)done : -1;
        memcpy(buf + done, g_hexbuf, (size_t)g_lib.hex_got);
        done += (uint32_t)g_lib.hex_got;
        if ((uint32_t)g_lib.hex_got < m) break;
    }
    return (int)done;
}
static int hex_embedded_read(uint32_t off, uint8_t *buf, uint32_t n)
{
    uint32_t size = (uint32_t)(cdj_hex_end - cdj_hex);
    if (off >= size) return 0;
    if (n > size - off) n = size - off;
    memcpy(buf, cdj_hex + off, n);
    return (int)n;
}
static void upd_send(uint8_t type, const uint8_t *p, uint16_t n) { link_send(type, p, n); }
static void upd_source(void)
{
    if (g_lib.mount == MNT_READY && g_lib.hex_size) cdju_file(hex_stick_read, g_lib.hex_size);
    else cdju_file(hex_embedded_read, (uint32_t)(cdj_hex_end - cdj_hex));
}

/* ---------------- frame dal CDJ ---------------- */
static int read_ctr(uint32_t *c)
{
    for (int k = 0; k < 3; k++) {
        uint32_t s0 = peek_seq; link_peek(0x307F0060u, 32);
        uint32_t t0 = plat_ms();
        while (peek_seq == s0 && plat_ms() - t0 < 200) link_poll();
        if (peek_seq != s0) { for (int i = 0; i < 8; i++) c[i] = rd32be(peek_buf + 4 * i); return 1; }
    }
    return 0;
}
/* prova di velocita' (come 'w' del firmware di collaudo): blocchi PCM di fila per 2 s a 1,8432 Mbaud */
static int peek_wait(uint32_t a, uint8_t n)
{
    uint32_t s0 = peek_seq; link_peek(a, n);
    uint32_t t0 = plat_ms();
    while ((peek_seq == s0 || peek_at != a) && plat_ms() - t0 < 300) link_poll();
    return peek_seq != s0 && peek_at == a;
}
/* 'a': campioni dell'anello audio dove legge il DSP (da74), per capire il formato (CD vero) o cosa arriva (USB) */
static void dump_audio(void)
{
    int v = g_app.verbose; g_app.verbose = 0;
    if (!peek_wait(0x3005DA74u, 4)) { plog("nessuna risposta\n"); g_app.verbose = v; return; }
    uint32_t rd = rd32be(peek_buf), a = 0x30065A28u + ((rd + 2) % 2400) * 2352u;
    for (int part = 0; part < 2; part++) {
        uint32_t aa = a + (uint32_t)part * 1176u;
        if (!peek_wait(aa, 48)) { plog("nessuna risposta\n"); break; }
        plog("anello %lu +%u:", (unsigned long)((rd + 2) % 2400), part * 1176u);
        for (int i = 0; i < 48; i++) plog(" %02x", peek_buf[i]);
        plog("\n  LE:"); for (int i = 0; i < 48; i += 2) plog(" %6d", (int16_t)(peek_buf[i] | peek_buf[i + 1] << 8));
        plog("\n  BE:"); for (int i = 0; i < 48; i += 2) plog(" %6d", (int16_t)(peek_buf[i] << 8 | peek_buf[i + 1]));
        plog("\n");
    }
    g_app.verbose = v;
}
typedef struct { uint32_t a; uint8_t n; const char *l; } dump_t;
static void dump_regs(const dump_t *R, unsigned nr)
{
    int v = g_app.verbose; g_app.verbose = 0;
    for (unsigned k = 0; k < nr; k++) {
        uint32_t s0 = peek_seq; link_peek(R[k].a, R[k].n);
        uint32_t t0 = plat_ms();
        while (peek_seq == s0 && plat_ms() - t0 < 300) link_poll();
        if (peek_seq == s0) { plog("%s: nessuna risposta\n", R[k].l); continue; }
        plog("%s %08lx:", R[k].l, (unsigned long)R[k].a);
        for (int i = 0; i < R[k].n; i++) plog(" %02x", peek_buf[i]);
        plog("\n");
    }
    g_app.verbose = v;
}
static void dump_safe(void)                                    /* modo sicuro: stato, testo calcolato e mostrato, anello */
{
    static const dump_t R[] = { { 0x307F0B80u, 32, "safe" }, { 0x305D16ACu, 12, "display" }, { 0x3005DA68u, 16, "ring" }, { 0x3005DA88u, 4, "pos" } };
    dump_regs(R, sizeof R / sizeof *R);
}
static void dump_cue(void)                                     /* multicue: lista, selezione, caricamento, tasti */
{
    static const dump_t R[] = { { 0x307F0C40u, 48, "cue" }, { 0x307F0C70u, 48, "cue tasti" }, { 0x307F0CA0u, 32, "cue pos" }, { 0x307F0D20u, 16, "cue auto" },
        { 0x3005D83Fu, 1, "traccia" }, { 0x3005D81Cu, 4, "main" } };
    dump_regs(R, sizeof R / sizeof *R);
}
static void dump_state(void)
{
    static const dump_t R[] = {
        { 0x3005D7D0u, 36, "servo" }, { 0x305C8E88u, 40, "errlog" }, { 0x3005D880u, 16, "d880" }, { 0x3005D81Cu, 4, "main" }, { 0x3005DA38u, 4, "traccia" },
        { 0x3005DA68u, 16, "ring" }, { 0x3005DB50u, 16, "db50" }, { 0x305D1260u, 16, "Q" },
        { 0x307F3800u, 64, "VM" }, { 0x307F3840u, 64, "VM2" }, { 0x307F3880u, 32, "VMcnt" }, { 0x307F38B0u, 64, "VMmiss" }, { 0x30713000u, 64, "LBA0" }, { 0x30713040u, 64, "LBA1" },
        { 0x3005D9C0u, 48, "d9c0" }, { 0x3005DA20u, 16, "da20" }, { 0x3005D800u, 16, "d800" }, { 0x800000B0u, 24, "dsp" },
        { 0x305FDE80u, 16, "de80" }, { 0x305FE0F0u, 8, "e0f0" }, { 0x305D1550u, 16, "d155" }, { 0x30713080u, 64, "LBA2" }, { 0x307130C0u, 64, "LBA3" }, { 0x3005DA68u, 16, "ring2" }, { 0x305D1620u, 16, "Qdec" }, { 0x800000C0u, 8, "GPI" }, { 0x3005DB10u, 16, "db10" }, { 0x40000300u, 32, "DMA0" }, { 0x40000340u, 32, "DMA1" }, { 0x307F0060u, 4, "ms" }, { 0x4000000Cu, 4, "MPARK" }, { 0x400003C0u, 16, "DMA3" }, { 0x3005D820u, 8, "d820" }, { 0x305C8EC0u, 16, "ec6" }, { 0x30713C2Cu, 32, "zvar" }, { 0x305D1740u, 4, "dspv" }, { 0x30713C78u, 8, "zvk" } };
    dump_regs(R, sizeof R / sizeof *R);
}
static void speed_test(void)
{
    if (usb_mode() || g_vd.streaming) { plog("prova della linea: solo col CDJ in modo CD\n"); return; }   /* usa il buffer dei blocchi */
    if (!g_app.acked || g_app.cdj_ver < 120) { plog("serve il CDJ collegato con la patch v1.20 o successiva\n"); return; }
    uint8_t was = link_div();
    if (was != 1 && !link_set_speed(1, 1)) { plog("il CDJ non passa a 1,8432 Mbaud\n"); return; }
    uint32_t c0[8], c1[8];
    if (!read_ctr(c0)) { plog("contatori del CDJ non letti\n"); return; }
    uint8_t *pay = vd_scratch();
    for (int j = 0; j < 2358; j++) pay[j] = (uint8_t)(j * 7);
    uint32_t sent = 0, t0 = plat_ms();
    while (plat_ms() - t0 < 2000) { pay[0] = (uint8_t)sent; pay[1] = (uint8_t)(sent >> 8); link_send(T_PCM, pay, 2358); sent++; }
    uint32_t dt = plat_ms() - t0;
    uint32_t w0 = plat_ms(); while (plat_ms() - w0 < 100) link_poll();
    if (!read_ctr(c1)) { plog("%lu inviati, poi il CDJ non risponde\n", (unsigned long)sent); return; }
    uint32_t ok = c1[4] - c0[4], bad = c1[2] - c0[2], err = c1[7] - c0[7];
    plog("1843200: %lu inviati, %lu ricevuti, %lu CRC errati, %lu errori UART, %lu KB/s (servono 177), linea %lu%%\n",
         (unsigned long)sent, (unsigned long)ok, (unsigned long)bad, (unsigned long)err, (unsigned long)(ok * 2352u / dt),
         (unsigned long)((uint64_t)sent * 2364u * 1000u / dt * 100u / 184320u));
    if (was == 16 && !(usb_mode() && g_vd.loaded)) link_set_speed(16, 0);
}
/* 2.66t77: traccia leggera della VM per 15 s dopo un PLAY (DRV 1) e 90 s in pausa (DRV 2), con i dettagli: ogni 250 ms VL, attesa del seek,
 * FIFO (VWSEQ/VRSEQ e lba del blocco in testa) e db50. Due-tre peek brevi: l'RP non si ferma come con `d`. */
static uint32_t vtr_until, vtr_next;
static void vm_trace(uint32_t now)
{
    if (!vtr_until || (int32_t)(now - vtr_next) < 0) return;
    if (g_app.st.pstate == 3 && rs_left() < 200) { vtr_next = now + 100; if ((int32_t)(now - vtr_until) >= 0) vtr_until = 0; return; }   /* a scorta bassa la linea serve al brano: le letture tolgono ~5 blocchi/s */
    if ((int32_t)(now - vtr_until) >= 0) { vtr_until = 0; return; }
    vtr_next = now + (g_app.st.pstate == 3 ? 500 : 250);   /* 2.66t123: in play piu' rada, ogni lettura ferma l'invio */
    uint8_t vm[60], d50[4] = { 0 }; uint32_t hl = 0, d10 = 0, vpa = 0, vskf = 0; uint8_t mn = 0, sv = 0;
    if (!peek_wait(0x307F3800u, 60)) return;
    memcpy(vm, peek_buf, 60);
    uint32_t vl = rd32be(vm + 0x10), ws = rd32be(vm + 0x1C), rs = rd32be(vm + 0x20), wt = rd32be(vm + 0x28), wl = rd32be(vm + 0x2C);
    uint32_t vpb = rd32be(vm + 0x34), vph = rd32be(vm + 0x38);
    if (peek_wait(0x30713000u + (rs & 255) * 4u, 4)) hl = rd32be(peek_buf);
    if (peek_wait(0x3005DB50u, 4)) memcpy(d50, peek_buf, 4);
    if (peek_wait(0x3005DB10u, 4)) d10 = rd32be(peek_buf);
    if (peek_wait(0x307F3868u, 12)) { vskf = rd32be(peek_buf); vpa = rd32be(peek_buf + 8); }
    if (peek_wait(0x3005D81Cu, 1)) mn = peek_buf[0];
    if (peek_wait(0x3005D7D8u, 1)) sv = peek_buf[0];
    uint32_t wr = 0, rd = 0, prog = 0, bs = 0, bv = 0; uint8_t win[2] = { 0 };   /* 2.66t122: chi sposta la scrittura in pausa (da68, da74, da4c, BCR atteso e ombra, finestra) */
    if (peek_wait(0x3005DA4Cu, 44)) { prog = rd32be(peek_buf) >> 16; wr = rd32be(peek_buf + 28); rd = rd32be(peek_buf + 40); }
    if (peek_wait(0x306794B8u, 4)) bs = rd32be(peek_buf);
    if (peek_wait(0x307F384Cu, 4)) bv = rd32be(peek_buf);
    if (peek_wait(0x3066F95Eu, 2)) memcpy(win, peek_buf, 2);
    plog("TW ms %lu scrive %lu legge %lu fatti %lu finestra %u BCR %lu ombra %lu\n", (unsigned long)now, (unsigned long)wr, (unsigned long)rd, (unsigned long)prog, win[0] << 8 | win[1], (unsigned long)bs, (unsigned long)bv);
    plog("TR VL %lu attesa %lu (lba %lu) FIFO %lu (testa %ld) db50 %02x %02x db10 %lu main %u servo %u pausa %lu skf %lu VPH %lu VPB %lu\n",
         (unsigned long)vl, (unsigned long)wt, (unsigned long)wl, (unsigned long)(ws - rs), (long)(int32_t)hl, d50[0], d50[2],
         (unsigned long)d10, mn, sv, (unsigned long)vpa, (unsigned long)vskf, (unsigned long)vph, (unsigned long)vpb);
}
static uint32_t resume_aligned;
void app_frame(uint8_t t, const uint8_t *p, uint16_t n)
{
    uint32_t now = plat_ms();
    if (rx_ms && now - rx_ms > rx_gap) rx_gap = now - rx_ms;
    rx_ms = now;
    switch (t) {
    case T_HELLO:
        g_app.n_hello++; g_app.hello_seen = 1;
        g_app.cdj_ver = n >= 3 ? rd16le(p + 1) : 0; g_vd_zok = g_app.cdj_ver >= 187;   /* compressione (pcmz.c) */
        g_vd.pre_ok = g_app.cdj_ver >= PRE_VER; g_vd.pre_back = g_app.cdj_ver >= SQ_VER ? PRE_BACK_238 : PRE_BACK_237;
        if (n < 4 || !(p[3] & 1)) { g_vd.pre_x = 0xFFFFFFFFu; memset(g_vd.pre_slot, 0xFF, sizeof g_vd.pre_slot); memset(g_vd.pre_n, 0, sizeof g_vd.pre_n); }   /* CDJ riacceso (modo CD): posti vuoti. 2.66t111: non a
                                                                * ogni HELLO (uno ogni 5 s), i cue si rimandavano di continuo, anche subito dopo il salto */
        if (n >= 4) { g_app.cdj_mode = p[3] & 1; g_app.safe = (p[3] >> 6) & 1; g_app.armed = (p[3] >> 7) & 1; }
        if (cdju_active()) break;
        send_ack(); g_app.acked = 1;
        if (g_app.armed) upd_source();
        cdju_hello(n >= 4 ? p[3] : 0, now);
        if (usb_mode()) { cur_mask = 0xFF; s_mask(); }
        else if (!g_app.armed) send_mask(0);                /* 2.66t84: modo CD, nessun tasto nascosto (la maschera resta nel CDJ) */
        break;
    case T_PANEL: g_app.n_panel++; cdju_panel(p, now); on_panel(p, n); break;
    case T_STATE: g_app.n_state++; on_state(p, n); break;
    case T_DRV: if (n >= 5) { if (g_app.verbose) plog("DRV op %u arg %lu (streaming %u, loaded %u)\n", p[0], (unsigned long)rd32le(p + 1), g_vd.streaming, g_vd.loaded); { static uint8_t prev_op; g_vd.fast = p[0] == DRV_SEEK && prev_op == DRV_SEEK && g_app.st.pstate == 8; prev_op = p[0]; }   /* 2.66t81: passi del SEARCH (dopo un PLAY il salto e' esatto) */
        if (p[0] == DRV_SEEK) { L.sk = rd32le(p + 1) + 1; if (RS.st && !g_vd.loaded) RS.sk = L.sk; if (n < 7 || (p[5] & 0x7F) != 1) cp_seek(L.sk - 1); if (TK.n && !L.active && vd_track_of(L.sk - 1 + 80) != TK.n - 1) trk_off(); }
        if (!usbx_st) { if (p[0] == DRV_SEEK) cp_drv(L.sk - 1, n >= 7 ? p + 5 : 0, now); else if (!HS.on || p[0] != DRV_PLAY) { HS.on &= p[0] == DRV_PAUSE; vd_drv(p[0], rd32le(p + 1)); } }   /* non durante l'espulsione */
        g_vd.fast = 0; if (g_app.verbose && (p[0] == 1 || p[0] == 2)) { vtr_until = now + (p[0] == 1 ? 15000 : 90000); vtr_next = now; } } break;
    case T_RING: vd_ring(p, n); if (g_app.verbose) { static uint32_t lr; if (now - lr >= 1000) {
            static uint32_t lw, lb, lp, li, ln, lm; uint32_t el = now - lr, b = link_tx_bytes(0), pb = link_tx_bytes(1), i = link_idle_ms(0), nd = link_idle_ms(1), mg = link_spare_ms(), gp[4]; lr = now; link_gaps(gp); if (!gp[0]) gp[0] = 1;
            plog("RING free %u fill %u seq %u streaming %u attesa credito %lu ms, linea %lu B/s (PCM %lu), ferma %lu ms (senza dati %lu), margine %lu ms, buco %lu us max %lu, prep %lu us\n", g_vd.cdj_free, g_vd.cdj_fill, g_vd.seq,
                 g_vd.streaming, (unsigned long)(g_link_wait_ms() - lw), (unsigned long)((b - lb) * 1000ull / el), (unsigned long)((pb - lp) * 1000ull / el),
                 (unsigned long)(i - li), (unsigned long)(nd - ln), (unsigned long)(mg - lm), (unsigned long)(gp[1] / gp[0]), (unsigned long)gp[2], (unsigned long)(gp[3] / gp[0]));
            lw = g_link_wait_ms(); lb = b; lp = pb; li = i; ln = nd; lm = mg; } } break;
    case T_UPD_STAT: cdju_stat(p, n, now); break;
    case T_PONG: g_app.n_pong++; break;
    case T_RESUME:                                             /* RP riavviato (nessuna posizione): riparte da quella del CDJ */
        if (n >= 17 && !HS.on && !RS.st && g_vd.loaded && !g_vd.streaming && p[4] == g_lib.ntracks && !resume_aligned) {
            uint32_t next = rd32le(p + 11);
            vd_seek(next); resume_aligned = now;
            plog("RESUME: riparto da lba %lu\n", (unsigned long)next);
        }
        break;
    case T_PEEKR:
        if (VS.wait && n == 21 && rd32be(p) == VER_ADDR) { VS.wait = 0; ver_state(p[4] == 1, p[20] != 0, plat_ms()); break; }
        if (n == 8 && rd32be(p) == BG_CUE_ADDR) { BG.cue = rd32be(p + 4); BG.wait = ln_wait = 0; break; }   /* chiesto dalla beat grid o da len_poll: vale per tutti e due */
        if (TK.wait && n == 6 && rd32be(p) == TK_ADDR) { TK.wait = 0; TK.ok = p[4] == 0 && p[5] == TK.n; break; }
        if (n == 6 && rd32be(p) == CDS_ADDR) {
            if (!CDS.ok && CDS.t0 && !p[4] && p[5] == 0xFF) { CDS.ok = 1; plog("CD nel lettore fermo (%lu ms)\n", (unsigned long)(now - CDS.t0)); }
            break;
        }
        if (n >= 4 && n - 4 <= (int)sizeof peek_buf) { memcpy(peek_buf, p + 4, n - 4); peek_at = rd32be(p); peek_seq++; }
        if (n >= 4 && g_app.verbose) { plog("PEEK %08lx:", (unsigned long)rd32be(p)); for (int i = 4; i < n; i++) plog(" %02x", p[i]); plog("\n"); }
        break;
    case T_CRASH: plog("!!! CRASH DEL CDJ: vettore %u\n", n ? p[0] : 0); break;
    case T_DBG: case T_HB: break;
    default: break;
    }
}

/* ---------------- ciclo ---------------- */
static uint32_t last_lib_seq, last_disc_seq, t100, t1s, t2s;
static uint8_t  last_mode;
static uint32_t hist_ms, hist_idle; static int hist_track = -1; static uint8_t hist_done;
static int16_t hist_q[8]; static uint8_t hist_n;          /* brani da scrivere nella cronologia, a lettore fermo */

static uint8_t alive_on;                                       /* c'e' (stato) un disco in uso: si manda ALIVE */
static void rs_note(void)                                      /* disco in uso (chiamata quando si carica) */
{
    const char *n = disc_name(g_lib.disc);
    RS.disc = g_lib.disc; RS.ntracks = g_lib.ntracks; RS.leadout = g_lib.leadout;
    strncpy(RS.name, n ? n : "", sizeof RS.name - 1); RS.name[sizeof RS.name - 1] = 0;
}
static int32_t rs_left(void) { return (int32_t)(g_vd.next_lba + LBA_CDJ - g_app.st.lba); }   /* settori mandati e non ancora suonati */
static void rs_poll(void)
{
    if (!RS.st) return;
    if (L.active) { RS.st = RS.end = 0; return; }              /* l'utente ha scelto una traccia */
    if (!usb_mode() || (RS.st == 4 && !playing())) {           /* chiavetta nuova come sempre; la memoria di quella di prima si butta */
        if (usb_mode() && RS.end == 1 && g_app.cdj_ver >= 219) cdr("USBZ");
        RS.st = RS.end = 0; disc_req = -1; return;
    }
    if (RS.end == 1 && playing()) RS.end = 0;                  /* di nuovo in play dalla memoria */
    if (!playing() && !RS.end && RS.st != 5) {
        RS.end = rs_left() < RS_END ? 2 : 1;
        plog("ripresa: %s a lba %lu (mandati fino a %lu), aspetto la chiavetta\n", RS.end == 2 ? "memoria finita" : "pausa",
             (unsigned long)g_app.st.lba, (unsigned long)g_vd.next_lba);
    }
    if (RS.st == 1 && g_lib.mount == MNT_READY && !g_lib.scanning && g_lib.ndiscs) {
        const char *n = RS.disc < g_lib.ndiscs ? disc_name(RS.disc) : 0;
        if (!n || strncmp(n, RS.name, sizeof RS.name - 1)) { plog("ripresa: chiavetta diversa\n"); RS.st = 4; return; }
        ask_disc(RS.disc); RS.st = 2;
    } else if (RS.st == 3 && (g_vd.blocks != RS.blocks || (RS.end == 1 && plat_ms() - RS.t0 > 1500))) {   /* in pausa a memoria piena non parte nessun blocco */
         plog("ripresa: blocchi di nuovo in linea, memoria %u\n", g_vd.cdj_fill); disc_req = RS.disc; RS.t0 = plat_ms(); RS.st = RS.end == 2 ? 5 : 0; }
    else if (RS.st == 5 && (g_vd.blocks - RS.blocks >= RS_PLAY_BLK || plat_ms() - RS.t0 > 2000)) {
        plog("ripresa: PLAY dopo %lu blocchi\n", (unsigned long)(g_vd.blocks - RS.blocks));
        if (!playing()) inject(0, 0, B3_PLAY);
        RS.st = 0;
    }
    if (!RS.st) RS.end = 0;
}
static void rs_disc(void)                                      /* disco pronto con la ripresa in corso */
{
    if (g_lib.ntracks != RS.ntracks || g_lib.leadout != RS.leadout) { plog("ripresa: disco diverso\n"); RS.st = 4; return; }
    g_vd.loaded = 1; RS.blocks = g_vd.blocks; RS.t0 = plat_ms(); RS.st = 3;
    if (RS.sk) vd_seek(RS.sk - 1); else vd_resume();
    plog("ripresa: da lba %lu, memoria %u\n", (unsigned long)g_vd.next_lba, g_vd.cdj_fill);
}
static void usb_state_poll(void)
{
    uint8_t us = 0, er = 0;
    switch (g_lib.mount) {
    case MNT_NONE: us = 0; break;
    case MNT_MOUNTING: us = 1; break;
    case MNT_READY: us = g_lib.scanning ? 1 : 2; break;
    case MNT_ERROR: us = 3; er = g_lib.merr; break;
    }
    if (us != g_app.usb_state || er != g_app.usb_err) {
        g_app.usb_state = us; g_app.usb_err = er;
        if (g_app.acked && !cdju_active()) send_ack();
        upd_source();
        if (us == 0 && g_vd.loaded && usb_mode() && g_app.st.pstate >= 3 && !usbx_st && !L.active) { RS.st = 1; RS.end = !playing(); RS.sk = 0; }
        else if (us == 0 && RS.st) RS.st = 1;                  /* tolta di nuovo durante la ripresa */
        if (us != 2) { if (us == 0 || !RS.st) g_vd.loaded = 0; g_vd.streaming = 0; L.active = 0; if (S.on) s_exit(); RB.track = -1; }
    }
}

/* Durata di un MP3 VBR che non la dice (g_lib.len): si corregge a scansione finita, con niente in corso e se CUE e loop del CDJ non stanno sulle tracce che si
 * spostano. La TOC corretta va tre volte: se si perdesse, dalla traccia dopo CDJ e RP non sarebbero d'accordo */
#define LEN_VER 238
static struct { uint32_t ask, rep, seq; uint8_t n; uint32_t top; } LN;
static void len_poll(uint32_t now)
{
    if (LN.seq != g_lib.disc_seq) { LN.seq = g_lib.disc_seq; LN.n = 0; LN.ask = LN.top = 0; }
    if (g_app.st.loop[0] && g_app.st.lba > LN.top) LN.top = g_app.st.lba;
    if (LN.n && !L.active && (int32_t)(now - LN.rep) >= 0) { LN.n--; LN.rep = now + 500; vd_toc(1); }
    int k = 0; while (k < LEN_N && !(g_lib.len[k].ok == 1 && g_lib.len[k].seq == g_lib.disc_seq)) k++;
    if (k == LEN_N || g_app.cdj_ver < LEN_VER || !g_vd.loaded || L.active || RS.st || g_app.safe || (g_app.st.cuest & 2) || vd_wait() || sq_held()) return;
    if (!LN.ask) { LN.ask = now | 1; ln_wait = 1; link_peek(BG_CUE_ADDR, 4); return; }
    if (ln_wait) { if (now - LN.ask > 500) LN.ask = 0; return; }
    int t = g_lib.len[k].trk; const track_t *tr = &g_lib.tracks[t];
    uint32_t e = tr->start + (uint32_t)((uint64_t)g_lib.len[k].frames * 75 / tr->rate), old = tr->start + tr->sectors; if (old < e) e = old;
    LN.ask = 0;
    if (BG.cue >= e + LBA_CDJ || LN.top >= e + LBA_CDJ || (int)RB.track > t) return;
    if (vd_fix_len(t, g_lib.len[k].frames)) {
        g_lib.len[k].ok = 2; rs_note(); CQ.track = -1; if (old != tr->start + tr->sectors) { LN.n = 2; LN.rep = now + 500; }
        plog("traccia %d: durata vera %lu settori (stimata %lu)\n", t + 1, (unsigned long)tr->sectors, (unsigned long)(old - tr->start));
    }
}
/* bit 1 e 2: numeri stimati (en_due), mandato anche da vd_poll appena cambiano. Bit 2 solo col bit 1 */
void app_alive(void)
{
    if (alive_on && usb_mode() && !usbx_st && g_vd.cdj_ring_seen && (!RS.end || (RS.end == 1 && !RS.sk && rs_left() >= RS_END))) { uint8_t f = (RS.st == 0) | g_vd.est << 1 | (g_vd.est & g_vd.num) << 2; link_send(T_ALIVE, &f, 1); }
}
static uint32_t usb_txt, app_loops, upd_at;
static uint8_t ring_still;                                /* console J: anello della jog fermo (prova degli scatti) */              /* upd_at: aggiornamento del CDJ rimandato (modo CD) */
uint32_t pump_us_max;
void app_poll(void)
{
    app_loops++;
    uint32_t now = plat_ms();
    if (rx_ms && now - rx_ms > 400 && !cdju_active() && !(cdx_ms && now - cdx_ms < 5000)) {   /* CDJ spento (pacchetti ogni ~20 ms): si riparte da zero.
                                                         * 2.66t68: non nei 5 s dopo CDOUT (l'init del lettore ferma il CDJ per un po') */
        plog("CDJ spento: riavvio dell'RP\n"); plat_reboot();
    }
    if (upd_at && (int32_t)(now - upd_at) >= 0) { upd_at = 0; app_console('U'); }
    cdju_tick(now);
    if (cdju_state() == CDJU_DONE) { plog("aggiornamento del CDJ finito: riavvio dell'RP\n"); plat_reboot(); }   /* 2.66t121: prima solo se il CDJ taceva 400 ms */
    static uint8_t upd_was;
    if (cdju_active() != upd_was) { upd_was = (uint8_t)cdju_active(); link_autobaud(!upd_was); }
    link_nopace(cdju_state() >= CDJU_ERASE && cdju_state() <= CDJU_REBOOT);   /* il CDJ e' nel modo aggiornamento (polling) */
    if (cdju_active()) {
        if (g_lib.mount != MNT_READY && cdju_lost()) plog("aggiornamento: chiavetta tolta, si ricomincia dalla patch incorporata\n");
        return;
    }
    usb_state_poll();
    if (g_lib.disc_seq != last_disc_seq) {                     /* disco caricato dal core 1 */
        last_disc_seq = g_lib.disc_seq;
        if (g_lib.disc >= 0 && usb_mode()) {
            if (RS.st == 2) rs_disc();
            else if (!RS.st) { if (!L.active) vd_disc_loaded(); rs_note(); }   /* con la ripresa in corso: caricamento in ritardo, ignorato */
        }
    }
    if (usb_txt) {                                             /* "USB MODE": via a disco caricato o chiavetta assente (NO USB della patch) */
        if (!usb_mode()) { usb_txt = 0; text_release(); }
        else if ((int32_t)(now - usb_txt) > 0 && (g_vd.loaded || g_app.usb_state != 2)) { usb_txt = 0; if (!S.on && !L.active) text_release(); }
    }
    /* entrando in USB (o inserendo la chiavetta in USB) si apre la ricerca: nessun disco caricato ne' play finche'
     * l'utente non sceglie la traccia (dopo i 1,2 s di "USB MODE") */
    static uint8_t auto_done;
    if (g_app.usb_state != 2 || !usb_mode()) { auto_done = 0; if (g_app.usb_state != 2) disc_req = -1; }
    rs_poll();
    if (usb_mode() && g_app.usb_state == 2 && disc_req < 0 && !RS.st && !L.active && g_lib.ndiscs && !S.on && g_lib.source == 0 && !auto_done
        && last_mode && (int32_t)(now - usb_txt) > 0) {
        auto_done = 1;
        s_enter(0); s_browse();
    }
    if (usb_mode() != last_mode) {
        last_mode = (uint8_t)usb_mode();
        if (usb_mode()) {
            midi_set(0);                                       /* 2.66t127: il modo MIDI e' solo del modo CD */
            uint8_t z = 1; link_send(T_BPMCFG, &z, 1);        /* audio a 1x (pitch nel DSP): BPM misurato senza correzioni */
            cur_mask = 0xFF; s_mask();
            send_text("USB MODE"); usb_txt = now + 1200;        /* al posto di NO DISC finche' il disco USB non e' caricato */
        } else {
            S.on = 0; L.active = 0; g_vd.loaded = 0; g_vd.streaming = 0; g_app.vinyl = 0;
            disc_req = -1;                                   /* 2.66t62: tornando in USB la ricerca si riapre (prima "USB MODE" fisso) */
            if (link_div() != 16) link_set_speed(16, 0);
        }
    }
    /* collegamento veloce solo quando serve il PCM */
    if (usb_mode() && g_vd.loaded && (g_vd.cdj_ring_seen || g_vd.test) && link_div() != 1 && g_app.cdj_ver >= 120)
        link_set_speed(1, 1);
    keys_tick(now);
    credit_tick(now);
    ver_tick(now);
    scan_tick(now);
    s_tick(now);
    load_poll(now);
    play_watch(now);
    tp_tick(now);
    midi_show(); midi_mask(now);
    trk_tick(now);
    inject_poll(now);
    vm_trace(now);
    speed_poll(now);                                           /* anche fuori dall'USB: il DSP torna a velocita' normale */
    if (usb_mode()) { rb_poll(); hs_poll(); len_poll(now); }
    if (now - t100 >= 100) {
        t100 = now;
        /* ALIVE (§22): bit 0 = disco pronto. Il modo sicuro parte solo con la chiavetta tolta durante il play (bit 0 a 0) o con
         * o in pausa con memoria (bit 0 a 0) o con l'RP muto. Espulsione e cambio di disco: mai (nessun ALIVE a 0). */
        if (!usb_mode() || usbx_st) alive_on = 0;
        else if (g_lib.mount == MNT_READY && g_vd.loaded) alive_on = 1;
        else if (g_lib.mount != MNT_READY && !RS.st) alive_on = 0;
        app_alive();
        int t = cur_track();                                   /* cronologia: 30 s di play */
        if (t != hist_track) { hist_track = t; hist_ms = 0; hist_done = 0; }
        if (usb_mode() && playing() && t >= 0 && !hist_done) {
            hist_ms += 100;
            if (hist_ms >= 30000) { hist_done = 1; if (hist_n < sizeof hist_q / sizeof *hist_q) hist_q[hist_n++] = (int16_t)t; }
        }
        /* 2.66t124: la prima scrittura sulla chiavetta tiene il core 1 per ~2,4 s: dopo 2 s di pausa cadeva sul primo hot cue (buco). Solo dopo
         * 30 s fuori dall'USB, o in pausa con tanta scorta e niente in corso. Chi spegne o cambia disco prima perde la voce */
        static uint32_t hseq; static uint8_t hum;
        if (hum != usb_mode()) { hum = (uint8_t)usb_mode(); hist_idle = 0; }   /* da capo a ogni uscita e rientro */
        if (hseq != g_lib.disc_seq) { hseq = g_lib.disc_seq; hist_n = 0; hist_ms = 0; hist_done = 0; }   /* gli indici erano del disco di prima */
        int quiet = g_lib.mount == MNT_READY && !usbx_st && !cdju_active() && (!usb_mode() || ((g_app.st.pstate == 5 || g_app.st.pstate == 6) && rs_left() >= 300 && !RS.st && !L.active && !S.on && !CP.on));
        hist_idle = quiet ? hist_idle + 100 : 0;
        if (hist_n && hist_idle >= 30000) { for (int i = 0; i < hist_n; i++) c1_send(C1_HISTORY, 0, (uint32_t)hist_q[i], 0, 0); hist_n = 0; }
        if (resume_aligned && now - resume_aligned > 2000) resume_aligned = 0;
    }
    if (now - t1s >= 1000) { t1s = now; if (usb_mode() && g_app.acked) { uint8_t m = cur_mask; send_mask(m); } }
    if (now - t2s >= 2000) {
        t2s = now;
        if (usb_mode() && g_app.acked) {
            if (ring_still) { uint8_t q[2] = { 1, 0x1F }; link_send(T_RINGCMD, q, 2); }   /* prova: anello fermo, tutto acceso */
            else if (!jog_classic) { uint8_t q = 0; link_send(T_RINGCMD, &q, 1); }   /* 0 = giro: toglierebbe i classici */
            if (g_app.cdj_ver >= JOGLED_VER) send_jogled();
            uint8_t q4[2] = { 4, 0 }; link_send(T_RINGCMD, q4, 2);
        }
    }
    (void)last_lib_seq;
}

static int load_blink(uint32_t now)              /* caricamento chiavetta o traccia: -1 no, 0/1 fase del lampeggio */
{
    static uint32_t busy_until;
    if (g_app.usb_state == 1 || L.active) busy_until = now + 600;            /* almeno 0,6 s visibile */
    return (int32_t)(busy_until - now) > 0 ? (int)((now / 80) % 2 == 0) : -1; /* ~6 Hz */
}
uint32_t app_led(uint32_t now)
{
    enum { OFF = 0, RED = 0xFF0000u, BLUE = 0x0000FFu };
    if (!usb_mode()) return OFF;
    if (g_app.usb_state == 0 && (g_app.safe || playing())) {                 /* chiavetta tolta, suona la memoria: */
        uint32_t t = now % 2000, l = t < 1000 ? t : 2000 - t;               /* rosso a respiro, rampe di 1 s */
        return (l * l / 3922u) << 16;                                         /* 0..255, curva quadratica */
    }
    if (g_app.usb_state == 0 || g_app.usb_state == 3) return RED;            /* niente chiavetta o errore */
    return load_blink(now) == 0 ? OFF : BLUE;                               /* caricamento: lampeggio veloce */
}
void app_init(void)
{
    memset(&g_app, 0, sizeof g_app);
    RB.track = -1; S.disc = 0;
    cdju_init(upd_send);
    cdju_spare(hex_embedded_read, (uint32_t)(cdj_hex_end - cdj_hex));
    upd_source();
    vd_init();
}

/* ---------------- console ---------------- */
void app_status(void)
{
    char ls[200]; link_stats(ls, sizeof ls);
    plog("RP CDJ-200U v%s\n", FW_VERSION_STR);
    plog("CDJ: hello %lu, versione %u, modo %s%s, stato %u, lba %lu, slider %u, range %x, MT %u\n",
         (unsigned long)g_app.n_hello, g_app.cdj_ver, usb_mode() ? "USB" : "CD", g_app.safe ? " (modo sicuro)" : "",
         g_app.st.pstate, (unsigned long)g_app.st.lba, g_app.st.slider, g_app.st.range, g_app.st.mt);
    plog("link: %s\n", ls);
    static const char *ms[] = { "assente", "montaggio", "pronta", "errore" };
    plog("chiavetta: %s%s, voci %u (%s), rekordbox %s, CDJ_200.HEX %lu byte\n", ms[g_lib.mount & 3], g_lib.scanning ? " (scansione)" : "",
         g_lib.ndiscs, g_lib.source ? "playlist" : "cartelle", g_lib.has_rb ? "si" : "no", (unsigned long)g_lib.hex_size);
    plog("disco: %d (%s), %u tracce, %lu settori; flusso %s, blocchi %lu, mancati %lu, anello CDJ %u, velocita' %.4f%s\n",
         g_lib.disc, disc_name(g_lib.disc), g_lib.ntracks, (unsigned long)g_lib.leadout, g_vd.streaming ? "attivo" : "fermo",
         (unsigned long)g_vd.blocks, (unsigned long)g_vd.underruns, g_vd.cdj_fill, g_vd.speed, g_vd.mt ? " MT" : "");
    plog("compressione: %s, blocchi compressi %lu, dimensione media %lu%%\n", g_vd_zok ? "attiva" : "spenta (patch CDJ < 187)",
         (unsigned long)g_vd.zblocks, g_vd.zblocks ? (unsigned long)(g_vd.zbytes / g_vd.zblocks * 100 / 2352) : 0UL);
    if (g_vd_zok && peek_wait(0x30713410u, 16))               /* contatori della patch 187 (pcmz.asm, Z2ORG+16) */
        plog("CDJ: decompressi %lu, non validi %lu, via veloce %lu frame, CRC sbagliati nella via veloce %lu\n",
             (unsigned long)rd32be(peek_buf), (unsigned long)rd32be(peek_buf + 4), (unsigned long)rd32be(peek_buf + 8),
             (unsigned long)rd32be(peek_buf + 12));
    { static uint32_t l0, t0; uint32_t t = plat_ms(), dt = t - t0 ? t - t0 : 1;
      plog("decodificati %lu frame, giri del core 0 %lu/s, pompa max %lu us, ripartenze %lu, blocchi sorgente scartati %lu\n", (unsigned long)g_lib.dec_frames, (unsigned long)((app_loops - l0) * 1000ull / dt), (unsigned long)pump_us_max,
           (unsigned long)g_vd.restarts, (unsigned long)g_vd.drops);
      l0 = app_loops; t0 = t; pump_us_max = 0; }
    plog("cue tenuti in play: seguiti chiesti %u, cercati %u, dal brano %u\n", g_cs.asked, g_cs.seek, g_cs.song);
    plog("  ricerche, ultima/massima ms: non pronti %u/%u, seguiti %u/%u, ritorni %u/%u, altri salti %u/%u\n", g_sk[0][0], g_sk[0][1], g_sk[1][0], g_sk[1][1], g_sk[2][0], g_sk[2][1], g_sk[3][0], g_sk[3][1]);
    if (g_cs.err != INT16_MIN) plog("  ricerca - stima: massimo %d ms, oltre la stima %u volte\n", g_cs.err, g_cs.over);
    if (g_cs.min != INT16_MAX) plog("  anticipo minimo del seguito %d ms, in ritardo %u\n", g_cs.min, g_cs.late);
    plog("  chiavetta: letture al massimo x%u,%02u il previsto\n", (g_lib.io_max < 16 ? 16 : g_lib.io_max) / 16, (g_lib.io_max < 16 ? 0 : g_lib.io_max % 16) * 100 / 16);
    plog("ricerca %s, maschera %02x, pacchetti jog %lu, ultimo %02x %02x %02x %02x %02x %02x\n", S.on ? "aperta" : "chiusa", cur_mask,
         (unsigned long)n_jog, last_jog[0], last_jog[1], last_jog[2], last_jog[3], last_jog[4], last_jog[5]);
}
/* scansione display: accende un bit alla volta nei 65 byte dei record del pannello (T_DISPRAW) */
static int scan_on, scan_all, scan_bit, scan_mode;
static uint8_t trk_clr[65];                      /* bit fissi (legenda TRK) da spegnere in modo waveform */
static const uint8_t cand[][2] = { {52,6},{54,0},{58,7},{60,0},{60,1},{60,2},{61,0},{61,1},{61,3},{61,4},{61,5},{61,6},{62,0},{62,1},{62,2},{62,3},{62,4},{62,5},{62,7},{63,1},{63,3},{63,4},{63,5},{63,7} };
#define NCAND ((int)(sizeof cand / sizeof cand[0]))

static uint32_t scan_next;
static void scan_send(void)
{
    uint8_t p[131]; memset(p, 0, sizeof p);
    if (scan_on) {
        p[0] = 1;
        if (scan_mode != 1) for (int i = 0; i < 65; i++) p[66 + i] = 0xFF;
        if (scan_mode == 1) { for (int i = 0; i < 65; i++) p[66 + i] = trk_clr[i]; p[66 + cand[scan_bit % NCAND][0]] |= (uint8_t)(1u << cand[scan_bit % NCAND][1]); memset(p + 1, 0, 65); }
        else if (scan_all) for (int i = 0; i < 65; i++) p[1 + i] = 0xFF;
        else p[1 + scan_bit / 8] = (uint8_t)(1u << (scan_bit & 7));
    }
    link_send(T_DISPRAW, p, sizeof p);
}
static void scan_tick(uint32_t now)
{
    if (!scan_on || (int32_t)(now - scan_next) < 0) return;
    scan_next = now + 200; scan_send();
}
static void scan_say(void)
{
    if (!scan_on) plog("scansione display spenta\n");
    else if (scan_all) plog("display: tutti i bit accesi\n");
    else if (scan_mode == 1) plog("candidato TRK %d/%d: byte %d bit %d spento (Y = e' TRK)\n", scan_bit % NCAND + 1, NCAND, cand[scan_bit % NCAND][0], cand[scan_bit % NCAND][1]);
    else plog("display: bit %d (record %d, byte %d, maschera %02x)\n", scan_bit, scan_bit / 40, (scan_bit / 8) % 5, 1 << (scan_bit & 7));
}
void app_console(int c)
{
    switch (c) {
    case 'T': scan_on = !scan_on || scan_mode != 1; scan_mode = 1; scan_all = 0; scan_next = 0; scan_send(); scan_say(); break;
    case 'Y': if (scan_on && scan_mode == 1) { trk_clr[cand[scan_bit % NCAND][0]] |= (uint8_t)(1u << cand[scan_bit % NCAND][1]); plog("segnato come TRK\n"); scan_send(); } break;
    case 'D': scan_mode = 0; scan_on = !scan_on; scan_all = 0; scan_next = 0; scan_send(); scan_say(); break;
    case 'A': scan_mode = 0; scan_on = 1; scan_all = !scan_all; scan_send(); scan_say(); break;
    case '.': case ',': if (!scan_on) { plog("avvia con D\n"); break; }
        scan_all = 0; scan_bit = (scan_bit + (c == '.' ? 1 : 519)) % 520; scan_send(); scan_say(); break;
    case '?': case 'h':
        plog("comandi: D scansione display (. , bit successivo/precedente, A tutti), T/Y ricerca bit TRK, s stato, l voci, t tracce, n/b disco successivo/precedente, 1/0 MODE, P prova PCM (on/off),\n"
             "         k collegamento, r sorgente cartelle/playlist, v dettagli, w prova di velocita' del collegamento, u diagnosi USB-A,\n         M modo MIDI on/off, solo in modo CD (anche TIME MODE lungo)\n"
             "         d stato VM, a campioni anello, p PLAY, q CUE, + TRACK+, - TRACK-, U aggiorna la patch del CDJ (>=148), B RP in BOOTSEL,\n         y prova velocita' al DSP (modo vinile)\n"
             "         (l t n b P richiedono la chiavetta)\n");
        break;
    case 'M': midi_set(!usb_mode() && !midi_on()); plog("modo MIDI %s\n", midi_on() ? "attivo" : "spento"); break;
    case 'y': if (g_app.cdj_ver >= 190 && usb_mode()) { Y.step = 0; Y.t = plat_ms(); } else plog("prova velocita': serve la patch >= 190 in modo USB\n"); break;
    case 's': app_status(); plog("pausa max del CDJ %lu ms\n", (unsigned long)rx_gap); rx_gap = 0; { uint32_t c = app_led(plat_ms()); plog("LED %s\n", !c ? "spento" : (c & 0xFF0000u) ? "rosso" : "blu"); } break;
    case 'x': text_long(plat_ms()); plog("TEXT MODE lungo\n"); break;
    case 'l': if (!g_lib.ndiscs) plog("nessuna voce (chiavetta %s)\n", g_lib.mount == MNT_READY ? "senza audio" : "non pronta: prova u"); for (int i = 0; i < g_lib.ndiscs && i < 200; i++) plog("%3d %s\n", i, disc_name(i)); break;
    case 't':
        if (!g_lib.ntracks) plog("nessun disco caricato\n");
        for (int i = 0; i < g_lib.ntracks; i++) {
            track_t *tr = &g_lib.tracks[i];
            plog("%2d %-40.40s %6lu settori %5lu Hz fmt %u%s %s %s\n", i + 1, tr->title, (unsigned long)tr->sectors, (unsigned long)tr->rate, tr->fmt,
                 tr->rb ? " RB" : "", tr->artist, tr->key);
        }
        break;
    case 'n': case 'b': {
        int d = (disc_req >= 0 ? disc_req : g_lib.disc) + (c == 'n' ? 1 : -1);
        if (d < 0) d = 0;
        if (d >= g_lib.ndiscs) d = g_lib.ndiscs - 1;
        if (d >= 0) { ask_disc(d); plog("carico la voce %d\n", d); } else plog("nessuna voce\n");
        break;
    }
    case '1': send_mode(1); plog("CDJ in modo USB\n"); break;
    case '0': send_mode(0); plog("CDJ in modo CD\n"); break;
    case 'P':
        g_vd.test ^= 1;
        if (g_vd.test) {
            if (link_div() != 1 && !link_set_speed(1, 1)) { plog("il CDJ non passa a 1,8432 Mbaud\n"); g_vd.test = 0; break; }
            if (g_lib.disc >= 0) { g_vd.loaded = 1; vd_seek(0); } else plog("nessun disco caricato: si misura solo il collegamento\n");
            plog("prova PCM: blocchi in tempo reale al CDJ (contati come sconosciuti se la patch non ha il lettore virtuale)\n");
        } else { g_vd.streaming = 0; link_set_speed(16, 0); plog("prova PCM spenta\n"); }
        break;
    case 'k': { char ls[200]; link_stats(ls, sizeof ls); plog("%s\n", ls); break; }
    case 'r': disc_req = -1; c1_send(C1_SOURCE, g_lib.source ? 0 : 1, 0, 0, 0); break;
    case 'v': g_app.verbose ^= 1; plog("RP CDJ-200U v%s, dettagli %s\n", FW_VERSION_STR, g_app.verbose ? "attivi" : "spenti"); break;
    case 'u': { extern void usb_a_diag(void); usb_a_diag(); break; }
    case 'w': speed_test(); break;
    case 'g': case 'G': c1_send(C1_SEEKTEST, c == 'G', 0, 0, 0); break;   /* prova dei salti nel file (SEARCH) */
    case 'd': dump_state(); break;
    case 'W': dump_safe(); break;
    case 'C': dump_cue(); break;
    case 'V': case 'z': case 'f': case 'F': case 'i': case 'I': case 'o': case 'O': vinyl_con(c); break;
    case 'J': ring_still ^= 1; plog("anello della jog %s\n", ring_still ? "fermo (prova)" : "normale"); break;
    case 'U': {                                                /* aggiorna la patch del CDJ senza tasti (patch >= 148) */
        static const uint8_t m[4] = {'A', 'R', 'M', '!'};
        if (g_app.cdj_ver < 148) { plog("serve la patch CDJ 148 (la prima volta: TEXT MODE all'accensione e PLAY)\n"); break; }
        static uint8_t to_cd;
        if (usb_mode() && !to_cd++) {                          /* prima in modo CD: niente flusso audio durante l'aggiornamento */
            g_vd.streaming = 0; S.on = 0; L.active = 0; send_mode(0); upd_at = plat_ms() + 3000;
            plog("CDJ in modo CD, aggiornamento tra 3 s\n"); break;
        }
        to_cd = 0;
        cdju_auto(1); link_send(T_ARMUPD, m, 4); plog("aggiornamento del CDJ armato: parte da solo (patch incorporata o CDJ_200.HEX della chiavetta)\n");
        break; }
    case 'B': plog("RP in modalita' caricamento (BOOTSEL)...\n"); plat_bootsel(); break;
    case 'a': dump_audio(); break;
    case 'p': inject(0, 0, B3_PLAY); plog("tasto PLAY/PAUSE\n"); break;          /* tasti del CDJ dalla console (debug automatico) */
    case 'q': inject(0, 0, B3_CUE); plog("tasto CUE\n"); break;
    case '+': inject(0, 0, B3_TRP); plog("tasto TRACK+\n"); break;
    case '-': inject(0, 0, B3_TRM); plog("tasto TRACK-\n"); break;
    }
}
