/* midi.c - mappa del protocollo §11.4 (canale 1). */
#include "midi.h"

static uint8_t g_on;
static int8_t  last_pc = -1;

int midi_on(void) { return g_on; }
void midi_set(int on) { g_on = on ? 1 : 0; last_pc = -1; }

/* nota per indice tasto (byte*8+bit): -1 = nessuna */
static int note_of(int byte, uint8_t bit)
{
    int b = __builtin_ctz(bit);
    static const int8_t b1[8] = { -1, -1, 29, 28, 27, 30, 31, 32 };      /* bit0..7: -,-,TEXT,TIME,AUTOCUE,MT,RANGE,EJECT */
    static const int8_t b2[8] = { 22, 21, 20, 19, 23, 24, 25, 26 };      /* BEATLOOP,RELOOP,OUT,IN,JET,ZIP,WAH,HOLD */
    static const int8_t b3[8] = { 12, 11, 15, 16, 13, 14, 17, 18 };      /* CUE,PLAY,SREV,SFWD,TRM,TRP,FOM,FOP */
    return byte == 0 ? b1[b] : byte == 1 ? b2[b] : b3[b];
}

void midi_key(int byte, uint8_t bit, int down)
{
    if (!g_on) return;
    int n = note_of(byte, bit); if (n < 0) return;
    uint8_t m[3] = { down ? 0x90 : 0x80, (uint8_t)n, down ? 127 : 0 };
    plat_midi_send(m);
}

void midi_range(uint16_t r)
{
    if (!g_on) return;
    int8_t pc = r == 0x12C ? 0 : r == 0xC8 ? 1 : r == 0x140 ? 2 : 3;
    if (pc == last_pc) return;
    last_pc = pc;
    uint8_t m[3] = { 0xC0, (uint8_t)pc, 0 };
    plat_midi_send(m);
}

void midi_jog(int dir, int ticks)
{
    if (!g_on || ticks <= 0) return;
    if (ticks > 63) ticks = 63;
    uint8_t m[3] = { 0xB0, 16, (uint8_t)(dir > 0 ? 64 + ticks : 64 - ticks) };
    plat_midi_send(m);
}

void midi_rx(const uint8_t *m)
{
    if (!g_on || (m[0] & 0xF0) != 0x90 || m[2] == 0) return;     /* solo Note On: tocco del tasto */
    for (int byte = 0; byte < 3; byte++) for (int b = 0; b < 8; b++)
        if (note_of(byte, (uint8_t)(1u << b)) == m[1]) {
            uint8_t k[3] = { 0, 0, 0 }; k[byte] = (uint8_t)(1u << b);
            midi_app_inject(k[0], k[1], k[2]);
            return;
        }
}
