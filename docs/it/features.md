# Le funzioni della v1.01

*[English](../en/features.md)*

Per ogni funzione: cosa fa, come si usa, perché è fatta così e come funziona dentro. Le tabelle complete dei tasti sono nella [guida all'uso](user-guide.md), i dettagli tecnici in [come funziona](how-it-works.md), i limiti nei [problemi noti](known-issues.md).

> [!NOTE]
> La v1.01 è stata provata solo in simulazione. In questa pagina "confermato sul lettore" riguarda la v1.00 e le versioni precedenti. Quello che è segnato **Novità della v1.01** non è mai stato su un lettore vero.

- [Il disco virtuale](#il-disco-virtuale) · [CD e USB](#cd-e-usb-senza-spegnere) · [Ricerca dei brani](#ricerca-dei-brani) · [Playlist rekordbox](#playlist-rekordbox) · [Pagine di testo](#pagine-di-testo) · [Beat grid](#beat-grid)
- [Hot cue](#hot-cue-e-memory-cue) · [Cue e loop](#cue-loop-e-auto-cue) · [SEARCH](#search-con-frammenti-udibili) · [Tempo](#tempo-e-master-tempo) · [Effetti](#jet-zip-e-wah) · [VINYL](#vinyl)
- [Safe buffer](#safe-buffer) · [Espulsione](#espulsione-sicura) · [Luci](#luci) · [Formati](#formati-audio) · [File system](#file-system) · [Cronologia](#cronologia) · [MIDI](#midi) · [Aggiornamenti](#aggiornamenti-da-usb) · [Collegamento](#collegamento-compresso-senza-perdita) · [Versioni](#schermata-delle-versioni)

## Il disco virtuale

- **Cosa fa.** Il lettore suona la musica di una chiavetta USB come se fosse un CD.
- **Come si usa.** Non c'è niente da accendere: il modo USB funziona sempre così.
- **L'idea.** Riscrivere da zero play, cue e loop avrebbe voluto dire fare un altro lettore. Meglio tenere quelli di Pioneer e cambiare solo da dove arriva il disco.
- **Come funziona.** La scheda RP2350 costruisce un indice con tracce e tempi. Quando il firmware chiede un punto del disco, una modifica nel lettore passa la richiesta alla scheda e non al laser. L'audio entra nella stessa memoria dove andrebbe quello del CD. Da lì in poi fa tutto il firmware originale.

## CD e USB senza spegnere

- **Cosa fa.** Passa dal CD alla chiavetta e viceversa in circa un secondo.
- **Come si usa.** Tieni premuto TEXT MODE per 1 secondo.
- **L'idea.** Tenere il CD era la prima regola. Dover spegnere il lettore per usarlo sarebbe stato un modo di perderlo.
- **Come funziona.** Entrando in modo USB il CD va in pausa e il suo audio viene tolto. Uscendo, il lettore rilegge il disco e si ferma sul punto di cue.

## Ricerca dei brani

- **Cosa fa.** Sfoglia cartelle e brani sul display originale, mentre la musica suona.
- **Come si usa.** Si apre con HOLD/RESET o FOLDER SEARCH. FOLDER SEARCH cambia cartella, la jog o TRACK SEARCH il brano, CUE carica.
- **L'idea.** Usare i tasti che ci sono già, con un significato vicino a quello stampato. Mentre un brano suona bisogna tenere premuto CUE per caricare, perché una pressione sbagliata non deve fermare la musica.
- **Come funziona.** Ogni cartella con musica diventa un disco con al massimo 99 tracce. La scheda legge titoli e artisti in sottofondo e manda il testo al display.
- **Novità della v1.01.** Se premi PLAY mentre il brano si carica con AUTO CUE acceso, parte appena è pronto.

## Playlist rekordbox

- **Cosa fa.** Mostra le playlist di una chiavetta esportata da rekordbox, e ne usa titoli, tonalità, BPM, beat grid, cue e loop.
- **Come si usa.** Nell'elenco delle cartelle carica l'ultima voce, `REKORDBOX`. `USB FOLDERS` torna indietro.
- **L'idea.** Il lavoro di preparazione è già fatto sul computer. Non deve servirne un altro solo per questo lettore.
- **Come funziona.** La scheda legge direttamente dalla chiavetta il database di rekordbox e i file di analisi. La libreria viene solo letta. L'unica cosa che la scheda scrive sulla chiavetta è la [cronologia](#cronologia).

## Pagine di testo

- **Cosa fa.** Mostra titolo, artista, tonalità e BPM del brano che suona.
- **Come si usa.** Premi TEXT MODE per passare da una pagina all'altra.
- **L'idea.** Il CDJ-200 ha già una riga di testo, fatta per CD-TEXT e MP3. Le serviva solo qualcosa da mostrare.
- **Come funziona.** La scheda prepara il testo, toglie gli accenti e fa scorrere i titoli lunghi.
- **Novità della v1.01.** Le lettere cirilliche. Tra i caratteri del lettore c'erano dei posti vuoti, e la patch ci mette le 21 lettere che non somigliano a una latina. La scheda riconosce anche i vecchi tag russi che non dicono quale alfabeto usano. Gli altri alfabeti appaiono come `?`.

## Beat grid

- **Cosa fa.** Mostra i quattro battiti della battuta, con otto blocchi che si muovono con la musica.
- **Come si usa.** È la quarta pagina di TEXT MODE.
- **L'idea.** Vedere dove cade il battito senza bisogno di uno schermo più grande. Quattro battiti stanno nello spazio che c'è.
- **Come funziona.** La posizione arriva dalla griglia di rekordbox. Senza griglia i battiti si contano dal punto di cue coi BPM misurati. Funziona anche in pausa e dentro i loop.

## Hot cue e memory cue

- **Cosa fa.** Fino a 8 hot cue (da A a H) e i memory cue preparati in rekordbox, coi loro loop salvati, lanciati mentre il brano suona.
- **Come si usa.** TIME MODE apre le pagine, SEARCH o la jog sceglie. CUE suona dal punto finché lo tieni, poi il brano riprende da dov'era. PLAY/PAUSE salta lì e ci resta.
- **L'idea.** Il CDJ-200 non ha tasti per gli hot cue. Una pagina con una selezione era il modo per averli senza aggiungere hardware. CUE si comporta come il cue temporaneo che conosci già.
- **Come funziona.** I primi 0,56 secondi di sei cue restano in una parte della memoria del lettore che in modo USB non serve. Al lancio il suono parte da lì, mentre la scheda prepara il seguito. Al rilascio il brano riprende dal punto in cui l'avevi lasciato.
- **Novità della v1.01.** Mentre tieni CUE, la scheda continua a mandare il brano a cui tornerai, finché può. Così la riserva non finisce quando premi CUE molte volte di seguito.

Gli hot cue sono confermati sul lettore con la v1.00, a parte i tanti lanci di seguito. Le modifiche della v1.01 sono ancora da confermare. I memory cue usano lo stesso codice, ma non hanno una conferma a parte.

## Cue, loop e Auto Cue

- **Cosa fa.** CUE, REALTIME CUE, IN/OUT del loop, RELOOP/EXIT, BEAT LOOP e AUTO CUE, anche sui brani USB.
- **Come si usa.** Esattamente come da CD.
- **L'idea.** Erano già fatti bene. Dovevano funzionare senza essere toccati.
- **Come funziona.** Sono le funzioni originali, che agiscono sul disco virtuale. I BPM arrivano da rekordbox se il brano c'è.

## SEARCH con frammenti udibili

- **Cosa fa.** Si muove nel brano facendone sentire dei pezzetti.
- **Come si usa.** Tieni premuto SEARCH. Dopo 4 secondi i salti diventano tre volte più lunghi.
- **L'idea.** Con un CD senti dove stai andando. Senza suono sarebbe stato un passo indietro.
- **Come funziona.** A ogni passo la scheda salta nel file e manda un frammento. Se arrivano più richieste insieme vale solo l'ultima, così la ricerca non resta indietro. Al rilascio la musica riprende subito. La v1.01 corregge un blocco che poteva arrivare dopo una ricerca lunga, per ora solo in simulazione.

## Tempo e Master Tempo

- **Cosa fa.** Tempo ±6, ±10 e ±16 %, pitch bend e Master Tempo.
- **Come si usa.** Come da CD.
- **L'idea.** All'inizio li calcolava la scheda. Rispondevano più lentamente e suonavano peggio. Il lettore ha un processore fatto per questo, così gli ho ridato il lavoro.
- **Come funziona.** La scheda manda sempre l'audio a velocità normale. Il lettore lo legge più in fretta o più piano, come fa con un CD. Confermato fino a ±16 % su FLAC 96 kHz, a parte un possibile breve buco subito dopo la partenza ([problemi noti](known-issues.md)).

## JET, ZIP e WAH

- **Cosa fa.** Gli effetti originali, sui brani USB.
- **Come si usa.** Come da CD. Tenendone premuto uno per 2 secondi compaiono i crediti.
- **Come funziona.** Vengono dopo la memoria in cui arriva l'audio, quindi non sanno se viene da un disco o da una chiavetta.

## VINYL

- **Cosa fa.** La frenata e la partenza di un giradischi, lo scratch e la riproduzione al contrario.
- **Come si usa.** Tieni premuto MASTER TEMPO per 1,5 secondi. PLAY/PAUSE frena e riparte, la jog è il piatto.
- **L'idea.** Il CDJ-200 non ha mai avuto questo modo. La rampa di frenata è nata studiando un lettore superiore della stessa famiglia.
- **Come funziona.** Una rampa lineare di 0,37 secondi cambia la velocità di lettura, fino a zero o fino a quella normale. La jog sposta il punto di lettura avanti o indietro, fino a quattro volte la velocità normale. Questa jog non ha un sensore di tocco, quindi conta il movimento.
- **Novità della v1.01.** La riproduzione al contrario funziona anche dentro i loop, passando dall'inizio alla fine del loop. Le luci della jog girano al contrario quando lo fa la musica.
- **Limiti.** All'indietro dentro i loop c'è suono fino a circa 10 secondi di loop. In pausa dentro un loop la jog è muta.

## Safe buffer

- **Cosa fa.** Se la chiavetta viene tolta la musica continua, e il display conta i secondi rimasti. Rimettila e continua da solo.
- **Come si usa.** `BUFFER` e un numero compaiono da soli.
- **L'idea.** Prima o poi qualcuno urta la chiavetta. La musica non deve fermarsi per questo.
- **Come funziona.** La memoria del lettore contiene fino a 32 secondi di audio attorno al punto in cui sei. Sul lettore ho visto una riserva in avanti di circa 16-17 secondi dopo un ascolto lungo. È molto più corta subito dopo un salto, un caricamento o un CUE su un hot cue. Con AUTO CUE acceso si riempie anche mentre il brano aspetta sul cue: su una versione di prova ho visto il conto partire da 13. La scheda riconosce la stessa chiavetta e riprende da dov'era.

## Espulsione sicura

- **Cosa fa.** Chiude la chiavetta prima che tu la tolga.
- **Come si usa.** In modo USB tieni premuto EJECT per 1,5 secondi, poi aspetta `NO USB` e la luce rossa. La pressione breve non fa niente, così non succede per sbaglio.

## Luci

- **Cosa fa.** Le luci della jog possono restare fisse o girare. La luce della scheda dice in che stato è la chiavetta.
- **Come si usa.** Tieni premuto AUTO CUE per 1,5 secondi: `JOG FIXED` o `JOG ROTATE`.
- **Come funziona.** Con le luci fisse l'anello lampeggia a 30 e a 15 secondi dalla fine. Sulla scheda: blu è pronta, blu lampeggiante sta caricando, rossa niente chiavetta o errore, rossa che sfuma sta suonando dalla memoria.

## Formati audio

- **Cosa fa.** Suona FLAC, WAV, AIFF e MP3.
- **L'idea.** Un file che è già in qualità CD deve arrivare al lettore esattamente com'è.
- **Come funziona.** I file a 44,1 kHz/16 bit passano senza modifiche. Gli altri vengono convertiti in quel formato, con un filtro di alta qualità. I limiti sono nella [guida all'uso](user-guide.md#formati-audio).
- **Novità della v1.01.** Con un MP3 a bit rate variabile la scheda esamina il file mentre suona. Un hot cue aspetta il punto esatto invece di partire da una stima, e la durata viene corretta alla fine dell'esame.

## File system

- **Cosa fa.** Legge FAT16, FAT32, exFAT, NTFS e HFS+. NTFS e HFS+ in sola lettura.
- **L'idea.** Usare la chiavetta che hai, preparata su Windows o su Mac.
- **Stato.** FAT32 è quello consigliato. FAT16, exFAT, NTFS e HFS+ dovrebbero funzionare, ma sono ancora da provare sul lettore.

## Cronologia

- **Cosa fa.** Salva sulla chiavetta l'elenco dei brani ascoltati per almeno 30 secondi, in `PIONEER/CDJ200/HISTORY`.
- **Come funziona.** Scrive dopo circa 30 secondi di pausa, o circa 30 secondi dopo che sei tornato al CD, così non disturba la musica dalla chiavetta.
- **Attenzione.** Non sfilare la chiavetta mentre la scheda potrebbe scrivere: [problemi noti](known-issues.md#da-leggere-per-primo-le-scritture-sulla-chiavetta).

## MIDI

- **Cosa fa.** Manda i tasti e la jog a un computer, dalla USB-C della scheda.
- **Come si usa.** In modo CD tieni premuto TIME MODE per 1 secondo. Sul display resta `MIDI MODE`. Tienilo di nuovo per uscire.
- **L'idea.** Quando il lettore comanda un programma sul computer, non deve anche reagire per conto suo.
- **Come funziona.** La patch nasconde tasti, jog e slider al firmware del lettore. Se la scheda smette di parlare, dopo circa 1,5 secondi i comandi tornano al lettore. Un CD che sta suonando continua.
- **Stato.** **Sperimentale, non ancora provato sull'hardware.** Il modo riservato al computer è una novità della v1.01: nella v1.00 il lettore continua a rispondere ai suoi tasti.

## Aggiornamenti da USB

- **Cosa fa.** Aggiorna il lettore senza masterizzare un CD. Il CD serve solo la prima volta.
- **Come si usa.** TEXT MODE + JET all'accensione, poi PLAY/PAUSE: [installazione](install.md#aggiornamenti-successivi-da-usb).
- **L'idea.** Un solo file per la scheda, col firmware del lettore già dentro, così le due parti vanno sempre d'accordo. Servono due tasti e una conferma, quindi non può partire per sbaglio.
- **Come funziona.** La scheda manda il nuovo firmware sulla porta seriale. Viene scritta solo una metà della memoria: il firmware di fabbrica resta nell'altra. La versione nuova viene segnata come valida solo alla fine.
- **Novità della v1.01.** Se l'aggiornamento viene letto dalla chiavetta e tu la togli, la scheda ricomincia dalla propria copia. Inoltre il lettore si riavvia da solo anche se prima ha suonato, cosa che non sempre faceva.

## Collegamento compresso senza perdita

- **Cosa fa.** Porta l'audio dalla scheda al lettore su una piccola porta seriale.
- **L'idea.** L'audio non compresso passava con circa il 4 % di margine: troppo poco per recuperare un ritardo, e niente per suonare più veloce a +16 %.
- **Come funziona.** Ogni blocco viene compresso senza perdere nulla. In media occupa circa tre quarti dello spazio. Quello che arriva è identico a quello che è partito. Nella v1.01 la scheda prepara un blocco mentre quello prima sta ancora uscendo, così passa un po' più di audio.

## Schermata delle versioni

- **Cosa fa.** Mostra quale patch del lettore e quale firmware della scheda sono installati.
- **Come si usa.** Con lo slider del tempo vicino a zero, tieni premuto RELOOP/EXIT per circa 10 secondi. HOLD/RESET passa dalla patch alla scheda, RELOOP/EXIT chiude.
- **L'idea.** Il lettore ha già una schermata così per l'assistenza, coi numeri di Pioneer. Era il posto naturale per i nostri.
- **Stato.** Novità della v1.01, mai aperta su un lettore vero.
