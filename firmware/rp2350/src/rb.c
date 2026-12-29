/* rb.c - export.pdb e ANLZ di rekordbox letti a pagine con FatFs (core 1). */
#include "rb.h"
#include "ff.h"
#include "vfs.h"
#include <ctype.h>
#include <stdio.h>

static FIL      pdb;
static uint8_t  pdb_open;
static uint32_t ps, ntab;
static uint8_t  page[8192];
static uint32_t page_no = 0xFFFFFFFF;
static uint32_t idx_hash[RB_MAX_TRACKS], idx_id[RB_MAX_TRACKS], idx_loc[RB_MAX_TRACKS];
static uint32_t nidx;
static uint8_t  abuf[8192];                                   /* percorsi da confrontare (qui sotto) e liste dei cue dell'ANLZ (rb_anlz) */

/* ---------------- testo ---------------- */
static uint32_t utf8_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s; uint32_t c = *p++;
    if (c >= 0xC0 && c < 0xE0 && (p[0] & 0xC0) == 0x80) { c = (c & 0x1F) << 6 | (p[0] & 0x3F); p++; }
    else if (c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) { c = (c & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F); p += 2; }
    else if (c >= 0xF0 && (p[0] & 0xC0) == 0x80) { c = 0x10000; while ((*p & 0xC0) == 0x80) p++; }
    *s = (const char *)p; return c;
}
static int hi(uint32_t c) { return (c >= 0xC0 && c <= 0xFF) || c == 0xA8 || c == 0xB8; }   /* lettera in CP1251 (A8, B8 = Ё ё) */
static int in(const char *set, uint32_t c) { return strchr(set, (int)c) != NULL; }

/* Parole di sole lettere alte = cirillico; lettere alte in mezzo a quelle ASCII = Latin-1 accentato.
 * 1 cirillico, 0 Latin-1, -1 non si capisce (solo lettere alte isolate: "È", "Я"), 2 cirillico Unicode */
static int judge(const char *s)
{
    int cyr = 0, lat = 0, one = 0;
    for (;;) {
        int h = 0, a = 0, run = 0, best = 0, same = 1, turk = 1, nord = 1, uml = 1; uint32_t c, first = 0, last = 0;
        while ((c = utf8_next(&s)) != 0 && (hi(c) || (c < 128 && isalpha((int)c)))) {
            if (!hi(c)) { a++; run = 0; continue; }
            if (!h++) first = c | 0x20;
            if (++run > best) best = run;
            last = c | 0x20;
            if ((c | 0x20) != first) same = 0;
            if (!in("\xD0\xDD\xDE\xF0\xFD\xFE\xC7\xE7\xD6\xF6\xDC\xFC", c)) turk = 0;   /* parole turche e islandesi */
            if (!in("\xC5\xC6\xD8\xE5\xE6\xF8", c)) nord = 0;
            if (!in("\xC4\xD6\xDC\xE4\xF6\xFC", c)) uml = 0;
        }
        if (c >= 0x400 && c < 0x460) return 2;
        if (h < 3) nord = 0;
        if (h && a) { if (best >= 4 && !turk) cyr += h; else lat += h + a; }
        else if (h == 1) one = 1;
        else if (h && !same && !turk && !nord && !uml && last != 0xFA) cyr += h;   /* nessuna parola finisce con ъ: "Þú" */
        if (!c) break;
    }
    return cyr > lat ? 1 : !cyr && !lat && one ? -1 : 0;
}
int txt_cyr(const char *s) { return judge(s) > 0; }

/* lettere latine accentate -> lettera base (U+00C0..U+017F) */
static char latin_base(uint32_t c)
{
    static const char t[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"
                            "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    if (c >= 0xC0 && c < 0xC0 + sizeof t - 1) return t[c - 0xC0];
    return 0;
}
/* А-Я: il glifo latino uguale o il posto nuovo nel font (tabella di glifi.py) */
static const uint8_t RUS[33] = "A\x80" "B\x81\x82" "E\x83\x84\x85\x86" "K\x87" "MHO\x88" "PCT\x89\x8A" "X\x8B\x8C\x8D\x8E\x8F\x90\x91\x92\x93\x94";
static uint8_t cyr_code(uint32_t c)
{
    if (c >= 0x410 && c < 0x450) return RUS[(c - 0x410) & 31];
    switch (c) {
    case 0x401: case 0x451: return 0xCB;                      /* Ё = Ë del font */
    case 0x406: case 0x456: return 'I';
    case 0x407: case 0x457: return 0xCF;                      /* Ї = Ï */
    case 0x404: case 0x454: return 'E';
    case 0x490: case 0x491: return 0x81;
    case 0x40E: case 0x45E: return 0x89;
    case 0xAB: case 0xBB: case 0x201C: case 0x201D: case 0x201E: return '"';
    case 0x2116: return '#';
    }
    return 0;
}
static uint32_t cp1251(uint32_t c)
{
    static const uint16_t t[][2] = { { 0xA8, 0x401 }, { 0xB8, 0x451 }, { 0xB2, 0x406 }, { 0xB3, 0x456 }, { 0xAF, 0x407 }, { 0xBF, 0x457 }, { 0xAA, 0x404 },
        { 0xBA, 0x454 }, { 0xA5, 0x490 }, { 0xB4, 0x491 }, { 0xA1, 0x40E }, { 0xA2, 0x45E }, { 0xB9, 0x2116 }, { 0x91, 0x2018 }, { 0x92, 0x2019 }, { 0x96, 0x2013 }, { 0x97, 0x2014 },
        { 0x84, 0x201E }, { 0x93, 0x201C }, { 0x94, 0x201D }, { 0xA0, ' ' } };
    if (c >= 0xC0 && c <= 0xFF) return c - 0xC0 + 0x410;
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) if (t[i][0] == c) return t[i][1];
    return c;
}
void disp_upper(char *dst, const char *s, int max, int hint)
{
    int n = 0, j = judge(s), cyr = j > 0 || (j < 0 && hint);
    while (*s && n < max - 1) {
        uint32_t c = utf8_next(&s); uint8_t o;
        if (*s == '\xCC' && c >= 0x400 && c < 0x460) {          /* scritte dal Mac: И + breve, Е + dieresi */
            if (s[1] == '\x86' && (c == 0x418 || c == 0x438)) c += 1, s += 2;
            else if (s[1] == '\x86' && (c == 0x423 || c == 0x443)) c = 0x40E, s += 2;
            else if (s[1] == '\x88' && (c == 0x415 || c == 0x435)) c = 0x401, s += 2;
            else if (s[1] == '\x88' && (c == 0x406 || c == 0x456)) c = 0x407, s += 2;
        }
        if (cyr && j != 2) c = cp1251(c);
        if (c >= 32 && c < 127) o = (uint8_t)toupper((int)c);
        else if ((cyr || (c >= 0x400 && c < 0x500)) && (o = cyr_code(c)) != 0) ;
        else if ((o = (uint8_t)latin_base(c)) != 0) o = (uint8_t)toupper(o);
        else o = c == 0x2019 || c == 0x2018 ? '\'' : c == 0x2013 || c == 0x2014 ? '-' : '?';
        dst[n++] = (char)o;
    }
    dst[n] = 0;
}
void disp_utf8(char *dst, const char *s, int max)
{
    int n = 0, ru = 0, w = 0; const char *p;
    for (p = s; *p; p++) ru |= (uint8_t)*p >= 0x80;
    for (; *s && n < max - 2; s++) {
        uint32_t c = (uint8_t)*s;
        if (c == ' ') w = 0;
        else if (!w) { w = ru ? 2 : 1; for (p = s; *p && *p != ' '; p++) if (isalpha((uint8_t)*p) && !memchr(RUS, *p, 32)) w = 1; }   /* 2: parola scrivibile tutta in cirillico */
        const uint8_t *q = w == 2 ? memchr(RUS, (int)c, 32) : NULL;
        c = q ? 0x410 + (uint32_t)(q - RUS) : c == 0xCB ? 0x401 : c == 0xCF ? 0x407 : c;
        if (c < 0x80) dst[n++] = (char)c; else { dst[n++] = (char)(0xC0 | c >> 6); dst[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    dst[n] = 0;
}
static uint32_t fnv_lower(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s == '/') s++;
    for (; *s; s++) { h ^= (uint8_t)tolower((unsigned char)*s); h *= 16777619u; }
    return h;
}
static int eq_nocase(const char *a, const char *b)
{
    while (*a == '/') a++;
    while (*b == '/') b++;
    for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}
/* stringa DeviceSQL -> UTF-8 */
static void pdb_str(const uint8_t *row, uint32_t rowlen, uint32_t off, char *dst, int max)
{
    dst[0] = 0;
    if (off >= rowlen) return;
    uint8_t lk = row[off]; int n = 0;
    if (lk & 1) {
        uint32_t len = (lk >> 1) ? (lk >> 1) - 1u : 0;
        for (uint32_t i = 0; i < len && off + 1 + i < rowlen && n < max - 1; i++) dst[n++] = (char)row[off + 1 + i];
    } else if (lk == 0x40 || lk == 0x90) {
        if (off + 4 > rowlen) return;
        uint32_t ln = rd16le(row + off + 1);
        if (ln < 4) return;
        if (lk == 0x40) for (uint32_t i = 4; i < ln && off + i < rowlen && n < max - 1; i++) dst[n++] = (char)row[off + i];
        else for (uint32_t i = 4; i + 1 < ln && off + i + 1 < rowlen && n < max - 4; i += 2) {
            uint32_t c = rd16le(row + off + i);
            if (c < 0x80) dst[n++] = (char)c;
            else if (c < 0x800) { dst[n++] = (char)(0xC0 | c >> 6); dst[n++] = (char)(0x80 | (c & 0x3F)); }
            else { dst[n++] = (char)(0xE0 | c >> 12); dst[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); dst[n++] = (char)(0x80 | (c & 0x3F)); }
        }
    }
    dst[n] = 0;
}

/* ---------------- pagine ---------------- */
static const uint8_t *pdb_page(uint32_t no)
{
    if (no == page_no) return page;
    UINT got;
    if (f_lseek(&pdb, (FSIZE_t)no * ps) != FR_OK || f_read(&pdb, page, ps, &got) != FR_OK || got != ps) return NULL;
    page_no = no;
    return page;
}
typedef int (*row_cb)(const uint8_t *row, uint32_t rowlen, uint32_t loc, void *ctx);   /* !=0 ferma */
static int pdb_iter(uint32_t type, row_cb cb, void *ctx)
{
    for (uint32_t i = 0; i < ntab; i++) {
        uint8_t th[16]; UINT got;
        if (f_lseek(&pdb, 0x1c + 16 * i) != FR_OK || f_read(&pdb, th, 16, &got) != FR_OK || got != 16) return -1;
        if (rd32le(th) != type) continue;
        uint32_t pg = rd32le(th + 8), last = rd32le(th + 12), guard = 0;
        while (pg && guard++ < 200000) {
            const uint8_t *p = pdb_page(pg);
            if (!p) return -1;
            uint32_t nxt = rd32le(p + 0x0c);
            uint32_t v = p[0x18] | (p[0x19] << 8) | ((uint32_t)p[0x1a] << 16);
            uint32_t nofs = v & 0x1fff;                  /* righe mai create, anche cancellate: quelle valide (v >> 13) possono stare oltre */
            if (!(p[0x1b] & 0x40)) {
                for (uint32_t r = 0; r < nofs; r++) {
                    uint32_t g = r / 16, k = r % 16, gend = ps - 36 * g;
                    if (gend < 6 + 2 * k + 0x28) break;
                    uint32_t rowpf = rd16le(p + gend - 4);
                    if (!(rowpf & (1u << k))) continue;            /* cancellata o sostituita */
                    uint32_t ofs = rd16le(p + gend - 6 - 2 * k);
                    if (0x28 + ofs >= ps) continue;
                    if (cb(p + 0x28 + ofs, ps - 0x28 - ofs, pg << 12 | (ofs & 0xFFF), ctx)) return 1;
                    p = pdb_page(pg);                          /* il callback puo' aver letto altre pagine */
                    if (!p) return -1;
                }
            }
            if (pg == last) break;
            pg = nxt;
        }
    }
    return 0;
}
static const uint8_t *row_at(uint32_t loc, uint32_t *rowlen)
{
    const uint8_t *p = pdb_page(loc >> 12);
    if (!p) return NULL;
    uint32_t ofs = loc & 0xFFF;
    *rowlen = ps - 0x28 - ofs;
    return p + 0x28 + ofs;
}

/* ---------------- tracce ---------------- */
static const char *row_path(const uint8_t *r, uint32_t len)     /* percorso del file (UTF-8), in abuf */
{
    abuf[0] = 0; if (len >= 0x5e + 42) pdb_str(r, len, rd16le(r + 0x5e + 2 * 20), (char *)abuf, PATH_LEN);
    return (const char *)abuf;
}
static void track_row(const uint8_t *r, uint32_t len, rbrow_t *o)
{
    memset(o, 0, sizeof *o);
    if (len < 0x5e + 42) return;
    o->tempo = rd32le(r + 0x38); o->id = rd32le(r + 0x48); o->key_id = rd32le(r + 0x20); o->artist_id = rd32le(r + 0x44);
    o->rating = r[0x59]; o->color = r[0x58];
    char tmp[TITLE_LEN * 2];
    pdb_str(r, len, rd16le(r + 0x5e + 2 * 17), tmp, sizeof tmp);
    disp_upper(o->title, tmp, TITLE_LEN, txt_cyr(row_path(r, len)));
    pdb_str(r, len, rd16le(r + 0x5e + 2 * 14), o->analyze, sizeof o->analyze);
}
static int idx_cb(const uint8_t *r, uint32_t len, uint32_t loc, void *ctx)
{
    (void)ctx;
    if (len < 0x5e + 42 || nidx >= RB_MAX_TRACKS) return nidx >= RB_MAX_TRACKS;
    idx_hash[nidx] = fnv_lower(row_path(r, len)); idx_id[nidx] = rd32le(r + 0x48); idx_loc[nidx] = loc; nidx++;
    return 0;
}

int rb_open(void)
{
    rb_close();
    if (f_open(&pdb, "PIONEER/rekordbox/export.pdb", FA_READ) != FR_OK) return 0;
    uint8_t h[16]; UINT got;
    if (f_read(&pdb, h, 16, &got) != FR_OK || got != 16) { f_close(&pdb); return 0; }
    ps = rd32le(h + 4); ntab = rd32le(h + 8);
    if (ps < 512 || ps > sizeof page || ntab > 64) { f_close(&pdb); return 0; }
    pdb_open = 1; page_no = 0xFFFFFFFF; nidx = 0;
    pdb_iter(0, idx_cb, NULL);
    plog("rekordbox: %lu tracce indicizzate\n", (unsigned long)nidx);
    return 1;
}
void rb_close(void) { if (pdb_open) f_close(&pdb); pdb_open = 0; nidx = 0; page_no = 0xFFFFFFFF; }

int rb_find_path(const char *path, rbrow_t *out)
{
    if (!pdb_open) return 0;
    uint32_t h = fnv_lower(path);
    for (uint32_t i = 0; i < nidx; i++) {
        if (idx_hash[i] != h) continue;
        uint32_t len; const uint8_t *r = row_at(idx_loc[i], &len);
        if (!r) return 0;
        if (eq_nocase(row_path(r, len), path)) { track_row(r, len, out); return 1; }
    }
    return 0;
}
/* Percorso di una traccia. Non usa abuf: open_track puo' chiamarla nel mezzo di rb_anlz (rb_yield) */
int rb_path(uint32_t id, char *out, int max)
{
    out[0] = 0;
    for (uint32_t i = 0; pdb_open && i < nidx; i++) if (idx_id[i] == id) {
        uint32_t len; const uint8_t *r = row_at(idx_loc[i], &len);
        if (r && len >= 0x5e + 42) pdb_str(r, len, rd16le(r + 0x5e + 2 * 20), out, max);
        const char *p = out; while (*p == '/') p++;
        memmove(out, p, strlen(p) + 1);
        return r != NULL;
    }
    return 0;
}
int rb_find_id(uint32_t id, rbrow_t *out)
{
    if (!pdb_open) return 0;
    for (uint32_t i = 0; i < nidx; i++) {
        if (idx_id[i] != id) continue;
        uint32_t len; const uint8_t *r = row_at(idx_loc[i], &len);
        if (!r) return 0;
        track_row(r, len, out);
        return 1;
    }
    return 0;
}

typedef struct { const uint32_t *ids; char (*names)[ARTIST_LEN]; char (*keys)[8]; int n; int kind; } names_ctx;
static int names_cb(const uint8_t *r, uint32_t len, uint32_t loc, void *vc)
{
    (void)loc; names_ctx *c = vc; char tmp[96];
    if (c->kind == 2) {
        if (len < 12) return 0;
        uint32_t sub = rd16le(r), aid = rd32le(r + 4);
        uint32_t off = sub == 0x60 ? r[9] : rd16le(r + 0x0a);
        for (int i = 0; i < c->n; i++) if (c->ids[i] == aid && aid) { pdb_str(r, len, off, tmp, sizeof tmp); disp_upper(c->names[i], tmp, ARTIST_LEN, 0); }
    } else {
        if (len < 10) return 0;
        uint32_t kid = rd32le(r);
        for (int i = 0; i < c->n; i++) if (c->ids[i] == kid && kid) { pdb_str(r, len, 8, tmp, sizeof tmp); disp_upper(c->keys[i], tmp, 8, 0); }
    }
    return 0;
}
void rb_names(const uint32_t *artist_ids, char (*artists)[ARTIST_LEN], const uint32_t *key_ids, char (*keys)[8], int n)
{
    if (!pdb_open) return;
    names_ctx c = { artist_ids, artists, NULL, n, 2 };
    pdb_iter(2, names_cb, &c);
    names_ctx k = { key_ids, NULL, keys, n, 5 };
    pdb_iter(5, names_cb, &k);
}

/* ---------------- playlist ---------------- */
typedef struct { uint32_t parent, sort, id; uint8_t folder; char name[27]; } plnode_t;
static plnode_t *pl_nodes; static int pl_n, pl_max;
static int tree_cb(const uint8_t *r, uint32_t len, uint32_t loc, void *ctx)
{
    (void)loc; (void)ctx;
    if (len < 0x16 || pl_n >= pl_max) return pl_n >= pl_max;
    plnode_t *n = &pl_nodes[pl_n++];
    n->parent = rd32le(r); n->sort = rd32le(r + 8); n->id = rd32le(r + 0x0c); n->folder = rd32le(r + 0x10) != 0;
    char tmp[96]; pdb_str(r, len, 0x14, tmp, sizeof tmp); disp_upper(n->name, tmp, sizeof n->name, 0);
    return 0;
}
static int pl_out_n; static rb_pl_cb pl_add;
static void pl_walk(uint32_t parent, const char *prefix, int depth)
{
    if (depth > 8) return;
    for (;;) {                                               /* figli in ordine di sort (selezione semplice) */
        int best = -1;
        for (int i = 0; i < pl_n; i++) {
            if (pl_nodes[i].parent != parent || pl_nodes[i].sort == 0xFFFFFFFF) continue;
            if (best < 0 || pl_nodes[i].sort < pl_nodes[best].sort || (pl_nodes[i].sort == pl_nodes[best].sort && pl_nodes[i].id < pl_nodes[best].id)) best = i;
        }
        if (best < 0) return;
        plnode_t *n = &pl_nodes[best];
        char path[64];
        snprintf(path, sizeof path, "%s%s%s", prefix, *prefix ? "/" : "", n->name);
        uint32_t id = n->id; uint8_t folder = n->folder;
        n->sort = 0xFFFFFFFF;                                /* visitato */
        if (folder) pl_walk(id, path, depth + 1);
        else { pl_add(id, path); pl_out_n++; }
    }
}
int rb_playlists(rb_pl_cb add)
{
    if (!pdb_open) return 0;
    static plnode_t nodes[RB_MAX_PL];
    pl_nodes = nodes; pl_n = 0; pl_max = RB_MAX_PL;
    pdb_iter(7, tree_cb, NULL);
    pl_out_n = 0; pl_add = add;
    pl_walk(0, "", 0);
    return pl_out_n;
}
typedef struct { uint32_t pid; uint32_t *ids; uint32_t *ord; int n, max; } ent_ctx;
static int ent_cb(const uint8_t *r, uint32_t len, uint32_t loc, void *vc)
{
    (void)loc; ent_ctx *c = vc;
    if (len < 12 || rd32le(r + 8) != c->pid || c->n >= c->max) return 0;
    c->ord[c->n] = rd32le(r); c->ids[c->n] = rd32le(r + 4); c->n++;
    return 0;
}
int rb_playlist_tracks(uint32_t pid, uint32_t *track_ids, int max)
{
    if (!pdb_open) return 0;
    static uint32_t ord[MAX_TRACKS * 4], ids[MAX_TRACKS * 4];
    ent_ctx c = { pid, ids, ord, 0, MAX_TRACKS * 4 };
    pdb_iter(8, ent_cb, &c);
    for (int i = 1; i < c.n; i++)                            /* ordine della playlist */
        for (int j = i; j > 0 && ord[j - 1] > ord[j]; j--) { uint32_t t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t; t = ids[j]; ids[j] = ids[j - 1]; ids[j - 1] = t; }
    int n = c.n < max ? c.n : max;
    memcpy(track_ids, ids, (size_t)n * 4);
    return n;
}

/* ---------------- ANLZ ---------------- */
static void add_cue(trackinfo_t *ti, uint32_t hot, uint8_t typ, uint32_t ms, uint32_t lms)
{
    if (ms == 0xFFFFFFFF) return;
    for (int i = 0; i < ti->ncues; i++) if (ti->cues[i].hot == hot && ti->cues[i].ms == ms) return;   /* doppione */
    if (ti->ncues >= MAX_CUES * 2) return;
    cue_t *c = &ti->cues[ti->ncues++];
    c->hot = hot; c->ms = ms; c->loop_ms = (typ == 2 && lms != 0xFFFFFFFF && lms > ms) ? lms - ms : 0;
}
static void parse_cue_list(trackinfo_t *ti, const uint8_t *d, uint32_t lh, uint32_t lt)
{
    uint32_t p = lh;
    while (p + 12 <= lt) {
        uint32_t elen = rd32be(d + p + 8);
        if (elen < 12 || p + elen > lt) break;
        if (!memcmp(d + p, "PCP2", 4) && elen >= 0x1c) add_cue(ti, rd32be(d + p + 0x0c), d[p + 0x10], rd32be(d + p + 0x14), rd32be(d + p + 0x18));
        else if (!memcmp(d + p, "PCPT", 4) && elen >= 0x28) add_cue(ti, rd32be(d + p + 0x0c), d[p + 0x1c], rd32be(d + p + 0x20), rd32be(d + p + 0x24));
        p += elen;
    }
}
static void anlz_file(const char *path, trackinfo_t *ti, int want_beats)
{
    FIL f; UINT got;
    if (f_open(&f, path, FA_READ) != FR_OK) return;
    uint8_t h[12];
    if (f_read(&f, h, 12, &got) != FR_OK || got != 12 || memcmp(h, "PMAI", 4)) { f_close(&f); return; }
    uint32_t pos = rd32be(h + 4), fsz = (uint32_t)f_size(&f);
    while (pos + 12 <= fsz) {
        rb_yield();
        if (f_lseek(&f, pos) != FR_OK || f_read(&f, h, 12, &got) != FR_OK || got != 12) break;
        uint32_t lh = rd32be(h + 4), lt = rd32be(h + 8);
        if (lt < 12 || pos + lt > fsz) break;
        if (want_beats && !memcmp(h, "PQTZ", 4) && lh >= 0x18 && !ti->nbeats) {
            uint8_t q[0x18]; memcpy(q, h, 12);
            f_read(&f, q + 12, 0x18 - 12, &got);
            uint32_t n = rd32be(q + 0x14);
            f_lseek(&f, pos + lh);
            for (uint32_t i = 0; i < n && ti->nbeats < MAX_BEATS && lh + 8 * (i + 1) <= lt; i++) {
                uint8_t e[8];
                if (!(i & 31)) rb_yield();
                if (f_read(&f, e, 8, &got) != FR_OK || got != 8) break;
                beat_t *b = &ti->beats[ti->nbeats++];
                b->num = rd16be(e); b->bpm100 = rd16be(e + 2); b->ms = rd32be(e + 4);
            }
        } else if ((!memcmp(h, "PCO2", 4) || !memcmp(h, "PCOB", 4)) && lt <= sizeof abuf) {
            memcpy(abuf, h, 12);
            if (f_read(&f, abuf + 12, lt - 12, &got) == FR_OK && got == lt - 12) parse_cue_list(ti, abuf, lh, lt);
        }
        pos += lt;
    }
    f_close(&f);
}
int rb_anlz(const char *ap, trackinfo_t *ti)
{
    ti->ncues = 0; ti->nbeats = 0;
    if (!ap || !*ap) return 0;
    char p[128];
    while (*ap == '/') ap++;
    strncpy(p, ap, sizeof p - 5); p[sizeof p - 5] = 0;
    char *dot = strrchr(p, '.');
    if (dot) { strcpy(dot, ".EXT"); anlz_file(p, ti, 0); strcpy(dot, ".DAT"); }
    anlz_file(p, ti, 1);                                     /* PCO2 del .EXT ha la precedenza, poi PCOB e PQTZ del .DAT */
    for (int i = 1; i < ti->ncues; i++)                      /* ordine per tempo */
        for (int j = i; j > 0 && (ti->cues[j - 1].ms > ti->cues[j].ms || (ti->cues[j - 1].ms == ti->cues[j].ms && ti->cues[j - 1].hot > ti->cues[j].hot)); j--) {
            cue_t t = ti->cues[j]; ti->cues[j] = ti->cues[j - 1]; ti->cues[j - 1] = t;
        }
    return ti->ncues || ti->nbeats;
}
