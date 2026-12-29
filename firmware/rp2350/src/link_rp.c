/* link_rp.c - CN106 sull'RP2350: UART0 (TX GP0 -> CN106 pin 2, RX GP1 <- CN106 pin 1).
 * Ricezione a interrupt in un anello da 8 KB. Trasmissione: a 115200 un byte ogni 150 us (il CDJ a interrupt perde
 * byte di fila); con il CDJ a DMA solo entro il credito, a DMA anche lato RP. */
#include "link.h"
#include "proto.h"
#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "hardware/irq.h"
#include "hardware/dma.h"
#include <stdio.h>

#define UART_ID uart0
#define PIN_TX 0
#define PIN_RX 1
#define TX_GAP_US 150

volatile uint32_t link_rx_ok, link_rx_bad, link_tx_frames, link_resync, link_lost;
static proto_rx_t rx;
#define RXQ 8192
static volatile uint8_t rxq[RXQ];
static volatile uint32_t rxq_h, rxq_t;
static uint8_t  div_cur = 16, dma_mode;
static uint32_t tx_sent, tx_limit, last_tx_ms, last_valid_ms, last_try_ms;
static int      txch = -1, in_tx;
static volatile uint8_t baud_ack;
static uint8_t autobaud = 1, nopace;
void link_nopace(int on) { nopace = (uint8_t)on; }
void link_autobaud(int on) { autobaud = (uint8_t)on; if (on) last_valid_ms = to_ms_since_boot(get_absolute_time()); }

static void uart_irq(void)
{
    while (uart_is_readable(UART_ID)) {
        uint8_t b = (uint8_t)uart_get_hw(UART_ID)->dr;
        uint32_t h = rxq_h, n = (h + 1) % RXQ;
        if (n == rxq_t) { link_lost++; continue; }
        rxq[h] = b; rxq_h = n;
    }
}
static uint32_t spare_us;                                     /* diagnostica: attesa della linea = margine del core 0 */
static void tx_wait(void)
{
    if (txch < 0 || !dma_channel_is_busy(txch)) return;
    uint32_t t = (uint32_t)time_us_32();
    while (dma_channel_is_busy(txch)) tight_loop_contents();
    spare_us += (uint32_t)time_us_32() - t;
}
uint32_t link_spare_ms(void) { return spare_us / 1000; }
static uint32_t busy_until;                                   /* fine stimata dell'invio in corso (us) */
static uint32_t gap[4];                                       /* diagnostica dei blocchi trovati a linea piena: quanti, us di linea ferma prima (somma, massimo), us per prepararli */
static uint8_t  full;
void link_gaps(uint32_t g[4]) { for (int i = 0; i < 4; i++) { g[i] = gap[i]; gap[i] = 0; } }
static void tx_start(const uint8_t *b, uint32_t n)
{
    if (txch < 0) txch = dma_claim_unused_channel(true);
    tx_wait();
    dma_channel_config c = dma_channel_get_default_config(txch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, uart_get_dreq(UART_ID, true));
    dma_channel_configure(txch, &c, &uart_get_hw(UART_ID)->dr, b, n, true);
    uint32_t now = (uint32_t)time_us_32(), us = 65u * div_cur; int32_t rest = (int32_t)(busy_until - now);   /* un byte = us / 12: l'UART gira a 48 MHz / 26 */
    if (full) { full = 0; gap[0]++; if (rest < 0) { gap[1] -= (uint32_t)rest; if (gap[2] < (uint32_t)-rest) gap[2] = (uint32_t)-rest; } }
    if (rest < 0) rest = 0; else if (rest > (int32_t)(33 * us / 12)) rest = (int32_t)(33 * us / 12);       /* a DMA finito restano al piu' FIFO e registro */
    busy_until = now + (uint32_t)rest + n * us / 12;
}
#define CREDIT ((int32_t)(tx_limit - tx_sent))

static void on_frame(uint8_t t, const uint8_t *p, uint16_t n, void *ctx)
{
    (void)ctx;
    last_valid_ms = to_ms_since_boot(get_absolute_time());
    if (t == T_CREDIT) {
        if (!dma_mode) { dma_mode = 1; tx_sent = tx_limit = 0; }    /* il CDJ riceve a DMA (es. dopo un riavvio dell'RP) */
        if (n >= 8) {
            uint32_t lim = rd32be(p), tot = rd32be(p + 4);
            if ((int32_t)(tx_sent - tx_limit) >= 0 && last_valid_ms - last_tx_ms >= 40 && tx_sent != tot) { link_resync++; tx_sent = tot; }
            if ((int32_t)(tx_sent - tot) < 0) { link_resync++; tx_sent = tot; }   /* 2.66t115: ricevuti piu' dei mandati = conteggi sfasati: credito in eccesso, blocchi persi a ogni cambio di buffer */
            tx_limit = lim;
        } else if (n >= 4) tx_limit = tx_sent + rd32be(p);
        return;
    }
    if (t == T_HB && !dma_mode && div_cur != 16) { dma_mode = 1; tx_sent = tx_limit = 0; }
    if (t == T_BAUDACK) { baud_ack = n ? p[0] : 0xFF; return; }
    app_frame(t, p, n);
}

void link_poll(void)
{
    if (txch >= 0 && dma_channel_is_busy(txch)) last_tx_ms = to_ms_since_boot(get_absolute_time());
    int k = 0;
    while (rxq_t != rxq_h && k++ < 4096) {
        uint8_t b = rxq[rxq_t];
        rxq_t = (rxq_t + 1) % RXQ;
        proto_rx_byte(&rx, b, on_frame, NULL);
    }
    link_rx_ok = rx.ok; link_rx_bad = rx.bad;
    /* nessun frame valido da 2,5 s: il CDJ potrebbe essere rimasto a 1,8432 Mbaud (RP riavviato) o a 115200 */
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (autobaud && !in_tx && now - last_valid_ms > 2500 && now - last_try_ms > 2500) {
        last_try_ms = now;
        tx_wait(); uart_tx_wait_blocking(UART_ID);
        div_cur = div_cur == 16 ? 1 : 16; dma_mode = 0; tx_sent = tx_limit = 0;
        uart_set_baudrate(UART_ID, 1843200u / div_cur);
        proto_rx_init(&rx);
    }
}

void link_drain(void)
{
    uint32_t t = (uint32_t)time_us_32();
    do link_poll(); while (txch >= 0 && dma_channel_is_busy(txch));
    spare_us += (uint32_t)time_us_32() - t;
}

uint32_t link_wait_ms, link_wait_n;
static uint32_t tx_bytes, tx_pcm;                           /* byte messi in linea: tutti e solo PCM */
uint32_t g_link_wait_ms(void) { return link_wait_ms; }
uint32_t link_tx_bytes(int pcm) { return pcm ? tx_pcm : tx_bytes; }
/* linea ferma con credito disponibile (diagnostica): chiamata dal ciclo principale, fuori dagli invii */
static uint32_t idle_us, idle_nodata_us;
void link_idle_sample(int nodata)
{
    static uint32_t last;
    uint32_t now = (uint32_t)time_us_32(), from = (int32_t)(busy_until - last) > 0 ? busy_until : last;
    last = now;
    if (!dma_mode || txch < 0 || dma_channel_is_busy(txch) || CREDIT <= 0 || (int32_t)(now - from) <= 0 || now - from > 100000) return;
    idle_us += now - from; if (nodata) idle_nodata_us += now - from;
}
uint32_t link_idle_ms(int nodata) { return (nodata ? idle_nodata_us : idle_us) / 1000; }
static int dma_write(const uint8_t *b, uint32_t len)
{
    in_tx++;
    while (len) {
        uint32_t t0 = to_ms_since_boot(get_absolute_time());
        if (CREDIT <= 0) link_wait_n++;
        while (CREDIT <= 0) {
            link_poll();
            if (to_ms_since_boot(get_absolute_time()) - t0 > 600) { link_wait_ms += 600; in_tx--; return 0; }
        }
        link_wait_ms += to_ms_since_boot(get_absolute_time()) - t0;
        uint32_t m = (uint32_t)CREDIT < len ? (uint32_t)CREDIT : len;
        tx_sent += m;
        tx_start(b, m);
        last_tx_ms = to_ms_since_boot(get_absolute_time());
        b += m; len -= m;
        if (len) link_poll();
    }
    in_tx--;
    return 1;
}
static void dma_pad(void)
{
    static const uint8_t z[256] = { 0 };
    while (CREDIT > 0) { uint32_t m = CREDIT > 256 ? 256 : (uint32_t)CREDIT; tx_sent += m; tx_start(z, m); }
}

void link_send(uint8_t type, const uint8_t *p, uint16_t n)
{
    static uint8_t buf[2][6 + PROTO_MAXLEN];                  /* due buffer: uno esce a DMA mentre si prepara l'altro */
    static uint8_t which;
    if (in_tx) return;                                        /* mai dentro un altro invio (risposte da link_poll) */
    uint8_t *b = buf[which]; which ^= 1;
    /* b e' libero: dopo il suo frame e' partito l'altro, e tx_start parte solo a DMA fermo. Si prepara mentre l'altro esce: aspettando qui, la linea restava ferma ~0,5 ms a blocco */
    uint32_t t = (uint32_t)time_us_32();
    full = (type == T_PCM || type == T_PCMZ) && dma_mode && CREDIT > 0 && txch >= 0 && dma_channel_is_busy(txch);
    size_t k = proto_build(b, type, p, n);
    if (full) gap[3] += (uint32_t)time_us_32() - t;
    link_tx_frames++;
    tx_bytes += (uint32_t)k; if (type == T_PCM || type == T_PCMZ) tx_pcm += (uint32_t)k;
    if (dma_mode) { dma_write(b, (uint32_t)k); return; }
    if (div_cur != 16 || nopace) { tx_start(b, (uint32_t)k); tx_wait(); return; }
    in_tx++;
    for (size_t i = 0; i < k; i++) { uart_putc_raw(UART_ID, b[i]); uart_tx_wait_blocking(UART_ID); busy_wait_us(TX_GAP_US); }
    in_tx--;
}

int link_set_speed(uint8_t div, uint8_t dma)
{
    if (div == div_cur && dma == dma_mode) return 1;
    baud_ack = 0;
    for (int k = 0; k < 3 && baud_ack != div; k++) {
        uint8_t q[2] = { div, dma };
        link_send(T_BAUD, q, 2);
        if (dma_mode) { dma_pad(); tx_wait(); }               /* blocco completato: il CDJ cambia solo a DONE */
        uint32_t t0 = to_ms_since_boot(get_absolute_time());
        while (baud_ack != div && to_ms_since_boot(get_absolute_time()) - t0 < 400) {
            link_poll();
            if (dma_mode && CREDIT > 0) dma_pad();           /* CREDIT ripetuto (byte persi): si completa il blocco */
        }
    }
    if (baud_ack != div) return 0;
    tx_wait(); uart_tx_wait_blocking(UART_ID);
    tx_sent = tx_limit = 0;
    dma_mode = dma;
    sleep_ms(5);                                              /* l'RP cambia per primo; il CDJ 30 ms dopo l'ACK */
    div_cur = div;
    uart_set_baudrate(UART_ID, 1843200u / div);
    proto_rx_init(&rx);
    uint32_t t0 = to_ms_since_boot(get_absolute_time());
    while (to_ms_since_boot(get_absolute_time()) - t0 < 80) link_poll();   /* primo CREDIT */
    last_valid_ms = to_ms_since_boot(get_absolute_time());
    return 1;
}

uint8_t  link_div(void) { return div_cur; }
uint8_t  link_dma(void) { return dma_mode; }
uint32_t link_credit(void) { return dma_mode ? (CREDIT > 0 ? (uint32_t)CREDIT : 0) : 0xFFFFFFFFu; }
void link_peek(uint32_t addr, uint8_t n) { uint8_t q[5]; q[0] = addr >> 24; q[1] = addr >> 16; q[2] = addr >> 8; q[3] = addr; q[4] = n; link_send(T_PEEK, q, 5); }
void link_stats(char *out, int max)
{
    snprintf(out, (size_t)max, "baud %lu %s, frame ok %lu errati %lu, inviati %lu, persi in rx %lu, riallineamenti %lu, credito %ld, attese credito %lu (%lu ms)",
             (unsigned long)(1843200u / div_cur), dma_mode ? "DMA" : "interrupt", (unsigned long)link_rx_ok, (unsigned long)link_rx_bad,
             (unsigned long)link_tx_frames, (unsigned long)link_lost, (unsigned long)link_resync, (long)CREDIT, (unsigned long)link_wait_n, (unsigned long)link_wait_ms);
}

void link_init(void)
{
    uart_init(UART_ID, 115200);
    gpio_set_function(PIN_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_RX, GPIO_FUNC_UART);
    uart_set_hw_flow(UART_ID, false, false);
    uart_set_format(UART_ID, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(UART_ID, true);
    irq_set_exclusive_handler(UART0_IRQ, uart_irq);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irq_enables(UART_ID, true, false);
    proto_rx_init(&rx);
    last_valid_ms = last_try_ms = to_ms_since_boot(get_absolute_time());
}
