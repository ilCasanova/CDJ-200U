#ifndef BEATGRID_H
#define BEATGRID_H
#include "engine.h"
/* beat display del CDJ-350 (regola letta nel firmware 1.14, work/beatgrid/ricerca_350.md): 8 celle = 4 battiti dal punto CUE o
 * dall'inizio del loop; coi brani di rekordbox (2.66t121) sono la battuta della sua griglia, qualunque sia il CUE. Sopra le tacche, che da fermi si riempiono (due celle per battito); sotto la posizione, due righe piene. */
typedef struct {
    int8_t  cell;                        /* posizione 0..7, -1 nessuna */
    uint8_t fill;                        /* parte piena, in decimi di battito 0..40 */
    uint8_t dash;                        /* trattini al posto delle tacche (BPM ignoto) */
    uint8_t tall;                        /* parte piena alta 2 punti invece di 1: jog girata in VINYL */
    char    sign;                        /* 'L' loop, 'C' CUE, 0 niente */
} bgview_t;
float bg_beats(const trackinfo_t *ti, uint32_t ms);     /* posizione sulla griglia di rekordbox, in battiti dal primo */
float bg_bar(const trackinfo_t *ti, uint32_t ms);       /* posizione nella battuta di rekordbox, 0..4 */
void  bg_rule(bgview_t *v, float b, int still);         /* battiti dal riferimento -> cella e parte piena; still = pausa o mano sul piatto */
void  bg_draw(uint8_t *o, const bgview_t *v);           /* frame T_DISPRAW (131 byte) */
void  bg_trk(uint8_t *o, int n);                         /* numero di traccia sopra quello del firmware */
void  bg_cues(uint8_t *o, const char *lab, int n, int sel, int inv);   /* pagina dei cue di TIME MODE: blocchi in negativo */
#endif
