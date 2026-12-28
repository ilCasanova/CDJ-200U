/* library.c - core 1: chiavetta montata, elenco delle voci (cartelle o playlist rekordbox), dischi virtuali,
 * decodifica verso il core 0, dati rekordbox del brano, lettura di CDJ_200.HEX, cronologia.
 * Tutto il lavoro lungo (scansione, elenco dei titoli) va a piccoli passi, cosi' la decodifica non si ferma. */
#include "engine.h"
#include "decoder.h"
#include "rb.h"
#include "ff.h"
#include "vfs.h"
#include <stdio.h>
#include <ctype.h>

lib_t       g_lib;
char        g_names[NAME_POOL];
trackinfo_t g_tinfo;
uint8_t     g_hexbuf[2048];
spsc_t      g_c1q, g_srcq;
static c1cmd_t  c1q_buf[16];
static srcblk_t srcq_buf[SRC_BLOCKS];

static FATFS fs;
static uint8_t mounted;

/* ---------------- elenco ---------------- */
typedef struct { uint32_t path; uint16_t part, nfiles; } folder_t;    /* path in path_pool */
static folder_t folders[MAX_DISCS];
static char     path_pool[PATH_POOL];
static uint32_t path_used, name_used;
static uint32_t pl_ids[RB_MAX_PL];

void engine_init(void)
{
    memset(&g_lib, 0, sizeof g_lib);
    g_lib.disc = -1; g_lib.browse_disc = -1;
    spsc_init(&g_c1q, c1q_buf, 16, sizeof(c1cmd_t));
    spsc_init(&g_srcq, srcq_buf, SRC_BLOCKS, sizeof(srcblk_t));
}
int c1_send(uint8_t cmd, uint8_t a, uint32_t x, uint32_t y, uint32_t gen)
{
    c1cmd_t c = { cmd, a, 0, x, y, gen };
    return spsc_push(&g_c1q, &c);
}
const char *disc_name(int i) { return (i >= 0 && i < g_lib.ndiscs) ? g_names + g_lib.name_off[i] : ""; }

static void bump(void) { MEMBAR(); g_lib.seq++; }

static int skip_dir(const char *n)
{
    return n[0] == '.' || !strcmp(n, "System Volume Information") || !strcmp(n, "$RECYCLE.BIN") || !strcasecmp(n, "PIONEER")
        || !strcmp(n, "RECYCLER") || !strcmp(n, "LOST.DIR");
}
static int add_name(const char *ascii)
{
    uint32_t n = (uint32_t)strlen(ascii) + 1;
    if (name_used + n > NAME_POOL) return -1;
    memcpy(g_names + name_used, ascii, n);
    name_used += n;
    return (int)(name_used - n);
}

/* --- scansione delle cartelle a passi: pila di DIR aperti --- */
#define SCAN_DEPTH 8
static DIR      sdir[SCAN_DEPTH];
static char     spath[SCAN_DEPTH][256];
static uint16_t saudio[SCAN_DEPTH];
static int      sdepth = -1;
static FILINFO  fno;

static void scan_start(void)
{
    path_used = 0; name_used = 0; g_lib.ndiscs = 0;
    sdepth = 0; spath[0][0] = 0; saudio[0] = 0;
    if (f_opendir(&sdir[0], "") != FR_OK) { sdepth = -1; g_lib.mount = MNT_ERROR; g_lib.merr = MERR_IO; bump(); return; }
    g_lib.scanning = 1; bump();
}
static void folder_done(int d)
{
    uint32_t n = saudio[d];
    if (!n) return;
    uint32_t plen = (uint32_t)strlen(spath[d]) + 1;
    if (path_used + plen > PATH_POOL) return;
    uint32_t poff = path_used;
    memcpy(path_pool + path_used, spath[d], plen); path_used += plen;
    const char *base = strrchr(spath[d], '/');
    base = base ? base + 1 : (spath[d][0] ? spath[d] : "ROOT");
    char nm[72], up[64];
    ascii_upper(up, base, sizeof up);
    for (uint32_t part = 0; part * MAX_TRACKS < n && g_lib.ndiscs < MAX_DISCS; part++) {
        if (part) snprintf(nm, sizeof nm, "%s (%lu)", up, (unsigned long)part + 1); else snprintf(nm, sizeof nm, "%s", up);
        int off = add_name(nm);
        if (off < 0) return;
        folder_t *f = &folders[g_lib.ndiscs];
        f->path = poff; f->part = (uint16_t)part;
        uint32_t left = n - part * MAX_TRACKS;
        f->nfiles = (uint16_t)(left > MAX_TRACKS ? MAX_TRACKS : left);
        g_lib.name_off[g_lib.ndiscs] = (uint32_t)off;
        g_lib.ndiscs++;
    }
}
static int path_cmp(int a, int b)
{
    const char *x = path_pool + folders[a].path, *y = path_pool + folders[b].path;
    int c = strcasecmp(x, y);
    return c ? c : folders[a].part - folders[b].part;
}
static void scan_finish(void)
{
    for (int i = 1; i < g_lib.ndiscs; i++)                   /* ordine alfabetico dei percorsi */
        for (int j = i; j > 0 && path_cmp(j - 1, j) > 0; j--) {
            folder_t t = folders[j]; folders[j] = folders[j - 1]; folders[j - 1] = t;
            uint32_t o = g_lib.name_off[j]; g_lib.name_off[j] = g_lib.name_off[j - 1]; g_lib.name_off[j - 1] = o;
        }
    g_lib.scanning = 0;
    if (!g_lib.ndiscs) { g_lib.merr = MERR_NOAUDIO; g_lib.mount = MNT_ERROR; }
    plog("scansione: %u voci, %lu byte di percorsi\n", g_lib.ndiscs, (unsigned long)path_used);
    bump();
}
static void scan_step(void)
{
    for (int k = 0; k < 16 && sdepth >= 0; k++) {
        if (f_readdir(&sdir[sdepth], &fno) != FR_OK || !fno.fname[0]) {
            f_closedir(&sdir[sdepth]);
            folder_done(sdepth);
            sdepth--;
            if (sdepth < 0) { scan_finish(); return; }
            continue;
        }
        if (fno.fattrib & (AM_HID | AM_SYS)) continue;
        if (fno.fattrib & AM_DIR) {
            if (skip_dir(fno.fname) || sdepth + 1 >= SCAN_DEPTH) continue;
            char *np = spath[sdepth + 1];
            if (snprintf(np, 256, "%s%s%s", spath[sdepth], spath[sdepth][0] ? "/" : "", fno.fname) >= 256) continue;
            if (f_opendir(&sdir[sdepth + 1], np) != FR_OK) continue;
            sdepth++; saudio[sdepth] = 0;
        } else if (dec_fmt_from_name(fno.fname)) {
            saudio[sdepth]++;
        }
    }
}

/* --- playlist rekordbox come voci --- */
static void pl_add(uint32_t id, const char *name)
{
    if (g_lib.ndiscs >= RB_MAX_PL - 1) return;
    int off = add_name(name); if (off < 0) return;
    pl_ids[g_lib.ndiscs] = id; g_lib.name_off[g_lib.ndiscs++] = (uint32_t)off;
}
static void playlists_build(void)
{
    name_used = 0; g_lib.ndiscs = 0;
    rb_playlists(pl_add);
    int off = add_name("USB FOLDERS");                         /* in fondo: ritorno alle cartelle */
    if (off >= 0) g_lib.name_off[g_lib.ndiscs++] = (uint32_t)off;
    bump();
}

/* --- file di una cartella, ordinati per nome --- */
typedef struct { char *pool; uint32_t size, used; uint32_t off[MAX_TRACKS]; int n; } namelist_t;
static char     fn_mem[16384], br_mem[8192];
static namelist_t fnl = { fn_mem, sizeof fn_mem, 0, {0}, 0 }, brl = { br_mem, sizeof br_mem, 0, {0}, 0 };
static char     disc_dir[256];
#define fn_pool (fnl.pool)
#define fn_off  (fnl.off)
static dec_t    dec;
/* compatta il pool tenendo solo i nomi in elenco (spostamenti sempre verso sinistra) */
static void nl_compact(namelist_t *l)
{
    int ord[MAX_TRACKS];
    for (int k = 0; k < l->n; k++) ord[k] = k;
    for (int i = 1; i < l->n; i++) for (int j = i; j > 0 && l->off[ord[j - 1]] > l->off[ord[j]]; j--) { int t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t; }
    uint32_t u = 0;
    for (int k = 0; k < l->n; k++) {
        uint32_t o = l->off[ord[k]], ll = (uint32_t)strlen(l->pool + o) + 1;
        memmove(l->pool + u, l->pool + o, ll); l->off[ord[k]] = u; u += ll;
    }
    l->used = u;
}
/* file audio della voce i (sua parte di 99), ordinati senza distinguere maiuscole. Cartella in dir. */
static int list_folder(int i, namelist_t *l, char *dir)
{
    folder_t *f = &folders[i];
    strncpy(dir, path_pool + f->path, 255); dir[255] = 0;
    DIR d;
    l->n = 0; l->used = 0;
    if (f_opendir(&d, dir) != FR_OK) return 0;
    static char last[256]; last[0] = 0;
    for (uint32_t pass = 0; pass <= f->part; pass++) {        /* la parte p sono i 99 nomi dopo l'ultimo della parte p-1 */
        f_rewinddir(&d);
        l->n = 0; l->used = 0;
        while (f_readdir(&d, &fno) == FR_OK && fno.fname[0]) {
            if (fno.fattrib & (AM_DIR | AM_HID | AM_SYS) || !dec_fmt_from_name(fno.fname)) continue;
            if (pass && strcasecmp(fno.fname, last) <= 0) continue;
            int pos = l->n;
            while (pos > 0 && strcasecmp(l->pool + l->off[pos - 1], fno.fname) > 0) pos--;
            if (pos >= MAX_TRACKS) continue;
            uint32_t ln = (uint32_t)strlen(fno.fname) + 1;
            if (l->n == MAX_TRACKS) l->n--;                     /* l'ultimo esce dall'elenco */
            if (l->used + ln > l->size) { nl_compact(l); if (l->used + ln > l->size) continue; }
            memcpy(l->pool + l->used, fno.fname, ln);
            memmove(&l->off[pos + 1], &l->off[pos], (size_t)(l->n - pos) * 4);
            l->off[pos] = l->used; l->used += ln; l->n++;
        }
        if (l->n) { strncpy(last, l->pool + l->off[l->n - 1], 255); last[255] = 0; }
    }
    f_closedir(&d);
    return l->n;
}
static void title_from_name(char *dst, const char *name)
{
    char tmp[TITLE_LEN * 2];
    strncpy(tmp, name, sizeof tmp - 1); tmp[sizeof tmp - 1] = 0;
    char *dot = strrchr(tmp, '.'); if (dot) *dot = 0;
    ascii_upper(dst, tmp, TITLE_LEN);
}
static int is_playlist(int i) { return g_lib.source == 1 && i >= 0 && i < g_lib.ndiscs; }
static uint32_t pl_track_ids[MAX_TRACKS];
static uint8_t  disc_from_pl;
static void track_path(int t, char *out, int max)
{
    if (disc_from_pl) { const char *p = fn_pool + fn_off[t]; while (*p == '/') p++; snprintf(out, (size_t)max, "%s", p); }
    else snprintf(out, (size_t)max, "%s%s%s", disc_dir, disc_dir[0] ? "/" : "", fn_pool + fn_off[t]);
}

/* --- carica il disco virtuale i --- */
static void load_disc(int i)
{
    g_lib.disc = -1; g_lib.ntracks = 0; bump();
    int n = 0; disc_from_pl = 0;
    static rbrow_t row;
    if (is_playlist(i)) {
        if (i == g_lib.ndiscs - 1) return;                   /* USB FOLDERS: non e' un disco */
        disc_from_pl = 1; disc_dir[0] = 0;
        int m = rb_playlist_tracks(pl_ids[i], pl_track_ids, MAX_TRACKS);
        fnl.used = 0; fnl.n = 0;
        for (int k = 0; k < m; k++) if (rb_find_id(pl_track_ids[k], &row)) {
            uint32_t ln = (uint32_t)strlen(row.path) + 1;
            if (fnl.used + ln > fnl.size) break;
            memcpy(fnl.pool + fnl.used, row.path, ln); fnl.off[n] = fnl.used; fnl.used += ln; n++;
        }
        fnl.n = n;
    } else {
        n = list_folder(i, &fnl, disc_dir);
    }
    static uint32_t aids[MAX_TRACKS], kids[MAX_TRACKS];
    uint32_t lba = 0;
    for (int t = 0; t < n; t++) {
        track_t *tr = &g_lib.tracks[t];
        memset(tr, 0, sizeof *tr);
        char path[300]; track_path(t, path, sizeof path);
        const char *name = strrchr(path, '/'); name = name ? name + 1 : path;
        tr->fmt = (uint8_t)dec_fmt_from_name(name);
        uint64_t frames = 0; uint32_t rate = 0;
        if (tr->fmt && dec_probe(&dec, path, tr->fmt, &rate, &frames) == 0 && rate) { tr->rate = rate; tr->frames = (uint32_t)frames; }
        else { tr->fmt = 0; tr->rate = 44100; tr->frames = 44100 * 4; }      /* illeggibile: 4 s di silenzio */
        uint64_t f44 = (uint64_t)tr->frames * 44100 / tr->rate;
        tr->sectors = (uint32_t)((f44 + 587) / 588);
        if (tr->sectors < 75) tr->sectors = 75;
        tr->start = lba; lba += tr->sectors;
        title_from_name(tr->title, name);
        {   /* titolo e artista dai tag; rekordbox, se c'e', li sostituisce sotto */
            char tt[96], ta[64];
            if (tr->fmt && dec_tags(path, tr->fmt, tt, sizeof tt, ta, sizeof ta)) {
                if (tt[0]) ascii_upper(tr->title, tt, TITLE_LEN);
                if (ta[0]) ascii_upper(tr->artist, ta, ARTIST_LEN);
            }
        }
        aids[t] = kids[t] = 0;
        if (rb_find_path(path, &row)) {
            tr->rb = 1; tr->rb_id = row.id; tr->tempo = (uint16_t)(row.tempo > 65535 ? 0 : row.tempo);
            tr->rating = row.rating; tr->color = row.color;
            if (row.title[0]) memcpy(tr->title, row.title, TITLE_LEN);
            aids[t] = row.artist_id; kids[t] = row.key_id;
        }
    }
    static char an[MAX_TRACKS][ARTIST_LEN], kn[MAX_TRACKS][8];
    memset(an, 0, sizeof an); memset(kn, 0, sizeof kn);
    rb_names(aids, an, kids, kn, n);
    for (int t = 0; t < n; t++) { if (an[t][0]) memcpy(g_lib.tracks[t].artist, an[t], ARTIST_LEN); memcpy(g_lib.tracks[t].key, kn[t], 8); }
    g_lib.leadout = lba; g_lib.ntracks = (uint8_t)n; g_lib.disc = (int16_t)(n ? i : -1);
    MEMBAR(); g_lib.disc_seq++; bump();
    plog("disco %d: %d tracce, %lu settori\n", i, n, (unsigned long)lba);
}

/* --- titoli di una voce senza caricarla (ricerca durante il play) --- */
/* 2.66t58: i titoli della cartella sfogliata si leggono un file per giro del core 1, solo a coda piena in riproduzione
 * (come la scansione): prima tutta la cartella in un colpo fermava la decodifica e l'audio del brano in play. */
static struct { int16_t disc, t, n; char dir[256]; } BR = { -1, 0, 0, "" };
static rbrow_t br_row;
static void browse_done(int i, int n)
{
    g_lib.browse_n = (uint8_t)n; g_lib.browse_disc = (int16_t)i;
    MEMBAR(); g_lib.browse_seq++;
}
static void browse(int i)
{
    BR.disc = -1; g_lib.browse_disc = -1; MEMBAR();           /* i titoli vecchi non valgono piu' mentre si riscrivono */
    if (is_playlist(i)) {
        int n = 0;
        if (i < g_lib.ndiscs - 1) {
            int m = rb_playlist_tracks(pl_ids[i], pl_track_ids, MAX_TRACKS);
            for (int k = 0; k < m; k++) if (rb_find_id(pl_track_ids[k], &br_row)) { memcpy(g_lib.browse[n], br_row.title, TITLE_LEN); n++; }
        }
        browse_done(i, n);
    } else if (i >= 0 && i < g_lib.ndiscs) {
        BR.n = (int16_t)list_folder(i, &brl, BR.dir); BR.t = 0; BR.disc = (int16_t)i;
        if (!BR.n) { BR.disc = -1; browse_done(i, 0); }
    } else browse_done(i, 0);
}
static void browse_step(void)
{
    if (BR.disc < 0) return;
    int t = BR.t;
    title_from_name(g_lib.browse[t], brl.pool + brl.off[t]);
    char path[300]; snprintf(path, sizeof path, "%s%s%s", BR.dir, BR.dir[0] ? "/" : "", brl.pool + brl.off[t]);
    char tt[96], ta[8]; int bf = dec_fmt_from_name(brl.pool + brl.off[t]);
    if (bf && dec_tags(path, bf, tt, sizeof tt, ta, sizeof ta) && tt[0]) ascii_upper(g_lib.browse[t], tt, TITLE_LEN);
    if (rb_find_path(path, &br_row) && br_row.title[0]) memcpy(g_lib.browse[t], br_row.title, TITLE_LEN);
    if (++BR.t >= BR.n) { int d = BR.disc; BR.disc = -1; browse_done(d, BR.n); }
}

/* ---------------- decodifica ---------------- */
static uint8_t  playing, cur_track;
static uint32_t cur_gen;
static uint64_t emitted, target;   /* frame emessi della traccia e frame previsti dal TOC */
static srcblk_t blk;
#define TAIL_FRAMES 16384u                                /* ~28 settori di silenzio a fine disco: piu' dell'anticipo del DSP */
static uint8_t tail;

static int open_track(int t, uint64_t from, int fast)
{
    track_t *tr = &g_lib.tracks[t];
    tail = 0;
    if (dec.open && cur_track == t && tr->fmt) {              /* stessa traccia: si tiene il decoder (e la tabella MP3) */
        target = (uint64_t)tr->sectors * 588 * tr->rate / 44100;
        emitted = from;
        g_dec_fast = fast; int r = dec_seek(&dec, from); g_dec_fast = 0;
        if (r == 0) return 0;
    }
    dec_close(&dec);
    cur_track = (uint8_t)t;
    target = (uint64_t)tr->sectors * 588 * tr->rate / 44100;
    emitted = from;
    if (!tr->fmt) return 0;                                   /* silenzio */
    char path[300]; track_path(t, path, sizeof path);
    if (dec_open(&dec, path, tr->fmt)) { plog("apertura fallita: %s\n", path); return -1; }
    if (from && dec_seek(&dec, from)) plog("ricerca fallita %llu\n", (unsigned long long)from);
    return 0;
}
/* 2.66t95: chiavetta tolta: niente silenzio al posto dei dati, la ripresa riparte dal blocco giusto */
extern uint8_t disk_status(uint8_t pdrv);
static int stick_gone(void) { return disk_status(0) != 0; }
static void decode_step(void)
{
    uint32_t t0 = plat_us();
    static uint32_t retry_ms;
    while (playing && !stick_gone() && spsc_space(&g_srcq) && plat_us() - t0 < 3000) {
        track_t *tr = &g_lib.tracks[cur_track];
        if (!dec.open && !tail && tr->fmt && emitted < target && plat_ms() - retry_ms > 250) {   /* file chiuso per un errore: si riprova */
            retry_ms = plat_ms();
            open_track(cur_track, emitted, 0);
        }
        blk.gen = cur_gen; blk.pos = (uint32_t)emitted; blk.rate = tr->rate; blk.track = cur_track; blk.flags = 0;
        uint64_t left = target - emitted;
        int want = left < SRC_FRAMES ? (int)left : SRC_FRAMES, got = 0;
        if (dec.open) {
            uint32_t td = plat_us();
            got = dec_read(&dec, blk.pcm, want);
            g_lib.dec_us += plat_us() - td;
            if (got < 0) {                                    /* errore di lettura USB: si riapre e si riprende dallo stesso punto */
                uint64_t at = emitted; uint8_t t = cur_track;
                dec_close(&dec);
                g_lib.underruns++;
                if (open_track(t, at, 0) == 0 && dec.open) got = dec_read(&dec, blk.pcm, want);
                if (got < 0) { got = 0; dec_close(&dec); blk.flags |= SB_ERROR; }
            }
            if (got < want && stick_gone()) { dec_close(&dec); return; }
            if (got < want) { dec_close(&dec); }              /* finito prima del TOC: il resto e' silenzio */
        }
        if (got < want) memset(blk.pcm + 2 * got, 0, (size_t)(want - got) * 4);
        blk.n = (uint16_t)want;
        emitted += (uint64_t)want;
        g_lib.dec_frames += (uint32_t)want;
        if (emitted >= target) blk.flags |= SB_EOF;
        spsc_push(&g_srcq, &blk);
        if (emitted >= target) {                              /* traccia successiva del disco, senza pause */
            if (cur_track + 1 < g_lib.ntracks) open_track(cur_track + 1, 0, 0);
            else if (!tail) { tail = 1; target += TAIL_FRAMES; dec_close(&dec); }   /* fine disco: silenzio dopo l'ultima traccia */
            else { playing = 0; tail = 0; }                   /* perche' il DSP (che tiene campioni di anticipo) arrivi al lead-out */
        }
    }
}

/* 2.66t111: la lettura dei dati rekordbox (C1_TRACKINFO) cade a inizio traccia, con la scorta del CDJ ancora piccola: si decodifica tra un
 * pezzo e l'altro */
void rb_yield(void) { if (playing && spsc_space(&g_srcq)) decode_step(); }

/* ---------------- CDJ_200.HEX ---------------- */
static void hex_read(uint32_t off, uint32_t n)
{
    FIL f; UINT got = 0; int32_t r = -1;
    if (n > sizeof g_hexbuf) n = sizeof g_hexbuf;
    if (f_open(&f, "CDJ_200.HEX", FA_READ) == FR_OK) {
        if (f_lseek(&f, off) == FR_OK && f_read(&f, g_hexbuf, n, &got) == FR_OK) r = (int32_t)got;
        f_close(&f);
    }
    g_lib.hex_got = r; MEMBAR(); g_lib.hex_seq++;
}

/* ---------------- cronologia (§27.3) ---------------- */
static char hist_file[64];
static void history_add(int t)
{
#if !FF_FS_READONLY
    if (t < 0 || t >= g_lib.ntracks) return;
    if (!hist_file[0]) {
        f_mkdir("PIONEER"); f_mkdir("PIONEER/CDJ200"); f_mkdir("PIONEER/CDJ200/HISTORY");
        int last = 0; DIR d; FILINFO fi;                       /* una sola lettura della cartella (prima: f_stat per file) */
        if (f_opendir(&d, "PIONEER/CDJ200/HISTORY") == FR_OK) {
            while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
                if (strncmp(fi.fname, "HISTORY ", 8)) continue;
                int k = 0; for (const char *c = fi.fname + 8; *c >= '0' && *c <= '9'; c++) k = k * 10 + (*c - '0');
                if (k > last) last = k;
            }
            f_closedir(&d);
        }
        snprintf(hist_file, sizeof hist_file, "PIONEER/CDJ200/HISTORY/HISTORY %03d.m3u8", last + 1 < 1000 ? last + 1 : 999);
    }
    FIL f; UINT w;
    int isnew = 0; { FILINFO fi; isnew = f_stat(hist_file, &fi) != FR_OK; }
    if (f_open(&f, hist_file, FA_WRITE | FA_OPEN_APPEND) != FR_OK) return;
    char line[400], path[300]; track_path(t, path, sizeof path);
    track_t *tr = &g_lib.tracks[t];
    int n = snprintf(line, sizeof line, "%s#EXTINF:%lu,%s - %s\n../../../%s\n", isnew ? "#EXTM3U\n" : "",
                     (unsigned long)(tr->sectors / 75), tr->artist, tr->title, path);
    f_write(&f, line, (UINT)n, &w);
    f_close(&f);
#else
    (void)t;
#endif
}

/* ---------------- montaggio ---------------- */
void core1_mounted(void)
{
    g_lib.mount = MNT_MOUNTING; g_lib.merr = 0; bump();
    if (vf_mount(&fs) != FR_OK) { g_lib.mount = MNT_ERROR; g_lib.merr = MERR_FS; bump(); plog("file system non supportato (servono FAT32, exFAT, NTFS o HFS+)\n"); return; }
    mounted = 1; hist_file[0] = 0;
    FILINFO fi;
    g_lib.hex_size = f_stat("CDJ_200.HEX", &fi) == FR_OK ? (uint32_t)fi.fsize : 0;
    g_lib.has_rb = (uint8_t)rb_open();
    g_lib.source = 0;
    g_lib.mount = MNT_READY; bump();
    scan_start();
}
void core1_unmounted(void)
{
    playing = 0; dec_close(&dec); rb_close();
    if (mounted) vf_unmount();
    mounted = 0; sdepth = -1;
    g_lib.mount = MNT_NONE; g_lib.merr = 0; g_lib.ndiscs = 0; g_lib.disc = -1; g_lib.ntracks = 0; g_lib.scanning = 0;
    g_lib.hex_size = 0; g_lib.has_rb = 0;
    bump(); MEMBAR(); g_lib.disc_seq++;
}

/* ---------------- ciclo del core 1 ---------------- */
void core1_poll(void)
{
    c1cmd_t c;
    while (spsc_pop(&g_c1q, &c)) {
        if (!mounted && c.cmd != C1_EJECT) { if (c.cmd == C1_HEXREAD) { g_lib.hex_got = -1; MEMBAR(); g_lib.hex_seq++; } continue; }
        switch (c.cmd) {
        case C1_SOURCE:
            playing = 0; dec_close(&dec); g_lib.disc = -1; g_lib.ntracks = 0;
            if (c.a == 1 && g_lib.has_rb) { g_lib.source = 1; sdepth = -1; g_lib.scanning = 0; playlists_build(); }
            else { g_lib.source = 0; scan_start(); }
            break;
        case C1_DISC: playing = 0; dec_close(&dec); load_disc((int)c.x); break;
        case C1_BROWSE: browse((int)c.x); break;
        case C1_PLAY: {
            c1cmd_t nx;                                       /* SEARCH: un salto ogni 50-100 ms, ognuno una ricerca nel file
                                                               * (FLAC 0,3-0,4 s): in fila davano ~13 s di silenzio al rilascio.
                                                               * Vale solo l'ultimo in coda (2.66t51) */
            if (spsc_peek(&g_c1q, &nx) && nx.cmd == C1_PLAY) break;
            if (c.x >= g_lib.ntracks) { playing = 0; break; }
            cur_gen = c.gen;
            playing = open_track((int)c.x, c.y, c.a) == 0 || 1;    /* anche se il file non si apre: silenzio, il disco va avanti */
            break;
        }
        case C1_STOP: playing = 0; dec_close(&dec); break;
        case C1_SEEKTEST: if (dec.open) {
            uint64_t p0 = dec.pos, p = p0, st = (uint64_t)(c.a ? 197 : 183) * 588 * g_lib.tracks[cur_track].rate / 44100;
            uint32_t ok0 = g_is_ok, f0 = g_is_fail, pr0 = g_is_probe, rd0 = g_io_rd, tmax = 0, tsum = 0;
            for (int i = 0; i < 10; i++) {
                p = c.a ? (p > st ? p - st : 0) : p + st;
                uint32_t t0 = plat_us(); int r = dec_seek(&dec, p); uint32_t dt = plat_us() - t0;
                tsum += dt; if (dt > tmax) tmax = dt; if (r) plog("salto %d fallito\n", i);
            }
            plog("prova salti %s: media %lu ms, massimo %lu ms, interpolazione %lu ok %lu ko, sonde %lu, letti %lu KB\n", c.a ? "indietro" : "avanti",
                 (unsigned long)(tsum / 10000), (unsigned long)(tmax / 1000), (unsigned long)(g_is_ok - ok0), (unsigned long)(g_is_fail - f0),
                 (unsigned long)(g_is_probe - pr0), (unsigned long)((g_io_rd - rd0) / 1024));
            dec_seek(&dec, p0);
        } break;
        case C1_TRACKINFO: {
            int t = (int)c.x;
            g_tinfo.ncues = 0; g_tinfo.nbeats = 0;
            rb_yield();
            if (t < g_lib.ntracks && g_lib.tracks[t].rb) {
                static rbrow_t row;
                if (rb_find_id(g_lib.tracks[t].rb_id, &row)) rb_anlz(row.analyze, &g_tinfo);
            }
            g_tinfo.track = (uint8_t)t; MEMBAR(); g_tinfo.seq++;
            break;
        }
        case C1_HEXREAD: hex_read(c.x, c.y); break;
        case C1_HISTORY: history_add((int)c.x); break;
        case C1_EJECT: core1_unmounted(); { extern volatile uint8_t usb_ejected; usb_ejected = 1; } break;
        }
    }
    extern volatile uint8_t c1_where;
    c1_where = 5; if (sdepth >= 0 && g_lib.source == 0 && (!playing || !spsc_space(&g_srcq))) scan_step();   /* in riproduzione la scansione solo a coda piena */
    c1_where = 3; decode_step();
    c1_where = 6; if (!playing || !spsc_space(&g_srcq)) dec_background(&dec);
    c1_where = 7; if (!playing || !spsc_space(&g_srcq)) browse_step();
    c1_where = 2;
}
