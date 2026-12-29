/* decoder.h - decodifica dei file audio della chiavetta (core 1): WAV, AIFF, FLAC, MP3.
 * Uscita sempre stereo a 16 bit alla frequenza del file. I file si leggono con FatFs. */
#ifndef DECODER_H
#define DECODER_H
#include "common.h"
#include "ff.h"

enum { FMT_NONE = 0, FMT_WAV = 1, FMT_FLAC = 2, FMT_MP3 = 3 };

#define MP3_SEEKPTS 1024            /* tabella dei frame MP3: un punto ogni ~0,4 s fino a 7 minuti, poi il passo raddoppia */

typedef struct {
    FIL      f;
    uint32_t base;                  /* offset del flusso nel file (per l'MP3 riaperto a meta') */
    uint32_t fsize;
    uint32_t vpos;                  /* posizione logica con la lettura anticipata (cached) */
    uint8_t  cached;                /* 1 = letture da 16 KB in anticipo: meno comandi USB */
    uint8_t  lm;                    /* mappa dei cluster gia' tentata (f_lseek senza rileggere la FAT) */
    DWORD   *big;                   /* mappa di un file in molti pezzi (malloc) */
    uint32_t id;                    /* riconosce il file: nome, dimensione, posizione, volume, contenuto iniziale */
} decio_t;

typedef struct {
    uint8_t  fmt, ch, open;
    uint32_t rate;
    uint64_t frames;                /* totale (0 = sconosciuto) */
    uint64_t pos;                   /* prossimo frame che uscira' */
    decio_t  io;
    void    *h;                     /* drwav / drflac / drmp3 */
    /* MP3: decodifica frame per frame (si sa sempre quale frame MP3 ha prodotto quali campioni) */
    uint32_t mp3_data;              /* primo frame audio (dopo ID3 e Xing) */
    uint32_t mp3_spf, mp3_delay, mp3_pad;
    uint32_t mp3_cbr;               /* CBR: byte per frame x 1000 (0 = VBR) */
    uint8_t  mp3_toc[100], mp3_has_toc, mp3_info;   /* mp3_info: c'e' un frame Xing o Info */
    uint8_t  mp3_est;               /* il file non dice quanti frame ha; dopo dec_probe: VBR, durata stimata in eccesso */
    uint32_t mp3_tocbytes;
    void    *mdec;                  /* drmp3dec */
    uint8_t *in; uint32_t in_len, in_pos, in_byte;   /* buffer d'ingresso e offset nel file di in[0] */
    uint32_t mk;                    /* indice del prossimo frame MP3 */
    int16_t *out; uint32_t out_n, out_pos; int64_t out_idx;   /* frame PCM decodificati in attesa */
    uint64_t skip_to;               /* dopo una ricerca: scarta i campioni prima di questo indice */
    uint8_t  eof;
    FIL      scanf;                 /* secondo handle per la scansione delle intestazioni */
    uint8_t  scan_open, scan_done;  /* open: 1 = da posizionare, 2 = in lettura */
} dec_t;

/* Formato dal nome del file (0 = non audio). */
int  dec_fmt_from_name(const char *name);
/* Legge solo l'intestazione: frequenza, frame totali (MP3: Xing/Info o stima CBR). 0 = ok. */
int  dec_probe(dec_t *scratch, const char *path, int fmt, uint32_t *rate, uint64_t *frames);
/* Titolo e artista dai tag (ID3v2, commenti Vorbis del FLAC, LIST INFO del WAV, NAME/AUTH dell'AIFF), UTF-8. 0 = niente;
 * TAG_V1_*: quel campo viene dall'ID3v1 (8 bit, 30 caratteri), chi chiama decide se usarlo. */
#define TAG_V1_TITLE  2
#define TAG_V1_ARTIST 4
int  dec_tags(const char *path, int fmt, char *title, int tmax, char *artist, int amax);
int  dec_open(dec_t *d, const char *path, int fmt);
int  dec_seek(dec_t *d, uint64_t frame);
void dec_keep(int slot, uint32_t frame);     /* il lancio del posto slot riparte da questo campione: si segna dove leggerlo, quando la lettura ci passa o se ci e' appena passata; -1 = niente */
/* Legge fino a n frame stereo; ritorna i frame letti (0 = fine, <0 errore). */
int  dec_read(dec_t *d, int16_t *out, int n);
int  dec_ready(const dec_t *d);              /* frame gia' decodificati, che dec_read da' senza leggere (FLAC) */
/* Lavoro di sottofondo (scansione MP3 per la ricerca esatta), da chiamare quando c'e' tempo. */
void dec_background(dec_t *d);
void dec_close(dec_t *d);
uint32_t dec_exact(const dec_t *d);          /* fino a questo frame la ricerca e' esatta; 0xFFFFFFFF = tutto il file */
uint32_t dec_count(const dec_t *d);          /* durata vera in frame di un VBR che non la dice, a scansione finita; 0 = niente da correggere */
int  dec_est(const dec_t *d);                /* 1 = la lettura in corso e' partita da una stima: i suoi tempi possono essere spostati */
int  dec_scan_mine(const dec_t *d);          /* la tabella dei frame e' di questo file */

/* 2.66t81: 1 = la prossima dec_seek puo' fermarsi entro ~0,1 s dal punto (passi del SEARCH: conta arrivare presto) */
extern uint8_t g_dec_seg;                    /* la prossima dec_seek continua questo flusso (dec_seg): stessi numeri di frame. 0 = libera */
uint8_t dec_seg(const dec_t *d);             /* MP3 VBR, numeri della lettura in corso: un tratto (1-250), DEC_EXACT = esatti. 0 = altri file */
#define DEC_EXACT 255
extern uint8_t g_dec_fast;
extern uint8_t g_dec_exact;                  /* 1 = la prossima dec_seek non puo' stimare (cue preparati e hot cue): se serve finisce lei la scansione */
extern uint8_t g_dec_rough;                  /* 1 = dec_probe stima la durata con poche letture */
extern uint8_t g_dec_hold;                   /* 1 = dec_background non toglie la tabella al file di prima */
extern volatile uint32_t g_seek_ms, g_seek_max, g_seek_n, g_is_ok, g_is_fail, g_is_probe, g_io_rd;
#endif
