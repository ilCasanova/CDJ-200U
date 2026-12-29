/* rb.h - dati rekordbox della chiavetta (core 1): export.pdb e file ANLZ, in sola lettura e a pagine
 * (nessun file viene caricato intero in RAM). Protocollo §25-§27. */
#ifndef RB_H
#define RB_H
#include "engine.h"

#define RB_MAX_TRACKS 4096          /* indice delle tracce di export.pdb (12 byte l una, 48 KB) */
#define PATH_LEN      524           /* percorso in UTF-8: i 260 caratteri di Windows, 2 byte per lettera cirillica */
#define RB_MAX_PL     256           /* playlist nell'elenco */

typedef struct {
    uint32_t id, tempo, artist_id, key_id;
    uint8_t  rating, color;
    char     title[TITLE_LEN];
    char     analyze[96];           /* percorso ANLZ (UTF-8) */
} rbrow_t;

int  rb_open(void);                                 /* 1 = export.pdb presente e indicizzato */
void rb_close(void);
int  rb_find_path(const char *path, rbrow_t *out);  /* percorso relativo alla radice */
int  rb_find_id(uint32_t id, rbrow_t *out);
int  rb_path(uint32_t id, char *out, int max);      /* percorso del file (UTF-8, senza barra iniziale); 0 = traccia sconosciuta */
/* nomi di artisti e tonalita' per un insieme di id (una passata sulle tabelle 2 e 5) */
void rb_names(const uint32_t *artist_ids, char (*artists)[ARTIST_LEN], const uint32_t *key_ids, char (*keys)[8], int n);
/* playlist: elenco appiattito in ordine di rekordbox, con percorso; ritorna quante */
typedef void (*rb_pl_cb)(uint32_t id, const char *name);
int  rb_playlists(rb_pl_cb add);
int  rb_playlist_tracks(uint32_t pid, uint32_t *track_ids, int max);
/* ANLZ: cue (PCO2 nel .EXT, PCOB nel .DAT) e beatgrid (PQTZ) del brano */
int  rb_anlz(const char *analyze_path, trackinfo_t *ti);
void rb_yield(void);                                /* durante rb_anlz: il brano in play va avanti (library.c) */
/* Testi del display: un byte per carattere, codici del font del CDJ. ASCII maiuscolo, lettere accentate senza accento, cirillico
 * (patch >= 241: le 21 lettere senza un glifo latino uguale stanno in 0x80-0x94), '?' per il resto. */
int  txt_cyr(const char *utf8);                               /* 1 = cirillico, anche CP1251 letto come Latin-1 */
void disp_upper(char *dst, const char *utf8, int max, int hint);   /* hint: percorso o altro campo in cirillico */
void disp_utf8(char *dst, const char *s, int max);            /* il contrario, per la cronologia */

#endif
