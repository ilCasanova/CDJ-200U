; =====================================================================
; CDJ-200 v1.40 - patch fase 1 + aggiornamento da USB (build 2): collegamento binario con l'RP2350 su CN106
; Codice eseguito in SDRAM (RCODE), copiato dalla flash all'avvio da pcopy.
; Tutte le routine salvano i registri che usano (sono chiamate da hook).
; =====================================================================

; ---------------------------------------------------------------------
; ISR UART1 (CN106), sostituisce 0x30009ef4. Chiamata come funzione C.
; ---------------------------------------------------------------------
isr:        lea -48(sp),sp
            movem.l d0-d7/a0-a3,(sp)
isr_rx:     tst.l RXDMA                 ; ricezione a DMA: l'ISR serve solo la trasmissione
            bne isr_tx
            move.b USR,d0
            move.l d0,d1
            and.l #$70,d1               ; errori: overrun/parita'/framing
            beq isr_rx1
            moveq #$40,d1               ; UCR: reset error status
            move.b d1,UCR
            addq.l #1,RXERR
isr_rx1:    btst #0,d0                  ; RxRDY
            beq isr_tx
            moveq #0,d1
            move.b URB,d1
            bsr rx_byte
            bra isr_rx
isr_tx:     move.w sr,d6
            move.w #$2700,sr
it_lp:      move.l TXT,d2
            cmp.l TXH,d2
            beq it_empty
            move.b USR,d0
            btst #2,d0                  ; TxRDY
            beq it_out
            lea TXBUF,a0
            move.b 0(a0,d2),d0
            move.b d0,UTB
            addq.l #1,d2
            and.l #TXMASK,d2
            move.l d2,TXT
            bra it_lp
it_empty:   moveq #2,d0                 ; solo RX (0 con la ricezione a DMA)
            tst.l RXDMA
            beq it_e1
            moveq #0,d0
it_e1:      move.b d0,UIMR
            clr.b $305d1654             ; "trasmissione finita" per il firmware
it_out:     move.w d6,sr
            movem.l (sp),d0-d7/a0-a3
            lea 48(sp),sp
            rts

; ---------------------------------------------------------------------
; Parser di frame: d1 = byte ricevuto. Usa d0,d2,d3,a0.
; ---------------------------------------------------------------------
rx_byte:    move.l RXST,d2
            bne rb1
            cmp.l #$a5,d1
            bne rb_ret
            move.l #$ffff,d0
            move.l d0,RXCRC
            moveq #1,d0
            move.l d0,RXST
            rts
rb1:        move.l RXCRC,d0
            cmp.l #5,d2
            bge rb_crc
            move.l d2,d3
            bsr crc_upd
            move.l d0,RXCRC
            cmp.l #1,d3
            bne rb2
            move.l d1,RXTYPE
            moveq #2,d0
            move.l d0,RXST
            rts
rb2:        cmp.l #2,d3
            bne rb3
            move.l d1,RXLEN
            moveq #3,d0
            move.l d0,RXST
            rts
rb3:        cmp.l #3,d3
            bne rb4
            move.l d1,d0
            lsl.l #8,d0
            or.l RXLEN,d0
            move.l d0,RXLEN
            clr.l RXIDX
            cmp.l #MAXLEN,d0
            bgt rb_reset
            moveq #4,d2
            tst.l d0
            bne rb3a
            moveq #5,d2
rb3a:       move.l d2,RXST
            rts
rb4:        lea RXBUF,a0
            move.l RXIDX,d0
            move.b d1,0(a0,d0)
            addq.l #1,d0
            move.l d0,RXIDX
            cmp.l RXLEN,d0
            blt rb_ret
            moveq #5,d0
            move.l d0,RXST
            rts
rb_crc:     cmp.l #5,d2
            bne rb6
            move.l d1,RXCRCLO
            moveq #6,d2
            move.l d2,RXST
            rts
rb6:        clr.l RXST
            lsl.l #8,d1
            or.l RXCRCLO,d1
            cmp.l d0,d1
            bne rb_bad
            addq.l #1,FROK
            move.l MS,d0
            move.l d0,RXLAST
            bra dispatch
rb_bad:     addq.l #1,FRBAD
            rts
rb_reset:   clr.l RXST
            addq.l #1,FRBAD
rb_ret:     rts

; ---------------------------------------------------------------------
; CRC16-CCITT a tabella: d0 = crc, d1 = byte -> d0. Usa d2,a0.
; ---------------------------------------------------------------------
crc_upd:    move.l d0,d2
            lsr.l #8,d2
            eor.l d1,d2
            and.l #$ff,d2
            add.l d2,d2
            lea crctab,a0
            move.w 0(a0,d2),d2
            lsl.l #8,d0
            eor.l d2,d0
            and.l #$ffff,d0
            rts

; ---------------------------------------------------------------------
; Comandi dall'RP (frame valido in RXTYPE/RXLEN/RXBUF)
; ---------------------------------------------------------------------
dispatch:   jsr zt_typ                  ; build 187: tipo 0xA2 (compresso) come 0xA0
            cmp.l #$80,d0
            beq d_ack
            cmp.l #$83,d0
            beq d_mode
            cmp.l #$84,d0
            beq d_inj
            cmp.l #$87,d0
            beq d_mask
            cmp.l #$89,d0
            beq d_ping
            cmp.l #$8b,d0
            beq d_bpmcfg
            cmp.l #$8c,d0
            beq d_bpmset
            cmp.l #$8d,d0
            beq d_cueset
            cmp.l #$8e,d0
            beq d_grid
            cmp.l #$8f,d0
            beq d_ring
            cmp.l #$81,d0
            beq d_text
            cmp.l #$90,d0
            beq d_upd
            cmp.l #$8a,d0
            beq d_alive
            cmp.l #$9b,d0               ; ARMUPD: aggiornamento armato dall'RP (come TEXT MODE all'accensione)
            beq d_arm
            cmp.l #$9e,d0
            beq d_peek
            cmp.l #$98,d0               ; TMODE (build 179): display in TIME, tempo trascorso (traccia caricata)
            beq d_tmw
            cmp.l #$9d,d0
            beq d_baud
            cmp.l #$96,d0
            beq d_disp
            cmp.l #$97,d0
            beq d_wave
            cmp.l #$85,d0
            beq d_toc
            cmp.l #$a0,d0
            beq d_pcm
            cmp.l #$95,d0
            beq d_trim
            jsr zt_un                   ; build 190: tipi nuovi nel secondo blocco (GOTRK 0x99), poi FRUNK. Prima: addq.l #1,FRUNK
            rts
; DISP_RAW (0x96): flags u8 (bit0 attivo), 65 byte "accendi" e 65 byte "spegni" per i 13 record del display (5 byte l'uno).
; Applicati a ogni copia dei record verso il buffer di trasmissione; si spengono da soli se non arriva un nuovo frame entro 500 ms.
; TMODE: esce dal TEXT MODE come il tasto TIME (0x3001608E: 0x3005D858/864/977/860 a zero) e passa al tempo
; trascorso (0x3005D87F = 0; 1 = REMAIN, spia nel bit 1 di 0x305C8E8C, impostazione salvata da 0x300017BC: qui
; solo in RAM, niente scrittura della flash).
d_tmode:    clr.b $3005d858
            clr.b $3005d864
            clr.b $3005d977
            clr.b $3005d860
            clr.b $3005d86e
            clr.b $3005d87f
            moveq #0,d0
            move.b $305c8e8c,d0
            and.l #$fd,d0
            move.b d0,$305c8e8c
            rts

d_disp:     move.l RXLEN,d0
            cmp.l #1,d0
            blt dd_ret
            lea RXBUF,a0
            move.b (a0),d0
            btst #0,d0
            beq dd_off
            move.l RXLEN,d0
            cmp.l #131,d0
            blt dd_ret
            lea 1(a0),a0
            lea DSPSET,a1
            moveq #65,d1
dd_c1:      move.b (a0)+,(a1)+
            subq.l #1,d1
            bne dd_c1
            lea DSPCLR,a1
            moveq #65,d1
dd_c2:      move.b (a0)+,(a1)+
            subq.l #1,d1
            bne dd_c2
            move.l MS,d0
            move.l d0,DSPMS
            moveq #1,d0
            move.l d0,DSPON
            rts
dd_off:     clr.l DSPON
dd_ret:     rts
; WAVE (0x97): flags u8 (bit0 = waveform da anello audio in modo CD). Va rinnovato ogni 200 ms, scade dopo 500 ms.
d_wave:     move.l RXLEN,d0
            cmp.l #1,d0
            blt dw_ret
            moveq #0,d0
            move.b RXBUF,d0
            and.l #1,d0
            move.l d0,WFON
            move.l MS,d0
            move.l d0,WFMS
dw_ret:     rts
d_ack:      moveq #1,d0
            move.l d0,ACKED
            moveq #0,d0
            move.b RXBUF+1,d0
            move.l d0,USB
            move.l #KEEPALIVE,d0
            move.l d0,HELLOCNT
            bra nu_eval
d_mode:     moveq #0,d0
            move.b RXBUF,d0
            move.l d0,MODE
            clr.l ALIVEOK
            clr.l SAFEST
            clr.l BPMOFF
            bsr bpm_release
            bsr cue_rest
            clr.l CUEOP
            clr.l CUEMODE
            clr.l RINGMD
            clr.l CUEN
            clr.l CUEFIX
            clr.l CUEAUTO
            bsr auto_rest
            clr.l LPON
            clr.l GRON
            clr.l BLON
            moveq #1,d0                 ; HELLO col nuovo modo al prossimo ms
            move.l d0,HELLOCNT
            bra nu_eval
d_inj:      lea RXBUF,a0
            moveq #0,d0
            move.b (a0)+,d0
            lsl.l #8,d0
            move.b (a0)+,d0
            lsl.l #8,d0
            move.b (a0)+,d0
            move.l d0,INJ
            moveq #0,d1
            tst.l d0
            beq d_inj1
            moveq #INJHOLD,d1
d_inj1:     move.l d1,INJMS
            rts
; ALIVE (0x8A): flags u8 (bit0 = chiavetta presente e traccia riallineata, pronta a trasmettere).
; In modo USB l'RP lo manda ogni 100 ms. Con bit0 = 1 la modalita' sicura finisce.
d_alive:    moveq #1,d0
            move.l RXLEN,d1
            beq da1
            move.b RXBUF,d0
da1:        and.l #1,d0
            move.l d0,USBPRES
            moveq #1,d1
            move.l d1,ALIVEOK
            move.l d1,ACKED
            tst.l d0
            beq da_ret
            tst.l SAFEST
            beq da_ret
            clr.l SAFEST                ; riaggancio riuscito: il display torna al firmware o all'RP
            clr.l TXTON
            bra nu_eval
da_ret:     rts
; BPM_CFG (0x8B): u8, 0 = il BPM misurato dal DSP viene riportato al tempo originale (default), 1 = lasciato com'e'.
d_bpmcfg:   moveq #0,d0
            move.b RXBUF,d0
            and.l #1,d0
            move.l d0,BPMOFF
            rts
d_mask:     moveq #0,d0
            move.b RXBUF,d0
            move.l d0,MASK
            rts
; TEXT: flags u8, len u8, ASCII. len = 0 restituisce il display al firmware.
d_text:     moveq #0,d1
            move.b RXBUF+1,d1
            move.l RXLEN,d0
            subq.l #2,d0
            ble dt_off
            cmp.l d0,d1
            ble dt0
            move.l d0,d1
dt0:        tst.l d1
            bne dt1
dt_off:     clr.l TXTON
            bra nu_eval
dt1:        lea RXBUF+2,a0
            lea TXTBUF,a1
            moveq #10,d2
            cmp.l #10,d1                ; meno di 10 caratteri: centrato come il firmware ("  NO DISC ")
            bge dt_lp
            moveq #11,d0
            sub.l d1,d0
            lsr.l #1,d0                 ; spazi a sinistra = (11 - n) / 2
dt_pl:      tst.l d0
            beq dt_lp
            move.b #$20,(a1)+
            subq.l #1,d2
            subq.l #1,d0
            bra dt_pl
dt_lp:      moveq #$20,d0
            tst.l d1
            beq dt_pad
            move.b (a0)+,d0
            subq.l #1,d1
dt_pad:     move.b d0,(a1)+
            subq.l #1,d2
            bne dt_lp
            moveq #1,d0
            move.l d0,TXTON
            rts

; NO USB / USB ERROR (v1.01). Valutato solo quando cambiano modo, stato chiavetta (HELLO_ACK) o testo, mai nel render:
; in modo USB con usb 0 mette "NO USB", con usb 3 "USB ERROR" nel buffer del testo (TXTON = 2, testo della patch).
; Un TEXT dell'RP (TXTON = 1) ha la precedenza; TEXT vuoto, usb 1/2 o MODE 0 lo tolgono. Usa d0-d1/a0-a1.
nu_eval:    move.l TXTON,d0
            cmp.l #1,d0
            beq nu_ret
            move.l MODE,d0
            cmp.l #1,d0
            bne nu_off
            move.l USB,d0
            lea nousbtxt(pc),a0
            tst.l d0
            beq nu_on
            cmp.l #3,d0
            bne nu_off
            lea usberrtxt(pc),a0
nu_on:      lea TXTBUF,a1
            moveq #10,d1
nu_cp:      move.b (a0)+,d0
            move.b d0,(a1)+
            subq.l #1,d1
            bne nu_cp
            moveq #2,d0
            move.l d0,TXTON
            rts
nu_off:     move.l TXTON,d0
            cmp.l #2,d0
            bne nu_ret
            clr.l TXTON
nu_ret:     rts

; UPD_ENTER "UPD!": accettato solo se l'utente ha armato l'aggiornamento all'accensione
; (TEXT MODE tenuto da solo). Mostra "UPDATING" e dopo UPDDLY ms entra in upd_main.
d_upd:      move.l RXLEN,d0
            cmp.l #4,d0
            bne du_bad
            move.l RXBUF,d0
            cmp.l #$55504421,d0
            bne du_bad
            move.l ARMST,d0
            cmp.l #2,d0
            bne du_noarm
            lea TXTBUF,a1
            lea updtxt(pc),a0
            moveq #10,d1
du_cp:      move.b (a0)+,d0
            move.b d0,(a1)+
            subq.l #1,d1
            bne du_cp
            moveq #1,d0
            move.l d0,TXTON
            moveq #$3f,d0
            move.l d0,MASK
            move.l #UPDDLY,d0
            move.l d0,UPDGO
            rts
du_bad:     moveq #2,d6
            bra du_st
du_noarm:   moveq #11,d6
du_st:      moveq #$90,d5
            moveq #0,d7
            bsr mkstat
            bra send_frame

; mkstat: d5 = comando, d6 = esito, d7 = valore -> USTAT (6 byte), d3 = 7, d4 = 6, a2 = USTAT. Usa d0.
mkstat:     lea USTAT,a2
            move.b d5,(a2)
            move.b d6,1(a2)
            move.l d7,d0
            move.b d0,2(a2)
            lsr.l #8,d0
            move.b d0,3(a2)
            lsr.l #8,d0
            move.b d0,4(a2)
            lsr.l #8,d0
            move.b d0,5(a2)
            moveq #7,d3
            moveq #6,d4
            rts

; BAUD (0x9D, prova di velocita'): divisore u8 (16 = 115200, 8, 4, 2, 1 = circa 1,84 Mbaud; baud = bus / 32 / div).
; Risponde BAUDACK (0x0A, divisore) alla velocita' attuale; cambia quando la trasmissione e' finita (baud_tick).
; Sicurezza: a velocita' diversa da 115200, senza frame validi per 2 s torna da solo a 115200.
d_baud:     moveq #1,d0                 ; traccia per la diagnostica (DBG 0x0D)
            bsr dbg
            moveq #0,d1                 ; secondo byte (facoltativo): bit 0 = ricezione a DMA (DMA3, richiesta UART1)
            move.l RXLEN,d0
            cmp.l #2,d0
            blt db_0
            move.b RXBUF+1,d1
            and.l #1,d1
db_0:       move.l d1,DMANEW
            moveq #0,d0
            move.b RXBUF,d0
            tst.l d0
            beq db_ret
            cmp.l #48,d0
            bgt db_ret
            move.l d0,BAUDNEW
            move.l MS,d1
            add.l #30,d1
            move.l d1,BAUDT
            moveq #$0a,d3
            moveq #1,d4
            lea RXBUF,a2
            bra send_frame
db_ret:     rts
baud_tick:  move.l BAUDNEW,d0
            beq bt_wd
            move.l MS,d1
            cmp.l BAUDT,d1
            blt bd_ret
            move.l TXT,d1               ; aspetta che l'anello TX e il trasmettitore siano vuoti
            cmp.l TXH,d1
            bne bd_ret
            move.b USR,d1
            btst #3,d1                  ; TxEMP
            beq bd_ret
            tst.l RXDMA                 ; con il DMA: solo a blocco finito (DONE) e tutto letto
            beq bt_nd0
            move.l RBPRS,d1
            cmp.l RBCUR,d1
            bne bd_ret
            move.b $400003d0,d1
            btst #0,d1
            beq bd_ret
            move.l $400003c4,d1
            sub.l RBCUR,d1
            cmp.l DMARD,d1
            bne bd_ret
bt_nd0:     moveq #2,d0
            bsr dbgd
            tst.l RXDMA
            beq bt_nd
            moveq #0,d0
            move.l d0,$400003c8
bt_nd:      move.l BAUDNEW,d0
            bsr bt_set
            moveq #3,d0                 ; (gia' alla nuova velocita')
            bsr dbgd
            clr.l BAUDNEW
            move.l MS,d0
            move.l d0,RXLAST
            tst.l DMANEW
            beq dma_off
            bsr dma_on
            moveq #4,d0
            bra dbg
bd_ret:     rts
bt_wd:      tst.l RXDMA
            beq bt_w0
            move.b $400003d0,d1         ; canale attivo (BSY): non si tocca, si aspetta che l'RP completi il blocco
            btst #1,d1
            bne bd_ret
            bra bt_w1
bt_w0:
            move.l BAUDCUR,d0
            beq bd_ret
            cmp.l #16,d0
            beq bd_ret
bt_w1:      move.l MS,d1
            sub.l RXLAST,d1
            cmp.l #2000,d1
            ble bd_ret
            moveq #5,d0                 ; nessun frame valido da 2 s: torna a 115200 a interrupt
            bsr dbg
            bsr dma_off
            moveq #6,d0
            bsr dbg
            moveq #16,d0
            bsr bt_set
            clr.l BAUDCUR
            moveq #7,d0
            bra dbg
; --- ricezione a DMA (prova): DMA3 copia ogni byte ricevuto da URB in RBUF; il tick a 1 ms li passa al parser.
; Il buffer non gira: quando e' pieno (DONE) e tutto letto si riarma e si manda CREDIT (0x0B, u32 BE = byte
; che l'RP puo' mandare). BCR scritto come (N<<16)|N: vale N sia col contatore a 16 sia a 24 bit.
; battito (0x0E) ogni 200 ms con la ricezione a DMA: MS, DAR-RBUF, DMARD, DCR3, IMR, DSR3, ultima traccia
hb_tick:    tst.l RXDMA
            beq hb_x
            move.l MS,d0
            sub.l HBT,d0
            cmp.l #200,d0
            blt hb_x
            move.l MS,d0
            move.l d0,HBT
            lea HBB,a1
            move.l MS,d0
            move.l d0,(a1)+
            move.l $400003c4,d0
            sub.l RBCUR,d0
            move.l d0,(a1)+
            move.l DMARD,d0
            move.l d0,(a1)+
            move.l $400003c8,d0
            move.l d0,(a1)+
            move.l $40000044,d0
            move.l d0,(a1)+
            move.b $400003d0,d0
            move.b d0,(a1)+
            move.l DBGB,d0
            move.b d0,(a1)+
            moveq #$0e,d3
            moveq #22,d4
            lea HBB,a2
            bra send_frame
hb_x:       rts
; errore della CPU in modo DMA: interrupt chiusi, DMA fermo, 115200, e per sempre ogni 0,5 s un frame CRASH (0x0F):
; vettore u8, PC u32, SR u16, MS u32, ultima traccia u8, RXDMA u8, BAUDCUR u8
crash_h:    move.w #$2700,sr
            move.l (sp),d0
            move.l 4(sp),d1
            lea CRB,a1
            move.l d0,d2
            lsr.l #8,d2
            lsr.l #8,d2
            lsr.l #2,d2
            move.b d2,(a1)+             ; vettore
            move.l d1,(a1)+             ; PC
            move.w d0,(a1)+             ; SR
            move.l MS,d2
            move.l d2,(a1)+
            move.l DBGB,d2
            move.b d2,(a1)+
            move.l RXDMA,d2
            move.b d2,(a1)+
            move.l BAUDCUR,d2
            move.b d2,(a1)+
            moveq #0,d0
            move.l d0,$400003c8         ; DMA3 fermo
            move.b d0,UBG1
            moveq #16,d0
            move.b d0,UBG2              ; 115200
ch_lp:      move.l #$ffff,d0            ; frame a polling
            moveq #$a5,d1
            bsr ch_tx
            moveq #$0f,d1
            bsr ch_tx
            bsr crc_upd
            moveq #14,d1
            bsr ch_tx
            bsr crc_upd
            moveq #0,d1
            bsr ch_tx
            bsr crc_upd
            lea CRB,a3
            moveq #14,d3
ch_pl:      moveq #0,d1
            move.b (a3)+,d1
            bsr ch_tx
            bsr crc_upd
            subq.l #1,d3
            bne ch_pl
            move.l d0,d1
            bsr ch_tx
            lsr.l #8,d1
            bsr ch_tx
            move.l #3000000,d3          ; circa mezzo secondo
ch_w:       subq.l #1,d3
            bne ch_w
            bra ch_lp
ch_tx:      move.l #100000,d4           ; un byte a polling (d1), usa d4
ch_t1:      move.b USR,d5
            btst #2,d5
            bne ch_t2
            subq.l #1,d4
            bne ch_t1
ch_t2:      move.b d1,UTB
            rts
VECLST:     dc.l 2,3,4,8,10,11,14,15,0
dbgd:       tst.l RXDMA                 ; traccia solo con la ricezione a DMA (prima/dopo un cambio di velocita')
            beq dbg_x
dbg:        move.l d0,DBGB              ; DBG (0x0D): un byte di traccia verso l'RP
            moveq #$0d,d3
            moveq #1,d4
            lea DBGB+3,a2
            bra send_frame
dbg_x:      rts
dma_on:     tst.l VECON                 ; diagnostica: vettori di errore della CPU -> crash_h (rimessi a dma_off)
            bne dmo_v
            lea VECLST,a0
            lea VECSAV,a1
dmo_vl:     move.l (a0)+,d0
            beq dmo_vd
            lsl.l #2,d0
            add.l #$30000000,d0
            move.l d0,a2
            move.l (a2),d1
            move.l d1,(a1)+
            move.l #crash_h,d1
            move.l d1,(a2)
            bra dmo_vl
dmo_vd:     moveq #1,d0
            move.l d0,VECON
dmo_v:      jsr PZMP                    ; DCR3 = 0 e (build 228) contatori DMA a 24 bit prima di armare il DMA3
            nop
            move.l $80000188,d0         ; DMAROUTE: DMA3 <- UART1 (0x80 nei bit 31-24)
            and.l #$00ffffff,d0
            or.l #$80000000,d0
            move.l d0,$80000188
            moveq #1,d0
            move.l d0,RXDMA
            move.l $40000044,d0         ; interrupt della UART mascherato nell'IMR (bit 13); UIMR RX = richiesta al DMA
            or.l #$2000,d0
            move.l d0,$40000044
            moveq #2,d0
            move.b d0,UIMR              ; (provato sul lettore: con UIMR 0 il DMA non riceve)
            clr.l RXBASE                ; conteggio cumulativo da zero (anche dopo un cambio di velocita')
            bra dma_arm
dma_off:    tst.l VECON
            beq dof_v
            lea VECLST,a0
            lea VECSAV,a1
dof_vl:     move.l (a0)+,d0
            beq dof_vd
            lsl.l #2,d0
            add.l #$30000000,d0
            move.l d0,a2
            move.l (a1)+,d1
            move.l d1,(a2)
            bra dof_vl
dof_vd:     clr.l VECON
dof_v:      tst.l RXDMA
            beq do_r
            moveq #0,d0
            move.l d0,$400003c8
            moveq #1,d0
            move.b d0,$400003d0         ; DSR: DONE = azzera
            clr.l RXDMA
            move.l $40000044,d0
            and.l #$ffffdfff,d0
            move.l d0,$40000044
            moveq #2,d0
            move.b d0,UIMR
do_r:       rts
; Il canale non si ferma mai mentre e' attivo (BSY): sul lettore vero fermarlo a meta' blocca tutto il bus.
; Ogni blocco di N byte (credito) l'RP lo completa, eventualmente con zeri; a DONE e tutto letto si riarma.
; N secondo la velocita': 1024 a 115200, poi 2048, 4096, 8192, 16384 a 1,84 Mbaud.
dma_arm:    move.l #16384,d0
            move.l BAUDCUR,d1
            bne da_s
            moveq #16,d1
da_s:       cmp.l #1,d1
            bls da_n
            lsr.l #1,d0
            lsr.l #1,d1
            bra da_s
da_n:       move.l BAUDCUR,d1           ; a 1,8432 Mbaud blocco grande: ogni riarmo costa ~8 ms di linea ferma (latenza del
            cmp.l #1,d1                 ; tick). BCR a 24 bit (MPARK 0x81000000, letto sul lettore): 196096 byte per buffer
            bne da_c                    ; (RBUF2 0x30790000 e RBUF 0x307C0000, 192 KB ciascuno), build 158; prima 65024
            move.l #196096,d0
da_c:       move.l d0,CHUNK
            move.l #RBUF,d1             ; DMA e parser sullo stesso buffer, niente da leggere
            move.l d1,RBCUR
            move.l d1,RBPRS
            clr.l DMARD
            clr.l DMAWP
            move.l MS,d1
            move.l d1,LASTMV
da_go:      move.l CHUNK,d0             ; DMA3 su RBCUR per N = CHUNK byte, poi CREDIT
            moveq #0,d1                 ; canale spento durante la configurazione (riarmo a DONE: non e' attivo).
            move.l d1,$400003c8         ; Sul lettore: riscrivere BCR col canale acceso da' errore CE (DSR 0x41)
            moveq #1,d1
            move.b d1,$400003d0         ; DSR azzerato
            move.l #UARTRB,d1
            move.l d1,$400003c0         ; SAR3 = URB
            move.l RBCUR,d1
            move.l d1,$400003c4         ; DAR3
            move.l d0,d1
            lsl.l #8,d1
            lsl.l #8,d1
            or.l d0,d1
            move.l d1,$400003cc         ; BCR3 = (N<<16)|N
            move.l #$601a0000,d1        ; EEXT, CS, sorgente byte fissa, destinazione byte che avanza
            move.l d1,$400003c8
            moveq #0,d0                 ; CREDIT: limite = RXBASE+N, ricevuti = RXBASE
            bra cred_send
; CREDIT (0x0B), 8 byte BE: limite cumulativo (byte accettati a blocco pieno) e byte ricevuti finora (d0 = nel blocco).
; L'RP manda solo fino al limite: CREDIT doppi non fanno danni. Se dei byte si perdono, il blocco resta a meta':
; dopo 150 ms fermo il CDJ ripete il CREDIT con i ricevuti veri e l'RP si riallinea.
cred_send:  move.l MS,d1
            move.l d1,CREDT
            move.l RXBASE,d1
            add.l CHUNK,d1
            move.l d1,CRLIM
            move.l RXBASE,d1
            add.l d0,d1
            move.l d1,CRTOT
            moveq #$0b,d3
            moveq #8,d4
            lea CRLIM,a2
            bra send_frame
dma_tick:   tst.l RXDMA
            beq dk_x
            tst.l BAUDNEW               ; doppio buffer (build 156): a DONE il DMA riparte subito sull'altro buffer e il
            bne dk_w                    ; CREDIT parte ora, l'RP non aspetta il parser (prima ~10 ms ogni 65 KB, 2,7% della
            move.l RBPRS,d0             ; linea); il parser finisce il buffer vecchio. Solo con il parser gia' sul buffer
            cmp.l RBCUR,d0              ; del DMA: al massimo un buffer in attesa
            bne dk_w
            move.b $400003d0,d0
            btst #0,d0
            beq dk_w
            move.l RXBASE,d0            ; blocco pieno: base cumulativa + N
            add.l CHUNK,d0
            move.l d0,RXBASE
            move.l #RBUF2,d0
            cmp.l RBCUR,d0
            bne dk_sw
            move.l #RBUF,d0
dk_sw:      move.l d0,RBCUR
            bsr da_go
dk_w:       move.l CHUNK,d0             ; byte da leggere: tutto il blocco se il DMA e' gia' sull'altro buffer,
            move.l RBPRS,d1             ; altrimenti DAR - buffer
            cmp.l RBCUR,d1
            bne dk_lp0
            move.l $400003c4,d0
            sub.l d1,d0
            cmp.l CHUNK,d0
            bls dk_lp0
            move.l CHUNK,d0
dk_lp0:     move.l d0,DMAW
            clr.l DMAST                 ; fermo = nessun byte nuovo dall'ultimo tick
            cmp.l DMAWP,d0
            bne dk_mv
            moveq #1,d1
            move.l d1,DMAST
            cmp.l CHUNK,d0              ; blocco non pieno, 150 ms senza byte e senza CREDIT: CREDIT ripetuto
            bcc dk_go
            move.l MS,d1
            sub.l LASTMV,d1
            cmp.l #150,d1
            blt dk_go
            move.l MS,d1
            sub.l CREDT,d1
            cmp.l #150,d1
            blt dk_go
            bsr cred_send
            bra dk_go
dk_mv:      move.l d0,DMAWP
            move.l MS,d1
            move.l d1,LASTMV
dk_go:
            move.l #1200,d0             ; al massimo 1200 byte per tick (build 157; con 600 e ~300-360 tick/s il parser
            move.l d0,DMAQ              ; andava quasi come la linea, sempre indietro: ~2% di attese del credito)
dk_lp:      jsr zt_fp                   ; build 187: via veloce dei frame audio (d0 = DMARD)
            cmp.l DMAW,d0
            bge dk_dn
            subq.l #1,DMAQ
            bmi dk_x
            move.l RBPRS,a0
            moveq #0,d1
            move.b 0(a0,d0),d1
            addq.l #1,d0
            move.l d0,DMARD
            bsr rx_byte
            bra dk_lp
dk_dn:      move.l RBPRS,d0             ; buffer vecchio letto tutto: il parser passa al buffer del DMA
            cmp.l RBCUR,d0
            beq dk_x
            move.l RBCUR,d0
            move.l d0,RBPRS
            clr.l DMARD
            clr.l DMAWP
            move.l MS,d1
            move.l d1,LASTMV
dk_x:       rts
bt_set:     move.l d0,BAUDCUR
            moveq #0,d1
            move.b d1,UBG1
            move.b d0,UBG2
            moveq #$40,d1               ; UCR: reset error status
            move.b d1,UCR
            rts

; PEEK (0x9E, diagnostica): indirizzo u32 BE, n u8 (max 64) -> PEEKR (0x09): indirizzo u32 BE + n byte letti.
d_peek:     move.l RXLEN,d0
            cmp.l #5,d0
            blt dp_ret
            lea RXBUF,a0
            move.l (a0),a1
            moveq #0,d2
            move.b 4(a0),d2
            cmp.l #64,d2
            ble dp1
            moveq #64,d2
dp1:        lea PEEKB,a2
            move.l a1,(a2)
            lea 4(a2),a0
            move.l d2,d1
dp_lp:      tst.l d1
            beq dp_s
            move.b (a1)+,d0
            move.b d0,(a0)+
            subq.l #1,d1
            bra dp_lp
dp_s:       moveq #9,d3
            move.l d2,d4
            addq.l #4,d4
            bra send_frame
dp_ret:     rts
d_ping:     moveq #6,d3                 ; PONG = eco del payload
            move.l RXLEN,d4
            lea RXBUF,a2
            bra send_frame

; ---------------------------------------------------------------------
; send_frame: d3 = tipo, d4 = lunghezza, a2 = payload. Salva tutto.
; Se l'anello TX non ha spazio il frame viene scartato (TXDROP).
; ---------------------------------------------------------------------
send_frame: lea -44(sp),sp
            movem.l d0-d7/a0-a2,(sp)
            move.w sr,d6
            move.w #$2700,sr
            move.l TXT,d0
            sub.l TXH,d0
            subq.l #1,d0
            and.l #TXMASK,d0
            move.l d4,d1
            addq.l #6,d1
            cmp.l d1,d0
            blt sf_drop
            move.l #$ffff,d0
            moveq #$a5,d1
            bsr tx_put
            move.l d3,d1
            bsr tx_put
            bsr crc_upd
            move.l d4,d1
            bsr tx_put
            bsr crc_upd
            move.l d4,d1
            lsr.l #8,d1
            bsr tx_put
            bsr crc_upd
            move.l d4,d5
sf_lp:      tst.l d5
            beq sf_end
            moveq #0,d1
            move.b (a2)+,d1
            bsr tx_put
            bsr crc_upd
            subq.l #1,d5
            bra sf_lp
sf_end:     move.l d0,d1
            bsr tx_put
            lsr.l #8,d1
            bsr tx_put
            tst.l RXDMA                 ; ricezione a DMA: l'interrupt della UART e' mascherato, si trasmette subito a polling,
            beq sf_im                   ; con gli interrupt di nuovo aperti (a IPL 7 per millisecondi il lettore si blocca)
            move.w d6,sr
            bsr tx_poll
            addq.l #1,TXFR
            bra sf_out
sf_im:      moveq #3,d1                 ; abilita l'interrupt TX
            move.b d1,UIMR
            addq.l #1,TXFR
            bra sf_out
sf_drop:    addq.l #1,TXDROP
sf_out:     move.w d6,sr
            movem.l (sp),d0-d7/a0-a2
            lea 44(sp),sp
            rts

tx_poll:    lea TXBUF,a0                ; svuota l'anello TX a polling (usa d0,d1,d2,d5,a0); attesa a interrupt aperti,
tp_lp:      move.l #200000,d0           ; ogni byte scritto a interrupt chiusi (anche un interrupt puo' trasmettere)
tp_w:       move.l TXT,d2
            cmp.l TXH,d2
            beq tp_x
            move.b USR,d1
            btst #2,d1                  ; TxRDY
            bne tp_go
            subq.l #1,d0
            bne tp_w
            rts
tp_go:      move.w sr,d5
            move.w #$2700,sr
            move.l TXT,d2
            cmp.l TXH,d2
            beq tp_xr
            move.b USR,d1
            btst #2,d1
            beq tp_nr
            move.b 0(a0,d2),d1
            move.b d1,UTB
            addq.l #1,d2
            and.l #TXMASK,d2
            move.l d2,TXT
tp_nr:      move.w d5,sr
            bra tp_lp
tp_xr:      move.w d5,sr
tp_x:       rts
tx_put:     lea TXBUF,a0                ; d1 = byte. Usa d2,a0.
            move.l TXH,d2
            move.b d1,0(a0,d2)
            addq.l #1,d2
            and.l #TXMASK,d2
            move.l d2,TXH
            rts

; ---------------------------------------------------------------------
; Hook 1 ms (sostituisce addq.l #1,$3005db3c a 0x3002ccaa)
; ---------------------------------------------------------------------
tick:       addq.l #1,$3005db3c
            lea -48(sp),sp
            movem.l d0-d7/a0-a3,(sp)
            move.l MAGIC,d0
            cmp.l #MAGICV,d0
            bne tk_out
            addq.l #1,MS
            bsr ring_upd
            bsr dma_tick
            bsr hb_tick
            bsr baud_tick
            bsr arm_upd
            bsr safe_tick
            bsr bpm_tick
            bsr cue_tick
            bsr vm_tick
            move.l UPDGO,d0
            beq tk_n1
            subq.l #1,d0
            move.l d0,UPDGO
            bne tk_n1
            jmp upd_main                ; non ritorna: riavvio a fine aggiornamento
tk_n1:
            subq.l #1,HELLOCNT
            bgt tk1
            bsr send_hello
            move.l #HELLOPER,d0
            tst.l ACKED
            beq tk0
            move.l #KEEPALIVE,d0
tk0:        tst.l SAFEST
            beq tk0b
            move.l #SAFEHI,d0           ; in modo sicuro HELLO + RESUME ogni 250 ms
tk0b:       move.l d0,HELLOCNT
tk1:        move.l INJMS,d0
            beq tk2
            subq.l #1,d0
            move.l d0,INJMS
            bne tk2
            clr.l INJ
tk2:        tst.l ACKED
            beq tk_out
            addq.l #1,STCNT
            move.l STCNT,d0
            cmp.l #STMIN,d0
            blt tk_out
            bsr build_state
            move.l STCNT,d0
            cmp.l #STMAX,d0
            bge tk_send
            lea STBUF,a0                ; invia solo se cambiato
            lea STLAST,a1
            moveq #STLEN,d1
            moveq #0,d0
            moveq #0,d2
tk_cmp:     move.b (a0)+,d0
            move.b (a1)+,d2
            cmp.l d0,d2
            bne tk_send
            subq.l #1,d1
            bne tk_cmp
            bra tk_out
tk_send:    lea STBUF,a0
            lea STLAST,a1
            moveq #STLEN,d1
tk_cp:      move.b (a0)+,d0
            move.b d0,(a1)+
            subq.l #1,d1
            bne tk_cp
            clr.l STCNT
            moveq #3,d3
            moveq #STLEN,d4
            lea STBUF,a2
            bsr send_frame
tk_out:     movem.l (sp),d0-d7/a0-a3
            lea 48(sp),sp
            rts

; ---------------------------------------------------------------------
; Anello LED della jog (solo in modo USB), 5 segmenti: record 1 bit 4-6 e record 2 bit 4-5 (flag 0x3005d83a, 0x3005d833).
; Indice fisico 0..4 = r1b4, r1b5, r1b6, r2b4, r2b5. Sul pannello vero il bit a 1 SPEGNE il LED (provato v1.01):
; RINGP qui e' gia' la maschera dei bit da scrivere (0 = acceso). La tabella RINGORD (RINGCFG=1) o ringdef dice quale indice fisico
; e' il segmento n lungo l'anello. Qui si calcolano le maschere fisiche RINGP (acceso) e RINGD (al 50%); le applica
; cpy_hook al buffer di trasmissione, quadro si' e quadro no per il 50%.
;  - in play, loop e CUE tenuto (stato 7): la luce gira in 10 passi (testa, poi testa + successiva), un giro ogni RTURN frame (build 180: 1,0 s);
;    negli ultimi 30 s la luce lampeggia piano, negli ultimi 15 s veloce;
;  - altrimenti tutti e 5 accesi fissi (il 50% a quadri alterni sul pannello vero lampeggia: tolto);
;  - con JET, ZIP o WAH attivi resta l'anello del firmware (lampeggia).
; RINGMD 1: maschera fissa RINGMK (prova dal PC, comando 0x8F). Chiamata dal tick a 1 ms.
; ---------------------------------------------------------------------
ring_upd:   move.l MS,d0                ; ogni 4 ms, senza divisioni: il tick resta leggero
            and.l #3,d0
            bne ru_out
            clr.l RINGA
            move.l MODE,d0
            cmp.l #1,d0
            bne ru_out
            tst.l RINGMD
            beq ru_auto
            move.l RINGMK,d0            ; maschera dal PC: 1 = acceso; sul pannello il bit a 1 spegne
            eor.l #$1f,d0
            and.l #$1f,d0
            move.l d0,RINGP
            clr.l RINGD
            moveq #1,d0
            move.l d0,RINGA
            rts
ru_auto:    move.l TXTON,d0             ; con NO USB / USB ERROR tutti spenti: TXTON = 2 (testo della patch)
            or.l SAFEST,d0              ; o SAFEST = 2 (modo sicuro, NO USB); entrambi valgono 0..2, bit 1 = "2"
            btst #1,d0
            bne ru_off
            tst.b $3005d872
            bne ru_out
            tst.b $3005d873
            bne ru_out
            tst.b $3005d874
            bne ru_out
            moveq #0,d1
            move.b PLST,d1
            tst.l CTOCM
            bne ru_idle
            cmp.l #3,d1
            beq ru_play
            cmp.l #4,d1
            beq ru_play
            cmp.l #7,d1                 ; CUE tenuto (riproduce dal punto di cue): gira anche qui
            beq ru_play
ru_idle:    moveq #0,d0                 ; fermo: tutti e 5 accesi fissi (bit a 0 = LED acceso)
ru_i1:      move.l d0,RINGP
            clr.l RINGD
            moveq #1,d0
            move.l d0,RINGA
            rts
ru_off:     moveq #$1f,d0
            move.l d0,RINGP
            clr.l RINGD
            moveq #1,d0
            move.l d0,RINGA
ru_out:     rts
ru_play:    cmp.l #7,d1                 ; build 175: in play e loop il giro segue la lettura dell'audio (slot del DSP,
            beq ru_tm                   ; 0x3005DA74: 75 al secondo x pitch). Il tick della patch non e' un orologio
            move.l $3005da74,d0         ; (500-700 al secondo secondo il carico) e il giro accelerava.
            move.l RINGLP,d1
            move.l d0,RINGLP
            sub.l d1,d0
            bpl ru_d1
            add.l #2400,d0
ru_d1:      cmp.l #300,d0               ; salto (seek, anello ripartito): nessun passo
            bls ru_d2
            moveq #0,d0
ru_d2:      move.l #1000,d1             ; in 1/1000 di slot
            dc.w $4c01,$0800            ; muls.l d1,d0
            add.l RINGPHA,d0
            bra ru_w
ru_tm:      move.l #300,d0              ; CUE tenuto (suona dalla memoria del cue): 0,3 frame ogni 4 ms
            add.l RINGPHA,d0
ru_w:       cmp.l #RTURN,d0
            blt ru_wd
            sub.l #RTURN,d0
            bra ru_w
ru_wd:      move.l d0,RINGPHA
            move.l d0,d1
            moveq #0,d5
ru_s:       cmp.l #RSEG,d1
            blt ru_sd
            sub.l #RSEG,d1
            addq.l #1,d5
            bra ru_s
ru_sd:      moveq #1,d2
            lsl.l d5,d2                 ; testa (d2 = accesi pieni, d3 = accesi a meta')
            move.l d5,d0
            addq.l #1,d0
            cmp.l #5,d0
            blt ru_n
            moveq #0,d0
ru_n:       moveq #1,d3
            lsl.l d0,d3                 ; d3 = segmento successivo
            tst.l RSOFT
            bne ru_sf
            cmp.l #RHALF,d1             ; normale: seconda meta' del segmento accesa anche la successiva (10 passi)
            ble ru_t
            or.l d3,d2
ru_t:       moveq #0,d3                 ; niente meta'
            bra ru_bl0
ru_sf:      cmp.l #RHALF,d1             ; morbido (RING 4): prima meta' testa piena + successiva a meta',
            ble ru_bl0                  ; seconda meta' testa a meta' + successiva piena
            move.l d2,d0
            move.l d3,d2
            move.l d0,d3
ru_bl0:     tst.b $305fde4d             ; fine traccia (build 180): il giro resta uguale e lampeggia, senza seguire la
            bne ru_bf                   ; barra. Ultimi 30 s (0x305FDE4C) ~4 Hz, ultimi 15 s (0x305FDE4D) ~8 Hz, dal
            tst.b $305fde4c             ; contatore del firmware 0x3005D94C (0..499, quello della barra)
            beq ru_map
            moveq #0,d1
            move.w $3005d94c,d1
            btst #7,d1                  ; build 190: ultimi 30 s piu' lenti (#7), ultimi 15 s al ritmo che avevano
            bne ru_map                  ; i 30 s nella 189 (#6). 189: #6/#5; 180: #5/#4
            bra ru_dk
ru_bf:      moveq #0,d1
            move.w $3005d94c,d1
            btst #6,d1
            bne ru_map
            nop                         ; build 181: 4 byte di riempimento, il codice dopo resta agli indirizzi della 179
            nop
ru_dk:      moveq #0,d2                 ; fase spenta
            moveq #0,d3
ru_map:     lea ringdef(pc),a0          ; ordine dei segmenti misurato sul lettore (i comandi RING 2/3 tolti, build 177)
      moveq #$1f,d5               ; tutti spenti (bit a 1), la testa accende il suo
            moveq #0,d6
            moveq #0,d4
ru_ml:      moveq #0,d0
            move.b (a0)+,d0
            moveq #1,d1
            lsl.l d0,d1
            btst d4,d2
            beq ru_m1
            eor.l d1,d5
ru_m1:      btst d4,d3
            beq ru_m2
            eor.l d1,d5                 ; a meta': acceso in RINGP, spento un quadro si' e uno no (RINGD)
            or.l d1,d6
ru_m2:      addq.l #1,d4
            cmp.l #5,d4
            blt ru_ml
            move.l d5,RINGP
            move.l d6,RINGD
            moveq #1,d0
            move.l d0,RINGA
            rts
ringdef:    dc.b 4,3,2,1,0,0,0,0                ; misurato sul lettore: fisico 4 = ore 11, 3 = ore 1, 2 = ore 4, 1 = ore 6, 0 = ore 8 (senso orario)
            even

; RING (0x8F): comando u8 (0 automatico, 1 maschera fissa + u8 con i 5 bit fisici, 2 ordine + 5 u8 con la permutazione
; 0..4, 3 ordine di fabbrica). Serve a verificare e a fissare l'ordine dei segmenti sul pannello reale.
d_ring:     move.l RXLEN,d0
            cmp.l #1,d0
            blt dr_ret
            moveq #0,d0
            move.b RXBUF,d0
            cmp.l #1,d0
            beq dr_man
            cmp.l #4,d0
            beq dr_soft
            clr.l RINGMD
            rts
dr_soft:    moveq #0,d0                 ; RING 4, u8: 1 = giro morbido (LED a meta' luminosita' nei passaggi)
            move.l RXLEN,d1
            cmp.l #2,d1
            blt dr_s1
            move.b RXBUF+1,d0
dr_s1:      move.l d0,RSOFT
            rts
dr_man:     move.l RXLEN,d0
            cmp.l #2,d0
            blt dr_ret
            moveq #0,d0
            move.b RXBUF+1,d0
            and.l #$1f,d0
            move.l d0,RINGMK
            moveq #1,d0
            move.l d0,RINGMD
            rts
dr_ret:     rts

send_hello: lea HBUF,a2
            moveq #PROTO,d0
            move.b d0,(a2)
            moveq #BUILDLO,d0
            move.b d0,1(a2)
            moveq #BUILDHI,d0
            move.b d0,2(a2)
            move.l MODE,d0
            move.l ARMST,d1
            cmp.l #2,d1
            bne sh_m
            or.l #$80,d0                ; bit 7: aggiornamento USB armato
sh_m:       tst.l SAFEST
            beq sh_m2
            or.l #$40,d0                ; bit 6: modo sicuro attivo
sh_m2:      move.b d0,3(a2)
            moveq #1,d3
            moveq #4,d4
            bsr send_frame
            tst.l SAFEST
            beq sh_end
            bra send_resume
sh_end:     rts

; ---------------------------------------------------------------------
; BPM in modo USB. Il DSP audio misura gli intervalli tra i battiti sull'audio che riceve; in USB l'audio
; arriva dall'RP gia' con pitch/master tempo applicato, quindi l'intervallo e' accorciato di (1 + tempo).
; Il firmware moltiplica poi il BPM per (1 + tempo) per il display e usa il BPM a tempo 0 per il BEAT LOOP
; (18000 / BPM settori di media): senza correzione il valore sarebbe errato due volte.
; Hook all'ingresso della funzione banda (file 0x2A28C, RAM 0x30029C70): argomento 2 (intervallo, tick del DSP)
; moltiplicato per (10000 + 0x3005D8D8) / 10000. 0x3005D8D8 = tempo mostrato, in 0,01%.
; ---------------------------------------------------------------------
bpm_hook:   dc.w $4e56,$0000            ; link.w a6,#0 e lea -12(a7),a7: le due istruzioni sostituite dal salto
            dc.w $4fef,$fff4
            move.l BPMST,d0
            cmp.l #2,d0
            bne bh_n
            dc.w $4e5e,$4e75            ; BPM rekordbox attivo: l'analisi di fabbrica non scrive (unlk a6, rts)
bh_n:       move.l MODE,d0
            cmp.l #1,d0
            bne bh_go
            tst.l BPMOFF
            bne bh_go
            move.l $3005d8d8,d1
            add.l #10000,d1
            cmp.l #1000,d1              ; tempo sotto -90%: non corregge
            blt bh_go
            move.l 12(a6),d0
            dc.w $4c01,$0800            ; muls.l d1,d0
            add.l #5000,d0
            move.l #10000,d1
            jsr $30057e1c               ; d0 = d0 / d1
            move.l d0,12(a6)
bh_go:      jmp $30029c78

; Hook all'ingresso di 0x2A8CC (RAM 0x3002A2B0): calcolo di BPM x10 da un intervallo e scrittura in 0x3005D9AC.
; Con il BPM rekordbox attivo non fa nulla.
bpm_lock8cc: dc.w $4e56,$0000
            dc.w $4fef,$fff4
            move.l BPMST,d0
            cmp.l #2,d0
            bne bl_go
            dc.w $4e5e,$4e75            ; unlk a6, rts
bl_go:      jmp $3002a2b8               ; prosegue con movem.l d5-d7,(a7)

; BPM_SET (0x8C): flags u8 (bit0 = valido), traccia u8, BPM x100 u16 LE.
; Valido e 30,00..399,99: il BPM x10 (arrotondato) viene scritto in 0x3005D9AC appena la traccia corrente del lettore
; (0x3005D83F) e' quella indicata; attesa massima BPMPEND ms. Non valido o 0: rilascia. Fuori range: ignorato.
d_bpmset:   move.l RXLEN,d0
            cmp.l #4,d0
            blt dbs_ret
            moveq #0,d0
            move.b RXBUF,d0
            and.l #1,d0
            beq dbs_rel
            moveq #0,d1
            move.b RXBUF+3,d1
            lsl.l #8,d1
            moveq #0,d2
            move.b RXBUF+2,d2
            or.l d2,d1                  ; d1 = BPM x100
            tst.l d1
            beq dbs_rel
            cmp.l #3000,d1
            blt dbs_ret
            cmp.l #39999,d1
            bgt dbs_ret
            move.l d1,d0
            add.l #5,d0
            move.l #10,d1
            jsr $30057e1c               ; d0 = BPM x10
            move.l d0,BPMVAL
            moveq #0,d1
            move.b RXBUF+1,d1
            move.l BPMST,d2
            cmp.l #2,d2
            bne dbs_pend
            move.l BPMTRK,d2
            cmp.l d1,d2
            beq dbs_ret                 ; stessa traccia gia' attiva: nuovo valore, il tick lo applica
dbs_pend:   move.l d1,BPMTRK
            move.l MS,d0
            move.l d0,BPMT0
            moveq #1,d0
            move.l d0,BPMST
dbs_ret:    rts
dbs_rel:    bra bpm_release

; Rilascio: se il valore in RAM e' ancora il nostro lo azzera, cosi' per il brano dopo riparte l'analisi di fabbrica.
bpm_release: move.l BPMST,d0
            beq br_ret
            cmp.l #2,d0
            bne br_clr
            moveq #0,d1
            move.w $3005d9ac,d1
            move.l BPMVAL,d2
            cmp.l d2,d1
            bne br_a
            clr.w $3005d9ac
br_a:       moveq #0,d1
            move.w $3005d9aa,d1
            cmp.l d2,d1
            bne br_b
            clr.w $3005d9aa
br_b:       moveq #0,d1
            move.w $3005d9ac,d1
            bne br_clr
            clr.w $3005d9ae
br_clr:     clr.l BPMST
br_ret:     rts

; Tick (ogni ms, registri salvati dal chiamante): ogni 8 ms controlla la traccia, riscrive il BPM rekordbox se il firmware
; l'ha azzerato (reset al caricamento) e ricalcola il BPM mostrato (0x3005D9AE) con la stessa formula del firmware
; (0x16AC4..0x16B26) usando il tempo corrente 0x3005D8D8, che in USB scrive l'RP: il display resta coerente col pitch.
bpm_tick:   move.l BPMST,d0
            beq bt_ret
            move.l MODE,d0
            cmp.l #1,d0
            bne bpm_release
            move.l MS,d0
            and.l #7,d0
            bne bt_ret
            moveq #0,d0
            move.b $3005d83f,d0
            move.l BPMTRK,d2
            move.l BPMST,d1
            cmp.l #1,d1
            bne bt_act
            cmp.l d2,d0
            beq bt_on
            move.l MS,d1
            sub.l BPMT0,d1
            cmp.l #BPMPEND,d1
            ble bt_ret
            clr.l BPMST                 ; la traccia non e' arrivata: scartato
bt_ret:     rts
bt_on:      moveq #2,d1
            move.l d1,BPMST
            bra bt_ap
bt_act:     cmp.l d2,d0
            bne bpm_release             ; cambio traccia: sblocca
bt_ap:      move.l BPMVAL,d2
            moveq #0,d0
            move.w $3005d9ac,d0
            cmp.l d2,d0
            beq bt_a1
            move.w d2,$3005d9ac
bt_a1:      moveq #0,d0
            move.b PLST,d0
            moveq #0,d1
            move.w $3005d9aa,d1
            cmp.l #6,d0
            beq bt_a2
            tst.l d1
            beq bt_a3
bt_a2:      cmp.l d2,d1
            beq bt_a3
            move.w d2,$3005d9aa
bt_a3:      move.l BPMVAL,d0            ; x = BPM x10 * tempo
            move.l $3005d8d8,d1
            dc.w $4c01,$0800            ; muls.l d1,d0
            move.l d0,BPMX
            move.l #10000,d1
            jsr $30057e1c               ; d0 = x / 10000
            add.l BPMVAL,d0
            move.l d0,BPMY
            move.l BPMX,d0
            move.l #1000,d1
            jsr $30057de4               ; d0 = x mod 1000
            move.l BPMY,d2
            cmp.l #500,d0
            blt bt_a4
            addq.l #1,d2
bt_a4:      moveq #0,d0
            move.w $3005d9ae,d0
            and.l #$ffff,d2
            cmp.l d2,d0
            beq bt_ret
            move.w d2,$3005d9ae
            rts

build_state: lea sttab,a1               ; tabella (indirizzo, n byte), 0 = fine
            lea STBUF,a2
bs_lp:      move.l (a1)+,d0
            beq bs_end
            move.l d0,a0
            move.l (a1)+,d2
bs_c:       move.b (a0)+,d0
            move.b d0,(a2)+
            subq.l #1,d2
            bne bs_c
            bra bs_lp
bs_end:     rts

; ---------------------------------------------------------------------
; Hook pannello (sostituisce clr.b $3005d937 a 0x30020690): pacchetto
; di 6 byte completo in 0x305fded0..d5, somma parziale in ded6.
; ---------------------------------------------------------------------
phook:      clr.b $3005d937
            lea -48(sp),sp
            movem.l d0-d7/a0-a3,(sp)
            move.l MAGIC,d0
            cmp.l #MAGICV,d0
            bne ph_end
            lea $305fded0,a1
            bsr psum
            moveq #0,d1
            move.b 5(a1),d1
            lsl.l #8,d1
            move.b 4(a1),d1
            cmp.l d0,d1
            bne ph_end                  ; checksum errato: non tocco nulla
            moveq #0,d2
            move.b (a1),d2
            and.l #$17,d2               ; 0x15 tasti, 0x16/0x1e jog, 0x17 slider
            sub.l #$15,d2
            blt ph_end
            cmp.l #3,d2
            bge ph_end
            lsl.l #2,d2
            move.l (a1),d0
            cmp.l #4,d2                 ; jog in movimento: velocita', ogni pacchetto conta
            bne ph_dbl
            moveq #0,d1
            move.b 1(a1),d1
            btst #7,d1
            beq ph_dbl
            tst.l ACKED
            beq ph_mod
            lea LAST,a0
            move.l d0,0(a0,d2)
            bra ph_send
ph_dbl:     lea PREV,a0
            move.l 0(a0,d2),d1
            move.l d0,0(a0,d2)
            cmp.l d0,d1                 ; due pacchetti identici di fila
            bne ph_mod
            tst.l ACKED
            beq ph_mod
            lea LAST,a0
            move.l 0(a0,d2),d1
            cmp.l d0,d1
            beq ph_mod                  ; inoltro solo i cambi
            move.l d0,0(a0,d2)
ph_send:    moveq #2,d3
            moveq #6,d4
            move.l a1,a2
            bsr send_frame
ph_mod:     move.l MASK,d3
            cmp.l #4,d2
            beq ph_jog
            tst.l d2
            bne ph_end
            moveq #0,d1
            move.b 3(a1),d1             ; B3 com'e' arrivato (per il multicue)
            move.l d1,RAWK
            move.b 2(a1),d1             ; B2 (BEAT LOOP)
            move.l d1,RAWK2
            move.l CHIDE,d1             ; tasti: bit da nascondere (multicue)
            btst #0,d3
            beq pm1
            or.l #$30,d1                ; TRACK -/+
pm1:        btst #1,d3
            beq pm2
            or.l #$c0,d1                ; FOLDER -/+
pm2:        btst #3,d3
            beq pm3
            or.l #$800000,d1            ; EJECT
pm3:        btst #4,d3
            beq pm3b
            or.l #$01,d1                ; CUE
pm3b:       btst #6,d3                  ; HOLD/RESET: nascosto solo se JET, ZIP e WAH sono spenti
            beq pm3c
            move.l #$3005d872,a0
            tst.b (a0)
            bne pm3c
            tst.b 1(a0)
            bne pm3c
            tst.b 2(a0)
            bne pm3c
            or.l #$8000,d1              ; HOLD (B2 0x80)
pm3c:       btst #5,d3
            beq pm5
            or.l #$200000,d1            ; MASTER TEMPO
            btst #5,d3                  ; build 182: con MASTER TEMPO nascosto anche TEMPO RANGE (B1 0x40): lo gestisce
            beq pm5                     ; l'RP (breve = al firmware, lungo = pitch +-100%). Stessa lunghezza di prima.
            or.l #$400000,d1            ; TEMPO RANGE
pm5:        btst #7,d3                  ; PLAY/PAUSE (modo VINYL: lo avvia e lo ferma l'RP con INJECT_KEY)
            beq pm4
            or.l #$02,d1
pm4:        move.l INJ,d4
            move.l d1,d0
            or.l d4,d0
            beq ph_end
            move.l (a1),d0
            eor.l #$ffffffff,d1
            and.l d1,d0
            or.l d4,d0
            move.l d0,(a1)
            bsr psum                    ; nuova checksum coerente
            move.b d0,4(a1)
            move.l d0,d1
            lsr.l #8,d1
            move.b d1,5(a1)
            move.w d0,6(a1)
            bra ph_end
ph_jog:     btst #2,d3
            beq ph_end
            move.b 4(a1),d0             ; jog nascosta: invalido il pacchetto
            eor.l #$5a,d0
            move.b d0,4(a1)
ph_end:     movem.l (sp),d0-d7/a0-a3
            lea 48(sp),sp
            rts

psum:       moveq #0,d0                 ; d0 = somma dei 4 byte (a1). Usa d1.
            moveq #0,d1
            move.b (a1),d1
            add.l d1,d0
            move.b 1(a1),d1
            add.l d1,d0
            move.b 2(a1),d1
            add.l d1,d0
            move.b 3(a1),d1
            add.l d1,d0
            rts

; =====================================================================
; Multicue rekordbox (solo USB). Lista dall'RP con CUE_LIST (0x8D): traccia, n, n x u32 LE = posizione in frame
; (1/75 s) dall'inizio della traccia. Barra della durata (record 11, 20 segmenti): cue al 50% (acceso a render
; alterni), in selezione il cue scelto lampeggia (100 ms acceso, 100 ms spento). SEARCH - e + insieme aprono la
; selezione, da soli scorrono i cue (al rilascio), CUE carica il cue scelto, - e + insieme di nuovo escono.
; Caricamento: pausa, inizio della traccia corrente spostato nella TOC in RAM sul punto (TRACK - in pausa porta
; li' il lettore), TOC ripristinata, ritocco col frame search (3,3/4,N) del firmware, poi CUE in pausa fissa il
; punto (stato 6). AUTO CUE e' spento durante l'operazione e poi ripristinato.
; =====================================================================
; CUE_LIST (0x8D): traccia u8, n u8, auto u8 (indice del primo memory cue da caricare al load, $FF nessuno),
; riservato u8, poi n voci da 8 byte: posizione u32 LE e durata del loop u32 LE (frame da 1/75 s, 0 = punto).
d_cueset:   move.l RXLEN,d0
            cmp.l #4,d0
            blt dcs_ret
            moveq #0,d2
            move.b RXBUF+1,d2           ; n
            cmp.l #CUEMAX,d2
            ble dcs_a
            moveq #CUEMAX,d2
dcs_a:      move.l RXLEN,d0
            subq.l #4,d0
            lsr.l #3,d0                 ; voci presenti nel frame
            cmp.l d0,d2
            ble dcs_b
            move.l d0,d2
dcs_b:      clr.l CUEMODE
            clr.l CUEN
            clr.l LPON
            moveq #0,d3                 ; i
            lea RXBUF+4,a1
            lea CUEPOS,a2
            lea CUELEN,a3
dcs_lp:     cmp.l d2,d3
            bge dcs_end
            bsr rdle32
            move.l d0,(a2)+
            bsr rdle32
            move.l d0,(a3)+
            addq.l #1,d3
            bra dcs_lp
dcs_end:    moveq #0,d0
            move.b RXBUF,d0
            move.l d0,CUETRK
            clr.l CUESEL
            move.l d2,CUEN
            moveq #0,d0
            move.b RXBUF+2,d0           ; primo memory cue al caricamento
            cmp.l d2,d0
            bge dcs_noa
            addq.l #1,d0
            move.l d0,CUEAUTO
            tst.l CUEAFRC               ; se il brano si sta caricando: AUTO CUE acceso finche' non arriva sul cue
            bne dcs_ret
            moveq #0,d0
            move.b $3005d83f,d0
            cmp.l CUETRK,d0
            bne dcs_frc
            moveq #0,d0
            move.b PLST,d0
            cmp.l #2,d0
            bgt dcs_ret
dcs_frc:    moveq #0,d0
            move.b $3005d897,d0
            move.l d0,CUEAACS
            moveq #1,d0
            move.b d0,$3005d897
            move.l d0,CUEAFRC
            bra dcs_ret
dcs_noa:    clr.l CUEAUTO
            bsr auto_rest
dcs_ret:    rts
rdle32:     moveq #0,d0                 ; (a1)+ little-endian -> d0 (usa d1, d4)
            lea 4(a1),a0
            moveq #4,d4
rle_by:     lsl.l #8,d0
            moveq #0,d1
            move.b -(a0),d1
            or.l d1,d0
            subq.l #1,d4
            bne rle_by
            addq.l #4,a1
            rts
auto_rest:  tst.l CUEAFRC               ; AUTO CUE di nuovo come l'aveva lasciato l'utente
            beq ar_ret
            move.l CUEAACS,d0
            move.b d0,$3005d897
            clr.l CUEAFRC
ar_ret:     rts

; GRID (0x8E): traccia u8, valido u8, battito di riferimento u32 LE e durata del battito u32 LE, in 1/100 di frame
; dall'inizio della traccia (tempo normale). Con la griglia valida BEAT LOOP in play parte sul battito successivo.
d_grid:     move.l RXLEN,d0
            cmp.l #10,d0
            blt dg_ret
            clr.l GRON
            lea RXBUF+2,a1
            bsr rdle32
            move.l d0,GRREF
            bsr rdle32
            move.l d0,GRPER
            moveq #0,d0
            move.b RXBUF,d0
            move.l d0,GRTRK
            move.b RXBUF+1,d0
            and.l #1,d0
            beq dg_ret
            move.l GRPER,d1
            cmp.l #1000,d1              ; battito tra 10 e 300 frame (15..450 BPM)
            blt dg_ret
            cmp.l #30000,d1
            bgt dg_ret
            move.l d0,GRON
dg_ret:     rts

; d0 = numero di traccia -> d0 = inizio assoluto in frame dalla TOC in RAM (BCD m:s:f in 0x305D1279 + 4n)
tocabs:     lea -16(sp),sp
            movem.l d1-d3/a0,(sp)
            move.l #$305d1279,a0
            lsl.l #2,d0
            adda.l d0,a0
            moveq #0,d0
            move.b (a0),d0
            bsr bcd2
            move.l #4500,d1
            dc.w $4c01,$0800            ; muls.l d1,d0
            move.l d0,d3
            moveq #0,d0
            move.b 1(a0),d0
            bsr bcd2
            moveq #75,d1
            dc.w $4c01,$0800            ; muls.l d1,d0
            add.l d0,d3
            moveq #0,d0
            move.b 2(a0),d0
            bsr bcd2
            add.l d3,d0
            movem.l (sp),d1-d3/a0
            lea 16(sp),sp
            rts
bcd2:       move.l d0,d1                ; BCD -> binario (usa d1, d2)
            lsr.l #4,d1
            and.l #15,d0
            move.l d1,d2
            lsl.l #3,d1
            add.l d2,d1
            add.l d2,d1
            add.l d1,d0
            rts
bin2bcd:    move.l d1,-(sp)             ; d0 (0..99) -> BCD
            moveq #10,d1
            jsr $30057e08               ; d0 = /10, d1 = resto
            lsl.l #4,d0
            or.l d1,d0
            move.l (sp)+,d1
            rts
; d0 = traccia -> d0 = durata in frame (fino alla traccia dopo o al lead-out 0x3005D804)
toclen:     lea -12(sp),sp
            movem.l d1-d3,(sp)
            move.l d0,d2
            bsr tocabs
            move.l d0,d3
            moveq #0,d1
            move.b $3005d830,d1         ; ultima traccia
            cmp.l d2,d1
            bne tl_nx
            move.l $3005d804,d0
            bra tl_sub
tl_nx:      move.l d2,d0
            addq.l #1,d0
            bsr tocabs
tl_sub:     sub.l d3,d0
            movem.l (sp),d1-d3
            lea 12(sp),sp
            rts

; Scrive d0 (frame assoluti) come BCD m:s:f nella voce TOC della traccia d2
tocput:     lea -16(sp),sp
            movem.l d0-d1/d3/a0,(sp)
            move.l #$305d1279,a0
            move.l d2,d1
            lsl.l #2,d1
            adda.l d1,a0
            move.l #4500,d1
            jsr $30057e08               ; d0 = minuti, d1 = resto
            move.l d1,d3
            bsr bin2bcd
            move.b d0,(a0)
            move.l d3,d0
            moveq #75,d1
            jsr $30057e08               ; d0 = secondi, d1 = frame
            move.l d1,d3
            bsr bin2bcd
            move.b d0,1(a0)
            move.l d3,d0
            bsr bin2bcd
            move.b d0,2(a0)
            movem.l (sp),d0-d1/d3/a0
            lea 16(sp),sp
            rts

; Ripristina la voce TOC e AUTO CUE se l'operazione li aveva cambiati
cue_rest:   tst.l CTOCM
            beq cr_ret
            moveq #0,d0
            move.l CUEOTRK,d0
            lsl.l #2,d0
            move.l #$305d1279,a0
            adda.l d0,a0
            move.l CUETOC,d0
            move.b d0,2(a0)
            lsr.l #8,d0
            move.b d0,1(a0)
            lsr.l #8,d0
            move.b d0,(a0)
            move.l CUEAC,d0
            move.b d0,$3005d897
            clr.l CTOCM
cr_ret:     rts

; Tick 1 ms (registri salvati dal chiamante)
cue_tick:   moveq #0,d7
            move.l MODE,d0
            cmp.l #1,d0
            bne ct_act
            tst.l SAFEST
            bne ct_act
            tst.l CUEN
            beq ct_act
            moveq #0,d0
            move.b $3005d83f,d0
            cmp.l CUETRK,d0
            bne ct_act
            moveq #0,d0
            move.b PLST,d0
            cmp.l #3,d0
            blt ct_act
            cmp.l #6,d0
            bgt ct_act
            moveq #1,d7
ct_act:     move.l d7,CUEACT
            bsr cue_extra
            move.l CUEACT,d7
            tst.l CUEOP
            bne ct_op
            tst.l d7
            bne ct_keys
            clr.l CUEMODE
            clr.l CPASS
            clr.l CSTT
            clr.l CREL
            bra ct_hide
ct_keys:    move.l RAWK,d5
            and.l #$0f,d5               ; CUE, PLAY, SEARCH -, SEARCH +
            tst.l CUEMODE
            bne ct_mode
            moveq #$0c,d1               ; build 223: SEARCH subito al firmware; la selezione la apre l'RP (0xA4). SEARCH - e +
            move.l d1,CPASS             ; insieme non si possono leggere: stesso ingresso analogico (KD2)
            bra ct_hide
; build 233 (codice morto dalla 223): punto CUE del firmware da parte (tick, CUE premuto in play), poi come l'aggiornamento del CUE con loop
cue_sv:     lea $305fe0dc,a0
            lea ZHSV,a1
            moveq #14,d0                ; IN e OUT (28 byte l'uno)
cue_s:      move.l (a0)+,(a1)+
            subq.l #1,d0
            bne cue_s
            move.l $3005da80,(a1)+
            move.w $3005d83c,(a1)+
            move.b $3005d85b,(a1)+      ; CUE valido
            move.b $3005d85c,(a1)+      ; RELOOP possibile
            rts
            ds.b 0
; build 223: qui c'era l'attesa del doppio SEARCH (ct_k1..ct_k4, non piu' raggiunta). CUEST per STATE: bit 4 = il display mostra il
; tempo rimanente. Sta qui e non in pcmz.asm perche' gira dall'accensione, quando la seconda zona non e' ancora copiata in RAM.
ct_k1:
cue_st:     tst.b $3005d87f
            beq cue_s1
            or.l #$10,d0
cue_s1:     tst.l ZSP                   ; build 224: passaggio al cue in corso
            beq cue_s2
            moveq #2,d1
            or.l d1,d0
cue_s2:     move.l d0,CUEST
            rts
; build 233: memoria del CUE del firmware (0x30038724, al posto di cmp.l d0,d4 / ble / cmp.l d5,d3 / blt). Vuole 30 settori prima del cue:
; dopo un passaggio non ci sono, aspettava ~6 s con TRACK fermo e poi rinunciava (CUE in attesa muto). In USB si copia dal cue in poi, come il
; firmware fa coi CD-ROM. TRACK durante l'attesa: si rinuncia subito. CUE temporaneo: la memoria resta quella dell'utente.
; d3 = settori prima, d4 = dopo, d5 = 30, d6 = primo, d0 = 150. Z o N = non ancora
cue_mem:    cmp.l d5,d3
            bge cue_m2
            tst.l VDON
            beq cue_m3
            add.l d5,d0
            moveq #0,d5
            move.l $3005da80,d6
            moveq #0,d3
            move.b PLST,d3
            subq.l #2,d3
            bne cue_m1
            clr.w $3005da48
cue_m3:     moveq #0,d4
cue_m2:     cmp.l d0,d4
            rts
cue_m1:     move.l ZHMA,d3
            subq.l #1,d3
            bne cue_m2
            tst.l ZHP
            beq cue_m2
            move.w #$1388,d3
            move.w d3,$3005da48
            bra cue_m3
cue_rs:     move.l (a0)+,$3005da80
            move.w (a0)+,$3005d83c
            move.b (a0)+,$3005d85b
            move.b (a0)+,$3005d85c
            rts
            ds.b 0
ct_mode:    move.l d5,d1
            and.l #$0c,d1
            tst.l CREL
            beq ct_m1
            tst.l d1
            bne ct_mcue
            clr.l CREL
            clr.l CDOWN
            bra ct_mcue
ct_m1:      tst.l d1                    ; build 233: scelta alla pressione, non al rilascio (stessa lunghezza)
            bne ct_m1a
            clr.l CDOWN
            bra ct_mcue
ct_m1a:     tst.l CDOWN
            bne ct_mcue
            move.l d1,CDOWN
            move.l d1,d0
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
ct_m2:      move.l CUESEL,d2
            cmp.l #$04,d0
            bne ct_m3
            tst.l d2                    ; SEARCH -: precedente
            bne ct_m2b
            move.l CUEN,d2
ct_m2b:     subq.l #1,d2
            bra ct_m4
ct_m3:      addq.l #1,d2                ; SEARCH +: successivo
            cmp.l CUEN,d2
            blt ct_m4
            moveq #0,d2
ct_m4:      move.l d2,CUESEL
ct_mcue:    move.l PRVK,d0              ; CUE premuto: carica il cue scelto
            eor.l #$ffffffff,d0
            and.l d5,d0
            move.l d0,d1
            and.l #2,d1
            beq ct_mc1
            moveq #1,d1                 ; PLAY: salta al cue con beat matching e prosegue in play
            move.l d1,CPLAYGO
            bra ct_mgo
ct_mc1:     and.l #1,d0
            beq ct_hide
            clr.l CPLAYGO               ; CUE: pausa sul cue
ct_mgo:     clr.l CREL                  ; build 226: la pagina resta aperta (prima clr.l CUEMODE, stessa lunghezza)
            moveq #1,d0
            jsr PZSP                    ; build 224: PLAY dal play = passaggio senza interruzione (pz_sp); al posto di move.l d0,CUEOP
            bra ct_hide
; ---- caricamento del cue ----
ct_op:      move.l PRVK,d0              ; PLAY premuto durante il caricamento: in coda
            eor.l #$ffffffff,d0
            and.l RAWK,d0
            and.l #2,d0
            beq ct_op0
            move.l d0,CPLAYQ
ct_op0:     moveq #0,d6
            move.b PLST,d6              ; d6 = stato del lettore
            move.l MS,d4
            sub.l CUETM,d4              ; d4 = ms nella fase
            move.l CUEOP,d0
            cmp.l #1,d0
            bne co_2
            moveq #0,d0
            move.b $3005d83f,d0
            move.l d0,CUEOTRK
            bsr tocabs
            move.l CUESEL,d1
            lsl.l #2,d1
            lea CUEPOS,a0
            adda.l d1,a0
            add.l (a0),d0
            move.l d0,CUET
            move.l CUESEL,d0
            move.l d0,CUELAST
            clr.l LPON
            clr.l BLON
            clr.l CUE2X
            clr.l CPLAYQ
            move.l CPLAYGO,d0
            move.l d0,CPLAYQ            ; conferma con PLAY: partira' appena il lettore e' pronto
            clr.l BMOK
            tst.l d0
            beq bm_x
            cmp.l #3,d6
            beq bm_a
            cmp.l #4,d6
            bne bm_x
bm_a:       tst.l GRON                  ; beat matching: serve la griglia della traccia in play
            beq bm_x
            move.l CUEOTRK,d0
            cmp.l GRTRK,d0
            bne bm_x
            move.l CUESEL,d1
            lsl.l #2,d1
            lea CUEPOS,a0
            adda.l d1,a0
            move.l CUET,d3
            sub.l (a0),d3               ; d3 = inizio della traccia (frame assoluti)
            move.l $3005da88,d2
            sub.l d3,d2                 ; d2 = posizione attuale dall'inizio della traccia
            bmi bm_x
            move.l (a0),d0
            bsr bm_phase
            move.l d0,BMPC              ; fase del cue nel battito
            move.l d2,d0
            bsr bm_phase
            move.l d0,BMP0              ; fase della posizione attuale
            move.l MS,d0
            move.l d0,BMT0
            moveq #1,d0
            move.l d0,BMOK
bm_x:       move.l MS,d0
            move.l d0,CUETM
            cmp.l #3,d6
            beq co_1p
            cmp.l #4,d6
            beq co_1p
            moveq #2,d0                 ; pausa o attesa cue: si passa alla fase 2
            cmp.l #5,d6
            beq co_set
            cmp.l #6,d6
            beq co_set
            bra co_abort
co_1p:      moveq #2,d0                 ; in play: prima la pausa
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
            moveq #2,d0
            bra co_set
; fase 2: si porta il lettore in pausa (stato 5), da dove TRACK - con AUTO CUE spento va sul punto e resta in pausa
; (l'hook di drv_cmd tiene la traccia del cue anche se il firmware sceglierebbe la precedente).
;  - in attesa cue lontano dall'inizio: tocco SEARCH - (frame search di 1), il lettore passa in pausa;
;  - in attesa cue vicino all'inizio (li' il frame search non va): PLAY e subito PLAY, quando il lettore e' pronto.
co_2:       cmp.l #2,d0
            bne co_3
            cmp.l #4000,d4
            bgt co_abort
            tst.l INJMS
            bne co_ret
            cmp.l #CGAP,d4
            blt co_ret
            clr.l CUEMB
            cmp.l #5,d6
            bne co_2b
            moveq #3,d0
            bra co_set
co_2b:      cmp.l #6,d6
            bne co_2c
            tst.l CUE2X
            bne co_ret
            bsr cue_rel                 ; d0 = frame dall'inizio della traccia
            cmp.l #CNEAR,d0
            blt co_2n
            moveq #4,d0                 ; SEARCH -
            bra co_2i
co_2n:      tst.b $3005d87c             ; vicino all'inizio: PLAY appena pronto
            bne co_ret
            moveq #2,d0
            bra co_2i
co_2c:      cmp.l #3,d6
            beq co_2d
            cmp.l #4,d6
            bne co_ret
co_2d:      tst.l CUE2X                 ; play partito da qui: pausa, ripetuta ogni CRETRY ms finche' non arriva
            beq co_ret
            move.l CUE2X,d0
            cmp.l #1,d0
            beq co_2e
            cmp.l #CRETRY,d4
            blt co_ret
co_2e:      moveq #2,d0                 ; ... e subito pausa
            move.l d0,INJ
            move.l d0,CUE2X
            moveq #INJHOLD,d0
            move.l d0,INJMS
            move.l MS,d0
            move.l d0,CUETM
            bra co_ret
co_2i:      move.l d0,INJ
            moveq #1,d0
            move.l d0,CUE2X
            moveq #INJHOLD,d0
            move.l d0,INJMS
            move.l MS,d0
            move.l d0,CUETM
            bra co_ret
cue_rel:    move.l CUEOTRK,d0
            bsr tocabs
            move.l $3005da88,d1
            sub.l d0,d1
            move.l d1,d0
            rts
co_3:       cmp.l #3,d0
            bne co_4
            tst.l INJMS
            bne co_ret
            cmp.l #CGAP,d4              ; tasto rilasciato da almeno CGAP ms prima del prossimo
            blt co_ret
            moveq #0,d0
            move.b $3005d897,d0         ; AUTO CUE salvato; spento (modo A) o acceso (modo B)
            move.l d0,CUEAC
            move.l CUEMB,d0
            move.b d0,$3005d897
            move.l CUEOTRK,d2
            move.l d2,d0
            lsl.l #2,d0
            move.l #$305d1279,a0
            adda.l d0,a0
            moveq #0,d0
            move.b (a0),d0
            lsl.l #8,d0
            move.b 1(a0),d0
            lsl.l #8,d0
            move.b 2(a0),d0
            move.l d0,CUETOC
            moveq #1,d0
            move.l d0,CTOCM
            move.l CUET,d0
            bsr tocput                  ; inizio traccia = punto di cue
            moveq #$10,d0               ; TRACK -: il lettore va all'"inizio" e resta in pausa
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
            move.l #-1,d0
            move.l d0,CPOS0
            moveq #4,d0
            bra co_set
co_4:       cmp.l #4,d0
            bne co_5
            cmp.l #5000,d4
            bgt co_abort
            cmp.l #400,d4
            blt co_ret
            move.l MS,d0
            and.l #63,d0
            bne co_ret
            cmp.l #5,d6
            beq co_4b
            cmp.l #6,d6
            bne co_4c
co_4b:      move.l $3005da88,d0
            cmp.l CPOS0,d0
            beq co_4d
co_4c:      move.l $3005da88,d0
            move.l d0,CPOS0
            bra co_ret
co_4d:      bsr cue_rest                ; arrivato e fermo
            cmp.l #6,d6                 ; arrivato in attesa cue (AUTO CUE, modo B): il cue e' gia' fissato
            bne co_4g
            moveq #7,d0
            bra co_set
co_4g:
            move.l CUET,d0
            sub.l $3005da88,d0          ; scarto
            beq co_6
            move.l d0,d1
            bpl co_4e
            moveq #0,d1
            sub.l d0,d1
co_4e:      cmp.l #150,d1
            bgt co_6
            move.l d0,CUEFIX            ; il hook di drv_cmd sostituisce il passo del frame search
            moveq #8,d1                 ; SEARCH +
            tst.l d0
            bpl co_4f
            moveq #4,d1                 ; SEARCH -
co_4f:      move.l d1,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
            moveq #5,d0
            bra co_set
co_6:       moveq #6,d0
            bra co_set
co_5:       cmp.l #5,d0
            bne co_6x
            tst.l INJMS
            bne co_ret
            move.l $3005da88,d0
            cmp.l CUET,d0
            beq co_6
            cmp.l #600,d4
            bgt co_6
            bra co_ret
co_6x:      cmp.l #6,d0
            bne co_6y
            tst.l INJMS
            bne co_ret
            cmp.l #CGAP,d4
            blt co_ret
            moveq #1,d0                 ; CUE in pausa: punto di cue qui, attesa (stato 6)
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
            moveq #7,d0
            bra co_set
; fase 8: confermato con PLAY, il lettore e' sul cue (attesa cue). Si aspetta che il battito della traccia che suonava
; (fase BMP0 + tempo trascorso a 7,5 centesimi di frame per ms) coincida con la fase del cue, poi PLAY.
co_6y:      cmp.l #8,d0
            bne co_7
            move.l MS,d0
            sub.l BMT0,d0
            cmp.l #4000,d0
            bgt co_end0
            move.l d0,d1
            lsl.l #4,d0
            sub.l d1,d0
            lsr.l #1,d0
            add.l BMP0,d0
            move.l GRPER,d1
            jsr $30057e08               ; d1 = fase attuale
            move.l BMPC,d0
            sub.l d1,d0
            bge bm_p
            add.l GRPER,d0
bm_p:       cmp.l #BMLEAD+8,d0
            bgt co_ret
            bra co_end0
co_7:       cmp.l #3000,d4
            bgt co_end
            cmp.l #6,d6
            bne co_ret
            tst.b $3005d87c             ; memoria del cue pronta: il firmware accetta PLAY
            bne co_ret
co_end:     tst.l BMOK
            beq co_end0
            tst.l CPLAYQ
            beq co_end0
            move.l CUEOP,d0
            cmp.l #8,d0
            beq co_end0
            moveq #8,d0
            bra co_set
co_end0:    tst.l CPLAYQ                ; PLAY premuto durante il caricamento: lo passo adesso
            beq co_end1
            moveq #2,d0
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
co_end1:
            clr.l BMOK
            clr.l CPLAYGO
            clr.l CUEFIX
            clr.l CUEOP
            bsr auto_rest
            move.l CUELAST,d0           ; voce con loop: OUT automatico alla fine del loop
            lsl.l #2,d0
            lea CUELEN,a0
            adda.l d0,a0
            move.l (a0),d0
            beq co_ret
            add.l CUET,d0
            move.l d0,LPOUT
            moveq #0,d0
            move.b $3005d83f,d0
            move.l d0,LPTRK
            moveq #1,d0
            move.l d0,LPON
            bra co_ret
co_abort:   clr.l BMOK
            clr.l CPLAYGO
            bsr cue_rest
            clr.l CUEFIX
            clr.l CUEOP
            bsr auto_rest
            bra co_ret
co_set:     move.l d0,CUEOP
            move.l MS,d0
            move.l d0,CUETM
co_ret:
ct_hide:    moveq #0,d0
            tst.l CUEOP
            beq ch_1
            moveq #$3f,d0               ; durante il caricamento: CUE, PLAY, SEARCH, TRACK nascosti
            bra ch_set
ch_1:       tst.l CUEMODE
            beq ch_2
            moveq #$0f,d0               ; in selezione CUE e PLAY nascosti: conferma la patch
            bra ch_set
ch_2:       tst.l CUEACT
            beq ch_set
            moveq #$0c,d0
            move.l CPASS,d1
            eor.l #$ffffffff,d1
            and.l d1,d0
ch_set:     tst.l CUEOP
            bne ch_set2
            tst.l GRACT
            beq ch_set2
            or.l #$0100,d0              ; BEAT LOOP: lo inietta la patch sul battito
ch_set2:    move.l d0,CHIDE
            moveq #0,d0                 ; stato per STATE: bit7 attivo, bit1 caricamento, bit0 selezione
            tst.l CUEACT
            beq cs_1
            or.l #$80,d0
cs_1:       tst.l CUEOP
            beq cs_2
            or.l #2,d0
cs_2:       tst.l CUEMODE
            beq cs_3
            or.l #1,d0
cs_3:       tst.l LPON
            beq cs_4
            or.l #4,d0
cs_4:       tst.l BLON
            beq cs_5
            or.l #8,d0
cs_5:       jsr cue_st                  ; build 223: CUEST con il bit 4 = tempo rimanente (stessa lunghezza)
            move.l RAWK,d0
            move.l d0,PRVK
            move.l RAWK2,d0
            move.l d0,PRVK2
            rts


; Ogni ms, prima dei tasti: primo memory cue al caricamento, OUT automatico dei loop salvati, BEAT LOOP sul battito.
cue_extra:  move.l MODE,d0
            cmp.l #1,d0
            beq cx_usb
            clr.l GRACT
            rts
cx_usb:     moveq #0,d5
            move.b $3005d83f,d5         ; d5 = traccia
            moveq #0,d6
            move.b PLST,d6              ; d6 = stato
; -- primo memory cue --
            tst.l CUEAUTO
            beq cx_lp
            tst.l CUEOP
            bne cx_lp
            cmp.l CUETRK,d5
            beq cx_a1
            cmp.l #3,d6                 ; un altro brano caricato e fermo: niente
            blt cx_lp
            cmp.l #6,d6
            bgt cx_lp
            clr.l CUEAUTO
            bsr auto_rest
            bra cx_lp
cx_a1:      tst.l CUEACT
            beq cx_lp
            move.l CUEAUTO,d0
            subq.l #1,d0
            move.l d0,CUESEL
            clr.l CUEAUTO
            clr.l CUEMODE
            moveq #1,d0
            move.l d0,CUEOP
; -- OUT automatico del loop salvato --
cx_lp:      tst.l LPON
            beq cx_bl
            cmp.l LPTRK,d5
            bne cx_lpx
            cmp.l #3,d6
            bne cx_bl
            move.l $3005da88,d0
            move.l LPOUT,d1
            sub.l d0,d1                 ; frame alla fine del loop
            bmi cx_lpx                  ; gia' oltre (salto): rinuncio
            cmp.l #LPCOMP,d1
            bgt cx_bl
            tst.l INJMS
            bne cx_bl
            move.l #$0400,d0            ; OUT: il loop va dal punto di cue (IN) a qui
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
cx_lpx:     clr.l LPON
; -- BEAT LOOP sul battito successivo --
cx_bl:      moveq #0,d7
            tst.l GRON
            beq cx_g0
            cmp.l GRTRK,d5
            bne cx_g0
            tst.l SAFEST
            bne cx_g0
            cmp.l #3,d6
            bne cx_g0
            moveq #1,d7
cx_g0:      move.l d7,GRACT
            tst.l BLON
            bne cx_b2
            tst.l d7
            beq cx_ret
            move.l RAWK2,d0             ; BEAT LOOP premuto ora?
            move.l PRVK2,d1
            eor.l #$ffffffff,d1
            and.l d1,d0
            and.l #1,d0
            beq cx_ret
            move.l d5,d0                ; prossimo battito: rel100 = (pos - inizio) x 100
            bsr tocabs
            move.l d0,d3                ; d3 = inizio traccia
            move.l $3005da88,d0
            addq.l #BLMIN,d0            ; almeno BLMIN frame avanti
            sub.l d3,d0
            moveq #100,d1
            dc.w $4c01,$0800            ; muls.l d1,d0
            sub.l GRREF,d0
            bpl cx_b1
            moveq #0,d0                 ; prima del battito di riferimento: quello
            bra cx_b1b
cx_b1:      move.l GRPER,d1
            add.l d1,d0
            subq.l #1,d0
            jsr $30057e08               ; d0 = battiti (per eccesso)
            move.l GRPER,d1
            dc.w $4c01,$0800            ; muls.l d1,d0
cx_b1b:     add.l GRREF,d0
            add.l #50,d0
            moveq #100,d1
            jsr $30057e08
            add.l d3,d0
            sub.l #BLCOMP,d0
            move.l d0,BLPEND
            moveq #1,d0
            move.l d0,BLON
            move.l MS,d0
            move.l d0,BLT0
            rts
cx_b2:      tst.l d7                    ; in attesa del battito
            beq cx_bx
            move.l MS,d0
            sub.l BLT0,d0
            cmp.l #3000,d0
            bgt cx_bx
            move.l $3005da88,d0
            cmp.l BLPEND,d0
            blt cx_ret
            move.l #$0100,d0            ; BEAT LOOP al firmware adesso
            or.l INJ,d0
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
cx_bx:      clr.l BLON
cx_ret:     rts

; Hook all'ingresso di drv_cmd (0x1509C): con CUEFIX il frame search in pausa (3, 3/4, n) diventa di |CUEFIX| frame
drv_hook:   tst.l VDON
            beq dh_n
            bsr vm_drvc
dh_n:       tst.l CTOCM                 ; TOC spostata: un salto di traccia va sempre alla traccia del cue
            beq dh_0
            move.l 4(sp),d0
            and.l #$ff,d0
            cmp.l #2,d0
            beq dh_t
            cmp.l #4,d0
            bne dh_0
dh_t:       move.l 8(sp),d0
            and.l #$ff,d0
            cmp.l #1,d0
            bne dh_0
            move.l CUEOTRK,d0
            move.l d0,12(sp)
            move.w d0,$3005d8c0         ; traccia di destinazione del firmware
dh_0:       tst.l CUEFIX
            beq dh_go
            move.l 4(sp),d0
            and.l #$ff,d0
            cmp.l #3,d0
            bne dh_go
            move.l 8(sp),d0
            and.l #$ff,d0
            cmp.l #3,d0
            beq dh_fix
            cmp.l #4,d0
            bne dh_go
dh_fix:     move.l CUEFIX,d0
            bpl dh_p
            moveq #0,d1
            sub.l d0,d1
            move.l d1,12(sp)
            moveq #4,d1
            move.l d1,8(sp)
            bra dh_c
dh_p:       move.l d0,12(sp)
            moveq #3,d1
            move.l d1,8(sp)
dh_c:       clr.l CUEFIX
dh_go:      dc.w $4e56,$fff8            ; link.w a6,#-8
            dc.w $4fef,$fff0            ; lea -16(a7),a7
            jmp $30014a88

; Barra della durata dopo il render (registri salvati qui). Segmento = 19 x posizione / durata, come il firmware (0x28A88).
; Qui si calcolano solo le maschere (20 bit): CMD cue al 50%, CMS cue scelto, CBL lampeggio acceso. Le applica cpy_hook
; a ogni copia dei record verso il buffer di trasmissione, cosi' il 50% alterna davvero un quadro si' e uno no.
cue_draw:   lea -48(sp),sp
            movem.l d0-d7/a0-a3,(sp)
            moveq #0,d3                 ; CMD
            moveq #0,d2                 ; CMS
            tst.l CUEMODE               ; build 223: barra originale; solo a pagina dei cue aperta (RP, TIME MODE) lampeggia il segmento
            nop                         ; del cue scelto. nop: stessa lunghezza di prima
            nop
            nop
            beq cd_off
            tst.l SAFEST
            bne cd_off
            tst.l CTOCM
            bne cd_off
            move.l CUEN,d7
            beq cd_off
            moveq #0,d0
            move.b $3005d83f,d0
            cmp.l CUETRK,d0
            bne cd_off
            moveq #0,d1
            move.b PLST,d1
            cmp.l #2,d1
            blt cd_off
            cmp.l #8,d1
            bgt cd_off
            bsr toclen
            move.l d0,d6                ; d6 = durata
            ble cd_off
            move.l MS,d0
            move.l #CBLINK,d1
            jsr $30057e08
            moveq #0,d5                 ; d5 = lampeggio acceso
            cmp.l #CBLINKH,d1
            bge cd_b
            moveq #1,d5
cd_b:       moveq #0,d4                 ; i
            lea CUEPOS,a2
cd_lp:      cmp.l d7,d4
            bge cd_set
            move.l (a2)+,d0
            bsr cue_seg
            moveq #1,d1
            lsl.l d0,d1
            tst.l CUEMODE
            beq cd_d
            cmp.l CUESEL,d4
            bne cd_d
            move.l d1,d2                ; scelto
            bra cd_nx
cd_d:       or.l d1,d3
cd_nx:      addq.l #1,d4
            bra cd_lp
cd_set:     move.l d2,d0
            eor.l #$ffffffff,d0
            and.l d0,d3                 ; il segmento del cue scelto non e' al 50%
            jsr PZCM                    ; build 223: CMD = 0 e CMS sul segmento giusto (stessa lunghezza di move.l d3,CMD)
            move.l d2,CMS
            move.l d5,CBL
            moveq #1,d0
            move.l d0,CUEDRAW
            bra cd_out
cd_off:     clr.l CUEDRAW
cd_out:     movem.l (sp),d0-d7/a0-a3
            lea 48(sp),sp
            rts

; Copia dei record nel buffer di trasmissione (sostituisce "bsr 0x21974; clr.b 0x3005D935" a 0x21BAC, interrupt UART).
; Barra: record 11 byte 0..2 = 0x305D1733 (segmenti 16-19, bit 0-3), 0x305D1734 (8-15), 0x305D1735 (0-7).
cpy_hook:   jsr leg_hook                ; build 183: prima della copia del display, spie del pitch +-50%
            clr.b $3005d935
            lea -24(sp),sp
            movem.l d0-d2/a0-a2,(sp)
            tst.l CUEDRAW
            beq cp_ring
            move.l CUEPH,d0
            addq.l #1,d0
            move.l d0,CUEPH
            moveq #0,d1                 ; bit da accendere
            and.l #1,d0
            beq cp_a
            move.l CMD,d1
cp_a:       tst.l CBL
            beq cp_b
            or.l CMS,d1
cp_b:       move.l CMD,d2               ; bit gestiti qui
            or.l CMS,d2
            eor.l #$ffffffff,d2
            move.l #$305d1735,a0
            moveq #0,d0
            move.b (a0),d0
            and.l d2,d0
            or.l d1,d0
            move.b d0,(a0)
            lsr.l #8,d1
            lsr.l #8,d2
            move.l #$305d1734,a0
            moveq #0,d0
            move.b (a0),d0
            and.l d2,d0
            or.l d1,d0
            move.b d0,(a0)
            lsr.l #8,d1
            lsr.l #8,d2
            or.l #$fffffff0,d2          ; bit 4-7 del byte 0 non sono della barra
            and.l #$0f,d1
            move.l #$305d1733,a0
            moveq #0,d0
            move.b (a0),d0
            and.l d2,d0
            or.l d1,d0
            move.b d0,(a0)
cp_ring:    tst.l RINGA                 ; anello jog: record 1 byte 0 bit 4-6 (0x305D1701), record 2 byte 0 bit 4-5 (0x305D1706)
            beq cp_dsp
            move.l RINGPH,d0
            addq.l #1,d0
            move.l d0,RINGPH
            move.l RINGP,d1
            and.l #1,d0
            beq cp_r1
            or.l RINGD,d1
cp_r1:      move.l d1,d2
            and.l #7,d2
            lsl.l #4,d2
            move.l #$305d1701,a0
            moveq #0,d0
            move.b (a0),d0
            and.l #$8f,d0
            or.l d2,d0
            move.b d0,(a0)
            lsr.l #3,d1
            and.l #3,d1
            lsl.l #4,d1
            move.l #$305d1706,a0
            moveq #0,d0
            move.b (a0),d0
            and.l #$cf,d0
            or.l d1,d0
            move.b d0,(a0)
cp_dsp:     tst.l DSPON
            beq dp_none
            move.l MS,d0
            sub.l DSPMS,d0
            cmp.l #500,d0
            bhi dp_expire
            lea DSPSET,a0
            lea DSPCLR,a1
            move.l #$305d16fc,d2
            move.l d2,a2
            moveq #65,d1
dp_lp2:     moveq #0,d0
            move.b (a2),d0
            moveq #0,d2
            move.b (a1)+,d2
            eor.l #$ff,d2
            and.l d2,d0
            move.b (a0)+,d2
            and.l #$ff,d2
            or.l d2,d0
            move.b d0,(a2)+
            subq.l #1,d1
            bne dp_lp2
            bra dp_none
dp_expire:  clr.l DSPON
dp_none:     jsr cp_wf
cp_out:     movem.l (sp),d0-d2/a0-a2
            lea 24(sp),sp
            rts
; Waveform da anello audio (modo CD, e USB se l'RP lo chiede): 30 colonne sui blocchi 0-5, 6 righe, marker alla colonna 15.
; Ogni colonna = 8 settori dell'anello (0x30065A28, 2352 byte, little-endian) attorno alla lettura RINGRD.
cp_wf:      tst.l WFON
            beq cw_ret
            lea -8(sp),sp
            movem.l a2-a3,(sp)
            lea -32(sp),sp
            movem.l d0-d7,(sp)
            move.l MS,d0
            sub.l WFMS,d0
            cmp.l #500,d0
            bhi cw_off
            move.l WFCNT,d0
            addq.l #1,d0
            move.l d0,WFCNT
            and.l #3,d0
            bne wf_draw
            moveq #0,d7
wf_x:       move.l d7,d6
            sub.l #15,d6
            lsl.l #3,d6
            move.l RINGWR,d5
            sub.l RINGRD,d5
            bge wf_f1
            add.l #2400,d5
wf_f1:      tst.l d6
            blt wf_ok
            cmp.l d5,d6
            bge wf_blank
wf_ok:      moveq #0,d4
            moveq #0,d3
wf_s:       move.l RINGRD,d0
            add.l d6,d0
            add.l d3,d0
            bge wf_m1
            add.l #2400,d0
wf_m1:      cmp.l #2400,d0
            blt wf_m2
            sub.l #2400,d0
wf_m2:      move.l d0,d1
            lsl.l #4,d1
            move.l d0,d2
            lsl.l #5,d2
            add.l d2,d1
            move.l d0,d2
            lsl.l #8,d2
            add.l d2,d1
            lsl.l #8,d0
            lsl.l #3,d0
            add.l d0,d1
            add.l #$30065a28,d1
            move.l d1,a0
            moveq #12,d2
wf_r:       moveq #0,d0
            move.b 1(a0),d0
            cmp.l #128,d0
            blt wf_p1
            eor.l #$ff,d0
            addq.l #1,d0
wf_p1:      cmp.l d4,d0
            ble wf_p2
            move.l d0,d4
wf_p2:      lea 196(a0),a0
            subq.l #1,d2
            bne wf_r
            addq.l #1,d3
            cmp.l #8,d3
            blt wf_s
            moveq #0,d0
            cmp.l #1,d4
            blt wf_st
            moveq #2,d0
            cmp.l #3,d4
            blt wf_st
            moveq #3,d0
            cmp.l #8,d4
            blt wf_st
            moveq #4,d0
            cmp.l #21,d4
            blt wf_st
            moveq #5,d0
            cmp.l #51,d4
            blt wf_st
            moveq #6,d0
wf_st:      lea WFTAB,a3
            add.l d0,a3
            moveq #0,d0
            move.b (a3),d0
            bra wf_put
wf_blank:   moveq #0,d0
wf_put:     lea WFCOL,a3
            add.l d7,a3
            move.b d0,(a3)
            addq.l #1,d7
            cmp.l #30,d7
            blt wf_x
wf_draw:    lea WPMAP,a2
            moveq #0,d0
wd_b:       moveq #0,d1
wd_r:       moveq #0,d2
wd_c:       moveq #0,d6
            move.b (a2)+,d6
            moveq #0,d5
            move.b (a2)+,d5
            cmp.l #255,d6
            beq wd_n
            move.l d0,d3
            lsl.l #2,d3
            add.l d0,d3
            add.l d2,d3
            moveq #0,d4
            cmp.l #6,d1
            bge wd_set
            cmp.l #15,d3
            beq wd_lit
            lea WFCOL,a3
            add.l d3,a3
            move.b (a3),d4
            and.l #$ff,d4
            lsr.l d1,d4
            and.l #1,d4
            bra wd_set
wd_lit:     moveq #1,d4
wd_set:     move.l #$305d16fc,a3
            add.l d6,a3
            moveq #0,d3
            move.b (a3),d3
            move.l d5,d6
            eor.l #$ff,d6
            and.l d6,d3
            tst.l d4
            beq wd_st
            or.l d5,d3
wd_st:      move.b d3,(a3)
wd_n:       addq.l #1,d2
            cmp.l #5,d2
            blt wd_c
            addq.l #1,d1
            cmp.l #7,d1
            blt wd_r
            addq.l #1,d0
            cmp.l #6,d0
            blt wd_b
            lea WLEG,a2
wd_l:       moveq #0,d6
            move.b (a2)+,d6
            cmp.l #255,d6
            beq cw_end
            move.l #$305d16fc,a3
            add.l d6,a3
            moveq #0,d3
            move.b (a3),d3
            and.l #$fe,d3
            move.b d3,(a3)
            bra wd_l
cw_off:     clr.l WFON
cw_end:     movem.l (sp),d0-d7
            lea 32(sp),sp
            movem.l (sp),a2-a3
            lea 8(sp),sp
cw_ret:     rts
WFTAB:      dc.b 8,4,12,14,30,31,63,0
WLEG:       dc.b 4,9,29,39,49,255,0,0
WPMAP:
            dc.b 1,64,1,128,0,1,0,2,0,4
            dc.b 1,2,1,4,1,8,1,16,1,32
            dc.b 2,16,2,32,2,64,2,128,1,1
            dc.b 3,128,2,1,2,2,2,4,2,8
            dc.b 3,4,3,8,3,16,3,32,3,64
            dc.b 4,32,4,64,4,128,3,1,3,2
            dc.b 255,0,4,2,4,4,4,8,4,16
            dc.b 6,64,6,128,5,1,5,2,5,4
            dc.b 6,2,6,4,6,8,6,16,6,32
            dc.b 7,16,7,32,7,64,7,128,6,1
            dc.b 8,128,7,1,7,2,7,4,7,8
            dc.b 8,4,8,8,8,16,8,32,8,64
            dc.b 9,32,9,64,9,128,8,1,8,2
            dc.b 255,0,9,2,9,4,9,8,9,16
            dc.b 11,64,11,128,10,1,10,2,10,4
            dc.b 11,2,11,4,11,8,11,16,11,32
            dc.b 12,16,12,32,12,64,12,128,11,1
            dc.b 13,128,12,1,12,2,12,4,12,8
            dc.b 13,4,13,8,13,16,13,32,13,64
            dc.b 14,32,14,64,14,128,13,1,13,2
            dc.b 255,0,14,2,14,4,14,8,14,16
            dc.b 16,64,16,128,15,1,15,2,15,4
            dc.b 16,2,16,4,16,8,16,16,16,32
            dc.b 17,16,17,32,17,64,17,128,16,1
            dc.b 18,128,17,1,17,2,17,4,17,8
            dc.b 18,4,18,8,18,16,18,32,18,64
            dc.b 19,32,19,64,19,128,18,1,18,2
            dc.b 255,0,19,2,19,4,19,8,19,16
            dc.b 21,64,21,128,20,1,20,2,20,4
            dc.b 21,2,21,4,21,8,21,16,21,32
            dc.b 22,16,22,32,22,64,22,128,21,1
            dc.b 23,128,22,1,22,2,22,4,22,8
            dc.b 23,4,23,8,23,16,23,32,23,64
            dc.b 24,32,24,64,24,128,23,1,23,2
            dc.b 255,0,24,2,24,4,24,8,24,16
            dc.b 26,64,26,128,25,1,25,2,25,4
            dc.b 26,2,26,4,26,8,26,16,26,32
            dc.b 27,16,27,32,27,64,27,128,26,1
            dc.b 28,128,27,1,27,2,27,4,27,8
            dc.b 28,4,28,8,28,16,28,32,28,64
            dc.b 29,32,29,64,29,128,28,1,28,2
            dc.b 255,0,29,2,29,4,29,8,29,16

; d0 = frame dall'inizio della traccia -> d0 = fase nel battito (1/100 di frame, 0..GRPER-1) secondo la griglia GRREF/GRPER
bm_phase:   lea -12(sp),sp
            movem.l d1-d3,(sp)
            move.l d0,d1
            lsl.l #2,d1
            move.l d0,d2
            lsl.l #5,d2
            add.l d2,d1
            lsl.l #6,d0
            add.l d1,d0                 ; frame x 100
            move.l GRPER,d3
            move.l #40000,d1
            move.l d3,d2
            dc.w $4c01,$2800            ; muls.l d1,d2 (d2 = periodo x 40000: tiene il valore positivo)
            add.l d2,d0
            sub.l GRREF,d0
            move.l d3,d1
            jsr $30057e08
            move.l d1,d0
            movem.l (sp),d1-d3
            lea 12(sp),sp
            rts
cue_seg:    move.l d0,d1                ; d0 = frame dall'inizio, d6 = durata -> d0 = segmento 0..19
            lsl.l #4,d0
            add.l d1,d0
            add.l d1,d0
            add.l d1,d0
            move.l d6,d1
            jsr $30057e08
            cmp.l #19,d0
            ble cs_ok
            moveq #19,d0
cs_ok:      rts

; ---------------------------------------------------------------------
; Testo di avvio: durante i primi BOOTMS ms, prima del render del display
; (chiamata a 0x2A25C, sostituisce "bsr 0x2383C; clr.l -(a7)"), scrive
; "CDJ-200U" nel buffer 0x305D16AC. Dopo il boot il render torna normale.
; ---------------------------------------------------------------------
txt_hook:   lea -16(sp),sp
            movem.l d0/a0-a1,(sp)
            move.l #$305d16ac,a0
            tst.l SAFEST
            beq th_nsf
            lea SAFETXT,a1              ; modo sicuro: countdown / NO USB
            moveq #10,d0
            bra th_lp
th_nsf:     tst.l TXTON
            beq th_boot
            lea TXTBUF,a1
            moveq #10,d0
            bra th_lp
th_boot:    move.l MS,d0
            cmp.l #BOOTMS,d0
            bge th_call
            lea txtdat(pc),a1
            moveq #10,d0
th_lp:      move.b (a1)+,(a0)+
            subq.l #1,d0
            bne th_lp
th_call:    movem.l (sp),d0/a0-a1
            lea 16(sp),sp
            jsr $30023220
            bsr cue_draw                ; multicue sulla barra della durata
            addq.l #4,sp
            clr.l -(sp)
            jmp $30029c46
txtdat:     dc.b $20,$43,$44,$4a,$2d,$32,$30,$30,$55,$20     ; " CDJ-200U " (centrato)
            even

; =====================================================================
; Modo sicuro (anello audio): se in modo USB l'RP tace (nessun frame valido per SAFETO ms
; dopo il primo ALIVE) oppure dichiara la chiavetta assente (ALIVE bit0 = 0), la riproduzione
; continua con quello che resta nell'anello (RINGWR/RINGRD, in settori da 2352 B, 75 al secondo).
; Il display mostra "BUFFER  nn" con i secondi che lampeggiano; con l'anello quasi vuoto
; (PAUSEFILL settori) mostra "NO USB" e mette in pausa il lettore. Con ALIVE bit0 = 1 finisce.
; Chiamata dal tick a 1 ms (registri salvati dal chiamante).
; SAFEST: 0 normale, 1 countdown, 2 NO USB.
; =====================================================================
safe_tick:  move.l MODE,d0
            cmp.l #1,d0
            beq sf1
            tst.l SAFEST
            beq sf0
            clr.l SAFEST
sf0:        clr.l ALIVEOK
            rts
sf1:        tst.l ALIVEOK
            beq sf_ret
            tst.l SAFEST
            bne sf_act
            tst.l USBPRES
            beq sf_lost1                ; RP vivo, chiavetta assente
            move.l MS,d0
            sub.l RXLAST,d0
            cmp.l #SAFETO,d0
            ble sf_ret
            clr.l ACKED                 ; RP muto: si riparte dall'handshake (HELLO ogni 250 ms)
            moveq #2,d0
            move.l d0,SAFEWHY
            bra sf_lost2
sf_lost1:   moveq #1,d0
            move.l d0,SAFEWHY
sf_lost2:   moveq #1,d0
            move.l d0,SAFEST
            clr.l SAFEPA
            moveq #1,d0
            move.l d0,HELLOCNT          ; HELLO + RESUME subito
sf_act:     bsr ring_fill               ; d0 = settori nell'anello
            move.l d0,d4
            moveq #0,d1
sa2:        sub.l #75,d0                ; build 220: d1 = secondi meno 2 di margine per ricaricare il brano, minimo 1
            addq.l #1,d1                ; (stessa lunghezza di prima)
            cmp.l #150,d0
            bgt sa2
sa3:        move.l SAFEST,d0
            cmp.l #2,d0
            beq sa_no
            cmp.l #PAUSEFILL,d4
            bgt sa_cd
            moveq #2,d0
            move.l d0,SAFEST
sa_no:      lea nousbtxt(pc),a0
            bsr sf_cp
            tst.l SAFEPA                ; lettore in play: pausa (PLAY iniettato, ripetuto ogni 256 ms)
            beq sa_p1
            subq.l #1,SAFEPA
            rts
sa_p1:      moveq #0,d0
            move.b PLST,d0
            cmp.l #3,d0
            bne sf_ret
            moveq #2,d0
            move.l d0,INJ
            moveq #INJHOLD,d0
            move.l d0,INJMS
            move.l #256,d0
            move.l d0,SAFEPA
sf_ret:     rts
sa_cd:      lea cdtxt(pc),a0            ; build 219: "BUFFER" e secondi lampeggiano insieme (stessa lunghezza di prima)
            bsr sf_cp                   ; a1 = SAFETXT+10
            move.l MS,d0
            and.l #$200,d0
            beq sa4
            moveq #10,d0                ; fase spenta: 10 spazi
sa_bl:      move.b #$20,-(a1)
            subq.l #1,d0
            bne sa_bl
            rts
sa4:        lea SAFETXT+8,a1            ; d1 = secondi: decine (spazio se 0) e unita'
            moveq #$2f,d3
            moveq #10,d2
sa5:        addq.l #1,d3
            sub.l d2,d1
            bge sa5
            add.l d2,d1
            moveq #$30,d0
            cmp.l d0,d3
            bne sa6
            moveq #$20,d3
sa6:        move.b d3,(a1)+
            add.l d0,d1
            move.b d1,(a1)
            rts
            nop
            nop
            nop
sf_cp:      lea SAFETXT,a1              ; copia 10 caratteri da (a0)
            moveq #10,d0
sf_c1:      move.b (a0)+,d2
            move.b d2,(a1)+
            subq.l #1,d0
            bne sf_c1
            rts
; ring_fill: d0 = (scrittura - lettura) mod RINGLEN
ring_fill:  jmp PZRF                    ; build 220: anello + FIFO della VM (pz_rf)
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
            nop
cdtxt:      dc.b $20,$42,$55,$46,$46,$45,$52,$20,$20,$20     ; " BUFFER nn" (secondi in 8-9)
nousbtxt:   dc.b $20,$20,$4e,$4f,$20,$55,$53,$42,$20,$20     ; "  NO USB  " (centrato)
usberrtxt:  dc.b $20,$55,$53,$42,$20,$45,$52,$52,$4f,$52     ; " USB ERROR" (centrato)
            even

; RESUME (0x08, CDJ -> RP), ogni 250 ms insieme a HELLO finche' dura il modo sicuro.
; Payload 17 byte: motivo u8 (1 chiavetta assente, 2 RP muto), stato u8, traccia u8, prima u8, ultima u8,
; toc_sum u16 LE (0), lba di riproduzione u32 LE, lba del prossimo settore da scrivere u32 LE
; (= lba + riempimento, esatto senza pitch), riempimento u16 LE (settori).
; L'RP rilegge la chiavetta, verifica che sia lo stesso disco virtuale e riparte con PCM da quel lba;
; quando e' riallineato manda ALIVE con bit0 = 1.
send_resume: lea SAFEBUF,a2
            move.l SAFEWHY,d0
            move.b d0,(a2)
            moveq #0,d0
            move.b PLST,d0
            move.b d0,1(a2)
            move.b $3005d83f,d0
            move.b d0,2(a2)
            move.b $3005d7e2,d0
            move.b d0,3(a2)
            move.b $3005d7dd,d0
            move.b d0,4(a2)
            moveq #0,d0
            move.b d0,5(a2)
            move.b d0,6(a2)
            move.l $3005da88,d0        ; lba (big-endian in RAM) -> little-endian
            move.l d0,d5
            move.b d0,7(a2)
            lsr.l #8,d0
            move.b d0,8(a2)
            lsr.l #8,d0
            move.b d0,9(a2)
            lsr.l #8,d0
            move.b d0,10(a2)
            bsr ring_fill
            move.l d0,d6
            add.l d5,d0
            move.b d0,11(a2)
            lsr.l #8,d0
            move.b d0,12(a2)
            lsr.l #8,d0
            move.b d0,13(a2)
            lsr.l #8,d0
            move.b d0,14(a2)
            move.l d6,d0
            move.b d0,15(a2)
            lsr.l #8,d0
            move.b d0,16(a2)
            moveq #8,d3
            moveq #17,d4
            bra send_frame

; =====================================================================
; Aggiornamento del firmware da USB (attraverso l'RP)
; =====================================================================
; Armamento (build 226): TEXT MODE + JET tenuti (B1 = 0x04, B2 = 0x10, B3 = 0) gia' nei primi
; ARMWIN0 ms dall'avvio e per almeno ARMHOLD ms. Poi resta armato ARMLIFE ms.
; ARMST: 0 attesa, 1 tasto tenuto, 2 armato, 3 chiuso.
arm_upd:    move.l ARMST,d0
            tst.l d0
            bne au1
            move.l MS,d1
            cmp.l #ARMWIN0,d1
            ble au0a
            moveq #3,d0
            move.l d0,ARMST
            rts
au0a:       bsr keys3
            cmp.l #$041000,d0
            bne au_ret
            moveq #1,d0
            move.l d0,ARMST
            move.l MS,d0
            move.l d0,ARMT
            rts
au1:        cmp.l #1,d0
            bne au2
            bsr keys3
            cmp.l #$041000,d0
            beq au1a
            moveq #3,d0
            move.l d0,ARMST
            rts
au1a:       move.l MS,d0
            sub.l ARMT,d0
            cmp.l #ARMHOLD,d0
            blt au_ret
            moveq #2,d0
            move.l d0,ARMST
            move.l #ARMLIFE,d0
            move.l d0,ARMWIN
            moveq #1,d0                 ; HELLO subito, con il bit 7
            move.l d0,HELLOCNT
            rts
au2:        cmp.l #2,d0
            bne au_ret
            tst.l UPDGO
            bne au_ret
            subq.l #1,ARMWIN
            bgt au_ret
            moveq #3,d0
            move.l d0,ARMST
            moveq #1,d0
            move.l d0,HELLOCNT
au_ret:     rts

keys3:      move.l $305fde44,d0         ; build 226: d0 = B1<<16 | B2<<8 | B3, tasti grezzi (0x305fde48 vale 0 con due tasti insieme)
            and.l #$ffffff,d0
            rts
            nop                         ; stessa lunghezza di prima
            nop
            nop
            nop
            nop
            nop

; ---------------------------------------------------------------------
; upd_main: modo aggiornamento. Interrupt bloccati, CN106 a polling, il
; sistema operativo non gira piu'. Si esce solo con il riavvio (jmp $1c).
; Scrive SOLO nel banco 1 (0x80000..0xFBFFF): banco 0 (boot e firmware di
; fabbrica) e impostazioni (0xFC000) non vengono mai toccati.
; L'intestazione COPY_INFORMATION si scrive per ultima, dopo CRC32 e somme:
; se manca la corrente prima, il boot trova il banco 1 senza intestazione e
; avvia il banco 0.
; ---------------------------------------------------------------------
upd_main:   move.w #$2700,sr
            lea UPSTK,sp
            moveq #0,d0
            move.b d0,UIMR
            bsr pflush
            bsr crc_init
            bsr fl_quiet
            clr.l ERASED
            clr.l UMS
            bsr fl_id
            move.l d0,FLASHID
            moveq #0,d6
            and.l #$ffff,d0
            cmp.l #$22da,d0             ; 8 Mbit, 16 bit, boot block in alto (MBM29LV800TE e compatibili)
            beq um1
            moveq #3,d6
um1:        move.l d6,IDST
um_rep:     moveq #$90,d5
            move.l IDST,d6
            move.l FLASHID,d7
            bsr pstat
um_lp:      bsr prx_frame
            tst.l d0
            bne u_boot                  ; nessun frame per UPDTO ms: riavvio
            move.l RXTYPE,d0
            cmp.l #$90,d0
            beq um_rep
            cmp.l #$91,d0
            beq u_erase
            cmp.l #$92,d0
            beq u_data
            cmp.l #$93,d0
            beq u_commit
            cmp.l #$94,d0
            beq u_reboot
            cmp.l #$89,d0
            beq u_ping
            move.l d0,d5
            moveq #12,d6
            moveq #0,d7
            bsr pstat
            bra um_lp

u_ping:     moveq #6,d3
            move.l RXLEN,d4
            lea RXBUF,a2
            bsr psend
            bra um_lp

u_reboot:   moveq #$94,d5
            moveq #0,d6
            moveq #0,d7
            bsr pstat
u_boot:     moveq #0,d0
            move.b USR,d0
            btst #3,d0                  ; TxEMP: ultimo byte uscito
            beq u_boot
            jmp $1c

; ---- ERASE: settori del banco 1 (gia' vuoti: saltati) ----
u_erase:    move.l IDST,d6
            tst.l d6
            beq ue0
            move.l FLASHID,d7
            bra ue_st
ue0:        lea sectab,a3
ue_lp:      move.l (a3)+,d0
            beq ue_ok
            move.l d0,a0
            move.l (a3)+,d2
            move.l d0,d7
            bsr fl_blank
            tst.l d0
            beq ue_lp
            bsr fl_erase
            tst.l d0
            bne ue_fail
            move.l d7,a0
            bsr fl_blank
            tst.l d0
            beq ue_lp
ue_fail:    moveq #4,d6
            bra ue_st
ue_ok:      moveq #1,d0
            move.l d0,ERASED
            moveq #0,d6
            moveq #0,d7
ue_st:      moveq #$91,d5
            bsr pstat
            bra um_lp

; ---- DATA: offset u32 LE + dati (pari, max 2048) ----
u_data:     move.l RXLEN,d2
            subq.l #4,d2
            ble ud_arg
            lea RXBUF,a0
            bsr rd_le32
            move.l d0,d7
            move.l d7,d1
            or.l d2,d1
            btst #0,d1
            bne ud_arg
            cmp.l #BANKSZ,d7
            bcc ud_arg
            move.l d7,d1
            add.l d2,d1
            cmp.l #BANKSZ,d1
            bhi ud_arg
            tst.l ERASED
            beq ud_ner
            lea RXBUF+4,a2
            move.l d7,a3
            adda.l #BANK,a3
            move.l d2,d4
            lsr.l #1,d4
ud_lp:      moveq #0,d1
            move.b (a2)+,d1
            lsl.l #8,d1
            move.b (a2)+,d1
            move.l a3,a0
            bsr fl_prog
            tst.l d0
            bne ud_fail
            addq.l #2,a3
            subq.l #1,d4
            bne ud_lp
            lea RXBUF+4,a2              ; rilettura del blocco
            move.l d7,a3
            adda.l #BANK,a3
            move.l d2,d4
ud_v:       moveq #0,d0
            moveq #0,d1
            move.b (a3)+,d0
            move.b (a2)+,d1
            cmp.l d1,d0
            bne ud_vf
            subq.l #1,d4
            bne ud_v
            moveq #0,d6
            add.l d2,d7
            bra ud_st
ud_vf:      subq.l #1,a3
            moveq #6,d0
ud_fail:    move.l d0,d6
            move.l a3,d7
            bra ud_st
ud_arg:     moveq #2,d6
            moveq #0,d7
            bra ud_st
ud_ner:     moveq #10,d6
            moveq #0,d7
ud_st:      moveq #$92,d5
            bsr pstat
            bra um_lp

; ---- COMMIT: dimensione u32 LE + CRC32 u32 LE dell'immagine (intestazione a 0xFF) ----
u_commit:   move.l RXLEN,d0
            cmp.l #8,d0
            bne uc_arg
            lea RXBUF,a0
            bsr rd_le32
            move.l d0,USIZE
            lea RXBUF+4,a0
            bsr rd_le32
            move.l d0,UCRC
            tst.l ERASED
            beq uc_ner
            move.l USIZE,d2
            cmp.l #BANKSZ,d2
            bhi uc_arg
            btst #0,d2
            bne uc_arg
            move.l BANK+$18,d0          ; puntatore all'intestazione, come lo legge il boot
            move.l d0,UHP
            move.l d0,d1
            and.l #3,d1
            bne uc_hdr
            cmp.l #$40,d0
            bcs uc_hdr
            add.l #$40,d0
            cmp.l d2,d0
            bhi uc_hdr
            moveq #-1,d0                ; CRC32 con i 16 byte della firma a 0xFF
            move.l #BANK,a0
            move.l UHP,d2
            bsr crc_blk
            lea ff16,a0
            moveq #16,d2
            bsr crc_blk
            move.l UHP,a0
            adda.l #BANK+16,a0
            move.l USIZE,d2
            sub.l UHP,d2
            sub.l #16,d2
            bsr crc_blk
            eor.l #$ffffffff,d0
            move.l d0,d7
            cmp.l UCRC,d0
            bne uc_crc
            move.l UHP,a4
            adda.l #BANK,a4
            move.l $10(a4),d1           ; sezione 1 -> SDRAM
            move.l $14(a4),d2
            move.l $18(a4),d3
            move.l $34(a4),d4
            move.l #$30000000,d5
            move.l #$307f0000,d6
            bsr chk_sec
            tst.l d0
            bne uc_e
            move.l $1c(a4),d1           ; sezione 2 -> SRAM
            move.l $20(a4),d2
            move.l $24(a4),d3
            move.l $38(a4),d4
            move.l #$10000000,d5
            move.l #$10018000,d6
            bsr chk_sec
            tst.l d0
            bne uc_e
            move.l $28(a4),d1           ; BSS in SDRAM
            move.l $2c(a4),d2
            cmp.l #$30000000,d1
            bcs uc_hdr
            cmp.l d1,d2
            bcs uc_hdr
            cmp.l #$307f0000,d2
            bhi uc_hdr
            sub.l d1,d2
            and.l #3,d2
            bne uc_hdr
            move.l $30(a4),d0           ; ingresso dentro la sezione 1
            cmp.l $14(a4),d0
            bcs uc_hdr
            cmp.l $18(a4),d0
            bcc uc_hdr
            ; firma: tutta a 0xFF (da scrivere) o gia' uguale (commit ripetuto)
            move.l #$5b8,a5             ; la stessa firma che il boot confronta
            move.l a4,a0
            moveq #4,d1
            moveq #0,d2
uc_f1:      move.l (a0)+,d0
            cmp.l (a5)+,d0
            beq uc_f2
            cmp.l #$ffffffff,d0
            bne uc_hdr
            moveq #1,d2
uc_f2:      subq.l #1,d1
            bne uc_f1
            tst.l d2
            beq uc_ok
            move.l #$5b8,a5
            moveq #8,d4
uc_w:       moveq #0,d1
            move.w (a5)+,d1
            move.l a4,a0
            bsr fl_prog
            tst.l d0
            bne uc_wf
            addq.l #2,a4
            subq.l #1,d4
            bne uc_w
            move.l UHP,a4               ; rilettura della firma
            adda.l #BANK,a4
            move.l #$5b8,a5
            moveq #4,d1
uc_v:       move.l (a4)+,d0
            cmp.l (a5)+,d0
            bne uc_vf
            subq.l #1,d1
            bne uc_v
uc_ok:      moveq #0,d6
            bra uc_st
uc_vf:      moveq #6,d0
uc_wf:      move.l d0,d6
            move.l a4,d7
            bra uc_st
uc_e:       move.l d0,d6
            moveq #0,d7
            bra uc_st
uc_crc:     moveq #7,d6
            bra uc_st
uc_hdr:     moveq #8,d6
            moveq #0,d7
            bra uc_st
uc_ner:     moveq #10,d6
            moveq #0,d7
            bra uc_st
uc_arg:     moveq #2,d6
            moveq #0,d7
uc_st:      moveq #$93,d5
            bsr pstat
            bra um_lp

; chk_sec: d1 src (relativo al banco), d2 dst, d3 fine, d4 somma attesa, d5..d6 zona ammessa.
; d0 = 0 ok, 8 intestazione non valida, 9 somma diversa (come la controlla il boot). Usa a0.
chk_sec:    move.l d3,d0
            sub.l d2,d0
            bcs cs_bad
            move.l d0,a0
            and.l #3,d0
            bne cs_bad
            move.l a0,d0
            cmp.l d5,d2
            bcs cs_bad
            cmp.l d6,d3
            bhi cs_bad
            move.l d1,d3
            and.l #3,d3
            bne cs_bad
            cmp.l USIZE,d1
            bhi cs_bad
            move.l d1,d3
            add.l d0,d3
            cmp.l USIZE,d3
            bhi cs_bad
            move.l d1,a0
            adda.l #BANK,a0
            lsr.l #2,d0
            moveq #0,d2
cs_lp:      tst.l d0
            beq cs_end
            add.l (a0)+,d2
            subq.l #1,d0
            bra cs_lp
cs_end:     cmp.l d4,d2
            bne cs_sum
            moveq #0,d0
            rts
cs_sum:     moveq #9,d0
            rts
cs_bad:     moveq #8,d0
            rts

; ---------------------------------------------------------------------
; Flash MBM29LV800TE (16 bit): comandi a 0xAAA/0x554, polling DQ7/DQ5.
; La flash non e' in cache sul 5249 (cache solo istruzioni) e il codice
; gira dalla SDRAM, quindi si puo' leggere lo stato durante le operazioni.
; ---------------------------------------------------------------------
; fl_quiet: la flash torna in lettura anche se il modo aggiornamento e' partito a meta'
; di una scrittura delle impostazioni del firmware (interrotta dal tick). Riscrivere a
; 0x80000 la parola che c'e' gia' chiude un eventuale ciclo di programmazione rimasto
; aperto senza cambiare nessun bit (nessun tentativo da 0 a 1); in lettura normale non e'
; un comando valido. Poi attesa della fine dell'operazione (DQ6 fermo) e reset F0.
fl_quiet:   moveq #0,d0
            move.w BANK,d0
            move.w d0,BANK
            bsr fl_wait
            move.w #$f0,d0
            move.w d0,BANK
fl_wait:    move.l #ERSLIM,d5
fw_lp:      moveq #0,d0
            move.w BANK,d0
            moveq #0,d1
            move.w BANK,d1
            cmp.l d0,d1
            beq fw_ok
            subq.l #1,d5
            bne fw_lp
fw_ok:      rts

fl_cmd2:    move.w #$aa,d0
            move.w d0,$aaa
            moveq #$55,d0
            move.w d0,$554
            rts

; fl_id -> d0 = produttore << 16 | dispositivo. Usa d1.
fl_id:      bsr fl_cmd2
            move.w #$90,d0
            move.w d0,$aaa
            moveq #0,d1
            move.w $0,d1
            lsl.l #8,d1
            lsl.l #8,d1
            moveq #0,d0
            move.w $2,d0
            or.l d0,d1
            move.w #$f0,d0
            move.w d0,$0
            move.l d1,d0
            rts

; fl_prog: a0 indirizzo, d1 parola. d0 = 0 ok, 5 non programmabile/errore, 6 rilettura diversa.
; Una parola gia' uguale viene saltata (ritrasmissioni innocue). Usa d3, d5.
fl_prog:    moveq #0,d0
            move.w (a0),d0
            cmp.l d1,d0
            beq fp_ok
            move.l d0,d3
            and.l d1,d3
            cmp.l d1,d3
            bne fp_ne
            bsr fl_cmd2
            move.w #$a0,d0
            move.w d0,$aaa
            move.w d1,(a0)
            move.l #PRGLIM,d5
            bsr fl_poll
            tst.l d0
            bne fp_ret
            moveq #0,d0
            move.w (a0),d0
            cmp.l d1,d0
            beq fp_ok
            moveq #6,d0
            rts
fp_ok:      moveq #0,d0
fp_ret:     rts
fp_ne:      moveq #5,d0
            rts

; fl_erase: a0 = settore. d0 = 0 ok, 5 errore. Usa d1, d3, d5.
fl_erase:   bsr fl_cmd2
            move.w #$80,d0
            move.w d0,$aaa
            bsr fl_cmd2
            moveq #$30,d0
            move.w d0,(a0)
            move.l #$ffff,d1
            move.l #ERSLIM,d5
            bra fl_poll

; fl_poll: a0 indirizzo, d1 valore atteso, d5 limite. Data polling su DQ7, DQ5 = tempo scaduto.
fl_poll:    moveq #0,d0
            move.w (a0),d0
            move.l d0,d3
            eor.l d1,d3
            btst #7,d3
            beq pl_ok
            btst #5,d0
            beq pl_nx
            moveq #0,d0
            move.w (a0),d0
            eor.l d1,d0
            btst #7,d0
            beq pl_ok
            bra pl_fail
pl_nx:      bsr pnl_svc
            subq.l #1,d5
            bne fl_poll
pl_fail:    move.w #$f0,d0              ; reset della flash in lettura
            move.w d0,BANK
            moveq #5,d0
            rts
pl_ok:      moveq #0,d0
            rts

; pnl_svc: durante l'aggiornamento (interrupt bloccati) chiama a mano il gestore della UART del pannello
; quando il pannello ha un byte pronto, o quando una trasmissione di record e' in corso e la UART e'
; libera: il display continua a ricevere i record (testo UPDATING) invece di spegnersi.
; Non cambia registri; il contatore di interrupt del sistema operativo evita ogni cambio di contesto.
pnl_svc:    lea -24(sp),sp
            movem.l d0-d3/a0-a1,(sp)
            moveq #0,d0
            move.b PNLU,d0              ; UISR della UART del pannello (UART0)
            btst #1,d0
            bne ps_go
            btst #0,d0
            beq ps_x
            tst.b PNLTX                 ; TxRDY solo se un record e' in uscita
            beq ps_x
ps_go:      addq.l #1,OSNEST
            jsr PNLISR
            subq.l #1,OSNEST
ps_x:       movem.l (sp),d0-d3/a0-a1
            lea 24(sp),sp
            rts

; fl_blank: a0 inizio, d2 byte. d0 = 0 se tutto 0xFF. Usa a1, d1.
fl_blank:   move.l a0,a1
            move.l d2,d1
            lsr.l #2,d1
fb_lp:      move.l (a1)+,d0
            cmp.l #$ffffffff,d0
            bne fb_no
            subq.l #1,d1
            bne fb_lp
            moveq #0,d0
            rts
fb_no:      moveq #1,d0
            rts

; ---------------------------------------------------------------------
; CRC32 (polinomio riflesso 0xEDB88320, come zlib), tabella in CRCT.
; ---------------------------------------------------------------------
crc_init:   lea CRCT,a0
            moveq #0,d1
ci_lp:      move.l d1,d0
            moveq #8,d2
ci_b:       lsr.l #1,d0
            bcc ci_n
            eor.l #$edb88320,d0
ci_n:       subq.l #1,d2
            bne ci_b
            move.l d0,(a0)+
            addq.l #1,d1
            cmp.l #256,d1
            bne ci_lp
            rts

; crc_blk: d0 crc, a0 dati, d2 byte -> d0. Usa d1, d3, a1.
crc_blk:    lea CRCT,a1
            tst.l d2
            beq cb_end
cb_lp:      moveq #0,d1
            move.b (a0)+,d1
            eor.l d0,d1
            and.l #$ff,d1
            lsl.l #2,d1
            lsr.l #8,d0
            move.l 0(a1,d1),d3
            eor.l d3,d0
            subq.l #1,d2
            bne cb_lp
cb_end:     rts

rd_le32:    moveq #0,d0                 ; a0 -> d0 (little-endian)
            move.b 3(a0),d0
            lsl.l #8,d0
            move.b 2(a0),d0
            lsl.l #8,d0
            move.b 1(a0),d0
            lsl.l #8,d0
            move.b (a0),d0
            rts

; ---------------------------------------------------------------------
; CN106 a polling
; ---------------------------------------------------------------------
pstat:      bsr mkstat                  ; d5 comando, d6 esito, d7 valore
; psend: d3 tipo, d4 lunghezza, a2 payload. Usa d0-d2, d5, a0.
psend:      move.l #$ffff,d0
            moveq #$a5,d1
            bsr ptx
            move.l d3,d1
            bsr ptx
            bsr crc_upd
            move.l d4,d1
            bsr ptx
            bsr crc_upd
            move.l d4,d1
            lsr.l #8,d1
            bsr ptx
            bsr crc_upd
            move.l d4,d5
ps_lp:      tst.l d5
            beq ps_end
            moveq #0,d1
            move.b (a2)+,d1
            bsr ptx
            bsr crc_upd
            subq.l #1,d5
            bra ps_lp
ps_end:     move.l d0,d1
            bsr ptx
            lsr.l #8,d1
            bsr ptx
            rts

ptx:        move.b USR,d2               ; d1 = byte. Usa d2.
            btst #2,d2
            beq ptx
            move.b d1,UTB
            rts

pflush:     move.l TXT,d3               ; svuota l'anello TX del modo normale
            cmp.l TXH,d3
            beq pf_end
            lea TXBUF,a0
            moveq #0,d1
            move.b 0(a0,d3),d1
            bsr ptx
            addq.l #1,d3
            and.l #TXMASK,d3
            move.l d3,TXT
            bra pflush
pf_end:     rts

; pgetc: d1 = byte, d3 = 0 ok / 1 tempo scaduto (UMS >= UPDTO). Usa d2.
; Il tempo viene dal timer 0 (TER0 bit REF, 1 ms), che continua a girare.
pgetc:      moveq #0,d2
            move.b USR,d2
            move.l d2,d3
            and.l #$70,d3
            beq pg1
            moveq #$40,d3
            move.b d3,UCR
            addq.l #1,RXERR
pg1:        btst #0,d2
            beq pg_w
            moveq #0,d1
            move.b URB,d1
            moveq #0,d3
            rts
pg_w:       bsr pnl_svc
            move.b TER0,d2
            btst #1,d2
            beq pgetc
            moveq #2,d2
            move.b d2,TER0
            addq.l #1,UMS
            move.l UMS,d2
            cmp.l #UPDTO,d2
            blt pgetc
            moveq #1,d3
            rts

; prx_frame: d0 = 0 frame valido in RXTYPE/RXLEN/RXBUF, 1 tempo scaduto. Usa d1-d4, a0, a1.
prx_frame:  bsr pgetc
            tst.l d3
            bne pr_to
            cmp.l #$a5,d1
            bne prx_frame
            move.l #$ffff,d0
            bsr pgetc
            tst.l d3
            bne pr_to
            move.l d1,RXTYPE
            bsr crc_upd
            bsr pgetc
            tst.l d3
            bne pr_to
            move.l d1,d4
            bsr crc_upd
            bsr pgetc
            tst.l d3
            bne pr_to
            bsr crc_upd
            lsl.l #8,d1
            or.l d1,d4
            cmp.l #MAXLEN,d4
            bhi pr_bad
            move.l d4,RXLEN
            lea RXBUF,a1
pr_d:       tst.l d4
            beq pr_c
            bsr pgetc
            tst.l d3
            bne pr_to
            move.b d1,(a1)+
            bsr crc_upd
            subq.l #1,d4
            bra pr_d
pr_c:       bsr pgetc
            tst.l d3
            bne pr_to
            move.l d1,d4
            bsr pgetc
            tst.l d3
            bne pr_to
            lsl.l #8,d1
            or.l d4,d1
            cmp.l d0,d1
            bne pr_bad
            addq.l #1,FROK
            clr.l UMS
            moveq #0,d0
            rts
pr_bad:     addq.l #1,FRBAD
            bra prx_frame
pr_to:      moveq #1,d0
            rts

            even
sectab:     dc.l $80000,$10000,$90000,$10000,$a0000,$10000,$b0000,$10000
            dc.l $c0000,$10000,$d0000,$10000,$e0000,$10000,$f0000,$8000
            dc.l $f8000,$2000,$fa000,$2000,0
ff16:       dc.l $ffffffff,$ffffffff,$ffffffff,$ffffffff
updtxt:     dc.b $20,$55,$50,$44,$41,$54,$49,$4e,$47,$20     ; " UPDATING " (centrato)
updmark:    dc.b $43,$44,$4a,$32,$30,$30,$55,$2d,$55,$50,$44,$31
            even
; ---------------------------------------------------------------------
; Dati costanti
; ---------------------------------------------------------------------
            even
sttab:      dc.l $3005d81c,1            ; player_state
            dc.l $3005d854,1            ; data_mode
            dc.l $3005d8ab,1            ; master tempo
            dc.l $3005d8c8,2            ; tempo range
            dc.l $3005d9c2,2            ; build 185: tempo effettivo del firmware in 0,01% (parte bassa di 0x3005D9C0: slider
                                        ; + pitch bend della jog, con le rampe; quello che il DSP riceverebbe, +-20%)
            dc.l $3005da88,4            ; lba
            dc.l $305fde48,3            ; tasti B1 B2 B3
            dc.l $305d16a7,5            ; LED OUT IN CUE PLAY MT
            dc.l $305fde90,1            ; LED disco
            dc.l $3005d872,1            ; JET
            dc.l $3005d874,1            ; ZIP
            dc.l $3005d873,1            ; WAH
            dc.l $3005d865,1            ; HOLD
            dc.l $3005d855,1            ; loop attivo
            dc.l $3005d867,1            ; IN in attesa di OUT
            dc.l $3005d8e4,4            ; punto OUT
            dc.l $3005d9ac,2            ; BPM misurato x10 (arrotondato a intero), 0 = non ancora
            dc.l $3005d9ae,2            ; BPM mostrato x10 (con il tempo)
            dc.l BPMST+3,1              ; BPM rekordbox: 0 nessuno, 1 in attesa della traccia, 2 attivo
            dc.l CUEST+3,1              ; multicue: bit7 lista attiva, bit1 caricamento, bit0 selezione
            dc.l CUESEL+3,1             ; multicue: cue scelto (0..n-1)
            dc.l 0
; (drive virtuale)

; =====================================================================
; DRIVE VIRTUALE (fase 2): il CDJ suona l'audio ricevuto dall'RP come se leggesse un CD.
;  T_TOC (0x85): scrive la TOC nelle variabili del firmware e attiva il drive virtuale (VDON).
;  T_PCM (0xA0): blocchi da 588 campioni stereo in una FIFO di 64 (STG); rilasciati a 75 Hz nell'anello del firmware.
;  T_TRIM (0x95): scarta i blocchi accodati dal seq indicato.
;  Il firmware vede un subcode Q coerente (traccia/indice/tempi dalla TOC) e il BCR del DMA0 "ombra"; il servo reale non riceve comandi.
; =====================================================================
le32:       moveq #0,d0
            move.b 3(a0),d0
            lsl.l #8,d0
            move.b 2(a0),d0
            lsl.l #8,d0
            move.b 1(a0),d0
            lsl.l #8,d0
            move.b (a0),d0
            rts
tobcd:      moveq #0,d3                 ; d0 (0..99) -> BCD, clobber d3
tb_l:       cmp.l #10,d0
            blt tb_e
            sub.l #10,d0
            addq.l #1,d3
            bra tb_l
tb_e:       lsl.l #4,d3
            or.l d3,d0
            rts
frm2bcd:    moveq #0,d1                 ; d0 = frame -> d0 = (mm<<16)|(ss<<8)|ff in BCD; clobber d1-d4
f2_m:       cmp.l #4500,d0
            blt f2_s0
            sub.l #4500,d0
            addq.l #1,d1
            bra f2_m
f2_s0:      moveq #0,d2
f2_s:       cmp.l #75,d0
            blt f2_f
            sub.l #75,d0
            addq.l #1,d2
            bra f2_s
f2_f:       bsr tobcd
            move.l d0,d4
            move.l d2,d0
            bsr tobcd
            lsl.l #8,d0
            or.l d0,d4
            move.l d1,d0
            bsr tobcd
            lsl.l #8,d0
            lsl.l #8,d0
            or.l d0,d4
            move.l d4,d0
            rts
mul2352:    move.l d0,d1                ; d0 = d0 * 2352, clobber d1, d2
            lsl.l #4,d1
            move.l d1,d2
            add.l d1,d1
            add.l d1,d2
            lsl.l #3,d1
            add.l d1,d2
            lsl.l #3,d1
            add.l d1,d2
            move.l d2,d0
            rts

; T_TOC: n u8, leadout u32 LE, n x start u24 LE (lba senza i 150 frame di pregap)
d_toc:      move.l RXLEN,d0
            cmp.l #8,d0
            blt dt_ret
            moveq #0,d3
            move.b RXBUF,d3
            beq dt_ret
            cmp.l #99,d3
            bgt dt_ret
            move.l d3,d0
            add.l d0,d0
            add.l d3,d0
            addq.l #5,d0
            cmp.l RXLEN,d0
            bgt dt_ret
            move.w sr,d6
            move.w #$2700,sr
            lea RXBUF+1,a0
            bsr le32
            add.l #150,d0
            move.l d0,VLEAD
            move.l d3,VNT
            lea RXBUF+5,a0
            lea VST,a2
            move.l d3,d5
dt_l:       moveq #0,d0
            move.b 2(a0),d0
            lsl.l #8,d0
            move.b 1(a0),d0
            lsl.l #8,d0
            move.b (a0),d0
            add.l #150,d0
            move.l d0,(a2)+
            addq.l #3,a0
            subq.l #1,d5
            bne dt_l
            clr.l $305d1270             ; intestazione della TOC del firmware
            move.l #$01010100,d0
            move.l d0,$305d1274
            move.l #$00000101,d0
            move.l d0,$305d1278
            lea VST,a2                  ; tabella del firmware: 4 byte per traccia [01, mm, ss, ff] BCD
            lea $305d127c,a1
            move.l d3,d5
dt_t:       move.l (a2)+,d0
            bsr frm2bcd
            moveq #1,d1
            move.b d1,(a1)+
            move.l d0,d1
            lsr.l #8,d1
            lsr.l #8,d1
            move.b d1,(a1)+
            move.l d0,d1
            lsr.l #8,d1
            move.b d1,(a1)+
            move.b d0,(a1)+
            subq.l #1,d5
            bne dt_t
            moveq #-1,d1
            move.l d1,(a1)+
            move.l VLEAD,d0             ; lead-out: MSF BCD e lba a 32 bit
            move.l d0,$305d1450
            move.l d0,$3005d848
            move.l d0,$3005da8c
            move.l d0,$3005d804
            bsr frm2bcd
            move.l d0,d1
            lsr.l #8,d1
            lsr.l #8,d1
            move.b d1,$305d144a
            move.l d0,d1
            lsr.l #8,d1
            move.b d1,$305d144b
            move.b d0,$305d144c
            move.l VNT,d0
            move.b d0,$3005d830
            move.b d0,$3005d836
            move.b d0,$3005da3b
            move.b d0,$3005d7dd
            clr.l VL
            clr.l VWSEQ
            clr.l VRSEQ
            clr.l VPEND
            moveq #-1,d0
            move.l d0,VWS
            clr.l VSKIP
            clr.l VSKF
            lea VLBAT,a1
            move.l #256,d1
vt_lb:      moveq #-1,d0
            move.l d0,(a1)+
            subq.l #1,d1
            bne vt_lb
            move.l d0,VNEAR
            clr.l VPAUSE
            clr.l VWAIT
            clr.l VDUE
            clr.l VPH
            clr.l VPD
            clr.l VSEEKL
            move.l RINGWR,d0
            move.l d0,VLWR
            clr.l VPN
            tst.l VDON
            bne dt_on
            moveq #1,d0
            move.l d0,VINIT
            move.l MS,d0
            move.l d0,VT0
            moveq #1,d0
            move.l d0,VDON
dt_on:      move.w d6,sr
dt_ret:     rts

; T_PCM: seq u16, lba u32, 588 x (L,R) s16 LE
d_pcm:      tst.l VDON
            beq dpc_ret
            jsr zt_len                  ; build 187: d0 = RXLEN (2358 per un blocco compresso)
            cmp.l #2358,d0
            bne dpc_ret
            lea RXBUF,a0
            moveq #0,d1
            move.b 1(a0),d1
            lsl.l #8,d1
            move.b (a0),d1              ; seq
            lea RXBUF+2,a0
            bsr le32                    ; d0 = lba
            tst.l VWAIT
            beq dpc_a
            move.l d0,d2                ; dopo un seek: il blocco giusto (+-2) chiude l'attesa
            sub.l VWLBA,d2
            addq.l #2,d2
            cmp.l #5,d2
            blo dpc_w
            tst.l d2                    ; dopo il bersaglio: scartato (flusso vecchio)
            bpl dpc_ret
            cmp.l #-42,d2               ; fino a 40 prima: si tengono come storia (FIFO letta, non da suonare); copre anche
                                        ; l'attesa vicina (fino a 40 avanti), cosi' la storia resta contigua per i seek indietro
            blt dpc_ret
            move.l d1,d2
            cmp.l VWSEQ,d2
            beq dpc_p1
            move.l d1,VWSEQ             ; numerazione nuova: la storia riparte da qui
dpc_p1:     move.l d1,VRSEQ
            bra dpc_a
dpc_w:      clr.l VWAIT
            move.l d1,VRSEQ
            move.l d1,VWSEQ
            move.l VL,d3                ; i frame sono gia' partiti (silenzio): si scartano i blocchi arrivati in ritardo.
            sub.l d0,d3                 ; build 152: il prossimo frame mostra il Q VL e suona il lba VL-150 (dati allineati al
            sub.l #150,d3               ; Q dalla 151); prima 153 = 3 settori in ritardo nel primo blocco dopo un seek all'RP
            bge dpc_k
            moveq #0,d3
dpc_k:      move.l d3,VSKIP
dpc_a:      move.l d1,d2
            sub.l VWSEQ,d2
            and.l #$ffff,d2
            cmp.l #$8000,d2
            bhs dpc_ret                 ; vecchio o doppio
            move.l d1,d2
            addq.l #1,d2
            sub.l VRSEQ,d2
            and.l #$ffff,d2
            cmp.l #256,d2
            bhi dpc_ret                 ; FIFO piena
            move.l d1,d5
            and.l #255,d1
            move.l d1,d3
            lsl.l #2,d3
            add.l #VLBAT,d3
            move.l d3,a1
            move.l d0,(a1)
            move.l d1,d0
            bsr mul2352
            add.l #STG,d0
            move.l d0,a1
            jsr zt_hook                 ; build 187: a0 = RXBUF+6, o decodifica il blocco compresso nello slot
            move.l #1176,d2
dpc_l:      move.w (a0)+,d0
            move.w d0,(a1)+
            subq.l #1,d2
            bne dpc_l
            addq.l #1,d5
            and.l #$ffff,d5
            move.l d5,VWSEQ
dpc_ret:    rts

; ARMUPD (0x9B), payload "ARM!": arma l'aggiornamento senza tasti (HELLO col bit 7, poi l'RP manda UPD_ENTER)
d_arm:      move.l RXLEN,d0
            cmp.l #4,d0
            bne darm_x
            lea RXBUF,a0
            move.l (a0),d0
            cmp.l #$41524d21,d0
            bne darm_x
            tst.l UPDGO
            bne darm_x
            moveq #2,d0
            move.l d0,ARMST
            move.l #ARMLIFE,d0
            move.l d0,ARMWIN
            moveq #1,d0
            move.l d0,HELLOCNT
darm_x:     rts

; T_TRIM: from u16 -> si scartano i blocchi accodati con seq >= from
d_trim:     tst.l VDON
            beq dtr_ret
            move.l RXLEN,d0
            cmp.l #2,d0
            blt dtr_ret
            moveq #0,d1
            move.b RXBUF+1,d1
            lsl.l #8,d1
            move.b RXBUF,d1
            move.w sr,d6
            move.w #$2700,sr
            move.l d1,d2
            sub.l VRSEQ,d2
            and.l #$ffff,d2
            cmp.l #$8000,d2
            bhs dtr_all                 ; from prima del prossimo da rilasciare: si svuota e si rinumera
            move.l VWSEQ,d3
            sub.l VRSEQ,d3
            and.l #$ffff,d3
            cmp.l d3,d2
            bge dtr_e
            move.l d1,VWSEQ
            bra dtr_e
dtr_all:    move.l d1,VRSEQ
            move.l d1,VWSEQ
dtr_e:      move.w d6,sr
dtr_ret:    rts

; invia T_DRV (op in d0, arg in d1)
vsend_drv:  lea -44(sp),sp
            movem.l d0-d7/a0-a2,(sp)
            lea VPAY,a2
            move.b d0,(a2)
            move.b d1,1(a2)
            lsr.l #8,d1
            move.b d1,2(a2)
            lsr.l #8,d1
            move.b d1,3(a2)
            lsr.l #8,d1
            move.b d1,4(a2)
            moveq #4,d3
            moveq #5,d4
            bsr send_frame
            movem.l (sp),d0-d7/a0-a2
            lea 44(sp),sp
            rts

; tick 1 ms: tempo dei frame (75 Hz) e feedback dell'anello (T_RING ogni 20 ms)
vm_tick:    tst.l VDON
            beq vt_ret
            move.l $40000308,d0         ; DMA0 (FIFO audio 0x80000074 -> anello): sull'unita' vera gira anche senza disco
            btst #30,d0                 ; e scriverebbe silenzio sopra i settori della VM. Richiesta esterna (EEXT) spenta.
            beq vt_nd
            and.l #$bfffffff,d0
            move.l d0,$40000308
vt_nd:      move.l $800000c4,d0         ; interrupt SCOR vero del chip CD (GPI bit 11): in modo virtuale il subcode lo fa vm_frame
            btst #11,d0
            beq vt_ns
            and.l #$fffff7ff,d0
            move.l d0,$800000c4
vt_ns:
            move.l VACC,d0
            moveq #0,d1                 ; in play (stato principale 3) veloce; ricerche, cambi traccia, cue (altri stati): ~1,1x
            move.b $3005d81c,d1
            cmp.l #3,d1
            bne vt_sl
            add.l #2500,d0              ; play: fino a 2,5 settori per tick verso la memoria di riproduzione (prima 0,6)
            bra vt_sa
vt_sl:      add.l #160,d0
vt_sa:               ; il tick della patch non e' un orologio affidabile (500-700 al secondo, variabile):
                                        ; la VM consuma i blocchi appena arrivano (fino a ~300-400/s), come un lettore che legge
                                        ; molto piu' in fretta del DSP; il ritmo vero lo danno la linea (~78/s) e le pause del servo
vt_cl:      cmp.l #1000,d0              ; e il firmware mette in pausa a memoria piena; a 1x la memoria si svuotava ad ogni finestra
            blt vt_a
            sub.l #1000,d0
            move.l VDUE,d1
            cmp.l #12,d1
            bge vt_a0
            addq.l #1,d1
            move.l d1,VDUE
            bra vt_cl
vt_a0:      moveq #0,d0                 ; crediti pieni: non si accumulano
vt_a:       move.l d0,VACC
            tst.l ACKED
            beq vt_ret
            move.l VRT,d0
            addq.l #1,d0
            move.l d0,VRT
            cmp.l #20,d0
            blt vt_ret
            clr.l VRT
            move.l VWSEQ,d2             ; blocchi accodati
            sub.l VRSEQ,d2
            and.l #$ffff,d2
            move.l RINGWR,d3            ; blocchi nell'anello in attesa del DSP
            sub.l RINGRD,d3
            bge vt_b
            add.l #RINGLEN,d3
vt_b:       cmp.l #1200,d3
            ble vt_b2
            moveq #0,d3
vt_b2:      cmp.l #14,d3                ; l'anello conta al massimo quanto lascia passare vm_frame (dopo un seek del decoder
            ble vt_c                    ; da68/da74 non hanno senso: un riempimento finto fermerebbe l'RP)
            moveq #14,d3
vt_c:       tst.l VWAIT                 ; in attesa del primo blocco dopo un seek: l'RP deve mandare
            beq vt_c2
            moveq #0,d3
            bra vt_c3
vt_c2:      add.l VPN,d3                ; + rilasciati non ancora visti dal firmware
            cmp.l #14,d3                ; in tutto al massimo 14: con VPN alto (decoder in attesa di atterrare) il fill finto
            ble vt_c3                   ; superava la soglia dell'RP con la FIFO vuota = stallo
            moveq #14,d3
vt_c3:
            lea VPAY,a2
            move.l #255,d0
            sub.l d2,d0
            bge vt_d
            moveq #0,d0
vt_d:       move.b d0,(a2)
            clr.b 1(a2)
            move.l d2,d0
            add.l d3,d0
            move.b d0,2(a2)
            lsr.l #8,d0
            move.b d0,3(a2)
            move.l VRSEQ,d0
            sub.l d3,d0
            move.b d0,4(a2)
            lsr.l #8,d0
            move.b d0,5(a2)
            moveq #5,d3
            moveq #6,d4
            bsr send_frame
vt_ret:     rts

; comandi del firmware al drive -> DRV verso l'RP: ripresa (1) = PLAY, pausa (3,1) = PAUSE, espulsione (8) = STOP
vm_drvc:    lea -44(sp),sp
            movem.l d0-d7/a0-a2,(sp)
            move.l 52(sp),d0
            and.l #$ff,d0
            cmp.l #1,d0
            bne vd_a
            moveq #1,d0
            moveq #-1,d1
            bsr vsend_drv
            bra vd_x
vd_a:       cmp.l #3,d0
            bne vd_b
            move.l 56(sp),d0
            and.l #$ff,d0
            cmp.l #1,d0
            bne vd_x
            moveq #2,d0
            moveq #0,d1
            bsr vsend_drv
            bra vd_x
vd_b:       cmp.l #8,d0
            beq vd_c
            bra vd_x
vd_c:
            moveq #5,d0
            moveq #0,d1
            bsr vsend_drv
vd_x:       movem.l (sp),d0-d7/a0-a2
            lea 44(sp),sp
            rts
; hook di ingresso della funzione di polling del servo (0x30005748): in modo virtuale la funzione non gira, la sostituisce vm_poll
vpoll_hook: jsr zt_vp                   ; build 202: al posto di tst.l VDON (stessa lunghezza): CD tolto all'ingresso in
            beq vph_o                   ; USB, poi tst.l VDON (rts lascia i flag)
            bsr vm_poll
            moveq #0,d0
            rts
vph_o:      dc.w $4e56,$0000,$2f07
            jmp $3000574e
; 0x30001FFC (lettura Q seriale) e 0x30009AFC: nulla in modo virtuale
tol_hook:   tst.l VDON                  ; build 167: tolleranza del controllo in riproduzione (0x30044EFA, |Q - db34|).
            beq tolh_o                  ; Col CD sono i settori per giro (urti); in USB i dati sono sempre contigui e il
            moveq #-1,d0                ; controllo scattava sulle raffiche di frame della VM (seek ripetuti = glitch):
            rts                         ; 255 settori, restano i salti veri (traccia, slot vecchi)
tolh_o:     jmp $3000f708
; (build 179: tolte le soglie di SEARCH della 177, srt_hook/srk_hook a 0x30033EA2/EAC: quel codice gira anche
; nel play normale e in USB faceva saltare la lettura -> glitch/salti)
vq_hook:    tst.l VDON
            beq vqh_o
            moveq #0,d0
            rts
vqh_o:      dc.w $4e56,$0000,$7050
            jmp $30002002
v9a_hook:   tst.l VDON
            beq v9h_o
            moveq #0,d0
            rts
v9h_o:      dc.w $4e56,$fff0,$4fef,$ffe8
            jmp $30009b04
; sincronismo ISR_SYNC: salta l'attesa sul pin (0x3000E8C2)
vsy_hook:   tst.l VDON
            beq vsy_o
            jmp $3000e914
vsy_o:      dc.w $1039,$8000,$0003
            jmp $3000e8c8
; BCR del DMA0 letto dalla ISR del subcode (0x3000C8B0): in modo virtuale quello "ombra"
vbcr_hook:  tst.l VDON
            beq vbc_o
            and.l VBCR,d0
            rts
vbc_o:      and.l $4000030c,d0
            rts
; build 149, diagnostica: registro degli ultimi 4 seek (cmd 1), 16 byte ciascuno a VMREC (indice VMIX), letto da `d` (VMmiss):
; +0 lba bersaglio, +4 VL-153 prima del seek, +8 db34 (posizione attesa dal decoder), +12 da5e (errori del controllo
; dopo l'atterraggio, byte basso), +13 db50, +14 (MS>>4) & 255 (~23 ms a passo), +15 esito (0 ?, 1 FIFO, 2 attesa vicina, 3 RP, 4 ignorato)
vrec_new:   move.l VMIX,d0              ; usa d0/a0, conserva d1 (bersaglio, frame assoluto)
            addq.l #1,d0
            and.l #3,d0
            move.l d0,VMIX
            lsl.l #4,d0
            add.l #VMREC,d0
            move.l d0,a0
            move.l d1,d0
            sub.l #150,d0
            move.l d0,(a0)+
            move.l VOLDL,d0
            sub.l #153,d0
            move.l d0,(a0)+
            move.l $3005db34,d0
            move.l d0,(a0)+
            move.w $3005da5e,d0
            move.b d0,(a0)+
            move.b $3005db50,d0
            move.b d0,(a0)+
            move.l MS,d0
            lsr.l #4,d0
            move.b d0,(a0)+
            clr.b (a0)
            rts
vrec_out:   move.l d0,-(sp)             ; d0 = esito del seek corrente; usa a0
            move.l VMIX,d0
            lsl.l #4,d0
            add.l #VMREC,d0
            move.l d0,a0
            move.l (sp)+,d0
            move.b d0,15(a0)
            rts
; comando al servo (0x30004E04): nessun hardware, solo gli effetti sulle variabili e la conferma
vcmd_hook:  tst.l VDON
            beq vcm_o
            move.l d2,-(sp)
            move.l d3,-(sp)
            moveq #-1,d0
            move.b d0,$3005d7de
            clr.b $3005d7e4
            clr.b $3005d7f2
            clr.b $3005d7f3
            move.l 12(sp),d0
            cmp.l #1,d0
            beq vcm_k1
            cmp.l #5,d0
            beq vcm_k5
            cmp.l #2,d0                  ; pausa/arresto del servo: stato 8, la posizione si ferma
            bne vcm_x
            moveq #1,d0
            move.l d0,VPAUSE
            addq.l #1,VCPAU
            moveq #8,d0
            move.b d0,$3005d7d8
            bra vcm_x
vcm_k5:     clr.l VPAUSE                ; build 170: comando 5 = salto di N giri della spirale (SEARCH, 0x30005008).
            move.l 16(sp),d3            ; Il servo vero salta e riprende a leggere; qui un seek a VL +/- N x settori
            move.l d3,d2                ; per giro (0x3000F708). Prima il comando non faceva nulla e dopo la pausa
            and.l #$ffff,d2             ; la VM restava ferma (CDJ bloccato). N nei 16 bit bassi, indietro se negativo
            tst.l d3
            bpl vcm_k5a
            cmp.l #$8000,d2
            blt vcm_k5a
            move.l #$10000,d0
            sub.l d2,d0
            move.l d0,d2
vcm_k5a:    move.l VL,-(sp)
            jsr $3000f708
            addq.l #4,sp
            and.l #$ff,d0
            dc.w $4c02,$0800            ; muls.l d2,d0
            move.l VL,d1                ; negativo = avanti (SEARCH+, provato sul lettore), positivo = indietro
            tst.l d3
            bmi vcm_k5b
            sub.l d0,d1
            bpl vcm_k5c
            moveq #0,d1
            bra vcm_k5c
vcm_k5b:    add.l d0,d1
vcm_k5c:    moveq #1,d0                 ; a comando chiuso (vm_poll) "salto finito" come il servo vero: evento 7.
            move.l d0,VJMP              ; Build 172 (solo la posizione, audio dai dati vecchi) provata e tolta: dopo la
            jsr zt_k5                   ; build 188: VCSEEK++, salto del SEARCH (ZAPX), ora. Prima: ricerca il DSP non leggeva piu' l'anello. Servono i salti veri.
            bsr vrec_new
            bra vcm_o2
vcm_k1:     clr.l VPAUSE
            jsr zt_k1                   ; build 188: VCSEEK++, non e' un salto del SEARCH
            move.l VL,d0                ; posizione prima del seek (diagnostica dei seek mancati)
            move.l d0,VOLDL
            move.l 16(sp),d1             ; seek a frame assoluto
            bsr vrec_new
vcm_o2:     move.l d1,-(sp)
            moveq #0,d0                 ; dopo il seek il DMA (che qui non gira) ripartirebbe dove il decoder ha messo da68,
            move.w $3066f95e,d0         ; per 0x3066F95E settori: si apre la nuova epoca dell'ombra
            bsr mul2352
            move.l d0,VPB
            move.l d0,VBCR
            move.l $3005da68,d0
            cmp.l #2400,d0
            bhs vcm_e0
            move.l d0,VPS
            bsr mul2352
            add.l #$30065a28,d0
            move.l d0,VPD
            clr.l VPH
            clr.l VPN
vcm_e0:     move.l (sp)+,d1
            lea -16(sp),sp              ; Q visto dal decoder (0x305D1627) = bersaglio: niente "superato" prima del primo settore
            movem.l d1-d4,(sp)
            move.l d1,d0
            bsr frm2bcd
            move.b d0,$305d1629
            lsr.l #8,d0
            move.b d0,$305d1628
            lsr.l #8,d0
            move.b d0,$305d1627
            move.l $3005da68,d0         ; build 150: voce Q dello slot prima dell'atterraggio = bersaglio-1. Col disco vero quel
            tst.b $3005da1d             ; settore e' appena passato sotto la testina e la voce e' fresca; qui il salto e' diretto
            beq vcm_qs                  ; e la voce resterebbe quella di un giro prima: db34 (0x3002EB20 sullo slot da68-1,
            move.l $3005dae4,d0         ; dae4-1 con da1d) nascerebbe indietro di 2400 e il controllo dopo l'atterraggio
vcm_qs:     cmp.l #2400,d0              ; ripeterebbe il seek
            bhs vcm_q1
            subq.l #1,d0
            bge vcm_q0
            add.l #2400,d0
vcm_q0:     lsl.l #4,d0
            add.l #$305fe11b,d0         ; 0x305FE114 + 16*slot + 7: tempo assoluto MSF in BCD
            move.l d0,a0
            move.l (sp),d0
            subq.l #1,d0
            bsr frm2bcd
            move.b d0,2(a0)
            lsr.l #8,d0
            move.b d0,1(a0)
            lsr.l #8,d0
            move.b d0,(a0)
vcm_q1:     movem.l (sp),d1-d4
            lea 16(sp),sp
            move.l d1,d0
            addq.l #3,d0
            move.l d0,VL
            moveq #7,d0
            move.b d0,$3005d7d8
            move.l d1,$3005d808
            move.l d1,$305d155c         ; build 162: come un drive che ha appena letto il bersaglio: Q (155C, d80c) =
            move.l d1,$3005d80c         ; bersaglio e nessun frame finche' il firmware resta in 0x10 (vm_frame, VSKF):
            move.l MS,d0                ; db10 nasce sempre bersaglio+5 e l'atterraggio e' al primo frame (Q bersaglio+3),
            move.l d0,VSKF              ; senza dipendere da quando il decoder elabora la risposta del seek
            move.l d1,d2                ; build 151: i dati ripartono dal settore del primo Q mostrato (bersaglio+3, VL-1 al primo
            sub.l #147,d2               ; frame), come col disco: Q e audio di ogni slot coincidono (prima audio 3 indietro)
            bge vcm_p
            moveq #0,d2
vcm_p:      move.w sr,d3                ; il blocco cercato e' ancora nella FIFO (ritorno breve, fine finestra DMA): si riparte da li'
            move.w #$2700,sr
            bsr vfifo_find
            tst.l d0
            bmi vcm_f
            move.l d0,VRSEQ
            clr.l VWAIT
            clr.l VSKIP
            move.w d3,sr
            addq.l #1,VCHIT
            moveq #1,d0
            bsr vrec_out
            bra vcm_x
vcm_f:      move.w d3,sr
            move.l VWSEQ,d0             ; poco avanti all'ultimo blocco arrivato: l'RP lo sta per mandare, si aspetta senza
            subq.l #1,d0                ; farlo riposizionare (ogni riposizionamento nel file costa secondi di silenzio)
            and.l #255,d0
            lsl.l #2,d0
            add.l #VLBAT,d0
            move.l d0,a0
            move.l (a0),d0
            bmi vcm_fr
            cmp.l VNEAR,d2              ; stesso bersaglio gia' atteso senza risultato: allora si chiede all'RP
            beq vcm_fr
            move.l d2,d1
            sub.l d0,d1
            ble vcm_fr
            cmp.l #40,d1
            bgt vcm_fr
            move.l d2,VNEAR
            addq.l #1,VCNEAR
            moveq #2,d0
            bsr vrec_out
            move.l MS,d0                ; l'attesa del blocco tiene ferma la posizione (niente Q che scappa avanti sul silenzio)
            move.l d0,VWT0
            move.w sr,d3
            move.w #$2700,sr
            move.l VWSEQ,d0
            move.l d0,VRSEQ
            move.l d2,VWLBA
            moveq #1,d0
            move.l d0,VWAIT
            move.w d3,sr
            bra vcm_x
vcm_fr:     move.l VSEEKL,d0
            cmp.l d2,d0
            bne vcm_s
            move.l MS,d0                ; stesso punto entro 1,5 s (ritentativi del firmware): non si rimanda
            sub.l VSEEKT,d0
            cmp.l #1500,d0
            blt vcm_ig
vcm_s:      addq.l #1,VCRP
            moveq #3,d0                 ; (build 149: il registro VMREC ora segue tutti i seek, vedi vrec_new)
            bsr vrec_out
            move.l d2,VSEEKL
            move.l MS,d0
            move.l d0,VSEEKT
            move.l d0,VWT0
            move.w sr,d3
            move.w #$2700,sr
            move.l VWSEQ,d0
            move.l d0,VRSEQ
            move.l d2,VWLBA
            moveq #1,d0
            move.l d0,VWAIT
            move.w d3,sr
            moveq #3,d0                 ; DRV_SEEK: l'RP riparte 24 blocchi prima del bersaglio; quei blocchi restano nella
            move.l d2,d1                ; FIFO come storia, cosi' i ritentativi del decoder (qualche settore indietro) la trovano li'
            jsr zt_sd                   ; build 188: d1 = bersaglio - 24 (storia), nei salti del SEARCH senza storia
            bge vcm_s1
            moveq #0,d1
vcm_s1:     bsr vsend_drv
vcm_x:      moveq #1,d0
            move.l d0,VPEND
            move.l (sp)+,d3
            move.l (sp)+,d2
            moveq #0,d0
            rts
vcm_o:      dc.w $4e56,$0000,$2f07
            jmp $30004e0a
vcm_ig:     moveq #4,d0                 ; seek ripetuto entro 1,5 s: ignorato (diagnostica build 149)
            bsr vrec_out
            bra vcm_x

; cerca il lba d2 tra gli ultimi 63 blocchi della FIFO; d0 = seq o -1. I blocchi da li' a VWSEQ-1 devono essere contigui.
vfifo_find: lea -16(sp),sp
            movem.l d1/d4-d5/a1,(sp)
            moveq #1,d4
vff_l:      move.l VWSEQ,d5
            sub.l d4,d5
            and.l #$ffff,d5
            move.l d5,d0
            and.l #255,d0
            lsl.l #2,d0
            add.l #VLBAT,d0
            move.l d0,a1
            move.l (a1),d0
            cmp.l d2,d0
            beq vff_c
            addq.l #1,d4
            cmp.l #256,d4
            blt vff_l
vff_n:      moveq #-1,d0
            bra vff_x
vff_c:      move.l VWSEQ,d0             ; contiguita': lba(VWSEQ-1) = d2 + k - 1
            subq.l #1,d0
            and.l #255,d0
            lsl.l #2,d0
            add.l #VLBAT,d0
            move.l d0,a1
            move.l (a1),d0
            sub.l d2,d0
            addq.l #1,d0
            cmp.l d4,d0
            bne vff_n
            move.l d5,d0
vff_x:      movem.l (sp),d1/d4-d5/a1
            lea 16(sp),sp
            rts

; chiama la funzione a0 con l'argomento d0 (dopo aver rinfrescato lo stato del servo)
vcall:      move.l d0,d7
            move.l a0,a3
            bsr vm_inject
            move.l d7,-(sp)
            jsr (a3)
            addq.l #4,sp
            rts
vm_inject:  lea vsnap,a0
            lea $3005d7d0,a1
            moveq #36,d0
vi_l:       move.b (a0)+,d1
            move.b d1,(a1)+
            subq.l #1,d0
            bne vi_l
            move.l VNT,d0
            move.b d0,$3005d7dd
            clr.l $3005d7f8
            clr.l $3005d7fc
            move.l VLEAD,d0
            move.l d0,$3005d804
            tst.l VPAUSE
            beq vi_np
            moveq #8,d0
            move.b d0,$3005d7d8
            clr.b $3005d7e4
            clr.b $3005d7e9
vi_np:      rts

; polling del servo virtuale (contesto del task servo)
vm_poll:    addq.l #1,VCPOLL
            lea -48(sp),sp
            movem.l d0-d7/a0-a3,(sp)
            move.l VPEND,d0
            beq vp_a
            clr.l VPEND
            moveq #0,d0
            lea $300053ec,a0
            bsr vcall
            jsr zt_jq                   ; build 188: salto finito solo con i dati arrivati (o dopo 400 ms). Prima: build 171: salto (comando 5) finito, come 0x30005820
            beq vp_j0
            clr.l VJMP
            moveq #7,d0
            lea $30006470,a0
            bsr vcall
vp_j0:      moveq #0,d0                 ; lo stato del disco va ricalcolato a ogni giro, anche con i comandi in sequenza
            lea $3000f374,a0
            bsr vcall
            bra vp_out
vp_a:       jsr zt_va                   ; build 188: salto del SEARCH in attesa dei dati; d0 = VINIT
            cmp.l #1,d0
            bne vp_b
            moveq #2,d0
            move.l d0,VINIT
            moveq #7,d0
            lea $30006470,a0
            bsr vcall
            moveq #4,d0
            lea $3000552c,a0
            bsr vcall
            moveq #0,d0
            lea $3000f374,a0
            bsr vcall
            bra vp_out
vp_b:       cmp.l #2,d0
            bne vp_out
vp_f:       jsr PZLP                    ; build 220: fino a 8 frame per giro (pz_lp, d6 = frame fatti). Prima il conto stava in
            nop                         ; d5, che vm_q riscrive: usciva sempre 1 frame per giro (~85/s), la riserva cresceva
            nop                         ; piano e i ~76 settori prima di una traccia nuova duravano ~0,9 s
            bsr vqf                     ; build 235: tempi delle voci (al posto di due nop: nessun simbolo spostato)
            nop
            nop
            nop
            nop
vp_nf:      tst.l d6
            bne vp_out
            moveq #0,d0
            lea $3000f374,a0
            bsr vcall
vp_out:     movem.l (sp),d0-d7/a0-a3
            lea 48(sp),sp
            rts

; un frame a 75 Hz: rilascia il settore (PCM o silenzio), costruisce il Q e chiama le routine del subcode. d0 = 1 se fatto.
vm_frame:   jsr PZVF                    ; build 208: al posto di tst.l VDUE (stessa lunghezza), vedi pz_vf; blob gia' copiato
                                        ; (zt_vp lo chiama prima di vm_poll). 190: tolta la sospensione della 189
            beq vf_no
            move.l MS,d0
            sub.l VT0,d0
            cmp.l #200,d0
            blt vf_no
            moveq #0,d0                 ; decoder in atterraggio (db50 0x11, db52 0): un settore alla volta, a ~75 Hz, come il
            move.b $3005db50,d0         ; disco; a raffica il decoder non vede il Q esatto del bersaglio, lo trova superato
            cmp.l #$11,d0               ; e rifa' il seek
            bne vf_lf
            tst.b $3005db52
            bne vf_lf
            move.l MS,d0
            sub.l VLFT,d0
            cmp.l #8,d0
            blt vf_no
vf_lf:      move.l VSKF,d0              ; dopo un seek: fermi in 0x10, al massimo 300 ms
            beq vf_lg
            moveq #0,d1
            move.b $3005db50,d1
            cmp.l #$10,d1
            bne vf_lc
            move.l MS,d1
            sub.l d0,d1
            cmp.l #300,d1
            blt vf_no
vf_lc:      clr.l VSKF
vf_lg:      move.l MS,d0
            move.l d0,VLFT
            ; nessun limite sull'anello: i frame (subcode) vanno sempre a 75 Hz come col disco vero; i dati si scrivono
            ; solo dentro la finestra del DMA0 e non in pausa (vm_rel)
vf_g3:
            move.l VL,d7
            lea VST,a0
            move.l (a0),d0              ; prima traccia (150)
            moveq #0,d4                 ; d4 = 1 se il settore porta audio
            cmp.l d0,d7
            blt vf_r
            cmp.l VLEAD,d7
            bge vf_r
vf_sk:      tst.l VSKIP                 ; blocchi in ritardo dopo un salto: scartati subito
            beq vf_ns
            move.l VWSEQ,d0
            cmp.l VRSEQ,d0
            beq vf_ns
            move.l VRSEQ,d0
            addq.l #1,d0
            and.l #$ffff,d0
            move.l d0,VRSEQ
            move.l VSKIP,d0
            subq.l #1,d0
            move.l d0,VSKIP
            bra vf_sk
vf_ns:      move.l VWSEQ,d0             ; blocco accodato = audio
            cmp.l VRSEQ,d0
            bne vf_has
            tst.l VWAIT                 ; FIFO vuota: si aspetta l'RP (niente settori di silenzio = niente buchi), salvo
            bne vf_r                    ; l'attesa dopo un seek e la pausa del servo, che hanno le loro regole
            tst.l VPAUSE
            bne vf_r
            addq.l #1,VCWAIT
            bra vf_no
vf_has:     moveq #1,d4
vf_r:       move.l VDUE,d0
            subq.l #1,d0
            move.l d0,VDUE
            tst.l VWAIT
            beq vf_h0
            move.l MS,d0                ; in attesa dei dati dopo un seek la posizione resta ferma: se scorresse sul silenzio
            sub.l VWT0,d0               ; il decoder la troverebbe oltre il bersaglio e rifarebbe il seek indietro (barra che torna)
            cmp.l #3000,d0
            blt vf_ho
vf_h0:      bsr vm_ep                   ; finestra del DMA0 finita (BCR ombra a 0): la posizione resta ferma e nessun blocco
            jsr zt_lh                   ; della FIFO si consuma, finche' il firmware mette in pausa e rifa' il seek (che cosi'
            nop                         ; trova il blocco nella FIFO invece di chiederlo all'RP). Solo in play (stato 3):
                                        ; build 207: zt_lh = 3 in play e in pausa, altro in atterraggio (vedi pz_lh)
            cmp.l #3,d0                 ; nelle ricerche il Q deve continuare a scorrere. Vale anche per finestre corte o
            bne vf_h1                   ; finite, altrimenti la posizione scappa avanti a 300/s senza dati
            move.l VPH,d0
            bsr mul2352
            add.l #2352,d0
            cmp.l VPB,d0
            bhi vf_ho
vf_h1:      tst.l VPAUSE                ; pausa: la posizione resta ferma e il settore e' silenzio (il servo reale ripete lo stesso settore)
            beq vf_pa
vf_ho:      moveq #0,d4
            bra vf_pb
vf_pa:      moveq #0,d0                 ; atterraggio (db50 0x11, db52 0): la posizione si ferma con il Q al punto di
            move.b $3005db50,d0         ; accettazione (Q = VL-1 = db10-2, 0x30044CF4) finche' il firmware non accetta;
            cmp.l #$11,d0               ; solo vicino al punto (0..8), cosi' un db10 vecchio non blocca nulla
            bne vf_p1
            tst.b $3005db52
            bne vf_p1
            move.l d7,d0
            sub.l $3005db10,d0
            addq.l #1,d0
            bmi vf_p1
            cmp.l #8,d0
            ble vf_ho
vf_p1:      addq.l #1,d7
vf_pb:      move.l d7,VL
            bsr vm_rel
            move.l VL,d0
            subq.l #1,d0
            bsr vm_q
            lea VQ,a0                   ; build 164: 0x3005DA38 (traccia corrente) non si scrive piu': la aggiorna il firmware
                                        ; dal lato lettura (da2c/da30) come col CD; dalla posizione della VM (avanti del margine)
                                        ; il numero lampeggiava 2/3 prima che partisse l'audio della traccia nuova
            lea $305c8edc,a1
            moveq #11,d0
vf_cq:      move.b (a0)+,d1
            move.b d1,(a1)+
            subq.l #1,d0
            bne vf_cq
            moveq #1,d0
            move.b d0,$305c8ecc
            moveq #0,d0
            lea $3000c488,a0
            bsr vcall
            moveq #0,d0
            lea $3000e794,a0
            bsr vcall
            moveq #1,d0
            move.b d0,$305c8ecc
            move.l $305d155c,d0
            move.l d0,$3005d80c
            moveq #1,d0
            move.b d0,OSNEST
            moveq #0,d0
            lea $3000c790,a0
            bsr vcall
            moveq #0,d0
            move.b d0,OSNEST
            lea $305c8edc,a0            ; come 0x3000C6E8: il Q standard a 0x305D1260 e la posizione per il principale
            lea $305d1260,a1
            moveq #10,d0
vf_c2:      move.b (a0)+,d1
            move.b d1,(a1)+
            subq.l #1,d0
            bne vf_c2
            moveq #1,d0
            move.b d0,$305d1483
            clr.b $305c8ed9
            move.l $305d155c,d0
            move.l d0,$3005d80c
            move.l VL,d0                ; Q assoluto per il decoder (0x305D1627..29, BCD): come nell'emulatore,
            subq.l #1,d0                ; ma senza dipendere da cosa fa l'hardware del CD sull'unita' vera
            bsr frm2bcd
            move.b d0,$305d1629
            lsr.l #8,d0
            move.b d0,$305d1628
            lsr.l #8,d0
            move.b d0,$305d1627
            move.l VWS,d0               ; build 163: lo slot appena scritto riceve il suo Q subito, come fa 0x30044650
            bmi vf_qx                   ; (slot da68-1 = Q corrente) a ogni evento Q del disco. Il decoder vede un
            moveq #-1,d1                ; solo Q per giro di poll: senza, le voci saltate restavano di un giro prima
            move.l d1,VWS               ; (db34 indietro di ~2400) e il controllo |Q-db34| rifaceva il seek (da5e)
            lsl.l #4,d0
            add.l #$305fe114,d0
            move.l d0,a1
            lea $305d1620,a0
            moveq #10,d0
vf_qc:      move.b (a0)+,d1
            move.b d1,(a1)+
            subq.l #1,d0
            bne vf_qc
            clr.b (a1)+
            clr.b (a1)
vf_qx:      addq.l #1,VFRM
            moveq #1,d0
            rts
vf_no:      moveq #0,d0
            rts

; rilascio di un settore nell'anello (d4 = 1 audio dalla FIFO, 0 silenzio) e BCR ombra
; ombra del DMA0: DAR/BCR veri -> VPD/VPB (allineati al settore), nuova epoca se il firmware li ha riprogrammati
vm_ep:            move.l $40000304,d0         ; destinazione = quella del DMA0 (ombra): DAR + settori gia' scritti
            move.l $4000030c,d1
            and.l #$ffffff,d1           ; sull'unita' vera il byte alto del BCR si legge 0xFF
            cmp.l VRD,d0
            bne ve_g0
            cmp.l VRB,d1
            beq ve_g1
ve_g0:      move.l d0,VRD               ; registri veri cambiati
            move.l d1,VRB
            move.l d0,d2                ; byte entrati dal FIFO prima che vm_tick spegnesse EEXT: si riallinea al settore
            sub.l #$30065a28,d2
            blo ve_ga
ve_gm:      cmp.l #2352,d2
            blo ve_gb
            sub.l #2352,d2
            bra ve_gm
ve_gb:      sub.l d2,d0
            add.l d2,d1
ve_ga:      cmp.l VPD,d0
            bne ve_gn
            cmp.l VPB,d1
            beq ve_g1                   ; stessa finestra: niente da fare
ve_gn:      move.l d0,VPD               ; il firmware ha riprogrammato il DMA0: nuova epoca
            move.l d1,VPB
            clr.l VPH
            moveq #0,d2
            sub.l #$30065a28,d0
            blo ve_gq
ve_gs:      cmp.l #2352,d0
            blo ve_gq
            sub.l #2352,d0
            addq.l #1,d2
            bra ve_gs
ve_gq:      move.l d2,VPS
ve_g1:      rts

vm_rel:     move.l RINGWR,d0            ; settori che il firmware ha gia' "visto"
            move.l d0,d1
            sub.l VLWR,d1
            bge vr_a
            add.l #RINGLEN,d1
vr_a:       move.l d0,VLWR
            move.l VPN,d2
            sub.l d1,d2
            bge vr_b
            moveq #0,d2
vr_b:       cmp.l #40,d2
            ble vr_c
            moveq #0,d2
vr_c:       move.l d2,VPN
            add.l d2,d0                 ; slot = scrittura + in sospeso
            cmp.l #RINGLEN,d0
            blt vr_d
            sub.l #RINGLEN,d0
vr_d:       bsr mul2352
            add.l #$30065a28,d0
            move.l d0,a1
            bsr vm_ep
            tst.l VPAUSE                ; servo in pausa: il DMA vero non scriverebbe dati validi
            bne vr_nw
            moveq #0,d0                 ; build 151: decoder in atterraggio (db50 0x11, db52 0): il DMA vero parte solo dopo il Q
            move.b $3005db50,d0         ; bersaglio+3 (0x30044D44); prima i settori passano senza essere scritti (altrimenti
            cmp.l #$11,d0               ; finiscono nell'anello in anticipo e si sentono due volte)
            bne vr_g1
            tst.b $3005db52
            beq vr_nw
vr_g1:      move.l VPD,d1
            cmp.l #$30065a28,d1
            blo vr_nw
            cmp.l #$30065a28+2400*2352,d1
            bhs vr_nw
            move.l VPH,d0
            bsr mul2352
            move.l d0,d2
            add.l #2352,d2
            cmp.l VPB,d2
            bhi vr_nw                   ; finestra finita (BCR a 0): il DMA vero si ferma, il disco no
            add.l VPD,d0
            move.l d0,a1
vr_g2:      tst.l d4
            beq vr_z
            move.l VRSEQ,d0
            and.l #255,d0
            move.l d0,d3
            bsr mul2352
            add.l #STG,d0
            move.l d0,a0
            move.l VRSEQ,d0
            addq.l #1,d0
            and.l #$ffff,d0
            move.l d0,VRSEQ
            move.l #588,d2
vr_l:       move.l (a0)+,d0
            move.l d0,(a1)+
            subq.l #1,d2
            bne vr_l
            bra vr_e
vr_z:       moveq #0,d0
            move.l #588,d2
vr_zl:      move.l d0,(a1)+
            subq.l #1,d2
            bne vr_zl
vr_e:       move.l VPS,d0               ; build 163: slot appena scritto, per la sua voce Q (fine di vm_frame)
            add.l VPH,d0
vr_ew:      cmp.l #2400,d0
            blt vr_ex
            sub.l #2400,d0
            bra vr_ew
vr_ex:      move.l d0,VWS
            addq.l #1,VPN
            move.l VPH,d0
            addq.l #1,d0
            move.l d0,VPH
            bsr mul2352
            move.l VPB,d1
            sub.l d0,d1
            bge vr_f
            moveq #0,d1
vr_f:       and.l #$ffffff,d1
            move.l d1,VBCR
            rts

vr_nw:      tst.l d4                    ; nessuna scrittura: il blocco audio di questo settore va perso (come col disco)
            beq vr_nx
            move.l VRSEQ,d0
            addq.l #1,d0
            and.l #$ffff,d0
            move.l d0,VRSEQ
vr_nx:      rts

; Q (11 byte) per il frame assoluto d0 -> VQ
vm_q:       move.l d0,d7
            moveq #0,d6
            lea VST,a0
            move.l VNT,d5
vq_l:       cmp.l d5,d6
            bge vq_e
            move.l (a0)+,d1
            cmp.l d1,d7
            blt vq_e
            addq.l #1,d6
            bra vq_l
vq_e:       cmp.l VLEAD,d7
            bge vq_aa
            tst.l d6
            beq vq_pre
            move.l d6,d0                ; traccia d6: rel = lba - start
            subq.l #1,d0
            lsl.l #2,d0
            lea VST,a0
            add.l d0,a0
            move.l (a0),d4
            move.l d7,d0
            sub.l d4,d0
            move.l d0,d4
            moveq #1,d5
            bra vq_b
vq_pre:     lea VST,a0
            move.l (a0),d4
            sub.l d7,d4
            moveq #1,d6
            moveq #0,d5
            bra vq_b
vq_aa:      move.l d7,d4
            sub.l VLEAD,d4
            move.l #$aa,d6
            moveq #1,d5
vq_b:       lea VQ,a2
            moveq #1,d0
            move.b d0,(a2)
            move.l d6,d0
            cmp.l #$aa,d0
            beq vq_c
            bsr tobcd
vq_c:       move.b d0,1(a2)
            move.b d5,2(a2)
            move.l d4,d0
            bsr frm2bcd
            move.b d0,5(a2)
            lsr.l #8,d0
            move.b d0,4(a2)
            lsr.l #8,d0
            move.b d0,3(a2)
            clr.b 6(a2)
            move.l d7,d0
            bsr frm2bcd
            move.b d0,9(a2)
            lsr.l #8,d0
            move.b d0,8(a2)
            lsr.l #8,d0
            move.b d0,7(a2)
            clr.b 10(a2)
            rts
vsnap:      dc.b $00,$0f,$c0,$00,$00,$00,$00,$00,$07,$01,$00,$80,$01,$03,$00,$00,$01,$00,$01,$01,$01,$01,$00,$00,$00,$01,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
            even

crctab:     CRCTAB

; ---------------------------------------------------------------------
; Build 183, in coda (il codice prima resta agli indirizzi della 179/182: vedi allineamento).
; TMODE (0x98) con 1 byte: 1 = pitch +-50% dell'RP, le tre spie +-6/10/16 accese insieme; 0 = normali.
; Senza byte: come prima (d_tmode, display in TIME). WIDE vale 'WIDE' solo se attivo (RAM non azzerata).
; leg_hook: chiamato al posto della copia del display (0x30021358): accende i bit 5-7 di 0x305D16EC
; (spie del range, scritte dal firmware in 0x30023F3E) prima che il display venga trasmesso.
; ---------------------------------------------------------------------
d_tmw:      move.l RXLEN,d0
            tst.l d0
            beq d_tmode
            cmp.l #2,d0
            bge dtw_at
            clr.l WIDE
            tst.b RXBUF
            beq dtw_r
            move.l #$57494445,d0
            move.l d0,WIDE
dtw_r:      rts
dtw_at:     moveq #0,d0                 ; build 186: TMODE con 2 byte = tempo dell'audio che il DSP sta suonando, gia'
            move.b RXBUF,d0             ; calcolato dall'RP (0,01%, s16 BE); $7FFF = nessuna correzione (MT dell'RP)
            lsl.l #8,d0
            move.b RXBUF+1,d0
            cmp.l #$8000,d0
            blt dtw_p
            sub.l #$10000,d0
dtw_p:      move.l d0,ATEMPO
            moveq #1,d0                 ; 0x3005D8B7 = 1: la funzione del tempo (0x3002C058) ricalcola anche se lo slider
            move.b d0,$3005d8b7         ; e' fermo (altrimenti esce subito con 0x3005D9C4 = 0x3005D9C0)
            rts
leg_hook:   lea -4(sp),sp
            move.l d0,(sp)
            move.l WIDE,d0
            cmp.l #$57494445,d0
            bne lh_go
            moveq #0,d0
            move.b $305d16ec,d0
            or.l #$e0,d0
            move.b d0,$305d16ec
lh_go:      move.l (sp),d0
            lea 4(sp),sp
            jmp $30021358

; Build 187: il codice della compressione (pcmz.asm) sta in flash dopo questo blocco; pcopy ne salva l'indirizzo in Z2SRC.
; La BSS libera dove gira (Z2ORG) viene azzerata dal firmware dopo pcopy: lo copia z_rdy al primo uso (Z2OK).
; Al posto del vecchio tmp_hook/dsp_hook (build 184-186: in USB il pitch torna al DSP come col CD, hook tolti).
z_rdy:      tst.l Z2OK
            bne zr_x
            lea -12(sp),sp
            movem.l d0/a0-a1,(sp)
            move.l Z2SRC,a0
            lea Z2ORG,a1
            move.l #Z2MAX>>2,d0
zr_l:       move.l (a0)+,(a1)+
            subq.l #1,d0
            bne zr_l
            moveq #1,d0
            move.l d0,Z2OK
            movem.l (sp),d0/a0-a1
            lea 12(sp),sp
zr_x:       rts
zt_hook:    bsr z_rdy
            jmp Z2ORG
zt_len:     bsr z_rdy
            jmp Z2ORG+4
zt_typ:     bsr z_rdy
            jmp Z2ORG+8
zt_fp:      bsr z_rdy
            jmp Z2ORG+12
zt_k5:      bsr z_rdy
            jmp Z2ORG+32
zt_k1:      bsr z_rdy
            jmp Z2ORG+36
zt_sd:      bsr z_rdy
            jmp Z2ORG+40
zt_jq:      bsr z_rdy
            jmp Z2ORG+44
zt_va:      bsr z_rdy
            jmp Z2ORG+48
zt_un:      bsr z_rdy
            jmp Z2ORG+52
zt_vk:      bsr z_rdy                   ; build 190: velocita' al DSP (frenata VINYL)
            jmp Z2ORG+56
zt_vp:      bsr z_rdy                   ; build 202: periodico del servo (vpoll_hook)
            jmp Z2ORG+60
zt_lh:      bsr z_rdy                   ; build 207: vf_h0, al posto di moveq #0,d0 / move.b $3005d81c,d0
            jmp PZLH
; build 235: tempo (Q) delle voci degli slot. vm_frame lo scrive giusto per ogni slot, poi il firmware lo riscrive: 0x30044650
; copia il Q corrente nello slot da68-1 e 0x300443B4 riempie i saltati con precedente+1. Nelle raffiche il Q corrente e' gia'
; avanti dei settori non ancora contati, e quei tempi restano: posizione (0x3005DA88: beat grid, tempo) avanti e poi indietro
; una volta per finestra. Qui il tempo giusto torna nelle voci dietro la scrittura; le ultime tre restano al firmware (da li'
; parte il precedente+1 e si calcola db34). Solo slot scritti dalla VM in questa finestra, solo scarti fino a 255 settori.
vqf:        move.l VPS,d0
            move.l VPH,d7
            cmp.l FXP,d0
            bne vqf_n
            cmp.l FXH,d7
            beq vqf_r                   ; nessun settore scritto in questo giro
            bgt vqf_w
vqf_n:      move.l d0,FXP               ; finestra nuova
            clr.l FXN
vqf_w:      move.l d7,FXH
            tst.l d7
            beq vqf_x
            subq.l #1,d7                ; ultimo settore scritto: la sua voce e' ancora quella di vm_frame
            bsr vqf_a
            sub.l d7,d0
            addq.l #1,d0                ; a regime il firmware scrive inizio finestra (db10) + slot = Q di vm_frame + 1: lo stesso qui
            move.l d0,FXT               ; (con un settore in meno il TRACK rifaceva il seek); tempo del primo slot della finestra
vqf_r:      move.l RINGWR,d5
            sub.l VPS,d5
            bge vqf_1
            add.l #RINGLEN,d5
vqf_1:      subq.l #3,d5
            cmp.l FXH,d5                ; da68 oltre lo scritto (cue copiato nell'anello): niente
            bgt vqf_x
            move.l FXN,d7
vqf_l:      cmp.l d5,d7
            bge vqf_e
            bsr vqf_a
            sub.l FXT,d0
            sub.l d7,d0
            beq vqf_k
            add.l #255,d0
            cmp.l #510,d0
            bhi vqf_k
            move.l FXT,d0
            add.l d7,d0
            bsr frm2bcd
            move.b d0,2(a2)
            lsr.l #8,d0
            move.b d0,1(a2)
            lsr.l #8,d0
            move.b d0,(a2)
vqf_k:      addq.l #1,d7
            bra vqf_l
vqf_e:      move.l d7,FXN
vqf_x:      rts
; voce del settore d7 della finestra: a2 = suo tempo in BCD, d0 = in frame
vqf_a:      move.l VPS,d0
            add.l d7,d0
            cmp.l #RINGLEN,d0
            blt vqf_b
            sub.l #RINGLEN,d0
vqf_b:      lsl.l #4,d0
            add.l #$305fe11b,d0
            move.l d0,a2
            move.l d0,-(sp)
            jsr $30043d0c
            addq.l #4,sp
            rts
code_end:
