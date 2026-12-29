# Come funziona

*[English](../en/how-it-works.md)*

![Schema a blocchi](../img/block-diagram-it.svg)

L'idea in una frase: **il lettore continua a credere di leggere un CD**. Play, pausa, cue, loop, tempo e display restano in mano al firmware Pioneer. Cambia solo da dove arriva l'audio.

## Il lato RP2350

La scheda ha due core con compiti separati.

- **Core 1** parla con la chiavetta: host USB, file system, libreria rekordbox, decodifica di FLAC, MP3, WAV e AIFF.
- **Core 0** parla con il lettore. Costruisce un *disco virtuale* con il suo indice e settori da 1/75 di secondo, proprio come un CD audio, poi comprime ogni settore e lo manda.

Dalla v1.01 il core 0 tiene anche d'occhio il core 1. Se la chiavetta viene tolta in un brutto momento e il core 1 si ferma, il core 0 lo fa ripartire.

## Il collegamento

Le due parti si parlano su CN106, una porta seriale che nel lettore c'era già. In modo USB va a 1,8432 Mbaud, con il DMA da entrambi i lati.

Basta appena. Senza compressione la linea porta circa 78 settori al secondo. A velocità normale ne servono 75, ma a +16% ne servono 87. Per questo la scheda comprime l'audio **senza perdita** e il lettore lo ricostruisce. Il lettore dà anche un *credito*, cioè dice alla scheda quanto può ricevere, così niente viene mai sovrascritto.

Dalla v1.01 la scheda prepara un settore mentre quello prima sta ancora uscendo, così la linea ha meno pause. E mentre tieni CUE su un hot cue continua a mandare il brano a cui tornerai, e cerca il seguito del cue il più tardi possibile.

## Il lato lettore

La modifica aggiunge codice al firmware originale e ci si aggancia in pochi punti:

- **Lettore virtuale.** Alle richieste destinate al laser e ai motori arrivano le risposte che darebbe un disco vero.
- **Audio.** I settori in arrivo finiscono nella stessa memoria ad anello che riempie il CD. Contiene molti secondi di musica, ed è questo che rende possibile il safe buffer.
- **Tasti, jog e display.** La scheda vede cosa premi e può scrivere sul display originale.
- **Funzioni in più** che il lettore non ha mai avuto: hot cue, vinyl mode, beat grid, lettere cirilliche, aggiornamento da USB.

Dall'anello in poi il percorso è quello originale: il DSP di Pioneer fa tempo, Master Tempo ed effetti, poi l'audio va al convertitore e alle uscite originali.

In modo CD gli agganci si fanno da parte e gira il codice originale. L'eccezione è il modo MIDI: lì la patch nasconde tasti, jog e slider al codice originale, finché la scheda continua a chiederlo.

## Cosa viene toccato e cosa no

| | Stato |
|---|---|
| Meccanica del CD, servo, convertitore audio, stadio d'uscita | Non toccati |
| Firmware di fabbrica nel banco 0 della flash | Non toccato: l'aggiornamento si scrive solo nel banco 1 |
| Impostazioni del lettore | Non toccate |
| Firmware principale (banco degli aggiornamenti) | 1.40 originale con la modifica aggiunta |
| Programma del DSP | Originale, con una piccola aggiunta per le velocità molto basse in vinyl mode |
| Caratteri del display | Originali, con 21 lettere cirilliche in posti che erano vuoti (dalla v1.01) |
| Firmware del microcontrollore del display | Non toccato |
| CN106 | Il protocollo di servizio di fabbrica è sostituito dal nostro |

## Altri lettori: il CDJ-800MK2

Lo stesso approccio, con la stessa scheda RP2350, **dovrebbe funzionare anche sul CDJ-800MK2**. Non l'ha ancora realizzato nessuno, me compreso: lo dico dopo aver letto il suo firmware (versione 2.10), non dopo prove su un lettore vero.

Cosa ha in comune col CDJ-200:

- la stessa famiglia di processore (ColdFire) e lo stesso sistema operativo (ThreadX), col programma disposto in memoria allo stesso modo
- lo stesso modo di parlare col processore audio: quella parte di codice è identica nei due firmware
- lo stesso tipo di aggiornamento: un CD con un solo file HEX

Cosa cambia, ed è da risolvere:

- un chip che il CDJ-200 non ha. Legge la jog e il suo sensore di tocco, e contiene una memoria audio che si può leggere anche all'indietro
- il connettore per la scheda: va trovata una porta seriale libera, misurandone piedini e tensioni
- la modifica al firmware: ogni aggancio e ogni indirizzo va ritrovato, perché vale per una sola versione di firmware

> [!WARNING]
> **Non installare i file di CDJ-200U su un CDJ-800MK2.** Sono solo per il CDJ-200. Servirebbe una modifica fatta apposta.

## Aggiornamenti

Il file UF2 della scheda contiene anche la modifica del lettore corrispondente. Prima di iniziare la scheda controlla modello, marcatore, somme e CRC del file. A scrittura finita il lettore ricontrolla CRC e somme, e solo allora scrive la firma che rende valida la nuova versione. Dalla v1.01, se l'aggiornamento viene letto dalla chiavetta e la chiavetta sparisce, la scheda ricomincia dalla copia che ha dentro. Quindi un aggiornamento interrotto dovrebbe lasciare il lettore avviabile col firmware di fabbrica. In pratica, durante lo sviluppo un aggiornamento non riuscito ha richiesto una volta il ripristino da CD: non togliere mai corrente durante la scrittura.

## Com'è composto

| Cartella | Contenuto |
|---|---|
| `firmware/cdj-patch/patch2.asm` | Collegamento, lettore virtuale, tasti, cue, display, aggiornamento |
| `firmware/cdj-patch/pcmz.asm` | Decompressione dell'audio, scratch, tempi degli hot cue |
| `firmware/cdj-patch/build.py` | Inserisce il codice nel firmware originale, controllando ogni byte che sostituisce |
| `firmware/cdj-patch/cfasm.py` | Un piccolo assemblatore ColdFire scritto per questo progetto |
| `firmware/rp2350/src` | Firmware della scheda, in C |
| `emulator` | Fa girare il firmware del lettore sul computer, solo per le prove |
