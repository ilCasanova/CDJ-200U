/* decoder.h - decodifica dei file audio della chiavetta (core 1): WAV, AIFF, FLAC, MP3.
 * Uscita sempre stereo a 16 bit alla frequenza del file. I file si leggono con FatFs. */
#ifndef DECODER_H
#define DECODER_H
#include "common.h"
#include "ff.h"

enum { FMT_NONE = 0, FMT_WAV = 1, FMT_FLAC = 2, FMT_MP3 = 3 };

#define MP3_SEEKPTS 1024            /* un punto ogni ~0,5 s di MP3: 8 minuti e mezzo esatti, oltre si interpola */

typedef struct {
    FIL      f;
    uint32_t base;                  /* offset del flusso nel file (per l'MP3 riaperto a meta') */
    uint32_t fsize;
    uint32_t vpos;                  /* posizione logica con la lettura anticipata (cached) */
    uint8_t  cached;                /* 1 = letture da 16 KB in anticipo (WAV, FLAC): meno comandi USB */
    uint8_t  lm;                    /* mappa dei cluster gia' tentata (f_lseek senza rileggere la FAT) */
    DWORD    clmt[48];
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
    uint8_t  mp3_toc[100], mp3_has_toc;
    uint32_t mp3_tocbytes;
    void    *mdec;                  /* drmp3dec */
    uint8_t *in; uint32_t in_len, in_pos, in_byte;   /* buffer d'ingresso e offset nel file di in[0] */
    uint32_t mk;                    /* indice del prossimo frame MP3 */
    int16_t *out; uint32_t out_n, out_pos; int64_t out_idx;   /* frame PCM decodificati in attesa */
    uint64_t skip_to;               /* dopo una ricerca: scarta i campioni prima di questo indice */
    uint8_t  eof;
    uint16_t nseek;
    uint32_t seek_k[MP3_SEEKPTS], seek_byte[MP3_SEEKPTS];   /* frame MP3 -> byte */
    FIL      scanf;                 /* secondo handle per la scansione delle intestazioni */
    uint8_t  scan_open, scan_done;
    uint32_t seek_step, scan_byte, scan_k, scan_bpos, scan_blen;   /* buffer: byte [bpos, bpos+blen) del file */
} dec_t;

/* Formato dal nome del file (0 = non audio). */
int  dec_fmt_from_name(const char *name);
/* Legge solo l'intestazione: frequenza, frame totali (MP3: Xing/Info o stima CBR). 0 = ok. */
int  dec_probe(dec_t *scratch, const char *path, int fmt, uint32_t *rate, uint64_t *frames);
/* Titolo e artista dai tag (ID3v2, commenti Vorbis del FLAC, LIST INFO del WAV, NAME/AUTH dell'AIFF), UTF-8. 1 = trovato. */
int  dec_tags(const char *path, int fmt, char *title, int tmax, char *artist, int amax);
int  dec_open(dec_t *d, const char *path, int fmt);
int  dec_seek(dec_t *d, uint64_t frame);
/* Legge fino a n frame stereo; ritorna i frame letti (0 = fine, <0 errore). */
int  dec_read(dec_t *d, int16_t *out, int n);
/* Lavoro di sottofondo (scansione MP3 per la ricerca esatta), da chiamare quando c'e' tempo. */
void dec_background(dec_t *d);
void dec_close(dec_t *d);

/* 2.66t81: 1 = la prossima dec_seek puo' fermarsi entro ~0,1 s dal punto (passi del SEARCH: conta arrivare presto) */
extern uint8_t g_dec_fast;
extern volatile uint32_t g_seek_ms, g_seek_max, g_seek_n, g_is_ok, g_is_fail, g_is_probe, g_io_rd;
#endif
