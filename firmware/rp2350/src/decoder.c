/* decoder.c - WAV/AIFF, FLAC e MP3 con dr_libs, letti con FatFs. Uscita stereo 16 bit. */
#include "decoder.h"
#include "vfs.h"
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>

#define DR_WAV_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#define DR_FLAC_NO_STDIO
#define DR_MP3_NO_STDIO
#define DR_FLAC_NO_OGG
/* CRC attivo: serve alla ricerca binaria di dr_flac (senza, un salto indietro rileggeva il FLAC dall'inizio: secondi) */
#define DR_WAV_NO_WCHAR
#define DR_FLAC_NO_WCHAR
#define DR_MP3_NO_SIMD
#define DR_FLAC_NO_SIMD
#define DRWAV_ASSERT(x)
#define DRFLAC_ASSERT(x)
#define DRMP3_ASSERT(x)
#include "dr_wav.h"
#include "dr_flac.h"
#include "dr_mp3.h"

volatile uint32_t g_seek_ms, g_seek_max, g_seek_n, g_io_rd, g_is_ok, g_is_fail, g_is_probe;   /* durata dell'ultima ricerca nel file, massima, quante */

uint8_t g_dec_fast;
static const void *isc_fl;                                     /* memoria delle sonde FLAC (flac_iseek) */
#define ISC_N 128
static struct { uint32_t b, p; } isc[ISC_N];                /* 2.66t115: a 32 bit (file FAT32 < 4 GB), 1 KB in piu' di heap per aprire i FLAC */
static uint32_t isc_n, isc_w;
static void isc_add(uint64_t b, uint64_t p)
{
    for (uint32_t i = 0; i < isc_n; i++) if (isc[i].b == b) { isc[i].p = p; return; }
    isc[isc_w].b = (uint32_t)b; isc[isc_w].p = (uint32_t)p; isc_w = (isc_w + 1) % ISC_N; if (isc_n < ISC_N) isc_n++;
}
/* 2.66t112: dove iniziano nel file gli ultimi blocchi FLAC decodificati (di seguito). Al salto passano alla memoria delle sonde: tornare
 * al brano dopo un cue preparato, o proseguire da un cue, costa una lettura sola invece di una ricerca intera. */
#define FRM_N 8
static struct { uint32_t b, p; } frm[FRM_N];
static uint32_t frm_n;
static void flac_mark(dec_t *d, const drflac *fl)              /* prima di leggere, con il blocco FLAC finito: il flusso e' sul prossimo */
{
    const drflac_bs *bs = &fl->bs;
    if (!d->io.cached) return;
    if (isc_fl != fl) { isc_fl = fl; isc_n = isc_w = frm_n = 0; }
    uint32_t unread = (uint32_t)(DRFLAC_CACHE_L2_LINES_REMAINING(bs) * sizeof(drflac_cache_t) + bs->unalignedByteCount + DRFLAC_CACHE_L1_BITS_REMAINING(bs) / 8);
    frm[frm_n % FRM_N].b = d->io.vpos - d->io.base - unread; frm[frm_n % FRM_N].p = (uint32_t)fl->currentPCMFrame; frm_n++;
}
/* ---------------- I/O su FatFs ---------------- */
/* Lettura anticipata a blocchi da 16 KB allineati al settore: ogni comando USB (PIO-USB, ~3 ms fissi) porta
 * molti piu' dati che coi 4 KB di dr_flac spezzati sui settori. Un solo buffer, del decio che l'ha riempito. */
#define IOC_SIZE 16384
static uint8_t  ioc_buf[IOC_SIZE];
static decio_t *ioc_own;
static uint32_t ioc_start, ioc_len, ioc_small;              /* sonde della ricerca: 4 KB per lettura */
static size_t io_read(void *u, void *buf, size_t n)
{
    decio_t *io = (decio_t *)u; UINT got = 0;
    if (!io->cached) {
        if (f_read(&io->f, buf, (UINT)n, &got) != FR_OK) return 0;
        return got;
    }
    size_t done = 0;
    while (n) {
        if (ioc_own != io || io->vpos < ioc_start || io->vpos >= ioc_start + ioc_len) {
            if (io->vpos >= io->fsize) break;
            uint32_t st = io->vpos & ~511u;
            ioc_own = NULL;
            if (f_lseek(&io->f, st) != FR_OK || f_read(&io->f, ioc_buf, ioc_small ? 4096 : IOC_SIZE, &got) != FR_OK) return done;
            g_io_rd += got;
            ioc_own = io; ioc_start = st; ioc_len = got;
            if (io->vpos >= ioc_start + ioc_len) break;
        }
        uint32_t off = io->vpos - ioc_start, m = ioc_len - off;
        if (m > n) m = (uint32_t)n;
        memcpy((uint8_t *)buf + done, ioc_buf + off, m);
        done += m; n -= m; io->vpos += m;
    }
    return done;
}
static uint32_t io_tell(decio_t *io) { return io->cached ? io->vpos : (uint32_t)f_tell(&io->f); }
static int io_seek_abs(decio_t *io, int64_t off)
{
    if (off < 0) off = 0;
    if ((uint64_t)off > io->fsize) off = io->fsize;
    if (io->cached) { io->vpos = (uint32_t)off; return 1; }
    return f_lseek(&io->f, (FSIZE_t)off) == FR_OK;
}
static int io_seek(decio_t *io, int off, int origin)
{
    int64_t cur = (int64_t)io_tell(io);
    int64_t t = origin == 0 ? (int64_t)io->base + off : origin == 1 ? cur + off : (int64_t)io->fsize + off;
    if (t < (int64_t)io->base) t = io->base;
    return io_seek_abs(io, t);
}
static drwav_bool32 wav_seek(void *u, int off, drwav_seek_origin o) { return io_seek(u, off, o == DRWAV_SEEK_SET ? 0 : o == DRWAV_SEEK_CUR ? 1 : 2); }
static drflac_bool32 flac_seek(void *u, int off, drflac_seek_origin o) { return io_seek(u, off, o == DRFLAC_SEEK_SET ? 0 : o == DRFLAC_SEEK_CUR ? 1 : 2); }
static drwav_bool32 wav_tell(void *u, drwav_int64 *c) { decio_t *io = u; *c = (drwav_int64)io_tell(io) - io->base; return 1; }
static drflac_bool32 flac_tell(void *u, drflac_int64 *c) { decio_t *io = u; *c = (drflac_int64)io_tell(io) - io->base; return 1; }

static int io_open(decio_t *io, const char *path)
{
    if (f_open(&io->f, path, FA_READ) != FR_OK) return -1;
    io->base = 0; io->fsize = (uint32_t)f_size(&io->f); io->vpos = 0; io->cached = 0;
    if (ioc_own == io) ioc_own = NULL;                         /* stesso decio riaperto: il buffer non vale piu' */
    return 0;
}

/* ---------------- nomi ---------------- */
static int ext_is(const char *name, const char *ext)
{
    size_t n = strlen(name), e = strlen(ext);
    if (n <= e) return 0;
    for (size_t i = 0; i < e; i++) if (tolower((unsigned char)name[n - e + i]) != ext[i]) return 0;
    return 1;
}
int dec_fmt_from_name(const char *name)
{
    if (name[0] == '.') return FMT_NONE;                 /* ._* di macOS e file nascosti */
    if (ext_is(name, ".wav") || ext_is(name, ".aif") || ext_is(name, ".aiff")) return FMT_WAV;
    if (ext_is(name, ".flac")) return FMT_FLAC;
    if (ext_is(name, ".mp3")) return FMT_MP3;
    return FMT_NONE;
}


/* ---------------- tag (titolo e artista) ---------------- */
static uint32_t rd_le32(const uint8_t *b) { return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24); }
static uint32_t rd_be32(const uint8_t *b) { return ((uint32_t)b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]; }
static void put_cp(char *dst, int max, int *n, uint32_t cp)
{
    if (cp < 0x20 && cp != 0) cp = ' ';
    if (cp == 0) return;
    if (cp < 0x80) { if (*n < max - 1) dst[(*n)++] = (char)cp; }
    else if (cp < 0x800) { if (*n < max - 2) { dst[(*n)++] = (char)(0xC0 | (cp >> 6)); dst[(*n)++] = (char)(0x80 | (cp & 63)); } }
    else if (*n < max - 3) { dst[(*n)++] = (char)(0xE0 | (cp >> 12)); dst[(*n)++] = (char)(0x80 | ((cp >> 6) & 63)); dst[(*n)++] = (char)(0x80 | (cp & 63)); }
}
/* testo ID3 (codifica 0 Latin-1, 1 UTF-16 con BOM, 2 UTF-16BE, 3 UTF-8) in UTF-8 */
static void id3_text(char *dst, int max, const uint8_t *b, int n)
{
    int o = 0; dst[0] = 0;
    if (n < 1) return;
    int enc = b[0]; b++; n--;
    if (enc == 0) { for (int i = 0; i < n && b[i]; i++) put_cp(dst, max, &o, b[i]); }
    else if (enc == 1 || enc == 2) {
        int le = 0, i = 0;
        if (enc == 1 && n >= 2) { if (b[0] == 0xFF && b[1] == 0xFE) { le = 1; i = 2; } else if (b[0] == 0xFE && b[1] == 0xFF) i = 2; }
        for (; i + 1 < n; i += 2) { uint32_t c = le ? (b[i] | (b[i + 1] << 8)) : ((b[i] << 8) | b[i + 1]); if (!c) break; put_cp(dst, max, &o, c); }
    } else { for (int i = 0; i < n && b[i]; i++) { if (o < max - 1) dst[o++] = (char)b[i]; } }
    dst[o] = 0;
}
static void set_tag(char *dst, int max, const char *src) { if (src[0] && !dst[0]) { strncpy(dst, src, (size_t)max - 1); dst[max - 1] = 0; } }
static int read_exact(FIL *f, void *b, UINT n) { UINT g = 0; return f_read(f, b, n, &g) == FR_OK && g == n; }

static int tags_mp3(FIL *f, char *title, int tmax, char *artist, int amax)
{
    uint8_t h[10];
    if (!read_exact(f, h, 10) || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4) return 0;
    int ver = h[3];
    uint32_t total = ((uint32_t)(h[6] & 127) << 21) | ((uint32_t)(h[7] & 127) << 14) | ((uint32_t)(h[8] & 127) << 7) | (h[9] & 127), pos = 0;
    if (h[5] & 0x40) {                                   /* intestazione estesa */
        uint8_t e[4]; if (!read_exact(f, e, 4)) return 0;
        uint32_t es = ver == 4 ? (((uint32_t)(e[0] & 127) << 21) | ((uint32_t)(e[1] & 127) << 14) | ((uint32_t)(e[2] & 127) << 7) | (e[3] & 127)) : rd_be32(e) + 4;
        if (es < 4 || es > total) return 0;
        f_lseek(f, 10 + (es > 4 ? es : 4)); pos = es > 4 ? es : 4;
    }
    int idl = ver == 2 ? 3 : 4, hl = ver == 2 ? 6 : 10, got = 0;
    uint8_t buf[200];
    while (pos + hl <= total && !(title[0] && artist[0])) {
        uint8_t fh[10];
        if (!read_exact(f, fh, (UINT)hl) || !fh[0]) break;
        uint32_t sz;
        if (ver == 2) sz = ((uint32_t)fh[3] << 16) | (fh[4] << 8) | fh[5];
        else if (ver == 3) sz = rd_be32(fh + 4);
        else sz = ((uint32_t)(fh[4] & 127) << 21) | ((uint32_t)(fh[5] & 127) << 14) | ((uint32_t)(fh[6] & 127) << 7) | (fh[7] & 127);
        if (pos + hl + sz > total) break;
        int is_t = idl == 3 ? !memcmp(fh, "TT2", 3) : !memcmp(fh, "TIT2", 4);
        int is_a = idl == 3 ? !memcmp(fh, "TP1", 3) : !memcmp(fh, "TPE1", 4);
        if ((is_t || is_a) && sz > 1) {
            uint32_t n = sz < sizeof buf ? sz : (uint32_t)sizeof buf;
            if (!read_exact(f, buf, n)) break;
            char tmp[96]; id3_text(tmp, sizeof tmp, buf, (int)n);
            if (is_t) set_tag(title, tmax, tmp); else set_tag(artist, amax, tmp);
            got = 1;
            if (sz > n) f_lseek(f, f_tell(f) + (sz - n));
        } else f_lseek(f, f_tell(f) + sz);
        pos += (uint32_t)hl + sz;
    }
    return got;
}
static int tags_flac(FIL *f, char *title, int tmax, char *artist, int amax)
{
    uint8_t h[4];
    if (!read_exact(f, h, 4) || memcmp(h, "fLaC", 4)) return 0;
    int got = 0;
    for (int blk = 0; blk < 32; blk++) {
        if (!read_exact(f, h, 4)) break;
        uint32_t len = ((uint32_t)h[1] << 16) | (h[2] << 8) | h[3]; int last = h[0] & 0x80, type = h[0] & 0x7F;
        FSIZE_t end = f_tell(f) + len;
        if (type == 4) {
            uint8_t b[4];
            if (!read_exact(f, b, 4)) break;
            uint32_t vl = rd_le32(b); f_lseek(f, f_tell(f) + vl);
            if (!read_exact(f, b, 4)) break;
            uint32_t cnt = rd_le32(b);
            for (uint32_t i = 0; i < cnt && f_tell(f) + 4 <= end; i++) {
                if (!read_exact(f, b, 4)) break;
                uint32_t l = rd_le32(b);
                uint8_t cm[160]; uint32_t n = l < sizeof cm - 1 ? l : (uint32_t)sizeof cm - 1;
                if (!read_exact(f, cm, n)) break;
                cm[n] = 0; if (l > n) f_lseek(f, f_tell(f) + (l - n));
                char *eq = strchr((char *)cm, '='); if (!eq) continue;
                *eq = 0;
                if (!strcasecmp((char *)cm, "TITLE")) { set_tag(title, tmax, eq + 1); got = 1; }
                else if (!strcasecmp((char *)cm, "ARTIST")) { set_tag(artist, amax, eq + 1); got = 1; }
            }
            break;
        }
        if (last) break;
        f_lseek(f, end);
    }
    return got;
}
static int tags_wav(FIL *f, char *title, int tmax, char *artist, int amax)
{
    uint8_t h[12];
    if (!read_exact(f, h, 12)) return 0;
    int riff = !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4), form = !memcmp(h, "FORM", 4) && (!memcmp(h + 8, "AIFF", 4) || !memcmp(h + 8, "AIFC", 4));
    if (!riff && !form) return 0;
    int got = 0;
    for (int n = 0; n < 64; n++) {
        uint8_t c[8];
        if (!read_exact(f, c, 8)) break;
        uint32_t len = riff ? rd_le32(c + 4) : rd_be32(c + 4);
        FSIZE_t next = f_tell(f) + len + (len & 1);
        if (riff && !memcmp(c, "LIST", 4) && len >= 4) {
            uint8_t t[4]; if (!read_exact(f, t, 4)) break;
            if (!memcmp(t, "INFO", 4)) {
                FSIZE_t e = f_tell(f) + len - 4;
                while (f_tell(f) + 8 <= e) {
                    uint8_t s[8]; if (!read_exact(f, s, 8)) break;
                    uint32_t l = rd_le32(s + 4); uint8_t v[96]; uint32_t k = l < sizeof v - 1 ? l : (uint32_t)sizeof v - 1;
                    if (!read_exact(f, v, k)) break;
                    v[k] = 0; f_lseek(f, f_tell(f) + (l - k) + (l & 1));
                    if (!memcmp(s, "INAM", 4)) { set_tag(title, tmax, (char *)v); got = 1; }
                    else if (!memcmp(s, "IART", 4)) { set_tag(artist, amax, (char *)v); got = 1; }
                }
            }
        } else if (form && (!memcmp(c, "NAME", 4) || !memcmp(c, "AUTH", 4))) {
            uint8_t v[96]; uint32_t k = len < sizeof v - 1 ? len : (uint32_t)sizeof v - 1;
            if (!read_exact(f, v, k)) break;
            v[k] = 0;
            if (!memcmp(c, "NAME", 4)) set_tag(title, tmax, (char *)v); else set_tag(artist, amax, (char *)v);
            got = 1;
        }
        if (next > f_size(f)) break;
        f_lseek(f, next);
        if (got && title[0] && artist[0]) break;
    }
    return got;
}
/* Titolo e artista dai tag del file (UTF-8). Ritorna 1 se ne ha trovato qualcuno. */
int dec_tags(const char *path, int fmt, char *title, int tmax, char *artist, int amax)
{
    static FIL tf; int r = 0;
    title[0] = 0; artist[0] = 0;
    if (f_open(&tf, path, FA_READ) != FR_OK) return 0;
    if (fmt == FMT_MP3) r = tags_mp3(&tf, title, tmax, artist, amax);
    else if (fmt == FMT_FLAC) r = tags_flac(&tf, title, tmax, artist, amax);
    else if (fmt == FMT_WAV) r = tags_wav(&tf, title, tmax, artist, amax);
    f_close(&tf);
    return r;
}

/* ---------------- MP3: intestazioni ---------------- */
static const uint16_t br_tab[2][16] = {
    { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 },     /* MPEG1 layer III */
    { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 } };       /* MPEG2/2.5 layer III */
static const uint16_t sr_tab[3] = { 44100, 48000, 32000 };

typedef struct { uint32_t len, rate, spf, kbps; uint8_t mpeg1, mono; } mp3hdr_t;
static int mp3_hdr(const uint8_t *h, mp3hdr_t *o)
{
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return 0;
    int ver = (h[1] >> 3) & 3, layer = (h[1] >> 1) & 3;
    if (ver == 1 || layer != 1) return 0;                 /* solo layer III */
    int bri = h[2] >> 4, sri = (h[2] >> 2) & 3, pad = (h[2] >> 1) & 1;
    if (bri == 0 || bri == 15 || sri == 3) return 0;
    o->mpeg1 = ver == 3;
    o->rate = sr_tab[sri] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
    o->kbps = br_tab[o->mpeg1 ? 0 : 1][bri];
    o->spf = o->mpeg1 ? 1152 : 576;
    o->len = (o->mpeg1 ? 144000u : 72000u) * o->kbps / o->rate + pad;
    o->mono = (h[3] >> 6) == 3;
    return o->len >= 21;
}
static uint32_t id3_skip(decio_t *io)
{
    uint8_t h[10]; UINT got;
    f_lseek(&io->f, 0);
    if (f_read(&io->f, h, 10, &got) != FR_OK || got < 10) return 0;
    if (h[0] == 'I' && h[1] == 'D' && h[2] == '3')
        return 10u + ((h[6] & 0x7F) << 21 | (h[7] & 0x7F) << 14 | (h[8] & 0x7F) << 7 | (h[9] & 0x7F)) + ((h[5] & 0x10) ? 10 : 0);
    return 0;
}
/* Primo frame: Xing/Info/VBRI (frame totali, tabella, ritardo LAME); altrimenti stima CBR.
 * frames = frame PCM utili (senza ritardo e riempimento dell'encoder). */
static int mp3_first(dec_t *d, uint32_t *rate, uint64_t *frames)
{
    decio_t *io = &d->io;
    uint32_t pos = id3_skip(io);
    static uint8_t b[1024]; UINT got;
    for (int tries = 0; tries < 64; tries++) {               /* cerca il primo frame valido (eventuale spazzatura) */
        if (f_lseek(&io->f, pos) != FR_OK || f_read(&io->f, b, sizeof b, &got) != FR_OK || got < 4) return -1;
        for (uint32_t i = 0; i + 4 <= got; i++) {
            mp3hdr_t h, h2;
            if (!mp3_hdr(b + i, &h)) continue;
            uint8_t n4[4]; UINT g2;                           /* conferma con il frame successivo */
            f_lseek(&io->f, pos + i + h.len);
            if (f_read(&io->f, n4, 4, &g2) != FR_OK || g2 < 4 || !mp3_hdr(n4, &h2)) continue;
            d->mp3_data = pos + i; d->mp3_spf = h.spf; d->rate = h.rate; d->mp3_delay = 0; d->mp3_pad = 0;
            *rate = h.rate;
            uint32_t side = h.mpeg1 ? (h.mono ? 17 : 32) : (h.mono ? 9 : 17);
            const uint8_t *x = b + i + 4 + side;
            uint32_t nfr = 0;
            d->mp3_has_toc = 0;
            d->mp3_cbr = (uint32_t)((h.mpeg1 ? 144000000ull : 72000000ull) * h.kbps / h.rate);   /* senza Xing: CBR */
            if (i + 4 + side + 8 <= got && !memcmp(x, "Xing", 4)) d->mp3_cbr = 0;
            if (i + 4 + side + 8 <= got && (!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4))) {
                uint32_t fl = rd32be(x + 4), k = 8;
                if (fl & 1) { nfr = rd32be(x + k); k += 4; }
                if (fl & 2) { d->mp3_tocbytes = rd32be(x + k); k += 4; }
                if (fl & 4) { if (i + 4 + side + k + 100 <= got) { memcpy(d->mp3_toc, x + k, 100); d->mp3_has_toc = d->mp3_tocbytes != 0; } k += 100; }
                if (fl & 8) k += 4;
                const uint8_t *lt = x + k;                     /* estensione LAME: ritardo e riempimento */
                if (i + 4 + side + k + 0x18 <= got && (!memcmp(lt, "LAME", 4) || !memcmp(lt, "Lavf", 4) || !memcmp(lt, "Lavc", 4) || !memcmp(lt, "L3.9", 4))) {
                    d->mp3_delay = ((uint32_t)lt[0x15] << 4 | lt[0x16] >> 4) + 529;
                    d->mp3_pad = (uint32_t)(lt[0x16] & 15) << 8 | lt[0x17];
                    if (d->mp3_pad >= 529) d->mp3_pad -= 529; else d->mp3_pad = 0;
                }
                d->mp3_data += h.len;                         /* il frame Xing non contiene audio */
            } else if (i + 36 + 26 <= got && !memcmp(b + i + 36, "VBRI", 4)) {
                nfr = rd32be(b + i + 36 + 14);
                d->mp3_data += h.len; d->mp3_cbr = 0;
            }
            if (nfr) {
                uint64_t t = (uint64_t)nfr * h.spf;
                *frames = t > d->mp3_delay + d->mp3_pad ? t - d->mp3_delay - d->mp3_pad : 0;
                return 0;
            }
            uint32_t audio = io->fsize - d->mp3_data;
            if (io->fsize > 128) audio -= 128;               /* eventuale ID3v1 */
            *frames = (uint64_t)audio * 8 / h.kbps * h.rate / 1000;
            return 0;
        }
        pos += got > 3 ? got - 3 : got;
    }
    return -1;
}

/* ---------------- sonda ---------------- */
int dec_probe(dec_t *tmp, const char *path, int fmt, uint32_t *rate, uint64_t *frames)
{
    *rate = 0; *frames = 0;
    if (fmt == FMT_MP3) {
        memset(tmp, 0, sizeof *tmp);
        if (io_open(&tmp->io, path)) return -1;
        int r = mp3_first(tmp, rate, frames);
        f_close(&tmp->io.f);
        return r;
    }
    if (dec_open(tmp, path, fmt)) return -1;
    *rate = tmp->rate; *frames = tmp->frames;
    dec_close(tmp);
    return 0;
}

/* ---------------- MP3 frame per frame ---------------- */
#define MP3_IN 16384
static void mp3_reset_at(dec_t *d, uint32_t byte, uint32_t k)
{
    drmp3dec_init((drmp3dec *)d->mdec);
    d->in_byte = byte; d->in_len = 0; d->in_pos = 0; d->mk = k; d->out_n = 0; d->out_pos = 0; d->eof = 0;
    f_lseek(&d->io.f, byte);
}
/* decodifica il prossimo frame in d->out; 0 = fine del file */
static int mp3_next(dec_t *d)
{
    for (;;) {
        if (d->in_len - d->in_pos < 2048 && !d->eof) {        /* rabbocco */
            memmove(d->in, d->in + d->in_pos, d->in_len - d->in_pos);
            d->in_byte += d->in_pos; d->in_len -= d->in_pos; d->in_pos = 0;
            UINT got = 0;
            if (f_read(&d->io.f, d->in + d->in_len, MP3_IN - d->in_len, &got) != FR_OK) got = 0;
            if (!got) d->eof = 1;
            d->in_len += got;
        }
        if (d->in_pos >= d->in_len) return 0;
        drmp3dec_frame_info info;
        int n = drmp3dec_decode_frame((drmp3dec *)d->mdec, d->in + d->in_pos, (int)(d->in_len - d->in_pos), d->out, &info);
        if (info.frame_bytes <= 0) { if (d->eof) return 0; d->in_pos = d->in_len; continue; }
        d->in_pos += (uint32_t)info.frame_bytes;
        if (!info.layer) continue;                             /* spazzatura saltata, nessun frame */
        uint32_t k = d->mk++;
        if (n <= 0) continue;                                  /* serbatoio di bit incompleto dopo una ricerca */
        if (info.channels == 1) for (int i = n - 1; i >= 0; i--) { d->out[2 * i] = d->out[2 * i + 1] = d->out[i]; }
        d->out_n = (uint32_t)n; d->out_pos = 0;
        d->out_idx = (int64_t)k * d->mp3_spf - d->mp3_delay;
        return 1;
    }
}
static int mp3_read(dec_t *d, int16_t *out, int n)
{
    int done = 0;
    while (done < n) {
        if (d->out_pos >= d->out_n) { if (!mp3_next(d)) break; }
        int64_t idx = d->out_idx + d->out_pos;
        if (idx < 0 || (uint64_t)idx < d->skip_to) {          /* ritardo dell'encoder o campioni prima del bersaglio */
            int64_t want = idx < 0 ? -idx : (int64_t)(d->skip_to - (uint64_t)idx);
            uint32_t left = d->out_n - d->out_pos;
            d->out_pos += want < left ? (uint32_t)want : left;
            continue;
        }
        if (d->frames && (uint64_t)idx >= d->frames) { d->out_pos = d->out_n; d->eof = 1; d->in_pos = d->in_len; break; }   /* riempimento finale */
        uint32_t take = d->out_n - d->out_pos;
        if (take > (uint32_t)(n - done)) take = (uint32_t)(n - done);
        if (d->frames && (uint64_t)idx + take > d->frames) take = (uint32_t)(d->frames - (uint64_t)idx);
        memcpy(out + 2 * done, d->out + 2 * d->out_pos, take * 4);
        d->out_pos += take; done += (int)take;
    }
    return done;
}

/* ---------------- apertura ---------------- */
int dec_open(dec_t *d, const char *path, int fmt)
{
    memset(d, 0, sizeof *d);
    if (io_open(&d->io, path)) return -1;
    d->fmt = (uint8_t)fmt;
    if (fmt == FMT_WAV || fmt == FMT_FLAC) d->io.cached = 1;
    if (fmt == FMT_WAV) {
        drwav *w = malloc(sizeof(drwav));
        if (!w || !drwav_init(w, io_read, wav_seek, wav_tell, &d->io, NULL)) { free(w); goto fail; }
        d->h = w; d->rate = w->sampleRate; d->ch = (uint8_t)w->channels; d->frames = w->totalPCMFrameCount;
    } else if (fmt == FMT_FLAC) {
        drflac_crc16_live = 0;                                 /* in riproduzione niente CRC16 (si accende per le ricerche) */
        drflac *fl = drflac_open(io_read, flac_seek, flac_tell, &d->io, NULL);
        if (!fl) goto fail;
        d->h = fl; d->rate = fl->sampleRate; d->ch = (uint8_t)fl->channels; d->frames = fl->totalPCMFrameCount;
    } else if (fmt == FMT_MP3) {
        uint32_t r; uint64_t fr;
        if (mp3_first(d, &r, &fr)) goto fail;
        d->frames = fr; d->ch = 2;
        d->mdec = malloc(sizeof(drmp3dec)); d->in = malloc(MP3_IN); d->out = malloc(1152 * 2 * sizeof(int16_t));
        if (!d->mdec || !d->in || !d->out) goto fail;
        mp3_reset_at(d, d->mp3_data, 0);
        d->seek_step = 16; d->nseek = 1; d->seek_k[0] = 0; d->seek_byte[0] = d->mp3_data;
        d->scan_byte = d->mp3_data; d->scan_k = 0;
        if (f_open(&d->scanf, path, FA_READ) == FR_OK && f_lseek(&d->scanf, d->scan_byte) == FR_OK) d->scan_open = 1; else d->scan_done = 1;
        d->scan_bpos = d->scan_byte; d->scan_blen = 0;
    } else goto fail;
    if (!d->rate || !d->ch) { dec_close(d); return -1; }
    d->open = 1; d->pos = 0;
    return 0;
fail:
    free(d->mdec); free(d->in); free(d->out); d->mdec = NULL; d->in = NULL; d->out = NULL;
    f_close(&d->io.f);
    return -1;
}

void dec_close(dec_t *d)
{
    if (d->h) {
        if (d->fmt == FMT_WAV) { drwav_uninit((drwav *)d->h); free(d->h); }
        else if (d->fmt == FMT_FLAC) { drflac_close((drflac *)d->h); isc_fl = NULL; }   /* memoria delle sonde: per file */
    }
    d->h = NULL;
    free(d->mdec); free(d->in); free(d->out); d->mdec = NULL; d->in = NULL; d->out = NULL;
    if (d->open) f_close(&d->io.f);
    if (ioc_own == &d->io) ioc_own = NULL;
    if (d->scan_open) f_close(&d->scanf);
    d->open = 0; d->scan_open = 0;
}

/* ---------------- lettura ---------------- */
static int16_t tmp_pcm[8 * 128];                            /* fino a 8 canali x 128 frame */
int dec_read(dec_t *d, int16_t *out, int n)
{
    if (!d->open) return -1;
    if (d->fmt == FMT_MP3) { int r = mp3_read(d, out, n); d->pos += (uint64_t)r; return r; }
    if (d->ch > 8) return -1;
    int done = 0;
    while (done < n) {
        int want = n - done;
        if (want > 128) want = 128;
        uint64_t got;
        int16_t *dst = d->ch == 2 ? out + 2 * done : tmp_pcm;
        if (d->fmt == FMT_WAV) got = drwav_read_pcm_frames_s16((drwav *)d->h, want, dst);
        else {
            drflac *fl = (drflac *)d->h; uint32_t left = fl->currentFLACFrame.pcmFramesRemaining;
            if (!left) flac_mark(d, fl);
            else if ((uint32_t)want > left) want = (int)left;  /* fino al bordo del blocco, per segnare il prossimo */
            got = drflac_read_pcm_frames_s16(fl, want, dst);
        }
        if (got == 0) break;
        if (d->ch == 1) for (uint64_t i = 0; i < got; i++) { out[2 * (done + i)] = out[2 * (done + i) + 1] = tmp_pcm[i]; }
        else if (d->ch > 2) for (uint64_t i = 0; i < got; i++) { out[2 * (done + i)] = tmp_pcm[i * d->ch]; out[2 * (done + i) + 1] = tmp_pcm[i * d->ch + 1]; }
        done += (int)got;
        d->pos += got;
    }
    return done;
}

/* MP3: riparte dal punto della tabella almeno 16 frame prima del bersaglio (serbatoio di bit) e scarta il resto.
 * Se la scansione non e' ancora arrivata li', stima il byte dalla tabella Xing o dalla dimensione. */
static int mp3_seek(dec_t *d, uint64_t target)
{
    uint64_t kt = (target + d->mp3_delay) / d->mp3_spf;     /* frame MP3 che contiene il bersaglio */
    uint32_t byte = d->mp3_data, k0 = 0;
    int j = -1;
    for (int i = 0; i < d->nseek; i++) if (d->seek_k[i] + 16 <= kt) j = i;
    uint32_t covered = d->scan_done ? 0xFFFFFFFFu : d->scan_k;
    if (kt <= 16 || (j >= 0 && kt < covered)) {
        if (j >= 0 && kt > 16) { byte = d->seek_byte[j]; k0 = d->seek_k[j]; }
    } else if (d->mp3_cbr) {                                /* CBR: il frame k inizia a k x lunghezza media (+1 byte) */
        k0 = (uint32_t)(kt - 16);
        byte = d->mp3_data + (uint32_t)((uint64_t)k0 * d->mp3_cbr / 1000);
        uint8_t b[16]; UINT got;
        uint32_t s0 = byte > d->mp3_data + 2 ? byte - 2 : d->mp3_data;
        if (f_lseek(&d->io.f, s0) == FR_OK && f_read(&d->io.f, b, sizeof b, &got) == FR_OK)
            for (uint32_t i = 0; i + 4 <= got; i++) {
                mp3hdr_t h; if (!mp3_hdr(b + i, &h)) continue;
                uint32_t at = s0 + i;                         /* il frame giusto e' quello piu' vicino alla stima */
                if (at + 3 >= byte) { byte = at; break; }
            }
    } else if (d->frames) {                                 /* tabella non ancora pronta: stima */
        double frac = (double)target / (double)d->frames;
        if (frac > 0.999) frac = 0.999;
        if (d->mp3_has_toc) {
            int p = (int)(frac * 100); double a = d->mp3_toc[p], b = p < 99 ? d->mp3_toc[p + 1] : 256;
            byte = (uint32_t)((a + (b - a) * (frac * 100 - p)) / 256.0 * d->mp3_tocbytes);
            if (byte < d->mp3_data) byte = d->mp3_data;
        } else byte = d->mp3_data + (uint32_t)(frac * (d->io.fsize - d->mp3_data));
        uint8_t b[2048]; UINT got;                           /* allinea a un'intestazione */
        f_lseek(&d->io.f, byte);
        if (f_read(&d->io.f, b, sizeof b, &got) == FR_OK)
            for (uint32_t i = 0; i + 4 <= got; i++) { mp3hdr_t h; if (mp3_hdr(b + i, &h)) { byte += i; break; } }
        k0 = (uint32_t)(kt > 16 ? kt - 16 : 0);              /* stima del numero del frame */
    }
    mp3_reset_at(d, byte, k0);
    d->skip_to = target; d->pos = target;
    return 0;
}

/* FLAC: ricerca per interpolazione tra due punti (frame, byte) noti. Le sonde leggono solo l'intestazione del frame
 * (4 KB, niente decodifica), poi si decodifica il solo frame d'arrivo: con la binaria di dr_flac ~12 frame decodificati
 * (0,3-0,4 s a 96 kHz), con la prima versione (t52) 2 frame interi + ~2 in avanti, ~70 KB. Serve al SEARCH. 1 = fatto. */
/* 2.66t80: memoria delle sonde (byte b -> il primo frame FLAC da b in poi inizia al campione p), per file. Restringe
 * i limiti della ricerca successiva: nel SEARCH i salti sono vicini tra loro e il rilascio torna su punti gia' sondati,
 * cosi' bastano 1-2 sonde. Inoltre fino a 14 passi (prima 8: i casi falliti passavano alla ricerca di dr_flac, 0,6 s),
 * con la bisezione quando l'interpolazione non avanza. */
static int flac_iseek(drflac *fl, uint64_t frame, uint64_t fsize)
{
    uint64_t lb = fl->firstFLACFramePosInBytes, lp = 0, hb = fsize, hp = fl->totalPCMFrameCount, p0, p1;
    uint64_t mb = fl->maxBlockSizeInPCMFrames ? fl->maxBlockSizeInPCMFrames : 4096;
    if (!hp || frame >= hp || hb <= lb) return 0;
    if (isc_fl != fl) { isc_fl = fl; isc_n = isc_w = frm_n = 0; }
    for (uint32_t i = frm_n > FRM_N ? frm_n - FRM_N : 0; i < frm_n; i++) isc_add(frm[i % FRM_N].b, frm[i % FRM_N].p);
    frm_n = 0;
    for (uint32_t i = 0; i < isc_n; i++) {                          /* limiti dalle sonde gia' fatte */
        if (isc[i].p <= frame) { if (isc[i].b > lb && isc[i].b < hb && isc[i].p >= lp) { lb = isc[i].b; lp = isc[i].p; } }
        else if (isc[i].b < hb && isc[i].b > lb && isc[i].p < hp) { hb = isc[i].b; hp = isc[i].p; }
    }
    int ok = 0, slow = 0;
    ioc_small = 1; ioc_own = NULL;
    for (int it = 0; it < 14 && hb > lb + 64 && hp > lp; it++) {
        uint64_t span = hb - lb, n = hp - lp;
        uint64_t tb = lb + (uint64_t)((double)(frame - lp) * (double)span / (double)n);
        uint64_t back = span * mb / n / 2;                             /* mezzo blocco prima: si atterra sul frame giusto */
        tb = tb > lb + back ? tb - back : lb;
        if (slow) tb = lb + span / 2;                                  /* l'interpolazione non avanza: bisezione */
        if (frame - lp < 2 * mb) tb = lb;                              /* 2.66t112: il blocco giusto e' gia' noto */
        g_is_probe++;
        if (!drflac__seek_to_byte(&fl->bs, tb)) break;
        if (!drflac__read_next_flac_frame_header(&fl->bs, fl->bitsPerSample, &fl->currentFLACFrame.header)) break;
        drflac__get_pcm_frame_range_of_current_flac_frame(fl, &p0, &p1);
        if (p0 < lp || p0 > hp) break;                                 /* intestazione falsa: si lascia fare a dr_flac */
        isc_add(tb, p0);
        if (g_dec_fast && (p0 > frame ? p0 - frame : frame - p0) < fl->sampleRate / 10) {   /* SEARCH: si parte dal frame trovato */
            ioc_small = 0;
            if (drflac__decode_flac_frame(fl) != DRFLAC_SUCCESS) break;
            fl->currentPCMFrame = p0; ok = 1; break;
        }
        if (p0 > frame) { if (tb <= lb) break; slow = hb - tb < span / 8; hb = tb; hp = p0; continue; }
        if (frame - p0 < 2 * mb) {
            ioc_small = 0;
            if (drflac__decode_flac_frame(fl) != DRFLAC_SUCCESS) break;
            fl->currentPCMFrame = p0;
            uint64_t k = frame - p0;
            ok = drflac__seek_forward_by_pcm_frames(fl, k) == k;
            if (ok) fl->currentPCMFrame = frame;
            break;
        }
        slow = tb - lb < span / 8 || p0 == lp;
        lb = tb; lp = p0;
    }
    ioc_small = 0;
    if (!ok) DRFLAC_ZERO_MEMORY(&fl->currentFLACFrame, sizeof fl->currentFLACFrame);
    return ok;
}

int dec_seek(dec_t *d, uint64_t frame)
{
    if (!d->open) return -1;
    if (frame == d->pos) return 0;
    if (d->fmt == FMT_MP3) return mp3_seek(d, frame);
    if (!d->io.lm) {                                           /* mappa dei cluster: i salti non rileggono la catena FAT */
        d->io.lm = 1; d->io.clmt[0] = sizeof d->io.clmt / sizeof d->io.clmt[0];
        d->io.f.cltbl = d->io.clmt;
        if (f_lseek(&d->io.f, CREATE_LINKMAP) != FR_OK) d->io.f.cltbl = NULL;
    }
    uint32_t t0 = plat_us();
    int ok;
    if (d->fmt == FMT_WAV) ok = drwav_seek_to_pcm_frame((drwav *)d->h, frame);
    else {
        /* dr_flac prova prima la seektable (punti ogni ~10 s: poi decodifica fino al bersaglio, secondi a 96 kHz),
         * poi la ricerca binaria, poi la forza bruta (indietro: dall'inizio del file). Si sceglie qui:
         * avanti di poco -> si decodifica da dove si e'; seektable solo se un punto e' vicino; altrimenti binaria. */
        drflac *fl = (drflac *)d->h;
        uint64_t cur = fl->currentPCMFrame, near = fl->sampleRate / 2, best = 0; int has = 0;
        for (uint32_t i = 0; i < fl->seekpointCount; i++) {
            uint64_t sp = fl->pSeekpoints[i].firstPCMFrame;
            if (sp != (uint64_t)-1 && sp <= frame && sp >= best) { best = sp; has = 1; }
        }
        int fwd = !g_dec_fast && frame >= cur && frame - cur <= near;
        fl->_noSeekTableSeek = fwd || !(has && frame - best <= near);
        fl->_noBinarySearchSeek = fwd;
        drflac_crc16_live = 1;
        int tryi = g_dec_fast || (!fwd && !(has && frame - best <= near));
        ok = tryi && flac_iseek(fl, frame, f_size(&d->io.f) - d->io.base);
        if (tryi) { if (ok) g_is_ok++; else g_is_fail++; }
        if (!ok) ok = drflac_seek_to_pcm_frame(fl, frame);
        drflac_crc16_live = 0;
        fl->_noSeekTableSeek = 0; fl->_noBinarySearchSeek = 0;
    }
    uint32_t dt = (plat_us() - t0) / 1000;
    g_seek_ms = dt; if (dt > g_seek_max) g_seek_max = dt; g_seek_n++;
    if (!ok) return -1;
    d->pos = frame;
    return 0;
}

/* Scansione delle intestazioni MP3 a blocchi da 4 KB: tabella frame MP3 -> byte, un punto ogni seek_step frame. */
void dec_background(dec_t *d)
{
    if (d->fmt != FMT_MP3 || d->scan_done || !d->open || !d->scan_open) return;
    /* 2.66t56: lettura sempre in avanti. Prima a ogni giro f_lseek tornava indietro di qualche byte (il frame a cavallo)
     * e FatFs, all'indietro, riparte dall'inizio della catena dei cluster: il costo cresceva con la posizione e in un MP3
     * di 6 ore, dopo ~11 minuti, la scansione toglieva al core 1 il tempo della decodifica (salti ogni ~2 s). */
    static uint8_t b[4096]; UINT got = 0;
    uint32_t keep = d->scan_bpos + d->scan_blen - d->scan_byte;      /* byte gia' letti da riusare */
    if (keep > d->scan_blen) keep = 0;
    if (keep) memmove(b, b + (d->scan_byte - d->scan_bpos), keep);
    d->scan_bpos = d->scan_byte;
    if (f_read(&d->scanf, b + keep, sizeof b - keep, &got) != FR_OK) got = 0;
    int eof = got < sizeof b - keep;
    d->scan_blen = keep + got; got = d->scan_blen;
    uint32_t i = 0;
    while (i + 4 <= got) {
        mp3hdr_t h;
        if (!mp3_hdr(b + i, &h)) { i++; continue; }          /* fuori sincronia (ID3v1 in coda, spazzatura) */
        if (i + h.len > got && !eof) break;                  /* il frame continua nel blocco dopo */
        if (d->scan_k && d->scan_k % d->seek_step == 0) {
            if (d->nseek == MP3_SEEKPTS) {                   /* piena: un punto ogni due, passo doppio */
                for (int k = 0; k < MP3_SEEKPTS / 2; k++) { d->seek_k[k] = d->seek_k[2 * k]; d->seek_byte[k] = d->seek_byte[2 * k]; }
                d->nseek = MP3_SEEKPTS / 2; d->seek_step *= 2;
            }
            if (d->scan_k % d->seek_step == 0) { d->seek_k[d->nseek] = d->scan_k; d->seek_byte[d->nseek] = d->scan_byte + i; d->nseek++; }
        }
        d->scan_k++;
        i += h.len;
    }
    d->scan_byte += i;
    if (eof || i == 0) { d->scan_done = 1; f_close(&d->scanf); d->scan_open = 0; }
}
