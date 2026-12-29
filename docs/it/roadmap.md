# Roadmap

*[English](../en/roadmap.md)*

Cosa resta da confermare, e cosa potrebbe arrivare dopo. Niente date e niente promesse: una cosa è finita quando funziona su un lettore vero.

## Da confermare su un lettore vero

La [v1.01](../../CHANGELOG.it.md) è uscita, ma è stata provata **solo in simulazione**. Il primo banco di prova sarà il mio lettore, se il tuo non arriva prima. Queste sono le cose da controllare, dalle più importanti.

**Difetti visti sul mio lettore con una versione di prova, corretti nella v1.01**

- Caricamento con AUTO CUE acceso: il brano giusto, sempre, e mai bloccato
- CUE premuto molte volte di seguito su un hot cue: nessun silenzio, e ritorno esatto al brano
- Nessun blocco dopo un SEARCH lungo, coi tasti o con la jog

**Difetti visti prima, corretti nella v1.01**

- La scheda si riprende se la chiavetta viene tolta mentre la sta leggendo
- Il lettore si riavvia da solo dopo un aggiornamento, anche se prima ha suonato
- Nessun breve silenzio mentre tieni CUE su un hot cue
- Le scritture sulla chiavetta. Questa correzione c'è anche nella v1.00

**Funzioni nuove**

- Lettere cirilliche: si leggono bene sul display vero?
- VINYL all'indietro dentro i loop, e luci della jog che girano al contrario
- PLAY ricordato mentre un brano si carica
- Durata e posizioni esatte per gli MP3 a bit rate variabile
- Modo MIDI con un computer vero
- La schermata delle versioni

**Installazione**

- Il disco per la prima installazione, fatto coi file di una release
- L'aggiornamento dalla v1.00 alla v1.01
- Il ritorno al firmware originale, passo per passo

La simulazione non sente l'audio e non ha una chiavetta vera, quindi va riprovato anche l'ascolto: partenza da freddo senza CD dentro, ascolti lunghi, tempo a +16%, passaggio tra CD e USB.

I limiti rimasti sono nei [problemi noti](known-issues.md).

## Dopo, idee

Nessuna di queste è iniziata, se non è scritto.

- **Lettori collegati**: fino a quattro CDJ-200U che condividono una chiavetta. Bisogna verificare se il collegamento è abbastanza veloce.
- **CDJ-800MK2.** Lo stesso approccio e lo stesso hardware dovrebbero valere anche lì: [cosa si sa finora](how-it-works.md#altri-lettori-il-cdj-800mk2). Il suo firmware è stato studiato, ma non c'è nessuna modifica pronta.
- **Forma d'onda sul display.** Una prima versione esiste, ma è spenta. Il display è molto piccolo.
- **Una custodia finita.** I modelli 3D sono ancora in lavorazione.
- **Alimentazione dall'interno del lettore**, misurata e provata sull'hardware: oggi è solo sulla carta.
- **Una prova vera di tutti i file system e i formati**, su più chiavette.

## Come puoi aiutare

- Provalo, e [raccontami com'è andata](https://github.com/ilCasanova/CDJ-200U/issues), anche se ha funzionato tutto. Scrivi quale versione hai usato.
- Prova quello che io non ho provato: tutto l'elenco qui sopra, MIDI, exFAT, NTFS, HFS+, file a 48 e 88,2 kHz.
- Condividi la tua custodia o la tua soluzione di montaggio.
