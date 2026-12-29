/* hfsp.c - HFS+ / HFSX in sola lettura (anche con journal): catalogo e extents overflow. Nomi in UTF-8 decomposto (cirillico composto). */
#include "rofs.h"
#include <string.h>

static struct { uint64_t base; uint32_t bs; uint32_t cat_ext[16], cat_blk; uint32_t ovf_ext[16], ovf_blk; uint8_t hfsx; } H;
typedef struct { uint32_t *ext; uint32_t nodesz, root, first_leaf; } bt_t;
static bt_t CAT, OVF;
extern uint8_t ro_shared[8192];
#define nbuf ro_shared
static uint32_t nbuf_n = ~0u; static const bt_t *nbuf_bt;

/* lettura da un fork descritto da 8 extent (inizio, blocchi) */
static int fork_read(const uint32_t *ext, uint64_t off, uint8_t *buf, uint32_t n)
{
    while (n) {
        uint64_t b = off / H.bs, in = off % H.bs, acc = 0; int k = -1;
        for (int i = 0; i < 8; i++) { uint32_t c = ext[2 * i + 1]; if (b < acc + c) { k = i; break; } acc += c; }
        if (k < 0) return -1;
        uint64_t runleft = (acc + ext[2 * k + 1] - b) * H.bs - in; uint32_t c = runleft < n ? (uint32_t)runleft : n;
        if (ro_rd(H.base + ((uint64_t)ext[2 * k] + (b - acc)) * H.bs + in, buf, c)) return -1;
        off += c; buf += c; n -= c;
    }
    return 0;
}
static const uint8_t *bt_node(const bt_t *t, uint32_t n)
{
    if (nbuf_bt == t && nbuf_n == n) return nbuf;
    nbuf_bt = NULL; nbuf_n = ~0u;
    if (fork_read(t->ext, (uint64_t)n * t->nodesz, nbuf, t->nodesz)) return NULL;
    nbuf_bt = t; nbuf_n = n; return nbuf;
}
static const uint8_t *bt_rec(const uint8_t *node, uint32_t nodesz, int i, uint32_t *len)
{
    uint16_t o = ro_be16(node + nodesz - 2 * (i + 1)), e = ro_be16(node + nodesz - 2 * (i + 2));
    if (o >= nodesz) return NULL;
    if (len) *len = (uint32_t)(e > o ? e - o : 0);
    return node + o;
}
static int bt_open(bt_t *t, uint32_t *ext)
{
    t->ext = ext; t->nodesz = 512;
    uint8_t h[512]; if (fork_read(ext, 0, h, 512)) return -1;
    t->nodesz = ro_be16(h + 14 + 18);
    if (t->nodesz < 512 || t->nodesz > sizeof nbuf || (t->nodesz & (t->nodesz - 1))) return -1;
    t->root = ro_be32(h + 14 + 2); t->first_leaf = ro_be32(h + 14 + 10);
    return 0;
}

static int hfs_mount(uint64_t off)
{
    uint8_t v[512];
    if (ro_rd(off + 1024, v, 512)) return -1;
    if (!((v[0] == 'H' && v[1] == '+') || (v[0] == 'H' && v[1] == 'X'))) return -1;
    H.base = off; H.hfsx = v[1] == 'X'; H.bs = ro_be32(v + 40);
    if (H.bs < 512 || (H.bs & (H.bs - 1))) return -1;
    for (int i = 0; i < 8; i++) {
        H.cat_ext[2 * i] = ro_be32(v + 272 + 16 + 8 * i); H.cat_ext[2 * i + 1] = ro_be32(v + 272 + 20 + 8 * i);
        H.ovf_ext[2 * i] = ro_be32(v + 192 + 16 + 8 * i); H.ovf_ext[2 * i + 1] = ro_be32(v + 192 + 20 + 8 * i);
    }
    nbuf_bt = NULL; nbuf_n = ~0u;
    if (bt_open(&CAT, H.cat_ext)) return -1;
    if (H.ovf_ext[1] && bt_open(&OVF, H.ovf_ext)) OVF.ext = NULL;
    if (!H.ovf_ext[1]) OVF.ext = NULL;
    return 0;
}
static void hfs_root(ro_node_t *n) { memset(n, 0, sizeof *n); n->id = 2; n->isdir = 1; }

/* ---------- catalogo ---------- */
static int key_parent(const uint8_t *k) { return (int)ro_be32(k + 2); }

/* nodo foglia e indice del primo record con parentID >= id */
static int find_first(uint32_t id, uint32_t *node, uint32_t *idx)
{
    uint32_t n = CAT.root; if (!n) return -1;
    for (int depth = 0; depth < 16; depth++) {
        const uint8_t *nd = bt_node(&CAT, n); if (!nd) return -1;
        int8_t kind = (int8_t)nd[8]; uint16_t nr = ro_be16(nd + 10);
        if (kind == -1) {
            uint32_t i = 0;
            while (i < nr) { const uint8_t *r = bt_rec(nd, CAT.nodesz, (int)i, NULL); if (!r) return -1; if ((uint32_t)key_parent(r) >= id) break; i++; }
            *node = n; *idx = i; return 0;
        }
        if (kind != 0) return -1;
        int pick = 0;
        for (int i = 0; i < nr; i++) { const uint8_t *r = bt_rec(nd, CAT.nodesz, i, NULL); if (!r) return -1; if ((uint32_t)key_parent(r) < id) pick = i; else break; }
        const uint8_t *r = bt_rec(nd, CAT.nodesz, pick, NULL);
        uint32_t kl = ro_be16(r); n = ro_be32(r + 2 + ((kl + 1) & ~1u));
    }
    return -1;
}
static int dir_first(const ro_node_t *dir, ro_it_t *it)
{
    memset(it, 0, sizeof *it); it->id = dir->id;
    uint32_t nd, ix; if (find_first((uint32_t)dir->id, &nd, &ix)) return -1;
    it->a = nd; it->b = ix; return 0;
}
static void set_fork(ro_node_t *n, const uint8_t *fork)
{
    n->size = ro_be64(fork); n->nblk = ro_be32(fork + 12);
    for (int i = 0; i < 16; i++) n->ext[i] = n->cur[i] = ro_be32(fork + 16 + 4 * i);
    n->ext_base = 0;
}
static int dir_next(ro_it_t *it, char *name, ro_node_t *n)
{
    for (;;) {
        if (!it->a) return 0;
        const uint8_t *nd = bt_node(&CAT, it->a); if (!nd) return -1;
        uint16_t nr = ro_be16(nd + 10);
        if (it->b >= nr) { it->a = ro_be32(nd); it->b = 0; continue; }          /* fLink */
        const uint8_t *r = bt_rec(nd, CAT.nodesz, (int)it->b, NULL); if (!r) return -1;
        it->b++;
        uint32_t pid = ro_be32(r + 2);
        if (pid < it->id) continue;
        if (pid > it->id) return 0;
        uint16_t kl = ro_be16(r), nl = ro_be16(r + 6);
        const uint8_t *d = r + 2 + ((kl + 1u) & ~1u);
        int16_t type = (int16_t)ro_be16(d);
        if (type != 1 && type != 2) continue;
        if (nl == 0 || nl > 255 || 8u + 2u * nl > (uint32_t)kl + 2u) continue;
        uint16_t u[255]; int un = 0;
        for (int i = 0; i < nl; i++) {                                          /* Й Ё Ї Ў: base + segno (0306, 0308) -> una lettera, come nei percorsi di rekordbox */
            static const uint16_t cy[8][3] = { { 0x418, 0x306, 0x419 }, { 0x438, 0x306, 0x439 }, { 0x415, 0x308, 0x401 }, { 0x435, 0x308, 0x451 },
                                               { 0x406, 0x308, 0x407 }, { 0x456, 0x308, 0x457 }, { 0x423, 0x306, 0x40E }, { 0x443, 0x306, 0x45E } };
            uint16_t c = ro_be16(r + 8 + 2 * i); int k = 8;
            if (un && (c == 0x306 || c == 0x308)) for (k = 0; k < 8 && (u[un - 1] != cy[k][0] || c != cy[k][1]); k++) ;
            if (k < 8) u[un - 1] = cy[k][2]; else u[un++] = c;
        }
        if (u[0] < 0x20 || u[0] == '.') continue;                              /* nascosti: ".Trashes", dati privati */
        ro_u16_to_u8(u, un, 0, name, 256);                                      /* gia' host order: be16 letto */
        memset(n, 0, sizeof *n);
        if (type == 1) { n->id = ro_be32(d + 8); n->isdir = 1; }
        else { n->id = ro_be32(d + 8); set_fork(n, d + 88); }
        return 1;
    }
}

/* ---------- file con extents overflow ---------- */
static int ovf_fetch(ro_node_t *f, uint32_t startblk)
{
    if (!OVF.ext) return -1;
    /* chiave: keyLength u16, forkType u8, pad u8, fileID u32, startBlock u32 */
    uint32_t n = OVF.root;
    for (int depth = 0; depth < 16; depth++) {
        const uint8_t *nd = bt_node(&OVF, n); if (!nd) return -1;
        int8_t kind = (int8_t)nd[8]; uint16_t nr = ro_be16(nd + 10);
        int pick = -1;
        for (int i = 0; i < nr; i++) {
            const uint8_t *r = bt_rec(nd, OVF.nodesz, i, NULL); if (!r) return -1;
            uint32_t fid = ro_be32(r + 4), sb = ro_be32(r + 8); uint8_t ft = r[2];
            int cmp = ft != 0 ? (ft < 0 ? -1 : 1) : (fid < f->id ? -1 : fid > f->id ? 1 : sb < startblk ? -1 : sb > startblk ? 1 : 0);
            if (kind == -1) {
                if (cmp == 0) { for (int e = 0; e < 16; e++) f->cur[e] = ro_be32(r + 12 + 4 * e); f->ext_base = startblk; return 0; }
            } else { if (cmp <= 0) pick = i; else break; }
        }
        if (kind == -1) return -1;
        if (pick < 0) return -1;
        const uint8_t *r = bt_rec(nd, OVF.nodesz, pick, NULL);
        n = ro_be32(r + 2 + ((ro_be16(r) + 1u) & ~1u));
    }
    return -1;
}
static int hfs_open(ro_node_t *f) { (void)f; return 0; }
static int hfs_read(ro_node_t *f, uint64_t off, void *vbuf, uint32_t n)
{
    uint8_t *buf = (uint8_t *)vbuf;
    if (off >= f->size) return 0;
    if (off + n > f->size) n = (uint32_t)(f->size - off);
    uint32_t done = 0;
    while (done < n) {
        uint64_t o = off + done; uint32_t b = (uint32_t)(o / H.bs), in = (uint32_t)(o % H.bs);
        if (b < f->ext_base) { for (int i = 0; i < 16; i++) f->cur[i] = f->ext[i]; f->ext_base = 0; }
        for (;;) {
            uint32_t acc = f->ext_base, k = 99;
            for (int i = 0; i < 8; i++) { uint32_t c = f->cur[2 * i + 1]; if (!c) break; if (b < acc + c) { k = (uint32_t)i; break; } acc += c; }
            if (k != 99) {
                uint64_t runleft = (uint64_t)(acc + f->cur[2 * k + 1] - b) * H.bs - in;
                uint32_t c = runleft < n - done ? (uint32_t)runleft : n - done;
                if (ro_rd(H.base + ((uint64_t)f->cur[2 * k] + (b - acc)) * H.bs + in, buf + done, c)) return -1;
                done += c; break;
            }
            uint32_t cov = f->ext_base; for (int i = 0; i < 8; i++) cov += f->cur[2 * i + 1];
            if (cov > b || ovf_fetch(f, cov)) return -1;
        }
    }
    return (int)n;
}

ro_ops_t ro_hfsp = { "HFS+", hfs_mount, hfs_root, dir_first, dir_next, hfs_open, hfs_read };
