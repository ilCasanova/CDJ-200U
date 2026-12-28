/* common.h - definizioni comuni del firmware dell'RP (lettore USB per CDJ-200).
 * I moduli in questo progetto sono portabili: compilano sia per l'RP2350 sia per il PC (prove).
 * La piattaforma fornisce plat_ms(), plat_us() e plog(). */
#ifndef COMMON_H
#define COMMON_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define FW_VERSION_STR "2.66t125b"
#define FW_VERSION 287

uint32_t plat_ms(void);
void     plat_reboot(void);    /* riavvio dell'RP */
void     plat_bootsel(void);   /* riavvio nel bootloader USB (BOOTSEL) */
uint32_t plat_us(void);
void     plog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#if defined(__arm__)
#define MEMBAR() __asm volatile("dmb" ::: "memory")
#else
#define MEMBAR() __sync_synchronize()
#endif

static inline uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t rd32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint16_t rd16be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static inline uint32_t rd32be(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static inline void wr16le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void wr32le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline void wr24le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); }

/* Coda a singolo produttore e singolo consumatore tra i due core (dimensione potenza di 2). */
typedef struct {
    volatile uint32_t head, tail;     /* head: scrive il produttore, tail: il consumatore */
    uint32_t size, elem;
    uint8_t *buf;
} spsc_t;

static inline void spsc_init(spsc_t *q, void *buf, uint32_t size, uint32_t elem)
{ q->head = q->tail = 0; q->size = size; q->elem = elem; q->buf = (uint8_t *)buf; }
static inline uint32_t spsc_count(const spsc_t *q) { return q->head - q->tail; }
static inline uint32_t spsc_space(const spsc_t *q) { return q->size - (q->head - q->tail); }
static inline int spsc_push(spsc_t *q, const void *e)
{
    if (spsc_space(q) == 0) return 0;
    memcpy(q->buf + (q->head & (q->size - 1)) * q->elem, e, q->elem);
    MEMBAR(); q->head++; return 1;
}
static inline int spsc_peek(const spsc_t *q, void *e)
{
    if (spsc_count(q) == 0) return 0;
    MEMBAR(); memcpy(e, q->buf + (q->tail & (q->size - 1)) * q->elem, q->elem); return 1;
}
static inline int spsc_pop(spsc_t *q, void *e)
{
    if (spsc_count(q) == 0) return 0;
    MEMBAR();
    memcpy(e, q->buf + (q->tail & (q->size - 1)) * q->elem, q->elem);
    MEMBAR(); q->tail++; return 1;
}

#endif
