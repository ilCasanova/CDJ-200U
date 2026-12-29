/* midi.h - modo MIDI (USB-C): tasti, range del pitch e jog verso il PC. Solo in modo CD; il lettore non risponde ai comandi (patch >= 237). */
#ifndef MIDI_H
#define MIDI_H
#include "common.h"

int  midi_on(void);
void midi_set(int on);
void midi_key(int byte, uint8_t bit, int down);       /* da key_event: Note On/Off */
void midi_range(uint16_t range_code);                 /* Program Change al cambio di range */
void midi_jog(int dir, int ticks);                    /* CC 16 relativo */

/* piattaforma / app */
void plat_midi_send(const uint8_t *m3);               /* 3 byte, canale 1 */
#endif
