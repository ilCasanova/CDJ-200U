# Installazione

*[English](../en/install.md)* · Prima leggi le [avvertenze](../../DISCLAIMER.it.md).

L'ordine è questo: crei i tuoi file, carichi la scheda, la colleghi al lettore, installi il firmware sul lettore da un CD, provi. Il CD serve solo la prima volta.

> [!WARNING]
> - **NON MI ASSUMO ALCUNA RESPONSABILITÀ per danni causati al CDJ, a persone o cose per l'utilizzo di questi tool.**
> - **Stacca il lettore dalla rete prima di aprirlo**, e tienilo staccato finché è aperto. Dentro ci sono tensioni pericolose, e **spegnerlo non basta**: la rete arriva comunque alla presa, al fusibile e al filtro.
> - **Non togliere mai corrente mentre si scrive il firmware.**
> - **Usa una copia della tua chiavetta.** Vedi i [problemi noti](known-issues.md#da-leggere-per-primo-le-scritture-sulla-chiavetta).

## Quale versione

Il Patcher ha una tendina con due versioni. **Nessuna di queste due versioni esatte è ancora stata su un lettore vero.**

| | v1.01 | v1.00 |
|---|---|---|
| Cos'è | L'ultima: più funzioni e molte correzioni | La versione che ho usato sul mio lettore, più un'ultima correzione per le scritture sulla chiavetta |
| Provata su un lettore vero | **Mai.** Solo in simulazione. Una versione di prova con una parte delle sue modifiche ha girato sul mio lettore il 26 dicembre | La versione appena prima sì. L'ultima correzione solo in simulazione |
| Difetti noti | [Problemi noti](known-issues.md) | [Se usi la v1.00](known-issues.md#se-usi-la-v100) |

Puoi cambiare versione anche dopo, da USB. Carica sempre tutte e due le parti, scheda e lettore, della stessa versione. Il ritorno dalla v1.01 alla v1.00 è stato fatto solo in simulazione.

## Cosa è stato provato e cosa no

| Passo | Stato |
|---|---|
| Creazione dei file col Patcher | Provata in un browser basato su Chromium con tutte e due le versioni: i due file sono identici, byte per byte, a quelli preparati da me |
| Installazione da CD | Riuscita su un lettore vero con un disco fatto da una versione precedente. **I dischi della v1.01 e della v1.00 non sono ancora stati provati** |
| Caricamento della scheda RP2350 | Provato con molte versioni precedenti, fino a quella appena prima della v1.00. **Il file della v1.01 non è mai stato su un lettore vero.** Quello della v1.00 aggiunge la [correzione per la chiavetta](known-issues.md#da-leggere-per-primo-le-scritture-sulla-chiavetta) e nemmeno lui ci è ancora stato |
| Aggiornamento da USB | Provato con versioni precedenti. A volte il lettore non si riavviava da solo, vedi [sotto](#se-qualcosa-va-storto). L'aggiornamento dalla v1.00 alla v1.01 è stato fatto solo in simulazione |
| Collegamento versione A (alimentazione esterna) | Provato |
| Collegamento versione B (alimentazione dall'interno) | **Mai provato**, ricavato dallo schema |
| Ritorno al firmware originale | **Non provato passo per passo** |

La modifica parte dal firmware Pioneer 1.40 del CDJ-200. Non installarla su nessun altro modello.

## Cosa serve

- Un CDJ-200 funzionante, che legga bene i CD
- Una scheda Waveshare RP2350-USB-A e un cavetto JST PH a 4 poli, passo 2,0 mm
- Un alimentatore USB da 5 V e un cavo USB-C che porti anche i dati
- Un **CD-R** vuoto e un computer con masterizzatore
- Una chiavetta USB, meglio se FAT32, esportata da rekordbox o con cartelle di musica
- Cacciavite, saldatore (per la scheda, non per il lettore), tester

L'elenco completo, coi nomi dei connettori e i disegni, è in [hardware](hardware.md).

Dalla release scarica:

| File | Per |
|---|---|
| `CDJ-200U_Patcher.html` | Creare i file da installare, di qualsiasi versione |
| `CDJ-200_original_1.40_restore.iso` | Il firmware originale Pioneer 1.40, da dare al Patcher. Conservalo: serve anche per tornare indietro |

Se hai già il tuo `CDJ_200.HEX` 1.40 di Pioneer, va bene anche quello.

## Crea i tuoi file

La release non contiene file già pronti da installare. Contiene la patch, dentro uno strumento che la unisce al firmware originale sul tuo computer. Non serve internet e il file non viene inviato da nessuna parte.

1. Apri `CDJ-200U_Patcher.html` con un doppio clic: si apre nel browser. La pagina è in inglese, italiano, portoghese e russo. Nella tendina è già scelta la v1.01: se preferisci la v1.00, sceglila lì.
2. Trascina `CDJ-200_original_1.40_restore.iso` nel riquadro. Non serve estrarre niente.
3. Leggi le avvertenze e accettale.
4. Salva i due file:

| File creato | Per |
|---|---|
| `CDJ-200U_v1.01_CD-update.iso` | Il CD |
| `CDJ-200U_v1.01_RP2350.uf2` | La scheda. Contiene anche il firmware del lettore, per gli aggiornamenti successivi |

Se scegli la v1.00, nei nomi c'è scritto `v1.00`.

Lo strumento controlla sia il file che gli dai sia quelli che crea. Se cambia anche un solo byte ti dice cosa non va e non ti fa salvare niente.

Usa sempre due file della **stessa versione**.

## 1. Carica la scheda

1. Tieni premuto il tasto **BOOTSEL** della scheda e collega la sua USB-C al computer.
2. Rilascia il tasto. Compare un disco chiamato `RP2350`.
3. Copia il file `.uf2` su quel disco. La scheda si riavvia da sola e il disco sparisce.
4. Scollega la scheda.

Così la scheda non si può rovinare: BOOTSEL funziona sempre, quindi puoi ricominciare quando vuoi.

## 2. Collega la scheda al lettore

1. **Stacca il lettore dalla rete.** Aspetta qualche minuto, così i condensatori si scaricano. Prima di maneggiare le schede tocca un metallo collegato a terra, e tienile per i bordi: l'elettricità statica può rovinarle.
2. Aprilo e trova **CN106** sulla scheda MAIN.
3. Salda tre fili alla scheda e innesta il connettore in CN106, seguendo [hardware](hardware.md#il-collegamento-cn106). In breve: piedino 1 a GP1, piedino 2 a GP0, piedino 4 a GND. **Il piedino 3 non va collegato.**
4. Controlla col tester che nessun filo tocchi quello accanto.
5. Fai passare il cavo lontano dalla meccanica del CD, dal trasformatore e dalla parte collegata alla rete.
6. **Richiudi il lettore prima di riattaccarlo alla rete.**

## 3. Installa da CD (solo la prima volta)

![Prima installazione da CD](../img/steps-first-install-cd-it.svg)

1. Masterizza la ISO sul CD-R **come immagine disco**. Se aprendo il disco finito vedi un file `.iso`, è stato masterizzato nel modo sbagliato. Devi vedere `CDJ_200.HEX`.
2. Alimenta la scheda dalla sua USB-C. Non inserire ancora la chiavetta.
3. A lettore spento, tieni premuti **TEXT MODE + WAH** e accendilo.
4. Sul display compare `DOWNLOAD`. Rilascia i tasti e inserisci il CD.
5. **Aspetta, e non toccare l'alimentazione.** Alla fine il display mostra `COMPLETE` e il CD esce.
6. Spegni e riaccendi il lettore.

Se compare `ERROR` il disco esce: spegni e ricomincia dal punto 3. Se si ripete, masterizza un altro CD-R.

## 4. Prova

1. Inserisci un normale CD audio e controlla che suoni.
2. Spegni e riaccendi il lettore, senza CD dentro.
3. Inserisci la chiavetta nella USB-A della scheda.
4. Tieni premuto **TEXT MODE** per 1 secondo. Il display mostra `USB MODE`, poi si apre la ricerca dei brani.
5. Scegli un brano con la jog o con TRACK SEARCH, caricalo con **CUE**. Se non parte da solo è acceso AUTO CUE: premi **PLAY/PAUSE**.

La luce della scheda è spenta in modo CD e blu in modo USB quando la chiavetta è pronta. Da qui in poi vai alla [guida all'uso](user-guide.md).

## Aggiornamenti successivi, da USB

![Aggiornamento da USB](../img/steps-update-usb-it.svg)

Il CD non serve. Le parti da aggiornare sono due, sempre insieme: la scheda e il lettore. Si passa così anche dalla v1.00 alla v1.01.

**La scheda**

1. Apri il Patcher che hai già, con la connessione attiva: la versione nuova compare nella tendina. Crea il nuovo `.uf2`. Il Patcher della v1.00, `CDJ-200U_v1.00_Patcher.html`, non può farlo: scarica una volta quello nuovo. Metti il lettore in modo CD, poi caricalo con BOOTSEL come al passo 1. Se la scheda è alimentata dall'interno del lettore (versione B), prima leggi l'avviso sulla USB-C in [hardware](hardware.md). Poi ricollega la scheda al suo alimentatore: per la parte seguente deve essere accesa.

**Il lettore**

1. Se nella radice della chiavetta c'è un vecchio `CDJ_200.HEX`, **cancellalo**: verrebbe usato al posto della versione contenuta nella scheda.
2. Spegni il lettore e vai subito al passo dopo. L'aggiornamento deve partire dall'accensione, prima che il lettore abbia suonato qualcosa.
3. Tieni premuti **TEXT MODE + JET** *prima* di accenderlo, e continua a tenerli per almeno 2 secondi.
4. Il display mostra `PLAY=START`. Premi **PLAY/PAUSE** entro 30 secondi. Qualunque altro tasto annulla (`CANCELLED`).
5. Il display mostra `UPDATING`. **Non togliere corrente e non togliere la chiavetta.** Dalla v1.01, se la chiavetta viene tolta mentre l'aggiornamento viene letto da lì, la scheda ricomincia dalla propria copia, ma questo è stato controllato solo in simulazione. Di solito ci vuole circa un minuto; la sola cancellazione può arrivare a due.
6. Il lettore e la scheda si riavviano. Nelle versioni precedenti il lettore non sempre lo faceva da solo; la v1.01 lo corregge in simulazione. Se il display resta spento non spegnere subito: leggi [qui](#se-qualcosa-va-storto).

> [!IMPORTANT]
> I tasti sono diversi apposta. **TEXT MODE + JET** è l'aggiornamento da USB. **TEXT MODE + WAH** è l'aggiornamento da CD di Pioneer.

| Display | Significato |
|---|---|
| `PLAY=START` | Pronto ad aggiornare: premi PLAY/PAUSE |
| `PLAY=ORIG` | Il `CDJ_200.HEX` sulla chiavetta è un firmware originale, senza CDJ-200U |
| `UPDATING` | Sta scrivendo: non toccare niente |
| `UPDATE OK` | Finito. Può non comparire, perché la scheda si riavvia subito |
| `UPD ERROR` | Non completato: vedi sotto |
| `CANCELLED` | Annullato, non è stato scritto niente |
| `NO FILE` / `FILE ERROR` | Il file manca o non è valido |

## Tornare all'originale

**L'hardware (versione A).** Stacca il lettore dalla rete, aprilo, stacca il cavetto da CN106, richiudi. Non è stato cambiato altro.

**Il firmware.** Nella release c'è `CDJ-200_original_1.40_restore.iso`, un'immagine disco col file originale Pioneer 1.40, `CDJ_200.HEX`, non modificato. Usala così com'è, **senza** passarla dal Patcher. Poi, a scelta:

- masterizza l'immagine su un CD-R e ripeti il [passo 3](#3-installa-da-cd-solo-la-prima-volta), oppure
- copia il `CDJ_200.HEX` che contiene nella radice della chiavetta e segui l'aggiornamento da USB. Il display mostra `PLAY=ORIG`.

Nessuna delle due strade è ancora stata provata passo per passo su un lettore vero. La prima è la procedura di Pioneer.

Questo file appartiene a Pioneer e non è coperto dalle licenze del progetto: vedi [NOTICE](../../NOTICE).

## Se qualcosa va storto

**Il Patcher rifiuta il file**: leggi il messaggio, dice cosa non va. Il file più sicuro è `CDJ-200_original_1.40_restore.iso`, dalla release. Una ISO o un uf2 già modificati non vanno bene.

**Il Patcher non si apre, o i pulsanti non fanno niente**: scarica di nuovo la pagina e aprila con un browser aggiornato (Chrome, Edge, Firefox o Safari).

L'aggiornamento scrive una metà della memoria di programma del lettore. Il firmware di fabbrica sta nell'altra metà e non viene mai toccato, e quello nuovo viene segnato come valido solo alla fine. Se la scrittura si interrompe, il lettore dovrebbe partire col firmware di fabbrica. Questo è stato controllato nel codice e in simulazione. Nell'unico aggiornamento vero non riuscito il lettore si accendeva ancora, senza CDJ-200U, ed è stato recuperato dal CD.

**Il display resta spento dopo un aggiornamento**

1. Non spegnere subito: potrebbe stare ancora scrivendo. Di solito ci vuole circa un minuto. Aspettane almeno cinque da quando hai premuto PLAY.
2. Spegni il lettore, aspetta qualche secondo, riaccendilo. Se è ancora spento, riprova una volta.
3. Se non torna, installa di nuovo dal CD (passo 3).

**Il lettore non parte, o si comporta in modo strano**: installa di nuovo dal CD. TEXT MODE + WAH non ha bisogno della scheda.

**`DOWNLOAD` non compare**: premi i due tasti prima di accendere il lettore, e continua a tenerli.

**Il CD non viene accettato**: controlla che `CDJ_200.HEX` sia nella radice del disco, e prova un altro CD-R.

**`NO USB` con la chiavetta inserita**

- Controlla che la scheda sia alimentata e che la sua luce non sia rossa.
- Prova un'altra chiavetta, FAT32.
- `USB ERROR` vuol dire che la chiavetta c'è, ma non si legge o non contiene musica supportata.

**Tenendo TEXT MODE non succede niente**: scheda e lettore non si parlano. Stacca dalla rete, apri il lettore e controlla che il piedino 1 vada a GP1, il 2 a GP0 e il 4 a GND.

**Ancora bloccato?** Apri una segnalazione: scrivi a che passo sei, con quale versione, cosa mostra il display e quali file hai usato.
