/* link.h - collegamento CN106 con il CDJ (core 0): frame del protocollo, 115200 a interrupt oppure fino a
 * 1,8432 Mbaud con il CDJ che riceve a DMA (credito cumulativo, §33). */
#ifndef LINK_H
#define LINK_H
#include "common.h"

void     link_init(void);
void     link_drain(void);                                    /* legge fino alla fine dell'invio in corso */
void     link_poll(void);                                     /* riceve e chiama app_frame() */
uint32_t link_tx_bytes(int pcm);
void     link_idle_sample(int nodata);  /* diagnostica: linea ferma con credito (nodata: il DSP non aveva dati) */
uint32_t link_spare_ms(void);        /* attesa della linea negli invii: margine del core 0 */
uint32_t link_idle_ms(int nodata);  /* byte trasmessi dall'avvio (pcm != 0: solo blocchi audio) */
void     link_gaps(uint32_t g[4]);   /* diagnostica dall'ultima chiamata: blocchi a linea piena, us di linea ferma (somma, massimo), us per prepararli (somma) */
uint32_t g_link_wait_ms(void);   /* ms passati ad aspettare il credito del CDJ */
void     link_send(uint8_t type, const uint8_t *p, uint16_t n);
int      link_set_speed(uint8_t div, uint8_t dma);           /* 16 = 115200 a interrupt, 1 = 1,8432 Mbaud; 1 = ok */
uint8_t  link_div(void);
uint8_t  link_dma(void);
uint32_t link_credit(void);                                   /* byte che si possono mandare senza aspettare */
void     link_stats(char *out, int max);
void     link_peek(uint32_t addr, uint8_t n);                 /* diagnostica: PEEK, risposta in app_frame */
void     link_autobaud(int on);
void     link_nopace(int on);                                 /* aggiornamento: il CDJ legge a polling, niente pause tra i byte */                               /* ricerca della velocita' se il CDJ tace (no durante l'aggiornamento) */
extern volatile uint32_t link_rx_ok, link_rx_bad, link_tx_frames, link_resync, link_lost;

/* fornita dall'applicazione */
void app_frame(uint8_t type, const uint8_t *p, uint16_t n);

#endif
