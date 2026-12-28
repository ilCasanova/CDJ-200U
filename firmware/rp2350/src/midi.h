/* midi.h - modo MIDI (USB-C): tasti, range del pitch e jog verso il PC; note dal PC verso i tasti del lettore. */
#ifndef MIDI_H
#define MIDI_H
#include "common.h"

int  midi_on(void);
void midi_set(int on);
void midi_key(int byte, uint8_t bit, int down);       /* da key_event: Note On/Off */
void midi_range(uint16_t range_code);                 /* Program Change al cambio di range */
void midi_jog(int dir, int ticks);                    /* CC 16 relativo */
void midi_rx(const uint8_t *m);                       /* messaggio 3 byte dal PC */

/* piattaforma / app */
void plat_midi_send(const uint8_t *m3);               /* 3 byte, canale 1 */
void midi_app_inject(uint8_t b1, uint8_t b2, uint8_t b3);
#endif
