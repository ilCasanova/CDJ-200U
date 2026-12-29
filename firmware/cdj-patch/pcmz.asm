; ---------------------------------------------------------------------
; Build 187: blocchi compressi senza perdita (T_PCMZ 0xA2, formato in rp2/fw/src/pcmz.h) e via veloce della ricezione.
; Secondo blocco di codice: sta in flash dopo il codice principale e viene copiato a Z2ORG (BSS libera del firmware,
; azzerata all'avvio) da z_rdy al primo uso. Le entrate hanno indirizzi fissi (le chiamano gli hook del codice principale).
; ---------------------------------------------------------------------
z2_org:     bra pz_hook                 ; Z2ORG+0:  d_pcm, al posto di lea RXBUF+6,a0
            bra pz_lnp                  ; Z2ORG+4 (build 224: pz_lnp, prima pz_len): d_pcm, al posto di move.l RXLEN,d0
            bra pz_typ                  ; Z2ORG+8:  dispatch, al posto di move.l RXTYPE,d0
            bra fp_try                  ; Z2ORG+12: dma_tick, al posto di move.l DMARD,d0
ZOK:        dc.l 0                      ; Z2ORG+16: blocchi compressi decodificati
ZBAD:       dc.l 0                      ; Z2ORG+20: blocchi compressi non validi (lunghezza diversa: silenzio)
FPN:        dc.l 0                      ; Z2ORG+24: frame passati dalla via veloce
FPBAD:      dc.l 0                      ; Z2ORG+28: CRC sbagliato nella via veloce (il frame passa al parser byte per byte)
            bra pz_k5b                  ; Z2ORG+32 (build 210: pz_k5b, prima pz_k5): vcm_k5c, al posto di addq.l #1,VCSEEK (build 188)
            bra pz_k1b                  ; Z2ORG+36: vcm_k1, al posto di addq.l #1,VCSEEK (build 209: pz_k1b, prima pz_k1)
            bra zsd_n                   ; Z2ORG+40 (build 224: zsd_n, prima pz_sd): vcm_s, al posto di sub.l #24,d1
            bra pz_jq                   ; Z2ORG+44: vm_poll, al posto di tst.l VJMP
            bra pz_vab                  ; Z2ORG+48 (build 210: pz_vab, prima pz_va): vp_a, al posto di move.l VINIT,d0
            bra rv_un                   ; Z2ORG+52 (build 231: rv_un, 223: pz_cq, 216: pz_unj, prima pz_un): dispatch, tipo sconosciuto, al posto di addq.l #1,FRUNK (build 190)
            bra zv_vk                   ; Z2ORG+56 (build 213 VINYL: zv_vk, prima pz_vk): velocita' al DSP (0x3002C3EC/C3FC), al posto di move.l d0,$305d1740 (build 190)
            bra zh_0                    ; Z2ORG+60 (build 233: zh_0, poi zsv_0) (build 224: zsv_0, 216: pz_vpj, prima pz_vp): vpoll_hook, al posto di tst.l VDON (build 202): ritorna coi flag di tst.l VDON
ZJT0:       dc.l 0                      ; ora del salto
ZLEN:       dc.l 0
ZMODE:      dc.l 0
ZORD:       dc.l 0
ZPN:        dc.l 0
ZTYP:       dc.l 0
zpsz:       dc.l 74,73,74,73,74,73,74,73

; dispatch: tipo 0xA2 trattato come 0xA0 (d_pcm)
pz_typ:     move.l RXTYPE,d0
            cmp.l #$a2,d0
            bne pt_x
            move.l #$a0,d0
pt_x:       rts

; d_pcm: lunghezza da controllare; per 0xA2 (almeno 1 byte di flusso) vale come blocco grezzo
pz_len:     move.l RXLEN,d0
            move.l RXTYPE,d1
            cmp.l #$a2,d1
            bne pl_x
            cmp.l #7,d0
            blt pl_x
            move.l #2358,d0
pl_x:       rts

; d_pcm: a1 = slot. Grezzo: a0 = RXBUF+6 e la copia di d_pcm prosegue. Compresso: decodifica nello slot e salta la
; copia (16 byte: move.l #1176,d2 / move.w / move.w / subq / bne)
pz_hook:    lea RXBUF+6,a0
            move.l RXTYPE,d0
            cmp.l #$a2,d0
            beq ph_z
            rts
ph_z:       move.l RXLEN,d0
            subq.l #6,d0
            bsr pz_dec
            move.l (sp),d0
            add.l #16,d0
            move.l d0,(sp)
            rts

; ---------------------------------------------------------------------
; pz_dec: a0 = flusso, d0 = byte del flusso, a1 = slot (588 x L,R int16 big-endian). Registri conservati.
; Lettura: 32 bit da a0 + p/8 spostati di p&7 = almeno 25 bit validi (q + 1 + k <= 25 per costruzione).
; ---------------------------------------------------------------------
pz_dec:     lea -52(sp),sp
            movem.l d0-d7/a0-a4,(sp)
            move.l d0,ZLEN
            moveq #0,d5                 ; p = bit letti
            moveq #2,d1
            bsr zgb
            move.l d0,ZMODE
            lea ZTA,a2
            bsr zch
            tst.l d0
            bne zd_bad
            lea ZTB,a2
            bsr zch
            tst.l d0
            bne zd_bad
            move.l d5,d0                ; tutti i byte usati, non uno di piu'
            addq.l #7,d0
            lsr.l #3,d0
            cmp.l ZLEN,d0
            bne zd_bad
            move.l 36(sp),a1            ; a1 salvato (dopo d0-d7 e a0)
            lea ZTA,a2
            lea ZTB,a3
            move.l #588,d4
            move.l ZMODE,d3
            cmp.l #1,d3
            beq zs1
            cmp.l #2,d3
            beq zs2
            cmp.l #3,d3
            beq zs3
zs0:        move.l (a2)+,d0             ; L, R
            move.w d0,(a1)+
            move.l (a3)+,d0
            move.w d0,(a1)+
            subq.l #1,d4
            bne zs0
            bra zd_ok
zs1:        move.l (a2)+,d0             ; L, S: R = L - S
            move.w d0,(a1)+
            sub.l (a3)+,d0
            move.w d0,(a1)+
            subq.l #1,d4
            bne zs1
            bra zd_ok
zs2:        move.l (a2)+,d1             ; R, S: L = R + S
            move.l (a3)+,d0
            add.l d1,d0
            move.w d0,(a1)+
            move.w d1,(a1)+
            subq.l #1,d4
            bne zs2
            bra zd_ok
zs3:        move.l (a2)+,d0             ; M, S: m = 2M | (S & 1), L = (m + S) >> 1, R = (m - S) >> 1
            add.l d0,d0
            move.l (a3)+,d1
            moveq #1,d2
            and.l d1,d2
            or.l d2,d0
            move.l d0,d2
            add.l d1,d2
            asr.l #1,d2
            move.w d2,(a1)+
            sub.l d1,d0
            asr.l #1,d0
            move.w d0,(a1)+
            subq.l #1,d4
            bne zs3
zd_ok:      addq.l #1,ZOK
            bra zd_x
zd_bad:     addq.l #1,ZBAD              ; non deve succedere (CRC giusto): silenzio invece di rumore
            move.l 36(sp),a1
            move.l #588,d4
            moveq #0,d0
zd_z:       move.l d0,(a1)+
            subq.l #1,d4
            bne zd_z
zd_x:       movem.l (sp),d0-d7/a0-a4
            lea 52(sp),sp
            rts

; d1 = n (1..25) -> d0 = n bit senza segno; p += n. Usa d2, d6.
zgb:        move.l d5,d2
            lsr.l #3,d2
            move.l 0(a0,d2),d6
            moveq #7,d2
            and.l d5,d2
            lsl.l d2,d6
            add.l d1,d5
            moveq #32,d2
            sub.l d1,d2
            lsr.l d2,d6
            move.l d6,d0
            rts

; zch: un canale in a2 (588 int32). d0 = 0 ok, -1 non valido.
zch:        moveq #2,d1
            bsr zgb
            move.l d0,d4                ; ordine del predittore
            cmp.l #3,d4
            beq zc_bad
            move.l d4,ZORD
            move.l a2,a3
            move.l d4,d3
zc_w:       tst.l d3                    ; campioni iniziali, 17 bit con segno
            beq zc_p
            move.l d5,d2
            lsr.l #3,d2
            move.l 0(a0,d2),d6
            moveq #7,d2
            and.l d5,d2
            lsl.l d2,d6
            moveq #15,d2
            asr.l d2,d6
            move.l d6,(a3)+
            add.l #17,d5
            subq.l #1,d3
            bra zc_w
zc_p:       lea zpsz,a4
            move.l (a4)+,d3
            sub.l d4,d3                 ; prima partizione senza i campioni iniziali
            moveq #8,d0
            move.l d0,ZPN
zc_pl:      moveq #5,d1
            bsr zgb                     ; k
            cmp.l #24,d0
            bhi zc_bad
            move.l d0,a1                ; k (a1 rimesso da pz_dec)
            moveq #32,d4
            sub.l d0,d4                 ; 32 - k
            moveq #1,d7
            lsl.l d0,d7                 ; 1 << k
            tst.l d3
            beq zc_nx
zc_rl:      move.l d5,d2                ; finestra di 32 bit dalla posizione p
            lsr.l #3,d2
            move.l 0(a0,d2),d6
            moveq #7,d2
            and.l d5,d2
            lsl.l d2,d6
            moveq #0,d0
            tst.l d6
            beq zc_bad                  ; nessun 1 nella finestra: flusso rovinato
            addq.l #1,d5                ; il bit 1 che chiude q
            tst.l d6
            bmi zc_r1
zc_r0:      add.l d7,d0                 ; ogni zero vale 1 << k
            addq.l #1,d5
            add.l d6,d6
            bpl zc_r0
zc_r1:      add.l d6,d6                 ; via il bit 1
            lsr.l d4,d6                 ; k bit bassi (k = 0: spostamento di 32 = 0)
            or.l d6,d0
            add.l a1,d5
            moveq #1,d1                 ; zigzag: r = (u >> 1) ^ -(u & 1)
            and.l d0,d1
            lsr.l #1,d0
            moveq #0,d2
            sub.l d1,d2
            eor.l d2,d0
            move.l d0,(a3)+
            subq.l #1,d3
            bne zc_rl
zc_nx:      subq.l #1,ZPN
            beq zc_pr
            move.l (a4)+,d3
            bra zc_pl
zc_pr:      move.l ZORD,d4              ; predittore: x[i] = r[i] (+ x[i-1]) (+ x[i-1] - x[i-2])
            move.l a2,a3
            move.l #588,d3
            sub.l d4,d3
            cmp.l #1,d4
            beq zc_o1
            cmp.l #2,d4
            beq zc_o2
            moveq #0,d0
            rts
zc_o1:      move.l (a3)+,d1
zo1:        move.l (a3),d0
            add.l d0,d1
            move.l d1,(a3)+
            subq.l #1,d3
            bne zo1
            moveq #0,d0
            rts
zc_o2:      move.l (a3)+,d2
            move.l (a3)+,d1
zo2:        move.l d1,d0
            add.l d0,d0
            sub.l d2,d0
            add.l (a3),d0
            move.l d1,d2
            move.l d0,d1
            move.l d0,(a3)+
            subq.l #1,d3
            bne zo2
            moveq #0,d0
            rts
zc_bad:     moveq #-1,d0
            rts

; ---------------------------------------------------------------------
; Via veloce (dma_tick, al posto di move.l DMARD,d0 in dk_lp): con il parser fermo all'inizio di un frame T_PCM o
; T_PCMZ gia' tutto nel buffer, CRC a tabella e copia in RXBUF in un ciclo stretto (~10 istruzioni a byte invece di ~45),
; poi dispatch come il parser; frame dopo frame finche' c'e' budget (DMAQ, contato in byte del frame).
; Frame non ancora arrivato tutto nel buffer del DMA: si aspetta il tick dopo (d0 = DMAW). Altrimenti (tipo diverso,
; CRC sbagliato, frame a cavallo dei due buffer) il frame passa al parser byte per byte. Ritorna d0 = DMARD.
; ---------------------------------------------------------------------
fp_try:     tst.l RXST
            bne fp_x
            lea -56(sp),sp
            movem.l d1-d7/a0-a6,(sp)
fp_lp:      tst.l DMAQ
            ble fp_r
            move.l DMARD,d0
            move.l DMAW,d1
            sub.l d0,d1                 ; byte disponibili
            ble fp_r
            move.l RBPRS,a0
            add.l d0,a0
            moveq #0,d0
            move.b (a0),d0
            cmp.l #$a5,d0
            bne fp_r
            cmp.l #4,d1
            blt fp_wt
            move.b 1(a0),d0
            cmp.l #$a2,d0
            beq fp_t
            cmp.l #$a0,d0
            bne fp_r
fp_t:       move.l d0,ZTYP
            moveq #0,d2
            move.b 3(a0),d2
            lsl.l #8,d2
            move.b 2(a0),d2             ; lunghezza
            cmp.l #MAXLEN,d2
            bhi fp_r
            move.l d2,d3
            addq.l #6,d3                ; frame intero: A5 tipo lun lun ... crc crc
            cmp.l d3,d1
            blt fp_wt
            lea crctab,a2
            lea 1(a0),a1
            move.l #$ffff,d0
            moveq #3,d4
fc_h:       moveq #0,d1
            move.b (a1)+,d1
            move.l d0,d6
            lsr.l #8,d6
            eor.l d1,d6
            and.l #$ff,d6
            add.l d6,d6
            move.w 0(a2,d6),d6
            lsl.l #8,d0
            eor.l d6,d0
            subq.l #1,d4
            bne fc_h
            lea RXBUF,a3
            move.l d2,d4
            beq fc_e
fc_p:       moveq #0,d1                 ; i bit alti di d0 non servono: si maschera alla fine
            move.b (a1)+,d1
            move.b d1,(a3)+
            move.l d0,d6
            lsr.l #8,d6
            eor.l d1,d6
            and.l #$ff,d6
            add.l d6,d6
            move.w 0(a2,d6),d6
            lsl.l #8,d0
            eor.l d6,d0
            subq.l #1,d4
            bne fc_p
fc_e:       and.l #$ffff,d0
            moveq #0,d1
            move.b 1(a1),d1
            lsl.l #8,d1
            move.b (a1),d1
            cmp.l d0,d1
            beq fc_ok
            addq.l #1,FPBAD
            bra fp_r
fc_ok:      move.l ZTYP,d0
            move.l d0,RXTYPE
            move.l d2,RXLEN
            addq.l #1,FROK
            addq.l #1,FPN
            move.l MS,d0
            move.l d0,RXLAST
            move.l DMARD,d0
            add.l d3,d0
            move.l d0,DMARD
            move.l DMAQ,d0
            sub.l d3,d0
            move.l d0,DMAQ
            jsr dispatch
            bra fp_lp
fp_wt:      move.l RBPRS,d0             ; il resto arriva in questo buffer: si aspetta
            cmp.l RBCUR,d0
            bne fp_r
            movem.l (sp),d1-d7/a0-a6
            lea 56(sp),sp
            move.l DMAW,d0
            rts
fp_r:       movem.l (sp),d1-d7/a0-a6
            lea 56(sp),sp
fp_x:       move.l DMARD,d0
            rts
z2_end:

; ---------------------------------------------------------------------
; Build 188: SEARCH con i frammenti. Il servo vero segnala "salto finito" (evento 7) dopo il salto, quando la testina
; legge; la VM lo segnalava al giro dopo, senza dati: il firmware chiedeva il salto seguente dopo 50-100 ms e i dati
; (ricerca nel file dell'RP) non arrivavano mai in tempo: si sentiva solo il primo frammento. Ora l'evento 7 parte
; quando arriva il primo blocco della posizione nuova (VWAIT a 0) o dopo 400 ms, e nei salti l'RP non manda i 24
; blocchi di storia prima del bersaglio.
; ---------------------------------------------------------------------
pz_k5:      addq.l #1,VCSEEK
            move.l d0,-(sp)
            moveq #1,d0
            move.l d0,ZAPX
            move.l MS,d0
            move.l d0,ZJT0
            move.l (sp)+,d0
            rts
pz_k1:      addq.l #1,VCSEEK
            clr.l ZAPX
            clr.l VJMP                  ; seek dopo un salto (rilascio del SEARCH): il salto e' superato
            rts
pz_sd:      tst.l ZAPX
            bne zsd_x
            sub.l #24,d1
zsd_x:       tst.l d1                    ; flag per il bge che segue
            rts
pz_jq:      tst.l VJMP                  ; Z = 1: niente evento 7 adesso
            beq zjq_r
            tst.l VWAIT
            bne zjq_d
            moveq #1,d0
            rts
zjq_d:       moveq #0,d0
zjq_r:       rts
; build 202: periodico del servo (task del servo). CD nel lettore all'ingresso in USB (ZEJ da SNAP): il firmware lo
; "toglie" subito (0x3005D823 = 0, 0x30012B04 e reset come all'uscita): si ferma e main va a 0, cosi' poi accetta il
; disco virtuale (prima restava sul CD e i TRACK del caricamento sceglievano le tracce del CD). Esce con tst.l VDON.
pz_vp:      tst.l ZCD                   ; build 206: uscita (CD!!) servita anche senza disco virtuale (VDON = 0: vm_poll
            beq zvp_e                   ; non gira e ZCD restava a 1; al rientro spegneva subito il disco USB)
            bsr zcd
            moveq #0,d0                 ; Z = 1: il servo continua col suo passo normale
            rts
zvp_e:      tst.l ZEJ
            beq zvp_t
            clr.l ZEJ
            moveq #0,d0                 ; build 203: pausa al lettore vero, comando (3,1,0,0,0) a 0x30014A80 (col CD "tolto"
            move.l d0,-(sp)             ; il lettore continuava a leggere). Build 204: la pausa vera (DSP) la da' l'RP con PLAY
                                        ; al rilascio di TEXT MODE, poi FRGT; niente anello vuoto qui (il DSP ripeteva l'ultimo
                                        ; frame)
            move.l d0,-(sp)
            move.l d0,-(sp)
            moveq #1,d0
            move.l d0,-(sp)
            moveq #3,d0
            move.l d0,-(sp)
            jsr $30014a80
            lea 20(sp),sp
            clr.b $3005d823
            jsr $30012b04
            jsr $3001b210
            jsr $3001b2ac
zvp_t:      tst.l ZMUTE                 ; build 205: muto (MUTE) finche' non si esce: senza disco virtuale (VDON) il DMA0
            beq zvp_v                   ; lo tiene spento qui (dopo lo fa vm_tick); anello a zero a pezzi
            tst.l VDON
            bne zvp_m
            bsr zeext
zvp_m:      tst.l ZMZ
            beq zvp_v
            bsr zmz64
zvp_v:      tst.l VDON
            rts
; build 202: anello del DSP vuoto (lettura = scrittura): l'audio gia' ricevuto (2-3 s) non si sente piu'. Build 203: dopo
; il reset dello stato (main 0), prima con main ancora in play il firmware mostrava ERROR per un istante.
zring:      move.l RINGWR,d0
            move.l d0,RINGRD
            rts
pz_va:      tst.l ZCD
            beq zva_g
            bsr zcd
            moveq #0,d0                 ; vm_poll esce subito (vp_out): niente vm_inject sopra lo stato del servo
            rts
zva_g:      move.l ZGOT,d0
            beq zva_0
            bsr zgo
zva_0:      tst.l VJMP
            beq zva_x
            tst.l VWAIT
            beq zva_go
            move.l MS,d0
            sub.l ZJT0,d0
            cmp.l #400,d0
            blt zva_x
zva_go:      clr.l VJMP
            moveq #7,d0
            lea $30006470,a0
            jsr vcall
            moveq #0,d0
            lea $3000f374,a0
            jsr vcall
zva_x:       move.l VINIT,d0
            rts

; build 189: mentre un salto del SEARCH aspetta i dati (VJMP e VWAIT) il servo vero non manda sottocodice: niente frame
; e il tempo passa (VDUE a 0), cosi' il firmware non conta letture a posizione ferma e non chiede subito il salto dopo.
; Z = 1 -> vf_no (nessun frame), altrimenti i flag di tst.l VDUE.
; GOTRK (0x99, build 190): traccia n (1..99) da caricare. Il tick la annota, vm_poll (contesto del task) la esegue.
pz_un:      cmp.l #$9f,d0
            beq zun_cd
            cmp.l #$9a,d0
            beq zv_un                   ; build 213 VINYL: VSPEED anche assoluto (zv_un in coda)
            cmp.l #$99,d0
            bne zun_x
            move.l RXLEN,d0
            beq zun_r
            jsr zb_gt                   ; build 238: moveq #0,d0 / move.b RXBUF,d0, e vale come TRACK col CUE tenuto
            nop
            move.l d0,ZGOT
zun_r:      rts
zun_x:      addq.l #1,FRUNK
            rts
; VSPEED (0x9A, build 190): u16 BE k = velocita' x 256 per la frenata/partenza VINYL (0 = normale)
zun_v:      move.l RXLEN,d0
            cmp.l #2,d0
            blt zun_r
            moveq #0,d0
            move.b RXBUF,d0
            lsl.l #8,d0
            move.b RXBUF+1,d0
            move.l ZVK,d1               ; da normale: il valore attuale e' quello del firmware
            bne zun_k
            move.l $305d1740,d1
            move.l d1,ZRAW
zun_k:      move.l d0,ZVK
            move.l ZRAW,d0
            bra zvk_ap                  ; scritto subito: il tick dopo il firmware lo manda al DSP (0x3002CBD6)
; CDOUT (0x9F, build 195): payload "CD!!". Uscita dal modo USB senza riavvio: la fa zcd in vm_poll (task).
zun_cd:     move.l RXLEN,d0
            cmp.l #4,d0
            blt zun_r
            move.l RXBUF,d0
            cmp.l #$534e4150,d0         ; "SNAP" (build 197): stato del lettore vero all'ingresso in USB
            beq zun_sn
            cmp.l #$544d4f44,d0         ; "TMOD" (build 200): display in TIME, mandato dall'RP dopo "CD MODE"
            beq zun_tm
            cmp.l #$46524754,d0         ; "FRGT" (build 204): CD da togliere, l'RP lo manda dopo la pausa (o subito se fermo)
            beq zun_fg
            cmp.l #$4d555445,d0         ; "MUTE" (build 205): audio del CD muto subito, l'RP lo manda dopo SNAP
            beq zun_mu
            cmp.l #$43442121,d0         ; "CD!!"
            bne zun_r
            moveq #1,d0
            move.l d0,ZCD
            rts
zun_tm:     jmp d_tmode
; MUTE (build 205, solo col CD a SNAP): DMA0 (FIFO del chip CD -> anello) senza richiesta esterna, come fa vm_tick in
; USB, e anello del DSP azzerato a pezzi da pz_vp (in pausa il firmware ripete il frame dall'anello: con zeri e' muto).
zun_mu:     move.l ZSD,d0
            beq zun_r
            moveq #1,d0
            move.l d0,ZMUTE
            move.l RINGRD,d0            ; si parte poco prima della lettura del DSP
            sub.l #16,d0
            bge zmu_a
            add.l #RINGLEN,d0
zmu_a:      bsr mul2352z
            add.l #$30065a28,d0
            move.l d0,ZMA
            move.l #RINGLEN,d0
            move.l d0,ZMZ
zeext:      move.l $40000308,d0
            and.l #$bfffffff,d0
            move.l d0,$40000308
            rts
; d0 = d0 x 2352 (settore -> byte), usa d1
mul2352z:   lsl.l #4,d0
            move.l d0,d1
            add.l d0,d0
            add.l d0,d1
            lsl.l #3,d0
            add.l d0,d1
            lsl.l #3,d0
            add.l d1,d0
            rts
; 64 settori dell'anello a zero da ZMA (con giro), ZMZ = settori rimasti. Usa d0-d1/a0-a1.
zmz64:      move.l ZMZ,d1
            moveq #64,d0
            cmp.l d0,d1
            ble zmz_a
            move.l d0,d1
zmz_a:      move.l ZMZ,d0
            sub.l d1,d0
            move.l d0,ZMZ
            move.l ZMA,a0
            moveq #0,d0
zmz_s:      lea 2352(a0),a1
zmz_l:      move.l d0,(a0)+
            move.l d0,(a0)+
            move.l d0,(a0)+
            move.l d0,(a0)+
            cmpa.l a1,a0
            blt zmz_l
            move.l #$30065a28+RINGLEN*2352,a1
            cmpa.l a1,a0
            blt zmz_n
            move.l #$30065a28,a0
zmz_n:      subq.l #1,d1
            bne zmz_s
            move.l a0,ZMA
            rts
zun_fg:     move.l ZSD,d0               ; solo se all'ingresso (SNAP) c'era un disco
            beq zun_r
            moveq #1,d0
            move.l d0,ZEJ
            rts
; SNAP: l'RP lo manda subito prima del modo USB. Si salvano lo stato del servo (0x3005D7D0, 36 byte), 0x305C8EC6/7 e
; 0x3005D823 (disco presente): all'uscita, senza CD, si rimettono questi al posto di una nuova rilevazione.
zun_sn:     tst.l VDON
            bne zun_r
            lea $3005d7d0,a0
            lea ZSS,a1
            moveq #9,d1
zsn_l:      move.l (a0)+,d0
            move.l d0,(a1)+
            subq.l #1,d1
            bne zsn_l
            moveq #0,d0
            move.b $305c8ec6,d0
            move.l d0,ZSE6
            move.b $305c8ec7,d0
            move.l d0,ZSE7
            move.b $3005d823,d0
            move.l d0,ZSD
            moveq #1,d0
            move.l d0,ZSSV
            rts
            dc.w 0                      ; build 206: variabili allineate a 4
ZGOT:       dc.l 0
ZEJ:        dc.l 0
ZMUTE:      dc.l 0
ZMZ:        dc.l 0
ZMA:        dc.l 0
ZCD:        dc.l 0
ZSSV:       dc.l 0
ZSD:        dc.l 0
ZSE6:       dc.l 0
ZSE7:       dc.l 0
ZSS:        dc.l 0,0,0,0,0,0,0,0,0
ZVK:        dc.l 0
ZRAW:       dc.l 0                      ; ultimo valore del firmware, non scalato
ZAPX:       dc.l 0                      ; 1 = l'ultimo comando al servo e' un salto del SEARCH (comando 5)

; Valore del firmware per il DSP (tick 1 ms, 0x3002C058): 0x480000 + v senza MASTER TEMPO, 0x80000 + v con (v = tempo
; x 2^19 / 10000). La velocita' e' 0x80000 + v (0x80000 = 1x); con ZVK la si scala di k/256 e si usa sempre la forma
; senza MASTER TEMPO (0x400000 + velocita'), cosi' frena anche il tono, come un giradischi.
pz_vk:      move.l d0,ZRAW              ; il firmware lo riscrive solo quando cambia il tempo
zvk_ap:     move.l ZVK,d1
            beq zvk_w
            cmp.l #$400000,d0
            blt zvk_m
            sub.l #$400000,d0
zvk_m:      dc.w $4c01,$0800            ; muls.l d1,d0
            asr.l #8,d0
            add.l #$400000,d0
zvk_w:      move.l d0,$305d1740
            rts

; Uscita dal modo USB senza riavvio (build 196). Il drive virtuale si spegne (VDON = 0: gli hook tornano al lettore
; vero), display in TIME come all'accensione, disco tolto come quando il lettore non ha piu' il disco (0x3005D823 = 0
; e 0x30012B04, come a 0x30014078: stato principale 0), azzeramenti 0x3001B210 e 0x3001B2AC. Poi la rilevazione del
; disco come all'accensione (0x3000FE00 col vassoio chiuso): 0x3005D7DB = 0x87, poi 0x3000D49C manda lo stato al task principale
; (0x3000552C): nessun disco -> 0x3005D823 = 0 e NO DISC, CD -> TOC, carica e cue.
; (La 195 metteva 0x3005D823 = 0xFF e il comando 9: nessuna rilevazione, restava su TRK 00.)
zcd:        clr.l ZCD
            clr.l ZEJ
            clr.l ZMUTE
            clr.l ZMZ
            clr.l ZGOT
            clr.l VDON
            clr.l VJMP
            clr.l VWAIT                 ; build 200: il display resta in TEXT ("CD MODE" dell'RP) fino a "TMOD"
            clr.b $3005d823
            jsr $30012b04
            jsr $3001b210
            jsr $3001b2ac
            bsr zring
            tst.l ZSSV                  ; build 197: senza CD all'ingresso in USB, il lettore vero non ha fatto nulla da
            beq zcd_f                   ; allora: si rimette il suo stato (fermo, nessun disco) e resta NO DISC, senza
            clr.l ZSSV                  ; rilevazione (niente movimenti del lettore)
            jsr zcd_q                   ; build 225: Z = 0 anche se il CD non era ancora riconosciuto (prima tst.l ZSD); senza SNAP
            bne zcd_f                   ; zcd_f al posto di zcd_d, che lasciava la TOC dell'USB
            lea ZSS,a0
            lea $3005d7d0,a1
            moveq #9,d1
zcd_r:      move.l (a0)+,d0
            move.l d0,(a1)+
            subq.l #1,d1
            bne zcd_r
            move.l ZSE6,d0
            move.b d0,$305c8ec6
            move.l ZSE7,d0
            move.b d0,$305c8ec7
            bra zcd_mz                  ; build 212: anello a zero (prima: clr.l VPAUSE / rts)
            nop
            nop
zcd_f:      clr.l VPAUSE                ; build 200: col CD, l'init del lettore dell'accensione (0x3000FE9C, chiamato dal
            lea $305d1270,a0            ; task del servo come vm_poll: reset del servo, rilevazione, rotazione), poi
            moveq #124,d1               ; TOC e cue come all'accensione. Prima la tabella TOC del firmware a zero come
            moveq #0,d0                 ; all'accensione (0x305D1270-0x305D145F): con i resti della TOC USB la lettura
zcd_z:      move.l d0,(a0)+             ; della TOC si fermava (0x3000BB04: 0x305D127B)
            subq.l #1,d1
            bne zcd_z
            move.l $4000030c,d0         ; build 205: DMA0 rimasto a meta' finestra senza richiesta esterna (spenta da MUTE o
            and.l #$ffffff,d0           ; vm_tick): si riaccende, altrimenti il firmware aspetta la fine della finestra e
            beq zcd_x                   ; il DSP ripete l'ultimo frame (CD bloccato all'uscita senza aver suonato l'USB)
            move.l $40000308,d0
            or.l #$40000000,d0
            move.l d0,$40000308
zcd_x:      jsr $3000fe9c
            rts
zcd_d:      clr.l ZSSV
            clr.l VPAUSE                ; Rilevazione come 0x3000FE00 col vassoio chiuso, senza la sua attesa di 3 tick:
            moveq #-1,d0                ; 0x305C8EC7 = 0xFF, 0x305C8EC6 = 0, servo 0x3005D7D8 = 0, 0x3005D7DB = 0x87
            move.b d0,$305c8ec7         ; (0x3000D49C: rotazione, fuoco, TOC o "nessun disco"), 0x3005D7EB = 1.
            clr.b $305c8ec6             ; (pz_va poi fa uscire vm_poll senza vm_inject, che lo ricoprirebbe)
            clr.b $3005d7d8
            move.l #$87,d0
            move.b d0,$3005d7db
            moveq #1,d0
            move.b d0,$3005d7eb
            rts

; Come il tasto TRACK (0x30018724): traccia nella cella 0x3005D8C0, poi comando (2,1,n,0,0) a 0x30014A80, che porta il
; lettore all'inizio della traccia n senza contare i tasti. d7 libero (vm_poll salva i registri).
zgo:        jsr zb_go                   ; build 241: clr.l ZGOT, e fuori dal caricamento si fa come il tasto TRACK (zb_gm)
            move.l d0,d7
            move.w d7,$3005d8c0
            clr.b $3005d93e
            jsr vm_inject
            moveq #0,d0
            move.l d0,-(sp)
            move.l d0,-(sp)
            move.l d7,-(sp)
            moveq #1,d0
            move.l d0,-(sp)
            moveq #2,d0
            move.l d0,-(sp)
            jsr $30014a80
            lea 20(sp),sp
            rts

; build 207: d0 = stato principale (0x3005D81C) per la sosta di fine finestra di vf_h0, ma 0 se il decoder e' in
; atterraggio (db50 0x11, db52 0). Dopo il rilascio del SEARCH la finestra del DMA0 e' vuota (0x3066F95E = 0) finche'
; il firmware non accetta l'atterraggio; con la sosta la posizione restava ferma prima del Q bersaglio e l'audio
; ripartiva solo dopo ~8 s (seek ripetuto). Col disco vero il Q scorre fino al bersaglio: qui uguale.
; Dal 23/12 anche la pausa (stato 5) vale 3: la' il firmware puo' annullare la lettura (avanti oltre 1200: db50 0x20, DMA0
; fermo, BCR a 0) senza mettere in pausa il servo, e la posizione correva a ~110/s scartando i blocchi dell'RP. Stessa
; lunghezza di prima: gli altri simboli non si spostano.
pz_lh:      moveq #0,d0
            move.b $3005db50,d0
            moveq #$11,d1
            cmp.l d1,d0
            bne zlh_m
            tst.b $3005db52
            beq zlh_r                   ; atterraggio: d0 = 0x11, niente sosta
zlh_m:      move.b $3005d81c,d0         ; (il resto di d0 e' gia' 0)
            subq.l #3,d0
            dc.w $0880,$0001            ; bclr #1,d0: 3 e 5 -> 0, gli altri stati no
            addq.l #3,d0
zlh_r:      rts

; build 208: inizio di vm_frame (al posto di tst.l VDUE). Durante un salto del SEARCH in attesa dei dati (VJMP e VWAIT),
; per al massimo 150 ms dal salto, niente frame di subcode (come il servo vero mentre la testina si sposta) e il tempo
; passa (VDUE a 0): il firmware aspetta i dati del passo prima di chiedere il successivo, cosi' ogni passo porta il suo
; frammento. La 189 aspettava senza limite (~0,5 s a passo con le ricerche lente dell'RP); dalla t81 la ricerca del
; passo e' approssimata (~40-50 ms). Ritorna con Z = 1 per nessun frame, altrimenti con i flag di tst.l VDUE.
pz_vf:      tst.l VJMP
            beq zvf_n
            tst.l VWAIT
            beq zvf_n
            move.l MS,d0
            sub.l ZJT0,d0
            cmp.l #150,d0
            bge zvf_n
            clr.l VDUE
            moveq #0,d0
            rts
zvf_n:      tst.l VDUE
            rts

; build 209: seek (comando 1) dopo un salto del SEARCH = rilascio. Con la 208 l'RP manda i dati di ogni passo, cosi'
; l'ultimo blocco arrivato e' spesso poco prima del bersaglio del rilascio e vcm_f sceglieva l'attesa "vicina" (l'RP
; lo starebbe per mandare): ma l'RP stava gia' mandando il passo dopo (oltre il bersaglio), il blocco non arrivava mai e
; l'audio ripartiva dopo 6-8 s. Qui VNEAR = bersaglio-147 (lo stesso d2 di vcm_k1): niente attesa vicina, si chiede
; all'RP. Pila: 20(sp) = argomento del comando (16(sp) in vcm_k1, +4 della jsr zt_k1).
pz_k1b:     addq.l #1,VCSEEK
            tst.l ZAPX
            beq zk1_c
            move.l 20(sp),d0
            sub.l #147,d0
            bge zk1_n
            moveq #0,d0
zk1_n:      move.l d0,VNEAR
zk1_c:      clr.l ZAPX
            clr.l VJMP
            rts

; build 210: anche i salti del SEARCH (comando 5) mettono VNEAR = bersaglio-147: niente attesa "vicina" sui blocchi dei
; passi precedenti (il rilascio puo' essere un salto, non solo un seek: con la 209 l'audio restava fermo 6-8 s). d1 =
; bersaglio (frame assoluto), d0 e d1 conservati.
pz_k5b:     bsr pz_k5
            move.l d0,-(sp)
            bsr zk5_acc                 ; build 211: SEARCH a due velocita'
            move.l d1,d0
            sub.l #147,d0
            bge zk5_n
            moveq #0,d0
zk5_n:      move.l d0,VNEAR
            move.l (sp)+,d0
            rts

; build 210: vm_poll (vp_a), prima di pz_va. Rete di sicurezza: un'attesa "vicina" (VWAIT con VWLBA mai chiesto all'RP,
; VSEEKL diverso) che dopo 800 ms (fino a 40 blocchi avanti a ~78/s = 0,5 s) non ha ricevuto il blocco chiede il punto all'RP, come vcm_s (prima restava
; ferma fino al limite di 3 s e poi la posizione scorreva sul silenzio). Registri salvati da vm_poll.
pz_vab:     tst.l VWAIT
            beq zvb_x
            move.l VWLBA,d1
            jsr zb_vr                   ; build 238: cmp.l VSEEKL,d1, e un salto normale perso si ripete
            beq zvb_x
            move.l MS,d0
            sub.l VWT0,d0
            cmp.l #800,d0
            blt zvb_x
            addq.l #1,VCRP
            move.l d1,VSEEKL
            move.l d1,VNEAR
            move.l MS,d0
            move.l d0,VSEEKT
            move.l d0,VWT0
            move.w sr,d2
            move.w #$2700,sr
            move.l VWSEQ,d0
            move.l d0,VRSEQ
            move.w d2,sr
            moveq #3,d0
            jsr zb_dv                   ; build 238: vsend_drv, col segno
zvb_x:      bra pz_va

; build 211: SEARCH a due velocita'. Un SEARCH e' una serie di salti (comando 5) a meno di 1,5 s l'uno dall'altro;
; dopo 4 s dall'inizio della serie ogni salto e' 3 volte piu' lungo (d1 = VL + 3 x (d1 - VL)), in tutti e due i versi,
; tra 150 (inizio del disco) e VLEAD - 150. Il firmware calcola il salto dopo dalla posizione nuova: tutto coerente.
; d1 = bersaglio (frame assoluto); usa d0.
zk5_acc:    move.l MS,d0
            sub.l ZK5T,d0
            cmp.l #1500,d0
            blt zka_s
            move.l MS,d0
            move.l d0,ZSST
zka_s:      move.l MS,d0
            move.l d0,ZK5T
            sub.l ZSST,d0
            cmp.l #4000,d0
            blt zka_x
            move.l d1,d0
            sub.l VL,d0
            add.l d0,d1
            add.l d0,d1
            cmp.l #150,d1
            bge zka_h
            move.l #150,d1
zka_h:      move.l VLEAD,d0
            sub.l #150,d0
            cmp.l d0,d1
            blt zka_x
            move.l d0,d1
zka_x:      rts
ZK5T:       dc.l 0                      ; ora dell'ultimo salto del SEARCH
ZSST:       dc.l 0                      ; inizio della serie di salti

; build 212: uscita dal modo USB senza CD (zcd, ramo "nessun disco"): il firmware restava in pausa sul suo stato salvato e
; il DSP ripeteva l'ultimo frame USB rimasto nell'anello (l'audio non spariva). Anello tutto a zero subito (come MUTE,
; da poco prima della lettura del DSP): ~2400 settori nel task del servo, una volta sola, coperti da "CD MODE".
zcd_mz:     clr.l VPAUSE
            move.l RINGRD,d0
            sub.l #16,d0
            bge zmz_b
            add.l #RINGLEN,d0
zmz_b:      bsr mul2352z
            add.l #$30065a28,d0
            move.l d0,ZMA
            move.l #RINGLEN,d0
            move.l d0,ZMZ
zmz_c:      bsr zmz64
            tst.l ZMZ
            bne zmz_c
            rts

; ---------------------------------------------------------------------
; build 213 VINYL (studio in docs/VINYL come CDJ-800MK2): velocita' assoluta al DSP. Stessa lunghezza del codice prima di questo
; punto (cambiano solo i bersagli di due salti: Z2ORG+56 -> zv_vk, pz_un -> zv_un); zun_v/pz_vk restano, non usati.
; VSPEED (0x9A) u16 BE k:
;   0            normale: il valore del firmware (con MASTER TEMPO se attivo)
;   1..0x7FFF    velocita' del firmware x k/256 (come la build 190)
;   0x8000 + a   velocita' assoluta a/4096 x (0x8000 = fermo, 0x9000 = 1x), sempre senza MASTER TEMPO
; Il valore e' limitato a 0..VMAXSPD (sotto il limite alto del programma del DSP, Y:$0E caricato da P:0x9C): fuori
; dall'intervallo il DSP scarterebbe il comando e terrebbe la velocita' di prima. Con la modifica del DSP (Y:$0F da
; P:0x9D = FFFFFF) il DSP accetta anche 0: il ricampionatore (P:0x77A-0x7C4) non consuma campioni e tiene l'ultimo
; valore (silenzio senza click).
; ---------------------------------------------------------------------
zv_un:      move.l RXLEN,d0
            cmp.l #2,d0
            blt zv_r
            moveq #0,d0
            move.b RXBUF,d0
            lsl.l #8,d0
            move.b RXBUF+1,d0
            move.l ZVK,d1               ; da normale: il valore attuale e' quello del firmware
            bne zv_k
            move.l $305d1740,d1
            move.l d1,ZRAW
zv_k:       move.l d0,ZVK
            move.l ZRAW,d0
            bra zv_ap                   ; scritto subito: il tick dopo il firmware lo manda al DSP (0x3002CBD6)
zv_r:       rts
zv_vk:      move.l d0,ZRAW              ; il firmware lo riscrive solo quando cambia il tempo
zv_ap:      move.l ZVK,d1
            beq zv_w
            cmp.l #$8000,d1
            bcs zv_rel
            sub.l #$8000,d1             ; assoluta: a/4096 x = a x 128 (0x80000 = 1x)
            lsl.l #7,d1
            move.l d1,d0
            bra zv_cl
zv_rel:     cmp.l #$400000,d0
            blt zv_mt
            sub.l #$400000,d0
            dc.w $4c01,$0800            ; muls.l d1,d0
            asr.l #8,d0
            bra zv_cl
zv_mt:      dc.w $4c01,$0800            ; MASTER TEMPO (bit 22 = 0, stiramento x:$20): come la build 190, senza limiti
            asr.l #8,d0
            bra zv_w
zv_cl:      bra zv_lo                   ; build 218: sotto 0,8x parola marcata (zv_lo in coda)
            nop
            nop
zv_c1:      cmp.l #VMAXSPD,d0
            ble zv_c2
            move.l #VMAXSPD,d0
zv_c2:      add.l #$400000,d0
zv_w:       move.l d0,$305d1740
            rts

; ---------------------------------------------------------------------
; build 216: LED della jog "classici" (solo modo USB), scelti dall'RP con AUTO CUE tenuto 1,5 s.
; JOGLED (0xA3) u8: 0 = giro (ring_upd, come prima), 1 = classici: tutti accesi; negli ultimi 30 s e 15 s lampeggiano
; in fase con la barra rossa del firmware (stesso contatore 0x3005D94C, 0..499: barra visibile negli ultimi 30 s con
; d94c < 250, negli ultimi 15 s con d94c < 125 o 251..374; 0x300240B4-0x3002424C). La maschera va in RINGMK con
; RINGMD = 1 (maschera fissa di ring_upd), aggiornata dal task del servo (pz_vpj). Con JET/ZIP/WAH, NO USB o modo
; sicuro torna al giro automatico, che lascia l'anello del firmware o spegne.
; ---------------------------------------------------------------------
pz_unj:     cmp.l #$9f,d0               ; build 218: "USBZ" (0x9F) = chiavetta espulsa dall'RP (EJECT lungo): anello a zero
            bne zj_1
            move.l RXLEN,d1
            cmp.l #4,d1
            blt pz_un
            move.l RXBUF,d1
            cmp.l #$5553425a,d1
            bne pz_un
            clr.l ALIVEOK               ; build 219: espulsione voluta: mai il modo sicuro (riparte col primo ALIVE del
            clr.l SAFEST                ; disco nuovo); NO USB arriva dallo stato della chiavetta (HELLO_ACK)
; audio chiuso: come MUTE, da poco prima della lettura del DSP tutto l'anello a zero, a pezzi (pz_vpj). Usa d0-d1.
zux_go:     move.l RINGRD,d0
            sub.l #16,d0
            bge zux_a
            add.l #RINGLEN,d0
zux_a:      bsr mul2352z
            add.l #$30065a28,d0
            move.l d0,ZMA
            move.l #RINGLEN,d0
            move.l d0,ZMZ
            moveq #2,d0                 ; 2 = prima svuotare la FIFO (pz_vpj, nel task della VM), poi anello a zero
            move.l d0,ZUX
            rts
; una volta sola per ogni modo sicuro (riserva finita o lettore fermo): in pausa il firmware ripete il frame dell'anello
zux_1:      tst.l ZSM
            bne zux_r
            moveq #1,d0
            move.l d0,ZSM
            bra zux_go
zux_r:      rts
zj_1:       cmp.l #$a3,d0
            bne pz_un
            move.l RXLEN,d0
            beq zjl_r
            moveq #0,d0
            move.b RXBUF,d0
            move.l d0,ZJLM
            bne zjl_r
            clr.l RINGMD
zjl_r:      rts
pz_vpj:     tst.l ZUX                   ; build 218: anello a zero dopo l'espulsione della chiavetta (USBZ)
            beq zjv_0
            move.l ZUX,d0
            cmp.l #2,d0
            bne zjv_1
            moveq #1,d0
            move.l d0,ZUX
            move.w sr,d1                ; build 219: FIFO vuota, la VM non riscrive audio nell'anello azzerato
            move.w #$2700,sr
            move.l VWSEQ,d0
            move.l d0,VRSEQ
            move.w d1,sr
zjv_1:      tst.l ZMZ
            bne zjv_z
            clr.l ZUX
            bra zjv_0
zjv_z:      bsr zmz64
; build 219: a riserva finita il lettore fermo (stati < 3, 5, 6) passa a NO USB dello stato della chiavetta. Build 221: con la
; riserva ancora presente vale solo senza disco (stati < 3); in pausa o sul CUE memoria e BUFFER restano (zjv_q). ALIVEOK a 0: safe_tick riparte solo col primo ALIVE dopo un caricamento.
zjv_0:      move.l SAFEST,d0
            beq zjv_c
            cmp.l #2,d0                 ; riserva finita (NO USB): audio chiuso subito, la pausa ripete silenzio
            bne zjv_q                   ; build 221: riserva ancora presente
            bsr zux_1
zjv_p:      moveq #0,d0
            move.b PLST,d0
            cmp.l #3,d0
            blt zjv_n
            cmp.l #5,d0
            blt zjv_s
            cmp.l #7,d0
            bge zjv_s
zjv_n:      bsr zux_1
            move.w sr,d0
            move.l d0,-(sp)
            move.w #$2700,sr
            clr.l ALIVEOK
            clr.l SAFEST
            clr.l USB
            clr.l TXTON
            jsr nu_eval
            move.l (sp)+,d0
            move.w d0,sr
            bra zjv_s
zjv_c:      clr.l ZSM
zjv_s:      tst.l ZJLM
            beq pz_fv
            move.l MODE,d0
            cmp.l #1,d0
            bne pz_fv
            move.l TXTON,d0
            or.l SAFEST,d0
            btst #1,d0
            bne zjl_a
            tst.b $3005d872
            bne zjl_a
            tst.b $3005d873
            bne zjl_a
            tst.b $3005d874
            bne zjl_a
            moveq #$1f,d1               ; acceso
            moveq #0,d0
            move.w $3005d94c,d0
            tst.b $305fde4d
            beq zjl_30
            cmp.l #125,d0
            blt zjl_w
            sub.l #251,d0
            cmp.l #124,d0
            bcs zjl_w
            bra zjl_0
zjl_30:     tst.b $305fde4c
            beq zjl_w
            cmp.l #250,d0
            blt zjl_w
zjl_0:      moveq #0,d1                 ; fase spenta della barra
zjl_w:      move.l d1,RINGMK
            moveq #1,d0
            move.l d0,RINGMD
            bra pz_fv
zjl_a:      clr.l RINGMD
            bra pz_fv
ZJLM:       dc.l 0
ZUX:        dc.l 0
ZSM:        dc.l 0                      ; audio gia' chiuso in questo modo sicuro


; build 218: VINYL sotto 0,8x. Il DSP accetta solo 0,8x < v < 1,2x (Y:$0F/Y:$0E, non toccati); sotto passa la parola
; marcata $6vvvA5 (v12 = v >> 7, 1x = $1000), riconosciuta dal percorso nuovo del DSP in P:0x64 (build2.py).
zv_lo:      tst.l d0
            bge zl_1
            moveq #0,d0
zl_1:       cmp.l #VLOSPD,d0
            bge zv_c1
            lsr.l #7,d0
            lsl.l #8,d0
            or.l #$2000a5,d0
            bra zv_c2

; build 220: frame della VM in un giro del servo (vm_poll). d6 = frame fatti. Oltre al primo solo a decoder atterrato
; (db50 0x11, db52 > 0: in atterraggio deve vedere ogni Q), senza attese ne' pause:
; - in play (stato 3) finche' la FIFO ha piu' di 64 blocchi (0,85 s): il resto va nella memoria del firmware (~13 s);
; - tutti quelli arrivati se il DSP e' senza scorta (meno di 64 settori, o fermo all'inizio della traccia nuova davanti alla
;   scrittura: > 1300) e nel cambio traccia (stato 2): i ~52 settori prima dell'inizio passano subito.
pz_lp:      moveq #0,d6
            moveq #8,d5
            move.l d5,-(sp)
            move.l d6,-(sp)
zlp_1:      jsr vm_frame
            tst.l d0
            beq zlp_e
            move.l (sp),d0
            addq.l #1,d0
            move.l d0,(sp)
            tst.l VWAIT
            bne zlp_e
            tst.l VPAUSE
            bne zlp_e
            moveq #0,d0
            move.b $3005db50,d0
            cmp.l #$11,d0
            bne zlp_e
            tst.b $3005db52
            beq zlp_e
            moveq #0,d1
            moveq #0,d0
            move.b PLST,d0
            cmp.l #2,d0
            bne zlp_4
            moveq #12,d0                ; cambio traccia: crediti pieni (vm_tick fuori dal play ne da' ~160/s)
            move.l d0,VDUE
            bra zlp_2
zlp_4:      cmp.l #3,d0
            bne zlp_e
            move.l RINGWR,d0
            sub.l RINGRD,d0
            bge zlp_3
            add.l #RINGLEN,d0
zlp_3:      cmp.l #64,d0
            blt zlp_2
            cmp.l #1300,d0
            bgt zlp_2
            moveq #64,d1
zlp_2:      move.l VWSEQ,d0
            sub.l VRSEQ,d0
            and.l #$ffff,d0
            cmp.l d1,d0
            ble zlp_e
            move.l 4(sp),d0
            subq.l #1,d0
            move.l d0,4(sp)
            bne zlp_1
zlp_e:      move.l (sp),d6
            addq.l #8,sp
            rts

; build 220: riserva d'audio del modo sicuro (d0, settori): anello del firmware + FIFO della VM, che lo riempie ancora
pz_rf:      move.l RINGWR,d0
            sub.l RINGRD,d0
            bge zrf_1
            add.l #RINGLEN,d0
zrf_1:      move.l d1,-(sp)
            move.l VWSEQ,d1
            sub.l VRSEQ,d1
            and.l #$ffff,d1
            add.l d1,d0
            move.l (sp)+,d1
            rts

; build 220: scorta per partire dopo un salto (0x30031BD2): il firmware avvia il DSP quando da2a (settori scritti meno letti)
; supera 75. Col CD arrivano a 2-4x, dalla linea dell'RP in ~0,6 s: in USB ne bastano 62 (tolti i 50 di pre-inizio resta
; ~0,25 s, che cresce subito). Ad anello vuoto la differenza puo' girare (2399): non e' scorta. Ritorna i flag di cmp.l d0,d1.
pz_th:      moveq #0,d0
            move.w RINGAV,d0
            moveq #75,d1
            tst.l VDON
            beq zth_1
            moveq #62,d1
            cmp.l #2300,d0
            blt zth_1
            moveq #0,d0
zth_1:      cmp.l d0,d1
            rts

; build 221: modo sicuro con riserva: in pausa si tiene l'audio, il PLAY riprende da li' e il conto riparte.
zjv_q:      moveq #0,d0
            move.b PLST,d0
            cmp.l #3,d0
            blt zjv_n
            bra zjv_s

; build 223: 0xA4 CUESEL, pagine dei cue di TIME MODE (RP): u8 1 = selezione aperta / 0 = chiusa, u8 cue scelto. Con la selezione aperta
; CUE, PLAY e SEARCH sono della patch (ct_mode): SEARCH sceglie, PLAY salta e prosegue, CUE si ferma sul punto. d0 = tipo, conservato.
pz_cq:      cmp.l #$a4,d0
            bne pz_cs
            move.l RXLEN,d1
            cmp.l #2,d1
            blt pz_q9
            moveq #0,d1
            move.b RXBUF,d1
            beq pz_q0
            moveq #0,d1
            move.b RXBUF+1,d1
            cmp.l CUEN,d1
            bge pz_q9
            move.l d1,CUESEL
            tst.l CUEOP                 ; caricamento in corso: niente
            bne pz_q9
            tst.l ZSP
            bne pz_q9
            tst.l CUEMODE
            bne pz_q9
            clr.l CDOWN
            moveq #1,d1
            move.l d1,CREL              ; prima si lasciano i tasti gia' premuti
            move.l d1,CUEMODE
pz_q9:      rts
pz_q0:      clr.l CUEMODE
            rts

; build 223: barra della durata: il bit 0 e' la scala rossa (FL 11, sempre accesa), i 19 segmenti sono i bit 1-19: la maschera del cue
; scelto (d2, segmento 0-19) sale di uno e la scala non si tocca mai. Gli altri cue non si segnano (CMD = 0).
pz_cm:      clr.l CMD
            lsl.l #1,d2
            btst #20,d2
            beq pz_c1
            move.l #$80000,d2           ; cue all'ultimo istante: ultimo segmento
pz_c1:      rts

; build 223: entrando in USB col CD nel lettore il disco si ferma davvero. Prima restava in pausa, in rotazione, e col disco virtuale
; caricato (VDON) il servo del firmware non gira piu': nessuno controllava il motore. ZSTP passi del servo dopo la pausa (ZEJ) si manda
; il comando originale di arresto (0x30004E04, 20: 0x3005D7D8 = 0); a disco fermo 0x305C8EC6 = 0 e 0x305C8EC7 = 0xFF. L'RP manda la TOC
; solo dopo (app.c, cd_stopped). All'uscita col CD il lettore si inizializza comunque da capo (zcd, 0x3000FE9C). Gira nel task del servo.
pz_fv:      tst.l ZEJ
            beq zfv_1
            moveq #20,d0
            move.l d0,ZSTP
            bra pz_vp
zfv_1:      move.l ZSTP,d0
            beq pz_vp
            subq.l #1,d0
            move.l d0,ZSTP
            bne pz_vp
            tst.l ZCD                   ; gia' in uscita: niente
            bne pz_vp
            tst.l VDON                  ; disco virtuale gia' caricato: 0x30004E04 e' della VM
            bne pz_vp
            clr.l -(sp)
            moveq #20,d0
            move.l d0,-(sp)
            jsr $30004e04
            addq.l #8,sp
            bra pz_vp
ZSTP:       dc.l 0
; build 223: 0xA5 CDSTOP: come FRGT, per un CD messo quando si era gia' in USB (a SNAP non c'era). Solo senza disco virtuale e a disco
; non fermo. d0 = tipo, conservato.
pz_cs:      cmp.l #$a5,d0
            bne pz_unj
            tst.l VDON
            bne zcs_r
            tst.l ZSTP
            bne zcs_r
            tst.b $305c8ec6
            bne zcs_1
            moveq #0,d1
            move.b $305c8ec7,d1
            cmp.l #$ff,d1
            beq zcs_r
zcs_1:      moveq #1,d1
            move.l d1,ZEJ
            move.l d1,ZSD               ; build 225: un CD c'e': all'uscita si riconosce da capo
zcs_r:      rts

; ---------------------------------------------------------------------
; build 224: PLAY sulla pagina dei cue, dal play: passaggio al cue senza interruzione. L'RP manda in anticipo i primi settori dei cue
; (scelto e vicini) in PFBUF; al PLAY si copiano nell'anello subito davanti alla lettura del DSP, coi loro Q, e lo scrittore (da68)
; riparte da li': il brano suona fino al settore prima, poi il cue. La lettura in corso si chiude come a fine finestra (db50 = 0x20) e il
; firmware la riprende da solo da da68 (0x3003529C), come sempre in play. CUEOP = 9 intanto: tasti nascosti, "caricamento" per l'RP.
; Senza settori pronti entro 1,5 s, o fuori dal play, vale il caricamento di prima (CUEOP = 1).
; ---------------------------------------------------------------------
; ZSP (R+0xDD8): 0 fermo, 1 chiesto, 2 copiato, 3 il DSP e' sul cue
ZSPF:       dc.l 0                      ; frame assoluto del cue
ZSPS:       dc.l 0                      ; primo slot copiato
ZSPN:       dc.l 0                      ; settori copiati
ZSPI:       dc.l 0                      ; prossimo settore preparato da copiare
PFT:        dc.l -1,0,-1,0,-1,0         ; build 230: per ognuno dei 6 posti: lba del cue, settori arrivati (fino a PFN)
            dc.l -1,0,-1,0,-1,0

; d_pcm, lunghezza del blocco: lba con il bit 31 = settore preparato (byte 0 indice, 255 = posto vuoto; byte 1 posto; lba del cue)
pz_lnp:     move.b RXBUF+5,d0
            btst #7,d0
            beq pz_len
            lea -60(sp),sp
            movem.l d0-d7/a0-a6,(sp)
            moveq #0,d4
            move.b RXBUF,d4             ; indice
            moveq #0,d5
            move.b RXBUF+1,d5           ; posto
            cmp.l #6,d5
            bhs zpf_x
            lea RXBUF+2,a0
            jsr le32
            and.l #$7fffffff,d0
            move.l d0,d3
            lea PFT,a3
            move.l d5,d0
            lsl.l #3,d0
            adda.l d0,a3
            jsr zb_xi                   ; build 238: cmp.l #PFN,d4, e i settori 42-58 (aggiunta)
            blt zpf_1
            cmp.l #254,d4               ; build 231: posto da riempire dalla FIFO (zsk_1)
            beq zpf_s
            moveq #-1,d0
            move.l d0,(a3)
            clr.l 4(a3)
            bra zpf_x
zpf_1:      tst.l d4
            bne zpf_2
zpf_s:      cmp.l (a3),d3               ; build 225: stesso cue rimandato: i settori gia' arrivati restano buoni
            beq zpf_2
            move.l d3,(a3)
            clr.l 4(a3)
zpf_2:      cmp.l (a3),d3
            bne zpf_x
            cmp.l 4(a3),d4
            bne zpf_x
            move.l d5,d0                ; posto x 42 + indice
            lsl.l #2,d0
            add.l d5,d0
            lsl.l #2,d0
            add.l d5,d0
            add.l d0,d0
            add.l d4,d0
            bsr pf_adr
            move.l d0,a1
            lea RXBUF+6,a0
            move.l RXTYPE,d0
            cmp.l #$a2,d0
            bne zpf_r
            move.l RXLEN,d0
            subq.l #6,d0
            bsr pz_dec
            bra zpf_n
zpf_r:      move.l #1176,d2
zpf_l:      move.w (a0)+,d0
            move.w d0,(a1)+
            subq.l #1,d2
            bne zpf_l
zpf_n:      addq.l #1,d4
            move.l d4,4(a3)
zpf_x:      movem.l (sp),d0-d7/a0-a6
            lea 60(sp),sp
            moveq #0,d0                 ; non e' un blocco del brano: d_pcm lo ignora
            rts

; conferma sulla pagina dei cue (ct_mgo, tick da 1 ms), al posto di move.l d0,CUEOP. d0 = 1.
pz_sp:      move.l d0,CUEOP
            tst.l CPLAYGO
            bra zh_p                    ; build 233: CUE temporaneo (in coda), prima beq zsp_r
zsp_a:      tst.l VDON
            beq zsp_r
            tst.l SAFEST
            bne zsp_r
            moveq #0,d0
            move.b PLST,d0
            cmp.l #3,d0
            beq zsp_0
            cmp.l #5,d0
            beq zsp_0
            cmp.l #6,d0
            bne zsp_r
zsp_0:      move.l d0,ZSPS              ; stato di partenza
            move.l CUESEL,d1
            lsl.l #2,d1
            lea CUELEN,a0
            adda.l d1,a0
            bsr zh_lz                   ; build 233: lunghezza del loop (in coda), prima tst.l (a0) / bne zsp_r
            nop
            lea CUEPOS,a0
            adda.l d1,a0
            move.l (a0),d1
            moveq #0,d0
            move.b $3005d83f,d0
            jsr zb_tc                   ; build 241: jsr tocabs, dalla traccia della lista dei cue
            add.l d1,d0
            move.l d0,ZSPF
            move.l MS,d0
            move.l d0,CUETM
            clr.l LPON
            clr.l BLON
            moveq #1,d0
            move.l d0,ZSP
            moveq #9,d0
            move.l d0,CUEOP
            moveq #2,d0
            move.l d0,CPLAYQ            ; attesa CUE: PLAY lo passa ct_op appena il firmware lo accetta (co_7)
            bra zh_i                    ; build 233: move.l ZSPS,d1 (in coda, con l'attesa dei settori)
            nop
            cmp.l #3,d1
            beq zsp_r
zsp_b:      bsr zsp_z                   ; da fermo: silenzio nei settori che il DSP legge prima del passaggio
            cmp.l #5,d1
            bne zsp_r
zsp_p:      moveq #2,d0
            move.l d0,INJ               ; pausa: PLAY, poi il passaggio appena la lettura e' partita
            moveq #INJHOLD,d0
            move.l d0,INJMS
zsp_r:      rts

; periodico del servo, prima di pz_vpj
zsv_0:      tst.l ZSP
            beq zsk_0
            lea -60(sp),sp
            movem.l d0-d7/a0-a6,(sp)
            bsr zsv_1
            movem.l (sp),d0-d7/a0-a6
            lea 60(sp),sp
            bra zsk_0
zsv_1:      tst.l VDON
            beq zsv_end
            move.l MS,d6
            sub.l CUETM,d6              ; d6 = ms dal PLAY
            jsr zb_zs                   ; build 241: move.l ZSP,d0, e il lancio solo se zb_at ha dato via libera
            cmp.l #2,d0
            beq zsv_2
            bgt zsv_3
            jsr zb_tt                   ; fase 1: aspetta settori e lettura regolare (build 226: 3 s, prima 1,5: il brano intanto prosegue)
            bgt zsv_old
            moveq #0,d0
            move.b PLST,d0
            cmp.l #3,d0
            bne zh_w
            moveq #9,d0
            move.l d0,CUEOP
            move.l ZSPF,d1
            sub.l #150,d1
            lea PFT,a3
            moveq #0,d3
            moveq #6,d2
zsv_f:      cmp.l (a3),d1
            beq zsv_g
            addq.l #8,a3
            add.l #PFN,d3
            subq.l #1,d2
            bne zsv_f
            bra zsv_n
zsv_g:      move.l d3,ZSPI
            move.l 4(a3),d7             ; d7 = settori pronti
            moveq #ZPMIN,d0             ; build 225: 40 settori (24 finivano prima che l'RP riprendesse la lettura: buco dopo il salto)
            cmp.l d0,d7
            blt zsv_n
zsv_o:      moveq #0,d0
            move.b $305fde8f,d0         ; play del firmware, senza passaggi in corso (0x10 legge, 0x11 finestra finita)
            cmp.l #3,d0
            bne zsv_r
            tst.b $305fde8e
            bne zsv_r
            moveq #0,d0
            move.b $305fde8d,d0
            sub.l #$10,d0
            cmp.l #2,d0
            bhs zsv_r
            move.l RINGWR,d0
            move.l RINGRD,d5
            sub.l d5,d0
            bge zsv_h
            add.l #RINGLEN,d0
zsv_h:      cmp.l #5,d0                 ; il DSP deve avere ancora qualcosa da leggere
            blt zsv_r
            move.l d5,d0
            bsr zsv_e
            move.l 12(a5),d0            ; slot collegato altrove (fine finestra): al giro dopo. -1 = nessun collegamento
            addq.l #1,d0
            bmi zsv_r
            bra zh_j                    ; build 233: moveq #-1,d3 / jsr $30042f2c (fine della lettura in corso: DMA fermo) sono in coda
            nop
            nop
zsv_o2:
            moveq #$20,d0
            move.b d0,$3005db50
            moveq #1,d0
            move.l d0,VPAUSE            ; la VM non scrive piu' nell'anello fino al seek del firmware
            addq.l #1,d5
            bsr zsv_w
            move.l d5,d0
            bsr zsv_e
            move.l d3,12(a5)
            addq.l #1,d5
            bsr zsv_w
            move.l d5,d0
            bsr zsv_e
            move.l d3,12(a5)
            addq.l #1,d5
            bsr zsv_w
            move.l d5,ZSPS
            move.l d7,ZSPN
            move.l MS,d0                ; build 227: tempi dalla copia: con il cue arrivato dopo il PLAY la fase 3 finiva prima
            move.l d0,CUETM             ; della richiesta del seguito, che chiedeva 24 settori di storia in piu'
            move.l ZSPF,d4
zsv_c:      move.l ZSPI,d0
            bsr pf_adr
            move.l d0,a4
            move.l ZSPI,d0
            addq.l #1,d0
            move.l d0,ZSPI
            move.l d5,d0
            bsr zsv_e                   ; a5 = voce dello slot
            move.l d5,d0
            dc.w $c0fc,2352             ; mulu.w #2352,d0
            add.l #$30065a28,d0
            move.l d0,a1
            move.l #147,d0
            cmp.l ZSPF,d4               ; primo settore: i primi 128 campioni (3 ms) sfumano dal brano, che in quello slot continuava
            bne zsv_l
            moveq #1,d3
zsv_m:      bsr zsv_x
            bsr zsv_x
            addq.l #1,d3
            cmp.l #129,d3
            bne zsv_m
            move.l #115,d0
zsv_l:      move.l (a4)+,d1
            move.l d1,(a1)+
            move.l (a4)+,d1
            move.l d1,(a1)+
            move.l (a4)+,d1
            move.l d1,(a1)+
            move.l (a4)+,d1
            move.l d1,(a1)+
            subq.l #1,d0
            bne zsv_l
            lea -12(sp),sp
            movem.l d4-d5/d7,(sp)
            move.l d4,d0
            jsr vm_q
            movem.l (sp),d4-d5/d7
            lea 12(sp),sp
            lea VQ,a0
            move.l a5,a1
            moveq #11,d0
zsv_q:      move.b (a0)+,d1
            move.b d1,(a1)+
            subq.l #1,d0
            bne zsv_q
            clr.b (a1)+
            moveq #-1,d0
            move.l d0,(a1)
            addq.l #1,d4
            addq.l #1,d5
            bsr zsv_w
            subq.l #1,d7
            bne zsv_c
            jsr zb_pw                   ; build 238: move.l d5,RINGWR, mai appena dopo l'inizio di meta' anello
            moveq #2,d0
            move.l d0,ZSP
zsv_r:      rts
zsv_2:      move.l RINGRD,d0            ; fase 2: DSP sul cue: la storia comincia qui, come dopo un salto del firmware
            sub.l ZSPS,d0
            bge zsv_i
            add.l #RINGLEN,d0
zsv_i:      cmp.l ZSPN,d0
            blt zsv_j
            cmp.l #500,d6
            blt zsv_r
zsv_j:      move.l ZSPS,d0
            move.l d0,$3005da7c
            move.l d0,$3005da84
            move.l d0,$3005dab0
            moveq #3,d0
            move.l d0,ZSP
            moveq #1,d3                 ; settori azzerati da fermo: rimessi (sono anche la memoria del CUE), fino al cue
            bra zsp_c
zsv_3:      cmp.l #300,d6               ; fase 3: tasti di nuovo al firmware a PLAY rilasciato
            blt zsv_r
            move.l RAWK,d0
            btst #1,d0
            bne zsv_r
zsv_end:    clr.l CPLAYGO
            clr.l CPLAYQ
            clr.l CUEOP
            clr.l ZSP
            rts
zsv_old:    clr.l ZSP
            moveq #-1,d0
            move.l d0,ZSPS
            moveq #1,d3
            bsr zsp_c
            move.l MS,d0
            move.l d0,CUETM
            bra zh_od                   ; build 234: moveq #1,d0 / move.l d0,CUEOP / rts in coda
            nop
            nop
            nop
; un canale: vecchio + (nuovo - vecchio) * d3 / 128
zsv_x:      move.w (a1),d1
            dc.w $48c1                  ; ext.l d1
            move.w (a4)+,d0
            dc.w $48c0                  ; ext.l d0
            sub.l d1,d0
            dc.w $4c03,$0800            ; muls.l d3,d0
            asr.l #7,d0
            add.l d1,d0
            move.w d0,(a1)+
            rts
zsv_w:      cmp.l #RINGLEN,d5
            blt zsv_r
            sub.l #RINGLEN,d5
            rts
zsv_e:      lsl.l #4,d0
            add.l #$305fe114,d0
            move.l d0,a5
            rts
; vcm_s: nel passaggio al cue l'RP parte dal bersaglio, senza i 24 settori di storia (~0,2 s in meno)
zsd_n:      tst.l ZSP
            beq pz_sd
            tst.l d1
            rts
; Da fermo (DSP muto): i ZSPK settori dalla lettura in poi vanno in ZSPB e si azzerano (d3 = 0), o tornano a posto (d3 = 1). Conserva d1.
ZSPR:       dc.l -1                     ; primo slot azzerato, -1 = nessuno
zsp_z:      move.l RINGRD,d0
            cmp.l #6,d1                 ; attesa CUE: il PLAY del firmware parte dallo slot del CUE
            bne zsp_y
            move.l $3005da80,d0
zsp_y:      move.l d0,ZSPR
            lea -56(sp),sp
            movem.l d1-d7/a0-a5,(sp)
            moveq #0,d3
            bsr zsp_c
            movem.l (sp),d1-d7/a0-a5
            lea 56(sp),sp
            rts
zsp_c:      move.l ZSPR,d5
            bmi zsp_x
            move.l #ZSPB,a4
            moveq #ZSPK,d7
zsp_l:      tst.l d3
            beq zsp_1
            cmp.l ZSPS,d5
            beq zsp_e
zsp_1:      move.l d5,d0
            dc.w $c0fc,2352             ; mulu.w #2352,d0
            add.l #$30065a28,d0
            move.l d0,a1
            moveq #0,d2
            move.l #588,d1
            tst.l d3
            bne zsp_3
zsp_2:      move.l (a1),d0
            move.l d0,(a4)+
            move.l d2,(a1)+
            subq.l #1,d1
            bne zsp_2
            bra zsp_4
zsp_3:      move.l (a4)+,d0
            move.l d0,(a1)+
            subq.l #1,d1
            bne zsp_3
zsp_4:      addq.l #1,d5
            bsr zsv_w
            subq.l #1,d7
            bne zsp_l
zsp_e:      tst.l d3
            beq zsp_x
            moveq #-1,d0
            move.l d0,ZSPR
zsp_x:      rts
; build 225: uscita dall'USB. Z = 0: init del lettore da capo (zcd_f), se allo SNAP c'era un CD o la rilevazione era ancora in corso
; (servo non fermo o 0x3005D7DB = 0x87). Z = 1: lettore vuoto, si rimette com'era, con la tabella della TOC a zero come all'accensione:
; prima restava quella dell'USB e in CD i TRACK andavano ai suoi inizi traccia.
zcd_q:      lea PFB3,a0                 ; build 227: tabella dei file MP3 del firmware usata per i cue: di nuovo a zero, come all'accensione
            move.l #74*588,d1           ; build 238: 74 settori, prima 64
            moveq #0,d0
zcq_p:      move.l d0,(a0)+
            subq.l #1,d1
            bne zcq_p
            lea PFT,a0                  ; e posti dei cue vuoti: rientrando, un cue uguale sarebbe creduto gia' arrivato
            moveq #12,d1
            moveq #-1,d0
zcq_t:      move.l d0,(a0)+
            subq.l #1,d1
            bne zcq_t
            tst.l ZSD
            bne zcq_f
            tst.l ZSE6
            bne zcq_f
            move.l ZSE7,d0
            cmp.l #$ff,d0
            bne zcq_f
            moveq #0,d0
            move.b ZSS+11,d0
            cmp.l #$87,d0
            beq zcq_f
            lea $305d1270,a0
            moveq #124,d1
            moveq #0,d0
zcq_z:      move.l d0,(a0)+
            subq.l #1,d1
            bne zcq_z
            tst.l d0
            rts
zcq_f:      moveq #1,d0
            rts
; build 230: d0 = settore preparato (posto x 42 + indice, 0-251) -> d0 = indirizzo. Due zone: PFBUF 192, PFB3 64. Usa d1.
pf_adr:     move.l #PFBUF,d1
            tst.l d0
            bmi pfa_f
            cmp.l #192,d0
            blt pfa_x
            sub.l #192,d0
            move.l #PFB3,d1
pfa_x:      dc.w $c0fc,2352             ; mulu.w #2352,d0
            add.l d1,d0
            rts
; build 228: dma_on. MPARK = 0x81 (contatori DMA a 24 bit): all'accensione e' 0 e il firmware lo scrive solo quando programma il DMA0
; (posizioni nel file 0x43372, 0x433FE, 0x43484), cioe' al primo PLAY. Armando il DMA3 prima, il primo blocco finiva a 65026 byte invece di 196096:
; l'RP credeva di avere 131072 byte di credito in piu' e perdeva 2 blocchi a ogni cambio di buffer (glitch ogni ~1,35 s).
pz_mp:      moveq #0,d0
            move.l d0,$400003c8         ; DCR3 = 0 (com'era)
            moveq #$81,d0
            move.b d0,$4000000c
            rts

; ---------------------------------------------------------------------
; build 233: VINYL, scratch con ricampionatore (solo modo USB, brano in play). Il DSP resta alla velocita' normale; l'ISR del DSP
; (0x300431D0, blocchi di 84 campioni stereo) compone il blocco leggendo l'anello a velocita' qualunque, da -4x a +4x, con
; posizione frazionaria e interpolazione lineare (rs_blk, in fondo). La velocita' varia in modo lineare dentro il blocco e insegue
; quella mandata dall'RP (~7 ms). db30/da74 sono la posizione: tempo, traccia e display vanno da soli. Chi li cambia da fuori (salto)
; mette anche ZRX = -1; comunque un db30 diverso da quello lasciato qui (ZRB) butta frazione, rampa e voci in cache.
; SCRATCH (0xA6): u8 bit 0 = attivo, bit 1 = al PLAY si riparte dal campione della pausa, bit 2 = da fermo; s16 BE velocita' x 4096.
; 0 = fine: si torna a 1x, ci si riallinea ai blocchi da 84 (meno di 0,2 s a +-1,2%) e il percorso torna quello del firmware.
; Con ZRV = 0 l'ISR prosegue com'era (rv_isr: 4 istruzioni in piu' del firmware).
; ---------------------------------------------------------------------
            dc.w 0                      ; allineamento a 4 di ZRV
ZRV:        dc.l 0                      ; bit 0 = ricampionatore attivo; bit 1 = riparti dal campione della pausa (ZPD); bit 2 = fine chiesta
ZRX:        dc.l 0                      ; slot a cui valgono ZRP e ZRT (-1 = da calcolare)
ZRP:        dc.l 0                      ; slot che in avanti porta a ZRX, -1 = nessuno
ZRT:        dc.l 0                      ; primo byte valido di ZRX
ZPD:        dc.l 0                      ; pausa: db30, slot e tempo assoluto dello slot
ZPS:        dc.l 0
ZPF:        dc.l 0
ZSV:        dc.l 0                      ; velocita' attuale, chiesta e a fine blocco, campioni x 65536
ZST:        dc.l 0
ZSW:        dc.l 0
ZSF:        dc.l 0                      ; parte frazionaria della posizione, 0-65535
ZSL:        dc.l 0                      ; ultimo campione dato al DSP
ZRB:        dc.l 0                      ; db30 lasciato dall'ultimo blocco
ZRD:        dc.l 0                      ; 1 = db30 puo' non essere allineato ai blocchi da 84
ZRE:        dc.l 0                      ; posizione d'arrivo imposta (riallineamento), 0 = nessuna
ZRN:        dc.l 0                      ; slot dopo quello attuale e suo primo campione
ZRO:        dc.l 0

; dispatch, prima di pz_cq (Z2ORG+52). d0 = tipo, conservato se non e' il nostro.
rv_un:      cmp.l #$a6,d0
            bne pz_cq
            bra rs_un

rv_isr:     clr.b $30679853
            tst.l ZRV
            bne rv_i1
            rts
rv_i1:      bsr rv_dir
            beq rv_ix
            addq.l #4,sp                ; via il ritorno al percorso del firmware
            bsr rs_blk
            tst.l d0
            beq rv_i2
            jmp $300434f2               ; in avanti: anche il taglio della storia (da7c) come il firmware
rv_i2:      jmp $30043546               ; resto dell'ISR
rv_ix:      rts

; Z = 0 se il blocco lo fa il ricampionatore: disco USB, niente modo sicuro, brano in play (stato 3). Usa d0-d1/a0.
rv_dir:     move.l VDON,d0
            beq rv_d3
            tst.l SAFEST
            bne rv_d0
            jsr lp_st                   ; build 236: play o loop (patch2.asm)
            nop
            nop
            bne rv_d0
            move.l ZRV,d0
            btst #1,d0
            beq rv_d1
            and.l #5,d0
            move.l d0,ZRV
            move.l ZPS,d0               ; primo blocco dopo la pausa: se il punto e' ancora quello (da84 = slot prima) si torna
            move.l d0,d1                ; al campione dove il disco si era fermato, invece di 12 frame indietro
            subq.l #1,d1
            cmp.l $3005da84,d1
            bne rv_d1
            lsl.l #4,d0
            move.l d0,a0
            adda.l #$305fe11a,a0
            move.l (a0),d0
            cmp.l ZPF,d0
            bne rv_d1
            move.l ZPD,d0
            move.l d0,$3005db30
            move.l ZPS,d0
            move.l d0,RINGRD
rv_d1:      clr.b $3005da04             ; il firmware non aspetta la fine dei 12 frame ripetuti (0x3003170C: tempo fermo, tasti ignorati)
            move.l ZRV,d0
            btst #2,d0
            beq rv_d2
            move.l ZSV,d0               ; fine chiesta: a 1x, su un campione intero e allineati si lascia al firmware
            sub.l #$10000,d0
            or.l ZSF,d0
            bne rv_d2
            bsr rv_mod
            bne rv_d2
            clr.l ZRD
rv_d3:      clr.l ZRV
            moveq #0,d0
            rts
rv_d2:      moveq #1,d0
            rts
rv_d0:      move.l ZRV,d0               ; pausa, salto, loop, modo sicuro: percorso del firmware, da un blocco intero
            btst #2,d0
            beq rv_d4
            clr.l ZRV
rv_d4:      tst.l ZRD
            beq rv_d5
            clr.l ZRD
            bsr rv_mod
            move.l $3005db30,d0
            sub.l d1,d0
            move.l d0,$3005db30
rv_d5:      moveq #0,d0
            rts
; d1 = byte oltre l'ultimo multiplo di un blocco (336), Z = 1 se zero
rv_mod:     move.l $3005db30,d0
            sub.l #$30065a28,d0
            move.l #336,d1
            jsr $30057e08
            tst.l d1
            rts

; Pausa in USB (0x3003238E), al posto di move.l $3005dab0,-(sp): posizione prima che il firmware la porti 12 frame indietro
rv_pau:     move.l (sp)+,a1
            move.l $3005dab0,-(sp)
            move.l $3005db30,d0
            move.l d0,ZPD
            move.l RINGRD,d0
            move.l d0,ZPS
            lsl.l #4,d0
            move.l d0,a0
            adda.l #$305fe11a,a0
            move.l (a0),d0
            move.l d0,ZPF
            jmp (a1)

; Task del lettore, al posto di jsr $300438e8 (blocco di riserva se il DSP chiede da due giri e l'ISR non e' scattata).
rv_wd:      tst.l ZRV
            bne rv_w1
rv_wo:      jmp $300438e8
rv_w1:      move.b $80000003,d0
            and.l #4,d0
            bne rv_w0
            tst.b $30679853
            bne rv_w2
            moveq #1,d0
            move.b d0,$30679853
            rts
rv_w2:      tst.b $3005da21             ; blocco gia' in viaggio
            bne rv_w0
            bsr rv_dir
            beq rv_wo
            lea -24(sp),sp
            movem.l d3-d7,(sp)
            move.w sr,d0
            move.l d0,20(sp)
            move.w #$2700,sr
            moveq #1,d0
            move.b d0,$3005da21
            bsr rs_blk
            move.l 20(sp),d0
            move.w d0,sr
            movem.l (sp),d3-d7
            lea 24(sp),sp
rv_w0:      clr.b $30679853
            rts

; Slot che in avanti porta a d7 (ZRP) e primo byte valido di d7 (ZRT). Tabella del firmware a 0x305FE114, 16 byte per slot:
; +7 minuti, secondi, frame assoluti in BCD; +12 collegamento: 0 o -1 = nessuno; bit 31 = a fine slot si va a (campione << 16
; | slot); bit 31 = 0 = lo stesso visto dall'arrivo, slot di provenienza (li scrive a coppie 0x30030034/0x30030148).
; Senza collegamento e' lo slot prima, se i frame sono consecutivi; altrimenti nessuno (li' la storia finisce).
rv_prv:     move.l d7,ZRX
            move.l d7,d5
            dc.w $cafc,2352             ; mulu.w #2352,d5
            add.l #$30065a28,d5
            move.l d7,d0
            lsl.l #4,d0
            move.l d0,a0
            adda.l #$305fe120,a0        ; collegamento di d7
            moveq #-1,d6
            move.l (a0),d0
            ble rv_p2                   ; 0, -1 o collegamento in avanti
            and.l #$ffff,d0
            cmp.l #RINGLEN,d0
            bge rv_p9
            move.l d0,d1
            lsl.l #4,d1
            move.l d1,a1
            adda.l #$305fe120,a1
            move.l (a1),d1              ; la coppia deve tornare
            bpl rv_p2
            move.l d1,d3
            and.l #$ffff,d3
            cmp.l d7,d3
            bne rv_p2
            move.l d0,d6
            moveq #16,d3
            lsr.l d3,d1
            and.l #$7fff,d1
            lsl.l #2,d1
            add.l d1,d5
            bra rv_p9
rv_p2:      move.l d7,d4
            bne rv_p3
            move.l #RINGLEN,d4
rv_p3:      subq.l #1,d4                ; slot prima nell'anello
            move.l d4,d0
            lsl.l #4,d0
            move.l d0,a1
            adda.l #$305fe120,a1
            move.l (a1),d0
            bpl rv_p4
            addq.l #1,d0
            bne rv_p9                   ; collegato altrove: non viene da li'
rv_p4:      move.l -6(a0),d0            ; 00 mm ss ff
            move.l -6(a1),d3
            sub.l d3,d0
            subq.l #1,d0
            beq rv_p8
            and.l #$ff,d3
            cmp.l #$74,d3               ; frame 74 -> 0
            bne rv_p5
            tst.b -3(a0)
            beq rv_p8
            bra rv_p9
rv_p5:      subq.l #6,d0                ; x9 -> (x+1)0 in BCD
            bne rv_p9
rv_p8:      move.l d4,d6
rv_p9:      move.l d6,ZRP
            move.l d5,ZRT
            rts
; da qui a ds.b: codice del CUE (vedi zh_*, in coda), nello spazio lasciato libero dallo scratch
; punto CUE del firmware sullo slot del cue: come LOOP IN in play (0x3001BCF0-0x3001BDCC), ma con lo slot dato
zh_set:     lea $3005d855,a3
            move.l ZSPS,d0
            move.l d0,555(a3)           ; 3005DA80
            move.l d0,-(sp)
            jsr $3002cd9c               ; traccia dello slot
            addq.l #4,sp
            move.w d0,-25(a3)           ; 3005D83C
            moveq #1,d0
            move.l d0,ZHC
            move.b d0,6(a3)             ; 3005D85B: il punto c'e'
            move.b d0,39(a3)            ; 3005D87C: memoria del CUE da riempire
            moveq #-1,d0
            move.b d0,-46(a3)           ; 3005D827
            clr.b (a3)
            clr.b 7(a3)                 ; 3005D85C
            clr.b 2(a3)                 ; 3005D857
            clr.b 43(a3)                ; 3005D880
            clr.b 22(a3)                ; 3005D86B
            clr.w 341(a3)               ; 3005D9AA
            clr.l -(sp)
            clr.l -(sp)
            clr.l -(sp)
            pea $2
            pea $7
            jsr $30014a80
            lea 20(sp),sp
            rts
; CUE da fermo: zh_stop lascia db50 = 0x20 e il seguito lo chiede il gestore dello stato 3 (0x3003529C) in due giri del ciclo
; principale. Il tasto prima di allora porta il firmware in attesa, dove nessuno lo chiede piu': restavano i 42 settori.
zh_sx:      move.b $3005db50,d0
            btst #5,d0
            beq zsv_end                 ; chiesto: passaggio chiuso, poi il tasto
            addq.l #4,sp                ; non ancora: al giro dopo
            rts
; dissolvenza di 128 campioni sul posto: a1 = nuovo (e destinazione), a2 = vecchio. Mai oltre la fine dell'anello. Usa d0-d3/a1-a2
zh_x:       move.l a1,d0
            cmp.l #$305c7a28,d0
            bhi zh_x9
            move.l a2,d0
            cmp.l #$305c7a28,d0
            bhi zh_x9
            moveq #1,d3
zh_x1:      bsr zh_x2
            bsr zh_x2
            addq.l #1,d3
            cmp.l #129,d3
            bne zh_x1
zh_x9:      rts
zh_x2:      move.w (a2)+,d1
            dc.w $48c1                  ; ext.l d1
            move.w (a1),d0
            dc.w $48c0                  ; ext.l d0
            sub.l d1,d0
            dc.w $4c03,$0800            ; muls.l d3,d0
            asr.l #7,d0
            add.l d1,d0
            move.w d0,(a1)+
            rts
; posizione oltre la fine dello slot (si entra a meta' di uno slot e lo si supera nello stesso blocco): e' il successivo
rs_sl:      addq.l #1,RINGRD
            bra rs_00
            ds.b 2                      ; stessa lunghezza della 232: il codice dopo non si sposta
; ---------------------------------------------------------------------
; build 231: PLAY su un cue non pronto. L'RP (>= 2.66t117) lo legge come brano, dal primo settore, dietro ai blocchi gia' mandati. Con ZFMIN
; settori in fondo alla FIFO si passa; il firmware chiede il seguito (cue + settori copiati - 9), lo trova nella FIFO e continua da li'
; ---------------------------------------------------------------------
zsv_n:      move.l d1,d2
            jsr zb_fe                   ; build 238: vfifo_find, mai coi numeri stimati
            tst.l d0
            bmi zsv_r
            move.l #200,d2              ; ~2 s di giri del servo per tenere i primi PFN anche nel posto del cue
            move.l d2,ZSKC
            move.l VWSEQ,d7
            sub.l d0,d7
            and.l #$ffff,d7
            cmp.l #PFN,d7               ; cue gia' nella FIFO come seguito del brano: si copiano al massimo i soliti PFN
            ble zsv_p
            moveq #PFN,d7
zsv_p:      or.l #$80000000,d0          ; pf_adr: posto nella FIFO
            move.l d0,ZSPI
            moveq #ZFMIN,d0
            cmp.l d0,d7
            blt zsv_r
            bra zsv_o
pfa_f:      and.l #255,d0               ; blocco della FIFO
            move.l #STG,d1
            bra pfa_x
; un settore per giro del servo dalla FIFO al posto del cue lanciato: al salto dopo e' pronto come se l'avesse preparato l'RP
zsk_0:      jsr zb_xc                   ; build 238: l'aggiunta dopo i 42 settori, poi tst.l ZSKC
            beq pz_vpj
            lea -60(sp),sp
            movem.l d0-d7/a0-a6,(sp)
            bsr zsk_1
            movem.l (sp),d0-d7/a0-a6
            lea 60(sp),sp
            bra pz_vpj
zsk_1:      move.l ZSKC,d0
            subq.l #1,d0
            move.l d0,ZSKC
            tst.l VDON
            beq zsk_x
            move.l ZSPF,d2
            sub.l #150,d2
            lea PFT,a3
            moveq #0,d3
            moveq #6,d0
zsk_f:      cmp.l (a3),d2
            beq zsk_g
            addq.l #8,a3
            add.l #PFN,d3
            subq.l #1,d0
            bne zsk_f
            rts
zsk_g:      move.l 4(a3),d4
            cmp.l #PFN,d4
            blt zsk_c
            clr.l ZSKC
            rts
zsk_c:      add.l d4,d2
            jsr zb_fe                   ; build 238: vfifo_find, mai coi numeri stimati
            tst.l d0
            bmi zsk_x
            or.l #$80000000,d0
            bsr pf_adr
            move.l d0,a4
            add.l d4,d3
            move.l d3,d0
            bsr pf_adr
            move.l d0,a1
            move.l #147,d0
zsk_l:      move.l (a4)+,d1
            move.l d1,(a1)+
            move.l (a4)+,d1
            move.l d1,(a1)+
            move.l (a4)+,d1
            move.l d1,(a1)+
            move.l (a4)+,d1
            move.l d1,(a1)+
            subq.l #1,d0
            bne zsk_l
            addq.l #1,d4
            move.l d4,4(a3)
zsk_x:      rts
ZSKC:       dc.l 0

; ---------------------------------------------------------------------
; build 233: CUE sulla pagina dei cue. Prima simulava PAUSA e TRACK - (~2 s, un frammento di brano a ogni passaggio). Ora:
; - dal play il cue si copia nell'anello DOPO il brano gia' caricato (al massimo ZHK settori) e la lettura del DSP si sposta li' di colpo, al
;   blocco (~2 ms), con 3 ms di dissolvenza. Al rilascio, sempre, la lettura torna al campione esatto lasciato e lo scrittore riprende dopo la
;   scorta rimasta. Rilasciato prima del passaggio (cue non pronto): il brano prosegue e basta.
; - da fermo: carica solo il punto, muto: PLAY e passaggio come pz_sp, a uscita spenta, punto CUE del firmware sul cue e CUE vero: attesa.
; - in attesa sul cue scelto il tasto passa al firmware: suona dalla memoria finche' e' premuto.
; - cue con loop: al passaggio il cue diventa il punto IN del firmware e l'OUT lo da' cx_lp (LPON), come per i loop salvati. Loop in corso:
;   se ne esce col tasto RELOOP (~7 ms); al ritorno dal CUE temporaneo si riarma l'OUT, quindi il loop del brano si richiude da solo.
; ---------------------------------------------------------------------
; in RAM fuori zona (build2.py), sempre scritte prima dell'uso: ZHB ZHS ZHF ZHW ZH7 ZH7F ZH8 ZHA ritorno (byte, slot e frame assoluto,
; scrittore, storia); ZHO ZHI loop del brano alla pressione (frame dell'OUT, 0 = nessuno; slot dell'IN); ZHT cue scelto mentre CUESEL = 100;
; ZHTRK traccia; ZHP 1 = premuto in play, al rilascio si torna al brano; ZHVD destinazione degli originali (0 = inizio di ZSPS)
ZHM:        dc.l 0                      ; 0 fermo, 1 CUE premuto, 3 tasto passato al firmware, 4 ritorno chiesto all'RP
ZHU:        dc.l 0                      ; 1 = rilasciato (o, in 3, tasto gia' passato)
ZHC:        dc.l 0                      ; 1 = punto CUE gia' messo
ZHQ:        dc.l 0                      ; ora dell'ultimo CUE dato al firmware
ZHG:        dc.l 0                      ; da fermo, cue non ancora arrivato: ora della pressione (il PLAY aspetta)
ZHL:        dc.l 0                      ; lunghezza del loop del cue lanciato, finche' non e' armato
ZHV:        dc.l 0                      ; campioni sfumati al passaggio: copia degli originali e destinazione (0 = inizio di ZSPS)
ZHX:        dc.l 0                      ; tocco gia' rilasciato al passaggio: uscita spenta da quest'ora, fino all'attesa

; lancio (zsp_0): a0 = lunghezza del loop del cue. d1 conservato
zh_lz:      move.l (a0),d0
            move.l d0,ZHL
            clr.l ZHC
            rts
; loop del cue lanciato: IN e OUT armati appena il DSP e' sul cue
zh_li:      tst.l ZHL
            beq zh_r
            move.l ZSP,d0
            beq zh_l9                   ; passaggio annullato o caricamento di prima
            subq.l #3,d0
            bne zh_r
            move.l ZSPF,d0
            move.l d0,$3005da88         ; posizione del firmware ancora di prima del passaggio: cx_lp rinuncerebbe
            tst.l ZHC
            bne zh_l8
            bsr zh_set
zh_l8:      move.l ZSPF,d0
            add.l ZHL,d0
            bsr zh_lp
zh_l9:      clr.l ZHL
            rts
; OUT automatico al frame d0
zh_lp:      jsr zb_l0                   ; build 244: move.l d0,LPOUT, e il punto CUE per cui vale
            bsr zh_tr
            move.l d0,LPTRK
            moveq #1,d0
            move.l d0,LPON
            rts
zh_us:      moveq #1,d0                 ; Z = 1: USB (VDON = 1), non in modo sicuro
            sub.l VDON,d0
            or.l SAFEST,d0
            rts
zh_tm:      move.l MS,d0
            move.l d0,CUETM
            rts
zh_tr:      moveq #0,d0
            move.b $3005d83f,d0
            rts
zh_st:      moveq #0,d0
            move.b PLST,d0
            rts
; passaggio in attesa (zsv_1, stato non di play): in un loop se ne esce, anche se prima c'era ancora l'OUT finto
zh_w:       subq.l #4,d0
            bne zh_r
; tasto RELOOP/EXIT al firmware
zh_le:      tst.l INJMS
            bne zh_r
            move.l #$0200,d0
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
            rts
; partenza da fermo (zsp_0, al posto di move.l ZSPS,d1). Col cue non pronto il PLAY dato subito faceva sentire il brano fermo: si aspetta
; che i settori arrivino (CUEOP 6 con CUETM fresco = ct_op aspetta), al massimo ZHGMAX ms
zh_i:       move.l ZSPS,d1
            cmp.l #3,d1
            beq zh_r
            bsr zh_pr
            beq zsp_b
            moveq #6,d0
            move.l d0,CUEOP
            move.l MS,d0
            or.l #1,d0
            move.l d0,ZHG
            rts
; Z = 1: settori del cue (ZSPF) pronti. Usa d0/d2/a0
zh_pr:      move.l ZSPF,d0
            sub.l #150,d0
            lea PFT,a0
            moveq #6,d2
zh_pr1:     cmp.l (a0)+,d0
            beq zh_pr2
            addq.l #4,a0
            subq.l #1,d2
            bne zh_pr1
            moveq #1,d0
            rts
zh_pr2:     move.l (a0),d0
            moveq #ZPMIN,d2
            cmp.l d2,d0
            blt zh_pr3
            moveq #0,d0
zh_pr3:     rts
zh_gi:      bsr zh_tm
            tst.l ZSP
            beq zh_g9
            tst.l VDON
            beq zh_g9
            bsr zh_st
            move.l d0,d1
            subq.l #5,d0
            beq zh_gi1
            subq.l #1,d0
            bne zh_g8
zh_gi1:     bsr zh_pr
            beq zh_g7
            move.l MS,d0
            jsr zb_zg                   ; build 238: sub.l ZHG,d0, e senza neanche un settore si resta in attesa in pausa
            cmp.l #ZHGMAX,d0
            blt zh_r
zh_g7:      bsr zh_g8
            bra zsp_b
zh_g8:      moveq #9,d0
            move.l d0,CUEOP
zh_g9:      clr.l ZHG
            rts
zh_xi:      bsr zh_st
            subq.l #6,d0
            beq zh_x0                   ; attesa: l'uscita la riaccende il firmware
            move.l MS,d0
            sub.l ZHX,d0
            cmp.l #400,d0
            blt zh_r
zh_xo:      jsr $3002d004
zh_x0:      clr.l ZHX
            rts

; conferma sulla pagina (pz_sp, tick)
zh_p:       bsr zh_re
            tst.l CPLAYGO
            beq zh_c
            move.l ZHM,d0
            subq.l #3,d0
            bne zh_p1
            tst.l ZHU                   ; CUE tenuto dal firmware + PLAY: resta in play, come in origine
            beq zh_p1
            clr.l CPLAYGO
            moveq #3,d0
            move.l d0,INJ
            bra zh_cb
zh_p1:      move.l ZHM,d0
            clr.l ZHM
            subq.l #1,d0
            bne zh_p2
            bsr zh_tgt                  ; PLAY con lo stesso CUE ancora premuto: il cue prosegue, senza ripartire
            cmp.l ZSPF,d1
            bne zh_p2
            clr.l CPLAYGO
zh_cb:      clr.l CUEOP
            rts
zh_p2:      bsr zh_st                 ; loop in corso: se ne esce, poi come dal play
            subq.l #4,d0
            bne zsp_a
            bsr zh_us
            bne zsp_a
            bsr zh_le
            moveq #3,d0
            bra zsp_0
zh_c:       move.l ZHM,d0
            subq.l #1,d0
            bne zh_ca
            bsr zh_tgt
            cmp.l ZSPF,d1
            bne zh_ca
            tst.l ZHP                   ; ripremuto prima del ritorno (il loop del cue ci mette fino a 100 ms): il cue prosegue, il
            beq zh_cb                   ; punto da riprendere resta quello del brano
            clr.l ZHU
            bra zh_cb
zh_ca:      jsr zb_ca                   ; build 243: clr.l ZHM, ma con un ritorno ancora da fare prima si torna al brano
            bsr zh_us
            bne zh_r
            bsr zh_st
            subq.l #3,d0                ; 3 play, 4 loop, 5 pausa, 6 attesa
            subq.l #4,d0
            bhs zh_r
            clr.l ZHU
            bsr zh_tr
            move.l d0,ZHTRK
            bsr zh_tgt
            bsr zh_st
            subq.l #6,d0
            beq zh_c2
            move.l MS,d0                ; ripremuto prima che il firmware sia in attesa
            sub.l ZHQ,d0
            cmp.l #300,d0
            bhs zh_c3
zh_c2:      move.l $305fe0dc,d0
            cmp.l d0,d1
            bne zh_c3
            clr.l CUEOP
            moveq #3,d0
            move.l d0,ZHM
zh_r:       rts
; d1 = frame assoluto del cue scelto
zh_tgt:     move.l CUESEL,d1
            lsl.l #2,d1
            lea CUEPOS,a0
            adda.l d1,a0
            move.l (a0),d1
            bsr zh_tr
            jsr zb_tc                   ; build 241: come in zsp_0
            add.l d0,d1
            rts
zh_c3:      moveq #1,d0
            move.l d0,ZHM
            moveq #0,d1
            clr.l ZHO
            bsr zh_st
            subq.l #4,d0
            bhi zh_c4
            bne zh_c6
            bsr zh_le
            move.l $305fe0f8,d0         ; ultimo frame compreso: LPOUT e' quello dopo
            addq.l #1,d0
            bra zh_c7
zh_c6:      tst.l LPON
            beq zh_c8
            move.l LPOUT,d0
zh_c7:      move.l d0,ZHO
zh_c8:      jsr cue_sv                  ; punto CUE dell'utente da parte
            moveq #3,d0
            moveq #1,d1
            bra zh_c5
zh_c4:      addq.l #4,d0
            moveq #1,d2
            move.l d2,ZHU               ; da fermo il rilascio non conta. d0 = stato, serve a zsp_0
zh_c5:      jsr zb_hp                   ; build 238: move.l d1,ZHP, e nessun PLAY in sospeso
            bra zsp_0

; giro del servo, prima di zsv_0
zh_0:       jsr zb_at                   ; build 241: move.l ZHM,d0, dopo che decoder e lettore hanno finito il giro
            or.l ZHG,d0
            or.l ZHX,d0
            or.l ZHL,d0
            or.l ZHV,d0
            beq zsv_0
            lea -60(sp),sp
            movem.l d0-d7/a0-a6,(sp)
            tst.l ZHG
            beq zh_01
            bsr zh_gi
zh_01:      bsr zh_li
            bsr zh_v
            tst.l ZHX
            beq zh_02
            bsr zh_xi
zh_02:      tst.l ZHM
            beq zh_03
            bsr zh_1
zh_03:      movem.l (sp),d0-d7/a0-a6
            lea 60(sp),sp
            bra zsv_0
zh_1:       bsr zh_us
            bne zh_off
            jsr zb_1                    ; build 238: un settore di brano dopo la riserva, poi move.l ZHM,d0
            subq.l #3,d0
            beq zh_k
            subq.l #1,d0
            beq zh_l
            bsr zh_st                 ; TRACK col CUE premuto: vale il tasto, niente ritorno
            subq.l #2,d0
            beq zh_off
            tst.l ZHP
            bne zh_1b
            subq.l #1,d0                ; d0 = stato - 2
            bne zh_1b
            jsr $3002d050               ; punto caricato da fermo, muto fino all'attesa. L'uscita spenta ferma anche la lettura: niente
            clr.b $3005da04             ; attesa della fine dei frame ripetuti (0x3003165A) ne' dello slot collegato
            move.l RINGRD,d0
            bsr zsv_e
            moveq #-1,d0
            move.l d0,12(a5)
            move.l MS,d0
            or.l #1,d0
            move.l d0,ZHX
zh_1b:      tst.l ZSP
            bne zh_1d
            tst.l CUEOP                 ; cue mai arrivato: lo carica la via lunga (zsv_old), ZHS e ZHF non valgono
            bne zh_off
            bra zh_1a
zh_1d:
            jsr zb_on                   ; build 238: move.l RAWK,d0 (PLAY durante il passaggio: ct_mode non lo vede, il cue prosegue); da fermo l'uscita si accende solo sul cue
            btst #1,d0
            bne zh_on
zh_1a:      tst.l ZHU
            bne zh_a
            jsr zb_rk                   ; build 241: move.l RAWK,d0, e il rilascio solo se zb_at ha dato via libera
            btst #0,d0
            bne zh_r
            moveq #1,d0
            move.l d0,ZHU
            jsr zb_z1                   ; build 238: rilascio prima del passaggio, poi move.l ZSP,d0
            subq.l #1,d0
            bne zh_a
            bsr zh_end                  ; rilasciato prima del passaggio
            bra zh_off
zh_a:       bsr zh_st
            subq.l #4,d0
            beq zh_le                   ; loop del cue in corso: prima se ne esce
            bsr zh_ok
            bne zh_r
            bsr zh_tr
            jsr zb_tk                   ; build 238: cmp.l ZHTRK,d0, ma un cue che passa la fine della sua traccia torna al brano
            bne zh_off
            tst.l ZHP
            bne zh_ret
            tst.l ZHC
            beq zh_set
            move.b $3005d81f,d0         ; il firmware non ha ancora confermato il punto: rifiuterebbe il tasto
            dc.w $49c0                  ; extb.l d0
            addq.l #1,d0
            beq zh_r
            bsr zh_sg                   ; non prima che il firmware abbia chiesto il seguito
            moveq #1,d0                 ; CUE dal play: attesa sul punto, muta, dalla memoria
            move.l d0,INJ
            moveq #ZHKEY,d0
            move.l d0,INJMS
            move.l MS,d0
            move.l d0,ZHQ
zh_off:     clr.l ZHM
            rts
; Z = 1: il DSP suona il cue. Senza passaggio (caricamento di prima, tasti dell'utente) si lascia perdere
zh_ok:      move.l ZSP,d0
            subq.l #3,d0
            beq zh_o9
            addq.l #3,d0
            bne zh_o9                   ; passaggio in corso
            tst.l CUEOP
            bne zh_o1
            bsr zh_st
            subq.l #3,d0
            beq zh_o9
            tst.l ZHP
            bne zh_o1
            subq.l #2,d0                ; da fermo, PLAY non ancora partito
            subq.l #2,d0
            bcs zh_o9
zh_o1:      clr.l ZHM
            moveq #1,d0
zh_o9:      rts
zh_od:      move.l ZHM,d0
            subq.l #1,d0
            bne zh_oc
            tst.l ZHP
            bne zh_oc
            clr.l ZHM
            bsr zsv_end
            bsr zh_st
            subq.l #3,d0
            beq zsp_p
            rts
zh_on:      clr.l ZHM                   ; PLAY durante il passaggio muto: uscita accesa subito
            bra zh_xo
zh_oc:      moveq #1,d0
            move.l d0,CUEOP
            rts
zh_sg:      tst.l ZSP                   ; 0 = scaduti i 300 ms di zsv_3 (seguito che non serve: fine disco, tutto in memoria)
            bne zh_sx
zh_end:     tst.l ZSP
            beq zh_r
            bra zsv_end
; tasto passato al firmware, in attesa sul cue
zh_k:       move.l RAWK,d0
            btst #0,d0
            bne zh_k1
            tst.l ZHU
            beq zh_off
            clr.l INJ
            clr.l INJMS
            bra zh_off
zh_k1:      tst.l ZHU
            bne zh_k2
            tst.l INJMS                 ; il CUE di prima deve risultare rilasciato
            bne zh_r
            move.l MS,d0
            sub.l ZHQ,d0
            cmp.l #ZHKEY+30,d0
            bcs zh_r
            bsr zh_st
            subq.l #6,d0
            bne zh_r
            tst.b $3005d87c
            bne zh_r
            moveq #1,d0
            move.l d0,ZHU
            move.l d0,INJ
zh_k2:      moveq #INJHOLD,d0
            move.l d0,INJMS
            rts

; passaggio al cue (zsv_o, al posto di moveq #-1,d3 / jsr $30042f2c). d5 = slot in lettura, d7 = settori pronti
zh_j:       move.l ZSPI,d0
            bsr pf_adr
            jsr zb_jv                   ; build 242: move.l d0,ZHV / clr.l ZHVD, e gli originali del ritorno di prima restano da rimettere
            nop
            nop
            nop
            move.l ZHM,d0               ; col CUE la lettura si sposta sul cue, anche da fermo
            subq.l #1,d0
            beq zh_g
zh_jn:      moveq #-1,d3
            jsr zb_an                   ; build 241: jsr $30042f2c, e la rilettura in corso si chiude
            bra zsv_o2
zh_g:       bsr zh_stop
            move.l RINGWR,d0
            sub.l d5,d0
            bge zh_g1
            add.l #RINGLEN,d0
zh_g1:      jsr zb_g                    ; build 238: riserva tenuta, posto per il brano in arrivo e ZHW; d5 = primo slot del cue
            nop
            nop
            nop
            nop
            nop
zh_g2:      nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            move.l d5,ZSPS
            move.l d7,ZSPN
            bsr zh_tm
            move.l ZSPI,d0              ; zsv_c sfuma col contenuto dello slot: ci si mette il cue stesso
            bsr pf_adr
            move.l d0,a0
            move.l d5,d0
            bsr rs_bas
            move.l d0,a1
            bsr zh_cp
            move.l ZSPF,d4
            bsr zsv_c
            move.w sr,d6
            move.w #$2700,sr
            move.l $3005db30,a2
            move.l a2,ZHB
            bsr rv_mod                  ; su un blocco da 84 campioni (meno di 2 ms prima): il firmware legge cosi'
            sub.l d1,ZHB
            move.l RINGRD,d0
            move.l d0,ZHS
            bsr zh_fr
            move.l d0,ZHF
            move.l $3005da7c,d0
            move.l d0,ZH7
            bsr zh_fr
            move.l d0,ZH7F
            move.l $3005da84,d0
            move.l d0,ZH8
            move.l $3005dab0,d0
            move.l d0,ZHA
            jsr zb_lp                   ; build 238: primo slot del cue, o lo stesso punto se la lettura c'e' gia' dentro
            nop
            nop
            nop
            nop
            move.l d5,d1
            move.l d5,d2
            move.l d5,d3
zh_sw:      move.l d5,RINGRD            ; a1 = byte, d5 = slot, d1-d3 = storia; a2 = byte che si lascia; d6 = sr
            move.l a1,$3005db30
            move.l d1,$3005da7c
            move.l d2,$3005da84
            move.l d3,$3005dab0
            bsr zh_x
            move.w d6,sr
            rts
; ritorno al brano
zh_ret:     jsr zb_rt           ; build 241: move.l $305fde8c,d0, e solo se zb_at ha dato via libera
                                        ; come zsv_o: play senza passaggi in corso (0x305FDE8D 0x10 o 0x11, 8E = 0, 8F = 3)
            and.l #$00feffff,d0
            cmp.l #$00100003,d0
            bne zh_r
            move.l ZHS,d0
            bsr zh_fr
            cmp.l ZHF,d0
            bne zh_lost
            bsr zh_end
            clr.l ZHM
            bsr zh_stop
            bsr zh_rit
            jsr zb_rc                   ; build 242: move.l ZHF,d0 / move.l d0,$3005da88, e copia dei campioni sfumati
            nop
            nop
            nop
            tst.l ZHC
            beq zh_rl
            lea ZHSV,a0                 ; il cue con loop aveva spostato il punto CUE: torna quello dell'utente, con la sua memoria
            lea $305fe0dc,a1
            moveq #14,d1
            bsr zh_cp1
            lea -28(a0),a0              ; OUT anche nella copia che usa il RELOOP (0x3002DDCA)
            lea $305fdfbc,a1
            moveq #7,d1
            bsr zh_cp1
            jsr cue_rs
            clr.b $3005d9cd             ; copia per il cue temporaneo in attesa: annullata
            clr.b $3005d9cf
zh_rl:      move.l ZHO,d0
            beq zh_r
            bra zh_lp
zh_rit:     jsr zb_rb                   ; build 242: originali da parte in ZHBK (a1). Prima nello slot ZHW + 1, dove lo scrittore arrivava prima che si rimettessero
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            move.l ZHB,a0
            move.l a0,d0
            move.l d0,ZHVD
            clr.l ZHV
            cmp.l #$305c7a28,d0         ; come zh_x: li' niente dissolvenza
            bhi zh_n4
            move.l a1,ZHV
            bsr zh_cp
zh_n4:      move.w sr,d6
            move.w #$2700,sr
            jsr zb_rit                  ; build 238: clr.l LPON, e il prossimo seek e' il ritorno
            move.l ZHW,d0
            move.l d0,RINGWR
            move.l $3005db30,a2
            move.l ZHS,d5
            move.l ZH7,d0
            bsr zh_fr
            cmp.l ZH7F,d0
            bne zh_n1
            move.l ZH7,d1
            move.l ZH8,d2
            move.l ZHA,d3
            bra zh_n2
zh_n1:      move.l d5,d1                ; storia gia' riscritta: comincia dal punto di ritorno
            move.l d5,d2
            move.l d5,d3
zh_n2:      move.l ZHB,a1
            bra zh_sw
; suonati i campioni sfumati, si rimettono gli originali: in un loop o col CUE del firmware ripassano a ogni giro
zh_v:       jsr zb_v                    ; build 242: tst.l ZHV, e gli originali di un ritorno (ZHVD diverso da 0) si rimettono li'
            beq zh_r
            move.l ZSP,d0
            beq zh_v1
            subq.l #3,d0
            bne zh_r
zh_v1:      move.l ZHVD,d1
            bne zh_v2
            move.l ZSPS,d0
            bsr rs_bas
            move.l d0,d1
            bra zh_v3
zh_v2:      move.l RINGWR,d0            ; copia gia' riscritta
            cmp.l ZHW,d0
            bne zh_v9
zh_v3:      move.l $3005db30,d0
            sub.l d1,d0
            cmp.l #512,d0
            bcs zh_r
            move.l ZHV,a0
            move.l d1,a1
            bsr zh_cp
zh_v9:      clr.l ZHV
            rts
zh_cp:      moveq #64,d1
            add.l d1,d1
zh_cp1:     move.l (a0)+,d0
            move.l d0,(a1)+
            subq.l #1,d1
            bne zh_cp1
            rts
; tenuto cosi' a lungo che lo scrittore e' tornato sul punto: si passa come a un cue letto dall'RP (CUESEL 100 = punto di ritorno)
zh_lost:    jsr zb_ls                   ; build 238: moveq #4,d0 / move.l d0,ZHM, e la richiesta si ripete finche' non arriva (zb_tt)
            nop
            bsr zh_end
            move.l ZHF,d0
            move.l d0,ZSPF
            bsr zh_tm
            move.l CUESEL,d0
            move.l d0,ZHT
            moveq #100,d0
            move.l d0,CUESEL
            moveq #2,d0
            move.l d0,CPLAYQ
            moveq #1,d0
            move.l d0,CPLAYGO
            move.l d0,ZSP
            bra zh_g8
zh_l:       move.l ZSP,d0               ; l'RP ha visto la richiesta, o il passaggio e' finito: di nuovo il cue scelto
            subq.l #1,d0
            bne zh_l1
            move.l MS,d0
            sub.l CUETM,d0
            cmp.l #300,d0
            bcs zh_r
zh_l1:      bsr zh_re
            bra zh_off
zh_re:      move.l CUESEL,d0
            moveq #100,d1
            cmp.l d1,d0
            bne zh_r
            move.l ZHT,d0
            move.l d0,CUESEL
            rts
; lettura in corso chiusa come a fine finestra, la VM aspetta il seek del firmware
zh_stop:    jsr zb_an                   ; build 241: jsr $30042f2c, e la rilettura in corso si chiude
            moveq #$20,d0
            move.b d0,$3005db50
            moveq #1,d0
            move.l d0,VPAUSE
            rts
; d0 = slot -> d0 = frame assoluto (firmware). Usa d1/a0-a1
zh_fr:      move.l a2,-(sp)
            move.l d0,-(sp)
            jsr $3002eb20
            addq.l #4,sp
            move.l (sp)+,a2
            rts
            nop                         ; rs_* agli indirizzi della 233
; ---------------------------------------------------------------------
; build 233: ricampionatore dello scratch (vedi rv_*).
; ---------------------------------------------------------------------
rs_un:      move.l RXLEN,d1
            subq.l #3,d1
            blt rs_ur
            moveq #0,d1
            move.b RXBUF,d1
            beq rs_u0
            btst #2,d1
            beq rs_u1
            clr.l ZSV                   ; disco fermo
            bra rs_u2
rs_u1:      tst.l ZRV
            bne rs_u2
            move.l #$10000,d0           ; dal play normale: a 1x, sul campione di db30
            move.l d0,ZSV
            move.l $3005db30,d0
            move.l d0,ZRB
            clr.l ZSF
            clr.l ZSL
            moveq #-1,d0
            move.l d0,ZRX
rs_u2:      moveq #0,d0
            move.b RXBUF+1,d0
            lsl.l #8,d0
            move.b RXBUF+2,d0
            dc.w $48c0                  ; ext.l d0
            lsl.l #4,d0
            cmp.l #$40000,d0
            ble rs_u3
            move.l #$40000,d0
rs_u3:      cmp.l #-$40000,d0
            bge rs_u4
            move.l #-$40000,d0
rs_u4:      move.l d0,ZST
            and.l #3,d1
            move.l ZRV,d0
            and.l #2,d0                 ; ripartenza dalla pausa non ancora avvenuta: resta
            or.l d0,d1
            move.l d1,ZRV
rs_ur:      rts
rs_u0:      move.l #$10000,d0
            move.l d0,ZST
            move.l ZRV,d0
            beq rs_ur
            btst #1,d0
            bne rs_u5
            moveq #5,d0
            move.l d0,ZRV
            rts
rs_u5:      clr.l ZRV
            rts

; Un blocco: legge e scrive db30/da74/ZSF/ZSV. d0 = 1 in avanti, 0 indietro o fermo. Usa d0-d1/d3-d7/a0-a1, salva il resto.
; d7 = slot, d2 = posizione dal primo campione dello slot x 65536, a0 = base (campione 0 dello slot), d5-d6 = campioni toccati,
; d4 = primo campione valido, a2 = passo, a4 = variazione del passo per campione.
rs_blk:     lea -16(sp),sp
            movem.l d2/a2-a4,(sp)
            moveq #1,d0
            move.l d0,ZRD
            clr.l ZRE
rs_00:      move.l RINGRD,d7
            move.l $3005db30,d2
            cmp.l ZRB,d2                ; posizione cambiata da fuori: si riparte da li', subito alla velocita' chiesta
            beq rs_0
            move.l ZST,d0
            move.l d0,ZSV
            clr.l ZSF
            moveq #-1,d0
            move.l d0,ZRX
rs_0:       cmp.l ZRX,d7
            beq rs_1
            bsr rv_prv
rs_1:       move.l d7,d0
            bsr rs_bas
            move.l d0,a0
            move.l ZRT,d4
            sub.l d0,d4
            asr.l #2,d4
            sub.l d0,d2
            bmi rs_ho
            cmp.l #2352,d2
            bhi rs_sl
            lsr.l #2,d2
            cmp.l d4,d2                 ; mai prima del primo campione valido: RSBUF contiene 338 campioni
            bge rs_0a
            move.l d4,d2
rs_0a:
            moveq #16,d1
            lsl.l d1,d2
            or.l ZSF,d2
; velocita' alla fine del blocco: un quarto della distanza da quella chiesta
            move.l ZST,d0
            tst.l ZSP                   ; passaggio a un cue in corso: 1x
            beq rs_2
            move.l #$10000,d0
rs_2:       cmp.l #$10000,d0
            ble rs_3
            bsr rs_ava                  ; sopra 1x solo con piu' di 40 settori davanti, fino a 4x con 136
            sub.l #40,d1
            bge rs_2a
            moveq #0,d1
rs_2a:      moveq #11,d3
            lsl.l d3,d1
            add.l #$10000,d1
            cmp.l d1,d0
            ble rs_3
            move.l d1,d0
rs_3:       move.l ZSV,d3               ; d3 = velocita' iniziale, d1 = finale
            move.l d0,d1
            sub.l d3,d0
            cmp.l #1024,d0
            bge rs_4
            cmp.l #-1024,d0
            bgt rs_5
rs_4:       asr.l #2,d0
            move.l d3,d1
            add.l d0,d1
rs_5:       move.l d1,ZSW
            cmp.l #$10000,d3
            bne rs_a
            cmp.l d1,d3
            bne rs_a
            move.l ZRV,d0
            btst #2,d0
            beq rs_a
; fine chiesta e siamo a 1x: prima un campione intero, poi un campione in piu' o in meno per blocco fino all'allineamento
            move.l d2,d0
            add.l #$540000,d0
            move.l d0,ZRE
            move.l ZSF,d5
            beq rs_6
            sub.l d5,d0
            move.l d0,ZRE
            dc.w $cafc,780              ; mulu.w #780,d5: f / 84
            moveq #16,d0
            lsr.l d0,d5
            sub.l d5,d3
            bra rs_9
rs_6:       bsr rv_mod
            beq rs_9
            move.l #780,d0
            move.l #$10000,d5
            cmp.l #168,d1
            bgt rs_8
            move.l #-780,d0
            move.l #-$10000,d5
rs_8:       add.l d0,d3
            add.l d5,ZRE
rs_9:       move.l d3,d6                ; passo costante per il blocco; la velocita' resta 1x
            move.l d3,a2
            suba.l a4,a4
            bra rs_c
rs_a:       move.l d3,a2
            move.l d1,d6
            sub.l d3,d1
            move.l #780,d0
            dc.w $4c00,$1800            ; muls.l d0,d1
            moveq #16,d0
            asr.l d0,d1
            move.l d1,a4
; campioni toccati: d5 = primo, d6 = ultimo (+1 per l'interpolazione)
rs_c:       move.l d3,d5                ; d5 = minore, d6 = maggiore delle due velocita', con lo zero
            cmp.l d6,d3
            ble rs_d
            move.l d6,d5
            move.l d3,d6
rs_d:       tst.l d5
            ble rs_e
            moveq #0,d5
rs_e:       tst.l d6
            bge rs_f
            moveq #0,d6
rs_f:       moveq #84,d0
            dc.w $4c00,$5800            ; muls.l d0,d5
            dc.w $4c00,$6800            ; muls.l d0,d6
            add.l d2,d5
            add.l d2,d6
            moveq #16,d0
            asr.l d0,d5
            asr.l d0,d6
            addq.l #1,d6
            cmp.l d4,d5
            blt rs_bk
            cmp.l #587,d6
            bgt rs_fw
; ciclo: 84 campioni, interpolazione lineare a 14 bit sui due canali
rs_go:      move.l #$3067d0a4,a1        ; buffer del firmware per i blocchi a cavallo di due slot
            lea 336(a1),a3
rs_l:       move.l d2,d0
            dc.w $4840                  ; swap d0
            dc.w $48c0                  ; ext.l d0
            dc.w $2a30,$0c00            ; move.l (a0,d0.l*4),d5
            dc.w $2c30,$0c04            ; move.l 4(a0,d0.l*4),d6
            moveq #0,d3
            move.w d2,d3
            lsr.l #2,d3
            move.l #16384,d1
            sub.l d3,d1
            move.l d5,d0                ; destro (parola bassa)
            dc.w $c1c1                  ; muls.w d1,d0
            move.l d6,d7
            dc.w $cfc3                  ; muls.w d3,d7
            add.l d7,d0
            lsl.l #2,d0
            dc.w $4840                  ; swap d0
            dc.w $4845                  ; swap d5: sinistro
            dc.w $cbc1                  ; muls.w d1,d5
            dc.w $4846                  ; swap d6
            dc.w $cdc3                  ; muls.w d3,d6
            add.l d6,d5
            lsl.l #2,d5
            move.w d0,d5
            move.l d5,(a1)+
            add.l a2,d2
            adda.l a4,a2
            cmpa.l a3,a1
            bne rs_l
            move.l d5,ZSL
            move.l ZRE,d0
            beq rs_n
            move.l d0,d2
; posizione d'arrivo: slot e campione
rs_n:       move.l RINGRD,d7
            move.l d2,d1
            dc.w $4841                  ; swap d1
            dc.w $48c1                  ; ext.l d1
            cmp.l #588,d1
            blt rs_n1
            sub.l #588,d1
            add.l ZRO,d1
            move.l ZRN,d7
            bra rs_n2
rs_n1:      cmp.l d4,d1
            bge rs_n2
            sub.l d4,d1
            add.l #588,d1
            move.l ZRP,d7
rs_n2:      move.l d7,RINGRD
            move.l d7,d0
            bsr rs_bas
            lsl.l #2,d1
            add.l d1,d0
            move.l d0,$3005db30
            move.l d0,ZRB
            and.l #$ffff,d2
            move.l d2,ZSF
            move.l ZSW,d0
            move.l d0,ZSV
rs_tx:      jsr $30042f48
            moveq #84,d0
            move.l d0,-(sp)
            pea $3067d0a4
            jsr $30042f7c
            addq.l #8,sp
            movem.l (sp),d2/a2-a4
            lea 16(sp),sp
            move.l ZSV,d0
            bgt rs_x1
            moveq #0,d0
            rts
rs_x1:      moveq #1,d0
            rts
; fine della storia o anello vuoto: ultimo campione ripetuto (niente scatto), posizione ferma
rs_ho:      move.l ZSL,d0
            move.l #$3067d0a4,a1
            moveq #42,d1
rs_h1:      move.l d0,(a1)+
            move.l d0,(a1)+
            subq.l #1,d1
            bne rs_h1
            clr.l ZSV
            bra rs_tx
; si passa allo slot dopo: collegamento del firmware (bit 31, campione << 16 | slot; -1 = nessuno), fine dell'anello o il seguente
rs_fw:      jsr lp_fw                   ; build 236: rs_ava - 3, o salto a IN
            blt rs_ho
            move.l d7,d0
            lsl.l #4,d0
            move.l d0,a1
            adda.l #$305fe120,a1
            move.l (a1),d0
            moveq #0,d1
            move.l d7,d3
            addq.l #1,d3
            cmp.l #RINGLEN,d3
            blt rs_w1
            moveq #0,d3
rs_w1:      tst.l d0
            bge rs_w2
            cmp.l #-1,d0
            beq rs_w2
            move.l d0,d3
            and.l #$ffff,d3
            moveq #16,d1
            lsr.l d1,d0
            and.l #$7fff,d0
            move.l d0,d1
rs_w2:      move.l d3,ZRN
            move.l d1,ZRO
            move.l d3,d0
            sub.l d7,d0
            subq.l #1,d0
            or.l d1,d0
            beq rs_go                   ; di seguito in memoria
            move.l d5,d0                ; altrimenti si compongono i due pezzi in RSBUF
            lsl.l #2,d0
            move.l a0,a3
            adda.l d0,a3
            move.l d3,-(sp)
            move.l #588,d3
            sub.l d5,d3
            move.l #RSBUF,a1
            bsr rs_cp
            move.l (sp)+,d0
            bsr rs_bas
            lsl.l #2,d1
            add.l d1,d0
            move.l d0,a3
            move.l d6,d3
            sub.l #587,d3
            bra rs_z
; si passa allo slot prima (rv_prv), se la storia c'e'
rs_bk:      jsr lp_bk                   ; build 236: da7c, o ritorno a OUT
            beq rs_ho
            move.l ZRP,d3
            bmi rs_ho
            move.l RINGWR,d0
            sub.l d3,d0
            bge rs_b1
            add.l #RINGLEN,d0
rs_b1:      cmp.l #1950,d0              ; oltre 2000 il firmware butta tutto l'anello (0x30036D00)
            bhi rs_ho
            move.l d7,d0
            subq.l #1,d0
            sub.l d3,d0
            or.l d4,d0
            beq rs_go
            move.l d3,d0
            addq.l #1,d0
            bsr rs_bas
            move.l d4,d3
            sub.l d5,d3
            move.l d3,d1
            lsl.l #2,d1
            sub.l d1,d0
            move.l d0,a3
            move.l #RSBUF,a1
            bsr rs_cp
            move.l d4,d0
            lsl.l #2,d0
            move.l a0,a3
            adda.l d0,a3
            move.l d6,d3
            sub.l d4,d3
            addq.l #1,d3
rs_z:       bsr rs_cp
            lsl.l #2,d5
            move.l #RSBUF,a0
            suba.l d5,a0
            bra rs_go
; d3 campioni da (a3) a (a1)
rs_cp:      tst.l d3
            ble rs_cr
rs_c1:      move.l (a3)+,d0
            move.l d0,(a1)+
            subq.l #1,d3
            bne rs_c1
rs_cr:      rts
; d0 = slot -> indirizzo del primo campione
rs_bas:     dc.w $c0fc,2352             ; mulu.w #2352,d0
            add.l #$30065a28,d0
            rts
; d1 = settori scritti davanti alla lettura (d7)
rs_ava:     move.l RINGWR,d1
            sub.l d7,d1
            bge rs_av
            add.l #RINGLEN,d1
rs_av:      rts
