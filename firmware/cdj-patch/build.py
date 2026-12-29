#!/usr/bin/env python3
"""Costruisce CDJ_200 patch fase 1 + aggiornamento USB (build 2): assembla, applica gli hook, ricalcola le checksum, scrive l'HEX."""
import os, struct
from cfasm import assemble
import cdjpatch, cdjhex

HERE = os.path.dirname(os.path.abspath(__file__))
SRC_HEX = os.path.join(HERE, 'original', 'CDJ_200.HEX')      # firmware 1.40 originale, non incluso
OUT_HEX = os.path.join(HERE, 'CDJ_200_patch.HEX')
FLASH_AT = 0x6ED00            # subito dopo l'header COPY_INFORMATION (0x6EC90..0x6ECD0)
R = 0x307F0000                # variabili in SDRAM (sopra la BSS che finisce a 0x3078DA90)
RCODE = R + 0x4000            # codice in SDRAM
# build 213 VINYL: limite alto della velocita' del DSP. 0 = 1,2x come l'originale (P:0x9C = 09999A); 1 = 2,0x (P:0x9C = 100000).
VHI = int(os.environ.get('VHI', '0'))

def crctab():
    t = []
    for i in range(256):
        c = i << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
        t.append(c)
    return t
def crc16(b, c=0xffff):
    for x in b:
        c ^= x << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
    return c

SYMS = dict(
    USR=0x40000204, UCR=0x40000208, URB=0x4000020C, UTB=0x4000020C, UIMR=0x40000214,
    RXST=R+0x00, RXTYPE=R+0x04, RXLEN=R+0x08, RXIDX=R+0x0C, RXCRC=R+0x10, RXCRCLO=R+0x14,
    TXH=R+0x18, TXT=R+0x1C, ACKED=R+0x20, MODE=R+0x24, USB=R+0x28, HELLOCNT=R+0x2C,
    MIDITO=1500, INJ=R+0x30, INJMS=R+0x34, MASK=R+0x38, STCNT=R+0x3C, PREV=R+0x40, LAST=R+0x50,
    MS=R+0x60, FROK=R+0x64, FRBAD=R+0x68, MAGIC=R+0x6C, FRUNK=R+0x70, TXDROP=R+0x74,
    TXFR=R+0x78, RXERR=R+0x7C,
    STBUF=R+0x80, STLAST=R+0xC0, HBUF=R+0xF0, RXBUF=R+0x100, TXBUF=R+0x1000,
    TXMASK=0x1FFF, MAXLEN=2400, MAGICV=0x52503130,   # 'RP10'
    HELLOPER=1000, KEEPALIVE=5000, INJHOLD=100, STMIN=10, STMAX=20, STLEN=37,
    PROTO=1, BUILDLO = 244, BUILDHI=0, HELLO0=200, BOOTMS=3000,
    TER0=0x40000151, DSPSET=R+0x3400, DSPCLR=R+0x3450, DSPON=R+0x3500, DSPMS=R+0x3504, WFON=R+0x3510, WFMS=R+0x3514, WFCNT=R+0x3518, WFCOL=R+0x3540, OSNEST=0x3005d5cc, PNLISR=0x30020564, PNLU=0x400001d4, PNLTX=0x3005d934,
    TXTON=R+0xB00, ARMST=R+0xB04, ARMT=R+0xB08, ARMWIN=R+0xB0C, UPDGO=R+0xB10, ERASED=R+0xB14,
    UMS=R+0xB18, FLASHID=R+0xB1C, IDST=R+0xB20, USIZE=R+0xB24, UCRC=R+0xB28, UHP=R+0xB2C,
    RXLAST=R+0xB80, SAFEST=R+0xB84, ALIVEOK=R+0xB88, USBPRES=R+0xB8C, SAFETXT=R+0xB90, SAFEPA=R+0xB9C,
    SAFEWHY=R+0xBA0, SAFEBUF=R+0xBC0, SAFETO=350, PAUSEFILL=30, SAFEHI=250,
    RINGWR=0x3005da68, RINGRD=0x3005da74, RINGAV=0x3005da2a, RINGLEN=2400, PLST=0x3005d81c,
    BPMOFF=R+0xBE0, BPMST=R+0xC00, BPMVAL=R+0xC04, BPMTRK=R+0xC08, BPMT0=R+0xC0C, BPMX=R+0xC10, BPMY=R+0xC14, BPMPEND=5000,
    CUEN=R+0xC40, CUETRK=R+0xC44, CUESEL=R+0xC48, CUEMODE=R+0xC4C, CUEOP=R+0xC50, CUET=R+0xC54, CUETM=R+0xC58,
    CUEAC=R+0xC5C, CUETOC=R+0xC60, CUEFIX=R+0xC64, CUEPH=R+0xC68, RAWK=R+0xC6C, PRVK=R+0xC70, CHIDE=R+0xC74,
    CPASS=R+0xC78, CSTT=R+0xC7C, CPOS0=R+0xC80, CUEOTRK=R+0xC84, CREL=R+0xC88, CDOWN=R+0xC8C, CUEST=R+0xC90,
    CTOCM=R+0xC94, CUEACT=R+0xC98, CUELAST=R+0xC9C, CUEPOS=R+0xCA0, CUELEN=R+0xCE0,
    CUEAUTO=R+0xD20, CUEAFRC=R+0xD24, CUEAACS=R+0xD28, LPOUT=R+0xD2C, LPTRK=R+0xD30, LPON=R+0xD34, GRTRK=R+0xD38,
    GRREF=R+0xD3C, GRPER=R+0xD40, GRON=R+0xD44, BLPEND=R+0xD48, BLON=R+0xD4C, RAWK2=R+0xD50, PRVK2=R+0xD54,
    GRACT=R+0xD58, BLT0=R+0xD5C, CUE2X=R+0xD70, CPLAYQ=R+0xD74, CUEMB=R+0xD78, PZCM=0x307144b8, ZHUA=0x30715118, ZHLA=0x30715128, ZGOT=0x30713c2c, ZHX=0x30715130, JLRV=0x30714c04, JLSV=0x30714c20, LPRV=0x30714c04, LPRX=0x30714c08, LPRP=0x30714c0c, LPW2=0x30715f08, PZSP=0x3071469c, PFBUF=0x30718000, PFB3=0x305D1800, PFN=42, ZFMIN=12, RSBUF=0x30717400, ZHB=0x30717960, ZHS=0x30717964, ZHF=0x30717968, ZHW=0x3071796c, ZH7=0x30717970, ZH7F=0x30717974, ZH8=0x30717978, ZHA=0x3071797c, ZHO=0x30717980, ZHI=0x30717984, ZHT=0x30717988, ZHTRK=0x3071798c, ZHP=0x30717990, ZHVD=0x30717994, ZHSV=0x30717998, ZHBK=0x30717A00, ZHBF=0x30717C00, ZHMA=0x30715114, ZHK=150, ZSKC=0x30715110, ZSPF=0x30714570, ZSPS=0x30714574, ZHV=0x3071512c, ZSPN=0x30714578, ZSPI=0x3071457c, PZDEC=0x307134e8, ZXK=17, ZHM=0x30715114, ZHLS=0x30715a1c, ZHG=0x30715124, ZBYT=1000, ZVRM=1500, ZVRX=80, ZPLN=26, ZXB=0x3078AD80, ZBGAP=128, ZBKM=300, ZBCUT=12, ZBMAX=160, ZBTM=300, ZBNOK=20, ZHKEY=60, ZHGMAX=1200, PZMP=0x30714bf0, ZSPB=0x30786400, ZSPK=8, ZPMIN=40, CNEAR=200, CRETRY=250, LPCOMP=1, BLMIN=2, BLCOMP=1, CMD=R+0xD60, CMS=R+0xD64, CBL=R+0xD68, CUEDRAW=R+0xD6C, RINGP=R+0xD80, RINGD=R+0xD84, RINGA=R+0xD88, RINGMD=R+0xD8C, RINGMK=R+0xD90, RINGCFG=R+0xD94, RINGEND=R+0xD98, RINGPH=R+0xD9C, RINGORD=R+0xDA0, BMOK=R+0xDB0, BMP0=R+0xDB4, BMPC=R+0xDB8, BMT0=R+0xDBC, CPLAYGO=R+0xDC0, RSOFT=R+0xDC4, WIDE=R+0xDC8, ATEMPO=R+0xDCC, Z2SRC=R+0xDD0, Z2OK=R+0xDD4, ZSP=R+0xDD8, Z2ORG=0x30713400, PZLH=0x30713E04, PZVF=0x30713E2E, PZLP=0x30714306, PZRF=0x307143d2, Z2MAX=0x2C00, VMAXSPD=(0x0FFFFF if VHI else 0x099999), VLOSPD=0x066667, ZTA=0x30716000, ZTB=0x30716940, BAUDNEW=R+0xE80, BAUDT=R+0xE84, BAUDCUR=R+0xE88, DMANEW=R+0xE8C, RXDMA=R+0xE90, DMARD=R+0xE94, DMAW=R+0xE98, DMAQ=R+0xE9C, CREDB=R+0xEA0, DMAWP=R+0xEA4, DMAST=R+0xEA8, DBGB=R+0xEAC, CREDT=R+0xEB0, VECON=R+0xEB4, HBT=R+0xEB8, HBB=R+0xEC0, CRB=R+0xEE0, VECSAV=R+0xF00, CHUNK=R+0xF40, RXBASE=R+0xF44, CRLIM=R+0xF48, CRTOT=R+0xF4C, LASTMV=R+0xF50, PRBON=R+0xEB0, PRBREQ=R+0xEB4, PRBMODE=R+0xEB8, PRBT=R+0xEBC, PRBREP=R+0xEC0, PRBBUF=0x307F8000, RBUF=0x307C0000, RBUFN=0x7000, RBUFV=0x70007000, UARTRB=0x4000020C, UBG1=0x40000218, UBG2=0x4000021C, PEEKB=R+0xE00, BMLEAD=225, RINGLP=R+0xDA8, RINGPHA=R+0xDAC, RTURN=75000, RSEG=15000, RHALF=7500, RLAST2=2250, RLAST1=1125, RPERS=1000, RPERF=300, CUEMAX=16, CTAP=120, CBLINK=200, CBLINKH=100, CGAP=60,
    VDON=R+0x3800, VINIT=R+0x3804, VNT=R+0x3808, VLEAD=R+0x380C, VL=R+0x3810, VDUE=R+0x3814, VACC=R+0x3818, VWSEQ=R+0x381C, VRSEQ=R+0x3820, VPEND=R+0x3824, VWAIT=R+0x3828, VWLBA=R+0x382C, VPD=R+0x3830, VPB=R+0x3834, VPH=R+0x3838, VSEEKL=R+0x383C, VSEEKT=R+0x3840, VRT=R+0x3844, VFRM=R+0x3848, VBCR=R+0x384C, VT0=R+0x3850, VLWR=R+0x3854, VPN=R+0x3858, VJMP=R+0x385C, VPS=R+0x3860, VWS=R+0x386C, VSKIP=R+0x3864, VSKF=R+0x3868, VPAUSE=R+0x3870, VHOLD=R+0x3874, VLBAT=0x30713000, VRD=R+0x3878, VRB=R+0x387C, VCPAU=R+0x3880, VCSEEK=R+0x3884, VCHIT=R+0x3888, VCRP=R+0x388C, VCWAIT=R+0x3890, VCPOLL=R+0x3894, VCNEAR=R+0x3898, VNEAR=R+0x389C, VWT0=R+0x38A0, VMIX=R+0x38A4, VOLDL=R+0x38A8, VMREC=R+0x38B0, VLFT=R+0x38AC, DKBUSY=R+0x38F0, VPT=R+0x38F4, DKBUD=R+0x38F8, RBCUR=R+0x38FC, RBPRS=R+0xF54, RBUF2=0x30790000,
    VST=R+0x3900, VQ=R+0x3B00, FXP=R+0x3B30, FXH=R+0x3B34, FXN=R+0x3B38, FXT=R+0x3B3C, VPAY=R+0x3B20, STG=0x30680000, ZT0=0x30714C00, ZT1=0x30715540,
    USTAT=R+0xB30, TXTBUF=R+0xB40, CRCT=R+0x3000, UPSTK=R+0x3F00,
    BANK=0x80000, BANKSZ=0x7C000, UPDTO=30000, PRGLIM=0x40000, ERSLIM=0x08000000,
    ARMWIN0=3000, ARMHOLD=2000, ARMLIFE=60000, UPDDLY=300,
)

def build():
    src = open(os.path.join(HERE, 'patch2.asm'), encoding='utf-8').read()
    tab = crctab()
    src = src.replace('CRCTAB', '\n'.join('            dc.w ' + ','.join('$%04x' % v for v in tab[i:i+16]) for i in range(0, 256, 16)).lstrip())
    blob, lab = assemble(src, RCODE, SYMS)
    assert RCODE + len(blob) < R + 0xD000, hex(len(blob))   # pila del firmware da 0x30800000 in giu' (SSP del vettore 0): 12 KB liberi, la pila ne usa al massimo 368 byte (misurati); il minimo toccato e' 0x307FF800, variabile dell'avvio
    blob += bytes((-len(blob)) % 4)
    doppi = sorted(k for k in lab if k in SYMS and lab[k] != SYMS[k]); assert not doppi, 'etichette di patch2.asm che coprono un simbolo di pcmz.asm: %s' % doppi   # 25/12: ZTA copriva la tabella del decompressore
    blob2, lab2 = assemble(open(os.path.join(HERE, 'pcmz.asm'), encoding='utf-8').read(), SYMS['Z2ORG'], {**SYMS, **lab})
    assert [lab2[k] for k in ('ZRV', 'ZSV')] == [SYMS[k] for k in ('JLRV', 'JLSV')]
    assert len(blob2) <= SYMS['Z2MAX'] and SYMS['Z2ORG'] + SYMS['Z2MAX'] <= SYMS['ZTA'], hex(len(blob2))
    assert [lab2[k] - SYMS['Z2ORG'] for k in ('z2_org', 'ZOK')] == [0, 16]
    assert lab2['ZHM'] == SYMS['ZHMA']
    assert [lab2[k] for k in ('ZRV', 'ZRX', 'ZRP', 'rs_w2')] == [SYMS[k] for k in ('LPRV', 'LPRX', 'LPRP', 'LPW2')]
    assert lab2['ZHL'] == SYMS['ZHLA'], hex(lab2['ZHL'])
    assert lab2['zh_lost'] == SYMS['ZHLS'], hex(lab2['zh_lost'])
    assert lab2['ZHU'] == SYMS['ZHUA'], hex(lab2['ZHU'])
    assert lab2['pz_lh'] == SYMS['PZLH'], hex(lab2['pz_lh'])
    assert lab2['pz_vf'] == SYMS['PZVF'], hex(lab2['pz_vf'])
    assert lab2['pz_lp'] == SYMS['PZLP'], 'PZLP ' + hex(lab2['pz_lp'])
    assert lab2['pz_rf'] == SYMS['PZRF'], 'PZRF ' + hex(lab2['pz_rf'])
    assert lab2['pz_cm'] == SYMS['PZCM'], 'PZCM=%s,' % hex(lab2['pz_cm'])
    assert lab2['pz_sp'] == SYMS['PZSP'], 'PZSP=%s,' % hex(lab2['pz_sp'])
    assert lab2['pz_mp'] == SYMS['PZMP'], 'PZMP=%s,' % hex(lab2['pz_mp'])
    print('zona 2:', hex(len(blob2)), 'di', hex(SYMS['Z2MAX']))
    blob2 += bytes((-len(blob2)) % 4)
    stub_src = f"""
pcopy:      lea -16(sp),sp
            movem.l d0-d1/a0-a1,(sp)
            lea {R},a0
            move.l #$1000,d0
pc1:        clr.l (a0)+
            subq.l #1,d0
            bne pc1
            lea blob(pc),a0
            lea {RCODE},a1
            move.l #{len(blob)//4},d0
pc2:        move.l (a0)+,d1
            move.l d1,(a1)+
            subq.l #1,d0
            bne pc2
            lea 0(a0),a0            ; a0 e' gia' alla fine del blob; stessa lunghezza. blob+len(pc) non arriva oltre 32 KB (build 238)
            move.l a0,Z2SRC
            move.l #HELLO0,d0
            move.l d0,HELLOCNT
            move.l #MAGICV,d0
            move.l d0,MAGIC
            move.l #$81000000,d0
            movec d0,cacr
            movem.l (sp),d0-d1/a0-a1
            lea 16(sp),sp
            jmp {lab['pb_go']}
            even
            dc.w 0
blob:
"""
    # movec non e' nell'assemblatore: lo inserisco a mano
    stub_src = stub_src.replace('movec d0,cacr', 'dc.w $4e7b,$0002')
    stub, slab = assemble(stub_src, FLASH_AT, SYMS)
    while (FLASH_AT + len(stub)) % 4: stub += b'\x00'
    stub, slab = assemble(stub_src.replace('blob:', ''.join('dc.w 0\n' for _ in range(0))+'blob:'), FLASH_AT, SYMS)
    pad = (-(FLASH_AT + len(stub))) % 4
    if pad:
        stub, slab = assemble(stub_src.replace('blob:', 'dc.w 0\nblob:'), FLASH_AT, SYMS)
    assert slab['blob'] == FLASH_AT + len(stub) and slab['blob'] % 4 == 0
    img, ptr = cdjpatch.load(SRC_HEX)
    h = cdjpatch.parse_header(img, ptr)
    end = FLASH_AT + len(stub) + len(blob) + len(blob2)
    assert end < 0x80000
    assert len(blob) % 4 == 0 and slab['blob'] + len(blob) == end - len(blob2)     # lo stub lascia in Z2SRC la fine della copia = inizio della seconda zona
    img.extend(b'\xff' * (end - len(img)))
    assert all(b == 0xff for b in img[0x6ECD0:FLASH_AT])
    img[FLASH_AT:FLASH_AT + len(stub)] = stub
    img[FLASH_AT + len(stub):end] = blob + blob2
    def put(off, old, new):
        assert bytes(img[off:off+len(old)]) == old, (hex(off), bytes(img[off:off+len(old)]).hex())
        img[off:off+len(new)] = new
    jsr = lambda a: b'\x4e\xb9' + struct.pack('>I', a)
    # shim nel vecchio ISR ASCII (morto): sceglie il banco della flash come il boot (0x328)
    SHIM_RT, SHIM_OFF = 0x30009EF4, 0xA510
    shim, _ = assemble(f'''
shim:       suba.l a0,a0
            move.l $80018,d0
            cmp.l #-1,d0
            beq sh1
            move.l d0,a0
            adda.l #$80000,a0
            move.l (a0),d0
            cmp.l #$434f5059,d0
            bne sh0
            move.l 4(a0),d0
            cmp.l #$5f494e46,d0
            bne sh0
            move.l 8(a0),d0
            cmp.l #$4f524d41,d0
            bne sh0
            move.l 12(a0),d0
            cmp.l #$54494f4e,d0
            bne sh0
            lea $80000,a0
            bra sh1
sh0:        suba.l a0,a0
sh1:        adda.l #{FLASH_AT},a0
            jmp (a0)
''', SHIM_RT, SYMS)
    assert len(shim) <= 0xA2, len(shim)
    put(SHIM_OFF, bytes(img[SHIM_OFF:SHIM_OFF + 6]), shim)
    put(0x0DA4, jsr(0x30052AC0), jsr(SHIM_RT))                              # avvio: shim -> stub -> RTOS
    put(0x1560, struct.pack('>I', 0x30009EF4), struct.pack('>I', lab['isr']))  # ISR CN106
    put(0x7356, b'\x72\x30', b'\x72\x10')                                  # 38400 -> 115200 baud
    put(0x20CAC, b'\x42\x39\x30\x05\xd9\x37', jsr(lab['phook']))          # hook pannello
    put(0x33C9C, bytes.fromhex('4a00670000fc'), b'\x4e\xb9' + struct.pack('>I', lab['zb_lk']))   # build 238: CUE da fermo con un legame nella storia (0x30033680)
    put(0x33BA6, bytes.fromhex('202efff0b0aefff8'), b'\x4e\xb9' + struct.pack('>I', lab['zb_l2']) + b'\x4e\x71')   # build 238: limite 60 (0x3003358A)
    put(0x1E3AE, bytes.fromhex('4a393005d9cf'), b'\x4e\xb9' + struct.pack('>I', lab['zb_pl']))   # build 238: PLAY nel loop corto di un hot cue (0x3001DD92)
    put(0x1D092, bytes.fromhex('30393005da34'), b'\x4e\xb9' + struct.pack('>I', lab['zb_p3']))   # build 238: PLAY nei primi 24 settori di un hot cue (0x3001CA76)
    put(0x3A24A, bytes.fromhex('700ad0b93005dac4'), b'\x4e\xb9' + struct.pack('>I', lab['zb_cu']) + b'\x4e\x71')   # build 238: seguito del cue collegato appena i settori doppi sono scritti (0x30039C2E)
    put(0x38D40, bytes.fromhex('b8806f4eb6856d4a'), b'\x4e\xb9' + struct.pack('>I', lab['cue_mem']) + b'\x6f\x4a')   # build 233: memoria del CUE senza storia davanti (0x30038724)
    put(0x14074, bytes.fromhex('700010393005d81c'), b'\x4e\xb9' + struct.pack('>I', lab['zb_gm']) + b'\x4e\x71')   # build 241: GOTRK nel giro degli stati (0x30013A58)
    put(0x5D64, bytes.fromhex('4e5600002f07'), b'\x4e\xf9' + struct.pack('>I', lab['vpoll_hook']))   # drive virtuale: polling del servo
    jmp = lambda a: b'\x4e\xf9' + struct.pack('>I', a)
    put(0x45516, bytes.fromhex('4eb93000f708'), jsr(lab['tol_hook']))     # tolleranza del controllo in riproduzione (0x30044EFA)
    put(0x2618, bytes.fromhex('4e5600007050'), jmp(lab['vq_hook']))        # drive virtuale: lettura Q seriale (0x30001FFC)
    put(0xA118, bytes.fromhex('4e56fff04fef'), jmp(lab['v9a_hook']))       # drive virtuale: 0x30009AFC
    put(0x5420, bytes.fromhex('4e5600002f07'), jmp(lab['vcmd_hook']))      # drive virtuale: comando al servo (0x30004E04)
    put(0xEEDE, bytes.fromhex('103980000003'), jmp(lab['vsy_hook']))       # drive virtuale: attesa di ISR_SYNC (0x3000E8C2)
    put(0xCECC, bytes.fromhex('c0b94000030c'), jsr(lab['vbcr_hook']))      # drive virtuale: BCR ombra del DMA0 (0x3000C8B0)
    put(0x2D2C6, b'\x52\xb9\x30\x05\xdb\x3c', jsr(lab['tick']))           # hook 1 ms
    put(0x2CA08, bytes.fromhex('23c0305d1740'), jsr(lab['zt_vk']))         # build 190: velocita' al DSP, senza MT (0x3002C3EC)
    put(0x2CA18, bytes.fromhex('23c0305d1740'), jsr(lab['zt_vk']))         # build 190: velocita' al DSP, con MT (0x3002C3FC)
    assert bytes(img[0x2A25C:0x2A262]) == b'\x61\x00' + bytes(img[0x2A25E:0x2A260]) + b'\x42\xa7', bytes(img[0x2A25C:0x2A262]).hex()
    put(0x2A25C, b'\x61\x00' + bytes(img[0x2A25E:0x2A260]) + b'\x42\xa7', jsr(lab['txt_hook']))
    put(0x2A28C, bytes.fromhex('4e5600004feffff4'), b'\x4e\xf9' + struct.pack('>I', lab['bpm_hook']) + b'\x4e\x71')   # BPM: correzione col tempo
    put(0x2A8CC, bytes.fromhex('4e5600004feffff4'), b'\x4e\xf9' + struct.pack('>I', lab['bpm_lock8cc']) + b'\x4e\x71')   # BPM rekordbox: blocco dell'analisi di fabbrica
    put(0x1509C, bytes.fromhex('4e56fff84feffff0'), b'\x4e\xf9' + struct.pack('>I', lab['drv_hook']) + b'\x4e\x71')      # multicue: frame search con passo dato
    put(0x21BAC, bytes.fromhex('6100fdc642393005d935'), b'\x4e\xb9' + struct.pack('>I', lab['cpy_hook']) + b'\x4e\x71\x4e\x71')   # multicue: barra nel buffer di trasmissione
    # build 213 VINYL: programma del DSP56367 (blocco 2 a 0x30046368, P:0 a img 0x4698A). Il controllo della velocita'
    # senza MASTER TEMPO (P:0x183-0x186) accetta solo Y:$0F < v < Y:$0E, caricati da P:0x9D/P:0x9C all'avvio.
    # Y:$0F: 066666 (0,8x) -> FFFFFF: accetta da 0. Vale dopo la riaccensione del CDJ.
    # build 214: tolta (con la 213 il DSP non consumava piu' l'anello: audio fermo, contatore a 0). Da studiare.
    if os.environ.get('VDSP') == '1':
        put(0x46B61, bytes.fromhex('066666'), bytes.fromhex('ffffff'))
        if VHI: put(0x46B5E, bytes.fromhex('09999a'), bytes.fromhex('100000'))
    # build 218 VINYL sotto 0,8x senza toccare i limiti (215 = glitch: docs/Glitch USB - cause e regole): parola marcata
    # $6vvvA5 (v12 = velocita' x 4096) riconosciuta in P:0x64-0x6E (vettori ESAI_1, non abilitati: IPRP = 0x87); P:0x186
    # jge $1BF -> jge $064: le parole fuori finestra non marcate tornano a $1BF (scarto) come in origine.
    put(0x321EE, bytes.fromhex('700030393005da2a724bb280'), jsr(lab2['pz_th']) + b'\x4e\x71' * 3)   # build 220: scorta per partire dopo un salto (0x30031BD2)
    put(0x4382C, bytes.fromhex('423930679853'), jsr(lab2['rv_isr']))         # build 232: scratch all'indietro, ISR del DSP (0x30043210)
    put(0x329AA, bytes.fromhex('2f393005dab0'), jsr(lab2['rv_pau']))         # build 232: punto esatto della pausa, per lo scratch da fermo (0x3003238E)
    put(0x3557A, bytes.fromhex('700030393005da2a'), jsr(lab['pc_on']) + b'\x4e\x71')     # build 241: in play l'uscita spenta si riaccende appena c'e' scorta (0x30034F5E)
    put(0x3BCAA, jsr(0x300438E8), jsr(lab2['rv_wd']))                        # build 232: blocco di riserva del task del lettore (0x3003B68E)
    assert all(lab2[k] == SYMS[k] for k in ('ZSKC', 'ZSPS', 'ZSPF', 'ZHV', 'ZGOT', 'ZSPN', 'ZSPI', 'ZHM', 'ZHG', 'ZHX')) and lab2['pz_dec'] == SYMS['PZDEC']
    assert SYMS['PFB3'] + 74 * 2352 <= 0x305FC6CA and SYMS['ZSPB'] + SYMS['ZSPK'] * 2352 <= SYMS['ZXB'] and SYMS['ZXB'] + 3 * 2352 <= 0x3078C9C8
    assert SYMS['ZHSV'] + 64 <= SYMS['ZHBK'] and SYMS['ZHBK'] + 512 <= SYMS['ZHBF'] and SYMS['ZHBF'] + 512 <= SYMS['PFBUF']
    assert lab2['ZRV'] % 4 == 0, hex(lab2['ZRV'])
    put(0x46E1C, bytes.fromhex('0e11bf'), bytes.fromhex('0e1064'))
    put(0x46AB6, bytes(33), bytes.fromhex('0140c63000ff' '0140c52000a5' '0e21bf' '200041' '0140c60fff00' '200023' '218400' '0c0187'))
    put(0x2C26C, bytes(105), bytes.fromhex('07c62f087e008421087e08fd4a52980ad5c4756a07460c845c08c675cc6208ceb9891408ca5294b808c6318c7e07461e8c62023ab5ab88087d294a5208421e8c620fd6b5ad6a087eb5ad6a074a4e108609d6b38c6207c62f084203a21c820e04d6b7ad5208ca9e8c7c'))   # cirillico: 21 maiuscole nei posti vuoti del font (0x3002B9D0 + 5 x codice), codici 0x80-0x94
    cdjpatch.fixup(img, ptr)
    ok, _ = cdjpatch.verify(img, ptr)
    assert ok
    cdjhex.write_hex(img, OUT_HEX)
    cdjhex.write_hex(img, OUT_HEX[:-4] + '_rp.HEX', rec=32)   # copia per l'uf2 dell'RP: record da 32 byte, ~14% piu' corta
    open(OUT_HEX[:-4] + '.map', 'w').write(''.join('%s %08x\n' % (k, v) for k, v in sorted({**lab, **lab2}.items(), key=lambda x: x[1])))
    return img, lab, slab, len(stub), len(blob)

if __name__ == '__main__':
    img, lab, slab, ns, nb = build()
    print('stub %d byte @%x, codice %d byte -> RAM %x' % (ns, FLASH_AT, nb, RCODE))
    for k in ('isr', 'phook', 'tick', 'send_frame', 'dispatch', 'upd_main', 'updmark', 'code_end'): print(' ', k, hex(lab[k]))
    print('scritto', OUT_HEX)
