"""The CDJ-200 main board: make() builds it, start() boots the firmware, go() runs it for a number of ticks."""
from core import *
from periph import *
def load_hex(path):
    import cdjhex
    return bytes(cdjhex.to_image(cdjhex.read_hex(path)))
def flash_ready(c):
    """Flash "pronta" (RY/BY# = 0x800000b3 bit 5): il firmware scrive le impostazioni e il registro degli errori (0x300017bc -> 0x30001174) e aspetta
    questo bit in 0x300011a2; a 0 la CPU resta li' per sempre. I comandi di sblocco vanno nella memoria semplice a 0x554 e 0xaaa: a fine parola si
    rimette l'immagine. Cancellazioni e tempi della flash non sono simulati."""
    c.gpio.force[1] |= 0x20; c.gpio.ext[1] |= 0x20; c.flash_words = 0
    def done(uc, a, s, u):
        c.flash_words += 1
        for o in (0x554, 0xaaa): uc.mem_write(o, bytes(c.img[o:o + 2]))
    c.uc.hook_add(UC_HOOK_CODE, done, begin=0x300011b0, end=0x300011b0)
def make(img):
    if isinstance(img, str): img = load_hex(img)
    c=CDJ(img)
    c.rd_handlers[0x80000180]=lambda a,s:0x80000000
    c.q=QSPI(c); c.u0=UART(c,MB+0x1c0,'panel'); c.u1=UART(c,MB+0x200,'cn106')
    c.gpio = GPIO(c)
    c.gpio.ext[1] |= 0x80                       # 0x800000b3 bit 7: display pronto
    flash_ready(c)
    # DSP56367: dopo il secondo programma caricato via QSPI segnala "pronto" (GPIO0 bit 2 = 0x80000003 bit 2)
    def dsp_loaded(uc,a,s_,u,c=c): c.gpio.ext[0] |= 4
    c.uc.hook_add(UC_HOOK_CODE, dsp_loaded, begin=0x3004626c, end=0x3004626c)
    def dsp_running(uc,a,s_,u,c=c): c.gpio.ext[0] &= ~4          # dopo l'avvio: linea di richiesta libera
    c.uc.hook_add(UC_HOOK_CODE, dsp_running, begin=0x300462c0, end=0x300462c0)
    c.panel=Panel(c,c.u0)
    c.tray=Tray(c); c.sled=Sled(c); c.gpi=GPI(c); c.spindle=Spindle(c,c.gpi)
    c.adc=ADC(c)
    c.devices += [UARTDev(c.u0,'u0'), UARTDev(c.u1,'u1'), c.panel, Timer1(c), c.adc, c.tray, c.sled, c.spindle, c.gpi]
    c.on_tick=[c.panel.tick]
    return c
def start(c):
    c.uc.reg_write(UC_M68K_REG_SR,0x2700)
    c.uc.emu_start(0x1c,0x3005325c,count=50000000)   # fino al primo idle del sistema operativo
    return c.pc==0x3005325c

def go(c, ticks, **kw):
    def ot(c):
        for f in c.on_tick: f(c)
    return run(c, ticks, on_tick=ot, **kw)
def press(c, b, mask, hold=30, after=60):
    c.panel.keys[b] |= mask; r=go(c, hold); c.panel.keys[b] &= ~mask; r2=go(c, after); return r or r2

def attach_disc(c, disc=None):
    """Collega il servo virtuale e il disco: va chiamato prima di start()."""
    from servo import ServoBus, VServo, Scor, Disc
    sv = VServo(disc); c.servo = sv; c.sbus = ServoBus(c, sv)
    from periph import AudioDMA, OutDMA, DSPReq
    c.adma = AudioDMA(c); c.odma = OutDMA(c); c.dspreq = DSPReq(c, c.gpi, c.odma); c.devices += [c.odma, c.dspreq]
    c.scor = Scor(c, c.gpi, sv, dma=c.adma); c.devices.append(c.scor)
    # ricerca lunga: il firmware la affida al servo (registri b4/e2, salto con conteggio tracce).
    # Qui il pickup va direttamente poco prima del bersaglio; il firmware rifinisce coi salti singoli.
    def long_seek(uc, a, sz, ud): sv.teleport('long')
    c.uc.hook_add(UC_HOOK_CODE, long_seek, begin=0x3000a8ec, end=0x3000a8ec)   # file 0xaf08
    return sv
