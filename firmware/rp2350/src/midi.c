/* midi.c - mappa del protocollo §11.4 (canale 1). */
#include "midi.h"

static uint8_t g_on;
static int8_t  last_pc = -1;

int midi_on(void) { return g_on; }

/* nota per indice tasto (byte*8+bit): -1 = nessuna */
static int note_of(int byte, uint8_t bit)
{
    int b = __builtin_ctz(bit);
    static const int8_t b1[8] = { -1, -1, 29, 28, 27, 30, 31, 32 };      /* bit0..7: -,-,TEXT,TIME,AUTOCUE,MT,RANGE,EJECT */
    static const int8_t b2[8] = { 22, 21, 20, 19, 23, 24, 25, 26 };      /* BEATLOOP,RELOOP,OUT,IN,JET,ZIP,WAH,HOLD */
    static const int8_t b3[8] = { 12, 11, 15, 16, 13, 14, 17, 18 };      /* CUE,PLAY,SREV,SFWD,TRM,TRP,FOM,FOP */
    return byte == 0 ? b1[b] : byte == 1 ? b2[b] : b3[b];
}

static uint8_t held[3];                               /* note accese: allo spegnimento si chiudono (il rilascio non arriverebbe piu') */
void midi_set(int on)
{
    if (!on) for (int i = 0; i < 24; i++) if (held[i >> 3] >> (i & 7) & 1) midi_key(i >> 3, (uint8_t)(1u << (i & 7)), 0);
    g_on = on ? 1 : 0; last_pc = -1;
}
void midi_key(int byte, uint8_t bit, int down)
{
    if (!g_on) return;
    int n = note_of(byte, bit); if (n < 0) return;
    if (down) held[byte] |= bit; else held[byte] &= (uint8_t)~bit;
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
