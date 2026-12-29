/* decoder.c - WAV/AIFF, FLAC e MP3 con dr_libs, letti con FatFs. Uscita stereo 16 bit. */
#include "decoder.h"
#include "vfs.h"
#include "engine.h"
#include "diskio.h"
#include <math.h>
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

uint8_t g_dec_fast, g_dec_exact, g_dec_hold, g_dec_rough, g_dec_seg;
/* Segni: dove iniziano nel file i blocchi FLAC (o i frame MP3) gia' letti. Tornare in un punto segnato costa una lettura sola, senza ricerca.
 * Per l'MP3 il campione del segno e' il primo che esce esatto partendo da quel byte (MP3_LEAD frame dopo: serbatoio di bit e filtri).
 * - run: coda (~1,2 s) delle ultime letture, per il ritorno al brano. L'ultima voce e' per le preparazioni dei cue e i passi del SEARCH, che non
 *   devono togliere il posto al brano. Tornando dentro una lettura si continua la sua coda.
 * - keep: per ogni posto dei cue, il punto f da cui puo' ripartire il lancio (da li' a 2 settori dopo: il CDJ chiede cue + 31, 32 o 33); lo segna
 *   qualunque lettura che ci passi. g_lib.kept_ms ha la durata prevista di quella ricerca, 0 = da cercare o file da riaprire.
 * Valgono per file (id) e restano quando il file si chiude: rientro in USB, cambio traccia, errore di lettura. */
#define RUN_N  6
#define MARK_N 28
#define KEEP_N 14                                              /* uno per posto (VD_PRE_SLOTS), piu' l'aggiunta di settori di un cue (6); poi gli stessi per i ripieghi (KEEP_2) */
#define FLAC_STEP 3500                                         /* distanza minima tra due segni: al massimo ~4600 campioni da decodificare in piu' */
#define MP3_STEP  2000
#define MP3_LEAD(spf) ((spf) == 1152 ? 10u : 24u)
typedef struct { uint32_t b, p; } mark_t;                      /* byte, campione; 0,0 = vuoto */
#define MARK_SET(k) ((k).b | (k).p)
static struct { uint32_t id, used, n; mark_t last, m[MARK_N]; } run[RUN_N];
static struct { uint32_t id, f; mark_t m, n1, n2; } keep[KEEP_N];   /* ultimo segno fino a f, primo dopo f, primo dopo f + 3 settori */
static uint32_t run_clk, cur_id, cur_rate;                     /* file aperto */
static uint32_t sp_id;                                         /* di chi sono i segni della lettura in corso: cur_id, o un tratto stimato (seg) */
static dec_t   *cur_d;
static uint8_t  cur_ok;                                        /* aperto e con la mappa dei cluster buona (io_map) */
static mark_t   run_first;                                     /* punto di partenza dell'ultima ricerca, non ancora in una coda */
static int8_t   run_i = -1;                                    /* coda in scrittura, -1 = da scegliere al prossimo segno */
static uint8_t  run_tmp;                                       /* 1 = lettura di passaggio (preparazione, SEARCH) */
static uint32_t run_old(int r) { return run[r].m[run[r].n > MARK_N ? run[r].n % MARK_N : 0].p; }
static int run_lru(void) { int r = 0; for (int i = 1; i < RUN_N - 1; i++) if (run[i].used < run[r].used) r = i; return r; }
static void run_pick(uint32_t p)
{
    const int tmp = RUN_N - 1; int r = -1;
    for (int i = 0; i < RUN_N && r < 0; i++) if (run[i].n && run[i].id == sp_id && p >= run_old(i) && p <= run[i].last.p + 2 * FLAC_STEP) r = i;
    if (r < 0 || (r == tmp && !run_tmp)) {
        int c = r == tmp;                                      /* un cue preparato che continua come brano: la coda si porta dietro */
        r = run_tmp ? tmp : run_lru();
        if (run_tmp && run[tmp].n && run[tmp].last.p - run_old(tmp) > cur_rate) run[run_lru()] = run[tmp];   /* piu' lunga di una preparazione: era il brano */
        if (c) run[r] = run[tmp]; else run[r].n = 0;
        run[r].id = sp_id;
    }
    run[r].used = ++run_clk; run_i = (int8_t)r;
}
/* Da un punto alla fine dell'n-esimo settore: in fondo, i 256 frame di anticipo del DSP e i 64 che il ricampionatore vuole prima del punto (l'RP lo da' gia' anticipato),
 * a blocchi interi di SRC_FRAMES */
#define SECT(n) (((n) - 1) * cur_rate / 75 + (cur_rate / 75 + 320 + SRC_FRAMES - 1) / SRC_FRAMES * SRC_FRAMES)
static uint32_t keep_gap(void) { return SECT(3); }
static uint32_t keep_near(void)                                /* dal segno prima di un posto al terzo punto del lancio, al massimo: la ricerca parte di li' senza sonde */
{
    if (cur_d->fmt != FMT_FLAC) return 5 * FLAC_STEP + keep_gap();
    uint32_t mb = ((const drflac *)cur_d->h)->maxBlockSizeInPCMFrames, g = keep_gap();
    if (!mb) mb = 4096;
    return mb + (mb < FLAC_STEP ? FLAC_STEP + g : mb > g ? mb : g);
}
#define IOC_SIZE 16384                                         /* lettura anticipata, vedi ioc_buf */
/* us di chiavetta per leggere i byte b..e del file: letture da 16 KB (whole: intere anche l'ultima), 3 ms per comando, uno in piu' a ogni pezzo del file, e
 * 1,65 us per byte (543 KB/s medi nel log dell'utente) */
static uint32_t io_us(const decio_t *io, uint32_t b, uint32_t e, int whole)
{
    uint32_t us = 0, n;
    for (b &= ~511u; b < e; b += n) {
        uint32_t cmd = 1; n = IOC_SIZE;
        if (!whole && e - b < n) n = (e - b + 511) & ~511u;
        if (io->f.obj.fs) {
            uint32_t cs = io->f.obj.fs->csize * 512u, c = b / cs, z = (b + n - 1) / cs, k = 0;
            for (const DWORD *t = io->f.cltbl + 1; *t && (k += *t) <= z; t += 2) if (k > c) cmd++;
        } else cmd++;                                          /* NTFS e HFS+: pezzi non noti */
        us += cmd * 3000 + n * 33 / 20;
    }
    return us;
}
/* Quanto la chiavetta e' piu' lenta di io_us, in sedicesimi: la seconda piu' lenta delle ultime 16 letture (la prima da sola se non ce ne sono altre). Cosi' sale alla
 * seconda lettura lenta, una sola anomala non conta, e scende dopo 16 letture buone. Riparte da 1 a ogni chiavetta (io_open) */
#define RAT_MAX 48                                             /* 3 volte: 180 KB/s, sotto non regge nemmeno un WAV */
static uint8_t io_sp[16], io_spn, io_rat = 16, io_gen;
static void keep_all(void);
static void io_speed(const decio_t *io, uint32_t st, uint32_t got, uint32_t us)
{
    uint32_t e = io_us(io, st, st + got, 0), a = 0, b = 0, q = us / 16 >= e ? RAT_MAX : (us * 16 + e * 3 / 4) / e;
    io_sp[io_spn++ & 15] = (uint8_t)(q < 16 ? 16 : q > RAT_MAX ? RAT_MAX : q);
    for (int i = 0; i < 16; i++) { uint32_t v = io_sp[i]; if (v > a) { b = a; a = v; } else if (v > b) b = v; }
    if (b) a = b;
    if (a > io_rat || a + 1 < io_rat) { io_rat = (uint8_t)a; if (io_rat > g_lib.io_max) g_lib.io_max = io_rat; keep_all(); }
}
/* Durata prevista del lancio, dalla ricerca al primo settore, nel peggiore dei tre punti: chiavetta (io_us per il rapporto misurato, piu' il 5%) e decodifica: 1,3 us per campione FLAC (log
 * dell'utente), 14 ms per i 2-3 frame MP3 e 6 per l'ADPCM (emulatore, piu' il 50% come risulta dal FLAC); per l'MP3 altri 4 ms: la lunghezza dei frame
 * VBR si stima e puo' servire un secondo comando */
static uint32_t keep_ms(int i)
{
    const mark_t *m = &keep[i].m, *n1 = &keep[i].n1, *n2 = &keep[i].n2; const decio_t *io = &cur_d->io; uint32_t worst = 0;
    if (cur_d->fmt != FMT_WAV && (!MARK_SET(*m) || !MARK_SET(*n2))) return 0;
    for (uint32_t k = 0; k < 3; k++) {
        uint32_t t = keep[i].f + k * cur_rate / 75, us, cpu;
        if (cur_d->fmt == FMT_WAV) {
            const drwav *w = (const drwav *)cur_d->h; double q = w->totalPCMFrameCount ? (double)w->dataChunkDataSize / (double)w->totalPCMFrameCount : 0;
            uint32_t b = (uint32_t)w->dataChunkDataPos + (uint32_t)(t * q), al = w->fmt.blockAlign;
            cpu = 6000; us = io_us(io, b > al ? b - al : 0, b + (uint32_t)(SECT(1) * q) + al, 1);
        } else {
            const mark_t *a = t >= n1->p ? n1 : m, *z = t + SECT(1) < n1->p ? n1 : n2; uint32_t b = a->b + io->base, e = z->b + io->base;
            if (cur_d->fmt == FMT_FLAC) { cpu = (z->p - a->p) * 13 / 10; us = io_us(io, b, e + 16, 0); }
            else { cpu = 18000; us = io_us(io, b, e + (uint32_t)((uint64_t)(n2->b - m->b) * MP3_LEAD(cur_d->mp3_spf) * cur_d->mp3_spf / (n2->p - m->p)) + 2048, 0); }   /* i frame di anticipo dei segni */
        }
        us = cpu + us / 16 * io_rat / 20 * 21;
        if (us > worst) worst = us;
    }
    return worst / 1000 + 1;
}
static void keep_ok(int i)                                     /* segno completo, file aperto e posizione nella chiavetta nota */
{
    if (keep[i].id != cur_id || keep[i].f == 0xFFFFFFFFu || !cur_ok) return;
    uint32_t ms = keep_ms(i); if (ms) g_lib.kept_ms[i] = (uint8_t)(ms < 255 ? ms : 255);
}
static int keep_is(uint32_t p) { for (int i = 0; i < KEEP_N; i++) if (g_lib.kept_ms[i] && p >= keep[i].f && p - keep[i].f < keep_gap()) return 1; return 0; }   /* p e' il lancio di un posto segnato */
static void keep_all(void) { for (int i = 0; i < KEEP_N; i++) keep_ok(i); }   /* file riaperto: i posti gia' segnati */
static void mark_put(uint32_t b, uint32_t p, uint32_t step)
{
    mark_t k = { b, p };
    if (run_i < 0) {
        run_pick(MARK_SET(run_first) ? run_first.p : p);
        if (MARK_SET(run_first)) { mark_t f = run_first; run_first = (mark_t){ 0, 0 }; mark_put(f.b, f.p, step); }
    }
    const uint32_t near = keep_near();
    for (int i = 0; i < KEEP_N; i++) {
        if (keep[i].id != sp_id || MARK_SET(keep[i].n2)) continue;   /* completo: non si muove piu' */
        uint32_t f = keep[i].f;
        if (p <= f) { if (p > keep[i].m.p || !MARK_SET(keep[i].m)) { keep[i].m = k; keep[i].n1 = (mark_t){ 0, 0 }; } continue; }
        if (!MARK_SET(keep[i].m) || b <= keep[i].m.b || f + keep_gap() - keep[i].m.p > near || p - f > near) continue;
        if (!MARK_SET(keep[i].n1)) keep[i].n1 = k;
        if (p > f + keep_gap()) { keep[i].n2 = k; keep_ok(i); }
    }
    if (!run[run_i].n || (int32_t)(p - run[run_i].m[(run[run_i].n - 1) % MARK_N].p) >= (int32_t)step) run[run_i].m[run[run_i].n++ % MARK_N] = k;
    run[run_i].last = k;
}
static void lim(mark_t k, uint32_t f, mark_t *lo, mark_t *hi)
{
    if (!MARK_SET(k) || k.b < lo->b || k.b > hi->b) return;
    if (k.p <= f) { if (k.p >= lo->p) *lo = k; } else if (k.p < hi->p) *hi = k;
}
static void mark_lim(uint32_t id, uint32_t f, mark_t *lo, mark_t *hi)   /* restringe lo..hi ai segni piu' vicini attorno a f */
{
    for (int r = 0; r < RUN_N; r++) if (run[r].id == id && run[r].n) {
        for (uint32_t i = run[r].n > MARK_N ? run[r].n - MARK_N : 0; i < run[r].n; i++) lim(run[r].m[i % MARK_N], f, lo, hi);
        lim(run[r].last, f, lo, hi);
    }
    for (int i = 0; i < KEEP_N; i++) if (keep[i].id == id) { lim(keep[i].m, f, lo, hi); lim(keep[i].n1, f, lo, hi); lim(keep[i].n2, f, lo, hi); }
    lim(run_first, f, lo, hi);
}
static void mark_drop(void)                                    /* segni che non corrispondono al file: via */
{
    for (int r = 0; r < RUN_N; r++) if (run[r].id == cur_id) run[r].n = 0;
    for (int i = 0; i < KEEP_N; i++) if (keep[i].id == cur_id) { memset(&keep[i].m, 0, 3 * sizeof(mark_t)); g_lib.kept_ms[i] = 0; }
    run_i = -1; run_first = (mark_t){ 0, 0 };
}
/* Dopo la ricerca di una preparazione: il lancio del posto slot riparte dal campione frame. Si puo' chiamare anche a lettura in corso, per un punto
 * ancora da leggere o appena passato (cue letto come brano); frame 0xFFFFFFFF = posto vuoto */
void dec_keep(int slot, uint32_t frame)
{
    if (slot < 0 || slot >= KEEP_N) return;
    if (!cur_id) { keep[slot].id = 0; g_lib.kept_ms[slot] = 0; return; }   /* file chiuso, o che non si e' aperto */
    if (run_i < 0) run_tmp = 1;
    if (keep[slot].id != cur_id || keep[slot].f != frame) {
        const uint32_t near = keep_near();
        mark_t lo = { 0, 0 }, hi = { 0xFFFFFFFFu, 0xFFFFFFFFu }, h2 = hi, l2 = lo;
        keep[slot].id = 0; g_lib.kept_ms[slot] = 0; mark_lim(cur_id, frame, &lo, &hi); mark_lim(cur_id, frame + keep_gap(), &l2, &h2);
        memset(&keep[slot].m, 0, 3 * sizeof(mark_t));
        if (MARK_SET(lo) && frame + keep_gap() - lo.p <= near) {
            keep[slot].m = lo;
            if (hi.p != 0xFFFFFFFFu && hi.p - frame <= near) { keep[slot].n1 = hi; if (h2.p != 0xFFFFFFFFu && h2.p - frame <= near) keep[slot].n2 = h2; }
        }
        keep[slot].id = cur_id; keep[slot].f = frame;
    }
    keep_ok(slot);
}
#define ISC_N 24
static mark_t isc[ISC_N];                                      /* memoria delle sonde FLAC (flac_iseek), del file isc_id */
static uint32_t isc_n, isc_w, isc_id;
static void isc_add(uint32_t b, uint32_t p)
{
    for (uint32_t i = 0; i < isc_n; i++) if (isc[i].b == b) { isc[i].p = p; return; }
    isc[isc_w] = (mark_t){ b, p }; isc_w = (isc_w + 1) % ISC_N; if (isc_n < ISC_N) isc_n++;
}
static uint32_t flac_at(dec_t *d, const drflac *fl)            /* byte del flusso, col blocco FLAC finito: l'inizio del prossimo */
{
    const drflac_bs *bs = &fl->bs;
    return d->io.vpos - d->io.base - (uint32_t)(DRFLAC_CACHE_L2_LINES_REMAINING(bs) * sizeof(drflac_cache_t) + bs->unalignedByteCount + DRFLAC_CACHE_L1_BITS_REMAINING(bs) / 8);
}
/* ---------------- I/O su FatFs ---------------- */
/* Lettura anticipata a blocchi da 16 KB allineati al settore: ogni comando USB (PIO-USB, ~3 ms fissi) porta
 * molti piu' dati che coi 4 KB di dr_flac spezzati sui settori. Un solo buffer, del decio che l'ha riempito.
 * ioc_need = byte del file fin dove serve leggere per far uscire il primo settore dopo una ricerca (0 = lettura continua, 16 KB; 1 = sonda, 4 KB).
 * Arrivata li' io_read si ferma, a multipli di 4 come vuole dr_flac: i 4 KB che chiede oltre costerebbero un comando in piu'. */
static uint8_t  ioc_buf[IOC_SIZE];
static decio_t *ioc_own;
static uint32_t ioc_start, ioc_len, ioc_need;
static UINT ioc_size(uint32_t st)
{
    if (ioc_need == 1) return 4096;
    if (ioc_need <= st) ioc_need = 0;                          /* raggiunto */
    return ioc_need && ioc_need - st < IOC_SIZE ? (ioc_need - st + 511) & ~511u : IOC_SIZE;
}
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
            if (done >= 4 && ioc_need > 1 && io->vpos >= ioc_need) { ioc_need = 0; io->vpos -= done & 3; return done & ~(size_t)3; }
            uint32_t st = io->vpos & ~511u;
            ioc_own = NULL;
            if (f_lseek(&io->f, st) != FR_OK) return done;
            uint32_t t0 = plat_us();
            if (f_read(&io->f, ioc_buf, ioc_size(st), &got) != FR_OK) return done;
            if (got >= 8192 && (io->f.cltbl || !io->f.obj.fs)) io_speed(io, st, got, plat_us() - t0);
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

/* Ultimi due file aperti: riaprirli non rilegge la cartella (un settore per volta, 0,1 s con molti nomi lunghi) */
static struct { uint32_t h; FIL f; } fcache[2];
static uint8_t fcache_w;
static uint32_t vol_serial(FATFS *fs)                          /* numero di serie del volume: due chiavette con gli stessi nomi restano distinte */
{
    static uint32_t sn; static WORD id;
    if (id != fs->id) {
        ioc_own = NULL; sn = 0;
        if (disk_read(fs->pdrv, ioc_buf, fs->volbase, 1) == RES_OK) memcpy(&sn, ioc_buf + (fs->fs_type == FS_EXFAT ? 100 : fs->fs_type == FS_FAT32 ? 67 : 39), 4);
        id = fs->id;
    }
    return sn;
}
static void io_sum(decio_t *io)                                /* a file appena aperto: nell'id anche cio' che si e' letto (intestazione, tag, primi blocchi) */
{
    uint32_t w, n = ioc_own == io ? ioc_len : 1024;            /* l'MP3 cerca il primo frame in ioc_buf, 1 KB */
    for (uint32_t i = 0; i + 4 <= n; i += 4) { memcpy(&w, ioc_buf + i, 4); io->id = (io->id ^ w) * 16777619u; }
    io->id |= 1;
}
static int io_open(decio_t *io, const char *path)
{
    uint32_t h = 2166136261u; for (const char *c = path; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    int i = 0; while (i < 2 && !(fcache[i].h == h && fcache[i].f.obj.fs && fcache[i].f.obj.fs->fs_type && fcache[i].f.obj.fs->id == fcache[i].f.obj.id)) i++;
    if (i < 2) io->f = fcache[i].f;
    else {
        if (f_open(&io->f, path, FA_READ) != FR_OK) return -1;
        if (io->f.obj.fs) { fcache[fcache_w].h = h; fcache[fcache_w].f = io->f; fcache_w ^= 1; }   /* solo FAT/exFAT: NTFS e HFS+ usano una maniglia */
    }
    if (io_gen != vf_gen) { io_gen = vf_gen; memset(io_sp, 0, sizeof io_sp); io_spn = 0; io_rat = 16; g_lib.io_max = 0; }   /* altra chiavetta */
    io->base = 0; io->fsize = (uint32_t)f_size(&io->f); io->vpos = 0; io->cached = 0;
    io->id = (h ^ io->fsize ^ (uint32_t)io->f.obj.sclust * 2654435761u);
    if (io->f.obj.fs) io->id ^= vol_serial(io->f.obj.fs);      /* dec_open aggiunge il contenuto */
    if (ioc_own == io) ioc_own = NULL;                         /* stesso decio riaperto: il buffer non vale piu' */
    return 0;
}
/* Mappa dei cluster (f_lseek senza rileggere la catena FAT, letture di seguito unite): si fa alla prima ricerca e resta per file.
 * Fino a 39 pezzi nella tabella fissa, fino a 510 nella memoria libera accanto al decoder. */
static DWORD    clmt[80];
static uint32_t clmt_id; static WORD clmt_vol;                 /* vale solo finche' la chiavetta resta montata */
#define MAP_OK(io) (clmt_id == (io)->id && clmt_vol == (io)->f.obj.id)
static int io_map(decio_t *io)
{
    if (io->lm || !io->f.obj.fs) return !io->f.obj.fs || io->f.cltbl;   /* NTFS e HFS+ hanno la loro */
    io->lm = 1; io->f.cltbl = clmt;
    if (MAP_OK(io)) return 1;
    clmt_id = 0; clmt[0] = sizeof clmt / sizeof clmt[0];
    FRESULT r = f_lseek(&io->f, CREATE_LINKMAP);
    if (r == FR_OK) { clmt_id = io->id; clmt_vol = io->f.obj.id; return 1; }
    if (r == FR_NOT_ENOUGH_CORE && clmt[0] <= 1024 && (io->big = malloc(clmt[0] * sizeof(DWORD))) != NULL) {
        io->big[0] = clmt[0]; io->f.cltbl = io->big;
        if (f_lseek(&io->f, CREATE_LINKMAP) == FR_OK) return 1;
    }
    io->f.cltbl = NULL;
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
/* Testo a 8 bit (ID3 con codifica 0 o 3, ID3v1, Vorbis, RIFF, AIFF) in UTF-8: UTF-8 se e' valido, se no Latin-1. Il CP1251 letto cosi' lo riconosce
 * disp_upper (rb.c). cut = testo troncato; lat = dichiarato Latin-1: UTF-8 solo se dentro c'e' cirillico */
static void txt8(char *dst, int max, const uint8_t *b, int n, int cut, int lat)
{
    int o = 0, i = 0, multi = 0, ok = 1, other = 0, cyr = !lat;
    for (int k = 0; k < n; k++) if (!b[k]) { n = k; cut = 0; }
    while (i < n && ok) {
        int c = b[i], l = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        for (int k = 1; k < l && i + k < n; k++) if ((b[i + k] & 0xC0) != 0x80) l = 0;
        if (!l) { ok = 0; break; }
        if (i + l > n) { if (multi && cut) n = i; else ok = 0; break; }   /* ultima lettera tagliata */
        if (l > 1) { multi = 1; cyr |= c == 0xD0 || c == 0xD1; if (c != 0xC5 || (b[i + 1] != 0xB8 && b[i + 1] != 0xA8)) other = 1; }
        else if (isalpha(c)) other = 1;
        i += l;
    }
    if (ok && multi && other && cyr) {                               /* "Её" in CP1251 e' anche UTF-8 valido (Ÿ): non vale */
        if (n > max - 1) { n = max - 1; while (n && (b[n] & 0xC0) == 0x80) n--; }
        memcpy(dst, b, (size_t)n); dst[n] = 0; return;
    }
    for (i = 0; i < n; i++) {
        int c = b[i] < 0x20 ? ' ' : b[i];
        if (c < 0x80) { if (o + 1 >= max) break; dst[o++] = (char)c; }
        else { if (o + 2 >= max) break; dst[o++] = (char)(0xC0 | c >> 6); dst[o++] = (char)(0x80 | (c & 63)); }
    }
    dst[o] = 0;
}
/* testo ID3 (codifica 0 Latin-1, 1 UTF-16 con BOM, 2 UTF-16BE, 3 UTF-8) in UTF-8 */
static void id3_text(char *dst, int max, const uint8_t *b, int n, int cut)
{
    int o = 0; dst[0] = 0;
    if (n < 1) return;
    int enc = b[0]; b++; n--;
    if (enc == 1 || enc == 2) {
        int le = 0, i = 0;
        if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) { le = 1; i = 2; }
        else if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) i = 2;
        else { int z = 0; for (int k = 0; k + 1 < n; k += 2) z += (b[k + 1] == 4) - (b[k] == 4); le = z > 0; }   /* cirillico senza BOM: il byte alto e' 4 */
        for (; i + 1 < n; i += 2) { uint32_t c = le ? (b[i] | (b[i + 1] << 8)) : ((b[i] << 8) | b[i + 1]); if (!c) break; put_cp(dst, max, &o, c); }
        dst[o] = 0;
    } else txt8(dst, max, b, n, cut, enc == 0);                         /* 0 e 3: spesso la codifica dichiarata non e' quella vera */
}
static void set_tag(char *dst, int max, const char *src) { if (src[0] && !dst[0]) { strncpy(dst, src, (size_t)max - 1); dst[max - 1] = 0; } }
static int read_exact(FIL *f, void *b, UINT n) { UINT g = 0; return f_read(f, b, n, &g) == FR_OK && g == n; }

/* "unsynchronisation" dell'ID3v2: dopo ogni FF c'e' uno 00 in piu' (anche dopo il BOM FF FE). n = byte veri; b NULL = salta */
static int read_uns(FIL *f, uint8_t *b, uint32_t n, uint8_t *ff)
{
    uint8_t t[64]; uint32_t o = 0;
    while (o < n) {
        UINT g, w = n - o < sizeof t ? (UINT)(n - o) : (UINT)sizeof t;
        if (f_read(f, t, w, &g) != FR_OK || !g) return 0;
        for (UINT i = 0; i < g; i++) { if (*ff && !t[i]) { *ff = 0; continue; } *ff = t[i] == 0xFF; if (b) b[o] = t[i]; o++; }
    }
    return 1;
}
static int tags_v2(FIL *f, char *title, int tmax, char *artist, int amax)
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
    uint8_t buf[260], ff = 0; int uns = ver < 4 && (h[5] & 0x80);
    while (pos + hl <= total && !(title[0] && artist[0])) {
        uint8_t fh[10];
        if (!(uns ? read_uns(f, fh, (uint32_t)hl, &ff) : read_exact(f, fh, (UINT)hl)) || !fh[0]) break;
        uint32_t sz;
        if (ver == 2) sz = ((uint32_t)fh[3] << 16) | (fh[4] << 8) | fh[5];
        else if (ver == 3) sz = rd_be32(fh + 4);
        else sz = ((uint32_t)(fh[4] & 127) << 21) | ((uint32_t)(fh[5] & 127) << 14) | ((uint32_t)(fh[6] & 127) << 7) | (fh[7] & 127);
        if (pos + hl + sz > total) break;
        int is_t = idl == 3 ? !memcmp(fh, "TT2", 3) : !memcmp(fh, "TIT2", 4);
        int is_a = idl == 3 ? !memcmp(fh, "TP1", 3) : !memcmp(fh, "TPE1", 4);
        if ((is_t || is_a) && sz > 1) {
            uint32_t n = sz < sizeof buf ? sz : (uint32_t)sizeof buf;
            if (!(uns ? read_uns(f, buf, n, &ff) : read_exact(f, buf, n))) break;
            uint32_t m = n, sk = 0;
            if (ver == 4 && fh[9] & 2) { m = 0; for (uint32_t i = 0; i < n; i++) if (!i || buf[i] || buf[i - 1] != 0xFF) buf[m++] = buf[i]; }
            if (ver == 4 && fh[9] & 1) sk = 4;                /* lunghezza prima del testo */
            char tmp[192]; id3_text(tmp, sizeof tmp, buf + sk, (int)m - (int)sk, sz > n);
            if (is_t) set_tag(title, tmax, tmp); else set_tag(artist, amax, tmp);
            got = 1;
            if (sz > n) { if (!uns || sz > 16384) f_lseek(f, f_tell(f) + (sz - n)); else if (!read_uns(f, NULL, sz - n, &ff)) break; }
        } else if (!uns || sz > 16384) f_lseek(f, f_tell(f) + sz);   /* le copertine non si leggono, come prima */
        else if (!read_uns(f, NULL, sz, &ff)) break;
        pos += (uint32_t)hl + sz;
    }
    return got;
}
static int v1_field(char *dst, int max, const uint8_t *b)
{
    char t[64]; int n = 30;
    if (dst[0]) return 0;
    while (n && (b[n - 1] == ' ' || !b[n - 1])) n--;
    txt8(t, sizeof t, b, n, n == 30, 1); set_tag(dst, max, t); return dst[0] != 0;
}
static int tags_mp3(FIL *f, char *title, int tmax, char *artist, int amax)
{
    int got = tags_v2(f, title, tmax, artist, amax); uint8_t t[128];
    if ((!title[0] || !artist[0]) && f_size(f) > 128 && f_lseek(f, f_size(f) - 128) == FR_OK && read_exact(f, t, 128) && !memcmp(t, "TAG", 3))
        got |= v1_field(title, tmax, t + 3) * TAG_V1_TITLE | v1_field(artist, amax, t + 33) * TAG_V1_ARTIST;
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
                char v[192]; *eq = 0; txt8(v, sizeof v, (uint8_t *)eq + 1, (int)strlen(eq + 1), l > n, 0);
                if (!strcasecmp((char *)cm, "TITLE")) { set_tag(title, tmax, v); got = 1; }
                else if (!strcasecmp((char *)cm, "ARTIST")) { set_tag(artist, amax, v); got = 1; }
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
                    char u[192]; txt8(u, sizeof u, v, (int)k, l > k, 0);
                    if (!memcmp(s, "INAM", 4)) { set_tag(title, tmax, u); got = 1; }
                    else if (!memcmp(s, "IART", 4)) { set_tag(artist, amax, u); got = 1; }
                }
            }
        } else if (form && (!memcmp(c, "NAME", 4) || !memcmp(c, "AUTH", 4))) {
            uint8_t v[96]; uint32_t k = len < sizeof v - 1 ? len : (uint32_t)sizeof v - 1;
            if (!read_exact(f, v, k)) break;
            v[k] = 0;
            char u[192]; txt8(u, sizeof u, v, (int)k, len > k, 0);
            if (!memcmp(c, "NAME", 4)) set_tag(title, tmax, u); else set_tag(artist, amax, u);
            got = 1;
        }
        if (next > f_size(f)) break;
        f_lseek(f, next);
        if (got && title[0] && artist[0]) break;
    }
    return got;
}
/* Titolo e artista dai tag del file (UTF-8). Ritorna 0 se non ne ha trovati; TAG_V1_* = quel campo viene dall'ID3v1. */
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
    uint8_t *b = ioc_buf; const UINT bn = 1024; UINT got; ioc_own = NULL;   /* a file appena aperto il buffer e' libero */
    for (int tries = 0; tries < 64; tries++) {               /* cerca il primo frame valido (eventuale spazzatura) */
        if (f_lseek(&io->f, pos) != FR_OK || f_read(&io->f, b, bn, &got) != FR_OK || got < 4) return -1;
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
            d->mp3_has_toc = 0; d->mp3_info = 0; d->mp3_est = 0;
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
                d->mp3_data += h.len; d->mp3_info = 1;        /* il frame Xing non contiene audio */
            } else if (i + 36 + 26 <= got && !memcmp(b + i + 36, "VBRI", 4)) {
                nfr = rd32be(b + i + 36 + 14);
                d->mp3_data += h.len; d->mp3_cbr = 0;
            }
            if (nfr) {
                uint64_t t = (uint64_t)nfr * h.spf;
                *frames = t > d->mp3_delay + d->mp3_pad ? t - d->mp3_delay - d->mp3_pad : 0;
                return 0;
            }
            d->mp3_est = 1;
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
/* Durata di un VBR che non la dice: frame per byte medi di letture da 4 KB a distanza uguale, piu' 3 errori standard (4 con le letture ridotte) presi
 * dalle differenze fra letture vicine. Sempre in eccesso: un brano non va mai tagliato, e a scansione finita la durata si corregge. 0 = non riuscita */
#define EST_B 4096
static uint64_t mp3_long(dec_t *d)
{
    const int n = g_dec_rough ? 16 : 48; const uint32_t len = d->io.fsize - d->mp3_data; uint8_t *b = ioc_buf;
    float c[48], w[48]; int m = 0; uint32_t cs = 0, ws = 0; UINT got;
    ioc_own = NULL;
    for (int q = 0; q < n; q++) {
        uint32_t at = (d->mp3_data + (uint32_t)((uint64_t)len * (2 * q + 1) / (2 * n))) & ~511u, i = 0, k = 0; mp3hdr_t h, g;
        if (f_lseek(&d->io.f, at) != FR_OK || f_read(&d->io.f, b, EST_B, &got) != FR_OK) return 0;
        while (i + 4 <= got && !(mp3_hdr(b + i, &h) && h.rate == d->rate && i + h.len + 4 <= got && mp3_hdr(b + i + h.len, &g) && g.rate == h.rate)) i++;
        uint32_t i0 = i;
        while (i + 4 <= got && mp3_hdr(b + i, &h) && i + h.len + 4 <= got) { i += h.len; k++; }
        if (k) { c[m] = (float)k; w[m++] = (float)(i - i0); cs += k; ws += i - i0; }
    }
    if (m < n / 2) return 0;
    float r = (float)cs / (float)ws, e = 0, p = c[0] - r * w[0];
    for (int q = 1; q < m; q++) { float x = c[q] - r * w[q]; e += (x - p) * (x - p); p = x; }
    r += (g_dec_rough ? 4.f : 3.f) * sqrtf(e / 2 * (float)m / (float)(m - 1)) / (float)ws;
    return (uint64_t)((float)len * r * 1.002f + 1.f) * d->mp3_spf;
}
static void mp3_cbr_check(dec_t *d);
int dec_probe(dec_t *tmp, const char *path, int fmt, uint32_t *rate, uint64_t *frames)
{
    *rate = 0; *frames = 0;
    if (fmt == FMT_MP3) {
        memset(tmp, 0, sizeof *tmp);
        if (io_open(&tmp->io, path)) return -1;
        int r = mp3_first(tmp, rate, frames);
        if (!r && tmp->mp3_est) {
            io_sum(&tmp->io);                                  /* lo stesso id di dec_open */
            if (tmp->mp3_cbr && !tmp->mp3_info) mp3_cbr_check(tmp);
            tmp->mp3_est = !tmp->mp3_cbr; uint64_t n;
            if (tmp->mp3_est && (n = mp3_long(tmp))) *frames = n;
        }
        f_close(&tmp->io.f);
        return r;
    }
    if (dec_open(tmp, path, fmt)) return -1;
    *rate = tmp->rate; *frames = tmp->frames;
    dec_close(tmp);
    return 0;
}

/* ---------------- MP3: tabella dei frame e tratti stimati ---------------- */
/* Tabella frame -> byte dell'ultimo MP3 scandito (dec_background): il punto j e' l'inizio del frame j x step. Resta a file chiuso: tornando sullo stesso
 * brano la scansione continua da dov'era */
static struct { uint32_t id, k, byte, step, bpos, blen; uint16_t n; uint8_t done, err, vbr; } sc;   /* k frame fino a byte; buffer: byte [bpos, bpos+blen) */
static uint32_t sc_at[MP3_SEEKPTS];
static uint8_t  sc_b[8192];
/* VBR non ancora scandito fino al punto: la lettura parte da una stima e i suoi numeri di frame possono essere spostati di qualche decina. Ogni partenza
 * stimata e' un tratto con numeri suoi (dal frame a, al byte b, fino a z): chi ci torna (CUE messo a orecchio, ritorno al brano) ritrova l'audio che ha
 * sentito, anche dopo che la scansione ha detto lo spostamento vero (off). I suoi segni hanno l'id del tratto (pari; quelli dei file sono dispari) e quindi
 * non arrivano mai ai posti dei cue. ex = tratto esatto: serve a tornarci prima che la scansione ci arrivi, e nei punti sentiti due volte vale l'ultima.
 * Quelli stimati restano anche cambiando traccia: al ritorno sul loro file (file = id col contenuto) la scansione ritrova lo spostamento */
#define SEG_N 8
#define SCK_N 32                                               /* punti gia' letti dei tratti non ancora scanditi, uno ogni SCK_STEP frame: 27 s */
#define SCK_STEP 32
static struct { uint32_t id, file, b, a, z, used; int32_t off; uint8_t ok, ex, fast, tag; } seg[SEG_N];
static struct { uint32_t id, k, b; } sck[SCK_N];
static uint32_t seg_seq, sck_n; static uint8_t seg_on, seg_tag;
static int8_t   seg_i = -1;                                    /* tratto della lettura in corso */
static int seg_new(uint32_t k, uint32_t b, uint32_t kt, int ex, uint32_t lead)   /* si legge da kt; il frame k <= kt - lead e' al byte b */
{
    int r = seg_i;                                             /* un passo del SEARCH prende il posto di quello prima */
    if (r < 0 || !seg[r].fast || seg[r].z - seg[r].a > 100) {   /* il meno recente, prima tra gli esatti */
        uint32_t v = 0xFFFFFFFFu;
        for (int i = 0; i < SEG_N; i++) { uint32_t u = seg[i].used | (uint32_t)(seg[i].id && !seg[i].ex) << 31; if (u < v) { v = u; r = i; } }
    }
    memset(&seg[r], 0, sizeof seg[r]);
    seg[r].id = ex ? cur_id : (seg_seq += 2); seg[r].file = cur_id; seg[r].b = b; seg[r].a = k + lead; seg[r].z = kt; seg[r].ex = seg[r].ok = (uint8_t)ex; seg[r].used = ++run_clk; seg[r].fast = g_dec_fast; seg[r].tag = seg_tag = (uint8_t)(seg_tag % 250 + 1); seg_on = 1;
    return r;
}
static void seg_here(dec_t *d)                                 /* la lettura in corso, se e' esatta */
{
    const uint32_t lead = MP3_LEAD(d->mp3_spf);
    if (!d->mp3_cbr && !sc.done && sp_id == cur_id) seg_i = (int8_t)seg_new(d->mk, d->in_byte + d->in_pos, d->mk + lead, 1, lead);
}
static int seg_mine(void)                                      /* tratti stimati di questo file */
{
    int n = 0;
    for (int i = 0; i < SEG_N; i++) n += seg[i].id && !seg[i].ex && seg[i].file == cur_id;
    return n;
}
static void sc_take(dec_t *d)                                  /* la tabella passa a questo file */
{
    memset(&sc, 0, sizeof sc); seg_i = -1; seg_on = 0;
    for (int i = 0; i < SEG_N; i++) if (seg[i].ex) memset(&seg[i], 0, sizeof seg[i]); else seg[i].ok = 0, seg[i].off = 0;
    if (seg_mine()) { seg_on = 1; sc.vbr = 1; d->mp3_cbr = 0; }
    sc.id = cur_id; sc.byte = d->mp3_data; sc.step = 16; sc.n = 1; sc_at[0] = d->mp3_data;
    if (d->scan_open) d->scan_open = 1;
    seg_here(d);
}
static int seg_find(uint32_t kt)                               /* l'ultimo tratto sentito che contiene kt */
{
    int r = -1;
    for (int i = 0; i < SEG_N; i++) if (seg[i].id && seg[i].file == cur_id && kt >= seg[i].a && kt <= seg[i].z + 2 && (r < 0 || seg[i].used > seg[r].used)) r = i;
    return r;
}
static void seg_at(uint32_t k, uint32_t byte)                  /* letto il frame k (numeri del tratto) */
{
    if (seg_i < 0) return;
    if (k <= seg[seg_i].z) return;                             /* gia' sentito */
    seg[seg_i].z = k;
    if ((seg[seg_i].ex ? k >= sc.k : !seg[seg_i].ok) && k % SCK_STEP == 0) { sck[sck_n].id = sp_id; sck[sck_n].k = k; sck[sck_n].b = byte; sck_n = (sck_n + 1) % SCK_N; }
}
uint32_t dec_exact(const dec_t *d)
{
    if (!d->open || d->fmt != FMT_MP3 || d->mp3_cbr) return 0xFFFFFFFFu;
    if (sc.id != cur_id) return 0;
    uint32_t p = sc.k * d->mp3_spf;
    return sc.done ? 0xFFFFFFFFu : p > d->mp3_delay ? p - d->mp3_delay : 0;
}
uint32_t dec_count(const dec_t *d) { return dec_scan_mine(d) && sc.done && d->mp3_est && !d->mp3_cbr ? sc.k * d->mp3_spf : 0; }
int dec_est(const dec_t *d) { return d->open && seg_i >= 0 && !seg[seg_i].ex && !(seg[seg_i].ok && !seg[seg_i].off); }
uint8_t dec_seg(const dec_t *d) { return !d->open || d->fmt != FMT_MP3 || d->mp3_cbr ? 0 : seg_i >= 0 ? seg[seg_i].tag : sc.id == cur_id ? DEC_EXACT : 0; }
/* Tratto chiesto con g_dec_seg: quello dove il brano e' ora, anche se il punto sta pure in uno letto dopo (cue preparato) o e' un po' oltre la fine (SEG_ON frame).
 * -1 = numeri esatti, -2 = decide seg_find */
#define SEG_ON 64
static int seg_want(uint32_t kt)
{
    if (g_dec_seg == DEC_EXACT) return -1;
    for (int i = 0; i < SEG_N && g_dec_seg; i++) if (seg[i].id && seg[i].tag == g_dec_seg && seg[i].file == cur_id)
        return kt >= seg[i].a && kt <= seg[i].z + SEG_ON ? i : seg[i].ex ? -1 : -2;
    return -2;
}
static int seg_same(const dec_t *d)                            /* la lettura in corso ha gia' quei numeri */
{
    if (!g_dec_seg || d->fmt != FMT_MP3) return 1;
    return g_dec_seg == DEC_EXACT ? seg_i < 0 || seg[seg_i].ex : seg_i >= 0 && seg[seg_i].tag == g_dec_seg;
}
int dec_scan_mine(const dec_t *d) { return d->open && d->fmt == FMT_MP3 && sc.id == cur_id; }
/* Byte previsto del frame k di un CBR: il vero sta tra qui e qui + CBR_ERR(k) (mp3_cbr e' in millesimi) */
#define CBR_AT(d, k)  ((d)->mp3_data + (uint32_t)((uint64_t)(k) * (d)->mp3_cbr / 1000))
#define CBR_ERR(k)    ((k) / 1000 + 3)
/* File senza Xing ne' Info: e' CBR solo se i frame sono dove il bitrate del primo li prevede (quattro punti). Altrimenti la ricerca lo tratta da VBR;
 * la durata la stima dec_probe e la corregge la scansione (dec_count) */
static void mp3_cbr_check(dec_t *d)
{
    uint8_t *b = ioc_buf; UINT got; uint32_t n = (uint32_t)((uint64_t)(d->io.fsize - d->mp3_data) * 1000 / d->mp3_cbr);
    ioc_own = NULL;
    for (uint32_t q = 1; q <= 4; q++) {
        uint32_t k = n * q / 5, at = CBR_AT(d, k), i = 0, w = CBR_ERR(k) + 1; mp3hdr_t h;
        if (w > 1000) w = 1000;
        if (f_lseek(&d->io.f, at - 1) != FR_OK || f_read(&d->io.f, b, w + 4, &got) != FR_OK || got < w + 4) return;
        while (i <= w && !(mp3_hdr(b + i, &h) && h.rate == d->rate && h.len + 1 >= d->mp3_cbr / 1000 && h.len <= d->mp3_cbr / 1000 + 1)) i++;
        if (i > w) { d->mp3_cbr = 0; return; }
    }
}

/* ---------------- MP3 frame per frame ---------------- */
#define MP3_IN 8192
static void mp3_reset_at(dec_t *d, uint32_t byte, uint32_t k)
{
    memset(d->mdec, 0, sizeof(drmp3dec));
    d->in_byte = byte; d->in_len = 0; d->in_pos = 0; d->mk = k; d->out_n = 0; d->out_pos = 0; d->eof = 0;
    io_seek_abs(&d->io, byte);
}
/* almeno 2 KB (un frame e l'intestazione dopo) in d->in; 0 = file finito */
static int mp3_fill(dec_t *d)
{
    while (d->in_len - d->in_pos < 2048 && !d->eof) {
        memmove(d->in, d->in + d->in_pos, d->in_len - d->in_pos);
        d->in_byte += d->in_pos; d->in_len -= d->in_pos; d->in_pos = 0;
        uint32_t got = (uint32_t)io_read(&d->io, d->in + d->in_len, 4096);
        if (!got) d->eof = 1;
        d->in_len += got;
    }
    return d->in_pos < d->in_len;
}
/* decodifica il prossimo frame in d->out; 0 = fine del file */
static int mp3_next(dec_t *d)
{
    for (;;) {
        if (!mp3_fill(d)) return 0;
        uint32_t at = d->in_byte + d->in_pos;
        drmp3dec_frame_info info;
        int n = drmp3dec_decode_frame((drmp3dec *)d->mdec, d->in + d->in_pos, (int)(d->in_len - d->in_pos), d->out, &info);
        if (info.frame_bytes <= 0) { if (d->eof) return 0; d->in_pos = d->in_len; continue; }
        d->in_pos += (uint32_t)info.frame_bytes;
        if (!info.layer) continue;                             /* spazzatura saltata, nessun frame */
        uint32_t k = d->mk++;
        seg_at(k, at);
        mark_put(at, k ? (k + MP3_LEAD(d->mp3_spf)) * d->mp3_spf - d->mp3_delay : 1, MP3_STEP);   /* dal primo frame e' tutto esatto (1 e non 0: 0,0 e' il segno vuoto) */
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
/* newlib, quando la memoria in cima non basta, chiede al sistema il blocco intero senza contare quella gia' sua: dopo un file con blocchi piu' piccoli (MP3, FLAC
 * da 1152) un FLAC normale non ci stava piu' (READ ERROR). La si prende tutta la prima volta: poi ogni apertura trova la memoria intera */
static void heap_all(void)
{
    for (size_t n = 49120; n > 32768; n -= 1024) { void *volatile p = malloc(n); if (p) { free(p); return; } }
}
int dec_open(dec_t *d, const char *path, int fmt)
{
    memset(d, 0, sizeof *d);
    heap_all();
    if (io_open(&d->io, path)) return -1;
    d->fmt = (uint8_t)fmt;
    d->io.cached = 1; ioc_need = 0; run_i = -1; run_tmp = 0; run_first = (mark_t){ 0, 0 };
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
        if (d->io.f.obj.fs) d->scanf = d->io.f;                /* secondo handle senza rileggere la cartella */
        if (d->scanf.obj.fs || f_open(&d->scanf, path, FA_READ) == FR_OK) d->scan_open = 1;
    } else goto fail;
    if (!d->rate || !d->ch) { dec_close(d); return -1; }
    io_sum(&d->io);
    d->open = 1; d->pos = 0; cur_d = d; cur_id = sp_id = d->io.id; cur_rate = d->rate; seg_i = -1;
    if (fmt == FMT_MP3) {
        if (d->mp3_cbr && !d->mp3_info) mp3_cbr_check(d);
        if (sc.id == cur_id) { d->scan_done = sc.done; if (sc.vbr) d->mp3_cbr = 0; seg_here(d); }
    }
    cur_ok = !d->io.f.obj.fs || (MAP_OK(&d->io) && io_map(&d->io));
    keep_all();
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
        else if (d->fmt == FMT_FLAC) { drflac_close((drflac *)d->h); }
    }
    d->h = NULL;
    free(d->mdec); free(d->in); free(d->out); free(d->io.big); d->mdec = NULL; d->in = NULL; d->out = NULL; d->io.big = NULL;
    if (d->open) f_close(&d->io.f);
    if (ioc_own == &d->io) ioc_own = NULL;
    if (d->scan_open) f_close(&d->scanf);
    if (d->open) { cur_id = 0; cur_ok = 0; for (int i = 0; i < KEEP_N; i++) g_lib.kept_ms[i] = 0; }   /* a file chiuso il lancio deve anche riaprirlo */
    d->open = 0; d->scan_open = 0; seg_i = -1;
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
            if (!left) mark_put(flac_at(d, fl), (uint32_t)fl->currentPCMFrame, FLAC_STEP);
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

int dec_ready(const dec_t *d) { return d->open && d->fmt == FMT_FLAC ? (int)((drflac *)d->h)->currentFLACFrame.pcmFramesRemaining : 0; }
/* MP3: dal segno (o dal punto della tabella) piu' vicino si scorrono solo le intestazioni, tenendo da parte gli ultimi 511 byte di dati (il serbatoio
 * di bit), e si decodifica dal frame prima del bersaglio (due per l'MPEG-2, che ha un granulo solo): bastano perche' i filtri siano esatti.
 * Se la scansione non e' ancora arrivata li' la partenza e' stimata (mp3_guess) e la lettura ha i numeri di un tratto suo (seg). Con g_dec_exact, mai. */
static void mp3_bits(drmp3dec *x, const uint8_t *m, int n)     /* mette in fondo al serbatoio i dati di un frame non decodificato */
{
    const int max = (int)sizeof x->reserv_buf;
    if (n > max) { m += n - max; n = max; }
    int old = x->reserv < max - n ? x->reserv : max - n;
    memmove(x->reserv_buf, x->reserv_buf + x->reserv - old, (size_t)old);
    memcpy(x->reserv_buf + old, m, (size_t)n); x->reserv = old + n;
}
static void mp3_walk(dec_t *d, uint32_t kt, uint32_t target)
{
    uint32_t w = 1152 / d->mp3_spf, kw = kt > w ? kt - w : 0;  /* primo frame da decodificare */
    while (mp3_fill(d)) {
        const uint8_t *h = d->in + d->in_pos; mp3hdr_t f; uint32_t left = d->in_len - d->in_pos;
        if (left < 4) break;
        if (!mp3_hdr(h, &f)) { d->in_pos++; continue; }
        if (d->mk >= kw || f.len > left) { memcpy(((drmp3dec *)d->mdec)->header, h, 4); break; }
        uint32_t side = 4 + (h[1] & 1 ? 0 : 2) + (f.mpeg1 ? (f.mono ? 17 : 32) : (f.mono ? 9 : 17));
        uint32_t p = (d->mk + MP3_LEAD(d->mp3_spf)) * d->mp3_spf - d->mp3_delay;
        if (p <= target) run_first = (mark_t){ d->in_byte + d->in_pos, p };   /* piu' vicino del punto da cui si e' partiti */
        if (f.len > side) mp3_bits((drmp3dec *)d->mdec, h + side, (int)(f.len - side));
        d->in_pos += f.len; d->mk++;
        ioc_need = d->in_byte + d->in_pos + (kt - d->mk + 3) * (f.len + 1) + 2048;
    }
}
static uint32_t mp3_len(const dec_t *d, const mark_t *lo, const mark_t *hi)   /* lunghezza media dei frame: qui attorno, o nel file */
{
    if (d->mp3_cbr) return d->mp3_cbr / 1000;
    if (lo->p && hi->p - lo->p < 32 * 1152) return (uint32_t)((uint64_t)(hi->b - lo->b) * d->mp3_spf / (hi->p - lo->p));
    return d->frames ? (uint32_t)((uint64_t)(d->io.fsize - d->mp3_data) * d->mp3_spf / d->frames) : 1044;
}
/* Stima del byte del punto target: tabella Xing (1/256 del file) o proporzione, poi la prima intestazione confermata da quella dopo */
static uint32_t mp3_guess(dec_t *d, uint64_t target)
{
    double frac = (double)target / (double)d->frames; uint32_t byte;
    if (frac > 0.999) frac = 0.999;
    if (d->mp3_has_toc) {
        int p = (int)(frac * 100); double a = d->mp3_toc[p], b = p < 99 ? d->mp3_toc[p + 1] : 256;
        byte = (uint32_t)((a + (b - a) * (frac * 100 - p)) / 256.0 * d->mp3_tocbytes);
    } else byte = d->mp3_data + (uint32_t)(frac * (d->io.fsize - d->mp3_data));
    if (byte < sc.byte) byte = sc.byte;                      /* prima e' gia' scandito: li' non c'e' */
    uint8_t c; uint32_t got = 0;
    for (int q = 0; q < 2 && got < 3072; q++) {                /* si guarda nel buffer di lettura; se quel che resta non basta (un frame e l'inizio di un altro) si rilegge */
        if (q) ioc_own = NULL;
        io_seek_abs(&d->io, byte);
        if (!io_read(&d->io, &c, 1)) return byte;
        got = ioc_start + ioc_len - byte;
    }
    const uint8_t *b = ioc_buf + (byte - ioc_start); if (got > 3072) got = 3072;
    for (uint32_t i = 0; i + 4 <= got; i++) {
        mp3hdr_t h, g;
        if (mp3_hdr(b + i, &h) && h.rate == d->rate && (i + h.len + 4 > got || (mp3_hdr(b + i + h.len, &g) && g.rate == h.rate))) return byte + i;
    }
    return byte;
}
static int mp3_seek(dec_t *d, uint64_t target)
{
    uint64_t kt = (target + d->mp3_delay) / d->mp3_spf;     /* frame MP3 che contiene il bersaglio */
    const uint32_t lead = MP3_LEAD(d->mp3_spf);
    mark_t lo = { 0, 0 }, hi = { 0xFFFFFFFFu, 0xFFFFFFFFu };
    uint32_t byte = d->mp3_data; int32_t k0 = 0; int s = -1;
    if (sc.id != cur_id && seg_mine()) sc_take(d);             /* si torna su un file gia' ascoltato da una stima */
    const int cov = sc.id == cur_id && (sc.done || kt < sc.k);
    const int w = seg_want((uint32_t)kt), exa = g_dec_exact || w == -1;
    if (seg_on && sc.id == cur_id && !d->mp3_cbr) {
        s = w >= 0 ? w : seg_find((uint32_t)kt);             /* hot cue, loro seguito e SEARCH appena si puo': sempre esatti */
        if (w < 0 && s >= 0 && !seg[s].ex && (exa || keep_is((uint32_t)target) || (g_dec_fast && cov))) s = -1;
    }
    sp_id = s < 0 ? cur_id : seg[s].id;
    mark_lim(sp_id, (uint32_t)target, &lo, &hi);
    if (lo.p > 1) { byte = lo.b; k0 = (int32_t)((lo.p + d->mp3_delay) / d->mp3_spf - lead); }
    if (lo.p && (uint32_t)target - lo.p <= keep_near()) {}   /* gia' letto da poco: e' la lettura che si e' sentita */
    else {
        if (sc.id != cur_id) sc_take(d);
        int32_t off = s < 0 ? 0 : seg[s].off, kr = (int32_t)kt - off;   /* numero vero del frame */
        if ((s < 0 || seg[s].ok) && (kr <= (int32_t)lead || sc.done || kr < (int32_t)sc.k)) {
            int32_t j = kr > (int32_t)lead ? (kr - (int32_t)lead) / (int32_t)sc.step : 0;
            if (j >= sc.n) j = sc.n - 1;
            while (j < sc.n && j * (int32_t)sc.step + off < 0) j++;
            byte = j < sc.n ? sc_at[j] : sc.byte; k0 = (j < sc.n ? j * (int32_t)sc.step : (int32_t)sc.k) + off;   /* oltre l'ultimo punto: dove e' arrivata la scansione */
        } else if (s >= 0) {                                 /* tratto gia' sentito: dall'inizio, o dall'ultimo punto letto prima */
            if (seg[s].a - lead > (uint32_t)k0 || !lo.p) { byte = seg[s].b; k0 = (int32_t)(seg[s].a - lead); }
            if (seg[s].ok && (int32_t)sc.k + off > k0 && kr >= (int32_t)(sc.k + lead)) { byte = sc.byte; k0 = (int32_t)sc.k + off; }
            for (int i = 0; i < SCK_N; i++) if (sck[i].id == sp_id && sck[i].k + lead <= kt && (int32_t)sck[i].k > k0) { byte = sck[i].b; k0 = (int32_t)sck[i].k; }
        } else if (d->mp3_cbr) {                             /* CBR: il frame k inizia a k x lunghezza media (+1 byte) */
            k0 = (int32_t)(kt - lead);
            byte = CBR_AT(d, k0);
            uint8_t b[16];
            uint32_t s0 = byte > d->mp3_data + 2 ? byte - 2 : d->mp3_data;
            if (io_seek_abs(&d->io, s0)) {
                uint32_t got = (uint32_t)io_read(&d->io, b, sizeof b);
                for (uint32_t i = 0; i + 4 <= got; i++) {
                    mp3hdr_t h; if (!mp3_hdr(b + i, &h)) continue;
                    uint32_t at = s0 + i;                     /* il frame giusto e' quello piu' vicino alla stima */
                    if (at + 3 >= byte) { byte = at; break; }
                }
            }
        } else if (exa || !d->frames || kt < sc.k + 2 * lead) { byte = sc.byte; k0 = (int32_t)sc.k; }   /* poco oltre la scansione: ancora esatto */
        else {                                               /* tabella non ancora pronta: stima */
            byte = mp3_guess(d, target); k0 = (int32_t)(kt - lead);
            s = seg_new((uint32_t)k0, byte, (uint32_t)kt, 0, lead); sp_id = seg[s].id;
        }
    }
    if (s < 0 && (seg_on || !cov) && !d->mp3_cbr && sc.id == cur_id) s = seg_new((uint32_t)k0, byte, (uint32_t)kt, 1, lead);
    seg_i = (int8_t)s; if (s >= 0) seg[s].used = ++run_clk;
    mp3_reset_at(d, byte, (uint32_t)k0);
    run_first = (mark_t){ byte, k0 ? ((uint32_t)k0 + lead) * d->mp3_spf - d->mp3_delay : 1 };
    if (k0 < (int32_t)kt) ioc_need = byte + ((uint32_t)kt - (uint32_t)k0 + 3) * (mp3_len(d, &lo, &hi) + 1) + 2048;   /* poi mp3_walk lo corregge */
    mp3_walk(d, (uint32_t)kt, (uint32_t)target);
    d->skip_to = target;
    return 0;
}

/* FLAC: ricerca per interpolazione tra due punti (frame, byte) noti. Le sonde leggono solo l'intestazione del frame
 * (4 KB, niente decodifica), poi si decodifica il solo frame d'arrivo: con la binaria di dr_flac ~12 frame decodificati
 * (0,3-0,4 s a 96 kHz), con la prima versione (t52) 2 frame interi + ~2 in avanti, ~70 KB. Serve al SEARCH. 1 = fatto. */
/* 2.66t80: memoria delle sonde (byte b -> il primo frame FLAC da b in poi inizia al campione p), per file. Restringe
 * i limiti della ricerca successiva: nel SEARCH i salti sono vicini tra loro e il rilascio torna su punti gia' sondati,
 * cosi' bastano 1-2 sonde. Inoltre fino a 14 passi (prima 8: i casi falliti passavano alla ricerca di dr_flac, 0,6 s),
 * con la bisezione quando l'interpolazione non avanza. */
/* Appena letta un'intestazione FLAC trovata cercando da tb: il byte dove comincia davvero (5-16 byte, CRC-8 in fondo), 0 = non trovato. I segni devono
 * essere esatti: da loro si ricava quanto leggere */
static uint32_t flac_head(dec_t *d, const drflac *fl, uint32_t tb)
{
    const drflac_bs *bs = &fl->bs; decio_t *io = &d->io; uint8_t h[16];
    uint32_t e = flac_at(d, fl), v = io->vpos, max = e - tb < 16 ? e - tb : 16, l2 = bs->nextL2Line * (uint32_t)sizeof(drflac_cache_t) - DRFLAC_CACHE_L1_BITS_REMAINING(bs) / 8;
    if (l2 >= max) memcpy(h + 16 - max, (const uint8_t *)bs->cacheL2 + l2 - max, max);
    else {                                                     /* a cavallo di due letture di dr_flac */
        io->vpos = io->base + e - max; int ok = io_read(io, h + 16 - max, max) == max; io->vpos = v;
        if (!ok) return 0;
    }
    for (uint32_t n = 5; n <= max; n++) {
        const uint8_t *q = h + 16 - n; uint8_t c = 0;
        if (q[0] != 0xFF || (q[1] & 0xFC) != 0xF8) continue;
        for (uint32_t i = 0; i + 1 < n; i++) c = drflac_crc8_byte(c, q[i]);
        if (c == q[n - 1]) return e - n;
    }
    return 0;
}
/* Si va avanti decodificando da dove si e': si legge solo fin dove finisce il primo settore da frame, se e' segnato. Torna il segno prima di frame */
static uint32_t flac_need(dec_t *d, uint32_t frame)
{
    mark_t a = { 0, 0 }, z = { 0xFFFFFFFFu, 0xFFFFFFFFu }, e = z, x = a;
    mark_lim(cur_id, frame, &a, &z); mark_lim(cur_id, frame + SECT(1), &x, &e);
    if (e.b != 0xFFFFFFFFu) ioc_need = d->io.base + e.b + 16;
    return a.p;
}
/* L'intestazione appena letta e' di questo file: frequenza, canali e, coi blocchi numerati, tutti uguali tranne l'ultimo */
static int flac_same(const drflac *fl)
{
    const drflac_frame_header *h = &fl->currentFLACFrame.header; uint32_t c = h->channelAssignment;
    if ((h->sampleRate && h->sampleRate != fl->sampleRate) || (c < 8 ? c + 1 : 2) != fl->channels) return 0;
    return h->pcmFrameNumber || !h->flacFrameNumber || h->blockSizeInPCMFrames == fl->maxBlockSizeInPCMFrames || ((uint64_t)h->flacFrameNumber + 1) * fl->maxBlockSizeInPCMFrames >= fl->totalPCMFrameCount;
}
static int flac_iseek(dec_t *d, uint64_t frame, int again)
{
    drflac *fl = (drflac *)d->h;
    uint64_t lb = fl->firstFLACFramePosInBytes, lp = 0, hb = d->io.fsize - d->io.base, hp = fl->totalPCMFrameCount, p0, p1;
    const uint64_t mb = fl->maxBlockSizeInPCMFrames ? fl->maxBlockSizeInPCMFrames : 4096, near = keep_near(), step = mb + (mb > FLAC_STEP ? mb : FLAC_STEP);
    if (!hp || frame >= hp || hb <= lb) return 0;
    if (isc_id != d->io.id) { isc_id = d->io.id; isc_n = isc_w = 0; }
    mark_t lo = { (uint32_t)lb, 0 }, hi = { (uint32_t)hb, (uint32_t)hp };
    for (uint32_t i = 0; i < fl->seekpointCount; i++) {             /* limiti: tabella del file, sonde gia' fatte, segni */
        const drflac_seekpoint *s = &fl->pSeekpoints[i];
        if (s->pcmFrameCount && s->firstPCMFrame < hp) lim((mark_t){ (uint32_t)(lb + s->flacFrameOffset), (uint32_t)s->firstPCMFrame }, (uint32_t)frame, &lo, &hi);
    }
    for (uint32_t i = 0; i < isc_n; i++) lim(isc[i], (uint32_t)frame, &lo, &hi);
    mark_lim(cur_id, (uint32_t)frame, &lo, &hi);
    lb = lo.b; lp = lo.p; hb = hi.b; hp = hi.p;
    int ok = 0, slow = 0, over = 0, lancio = keep_is((uint32_t)frame);
    for (int it = 0; it < 14 && hb > lb && hp > lp; it++) {
        uint64_t span = hb - lb, n = hp - lp;
        uint64_t s = frame - frame % mb; if (s < lp) s = lp;            /* inizio del blocco cercato (blocchi tutti uguali; se no si parte un po' prima) */
        uint64_t tb = lb + (uint64_t)((double)(s - lp) * (double)span / (double)n);
        uint64_t back = span * mb / n / 2;                             /* mezzo blocco prima: si atterra sul frame giusto */
        tb = tb > lb + back ? tb - back : lb;
        if (slow) tb = lb + span / 2;                                  /* l'interpolazione non avanza: bisezione */
        const uint32_t end = (uint32_t)frame + SECT(1);                /* fine del primo settore: puo' toccare il blocco dopo */
#define LEN(c) (uint32_t)((double)(c) * (double)span / (double)n * 1.125)   /* byte di c campioni, dalla media tra i due limiti */
        ioc_need = 1;                                                  /* sonda: 4 KB */
        /* Da un segno lontano piu' blocchi (blocchi piccoli) si riparte solo se costa meno di una sonda, ~7 KB; nel lancio di un posto sempre: e' cio' che kept_ms conta */
        if (frame - lp < near && (lancio || frame - lp < 2 * mb + 7168 * n / span)) {                                       /* 2.66t112: il blocco giusto e' gia' noto: subito tutto (dr_flac legge a pezzi di 4 KB) */
            mark_t a = { (uint32_t)lb, (uint32_t)lp }, z = { (uint32_t)hb, (uint32_t)hp };
            if (end > hp) {                                            /* se non e' segnato si stima grande come questo */
                z = (mark_t){ 0xFFFFFFFFu, 0xFFFFFFFFu }; mark_lim(cur_id, end, &a, &z);
                if (z.b == 0xFFFFFFFFu) z = (mark_t){ (uint32_t)(2 * hb - lb), (uint32_t)(2 * hp - lp) };
            }
            tb = lb; ioc_need = d->io.base + (uint32_t)lb + (z.p - lp <= near + mb ? z.b - (uint32_t)lb + 16 : LEN(end + mb - lp));
            drflac_crc16_live = 0;                                     /* basta l'intestazione (CRC-8 e numero del blocco) */
        }
        g_is_probe++;
        if (!drflac__seek_to_byte(&fl->bs, tb)) break;
        int h = 0, got;                                                /* nei dati ci sono intestazioni false: dr_flac si ferma, o da' un numero a caso. Si passa alla prossima */
        do {
            got = drflac__read_next_flac_frame_header(&fl->bs, fl->bitsPerSample, &fl->currentFLACFrame.header);
            if (got) drflac__get_pcm_frame_range_of_current_flac_frame(fl, &p0, &p1);
        } while (tb != lb && (!got || p0 < lp || p0 > hp || !flac_same(fl)) && ++h < 8);
        if (!got || h == 8) break;
        if (tb == lb && p0 != lp && again) { mark_drop(); isc_n = isc_w = 0; fl->seekpointCount = 0; return flac_iseek(d, frame, 0); }   /* limite sbagliato: si riparte senza */
        if (p0 < lp || p0 > hp) break;                                 /* intestazione falsa: si lascia fare a dr_flac */
        uint32_t at = flac_head(d, fl, (uint32_t)tb);
        if (at) isc_add(at, (uint32_t)p0);
        if (g_dec_fast && (p0 > frame ? p0 - frame : frame - p0) < fl->sampleRate / 10) {   /* SEARCH: si parte dal frame trovato */
            ioc_need = 0;
            if (drflac__decode_flac_frame(fl) != DRFLAC_SUCCESS) break;
            fl->currentPCMFrame = p0; ok = 1; break;
        }
        if (p0 > frame) { if (tb <= lb) break; slow = over && hb - tb < span / 8; over = 1; hb = tb; hp = p0; continue; }   /* tb, non at: davanti a lui la prossima sonda deve avanzare */
        if (frame - p0 < (tb == lb ? near : step)) {
            if (ioc_need == 1) ioc_need = at ? d->io.base + at + LEN(end + mb - p0) : 0;
            if (drflac__decode_flac_frame(fl) != DRFLAC_SUCCESS) break;
            fl->currentPCMFrame = p0; if (at) run_first = (mark_t){ at, (uint32_t)p0 };
            uint64_t k = frame - p0;
            ok = drflac__seek_forward_by_pcm_frames(fl, k) == k;
            if (ok) fl->currentPCMFrame = frame;
            break;
        }
        slow = tb - lb < span / 8 || p0 == lp;
        lb = tb; lp = p0;
    }
    if (!ok) { ioc_need = 0; drflac_crc16_live = 1; DRFLAC_ZERO_MEMORY(&fl->currentFLACFrame, sizeof fl->currentFLACFrame); }
    return ok;
}
/* ADPCM: ogni blocco si decodifica da solo. dr_wav all'indietro ripartiva dall'inizio del file (decine di secondi) */
static int wav_seek_frame(dec_t *d, uint64_t frame)
{
    drwav *w = (drwav *)d->h; int ms = w->translatedFormatTag == DR_WAVE_FORMAT_ADPCM;
    if (ms || w->translatedFormatTag == DR_WAVE_FORMAT_DVI_ADPCM) {
        uint32_t ba = w->fmt.blockAlign, hd = (ms ? 7u : 4u) * w->channels;
        if (ba > hd) {
            uint32_t spb = (ba - hd) * 2 / w->channels + (ms ? 2 : 1); uint64_t k = frame / spb;
            if (!io_seek_abs(&d->io, (int64_t)(w->dataChunkDataPos + k * ba))) return 0;
            memset(&w->msadpcm, 0, sizeof w->msadpcm); memset(&w->ima, 0, sizeof w->ima);
            w->readCursorInPCMFrames = k * spb;
        }
    }
    return drwav_seek_to_pcm_frame(w, frame);
}

int dec_seek(dec_t *d, uint64_t frame)
{
    if (!d->open) return -1;
    if (d->fmt == FMT_FLAC) {                                  /* fine del blocco in corso: il ritorno al brano ricade quasi sempre qui, e senza segno leggeva anche il blocco dopo */
        drflac *fl = (drflac *)d->h; uint32_t left = fl->currentFLACFrame.pcmFramesRemaining;
        if (left || run_i >= 0) mark_put(flac_at(d, fl), (uint32_t)fl->currentPCMFrame + left, FLAC_STEP);   /* left = 0: solo a lettura avviata */
    }
    if (run_i == RUN_N - 1) run_i = -1;                        /* la coda di passaggio non continua come brano: run_pick la copia */
    run_tmp = g_dec_fast;
    if (d->fmt == FMT_FLAC && !g_dec_fast) flac_need(d, (uint32_t)frame);
    if (frame == d->pos && !(g_dec_exact && sp_id != cur_id) && seg_same(d)) return 0;
    run_i = -1; run_first = (mark_t){ 0, 0 }; ioc_need = 0;
    int was = cur_ok;
    cur_ok = (uint8_t)io_map(&d->io);                          /* mappa dei cluster: i salti non rileggono la catena FAT */
    if (cur_ok && !was) keep_all();
    uint32_t t0 = plat_us();
    int ok;
    if (d->fmt == FMT_MP3) ok = mp3_seek(d, frame) == 0;
    else if (d->fmt == FMT_WAV) ok = wav_seek_frame(d, frame);
    else {
        /* Avanti di poco si decodifica da dove si e', altrimenti flac_iseek; per ultima la ricerca di dr_flac (binaria; la forza bruta,
         * all'indietro, rilegge dall'inizio del file) */
        drflac *fl = (drflac *)d->h;
        uint64_t cur = fl->currentPCMFrame;
        int fwd = !g_dec_fast && frame >= cur && frame - cur <= 2 * (uint64_t)fl->maxBlockSizeInPCMFrames;
        if (fwd && flac_need(d, (uint32_t)frame) > cur) fwd = 0;       /* c'e' un segno piu' avanti */
        fl->_noSeekTableSeek = 1; fl->_noBinarySearchSeek = fwd;
        drflac_crc16_live = 1;
        ok = !fwd && flac_iseek(d, frame, 1);
        if (!fwd) { if (ok) g_is_ok++; else g_is_fail++; }
        if (!ok) ok = drflac_seek_to_pcm_frame(fl, frame);
        drflac_crc16_live = 0;
        fl->_noSeekTableSeek = 0; fl->_noBinarySearchSeek = 0;
    }
    uint32_t dt = (plat_us() - t0) / 1000;
    g_seek_ms = dt; if (dt > g_seek_max) g_seek_max = dt; g_seek_n++;
    if (!ok) {                                                 /* il blocco di prima non c'entra piu' col punto del file: niente segni ne' resto (dec_ready) */
        if (d->fmt == FMT_FLAC) ((drflac *)d->h)->currentFLACFrame.pcmFramesRemaining = 0;
        return -1;
    }
    d->pos = frame;
    return 0;
}

/* Scansione delle intestazioni MP3: tabella frame -> byte, un punto ogni sc.step frame. Letture da 8 KB allineate ai settori e sempre in avanti: all'indietro
 * FatFs ripartirebbe dall'inizio della catena dei cluster (2.66t56). Con g_dec_hold la tabella di un altro file non si tocca */
void dec_background(dec_t *d)
{
    if (d->fmt != FMT_MP3 || !d->open || !d->scan_open || d->scan_done || (sc.id != cur_id && g_dec_hold)) return;
    if (sc.id != cur_id) sc_take(d);
    if (d->scan_open == 1) {                                   /* primo giro, o ripresa */
        if (f_lseek(&d->scanf, sc.byte) != FR_OK) goto fail;
        sc.bpos = sc.byte; sc.blen = 0; d->scan_open = 2;
    }
    uint32_t keep = sc.bpos + sc.blen - sc.byte; UINT got = 0;       /* byte gia' letti da riusare */
    if (keep > sc.blen) keep = 0;
    if (keep) memmove(sc_b, sc_b + (sc.byte - sc.bpos), keep);
    sc.bpos = sc.byte;
    UINT rq = (UINT)((sizeof sc_b - keep) & ~511u) - ((sc.byte + keep) & 511);
    if (f_read(&d->scanf, sc_b + keep, rq, &got) != FR_OK) goto fail;
    sc.err = 0;
    int eof = got < rq; uint32_t i = 0;
    sc.blen = keep + got; got = sc.blen;
    while (i + 4 <= got) {
        mp3hdr_t h;
        if (!mp3_hdr(sc_b + i, &h)) { i++; continue; }        /* fuori sincronia (ID3v1 in coda, spazzatura) */
        if (i + h.len > got && !eof) break;                  /* il frame continua nel blocco dopo */
        uint32_t at = sc.byte + i;
        if (sc.k && sc.k % sc.step == 0) {
            if (sc.n == MP3_SEEKPTS) {                       /* piena: un punto ogni due, passo doppio */
                for (int k = 0; k < MP3_SEEKPTS / 2; k++) sc_at[k] = sc_at[2 * k];
                sc.n = MP3_SEEKPTS / 2; sc.step *= 2;
            }
            if (sc.k % sc.step == 0) sc_at[sc.n++] = at;
        }
        if (d->mp3_cbr && (at + 3 < CBR_AT(d, sc.k) || at > CBR_AT(d, sc.k) + CBR_ERR(sc.k))) { d->mp3_cbr = 0; sc.vbr = 1; mark_drop(); }   /* non e' CBR: le posizioni calcolate erano sbagliate */
        if (seg_on) for (int k = 0; k < SEG_N; k++) if (seg[k].id && seg[k].file == cur_id && !seg[k].ok && at >= seg[k].b) {
            seg[k].off = (int32_t)(seg[k].a - MP3_LEAD(d->mp3_spf) - sc.k); seg[k].ok = 1;
        }
        sc.k++;
        i += h.len;
    }
    sc.byte += i;
    if (eof || i == 0) { sc.done = d->scan_done = 1; f_close(&d->scanf); d->scan_open = 0; }
    return;
fail:                                                          /* errore di lettura: si riprova dallo stesso punto, con una maniglia pulita */
    if (d->io.f.obj.fs) d->scanf = d->io.f;
    d->scan_open = ++sc.err < 20;
}
