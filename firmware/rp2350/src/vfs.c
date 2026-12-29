/* vfs.c - strato comune: FAT/exFAT (FatFs) e riserva NTFS / HFS+ in sola lettura. */
#include "vfs.h"
#include "rofs.h"
#include "diskio.h"
#include <string.h>
#include <strings.h>
#undef f_open
#undef f_close
#undef f_read
#undef f_write
#undef f_lseek
#undef f_opendir
#undef f_closedir
#undef f_readdir
#undef f_rewinddir
#undef f_stat
#undef f_mkdir

uint8_t ro_shared[8192] __attribute__((aligned(4)));   /* buffer di nodi/blocchi, condiviso da NTFS e HFS+ (non sono mai montati insieme) */
static const ro_ops_t *ro;         /* driver attivo, NULL = FatFs */
static ro_node_t ro_root_node;

/* ---------- accesso al disco ---------- */
static uint32_t ss;                /* dimensione del settore del dispositivo */
static uint8_t  sbuf[4096] __attribute__((aligned(4)));
static uint64_t sbuf_lba = ~0ull;
static uint64_t part_base;         /* byte */

static int sec_load(uint64_t lba)
{
    if (sbuf_lba == lba) return 0;
    if (disk_read(0, sbuf, (LBA_t)lba, 1) != RES_OK) { sbuf_lba = ~0ull; return -1; }
    sbuf_lba = lba; return 0;
}
int ro_rd(uint64_t off, void *vbuf, uint32_t n)
{
    uint8_t *b = (uint8_t *)vbuf;
    if (!ss) return -1;
    while (n) {
        uint64_t lba = off / ss; uint32_t o = (uint32_t)(off % ss);
        if (o == 0 && n >= ss) {                                  /* tutti i settori interi in una volta */
            uint32_t cnt = n / ss;
            if (disk_read(0, b, (LBA_t)lba, cnt) != RES_OK) return -1;
            off += (uint64_t)cnt * ss; b += cnt * ss; n -= cnt * ss; sbuf_lba = ~0ull; continue;
        }
        if (sec_load(lba)) return -1;
        uint32_t c = ss - o; if (c > n) c = n;
        memcpy(b, sbuf + o, c); off += c; b += c; n -= c;
    }
    return 0;
}

/* ---------- partizioni e riconoscimento ---------- */
static int try_drivers(uint64_t off)
{
    part_base = off;
    static ro_ops_t *const drv[2] = { &ro_ntfs, &ro_hfsp };
    for (int i = 0; i < 2; i++) if (drv[i]->mount(off) == 0) { ro = drv[i]; ro->root(&ro_root_node); return 1; }
    return 0;
}
static int ro_mount(void)
{
    WORD w = 512; if (disk_ioctl(0, GET_SECTOR_SIZE, &w) != RES_OK || w < 512 || w > 4096) return 0;
    ss = w; sbuf_lba = ~0ull;
    static uint8_t s0[4096];
    if (ro_rd(0, s0, ss)) return 0;
    if (try_drivers(0)) return 1;                                  /* volume senza tabella */
    if (s0[510] == 0x55 && s0[511] == 0xAA) {
        int gpt = 0;
        for (int i = 0; i < 4; i++) {
            const uint8_t *e = s0 + 446 + 16 * i; uint8_t t = e[4]; uint32_t lba = ro_le32(e + 8);
            if (t == 0xEE) { gpt = 1; continue; }
            if (t && lba && try_drivers((uint64_t)lba * ss)) return 1;
        }
        if (gpt) {
            static uint8_t h[4096]; if (ro_rd(ss, h, ss) || memcmp(h, "EFI PART", 8)) return 0;
            uint64_t el = ro_le64(h + 72); uint32_t cnt = ro_le32(h + 80), sz = ro_le32(h + 84);
            if (sz < 128 || sz > 512) return 0;
            for (uint32_t i = 0; i < cnt && i < 128; i++) {
                uint8_t e[512]; if (ro_rd(el * ss + (uint64_t)i * sz, e, sz)) return 0;
                static const uint8_t z[16];
                if (!memcmp(e, z, 16)) continue;
                uint64_t first = ro_le64(e + 32);
                if (try_drivers(first * ss)) return 1;
            }
        }
    }
    return 0;
}

/* ---------- montaggio ---------- */
static int nfil, ndir;
uint8_t vf_gen;
FRESULT vf_mount(FATFS *fs)
{
    ro = NULL; nfil = ndir = 0;
    FRESULT r = f_mount(fs, "", 1);
    if (r == FR_OK) { vf_gen++; return r; }
    if (r != FR_NO_FILESYSTEM && r != FR_DISK_ERR) return r;
    if (!ro_mount()) return FR_NO_FILESYSTEM;
    vf_gen++;
    return FR_OK;
}
void vf_unmount(void) { if (ro) { ro = NULL; sbuf_lba = ~0ull; } else f_unmount(""); }
const char *vf_fsname(void) { return ro ? ro->name : "FAT/exFAT"; }

/* ---------- maniglie ---------- */
#define NH 8
#define ND 12
static struct { uint8_t used; ro_node_t n; } fh[NH];
static struct { uint8_t used; ro_node_t dir; ro_it_t it; } dh[ND];

static int ro_walk(const char *path, ro_node_t *out)
{
    ro_node_t cur = ro_root_node;
    static char name[260];
    while (*path) {
        while (*path == '/') path++;
        if (!*path) break;
        char comp[256]; int n = 0;
        while (*path && *path != '/' && n < 255) comp[n++] = *path++;
        comp[n] = 0;
        if (!cur.isdir) return -1;
        ro_it_t it; if (ro->dir_first(&cur, &it) < 0) return -1;
        ro_node_t nx; int found = 0, r;
        while ((r = ro->dir_next(&it, name, &nx)) > 0) if (!strcasecmp(name, comp)) { found = 1; break; }
        if (r < 0) return -2;
        if (!found) return -1;
        cur = nx;
    }
    *out = cur; return 0;
}
static void fill_info(FILINFO *fno, const char *name, const ro_node_t *n)
{
    strncpy(fno->fname, name, sizeof fno->fname - 1); fno->fname[sizeof fno->fname - 1] = 0;
    fno->fsize = n->size; fno->fattrib = (BYTE)((n->isdir ? AM_DIR : 0) | n->attr);
    fno->fdate = fno->ftime = 0;
}

FRESULT vf_open(FIL *fp, const TCHAR *path, BYTE mode)
{
    if (!ro) return f_open(fp, path, mode);
    if (mode & (FA_WRITE | FA_CREATE_ALWAYS | FA_CREATE_NEW | FA_OPEN_APPEND)) return FR_WRITE_PROTECTED;
    int i; for (i = 0; i < NH && fh[i].used; i++) {}
    if (i == NH) return FR_TOO_MANY_OPEN_FILES;
    int r = ro_walk(path, &fh[i].n);
    if (r) return r == -1 ? FR_NO_FILE : FR_DISK_ERR;
    if (fh[i].n.isdir) return FR_NO_FILE;
    if (ro->open(&fh[i].n) < 0) return FR_DISK_ERR;
    fh[i].used = 1; fp->obj.objsize = fh[i].n.size; fp->fptr = 0; fp->clust = (DWORD)i; fp->err = 0;
    return FR_OK;
}
FRESULT vf_close(FIL *fp)
{
    if (!ro) return f_close(fp);
    if (fp->clust < NH) fh[fp->clust].used = 0;
    return FR_OK;
}
FRESULT vf_read(FIL *fp, void *buff, UINT btr, UINT *br)
{
    if (!ro) return f_read(fp, buff, btr, br);
    *br = 0;
    if (fp->clust >= NH || !fh[fp->clust].used) return FR_INT_ERR;
    if (fp->fptr >= fp->obj.objsize) return FR_OK;
    uint64_t left = fp->obj.objsize - fp->fptr; if (btr > left) btr = (UINT)left;
    int r = ro->read(&fh[fp->clust].n, fp->fptr, buff, btr);
    if (r < 0) return FR_DISK_ERR;
    fp->fptr += (uint32_t)r; *br = (UINT)r; return FR_OK;
}
FRESULT vf_write(FIL *fp, const void *buff, UINT btw, UINT *bw)
{
    if (!ro) return f_write(fp, buff, btw, bw);
    *bw = 0; return FR_DENIED;
}
FRESULT vf_lseek(FIL *fp, FSIZE_t ofs)
{
    if (!ro) return f_lseek(fp, ofs);
    if (ofs > fp->obj.objsize) ofs = fp->obj.objsize;
    fp->fptr = ofs; return FR_OK;
}
FRESULT vf_opendir(DIR *dp, const TCHAR *path)
{
    if (!ro) return f_opendir(dp, path);
    int i; for (i = 0; i < ND && dh[i].used; i++) {}
    if (i == ND) return FR_TOO_MANY_OPEN_FILES;
    int r = ro_walk(path, &dh[i].dir);
    if (r) return r == -1 ? FR_NO_PATH : FR_DISK_ERR;
    if (!dh[i].dir.isdir) return FR_NO_PATH;
    if (ro->dir_first(&dh[i].dir, &dh[i].it) < 0) return FR_DISK_ERR;
    dh[i].used = 1; dp->clust = (DWORD)i; return FR_OK;
}
FRESULT vf_closedir(DIR *dp)
{
    if (!ro) return f_closedir(dp);
    if (dp->clust < ND) dh[dp->clust].used = 0;
    return FR_OK;
}
FRESULT vf_readdir(DIR *dp, FILINFO *fno)
{
    if (!ro) return f_readdir(dp, fno);
    if (dp->clust >= ND || !dh[dp->clust].used) return FR_INT_ERR;
    static char name[260]; ro_node_t n;
    int r = ro->dir_next(&dh[dp->clust].it, name, &n);
    if (r < 0) return FR_DISK_ERR;
    if (r == 0) { fno->fname[0] = 0; return FR_OK; }
    fill_info(fno, name, &n); return FR_OK;
}
FRESULT vf_rewinddir(DIR *dp)
{
    if (!ro) return f_readdir(dp, 0);
    if (dp->clust >= ND || !dh[dp->clust].used) return FR_INT_ERR;
    return ro->dir_first(&dh[dp->clust].dir, &dh[dp->clust].it) < 0 ? FR_DISK_ERR : FR_OK;
}
FRESULT vf_stat(const TCHAR *path, FILINFO *fno)
{
    if (!ro) return f_stat(path, fno);
    ro_node_t n; int r = ro_walk(path, &n);
    if (r) return r == -1 ? FR_NO_FILE : FR_DISK_ERR;
    const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
    fill_info(fno, b, &n); return FR_OK;
}
FRESULT vf_mkdir(const TCHAR *path)
{
    if (!ro) return f_mkdir(path);
    return FR_WRITE_PROTECTED;
}

/* ---------- UTF-16 -> UTF-8 ---------- */
int ro_u16_to_u8(const uint16_t *s, int n, int be, char *out, int max)
{
    int o = 0;
    for (int i = 0; i < n; i++) {
        uint32_t c = be ? (uint16_t)((s[i] >> 8) | (s[i] << 8)) : s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n) {
            uint32_t d = be ? (uint16_t)((s[i + 1] >> 8) | (s[i + 1] << 8)) : s[i + 1];
            if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i++; }
        }
        if (o + 4 >= max) break;
        if (c < 0x80) out[o++] = (char)c;
        else if (c < 0x800) { out[o++] = (char)(0xC0 | (c >> 6)); out[o++] = (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { out[o++] = (char)(0xE0 | (c >> 12)); out[o++] = (char)(0x80 | ((c >> 6) & 63)); out[o++] = (char)(0x80 | (c & 63)); }
        else { out[o++] = (char)(0xF0 | (c >> 18)); out[o++] = (char)(0x80 | ((c >> 12) & 63)); out[o++] = (char)(0x80 | ((c >> 6) & 63)); out[o++] = (char)(0x80 | (c & 63)); }
    }
    out[o] = 0; return o;
}
