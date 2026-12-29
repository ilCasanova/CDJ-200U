/* vdisc.h - core 0: disco virtuale verso il CDJ. TOC (0x85), comandi del lettore (DRV 0x04), blocchi PCM (0xA0)
 * con media_lba, anello del CDJ tenuto basso (RING 0x05) e TRIM (0x95) a ogni cambio di velocita'.
 * Pitch e master tempo li applica l'RP (protocollo §5, §6, §34). */
#ifndef VDISC_H
#define VDISC_H
#include "common.h"

typedef struct {
    uint8_t  loaded;            /* TOC mandato */
    uint8_t  streaming;         /* posizione valida, blocchi in produzione */
    uint8_t  cdj_ring_seen;     /* il CDJ manda RING: la patch ha il lettore virtuale */
    uint8_t  test;              /* prova dalla console: manda PCM anche senza RING */
    uint16_t seq;               /* prossimo blocco */
    uint32_t gen;
    uint32_t zbytes, zblocks;   /* statistica della compressione */
    uint32_t next_lba;          /* lba del prossimo blocco: +1 a blocco, come la posizione del CDJ (il pitch non lo sposta) */
    double   media;             /* posizione del prossimo blocco, in frame a 44,1 kHz dall'lba 0 */
    double   speed;             /* 1.0 = normale (pitch, vinile) */
    uint8_t  mt;
    uint16_t cdj_free, cdj_fill, cdj_read_seq;
    uint32_t ring_ms;           /* ultimo RING */
    uint16_t sent_since_ring;
    uint16_t target_fill;       /* blocchi tenuti nell'anello del CDJ */
    uint32_t blocks, underruns, drops, restarts;
    uint8_t  pre_on;            /* 2.66t95: blocchi di silenzio prima di una traccia (vd_seek) */
    uint32_t pre_end;           /* fino a questo lba, inizio della traccia */
    uint8_t  est, num;          /* T_ALIVE, MP3 VBR: bit 1 = nel CDJ possono esserci blocchi di un brano partito da una stima, bit 2 = i prossimi hanno numeri buoni (en_due) */
    uint8_t  fast;              /* 2.66t81: prossimo salto approssimato (passo del SEARCH: frammento, non posizione esatta) */
    uint32_t hist_lba[256];     /* lba dei blocchi mandati, per seq */
    uint32_t lb_tag[256], lb_media[256];   /* per lba: posizione vera degli ultimi 256 blocchi, per i seek indietro */
    uint8_t  pre_ok;            /* patch >= 230 */
    uint8_t  pre_n[6];          /* settori mandati per ogni posto */
    uint32_t pre_slot[6];       /* cue preparati nel CDJ (vd_pre): lba, 0xFFFFFFFF = vuoto */
    uint32_t pre_x;             /* cue con l'aggiunta (vd_extra), 0xFFFFFFFF = nessuno */
    uint32_t pre_mk[7];         /* da dove riparte il lancio di ogni posto (dec_keep), 6 = aggiunta */
    uint8_t  pre_xn;            /* fin dove, VD_PRE_X = completa */
    uint8_t  pre_back;          /* PRE_BACK della patch collegata */
    uint32_t pre_go;            /* cue che il CDJ sta lanciando, 0 = nessuno */
    uint32_t hist_media[256];   /* media_lba x 588 dei blocchi mandati, per seq (per TRIM) */
} vdisc_t;

extern vdisc_t g_vd;

int vd_pre_ready(uint8_t slot);
int vd_go(uint8_t slot, uint32_t lba);
int vd_sent(uint32_t lba);
int vd_pre_left(void);
int vd_extra(uint8_t slot);
void vd_xlost(uint32_t lba);
void vd_pre_next(uint8_t slot, uint32_t lba);
void vd_pre_abort(void);

void vd_init(void);
void vd_disc_loaded(void);                 /* g_lib ha un disco nuovo: manda il TOC */
void vd_seek(uint32_t lba);                /* riparte da lba (svuota) */
void vd_drv(uint8_t op, uint32_t arg);
void vd_resume(void);                      /* chiavetta rimessa con la memoria del CDJ ancora in play: riprende dal prossimo blocco */
void vd_ring(const uint8_t *p, uint16_t n);
void vd_set_speed(double speed, uint8_t mt);   /* cambia velocita'/master tempo: TRIM e ripartenza dal punto giusto */
#define VD_PRE_SLOTS 6
#define VD_PRE_OK 40                     /* settori che bastano al CDJ per il passaggio (ZPMIN) */
#define VD_PRE_N 42                      /* settori per cue */
#define VD_PRE_X 59                      /* con l'aggiunta (patch >= 238, un cue solo) */
#ifndef VD_EXTRA
#define VD_EXTRA 1                       /* 0 = aggiunta mai mandata: niente indici da 42 in su */
#endif
#define PRE_BACK g_vd.pre_back           /* il CDJ chiede il seguito questi settori prima della fine di quelli che ha (40, 42, 59) */
#define PRE_BACK_237 9
#define PRE_BACK_238 0                   /* patch >= 238: i 9 settori doppi se li copia da sola (a fine disco no: seguito chiesto prima del segno) */
#define DSP_PRE 64                       /* frame letti prima del punto chiesto, se il file non e' a 44,1 kHz (il ricampionatore) */
int vd_fix_len(int t, uint32_t frames);   /* durata vera di un MP3 VBR: sposta le tracce dopo, qui e nel CDJ. 0 = non adesso */
void vd_toc(int fix);                     /* manda la TOC; fix: solo le tabelle, disco e posizione restano (patch >= 238) */
void vd_seek_exact(uint32_t lba);         /* salto a un hot cue: mai da una stima */
void vd_mute(uint32_t lba);               /* niente blocchi finche' non arriva un salto; il core 1 resta sul file (e lo scandisce) */
int vd_exact(uint32_t lba);               /* 0 = hot cue di un MP3 VBR non ancora scandito fin li': prepararlo darebbe un punto stimato */
#define KEEP_BACK (VD_PRE_N - VD_PRE_OK + PRE_BACK)   /* il piu' basso dei punti che puo' chiedere, dalla fine del posto */
#define KEEP_DUP  (VD_PRE_N - VD_PRE_OK + PRE_BACK_237)   /* lo stesso coi settori doppi (ripieghi della 238) */
#define KEEP_2    (VD_PRE_SLOTS + 1)   /* kept_ms e dec_keep: da qui i segni dei ripieghi */
int  vd_pre(uint8_t slot, uint32_t lba);   /* manda al CDJ i primi settori di un cue: 1 = avviato */
int  vd_pre_busy(uint32_t *lba);           /* invio in corso, e di quale cue */
void vd_pre_reset(void);
/* CUE tenuto in play: seguito del cue all'ultimo momento, ritorno al brano (SG in vdisc.c) */
uint32_t vd_song(void);
void vd_later(uint32_t lba, uint32_t at, int ms, int more);   /* ms: stima della ricerca, 0 = punto non segnato; more: anticipo gia' tolto da at */
void vd_sooner(uint32_t at);
uint32_t vd_wait(void);                    /* seguito in sospeso, 0 = niente */
void app_alive(void);                      /* app.c: T_ALIVE adesso */
int  vd_follow(uint32_t lba);              /* salto vicino al flusso in corso di un MP3 VBR: si continua con gli stessi numeri. 0 = non lo e' (niente di fatto) */
void vd_lead(uint32_t lba);                /* il salto appena chiesto e' il seguito di un cue che diventa il brano */
int  vd_lead_again(uint32_t lba);          /* lo stesso, ripetuto: 1 = sta gia' arrivando */
void vd_hot(int on);                       /* prima di vd_later: 1 = il cue viene da un posto (esatto) di un MP3 VBR */
void vd_cue(uint32_t lba);
void vd_cue_song(uint32_t song);
void vd_cue_stays(void);
int vd_again(uint32_t lba);
void vd_back(uint32_t lba, int lost);      /* lost: il CDJ non ha il blocco lba, anche se e' gia' uscito */
void vd_keep(uint8_t slot, uint32_t end);  /* il core 1 segna da dove riparte il lancio del posto, KEEP_BACK settori prima di end */
int  vd_mark(void);                        /* rifa' un segno mancante di un posto completo: 1 = in corso */
/* contatori dei CUE tenuti in play, per la console (`s`): si aggiornano una volta per tocco */
typedef struct {
    uint16_t asked, seek, song; /* seguiti chiesti; cercati; portati dal brano senza ricerca */
    uint16_t over, late;        /* ricerche oltre la stima; seguiti arrivati oltre la scadenza */
    int16_t  err, min;          /* massimo di durata vera - stima; anticipo minimo sulla scadenza (ms) */
} cuestat_t;
extern cuestat_t g_cs;
void vd_cue_stat(uint32_t due);            /* al rilascio; due: ora in cui il CDJ resta con 10 settori */
uint8_t *vd_scratch(void);                 /* 2358 byte */
void vd_poll(void);                        /* produce e manda i blocchi */
uint32_t vd_media_lba(void);
int  vd_track_of(uint32_t lba);            /* traccia del disco (0..n-1) che contiene lba, -1 nessuna */

extern uint8_t g_vd_zok;   /* il CDJ sa decomprimere T_PCMZ */
#endif
