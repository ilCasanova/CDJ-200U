/* cdj_update.h - aggiornamento del firmware del CDJ-200 dall'RP2350 (lato RP).
 *
 * Modulo indipendente dal resto del firmware dell'RP: legge CDJ_200.HEX dalla
 * chiavetta attraverso una funzione di lettura, parla col CDJ con frame del
 * protocollo (tipo + payload; CRC e 0xA5 li aggiunge chi trasmette).
 * Una sola istanza, nessuna allocazione dinamica, circa 3 KB di RAM.
 *
 * Collegamento con l'applicazione:
 *   cdju_init(send)                  all'avvio
 *   cdju_file(read, size)            quando la chiavetta e' pronta (size 0 = file assente)
 *   cdju_spare(read, size)           file di riserva, sempre leggibile (quello incorporato)
 *   cdju_lost()                      la sorgente e' sparita: se il CDJ aspetta ancora si ricomincia da quello di riserva
 *   cdju_hello(mode, now)            a ogni HELLO del CDJ (dopo aver risposto HELLO_ACK)
 *   cdju_panel(pkt6, now)            a ogni PANEL
 *   cdju_stat(payload, len, now)     a ogni UPD_STAT (tipo 0x07)
 *   cdju_tick(now)                   ogni 1..10 ms
 *   cdju_active()                    != 0: l'aggiornamento e' in corso. L'applicazione non manda
 *                                    altri frame al CDJ e ignora TEXT MODE (niente cambio di modo).
 */
#ifndef CDJ_UPDATE_H
#define CDJ_UPDATE_H
#include <stdint.h>

typedef int  (*cdju_read_fn)(uint32_t off, uint8_t *buf, uint32_t n);   /* byte letti, <0 errore */
typedef void (*cdju_send_fn)(uint8_t type, const uint8_t *payload, uint16_t len);

enum cdju_state {
    CDJU_IDLE = 0, CDJU_CONFIRM, CDJU_ENTER, CDJU_ERASE, CDJU_DATA, CDJU_COMMIT,
    CDJU_REBOOT, CDJU_DONE, CDJU_FAILED, CDJU_MSG
};

void        cdju_init(cdju_send_fn send);
void        cdju_file(cdju_read_fn rd, uint32_t size);
void        cdju_spare(cdju_read_fn rd, uint32_t size);
int         cdju_lost(void);              /* 1 = l'aggiornamento in corso usava quella sorgente */
void        cdju_hello(uint8_t mode, uint32_t now);
void        cdju_panel(const uint8_t *pkt, uint32_t now);
void        cdju_stat(const uint8_t *p, uint16_t len, uint32_t now);
void        cdju_tick(uint32_t now);
int         cdju_active(void);
int         cdju_state(void);
const char *cdju_error(void);
/* controllo del file senza procedura (diagnostica): 0 ok, altrimenti errore (cdju_error) */
int         cdju_check(void);
uint32_t    cdju_image_size(void);
uint32_t    cdju_image_crc(void);
int         cdju_progress(void);          /* 0..100 */
void        cdju_auto(int on);            /* 1 = aggiornamento armato dall RP (ARMUPD): parte senza PLAY */

#endif
