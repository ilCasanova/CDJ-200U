/* dsp.h - core 0: da campioni della sorgente (qualunque frequenza) a blocchi di 588 frame a 44,1 kHz.
 * Varispeed (pitch e velocita' insieme) con interpolazione cubica; con MASTER TEMPO il tempo cambia con
 * WSOLA alla frequenza della sorgente e l'intonazione resta quella originale. */
#ifndef DSP_H
#define DSP_H
#include "common.h"

#define DSP_IN    4096          /* frame della sorgente in attesa (potenza di 2) */
#define DSP_MID   4096          /* frame dopo il WSOLA */
#define CD_FRAMES 588

typedef struct {
    uint32_t rate;
    /* ingresso: anello di frame stereo, indice assoluto */
    int16_t  in[DSP_IN][2];
    uint64_t in_w;              /* frame scritti */
    /* WSOLA (solo con master tempo) */
    int16_t  mid[DSP_MID][2];
    uint64_t mid_w;
    double   ws_nom;            /* posizione nominale nell'ingresso del prossimo segmento */
    uint64_t ws_prev;           /* inizio del segmento scelto prima */
    float    ws_tail[1024][2];  /* seconda meta' del segmento precedente (da sommare) */
    uint32_t ws_win, ws_hop;
    uint8_t  ws_on, ws_started;
    /* ricampionamento: posizione di lettura nel flusso (ingresso o WSOLA) */
    double   rd;
    uint8_t  mt;                /* master tempo attivo */
    uint32_t hist;              /* frame da tenere dietro la posizione di lettura (mezza larghezza del filtro) */
    /* lettura messa da parte (dsp_keep), 0 = niente */
    uint32_t k_rate, k_hist;
    uint64_t k_w;
    double   k_rd;
} dsp_t;

void     dsp_reset(dsp_t *d, uint32_t rate, uint8_t mt);
uint32_t dsp_space(const dsp_t *d);                    /* frame che si possono aggiungere */
void     dsp_push(dsp_t *d, const int16_t *pcm, uint32_t n);
/* Produce un blocco da 588 frame a 44,1 kHz con velocita' speed (1.0 = normale). 0 = servono altri campioni. */
int      dsp_render(dsp_t *d, int16_t *out, double speed);
int      dsp_keep(dsp_t *d);                           /* mette da parte la lettura in corso, dsp_back la riprende al campione: 1 = fatto */
int      dsp_back(dsp_t *d);
/* frame della sorgente ancora da consumare (ingresso non letto) */
uint32_t dsp_pending(const dsp_t *d);

#endif
