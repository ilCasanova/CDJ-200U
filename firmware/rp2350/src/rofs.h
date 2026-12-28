/* rofs.h - file system di sola lettura (NTFS, HFS+) dietro l'interfaccia di FatFs. */
#ifndef ROFS_H
#define ROFS_H
#include <stdint.h>

typedef struct {
    uint64_t id;                 /* NTFS: numero record MFT. HFS+: CNID */
    uint64_t size;
    uint8_t  isdir, attr;        /* attr: bit AM_* di FatFs (0x02 nascosto, 0x04 sistema) */
    uint32_t ext[16];            /* HFS+: 8 extent iniziali (inizio, numero blocchi) */
    uint32_t nblk;               /* HFS+: blocchi totali del fork */
    uint32_t ext_base, cur[16];  /* HFS+: blocchi coperti da cur[] a partire da ext_base */
} ro_node_t;

typedef struct { uint64_t id; uint32_t a, b; uint32_t c; uint8_t phase; } ro_it_t;

typedef struct {
    const char *name;
    int  (*mount)(uint64_t part_off);                   /* 0 = riconosciuto e montato */
    void (*root)(ro_node_t *n);
    int  (*dir_first)(const ro_node_t *dir, ro_it_t *it);
    int  (*dir_next)(ro_it_t *it, char *name, ro_node_t *n);   /* 1 voce, 0 fine, <0 errore; name >= 256 byte UTF-8 */
    int  (*open)(ro_node_t *f);                         /* aggiorna la dimensione */
    int  (*read)(ro_node_t *f, uint64_t off, void *buf, uint32_t n);   /* byte letti o <0 */
} ro_ops_t;

/* accesso al disco per i driver */
int  ro_rd(uint64_t off, void *buf, uint32_t n);        /* byte assoluti sul dispositivo */
extern ro_ops_t ro_ntfs, ro_hfsp;

/* utilita' */
int  ro_u16_to_u8(const uint16_t *s, int n, int be, char *out, int max);
static inline uint16_t ro_le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t ro_le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint64_t ro_le64(const uint8_t *p) { return ro_le32(p) | ((uint64_t)ro_le32(p + 4) << 32); }
static inline uint16_t ro_be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static inline uint32_t ro_be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static inline uint64_t ro_be64(const uint8_t *p) { return ((uint64_t)ro_be32(p) << 32) | ro_be32(p + 4); }
#endif
