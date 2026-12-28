# Changelog

*[English](CHANGELOG.md)*

Ogni release ha due parti che vanno insieme: il firmware della scheda RP2350 e quello del lettore.

## v1.01, in lavorazione

Non ancora uscita. I dettagli sono nella [roadmap](docs/it/roadmap.md).

- Correzioni per il caricamento con AUTO CUE, per CUE premuto molte volte di seguito e per il blocco dopo un SEARCH lungo
- Caratteri cirillici sul display
- VINYL all'indietro dentro i loop, posizioni esatte per gli MP3 a bit rate variabile, un modo MIDI riservato al computer, una schermata delle versioni

## v1.00, 24-28 dicembre 2026

Prima versione pubblica, basata sul firmware Pioneer 1.40. Scheda 2.66t125b, modifica del lettore 235.

**Funzioni principali**

- Riproduzione da chiavetta USB col CD che continua a funzionare, e passaggio dall'uno all'altra senza spegnere
- FLAC, WAV, AIFF e MP3; FAT16, FAT32, exFAT, NTFS e HFS+ ([cosa è stato provato su un lettore vero](docs/it/user-guide.md#formati-audio))
- rekordbox: playlist, hot cue, memory cue, loop salvati, beat grid, tonalità e BPM
- Tempo, Master Tempo, loop ed effetti originali sui brani USB
- Modo VINYL con frenata, scratch e riproduzione al contrario
- Musica che continua se si toglie la chiavetta, e riprende quando torna
- Aggiornamenti da USB, col CD solo per la prima installazione
- MIDI dalla USB-C, sperimentale e non provato sull'hardware

- Scritture sulla chiavetta controllate: corretto un difetto delle versioni di prova che poteva danneggiare dei file. Provato solo in simulazione

**Da leggere prima dell'uso**: suona da una copia della chiavetta. Tutti i limiti sono nei [problemi noti](docs/it/known-issues.md).

## Prima della pubblicazione

Le versioni prima della v1.00 non sono mai state pubbliche. Queste sono state le tappe.

**Il primo contatto (fino al 15 dicembre).** La scheda e il lettore si parlano: tasti, testi, luci. Il primo aggiornamento del lettore fatto dalla scheda. La porta seriale portata alla velocità che serve per l'audio di un CD.

**Il disco virtuale (16-19 dicembre).** La decisione di far credere al lettore che dentro ci sia un CD. Il primo suono, prima come rumore e poi come musica. La prima versione usabile.

**La caccia ai buchi (19-21 dicembre).** Tante cause diverse, tolte una alla volta. Un primo tentativo di compressione viene abbandonato perché rallenta il lettore. Il secondo, senza perdita, funziona: tempo e Master Tempo tornano al processore del lettore. SEARCH coi frammenti.

**CD e USB insieme (21 dicembre).** Il passaggio dall'uno all'altra senza riavvio, col CD che torna a posto.

**Safe buffer, beat grid e hot cue (22 dicembre).** La musica continua senza chiavetta. Sei hot cue restano pronti in memoria. Trovato e corretto un buco che compariva solo su un lettore appena acceso.

**VINYL (21-23 dicembre).** Frenata, partenza, scratch nei due versi, riproduzione al contrario. CUE sugli hot cue funziona come il cue temporaneo, e poi il brano riprende da dov'era.
