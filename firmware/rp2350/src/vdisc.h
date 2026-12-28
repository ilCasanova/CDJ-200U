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
    uint8_t  fast;              /* 2.66t81: prossimo salto approssimato (passo del SEARCH: frammento, non posizione esatta) */
    uint32_t hist_lba[256];     /* lba dei blocchi mandati, per seq */
    uint32_t lb_tag[256], lb_media[256];   /* per lba: posizione vera degli ultimi 256 blocchi, per i seek indietro */
    uint8_t  pre_ok;            /* patch >= 230 */
    uint8_t  pre_n[6];          /* settori mandati per ogni posto */
    uint32_t pre_slot[6];       /* cue preparati nel CDJ (vd_pre): lba, 0xFFFFFFFF = vuoto */
    uint32_t pre_go;            /* cue che il CDJ sta lanciando, 0 = nessuno */
    uint32_t hist_media[256];   /* media_lba x 588 dei blocchi mandati, per seq (per TRIM) */
} vdisc_t;

extern vdisc_t g_vd;

int vd_pre_ready(uint8_t slot);
int vd_go(uint8_t slot, uint32_t lba);
int vd_sent(uint32_t lba);
int vd_pre_left(void);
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
int  vd_pre(uint8_t slot, uint32_t lba);   /* manda al CDJ i primi settori di un cue: 1 = avviato */
int  vd_pre_busy(uint32_t *lba);           /* invio in corso, e di quale cue */
void vd_pre_reset(void);
void vd_poll(void);                        /* produce e manda i blocchi */
uint32_t vd_media_lba(void);
int  vd_track_of(uint32_t lba);            /* traccia del disco (0..n-1) che contiene lba, -1 nessuna */

extern uint8_t g_vd_zok;   /* il CDJ sa decomprimere T_PCMZ */
#endif
