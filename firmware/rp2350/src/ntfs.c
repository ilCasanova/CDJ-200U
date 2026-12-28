/* ntfs.c - NTFS in sola lettura: MFT, indici $I30, file residenti e non residenti (no compressi, no cifrati, no $ATTRIBUTE_LIST). */
#include "rofs.h"
#include <string.h>
#include <stddef.h>

#define MAXRUNS 128
typedef struct { uint32_t vcn, lcn, len; } run_t;          /* lcn = 0xFFFFFFFF: tratto sparso */
typedef struct { int n; run_t r[MAXRUNS]; uint64_t size; uint8_t resident, compressed; uint8_t res[600]; uint32_t reslen; } dat_t;

static struct { uint32_t cl, recsz, idxsz_default; uint64_t base; dat_t mft; } N;
static uint8_t rec[4096];            /* record MFT letto */
static uint64_t rec_id = ~0ull;

/* ---------- run list ---------- */
static int decode_runs(const uint8_t *p, const uint8_t *end, dat_t *d)
{
    uint64_t vcn = 0; int64_t lcn = 0; d->n = 0;
    while (p < end && *p) {
        int ls = *p & 15, os = *p >> 4; p++;
        if (p + ls + os > end || ls > 8 || os > 8) return -1;
        uint64_t len = 0; for (int i = 0; i < ls; i++) len |= (uint64_t)p[i] << (8 * i);
        p += ls;
        int64_t off = 0; for (int i = 0; i < os; i++) off |= (int64_t)p[i] << (8 * i);
        if (os && (p[os - 1] & 0x80)) off |= -((int64_t)1 << (8 * os));
        p += os;
        if (d->n >= MAXRUNS) return -2;
        if (os) lcn += off;
        if (vcn > 0xFFFFFFFFull || len > 0xFFFFFFFFull || (os && (uint64_t)lcn >= 0xFFFFFFFFull)) return -3;
        d->r[d->n].vcn = (uint32_t)vcn; d->r[d->n].len = (uint32_t)len; d->r[d->n].lcn = os ? (uint32_t)lcn : 0xFFFFFFFFu;
        d->n++; vcn += len;
    }
    return 0;
}
/* legge n byte dal flusso d a partire da off (relativo al flusso) */
static int dat_read(const dat_t *d, uint64_t off, uint8_t *buf, uint32_t n)
{
    if (d->resident) {
        for (uint32_t i = 0; i < n; i++) buf[i] = off + i < d->reslen ? d->res[off + i] : 0;
        return 0;
    }
    while (n) {
        uint64_t vcn = off / N.cl; uint32_t in = (uint32_t)(off % N.cl);
        int k = -1; for (int i = 0; i < d->n; i++) if (vcn >= d->r[i].vcn && vcn < d->r[i].vcn + d->r[i].len) { k = i; break; }
        uint64_t runbytes = k < 0 ? 0 : (d->r[k].vcn + d->r[k].len - vcn) * N.cl - in;
        if (k < 0) { for (uint32_t i = 0; i < n; i++) buf[i] = 0; return off + n <= d->size ? 0 : -1; }
        uint32_t c = runbytes < n ? (uint32_t)runbytes : n;
        if (d->r[k].lcn == 0xFFFFFFFFu) memset(buf, 0, c);
        else if (ro_rd(N.base + (d->r[k].lcn + (vcn - d->r[k].vcn)) * N.cl + in, buf, c)) return -1;
        off += c; buf += c; n -= c;
    }
    return 0;
}

/* ---------- record ---------- */
static int fixup(uint8_t *r, uint32_t len)
{
    if (memcmp(r, "FILE", 4) && memcmp(r, "INDX", 4)) return -1;
    uint32_t uo = ro_le16(r + 4), uc = ro_le16(r + 6);
    if (uc < 2 || uo + 2 * uc > len) return -1;
    for (uint32_t i = 1; i < uc; i++) {
        uint32_t e = i * 512 - 2; if (e + 2 > len) break;
        if (r[e] != r[uo] || r[e + 1] != r[uo + 1]) return -1;
        r[e] = r[uo + 2 * i]; r[e + 1] = r[uo + 2 * i + 1];
    }
    return 0;
}
static int rec_load(uint64_t id)
{
    if (rec_id == id) return 0;
    rec_id = ~0ull;
    if (dat_read(&N.mft, id * N.recsz, rec, N.recsz)) return -1;
    if (fixup(rec, N.recsz) || !(ro_le16(rec + 22) & 1)) return -1;
    rec_id = id; return 0;
}
/* attributo: type, nome vuoto (named=0) o "$I30" (named=1) */
static const uint8_t *attr_find(uint32_t type, int named)
{
    uint32_t o = ro_le16(rec + 20);
    while (o + 8 <= N.recsz) {
        const uint8_t *a = rec + o; uint32_t t = ro_le32(a), l = ro_le32(a + 4);
        if (t == 0xFFFFFFFF || l < 16 || o + l > N.recsz) break;
        if (t == type) {
            int nl = a[9];
            if (!named && nl == 0) return a;
            if (named && nl == 4 && !memcmp(a + ro_le16(a + 10), "$\0I\0" "3\0" "0\0", 8)) return a;
        }
        o += l;
    }
    return NULL;
}
/* trasforma un attributo in dat_t. 0 ok */
static int attr_dat(const uint8_t *a, dat_t *d)
{
    uint32_t l = ro_le32(a + 4); uint16_t fl = ro_le16(a + 12);
    memset(d, 0, offsetof(dat_t, res));
    if (fl & 0x4001) d->compressed = 1;                      /* compresso o cifrato */
    if (!a[8]) {
        d->resident = 1; uint32_t cl = ro_le32(a + 16), co = ro_le16(a + 20);
        if (co + cl > l || cl > sizeof d->res) return -1;
        memcpy(d->res, a + co, cl); d->reslen = cl; d->size = cl; return 0;
    }
    d->size = ro_le64(a + 48);
    uint32_t ro_ = ro_le16(a + 32);
    if (ro_ >= l) return -1;
    return decode_runs(a + ro_, a + l, d);
}

static struct { uint64_t id; int ok; uint32_t idxsz; uint8_t root[1536]; uint32_t rootlen; dat_t alloc; int has_alloc; uint8_t bm[512]; uint32_t bmlen; } C = { ~0ull };
extern uint8_t ro_shared[8192];
#define blk ro_shared
static uint8_t blk_dummy_; static uint64_t blk_id = ~0ull; static uint32_t blk_n = ~0u;

#define NC 2
static struct { uint64_t id; dat_t d; uint32_t age; } fc[NC]; static uint32_t fc_clock;
static int ntfs_mount_(uint64_t off);
static int ntfs_mount(uint64_t off) { return ntfs_mount_(off); }
static int ntfs_mount_(uint64_t off)
{
    uint8_t b[512];
    if (ro_rd(off, b, 512) || memcmp(b + 3, "NTFS    ", 8) || ro_le16(b + 510) != 0xAA55) return -1;
    uint32_t bps = ro_le16(b + 11), spc = b[13];
    if (bps < 512 || bps > 4096 || !spc) return -1;
    N.cl = bps * spc; N.base = off;
    rec_id = ~0ull; C.id = ~0ull; C.ok = 0; blk_id = ~0ull; memset(fc, 0, sizeof fc);
    int8_t cr = (int8_t)b[64]; N.recsz = cr < 0 ? 1u << -cr : (uint32_t)cr * N.cl;
    if (N.recsz < 512 || N.recsz > sizeof rec) return -1;
    uint64_t mft = ro_le64(b + 48) * N.cl;
    /* record 0 = $MFT, letto direttamente */
    if (ro_rd(off + mft, rec, N.recsz) || fixup(rec, N.recsz)) return -1;
    rec_id = ~0ull;
    const uint8_t *a = attr_find(0x80, 0);
    if (!a || !a[8]) return -1;
    if (attr_dat(a, &N.mft) || N.mft.compressed) return -1;
    return 0;
}
static void ntfs_root(ro_node_t *n) { memset(n, 0, sizeof *n); n->id = 5; n->isdir = 1; }

/* ---------- directory ---------- */
/* contesto della cartella corrente: radice indice copiata, run dei blocchi, bitmap */
static int ctx_load(uint64_t id)
{
    if (C.id == id && C.ok) return 0;
    C.ok = 0; C.id = id; blk_id = ~0ull;
    if (rec_load(id)) return -1;
    const uint8_t *a = attr_find(0x90, 1);
    if (!a || a[8]) return -1;
    uint32_t cl = ro_le32(a + 16), co = ro_le16(a + 20);
    if (cl > sizeof C.root || co + cl > ro_le32(a + 4)) return -1;
    memcpy(C.root, a + co, cl); C.rootlen = cl;
    C.idxsz = ro_le32(C.root + 8);
    if (C.idxsz < 512 || C.idxsz > sizeof blk) return -1;
    C.has_alloc = 0; C.bmlen = 0;
    a = attr_find(0xA0, 1);
    if (a) {
        if (!a[8] || attr_dat(a, &C.alloc) || C.alloc.compressed) return -1;
        C.has_alloc = 1;
        a = attr_find(0xB0, 1);
        if (a) {
            dat_t bd; if (attr_dat(a, &bd)) return -1;
            C.bmlen = bd.size > sizeof C.bm ? (uint32_t)sizeof C.bm : (uint32_t)bd.size;
            if (dat_read(&bd, 0, C.bm, C.bmlen)) return -1;
        } else C.bmlen = 0;
    }
    C.ok = 1; return 0;
}

static int dir_first(const ro_node_t *dir, ro_it_t *it)
{
    memset(it, 0, sizeof *it); it->id = dir->id; it->phase = 0; it->a = 0; it->b = 0;
    return 0;
}

/* esamina l'elemento alla posizione p dentro nodo (base, fine): restituisce 1 se e' una voce con chiave, 0 se ultimo */
static int entry_to(const uint8_t *e, char *name, ro_node_t *n, int *skip)
{
    uint16_t len = ro_le16(e + 8), kl = ro_le16(e + 10), fl = ro_le16(e + 12);
    (void)len;
    *skip = 1;
    if ((fl & 2) || kl < 0x42) return 0;
    const uint8_t *k = e + 16;
    uint8_t nl = k[0x40], ns = k[0x41];
    if (ns == 2 || !nl) return 1;
    if (nl == 1 && ro_le16(k + 0x42) == '.') return 1;          /* "." della radice */
    if ((uint32_t)0x42 + 2u * nl > kl) return 1;
    uint16_t u[255]; for (int i = 0; i < nl; i++) u[i] = ro_le16(k + 0x42 + 2 * i);
    ro_u16_to_u8(u, nl, 0, name, 256);
    uint32_t flags = ro_le32(k + 0x38);
    memset(n, 0, sizeof *n);
    n->id = ro_le64(e) & 0xFFFFFFFFFFFFull; n->size = ro_le64(k + 0x30);
    n->isdir = (flags & 0x10000000) ? 1 : 0; n->attr = (uint8_t)(((flags & 2) ? 0x02 : 0) | ((flags & 4) ? 0x04 : 0));
    *skip = 0; return 1;
}

static int dir_next(ro_it_t *it, char *name, ro_node_t *n)
{
    if (ctx_load(it->id)) return -1;
    for (;;) {
        const uint8_t *base; uint32_t first, total;
        if (it->phase == 0) {
            base = C.root + 16; first = ro_le32(base); total = ro_le32(base + 4);
            if (total > C.rootlen - 16) return -1;
        } else {
            uint32_t bi = it->a;                              /* indice del blocco */
            uint64_t nblk = C.has_alloc ? C.alloc.size / C.idxsz : 0;
            if (!C.has_alloc || bi >= nblk) return 0;
            if (C.bmlen && !((bi >> 3) < C.bmlen ? (C.bm[bi >> 3] >> (bi & 7)) & 1 : 0)) { it->a++; it->b = 0; continue; }
            if (blk_id != it->id || blk_n != bi) {
                blk_id = ~0ull;
                if (dat_read(&C.alloc, (uint64_t)bi * C.idxsz, blk, C.idxsz)) return -1;
                if (memcmp(blk, "INDX", 4) || fixup(blk, C.idxsz)) { it->a++; it->b = 0; continue; }
                blk_id = it->id; blk_n = bi;
            }
            base = blk + 0x18; first = ro_le32(base); total = ro_le32(base + 4);
            if (total > C.idxsz - 0x18) { it->a++; it->b = 0; continue; }
        }
        uint32_t pos = it->b ? it->b : first;
        for (;;) {
            if (pos + 16 > total) break;
            const uint8_t *e = base + pos; uint16_t el = ro_le16(e + 8), fl = ro_le16(e + 12);
            if (el < 16 || pos + el > total) break;
            int skip;
            int more = entry_to(e, name, n, &skip);
            if (!more) pos = total;                           /* voce finale */
            else pos += el;
            if (more && !skip) { it->b = pos; return 1; }
            if (!more || (fl & 2)) break;
        }
        if (it->phase == 0) { it->phase = 1; it->a = 0; it->b = 0; }
        else { it->a++; it->b = 0; }
    }
}

static int ntfs_open(ro_node_t *f)
{
    if (rec_load(f->id)) return -1;
    const uint8_t *a = attr_find(0x80, 0);
    if (!a) return -1;
    if (ro_le16(a + 12) & 0x4001) return -1;                  /* compresso o cifrato: non supportato */
    f->size = a[8] ? ro_le64(a + 48) : ro_le32(a + 16);
    return 0;
}

/* cache dei run per file aperti di recente */
static int ntfs_read(ro_node_t *f, uint64_t off, void *buf, uint32_t n)
{
    int k = -1;
    for (int i = 0; i < NC; i++) if (fc[i].id == f->id + 1) { k = i; break; }
    if (k < 0) {
        uint32_t oldest = ~0u; for (int i = 0; i < NC; i++) if (fc[i].age < oldest) { oldest = fc[i].age; k = i; }
        fc[k].id = 0;
        if (rec_load(f->id)) return -1;
        const uint8_t *a = attr_find(0x80, 0);
        if (!a || attr_dat(a, &fc[k].d) || fc[k].d.compressed) return -1;
        fc[k].id = f->id + 1;
    }
    fc[k].age = ++fc_clock;
    if (off >= f->size) return 0;
    if (off + n > f->size) n = (uint32_t)(f->size - off);
    if (dat_read(&fc[k].d, off, (uint8_t *)buf, n)) return -1;
    return (int)n;
}

ro_ops_t ro_ntfs = { "NTFS", ntfs_mount, ntfs_root, dir_first, dir_next, ntfs_open, ntfs_read };
