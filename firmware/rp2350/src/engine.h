/* engine.h - interfaccia tra il core 0 (collegamento con il CDJ, interfaccia, DSP) e il core 1
 * (chiavetta USB, file system, libreria, rekordbox, decodifica).
 * Il core 0 manda comandi (c1cmd_t) su una coda; il core 1 pubblica lo stato in g_lib e i campioni
 * decodificati in blocchi (srcblk_t) su un'altra coda. Tutte le strutture condivise sono scritte da
 * un solo core; i contatori *_seq dicono all'altro core che qualcosa e' cambiato. */
#ifndef ENGINE_H
#define ENGINE_H
#include "common.h"

#define MAX_TRACKS   99          /* tracce per disco virtuale (TOC del CD) */
#define MAX_DISCS    1024        /* voci dell'elenco (cartelle o parti di cartella, playlist) */
#define NAME_POOL    24576       /* nomi ASCII delle voci */
#define PATH_POOL    24576       /* percorsi UTF-8 delle cartelle */
#define TITLE_LEN    64
#define ARTIST_LEN   32
#define MAX_CUES     16
#define MAX_BEATS    1536        /* battiti della beatgrid tenuti in RAM per il brano caricato */
#define SRC_FRAMES   256         /* frame stereo per blocco decodificato */
#define SRC_BLOCKS   16          /* blocchi in coda (16 KB, circa 0,09 s a 44,1 kHz): RAM libera per i decoder FLAC */

/* --- comandi core0 -> core1 --- */
enum {
    C1_NONE = 0,
    C1_SOURCE,      /* a = 0 cartelle, 1 playlist rekordbox: ricostruisce l'elenco */
    C1_DISC,        /* x = indice nell'elenco: legge le tracce, durate, TOC, dati rekordbox */
    C1_PLAY,        /* x = traccia (0..n-1, bit 0-7) e flusso da continuare (SB_SEG), y = frame di sorgente da cui partire, gen. a = C1_REST: prima esce il resto del blocco gia' decodificato */
    C1_STOP,        /* ferma la decodifica (gen) */
    C1_TRACKINFO,   /* x = traccia: cue, beatgrid per il brano caricato */
    C1_HEXREAD,     /* x = offset, y = byte: legge CDJ_200.HEX nella radice in g_hexbuf */
    C1_HISTORY,     /* x = traccia: aggiunge il brano alla cronologia */
    C1_EJECT,       /* smonta (rimozione sicura) */
    C1_BROWSE,      /* x = indice nell'elenco: solo i titoli (per la ricerca mentre un brano suona) */
    C1_SEEKTEST,    /* a = verso: 10 salti come il SEARCH nel brano aperto, tempi in console (prova) */
    C1_KEEP,        /* a = posto, x = traccia, y = frame di sorgente alla fine dei settori del cue: segna da dove riparte il lancio. a = 255: segni da buttare. gen = 1: se mancano si rilegge */
    C1_BACK,        /* x = gen di una lettura da lasciare, y = gen di quella di prima, che riprende da dove era arrivata col gen nuovo */
};
#define C1_REST 255
#define C1_REST_EX (1u << 16)    /* bit di x, solo con C1_REST: anche C1_EXACT. In a non c'e' posto: 2..253 sono le preparazioni */
#define C1_EXACT 254             /* a di C1_PLAY: hot cue, il punto non si stima mai (MP3 VBR). Vale anche per le preparazioni (a >= 2) */
typedef struct { uint8_t cmd, a; uint16_t pad; uint32_t x, y, gen; } c1cmd_t;

/* --- blocchi di campioni core1 -> core0 --- */
#define SB_EOF      0x01     /* fine della traccia (dopo questo blocco) */
#define SB_ERROR    0x02     /* errore di lettura/decodifica: il resto e' silenzio */
#define SB_EST      0x04     /* lettura partita da una stima (g_lib.est) */
#define SB_SEG      8        /* dal bit 8: numeri della lettura (dec_seg). Tornano nei bit 8-15 di x di C1_PLAY per continuare lo stesso flusso */
typedef struct {
    uint32_t gen;            /* generazione del comando C1_PLAY */
    uint32_t pos;            /* frame di sorgente del primo campione */
    uint32_t rate;           /* frequenza della sorgente */
    uint16_t n, flags;
    uint8_t  track, pad[3];
    int16_t  pcm[2 * SRC_FRAMES];
} srcblk_t;

/* --- traccia del disco virtuale --- */
typedef struct {
    char     title[TITLE_LEN];   /* ASCII maiuscolo per il display */
    char     artist[ARTIST_LEN];
    char     key[8];
    uint32_t start;              /* lba di inizio nel disco virtuale */
    uint32_t sectors;            /* durata in settori (1/75 s) */
    uint32_t rate;               /* frequenza della sorgente */
    uint32_t frames;             /* frame di sorgente (stima per MP3 senza intestazione Xing) */
    uint16_t tempo;              /* BPM x100 da export.pdb (0 = nessuno) */
    uint8_t  fmt;                /* 1 WAV/AIFF, 2 FLAC, 3 MP3, 0 non leggibile */
    uint8_t  rb;                 /* 1 = trovato in export.pdb */
    uint8_t  rating, color;
    uint8_t  vbr;                /* MP3 VBR: ricerca esatta solo fino a g_lib.exact. 2 = il file non dice la durata: stimata, in eccesso */
    uint32_t rb_id;
} track_t;

/* --- dati rekordbox del brano caricato (C1_TRACKINFO) --- */
typedef struct { uint32_t ms, loop_ms; uint32_t hot; } cue_t;
typedef struct { uint16_t num, bpm100; uint32_t ms; } beat_t;
typedef struct {
    volatile uint32_t seq;       /* cambia quando i dati sono pronti */
    uint8_t  track;              /* traccia a cui si riferiscono */
    uint8_t  ncues;
    uint16_t nbeats;
    cue_t    cues[MAX_CUES * 2];
    beat_t   beats[MAX_BEATS];
} trackinfo_t;

/* --- stato pubblicato dal core 1 --- */
enum { MNT_NONE = 0, MNT_MOUNTING, MNT_READY, MNT_ERROR };
enum { MERR_NONE = 0, MERR_FS = 1, MERR_IO = 2, MERR_NOAUDIO = 3 };
#define LEN_N 16
typedef struct {
    volatile uint32_t seq;           /* cambia a ogni modifica di montaggio/elenco/disco */
    volatile uint8_t  mount, merr;   /* MNT_*, MERR_* */
    volatile uint8_t  scanning;      /* scansione in corso */
    volatile uint8_t  source;        /* 0 cartelle, 1 playlist */
    volatile uint8_t  has_rb;        /* export.pdb presente */
    volatile uint8_t  kept_ms[14];   /* ricerca del seguito del cue di ogni posto (ms), 0 = punto non segnato; 6 = seguito dell'aggiunta; da KEEP_2 in su gli stessi posti, seguito chiesto dai ripieghi */
    volatile uint8_t  io_max;        /* rapporto piu' alto fra durata vera e prevista delle letture (/16) su questa chiavetta, 0 = mai sopra 1 */
    volatile uint8_t  est;           /* 1 = il brano in lettura e' partito da una stima (MP3 VBR): i suoi settori non valgono per un hot cue */
    volatile uint8_t  exact_trk;     /* MP3 VBR: traccia (255 = nessuna) e frame fino a cui un punto si puo' cercare senza stime */
    volatile uint32_t exact;
    struct { uint32_t id, frames, seq; uint8_t trk; volatile uint8_t ok; } len[LEN_N];   /* durate vere trovate dalla scansione (disco seq): ok 1 = da correggere, 2 = corretta, anche nel CDJ */
    volatile uint16_t ndiscs;        /* voci dell'elenco */
    uint32_t name_off[MAX_DISCS];    /* nome ASCII della voce in g_names */
    /* disco caricato */
    volatile uint32_t disc_seq;      /* cambia quando un disco e' pronto */
    volatile int16_t  disc;          /* indice della voce caricata, -1 nessuno */
    volatile uint8_t  ntracks;
    uint32_t leadout;                /* settori totali */
    track_t  tracks[MAX_TRACKS];
    /* titoli di una voce sfogliata (C1_BROWSE) */
    volatile uint32_t browse_seq;
    volatile int16_t  browse_disc;
    volatile uint8_t  browse_n;
    char     browse[MAX_TRACKS][TITLE_LEN];
    /* diagnostica */
    volatile uint32_t rd_bytes, rd_us, dec_frames, underruns, dec_us;
    volatile uint32_t hex_size;      /* CDJ_200.HEX nella radice (0 = assente) */
    volatile uint32_t hex_seq;       /* cambia quando C1_HEXREAD e' finito */
    volatile int32_t  hex_got;
    volatile uint32_t sk_gen, sk_end; volatile uint16_t sk_ms;   /* ultima ricerca di C1_PLAY col suo primo settore: lettura, ora della fine, durata */
} lib_t;

extern lib_t       g_lib;
extern char        g_names[NAME_POOL];
extern trackinfo_t g_tinfo;
extern uint8_t     g_hexbuf[2048];
extern spsc_t      g_c1q;            /* c1cmd_t, core0 -> core1 */
extern spsc_t      g_srcq;           /* srcblk_t, core1 -> core0 */

void engine_init(void);              /* code e stato (chiamata una volta, prima dei core) */
int  c1_send(uint8_t cmd, uint8_t a, uint32_t x, uint32_t y, uint32_t gen);

/* core 1 */
void core1_mounted(void);            /* la piattaforma ha visto una chiavetta pronta (blocchi leggibili) */
void core1_unmounted(void);
void core1_poll(void);               /* un passo di lavoro: comandi, scansione, decodifica */
const char *disc_name(int i);

extern volatile uint16_t g_sk[4][2];      /* diagnostica, ms delle ricerche: preparazione di un cue (o cue non pronto), seguito di un cue pronto, ritorno al brano (C1_BACK), altri salti; ultima e massima */
#endif
