/* Protocollo RP2350 <-> CDJ-200 v0.1/v1.0: frame [0xA5][TYPE][LEN u16 LE][PAYLOAD][CRC16 u16 LE]. */
#ifndef PROTO_H
#define PROTO_H
#include <stdint.h>
#include <stddef.h>

#define PROTO_SYNC   0xA5
#define PROTO_MAXLEN 2400

/* Tipi CDJ -> RP */
#define T_HELLO     0x01
#define T_PANEL     0x02
#define T_STATE     0x03
#define T_DRV       0x04
#define T_RING      0x05
#define T_PONG      0x06
#define T_UPD_STAT  0x07
#define T_RESUME    0x08
#define T_PEEKR     0x09
#define T_BAUDACK   0x0A
#define T_CREDIT    0x0B
#define T_PROBER    0x0C
#define T_DBG       0x0D
#define T_HB        0x0E
#define T_CRASH     0x0F
/* Tipi RP -> CDJ */
#define T_HELLO_ACK 0x80
#define T_TEXT      0x81
#define T_MODE      0x83
#define T_DISPRAW   0x96
#define T_WAVE      0x97
#define T_INJECT    0x84
#define T_PING      0x89
#define T_JOGLED    0xA3   /* u8: LED della jog in USB, 0 = giro, 1 = classici (accesi, lampeggio con la barra; patch >= 216) */
#define T_CUESEL    0xA4   /* u8 1 = selezione del cue aperta / 0 = chiusa, u8 cue scelto (patch >= 223) */
#define T_CDSTOP    0xA5   /* ferma il CD nel lettore vero, prima del disco virtuale (patch >= 223) */
#define T_RINGCMD   0x8F
#define T_PEEK      0x9E
#define T_ARMUPD    0x9B   /* "ARM!": arma l'aggiornamento del CDJ senza tasti (patch >= 148) */
#define T_TMODE     0x98   /* display in TIME col tempo trascorso (patch >= 179) */
#define T_VSPEED    0x9A   /* u16 BE: 0 = normale; 1..0x7FFF = velocita' del firmware x k/256 (patch >= 190);
                              0x8000 + a = velocita' assoluta a/4096, 0x8000 = fermo (patch VINYL_VER, DSP da 0);
                              bit 14 = la stessa velocita' all'indietro, 0xC000 = fermo e prossimo PLAY dal
                              campione della pausa (patch >= 231) */
#define T_SCRATCH   0xA6   /* VINYL (patch >= 233): u8 bit 0 = ricampionatore attivo, bit 1 = al PLAY dal campione della pausa, bit 2 = da fermo;
                              s16 BE velocita' x 4096 (-4x..+4x del tempo del firmware). u8 0 = fine: raggiunge 1x e si toglie */
#define T_CDRESET   0x9F   /* "CD!!": uscita dal modo USB senza riavvio, il CDJ rilegge il lettore vero (patch >= 196) */
#define T_GOTRK     0x99   /* u8 traccia 1..99: il firmware va all'inizio della traccia, come il tasto TRACK (patch >= 190) */
#define T_BAUD      0x9D
#define T_PROBE     0x9C
#define T_FLASH     0x82
#define T_TOC       0x85
#define T_PITCHSHOW 0x86
#define T_MASK      0x87
#define T_KEYMAP    0x88
#define T_ALIVE     0x8A
#define T_BPMCFG    0x8B
#define T_BPMSET    0x8C
#define T_CUELIST   0x8D
#define T_GRID      0x8E
#define T_TRIM      0x95
#define T_PCM       0xA0
#define T_PCMZ      0xA2   /* blocco compresso senza perdita (pcmz.h), patch CDJ >= 187 */
/* MASK: tasti nascosti al firmware */
#define MASK_TRACK  0x01
#define MASK_FOLDER 0x02
#define MASK_JOG    0x04
#define MASK_EJECT  0x08
#define MASK_CUE    0x10
#define MASK_MT     0x20
#define MASK_HOLD   0x40
#define MASK_PLAY   0x80
/* DRV (CDJ -> RP), op */
#define DRV_PLAY  1
#define DRV_PAUSE 2
#define DRV_SEEK  3
#define DRV_SCAN  4
#define DRV_STOP  5
#define DRV_FLUSH 6

uint16_t proto_crc16(const uint8_t *d, size_t n);

typedef void (*proto_cb)(uint8_t type, const uint8_t *payload, uint16_t len, void *ctx);

typedef struct {
    uint8_t  state;              /* 0 cerca 0xA5, 1 intestazione, 2 payload, 3 CRC */
    uint8_t  hdr[3];             /* TYPE, LEN lo, LEN hi */
    uint8_t  hn;
    uint16_t len, pn;
    uint8_t  buf[PROTO_MAXLEN];
    uint8_t  crc[2];
    uint8_t  cn;
    uint16_t run;               /* CRC in corso */
    uint32_t ok, bad;
} proto_rx_t;

void   proto_rx_init(proto_rx_t *r);
void   proto_rx_byte(proto_rx_t *r, uint8_t b, proto_cb cb, void *ctx);
size_t proto_build(uint8_t *out, uint8_t type, const uint8_t *payload, uint16_t len);

#endif
