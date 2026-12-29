# Guida all'uso

*[English](../en/user-guide.md)* · Per la v1.01

In modo CD il lettore funziona come ha sempre fatto. Questa guida parla del modo USB. I nomi dei tasti sono quelli stampati sul lettore.

> [!CAUTION]
> **Usa una copia della chiavetta e tieni un backup.** Vedi i [problemi noti](known-issues.md#da-leggere-per-primo-le-scritture-sulla-chiavetta).

> [!NOTE]
> La v1.01 è stata provata solo in simulazione, mai su un lettore vero. Se usi la v1.00, alcune cose di questa pagina sono diverse: dove serve è scritto.

## Per iniziare subito

1. Inserisci la chiavetta nella USB-A della scheda.
2. Tieni premuto **TEXT MODE** per 1 secondo: `USB MODE`. La ricerca si apre da sola.
3. **FOLDER SEARCH** sceglie la cartella o la playlist, la **jog** o **TRACK SEARCH** il brano.
4. **CUE** lo carica. Con AUTO CUE acceso aspetta **PLAY/PAUSE**; con AUTO CUE spento parte da solo.
5. Tieni di nuovo **TEXT MODE** per 1 secondo per tornare al CD: `CD MODE`.

## Tutti i tasti in modo USB

![Comandi del CDJ-200](../img/cdj200-top-labels-it.svg)

| Tasto | Pressione breve | Pressione lunga |
|---|---|---|
| **TEXT MODE** | Pagina di testo successiva: titolo, artista, tonalità e BPM, beat grid | 1 s: CD / USB |
| **TIME MODE** | Trascorso, rimanente, pagina hot cue, pagina memory cue | In modo CD, 1 s: modo MIDI acceso / spento (sperimentale) |
| **HOLD/RESET** | Apre e chiude la ricerca, se JET, ZIP e WAH sono spenti. Con un effetto acceso agisce sull'effetto | |
| **FOLDER SEARCH** | Cartella o playlist precedente / successiva | |
| **TRACK SEARCH** | Traccia precedente / successiva. Nella ricerca: sposta la scelta | |
| **SEARCH** | Ricerca veloce con frammenti udibili. In una pagina cue: sceglie il cue | Dopo 4 s: salti tre volte più lunghi |
| **CUE** | Come da CD. Nella ricerca: carica. In una pagina cue: lancia il cue | Nella ricerca, mentre un brano suona: 1,5 s per caricare |
| **PLAY/PAUSE** | Come da CD. In una pagina cue: salta al cue e continua a suonare | |
| **Jog** | Pitch bend; ricerca fine in pausa; sposta la scelta nella ricerca e nelle pagine cue; il piatto in VINYL | |
| **MASTER TEMPO** | Master Tempo acceso / spento | 1,5 s: VINYL acceso / spento |
| **TEMPO ±6/±10/±16** (portata dello slider) | ±6, ±10, ±16 % | |
| **AUTO CUE** | Auto Cue acceso / spento | 1,5 s: luci della jog fisse / rotanti |
| **EJECT** | Niente | 1,5 s: rilascia la chiavetta (`USB OUT`) |
| **IN/REALTIME CUE, OUT, BEAT LOOP** | Come da CD | |
| **RELOOP/EXIT** | Come da CD | Circa 10 s: [schermata delle versioni](#schermata-delle-versioni) |
| **JET, ZIP, WAH** | Effetti, come da CD | 2 s: crediti |

Le pressioni lunghe di TEXT MODE, RELOOP/EXIT, JET, ZIP e WAH funzionano anche in modo CD. Quella di TIME MODE funziona solo in modo CD.

## Entrare e uscire dal modo USB

![Entrare e uscire dal modo USB](../img/steps-usb-mode-it.svg)

- Tieni premuto **TEXT MODE** per 1 secondo. Il cambio avviene mentre stai ancora premendo.
- Se un CD stava suonando, prima va in pausa.
- Senza chiavetta il display mostra `NO USB`. Inseriscila e viene letta.
- Tornare al CD richiede circa un secondo. Il disco viene riletto e si ferma sul punto di cue. Se non c'è un disco, `NO DISC`.
- Uscendo dal modo USB il VINYL si spegne.
- Quando entri in modo USB il modo MIDI si spegne.
- Quando rientri in modo USB, il brano va ricaricato.

## Scegliere un brano

![Scegliere un brano](../img/steps-select-track-it.svg)

La ricerca si apre da sola quando entri in modo USB. Dopo, la apri con **HOLD/RESET** (a effetti spenti) o con **FOLDER SEARCH**.

| Per | Usa |
|---|---|
| Cambiare cartella o playlist | FOLDER SEARCH |
| Muoverti tra i brani | Jog (piano: uno alla volta; veloce: più in fretta) o TRACK SEARCH |
| Caricare | CUE |
| Caricare mentre un altro brano suona | Tieni CUE per 1,5 s. La pressione breve viene ignorata, così non fermi la musica per sbaglio |
| Far partire il brano appena è pronto, con AUTO CUE acceso | PLAY/PAUSE mentre si carica. Nella v1.00 bisogna aspettare che sia pronto |
| Chiudere senza caricare | HOLD/RESET, o aspetta 10 s se c'è già un brano caricato |

**Cartelle.** Ogni cartella che contiene musica diventa un "disco" con al massimo 99 tracce, in ordine alfabetico. Le cartelle più grandi vengono divise: `NOME`, `NOME (2)`, `NOME (3)`. Il livello principale della chiavetta si chiama `ROOT`.

**Playlist rekordbox.** Se la chiavetta è stata esportata da rekordbox, l'ultima voce dell'elenco delle cartelle è `REKORDBOX`. Caricala per vedere le playlist. `USB FOLDERS` riporta alle cartelle. Una playlist mostra le sue prime 99 tracce.

**Con AUTO CUE spento** il brano che carichi parte da solo. Se scegli un altro brano della stessa cartella o playlist mentre il lettore è in pausa, resta in pausa.

**I titoli** arrivano da rekordbox, oppure dai tag del file, oppure dal nome del file. Quelli lunghi scorrono. Le lettere latine accentate appaiono senza accento. Quelle cirilliche appaiono in maiuscolo, dalla v1.01. Gli altri alfabeti appaiono come `?`.

## Pagine del display

**TEXT MODE** passa in ordine su:

1. **Titolo**
2. **Artista** (`NO ARTIST` se manca)
3. **Tonalità e BPM** (`NO KEY/BPM` se mancano)
4. **Beat grid**: quattro battiti, otto blocchi che si muovono con la musica. `L` vuol dire loop acceso, `C` che sei sul punto di cue

**TIME MODE** passa su: tempo trascorso, tempo rimanente, hot cue, memory cue, e ricomincia. Le pagine dei cue compaiono solo se il brano li ha in rekordbox.

## Hot cue e memory cue

![Hot cue](../img/steps-hot-cue-it.svg)

Li prepari in rekordbox ed esporti la chiavetta. Il lettore mostra fino a 8 hot cue (da `A` a `H`) e fino a 16 punti per pagina. Dal lettore non se ne possono salvare di nuovi.

1. Premi **TIME MODE** finché compare la pagina degli hot cue o dei memory cue.
2. Scegli un punto con **SEARCH** o con la **jog**. Quello scelto lampeggia.
3. Lancialo:

| Il lettore è | CUE | PLAY/PAUSE |
|---|---|---|
| **In play** | Suona dal cue finché lo tieni premuto. Al rilascio il brano riprende da dov'era | Salta al cue e continua a suonare da lì |
| **In pausa** | Carica il cue e si ferma sul punto, muto. La pagina si chiude | Salta al cue e suona |

Un cue salvato con un loop fa partire il suo loop.

I primi sei cue della pagina restano pronti nella memoria del lettore, quindi partono subito. Appena caricato il brano, o con file molto pesanti, il primo lancio può essere un po' più lento. Nella v1.00 lascia un attimo tra un lancio e l'altro: la v1.01 corregge i silenzi che potevano seguire, ma non è ancora confermato su un lettore vero.

## Cue, loop e Auto Cue

Funzionano come da CD, perché il lavoro lo fa il firmware originale: CUE, IN/REALTIME CUE, OUT, RELOOP/EXIT, BEAT LOOP e AUTO CUE.

Se il brano è in rekordbox, si usano i suoi BPM al posto di quelli misurati dal lettore.

## SEARCH

Tieni premuto **SEARCH** per muoverti nel brano sentendo dei brevi frammenti. Dopo 4 secondi i salti diventano tre volte più lunghi. Al rilascio la musica riprende da lì. Nella v1.00 evita le ricerche molto lunghe, perché il lettore può bloccarsi. La v1.01 lo corregge in simulazione: vedi i [problemi noti](known-issues.md).

## Tempo e Master Tempo

Tempo, pitch bend e Master Tempo li fa il processore audio del lettore, esattamente come con un CD.

## VINYL

![Modo VINYL](../img/steps-vinyl-it.svg)

Tieni premuto **MASTER TEMPO** per 1,5 secondi: `VINYL ON` o `VINYL OFF`. Solo in modo USB.

- **PLAY/PAUSE** frena e riparte come un giradischi.
- **Jog in avanti** in play: il brano accelera. Non scende mai sotto la velocità normale.
- **Jog all'indietro** in play: il brano suona al contrario.
- **Jog da fermo**: scratch, nei due versi, fino a quattro volte la velocità normale.
- **CUE** dopo aver mosso la jog in pausa mette il punto di cue dove sei.

La jog non sente il tocco, solo il movimento.

Dentro un loop la riproduzione al contrario funziona nei loop fino a circa 10 secondi. In pausa dentro un loop la jog è muta. Nella v1.00 all'indietro non c'è suono in nessun loop.

## Luci

**Jog.** Tieni AUTO CUE per 1,5 secondi: `JOG FIXED` tiene accese tutte le luci, `JOG ROTATE` è la rotazione classica. L'impostazione AUTO CUE non cambia. Con le luci fisse, l'anello lampeggia verso la fine del brano (a 30 e a 15 secondi). Quando le luci girano e in VINYL suoni al contrario, girano al contrario anche loro, dalla v1.01.

**Scheda.**

| Luce | Significato |
|---|---|
| Spenta | Modo CD |
| Blu | Chiavetta pronta |
| Blu lampeggiante | Sta leggendo la chiavetta o caricando |
| Rossa | Nessuna chiavetta, o errore |
| Rossa che sfuma lentamente | Chiavetta tolta: suona dalla memoria |

## Se la chiavetta viene tolta

![Togliere la chiavetta in sicurezza](../img/steps-eject-usb-it.svg)

La musica continua dalla memoria del lettore. Il display fa lampeggiare `BUFFER` coi secondi rimasti.

- **Rimetti la stessa chiavetta** e continua da solo.
- **Memoria finita**: `NO USB`. Quando la stessa chiavetta torna, il brano riparte da lì.
- **In pausa** la memoria resta.
- **Una chiavetta diversa** riparte dalla ricerca.

La riserva si riempie mentre suoni. Dopo un ascolto lungo è di circa 16-17 secondi. Appena caricato un brano, dopo un salto o dopo il lancio di un cue può essere di appena 1 o 2 secondi. Con AUTO CUE acceso si riempie anche mentre il brano aspetta sul cue.

È una rete di sicurezza, non un modo per cambiare chiavetta. Per toglierla resta in modo USB e tieni **EJECT** per 1,5 secondi. Il display mostra `USB OUT` mentre la chiavetta viene rilasciata. Toglila quando compare `NO USB` e la luce della scheda è rossa.

## Cronologia

I brani ascoltati per almeno 30 secondi vengono scritti sulla chiavetta, in `PIONEER/CDJ200/HISTORY`, come elenchi `.m3u8`. La scrittura avviene dopo circa 30 secondi di pausa in modo USB, **oppure circa 30 secondi dopo che sei tornato al CD, anche mentre il CD suona**. Quindi non sfilare la chiavetta in modo CD: torna in modo USB e tieni EJECT. Se prima della scrittura spegni, espelli o carichi un'altra cartella o playlist, l'elenco va perso.

Le chiavette NTFS e HFS+ sono in sola lettura, quindi non hanno cronologia.

## MIDI (sperimentale, non ancora provato sull'hardware)

Collega la USB-C della scheda al computer: appare come `CDJ-200 MIDI`, senza driver. **In modo CD** tieni premuto **TIME MODE** per 1 secondo. Il display mostra `MIDI MODE` finché non tieni di nuovo TIME MODE. In modo USB il MIDI non c'è.

Finché è acceso, tasti e jog **vanno solo al computer** e il lettore non reagisce. Due cose funzionano ancora: TIME MODE tenuto spegne il MIDI, e TEXT MODE tenuto passa al modo USB. Un CD che sta suonando continua. Le note mandate dal computer non fanno niente.

Nella v1.00 è diverso: il display mostra `MIDI ON` o `MIDI OFF`, funziona anche in modo USB, il lettore continua a rispondere ai suoi tasti, e una nota ricevuta dal computer preme il tasto corrispondente.

| Comando | Messaggio, canale 1 |
|---|---|
| PLAY/PAUSE, CUE | Note 11, 12 |
| TRACK SEARCH indietro, avanti | Note 13, 14 |
| SEARCH indietro, avanti | Note 15, 16 |
| FOLDER SEARCH indietro, avanti | Note 17, 18 |
| IN, OUT, RELOOP, BEAT LOOP | Note 19, 20, 21, 22 |
| JET, ZIP, WAH, HOLD | Note 23, 24, 25, 26 |
| AUTO CUE, TIME MODE, TEXT MODE | Note 27, 28, 29 |
| MASTER TEMPO, portata TEMPO, EJECT | Note 30, 31, 32 |
| Jog | CC 16, relativo: 64 è ferma, sopra è avanti, sotto è indietro |
| Portata dello slider TEMPO scelta | Program Change 0 (±6), 1 (±10), 2 (±16) |

Lo slider del tempo non viene mandato. Se la scheda è alimentata dall'interno del lettore, prima di collegare un computer leggi l'avviso sulla USB-C in [hardware](hardware.md).

## Formati audio

| Formato | Estensione | Note |
|---|---|---|
| FLAC | `.flac` | Confermato sul lettore a 96 kHz |
| WAV | `.wav` | Confermato a 44,1 kHz/16 bit. 96 kHz/24 bit è al limite |
| AIFF | `.aif`, `.aiff` | Dovrebbe funzionare, da provare su un lettore vero. 96 kHz/24 bit è al limite |
| MP3 | `.mp3` | Confermato. Meglio a bit rate costante: con quello variabile, appena caricato, un hot cue può dover aspettare che il file sia stato esaminato |

- I file a 44,1 kHz/16 bit arrivano al lettore senza modifiche. Gli altri vengono convertiti a 44,1 kHz/16 bit.
- Il mono suona su entrambi i canali. Con più di due canali si usano i primi due.
- "Confermato" riguarda la v1.00 e le versioni precedenti: la v1.01 è ancora da provare su un lettore vero.
- 48 e 88,2 kHz dovrebbero funzionare, ma sono ancora da provare sul lettore. Non contare su nulla oltre i 96 kHz.
- WAV e AIFF a 96 kHz/24 bit a +16% chiedono più dati di quanti ne dia il collegamento della chiavetta. Può succedere anche con un FLAC che si comprime pochissimo.
- M4A/AAC e OGG non sono supportati.
- Un file che non si riesce a leggere suona come 4 secondi di silenzio.

## Chiavette e file system

| File system | Lettura | Cronologia | Note |
|---|---|---|---|
| FAT16, FAT32 | Sì | Sì | **Consigliato: FAT32.** FAT16 dovrebbe funzionare, da provare |
| exFAT | Sì | Sì | Dovrebbe funzionare, da provare |
| NTFS | Sì | No | Dovrebbe funzionare, da provare. I file compressi o cifrati non si leggono |
| HFS+ | Sì | No | Dovrebbe funzionare, da provare |
| APFS, ext4 | No | | |

Limiti: fino a 1024 cartelle, 8 livelli, 99 tracce per ogni disco o playlist; fino a 255 playlist e 4096 brani da rekordbox.

## Schermata delle versioni

Con lo slider TEMPO vicino a zero, tieni premuto **RELOOP/EXIT** per circa 10 secondi. Funziona in modo CD e in modo USB, ma non in modo MIDI.

- Il display mostra la versione della patch del lettore. Con la v1.01 è `CDJpatch Ver 2.44`, e scorre.
- **HOLD/RESET** mostra la versione della scheda: `RP Ver 2.66`.
- **RELOOP/EXIT** la chiude.

È una delle schermate di servizio di Pioneer, e nella v1.00 mostra i numeri di Pioneer. Con lo slider oltre circa metà corsa si aprono altre schermate di servizio del lettore, quindi tienilo vicino a zero. Non è mai stata provata su un lettore vero.

## Messaggi sul display

| Messaggio | Significato |
|---|---|
| `USB MODE` / `CD MODE` | Cambio di modo |
| `NO USB` | Nessuna chiavetta |
| `USB ERROR` | La chiavetta c'è ma non si legge, o non ha musica supportata |
| `USB OUT` | La chiavetta viene rilasciata: aspetta `NO USB` |
| `LOADING` | Caricamento |
| `READ ERROR` | Il brano non si è potuto leggere. Ricaricalo |
| `BUFFER` + numero | Chiavetta tolta: secondi rimasti |
| `REKORDBOX` / `USB FOLDERS` | Vai alle playlist / vai alle cartelle |
| `NO ARTIST`, `NO KEY/BPM` | Dati non disponibili per questo brano |
| `VINYL ON` / `VINYL OFF` | Modo VINYL |
| `JOG FIXED` / `JOG ROTATE` | Luci della jog |
| `MIDI MODE` | I comandi vanno al computer. Nella v1.00: `MIDI ON` / `MIDI OFF` |
| `CDJpatch Ver`, `RP Ver` | [Schermata delle versioni](#schermata-delle-versioni) |
| `DOWNLOAD`, `COMPLETE`, `ERROR` | Installazione da CD: vedi [installazione](install.md#3-installa-da-cd-solo-la-prima-volta) |
| `PLAY=START`, `UPDATING`... | Aggiornamento: vedi [installazione](install.md#aggiornamenti-successivi-da-usb) |
