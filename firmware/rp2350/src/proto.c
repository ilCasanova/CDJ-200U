#include "proto.h"

static uint16_t crc_step(uint16_t c, uint8_t b)
{
    c ^= (uint16_t)b << 8;
    for (int k = 0; k < 8; k++)
        c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    return c;
}

static uint16_t crc_tab[256];
static int crc_tab_ok = 0;
uint16_t proto_crc16(const uint8_t *d, size_t n)
{
    if (!crc_tab_ok) { for (int i = 0; i < 256; i++) crc_tab[i] = crc_step(0, (uint8_t)i); crc_tab_ok = 1; }
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) c = (uint16_t)((c << 8) ^ crc_tab[(uint8_t)((c >> 8) ^ d[i])]);
    return c;
}

void proto_rx_init(proto_rx_t *r)
{
    r->state = 0; r->hn = 0; r->pn = 0; r->cn = 0; r->len = 0;
    r->run = 0xFFFF; r->ok = 0; r->bad = 0;
}

/* Il CRC copre TYPE, LEN e PAYLOAD: si accumula byte per byte mentre arrivano. */
void proto_rx_byte(proto_rx_t *r, uint8_t b, proto_cb cb, void *ctx)
{
    switch (r->state) {
    case 0:                                  /* cerca il sync */
        if (b == PROTO_SYNC) { r->state = 1; r->hn = 0; r->run = 0xFFFF; }
        break;
    case 1:                                  /* TYPE, LEN lo, LEN hi */
        r->hdr[r->hn++] = b;
        r->run = crc_step(r->run, b);
        if (r->hn == 3) {
            r->len = (uint16_t)(r->hdr[1] | (r->hdr[2] << 8));
            if (r->len > PROTO_MAXLEN) { r->bad++; r->state = 0; break; }
            r->pn = 0; r->cn = 0;
            r->state = r->len ? 2 : 3;
        }
        break;
    case 2:                                  /* payload */
        r->buf[r->pn++] = b;
        r->run = crc_step(r->run, b);
        if (r->pn == r->len) { r->state = 3; r->cn = 0; }
        break;
    case 3:                                  /* CRC16 LE */
        r->crc[r->cn++] = b;
        if (r->cn == 2) {
            uint16_t rx = (uint16_t)(r->crc[0] | (r->crc[1] << 8));
            if (rx == r->run) {
                r->ok++;
                if (cb) cb(r->hdr[0], r->buf, r->len, ctx);
            } else {
                r->bad++;
            }
            r->state = 0;
        }
        break;
    }
}

size_t proto_build(uint8_t *out, uint8_t type, const uint8_t *payload, uint16_t len)
{
    out[0] = PROTO_SYNC;
    out[1] = type;
    out[2] = (uint8_t)(len & 0xFF);
    out[3] = (uint8_t)(len >> 8);
    for (uint16_t i = 0; i < len; i++) out[4 + i] = payload ? payload[i] : 0;
    uint16_t c = proto_crc16(&out[1], 3u + len);
    out[4 + len] = (uint8_t)(c & 0xFF);
    out[5 + len] = (uint8_t)(c >> 8);
    return 6u + len;
}
