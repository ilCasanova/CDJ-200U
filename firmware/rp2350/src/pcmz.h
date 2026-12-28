#ifndef PCMZ_H
#define PCMZ_H
#include <stdint.h>
/* Compressione senza perdita di un blocco CD (588 campioni stereo int16, L/R alternati) per la linea verso il CDJ
 * (T_PCMZ 0xA2, patch CDJ >= 187). Flusso di bit MSB-first:
 *   modo(2): 0 = L,R  1 = L,S  2 = R,S  3 = M,S   (S = L-R, M = (L+R)>>1)
 *   per ciascuno dei 2 canali: ordine(2) del predittore fisso (0, 1, 2); 'ordine' campioni iniziali a 17 bit con segno;
 *   8 partizioni (74,73,74,73,74,73,74,73 campioni, la prima senza i campioni iniziali): k(5), poi i residui in Rice:
 *   u = residuo a zigzag, q = u>>k zeri, un 1, k bit bassi. Sempre q + 1 + k <= 25 (il CDJ legge 32 bit alla volta). */
int  pcmz_encode(const int16_t *lr, uint8_t *out);          /* byte scritti (< 2352) o -1 se non conviene */
int  pcmz_decode(const uint8_t *in, int n, int16_t *lr);    /* riferimento (test): 0 ok, -1 flusso non valido */
#endif
