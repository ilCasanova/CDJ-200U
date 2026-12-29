# Changelog

*[English](CHANGELOG.md)*

Ogni release ha due parti che vanno insieme: il firmware della scheda RP2350 e quello del lettore.

## v1.01, 29 dicembre 2026

Scheda 2.66t135, modifica del lettore 244. Sempre basata sul firmware Pioneer 1.40.

> [!WARNING]
> **Questa versione non è mai stata su un lettore vero.** Tutto quello che segue è stato controllato solo in simulazione. La v1.00 si può ancora scaricare, e si sceglie nella tendina del Patcher. Quello che resta da confermare è nella [roadmap](docs/it/roadmap.md#da-confermare-su-un-lettore-vero).

**Novità**

- Lettere cirilliche in titoli, artisti, cartelle e playlist
- VINYL: riproduzione al contrario e frenata graduale anche dentro i loop. Le luci della jog girano al contrario quando lo fa la musica
- Modo MIDI riservato al computer: solo in modo CD, con `MIDI MODE` fisso sul display. Finché è acceso il lettore non risponde più ai suoi tasti. Le note mandate dal computer non premono più i tasti
- Una schermata con le versioni del lettore e della scheda: tieni RELOOP/EXIT per circa 10 secondi
- PLAY premuto mentre un brano si carica con AUTO CUE acceso viene ricordato: il brano parte appena è pronto
- MP3 a bit rate variabile: gli hot cue partono dal punto esatto, e la durata viene corretta quando il file è stato esaminato
- Si aprono anche le playlist rekordbox con percorsi dei file molto lunghi

**Correzioni**

- Caricamento con AUTO CUE acceso: niente più brani bloccati o sbagliati. *Il difetto è stato visto su un lettore vero con una versione di prova*
- Hot cue lanciato molte volte di seguito con CUE: niente più lunghi silenzi, e il ritorno al brano è esatto. *Il difetto è stato visto su un lettore vero*
- Blocco dopo un SEARCH lungo. *Il difetto è stato visto su un lettore vero con una versione di prova*
- CUE tenuto su un hot cue: nessun breve silenzio dopo mezzo secondo. *Il difetto è stato visto su un lettore vero*. Ritorno giusto fino a circa 24 secondi
- Pressioni di CUE molto brevi, e passaggi veloci da un hot cue all'altro: il brano riprende dal punto giusto
- PLAY subito dopo CUE a lettore fermo, e PLAY/PAUSE vicino a un hot cue o in un loop molto corto, non vengono più ignorati
- Il loop vecchio di un hot cue non torna più dopo una pausa. TRACK SEARCH funziona mentre tieni CUE. Un tasto ancora premuto quando la pagina dei cue si chiude da sola non mette più in pausa e non sposta più il brano
- Un disturbo di circa 3 millesimi di secondo, che si sentiva solo ripassando all'indietro sul punto in cui un hot cue era stato rilasciato
- La scheda non smette più di rispondere se la chiavetta viene tolta mentre la sta leggendo. *Il difetto è stato visto su un lettore vero con una versione di prova*
- Dopo un aggiornamento il lettore si riavvia da solo, anche se prima ha suonato. *Il difetto è stato visto su un lettore vero*
- Se la chiavetta viene tolta durante un aggiornamento che legge da lì, l'aggiornamento ricomincia dalla copia dentro la scheda
- `READ ERROR` tra FLAC fatti con encoder diversi, livello sbagliato subito dopo un salto e piccolo taglio tra brani con frequenze diverse
- Passi di SEARCH più corti sui FLAC, collegamento tra scheda e lettore un po' più veloce, e riserva che comincia a crescere prima

**Limiti rimasti**

- Un tocco di TRACK SEARCH entro circa 0,4 secondi da quando tieni CUE su un hot cue va perso
- Con CUE tenuto per più di circa 24 secondi su un hot cue, il ritorno esatto al brano non è garantito
- Se sulla linea si perdono molti pezzi di audio di seguito mentre la riserva è quasi vuota, la musica si ferma per circa 0,1 secondi
- Con la riserva quasi vuota, CUE premuto molte volte può ancora fermare il brano per 0,1-0,4 secondi al rilascio
- VINYL: suono all'indietro nei loop fino a circa 10 secondi. In pausa dentro un loop la jog è ancora muta
- Negli MP3 a bit rate variabile lunghi e appena caricati, un hot cue aspetta che il file sia stato esaminato

**Patcher**

- Una sola pagina per tutte le versioni, `CDJ-200U_Patcher.html`: con la connessione trova da sola quelle nuove, e funziona ancora senza internet

**Emulatore**

- Circa cinque volte più veloce su Windows, e le prove lunghe non cadono più
- Più fedele: leggere da fuori lo stato del processore non disturba più il firmware. Consigli per scrivere le prove nel suo [README](emulator/README.it.md)

**Da leggere prima dell'uso**: suona da una copia della chiavetta. Tutti i limiti, e i difetti della v1.00, sono nei [problemi noti](docs/it/known-issues.md).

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
