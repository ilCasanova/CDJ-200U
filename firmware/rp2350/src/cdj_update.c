/* cdj_update.c - aggiornamento del firmware del CDJ-200 dall'RP2350 (lato RP). Vedi cdj_update.h.
 *
 * Procedura (protocollo §21):
 *   HELLO con bit 7 (TEXT MODE + JET tenuti all'accensione, patch >= 226) -> controllo di CDJ_200.HEX -> "PLAY=START"
 *   PLAY -> 0x90 UPD_ENTER -> 0x91 ERASE -> 0x92 DATA (blocchi da 2048, vuoti saltati)
 *   -> 0x93 COMMIT (dimensione, CRC32 con la firma a 0xFF) -> 0x94 REBOOT -> "UPDATE OK"
 * Il file viene letto tre volte: controllo (indice dei blocchi, intestazione), CRC e somme, invio.
 */
#include "cdj_update.h"
#include <string.h>

#define BANKSZ    0x7C000u
#define BLK       2048u
#define NBLK      ((BANKSZ + BLK - 1) / BLK)
#define T_CONFIRM 30000u
#define T_ENTER   3000u
#define T_ERASE   120000u
#define T_DATA    2000u
#define T_COMMIT  20000u
#define T_REBOOT  2000u
#define T_MSG     3000u
#define T_SPARE   20000u                  /* il CDJ nel modo aggiornamento aspetta un comando per 30 s, poi si riavvia */

static const char SIG[16] = {'C','O','P','Y','_','I','N','F','O','R','M','A','T','I','O','N'};
static const char MODEL[16] = {'_','P','I','O','N','E','E','R','_','C','D','J','-','2','0','0'};
static const char MARK[12] = {'C','D','J','2','0','0','U','-','U','P','D','1'};

/* ------------------------------------------------------------------ stato */
static cdju_send_fn g_send;
static cdju_read_fn g_rd;
static uint32_t g_fsize;
static int g_state, g_retry, g_checked, g_armed_seen, g_auto;
void cdju_auto(int on) { g_auto = on; }
static uint32_t g_deadline;
static const char *g_err = "";

static uint32_t im_size, im_crc, im_hp;
static int im_usb;
static uint8_t im_sig[16], im_hpb[4], im_hdr[0x40];
static uint32_t idx_off[NBLK], idx_base[NBLK];
static uint8_t blk_used[(NBLK + 7) / 8];
static uint32_t nblocks, cur_blk, sent_blocks, total_blocks;
static uint8_t buf[4 + BLK];
/* Sorgente sparita a banco cancellato (chiavetta tolta): con 0x94 il CDJ ripartirebbe col firmware di fabbrica. Si ricomincia dal file di riserva, una volta
 * sola. Anche se la chiavetta torna subito: potrebbe essere un'altra. sp: 1 = da controllare, 2 = controllato, 3 = in uso */
static cdju_read_fn g_spare;
static uint32_t g_sparesize, g_rx;
static uint8_t g_lost, g_sp;

/* ------------------------------------------------------------------ lettura bufferizzata */
static uint8_t rb[512];
static uint32_t rb_start, rb_len, rpos;
static int rd_seek(uint32_t off) { rpos = off; rb_len = 0; rb_start = off; return 0; }
static int rd_byte(void) {
    if (rpos >= g_fsize) return -1;
    if (rpos < rb_start || rpos >= rb_start + rb_len) {
        uint32_t n = g_fsize - rpos; if (n > sizeof rb) n = sizeof rb;
        int r = g_rd(rpos, rb, n);
        if (r <= 0) return -2;
        rb_start = rpos; rb_len = (uint32_t)r;
    }
    return rb[rpos++ - rb_start];
}

/* ------------------------------------------------------------------ Intel HEX */
typedef struct { uint8_t type, len; uint32_t addr, line_off; uint8_t d[255]; } rec_t;
static uint32_t hx_base;
static int hexv(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
static int hx_byte(void) {
    int a = hexv(rd_byte()), b = hexv(rd_byte());
    return (a < 0 || b < 0) ? -1 : (a << 4) | b;
}
/* 1 record letto, 0 fine file, -1 errore. Gestisce da solo i record 02/04. */
static int hx_next(rec_t *r) {
    for (;;) {
        int c;
        do { c = rd_byte(); } while (c == '\r' || c == '\n' || c == ' ' || c == '\t' || c == 0x1a);
        if (c == -1) return 0;
        if (c != ':') return -1;
        r->line_off = rpos - 1;
        int n = hx_byte(), ah = hx_byte(), al = hx_byte(), t = hx_byte();
        if (n < 0 || ah < 0 || al < 0 || t < 0) return -1;
        uint8_t sum = (uint8_t)(n + ah + al + t);
        for (int i = 0; i < n; i++) { int v = hx_byte(); if (v < 0) return -1; r->d[i] = (uint8_t)v; sum += (uint8_t)v; }
        int cs = hx_byte(); if (cs < 0) return -1;
        if ((uint8_t)(sum + cs) != 0) return -1;
        r->len = (uint8_t)n; r->type = (uint8_t)t;
        if (t == 0) { r->addr = hx_base + (uint32_t)((ah << 8) | al); return 1; }
        if (t == 1) return 0;
        if (t == 2 && n == 2) hx_base = (uint32_t)((r->d[0] << 8) | r->d[1]) << 4;
        else if (t == 4 && n == 2) hx_base = (uint32_t)((r->d[0] << 8) | r->d[1]) << 16;
        else if (t == 2 || t == 4) return -1;
    }
}

/* ------------------------------------------------------------------ CRC32 (zlib) */
static uint32_t crc32_upd(uint32_t c, uint8_t b) {
    c ^= b;
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    return c;
}
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static void le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* ------------------------------------------------------------------ controllo del file */
static int bad(const char *e) { g_err = e; return -1; }
static uint32_t h(int i) { return be32(im_hdr + 16 + 4 * i); }   /* campi dell'intestazione */

/* passaggio 2: byte per byte, CRC (firma a 0xFF), somme delle sezioni, blocchi non vuoti */
static uint32_t p2_crc, p2_acc, p2_sum[2];
static void p2_feed(uint32_t p, uint8_t b) {
    p2_acc = (p2_acc << 8) | b;
    if ((p & 3) == 3) {
        uint32_t w = p & ~3u;
        for (int s = 0; s < 2; s++) {
            uint32_t src = h(3 * s), n = h(3 * s + 2) - h(3 * s + 1);
            if (w >= src && w < src + n) p2_sum[s] += p2_acc;
        }
    }
    uint8_t cb = (p >= im_hp && p < im_hp + 16) ? 0xFF : b;
    p2_crc = crc32_upd(p2_crc, cb);
    if (cb != 0xFF) blk_used[p / BLK / 8] |= (uint8_t)(1u << (p / BLK % 8));
}

int cdju_check(void) {
    rec_t r; int k;
    g_checked = 0;
    if (!g_rd || !g_fsize) return bad("file assente");
    /* passaggio 1: ordine, dimensione, indice dei blocchi, modello, intestazione, marcatore */
    for (uint32_t i = 0; i < NBLK; i++) idx_off[i] = 0xFFFFFFFFu;
    memset(im_sig, 0, sizeof im_sig); memset(im_hpb, 0xFF, sizeof im_hpb); memset(im_hdr, 0, sizeof im_hdr);
    im_size = 0; im_usb = 0; im_hp = 0xFFFFFFFFu;
    uint32_t end = 0, mk = 0, hp_known = 0;
    rd_seek(0); hx_base = 0;
    while ((k = hx_next(&r)) == 1) {
        if (r.addr < end) return bad("indirizzi del file non in ordine");
        if (r.addr + r.len > BANKSZ) return bad("immagine troppo grande per il banco 1");
        if (r.len)
            for (uint32_t b = r.addr / BLK; b <= (r.addr + r.len - 1) / BLK; b++)
                if (idx_off[b] == 0xFFFFFFFFu) { idx_off[b] = r.line_off; idx_base[b] = hx_base; }
        if (r.addr > end) mk = 0;                         /* buco: il marcatore non puo' attraversarlo */
        for (uint32_t i = 0; i < r.len; i++) {
            uint32_t p = r.addr + i; uint8_t b = r.d[i];
            if (p >= 8 && p < 24) im_sig[p - 8] = b;
            if (p >= 0x18 && p < 0x1C) { im_hpb[p - 0x18] = b; if (p == 0x1B) { im_hp = be32(im_hpb); hp_known = 1; } }
            if (hp_known && p >= im_hp && p < im_hp + 0x40) im_hdr[p - im_hp] = b;
            if (!im_usb) { mk = (b == (uint8_t)MARK[mk]) ? mk + 1 : (b == (uint8_t)MARK[0]); if (mk == sizeof MARK) im_usb = 1; }
        }
        end = r.addr + r.len;
    }
    if (k < 0) return bad("riga HEX non valida (checksum o formato)");
    im_size = (end + 3) & ~3u;
    if (memcmp(im_sig, MODEL, 16)) return bad("non e' un firmware CDJ-200");
    if (!hp_known || (im_hp & 3) || im_hp < 0x40 || im_hp + 0x40 > im_size) return bad("puntatore all'intestazione non valido");
    if (memcmp(im_hdr, SIG, 16)) return bad("intestazione COPY_INFORMATION assente");
    /* sezioni: 0 = SDRAM, 1 = SRAM; BSS; ingresso */
    static const uint32_t lo[2] = {0x30000000u, 0x10000000u}, hi[2] = {0x307F0000u, 0x10018000u};
    for (int s = 0; s < 2; s++) {
        uint32_t src = h(3 * s), dst = h(3 * s + 1), e = h(3 * s + 2);
        if (e < dst || ((e - dst) & 3) || (src & 3) || dst < lo[s] || e > hi[s] || src > im_size || src + (e - dst) > im_size)
            return bad("sezione non valida nell'intestazione");
        if (im_hp < src + (e - dst) && src < im_hp + 16) return bad("intestazione dentro una sezione");
    }
    if (h(6) < 0x30000000u || h(7) < h(6) || h(7) > 0x307F0000u || ((h(7) - h(6)) & 3)) return bad("BSS non valida");
    if (h(8) < h(1) || h(8) >= h(2)) return bad("punto di ingresso non valido");
    /* passaggio 2 */
    memset(blk_used, 0, sizeof blk_used);
    p2_crc = 0xFFFFFFFFu; p2_acc = 0; p2_sum[0] = p2_sum[1] = 0;
    uint32_t pos = 0;
    rd_seek(0); hx_base = 0;
    while ((k = hx_next(&r)) == 1) {
        while (pos < r.addr) p2_feed(pos++, 0xFF);
        for (uint32_t i = 0; i < r.len; i++) p2_feed(pos++, r.d[i]);
    }
    if (k < 0) return bad("file cambiato durante la lettura");
    while (pos < im_size) p2_feed(pos++, 0xFF);
    im_crc = ~p2_crc;
    if (p2_sum[0] != h(9) || p2_sum[1] != h(10)) return bad("somma di controllo delle sezioni errata");
    nblocks = (im_size + BLK - 1) / BLK; total_blocks = 0;
    for (uint32_t b = 0; b < nblocks; b++) if (blk_used[b / 8] >> (b % 8) & 1) total_blocks++;
    g_checked = 1; g_err = "";
    return 0;
}

/* blocco b nell'immagine (firma a 0xFF): buf[4..], restituisce la lunghezza o 0 */
static uint32_t load_block(uint32_t b) {
    uint32_t bs = b * BLK, be = bs + BLK; rec_t r; int k;
    if (g_lost) return 0;
    if (be > im_size) be = im_size;
    memset(buf + 4, 0xFF, BLK);
    if (idx_off[b] != 0xFFFFFFFFu) {
        rd_seek(idx_off[b]); hx_base = idx_base[b];
        while ((k = hx_next(&r)) == 1 && r.addr < be)
            for (uint32_t i = 0; i < r.len; i++) {
                uint32_t p = r.addr + i;
                if (p >= bs && p < be) buf[4 + p - bs] = r.d[i];
            }
        if (k < 0) return 0;
    }
    for (uint32_t p = im_hp; p < im_hp + 16; p++) if (p >= bs && p < be) buf[4 + p - bs] = 0xFF;
    le32(buf, bs);
    return be - bs;
}

/* ------------------------------------------------------------------ procedura */
static const char *g_last = 0;          /* ultimo testo: ripetuto ogni secondo (il CDJ puo' perdere un frame) */
static uint32_t g_last_t = 0;
static void text(const char *s) {
    uint8_t p[12]; uint8_t n = 0;
    g_last = s; g_last_t = 0;
    while (s[n] && n < 10) { p[2 + n] = (uint8_t)s[n]; n++; }
    p[0] = 0; p[1] = n;
    g_send(0x81, p, (uint16_t)(2 + n));
}
static void go(int st, uint32_t now, uint32_t t) { g_state = st; g_deadline = now + t; }
static void msg(const char *s, uint32_t now) { text(s); go(CDJU_MSG, now, T_MSG); }
static void fail(const char *e, uint32_t now) {
    g_err = e;
    if (g_state >= CDJU_ERASE && g_state <= CDJU_COMMIT) g_send(0x94, 0, 0);   /* il CDJ e' nel modo aggiornamento */
    go(CDJU_FAILED, now, 0);
}
static int send_block(uint32_t now) {
    uint32_t n;
    while (cur_blk < nblocks && !(blk_used[cur_blk / 8] >> (cur_blk % 8) & 1)) cur_blk++;
    if (cur_blk >= nblocks) return 0;
    n = load_block(cur_blk);
    if (!n) {
        if (!g_sp && g_spare && g_rd != g_spare) { g_sp = 1; g_deadline = now; }
        else fail("lettura del file fallita", now);
        return -1;
    }
    g_send(0x92, buf, (uint16_t)(4 + n));
    g_deadline = now + T_DATA;
    return 1;
}
static void spare(uint32_t now) {
    if (g_sp == 1) { cdju_file(g_spare, g_sparesize); g_sp = 2; g_deadline = now; if (cdju_check()) fail(g_err, now); return; }   /* fino a ~1 s: l'ora si rilegge al giro dopo */
    if (now - g_rx > T_SPARE) { fail("chiavetta tolta", now); return; }
    g_sp = 3; g_send(0x91, 0, 0); go(CDJU_ERASE, now, T_ERASE);
}
static void send_commit(uint32_t now) {
    uint8_t p[8]; le32(p, im_size); le32(p + 4, im_crc);
    g_send(0x93, p, 8); go(CDJU_COMMIT, now, T_COMMIT);
}

void cdju_init(cdju_send_fn send) { g_send = send; g_state = CDJU_IDLE; g_err = ""; g_armed_seen = 0; }
void cdju_file(cdju_read_fn rd, uint32_t size) { g_rd = rd; g_fsize = rd ? size : 0; g_checked = 0; g_lost = 0; }
void cdju_spare(cdju_read_fn rd, uint32_t size) { g_spare = rd; g_sparesize = size; }
int cdju_lost(void) {
    if (g_lost || g_rd == g_spare || g_state > CDJU_DATA) return 0;     /* dal commit in poi il file non serve piu' */
    g_lost = 1;
    return 1;
}
int cdju_active(void) { return g_state >= CDJU_CONFIRM && g_state <= CDJU_REBOOT; }
int cdju_state(void) { return g_state; }
const char *cdju_error(void) { return g_err; }
uint32_t cdju_image_size(void) { return im_size; }
uint32_t cdju_image_crc(void) { return im_crc; }
int cdju_progress(void) { return total_blocks ? (int)(sent_blocks * 100 / total_blocks) : 0; }

void cdju_hello(uint8_t mode, uint32_t now) {
    int armed = (mode & 0x80) != 0;
    if (!armed) {
        g_armed_seen = 0;
        if (g_state == CDJU_DONE) msg("UPDATE OK", now);
        else if (g_state == CDJU_FAILED) msg("UPD ERROR", now);
        return;
    }
    if (g_armed_seen || g_state != CDJU_IDLE) return;
    g_armed_seen = 1;
    if (!g_rd || !g_fsize) { g_err = "file assente"; msg("NO FILE", now); return; }
    if (cdju_check()) { msg("FILE ERROR", now); return; }
    g_sp = 0;
    text(im_usb ? "PLAY=START" : "PLAY=ORIG");
    go(CDJU_CONFIRM, now, T_CONFIRM);
    if (g_auto) {                                        /* armato dall'RP (console 'U'): niente PLAY */
        static const uint8_t m[4] = {'U', 'P', 'D', '!'};
        g_auto = 0; g_send(0x90, m, 4); g_retry = 0; go(CDJU_ENTER, now, T_ENTER);
    }
}

void cdju_panel(const uint8_t *k, uint32_t now) {
    if (g_state != CDJU_CONFIRM || (k[0] & 0x1F) != 0x15) return;
    if (k[3] & 0x02) {                                   /* PLAY/PAUSE: conferma */
        static const uint8_t m[4] = {'U', 'P', 'D', '!'};
        g_send(0x90, m, 4); g_retry = 0; go(CDJU_ENTER, now, T_ENTER);
    } else if ((k[1] & ~0x04) || (k[2] & ~0x10) || k[3]) {         /* altro tasto: annulla */
        msg("CANCELLED", now);
    }
}

void cdju_stat(const uint8_t *p, uint16_t len, uint32_t now) {
    if (len < 6) return;
    uint8_t cmd = p[0], st = p[1];
    uint32_t val = (uint32_t)p[2] | ((uint32_t)p[3] << 8) | ((uint32_t)p[4] << 16) | ((uint32_t)p[5] << 24);
    static const char *E[] = {"ok", "?", "argomenti", "flash sconosciuta", "cancellazione", "scrittura", "rilettura",
                              "CRC dell'immagine", "intestazione", "somma di sezione", "non cancellato", "non armato", "comando sconosciuto"};
    const char *es = st < sizeof E / sizeof *E ? E[st] : "?";
    g_rx = now;
    if (g_sp == 1 || g_sp == 2) return;                  /* risposta a un invio prima della riserva */
    switch (g_state) {
    case CDJU_ENTER:
        if (cmd != 0x90) return;
        if (st) { g_err = es; go(CDJU_FAILED, now, 0); if (st == 3) g_send(0x94, 0, 0); return; }
        g_send(0x91, 0, 0); go(CDJU_ERASE, now, T_ERASE);
        return;
    case CDJU_ERASE:
        if (cmd != 0x91) return;
        if (st) { fail(es, now); return; }
        cur_blk = 0; sent_blocks = 0; g_retry = 0; g_state = CDJU_DATA;
        if (send_block(now) == 0) send_commit(now);
        return;
    case CDJU_DATA: {
        if (cmd != 0x92) return;
        if (st) { fail(es, now); return; }
        uint32_t e = cur_blk * BLK + BLK; if (e > im_size) e = im_size;
        if (val != e) return;                            /* risposta a un invio precedente */
        cur_blk++; sent_blocks++; g_retry = 0;
        int r = send_block(now);
        if (r == 0) send_commit(now);
        return; }
    case CDJU_COMMIT:
        if (cmd != 0x93) return;
        if (st) { fail(es, now); return; }
        g_send(0x94, 0, 0); go(CDJU_REBOOT, now, T_REBOOT);
        return;
    case CDJU_REBOOT:
        if (cmd == 0x94) go(CDJU_DONE, now, 0);
        return;
    }
}

void cdju_tick(uint32_t now) {
    if ((g_state == CDJU_CONFIRM || g_state == CDJU_MSG) && g_last) {
        if (!g_last_t) g_last_t = now;                      /* primo invio appena fatto: si ripete dopo 1 s */
        else if (now - g_last_t >= 1000) { const char *t = g_last; text(t); g_last_t = now; }
    }
    if ((int32_t)(now - g_deadline) <= 0) return;
    switch (g_state) {
    case CDJU_CONFIRM: msg("CANCELLED", now); break;
    case CDJU_MSG: { uint8_t z[2] = {0, 0}; g_send(0x81, z, 2); g_send(0x81, z, 2); g_send(0x81, z, 2); g_last = 0; g_state = CDJU_IDLE; break; }
    case CDJU_ENTER:
        if (g_retry++ < 3) { static const uint8_t m[4] = {'U', 'P', 'D', '!'}; g_send(0x90, m, 4); g_deadline = now + T_ENTER; }
        else { g_err = "il CDJ non risponde"; go(CDJU_FAILED, now, 0); }
        break;
    case CDJU_DATA:
        if (g_sp == 1 || g_sp == 2) spare(now);
        else if (g_retry++ < 5) send_block(now);
        else fail("blocco non confermato", now);
        break;
    case CDJU_ERASE: fail("cancellazione senza risposta", now); break;
    case CDJU_COMMIT: fail("commit senza risposta", now); break;
    case CDJU_REBOOT: go(CDJU_DONE, now, 0); break;
    }
}
