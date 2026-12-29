/* main_rp.c - RP2350 (Waveshare RP2350-USB-A): clock, due core, console USB-C, chiavetta su USB-A (PIO-USB).
 * Core 0: console, collegamento CN106, interfaccia, DSP, PCM verso il CDJ.
 * Core 1: host USB (PIO), FatFs, libreria, rekordbox, decodifica. */
#include <stdio.h>
#include <stdarg.h>
#include <malloc.h>
#include <unistd.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/sync.h"
#include "hardware/structs/pads_bank0.h"
#include "tusb.h"
#include "pio_usb.h"
#include "pio_usb_ll.h"
#include "ff.h"
#include "diskio.h"
#include "common.h"
#include "decoder.h"
#include "engine.h"
#include "link.h"
#include "app.h"
#include "led.h"
#include <malloc.h>
#include <unistd.h>
#include "midi.h"
#include "cdj_update.h"

#define PIN_USB_DP 12              /* USB-A: D+ GPIO12, D- GPIO13 (resistori serie 27 ohm) */
#define SYS_KHZ    192000          /* multiplo di 12 MHz per il PIO-USB (divisore 4); 144 non regge il FLAC in tempo reale, 240 (2.37) dava errori USB */

uint32_t plat_ms(void) { return to_ms_since_boot(get_absolute_time()); }
uint32_t plat_us(void) { return time_us_32(); }

/* ---------------- console: anello tra i core, svuotato dal core 0 su CDC ---------------- */
static char     con_buf[8192];
static volatile uint32_t con_h, con_t;
static spin_lock_t *con_lock;
void plog(const char *fmt, ...)
{
    char tmp[256];
    va_list a; va_start(a, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, a);
    va_end(a);
    if (n <= 0) return;
    if (n > (int)sizeof tmp - 1) n = sizeof tmp - 1;
    uint32_t s = spin_lock_blocking(con_lock);
    for (int i = 0; i < n; i++) {
        if (tmp[i] == '\n') { if (con_h - con_t < sizeof con_buf) con_buf[con_h++ % sizeof con_buf] = '\r'; }
        if (con_h - con_t < sizeof con_buf) con_buf[con_h++ % sizeof con_buf] = tmp[i];
    }
    spin_unlock(con_lock, s);
}
void plat_console_flush(void)
{
    if (!tud_cdc_connected()) { con_t = con_h; return; }
    while (con_t != con_h) {
        uint32_t room = tud_cdc_write_available();
        if (!room) break;
        uint32_t t = con_t % sizeof con_buf, n = con_h - con_t;
        if (n > sizeof con_buf - t) n = sizeof con_buf - t;
        if (n > room) n = room;
        tud_cdc_write(con_buf + t, n);
        con_t += n;
    }
    tud_cdc_write_flush();
}

/* ---------------- chiavetta: MSC host e disco per FatFs (solo core 1) ---------------- */
static volatile uint8_t msc_addr, msc_lun, msc_new, msc_gone;
volatile uint8_t usb_ejected;                             /* 2.66t94: chiavetta espulsa col tasto EJECT (library.c) */
static uint32_t t_probe, t_read;                         /* ultima sonda, ultima lettura */
static volatile uint8_t io_busy, io_ok, io_sync, res_n;   /* res_n: risposte col residuo diverso da 0, 255 = ne e' arrivata una giusta */
static uint32_t io_tag; static volatile uint32_t io_desync;
/* diagnostica USB-A */
static volatile uint32_t c1_loops;
volatile uint8_t c1_where; volatile uint32_t io_timeouts, io_errors, fault_core = 0xFF, fault_pc;
static volatile uint8_t  c1_up, n_conn, n_mount, n_msc;
static volatile uint32_t c1_ok; static uint8_t c1_bad;         /* ms dell'ultimo avanzamento del core 1 (c1_watch); comandi falliti da allora */
static void c1_alive(void) { c1_ok = plat_ms(); MEMBAR(); }    /* un giro del ciclo, inizio e fine di un comando alla chiavetta */
static void c1_io(int ok) { if (ok) c1_bad = 0; else if (c1_bad < 8) c1_bad++; if (c1_bad < 8) c1_alive(); }   /* un ciclo che continua a fallire non e' avanzare */
void tuh_mount_cb(uint8_t a)
{
    uint16_t v = 0, p = 0; tuh_vid_pid_get(a, &v, &p); n_mount++;
    watchdog_hw->scratch[0] = 0;                              /* enumerazione riuscita: azzera i riavvii di recupero */
    plog("USB-A: dispositivo %04x:%04x enumerato (indirizzo %u)\n", v, p, a);
}
void tuh_umount_cb(uint8_t a) { plog("USB-A: dispositivo %u scollegato\n", a); }
void usb_a_diag(void)
{
    root_port_t *r = PIO_USB_ROOT_PORT(0);
    uint32_t l0 = c1_loops; sleep_ms(20); uint32_t l1 = c1_loops;
    plog("USB-A: core1 %s (%lu giri in 20 ms), host %s, linee D+ %u D- %u, collegato %u (%s), collegamenti %u, enumerati %u, MSC %u, clock %lu MHz\n",
         c1_up ? (l1 != l0 ? "attivo" : "BLOCCATO") : "non partito", (unsigned long)(l1 - l0), r->initialized ? "pronto" : "non pronto",
         gpio_get(PIN_USB_DP), gpio_get(PIN_USB_DP + 1), r->connected, r->connected ? (r->is_fullspeed ? "full speed" : "low speed") : "-",
         n_conn, n_mount, n_msc, (unsigned long)(clock_get_hz(clk_sys) / 1000000));
    extern volatile uint32_t pio_usb_seek_cycles, pio_usb_seek_tries, pio_usb_seek_rx; extern volatile uint8_t pio_usb_seek_pid;
    plog("USB-A: ricerca a porta vuota: %lu reset, %lu richieste, %lu risposte, ultimo PID %02x\n", (unsigned long)pio_usb_seek_cycles,
         (unsigned long)pio_usb_seek_tries, (unsigned long)pio_usb_seek_rx, pio_usb_seek_pid);
    static const char *W[] = { "?", "tuh_task", "giro", "comandi/decodifica", "lettura USB", "scansione", "MP3 sfondo" };
    plog("USB-A: core1 in %s, letture %lu KB in %lu ms, decodifica (letture comprese) %lu ms per %lu frame, timeout %lu, errori %lu, sfasamenti %lu%s\n", W[c1_where < 7 ? c1_where : 0],
         (unsigned long)(g_lib.rd_bytes / 1024), (unsigned long)(g_lib.rd_us / 1000), (unsigned long)(g_lib.dec_us / 1000), (unsigned long)g_lib.dec_frames,
         (unsigned long)io_timeouts, (unsigned long)io_errors, (unsigned long)io_desync,
         fault_core != 0xFF ? " - CRASH" : "");
    plog("  ricerche nel file %lu, ultima %lu ms, massima %lu ms\n", (unsigned long)g_seek_n, (unsigned long)g_seek_ms, (unsigned long)g_seek_max);
    if (fault_core != 0xFF) plog("  hard fault sul core %lu, pc %08lx\n", (unsigned long)fault_core, (unsigned long)fault_pc);
    { struct mallinfo mi = mallinfo(); extern char __HeapLimit; char *top = (char *)sbrk(0);
      plog("  heap: usato %lu, libero dentro %lu, mai toccato %lu byte\n", (unsigned long)mi.uordblks, (unsigned long)mi.fordblks, (unsigned long)(&__HeapLimit - top)); }
    for (uint8_t a = 1; a <= CFG_TUH_DEVICE_MAX + CFG_TUH_HUB; a++)
        if (tuh_mounted(a)) { uint16_t v = 0, p = 0; tuh_vid_pid_get(a, &v, &p); plog("  indirizzo %u: %04x:%04x%s\n", a, v, p, tuh_msc_mounted(a) ? " (memoria di massa)" : ""); }
}
void tuh_msc_mount_cb(uint8_t dev_addr) { n_msc++; if (!msc_addr) { msc_addr = dev_addr; msc_lun = 0; msc_new = 1; res_n = 0; } }
void tuh_msc_umount_cb(uint8_t dev_addr) { if (dev_addr == msc_addr) { msc_addr = 0; msc_gone = 1; } }
static bool io_done(uint8_t dev_addr, tuh_msc_complete_data_t const *d)
{
    (void)dev_addr;
    if (!io_busy || (uint32_t)d->user_arg != io_tag) return true;   /* comando gia' abbandonato */
    io_sync = d->csw->signature == MSC_CSW_SIGNATURE && d->csw->tag == io_tag;
    int ok = io_sync && d->csw->status == 0;
    if (ok && !d->csw->data_residue) res_n = 255;
    else if (ok && (res_n == 255 || ++res_n < 3)) ok = 0;      /* dati incompleti. Certe chiavette danno sempre un residuo a caso: se le prime 3 risposte l'hanno, non si guarda */
    else if (ok) res_n = 3;
    io_ok = (uint8_t)ok; c1_io(ok); io_busy = 0; return true;
}
/* 2.66t129: TinyUSB da' lo stesso numero (tag) a ogni comando e non guarda ne' l'esito dei trasferimenti ne' la firma della risposta. Persa la risposta di
 * una scrittura, la lettura dopo riceveva quella al posto dei dati e passava per buona: FatFs ci segnava la voce del file e riscriveva sulla cartella
 * HISTORY un settore rovinato. Qui ogni comando ha il suo numero e la risposta deve portarlo */
static bool io_cmd(uint8_t op, void *buff, uint32_t sector, uint16_t count)
{
    msc_cbw_t c = { .signature = MSC_CBW_SIGNATURE, .tag = ++io_tag, .total_bytes = count * tuh_msc_get_block_size(msc_addr, msc_lun),
                    .dir = op == SCSI_CMD_READ_10 ? TUSB_DIR_IN_MASK : TUSB_DIR_OUT, .lun = msc_lun, .cmd_len = sizeof(scsi_read10_t) };
    scsi_read10_t const r = { .cmd_code = op, .lba = tu_htonl(sector), .block_count = tu_htons(count) };   /* WRITE(10) ha gli stessi campi */
    memcpy(c.command, &r, sizeof r);
    if (c1_bad < 8) c1_alive();
    io_ok = 0; io_sync = 1; io_busy = 1;
    if (tuh_msc_scsi_command(msc_addr, &c, buff, io_done, io_tag)) return true;
    io_busy = 0; return false;
}
/* 2.66t97: la scheda ha una resistenza di pull-up sulla porta USB-A (R13): la linea sembra collegata anche vuota e l'host PIO
 * non vede ne' la rimozione ne' l'inserimento. Vale solo la risposta della chiavetta (pio_usb_host.c), qui il ritmo. */
bool pio_usb_host_probe(root_port_t *root);
void pio_usb_host_drop(root_port_t *root);
static void stick_probe(uint32_t every_ms)
{
    if (plat_ms() - t_probe < every_ms) return;
    t_probe = plat_ms();
    if (pio_usb_host_probe(PIO_USB_ROOT_PORT(0))) plog("USB-A: la chiavetta non risponde: tolta\n");
}
static DRESULT io_wait(void)
{
    uint32_t t0 = plat_ms();
    while (io_busy) {
        tuh_task();
        if (plat_ms() - t0 > 30) stick_probe(30);             /* TinyUSB non avvisa se il comando non riceve risposta: tolta? */
        if (!msc_addr) { c1_io(0); io_busy = 0; io_timeouts++; return RES_ERROR; }
        if (plat_ms() - t0 > 3000) { c1_io(0); io_busy = io_ok = io_sync = 0; io_timeouts++; }   /* il trasferimento e' ancora aperto: scriverebbe piu' tardi in un buffer riusato */
    }
    if (!io_ok) io_errors++;
    if (!io_sync) {                                            /* comandi e risposte sfasati: i dati in arrivo non sono piu' affidabili. Si ricomincia dal collegamento */
        io_desync++; plog("USB-A: risposta fuori posto, la chiavetta si ricollega\n");
        pio_usb_host_drop(PIO_USB_ROOT_PORT(0));
        for (uint32_t t = plat_ms(); msc_addr && plat_ms() - t < 500; ) tuh_task();
    }
    return io_ok ? RES_OK : RES_ERROR;
}
DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return msc_addr ? 0 : STA_NOINIT; }
DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return msc_addr ? 0 : STA_NOINIT; }
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv;
    if (!msc_addr) return RES_NOTRDY;
    uint32_t t0 = plat_us(); uint8_t w = c1_where; c1_where = 4;
    DRESULT r = RES_ERROR;
    for (int tries = 0; tries < 4 && r != RES_OK && msc_addr; tries++) {   /* errore o timeout del trasferimento: si ritenta */
        if (tries) { stick_probe(0); uint32_t tw = plat_ms(); while (plat_ms() - tw < 30) tuh_task(); if (!msc_addr) break; }   /* pausa prima di ritentare */
        if (!io_cmd(SCSI_CMD_READ_10, buff, (uint32_t)sector, (uint16_t)count)) { r = RES_ERROR; tuh_task(); continue; }
        r = io_wait();
    }
    g_lib.rd_bytes += count * tuh_msc_get_block_size(msc_addr, msc_lun);
    g_lib.rd_us += plat_us() - t0; t_read = plat_ms();
    c1_where = w;
    return r;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv;
    if (!msc_addr) return RES_NOTRDY;
    if (!io_cmd(SCSI_CMD_WRITE_10, (void *)buff, (uint32_t)sector, (uint16_t)count)) return RES_ERROR;
    return io_wait();
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv;
    if (!msc_addr) return RES_NOTRDY;
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)buff = tuh_msc_get_block_count(msc_addr, msc_lun); return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = (WORD)tuh_msc_get_block_size(msc_addr, msc_lun); return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    }
    return RES_PARERR;
}
DWORD get_fattime(void) { return ((DWORD)(2026 - 1980) << 25) | (1 << 21) | (1 << 16); }

static uint8_t c1_again;                                       /* rilanciato da c1_watch */
/* Memoria presa. La prima malloc avvia l'heap e i suoi byte di allineamento contano come presi: misurata prima, sembrerebbe persa al rilancio */
static size_t __noinline heap_used(void) { void *volatile p = malloc(16); free(p); return mallinfo().uordblks; }
static void core1_main(void)
{
    static size_t heap0;
    uint32_t t_off = plat_ms(); int out = c1_again && usb_ejected;   /* espulsa: resta fuori finche' non viene tolta */
    if (c1_again) { msc_addr = msc_new = msc_gone = io_busy = 0; core1_unmounted(); if (heap_used() > heap0) plat_reboot(); }   /* era in mezzo a un'apertura: memoria persa */
    else heap0 = heap_used();
    pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
    cfg.pin_dp = PIN_USB_DP;
    tuh_configure(BOARD_TUH_RHPORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &cfg);
    tuh_init(BOARD_TUH_RHPORT);
    c1_up = 1;
    plog("USB-A: host avviato (PIO, D+ GP%u, D- GP%u, %lu MHz)\n", PIN_USB_DP, PIN_USB_DP + 1, (unsigned long)(clock_get_hz(clk_sys) / 1000000));
    root_port_t *rp = PIO_USB_ROOT_PORT(0);
    uint8_t was = 0, mounted0 = 0, n_retry = 0; uint32_t t_conn = 0, t_err = 0;
    for (;;) {
        c1_where = 1;
        tuh_task();
        c1_where = 2;
        c1_loops++; c1_bad = 0; c1_alive();
        if (rp->connected != was) {
            was = rp->connected;
            if (was) { n_conn++; t_conn = plat_ms(); if (t_conn - t_off > 3000) out = 0; mounted0 = n_mount; extern volatile uint16_t pio_usb_seek_ack_ms;
                       plog("USB-A: la chiavetta risponde (%u ms dall'ultimo reset)\n", pio_usb_seek_ack_ms); }
            else { t_off = plat_ms(); plog("USB-A: collegamento fisico perso\n"); }
        }
        /* risponde ma non si enumera: all'accensione (l'host PIO a volte resta bloccato) riavvio dell'RP, al massimo 2 di fila;
         * dopo si ricomincia dal collegamento, senza riavviare */
        if (was && n_mount == mounted0 && plat_ms() - t_conn > 4000) {
            if (n_mount || watchdog_hw->scratch[0] >= 2) { pio_usb_host_drop(rp); continue; }
            watchdog_hw->scratch[0]++;
            plog("USB-A: enumerazione bloccata, riavvio %lu\n", (unsigned long)watchdog_hw->scratch[0]);
            sleep_ms(50); watchdog_reboot(0, 0, 0); for (;;) {}
        }
        if (msc_gone) { msc_gone = 0; usb_ejected = 0; out = 0; core1_unmounted(); plog("chiavetta tolta\n"); }
        if (msc_addr && (usb_ejected || plat_ms() - t_read > 1000)) stick_probe(usb_ejected ? 300 : 500);   /* nessuna lettura in corso */
        if (msc_new && msc_addr && out) msc_new = 0;
        if (msc_new && msc_addr) {
            msc_new = 0;
            plog("chiavetta: %lu blocchi da %lu byte\n", (unsigned long)tuh_msc_get_block_count(msc_addr, 0), (unsigned long)tuh_msc_get_block_size(msc_addr, 0));
            usb_ejected = 0; core1_mounted(); n_retry = 0; t_err = 0;
        }
        if (g_lib.mount == MNT_ERROR && msc_addr && n_retry < 3) {   /* errore di lettura: nuovo montaggio dopo 1 s */
            if (!t_err) t_err = plat_ms();
            else if (plat_ms() - t_err > 1000) { n_retry++; t_err = 0; plog("chiavetta: errore, nuovo montaggio %u\n", n_retry); core1_unmounted(); core1_mounted(); }
        }
        core1_poll();
    }
}

void isr_hardfault(void)                                     /* registra il crash (core e pc) e si ferma: core 0 continua se e' il core 1 */
{
    uint32_t *sp; __asm volatile ("mrs %0, msp" : "=r"(sp));
    fault_core = get_core_num(); fault_pc = sp[6];
    for (;;) __asm volatile ("wfi");
}

void plat_midi_send(const uint8_t *m3)
{
    if (!tud_midi_mounted()) return;
    uint8_t p[4] = { (uint8_t)(m3[0] >> 4), m3[0], m3[1], m3[2] };      /* USB-MIDI event packet, cavo 0 */
    if (tud_midi_n_packet_write(0, p)) {} /* se il buffer e' pieno il messaggio si perde */
}
static void midi_poll(void)
{
    uint8_t p[4];
    while (tud_midi_available() && tud_midi_packet_read(p)) { }   /* 2.66t128: i messaggi dal PC non premono piu' i tasti del lettore */
}

/* Il core 1 e' vivo se avanza, non se il disco risulta montato: fermo, ALIVE direbbe tutto bene e la chiavetta rimessa non si vedrebbe piu'. Lo guarda il
 * core 0. I frame USB si contano nell'interrupt del core 1, ogni ms: fermi da 0,5 s vuol dire interrupt bloccato o hard fault. Altrimenti 5 s senza un
 * giro del ciclo ne' un comando alla chiavetta: uno dura al massimo 3 s, l'enumerazione aspetta 0,5 s.
 * Fermo = si rilancia e la chiavetta vale come tolta: BUFFER e ripresa sono quelli di sempre. Se si ferma ancora entro 10 s riparte tutto l'RP.
 * Mai durante l'aggiornamento del CDJ */
void pio_usb_host_teardown(void);
static void c1_launch(void)
{
    static uint32_t stack[16384 / 4];                          /* FatFs, dr_flac e percorsi lunghi: 16 KB */
    c1_up = 0; c1_ok = plat_ms();
    multicore_launch_core1_with_stack(core1_main, stack, sizeof stack);
}
static void __noinline c1_restart(void)
{
    extern mutex_t __mutex_array_start[], __mutex_array_end[];
    uint32_t irq = save_and_disable_interrupts();
    multicore_reset_core1();
    for (uint i = 0; i < NUM_SPIN_LOCKS; i++) spin_unlock_unsafe(spin_lock_instance(i));   /* presi dal core 1: il core 0 qui non ne ha */
    restore_interrupts(irq);
    for (mutex_t *m = __mutex_array_start; m < __mutex_array_end; m++) if (m->owner == 1) plat_reboot();   /* fermo dentro malloc */
    tuh_deinit(BOARD_TUH_RHPORT); pio_usb_host_teardown();
    c1_again = 1; c1_launch();
}
static void __noinline c1_watch(void)                       /* funzioni a se: le prova core1_fermo.py */
{
    static uint32_t frame, t_frame, t_last; static uint8_t n;
    uint32_t ok = c1_ok, f = pio_usb_host_get_frame_number(); MEMBAR(); uint32_t now = plat_ms();   /* l'ora per ultima */
    if (f != frame || !c1_up) { frame = f; t_frame = now; }
    if ((now - t_frame < 500 && now - ok < 5000) || cdju_active()) return;
    plog("USB-A: core 1 fermo (%s, %lu ms, dove %u%s), si rilancia\n", now - t_frame < 500 ? "ciclo" : "interrupt", (unsigned long)(now - ok), c1_where, fault_core == 1 ? ", CRASH" : "");
    if (n && now - t_last < 10000) plat_reboot();
    n = 1; t_last = now; c1_restart(); t_frame = plat_ms();
}

int main(void)
{
    set_sys_clock_khz(SYS_KHZ, true);
    con_lock = spin_lock_init(spin_lock_claim_unused(true));
    engine_init();
    app_init();
    link_init();
    led_init();
    tud_init(BOARD_TUD_RHPORT);
    multicore_reset_core1();
    c1_launch();
    plog("RP CDJ-200U v%s - CN106 + chiavetta USB-A + console USB-C. '?' per i comandi\n", FW_VERSION_STR);
    for (;;) {
        tud_task();
        while (tud_cdc_available()) { int c = tud_cdc_read_char(); if (c >= 0) app_console(c); }
        midi_poll();
        led_set(app_led(plat_ms()));
        link_poll();
        c1_watch();
        app_poll();
        extern void vd_poll(void); extern uint32_t pump_us_max;
        { uint32_t t = plat_us(); vd_poll(); t = plat_us() - t; if (t > pump_us_max) pump_us_max = t; }
        plat_console_flush();
    }
}

#include "pico/bootrom.h"
void plat_reboot(void) { sleep_ms(20); watchdog_reboot(0, 0, 0); for (;;) {} }
void plat_bootsel(void) { sleep_ms(100); reset_usb_boot(0, 0); }
