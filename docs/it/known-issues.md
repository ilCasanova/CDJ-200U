# Problemi noti della v1.00

*[English](../en/known-issues.md)*

Qui trovi quello che nella v1.00 non va o ha dei limiti, e cosa puoi fare. Per ogni voce c'è scritto come è stata trovata:

- **Visto**: è successo su un lettore vero.
- **Visto, versione successiva**: è successo su una versione di prova fatta dopo la v1.00.
- **Simulato**, **letto nel codice**, **calcolato**: non visto su un lettore vero, dove può essere più raro o diverso.

Quello che si sta correggendo è nella [roadmap](roadmap.md).

## Da leggere per primo: le scritture sulla chiavetta

> [!CAUTION]
> **Usa una copia della chiavetta, e tieni sempre un backup della musica e della libreria rekordbox.**

La scheda scrive sulla chiavetta una cosa sola: l'elenco dei brani suonati, in `PIONEER/CDJ200/HISTORY`. Dopo un brano ascoltato per almeno 30 secondi, scrive quando il lettore è in pausa da circa 30 secondi, **oppure circa 30 secondi dopo che sei tornato al CD, anche mentre il CD suona**.

**Un difetto trovato e corretto prima della v1.00.** Se in quel momento la chiavetta perdeva una risposta, la scheda poteva riscrivere dati sbagliati. **Visto** una volta, su una versione di prova: si è rovinato l'inizio della cartella `HISTORY`, e i brani erano ancora tutti in elenco. Ora ogni risposta deve corrispondere alla sua richiesta. Se non corrisponde, la scheda scollega e ricollega la chiavetta invece di fidarsi dei dati. La correzione è stata provata in **simulazione**, non ancora su un lettore vero.

- **Non sfilare la chiavetta in modo CD**: potrebbe esserci una scrittura in corso, e una scrittura interrotta può rovinare qualunque chiavetta. Torna in modo USB e tieni EJECT.
- **Per evitare la scrittura**: tieni EJECT per 1,5 secondi in modo USB, prima che passino 30 secondi di pausa e prima di tornare al CD. L'elenco si perde e non viene scritto niente.
- Se il computer segnala errori sulla chiavetta, copia quello che ti serve, formattala e rifai l'esportazione.
- Le chiavette NTFS e HFS+ per la scheda sono in sola lettura, quindi lì non scrive mai.

## Riproduzione e cue

| Problema | Trovato | Cosa fare |
|---|---|---|
| **CUE premuto molte volte di seguito** su un hot cue mentre il brano suona: brevi silenzi (circa 0,1-0,6 s) o ritorno al brano un po' spostato | Visto e simulato | Lascia un attimo tra un lancio e l'altro |
| CUE **tenuto** su un hot cue: può esserci un breve silenzio (circa 0,1 s) dopo circa mezzo secondo, con file FLAC pesanti | Visto | Per saltare a quel punto e restarci usa PLAY/PAUSE |
| CUE toccato per meno di circa 0,2 s su un hot cue: un frammento del cue può sentirsi nel brano circa 3 s dopo | Simulato | Tieni CUE un po' di più |
| CUE **tenuto oltre circa 20 s** su un hot cue: il ritorno può essere sbagliato, o il brano può non ripartire | Simulato | Premi PLAY/PAUSE, o ricarica il brano |
| PLAY premuto subito dopo CUE a lettore fermo può essere ignorato fino a circa 2 s. Lo fa anche il firmware originale | Simulato | Premi di nuovo PLAY |
| PLAY premuto **mentre un brano si carica** con AUTO CUE acceso viene ignorato. Lo fa anche il firmware originale | Simulato | Aspetta che il brano sia pronto |
| Caricamento con AUTO CUE acceso: il brano può restare bloccato, o può caricarsi quello sbagliato. Visto su una versione di prova successiva; sulla v1.00 è ancora da verificare | Visto, versione successiva | Ricarica il brano. Se il lettore non reagisce, spegnilo e riaccendilo |
| Dopo un **SEARCH lungo**, soprattutto con la jog, il lettore può bloccarsi alla ripresa. Visto su una versione di prova successiva; in simulazione la v1.00 ha lo stesso difetto | Visto, versione successiva | Spegni e riaccendi. Fai ricerche più corte, o usa TRACK SEARCH |
| PLAY/PAUSE può non mettere in pausa entro circa 0,3 s da un hot cue, o dentro un loop molto corto | Simulato | Premilo di nuovo |
| Il primo lancio di un hot cue è più lento (circa 0,2-0,4 s) se il cue non è ancora pronto: file pesanti, tempo alto, brano appena caricato | Simulato | Aspetta qualche secondo dopo il caricamento |

## Buchi nell'audio

| Problema | Trovato | Cosa fare |
|---|---|---|
| Può esserci un breve buco poco dopo la partenza, soprattutto con file pesanti (FLAC 96 kHz/24 bit) e tempo alzato | Visto | Aspetta qualche secondo sul cue prima di premere PLAY |
| Un buco alla partenza dopo essere rientrati in USB una seconda volta | Visto | Durante il brano non si è ripetuto |
| WAV e AIFF a 96 kHz/24 bit sono al limite di quanto la scheda riesce a leggere da una chiavetta. A +16% non ce la fanno | Calcolato | Convertili in FLAC, o a 44,1 kHz |
| Di rado, `READ ERROR` passando tra FLAC fatti con encoder diversi, a scheda appena accesa | Simulato | Ricarica il brano, o riavvia la scheda |
| File non a 44,1 kHz: minimo errore di livello per un istante dopo un salto. Il passaggio tra due brani con frequenze diverse può tagliare qualche centesimo di secondo | Simulato | Di solito non si sente |

## Safe buffer (chiavetta tolta)

| Problema | Trovato | Cosa fare |
|---|---|---|
| La riserva cresce piano dopo un salto o una ripresa, mentre si preparano gli hot cue. Se togli la chiavetta in quel momento, `BUFFER` può partire da 1 o 2 secondi | Visto | Dopo un ascolto lungo arriva a circa 16-17 s |
| Se la chiavetta viene tolta mentre il lettore la sta leggendo, la scheda può smettere di rispondere: niente `BUFFER`, e non rivede più la chiavetta. Lo stesso difetto è nel codice della v1.00, visto su una versione di prova successiva | Visto, versione successiva | Stacca e riattacca l'alimentazione della scheda |

## Formati e nomi

| Problema | Trovato | Cosa fare |
|---|---|---|
| **Cirillico, greco, lingue asiatiche e altri alfabeti** compaiono come `?`. Le lettere latine accentate perdono l'accento | Visto | Il cirillico è in lavorazione per la v1.01 |
| Percorsi rekordbox molto lunghi (oltre 159 byte; le lettere cirilliche contano doppio) perdono cue e griglia, o non si aprono dalla playlist | Letto nel codice | Usa nomi di cartelle e file più corti |
| **MP3 a bit rate variabile**: appena caricati, durata, SEARCH e hot cue possono essere un po' spostati, finché il file non è stato esaminato | Visto e simulato | Aspetta qualche secondo, o usa bit rate costante o FLAC |
| Il SEARCH va a passi fino a circa 0,4 s su alcuni FLAC | Simulato | |
| I file AIFF e le chiavette FAT16, exFAT, NTFS e HFS+ dovrebbero funzionare, ma sono ancora da provare su un lettore vero. FAT32 è la scelta sicura | | |

## VINYL

- **La jog girata all'indietro dentro un loop è muta.** In pausa dentro un loop è muta nei due versi. Fuori dai loop funziona.
- Le luci della jog non girano al contrario quando giri la jog all'indietro.
- La jog del CDJ-200 non sente il tocco. Il lettore reagisce al *movimento*, quindi appoggiare la mano non ferma la musica.

## Aggiornamento

| Problema | Trovato | Cosa fare |
|---|---|---|
| Dopo un aggiornamento **il lettore può non riavviarsi da solo**: il display resta spento | Visto due volte | Aggiorna un lettore appena acceso, che non abbia ancora suonato niente. Se resta spento, segui [questi passi](install.md#se-qualcosa-va-storto) |
| Se il lettore legge l'aggiornamento dalla chiavetta e tu la togli, riparte col firmware di fabbrica | Simulato | Non toccare la chiavetta. Se succede, installa di nuovo dal CD |
| `UPDATE OK` può non comparire, perché la scheda si riavvia subito | Letto nel codice | È normale: controlla che il modo USB funzioni |

## Mai provato su un lettore vero

- **Il MIDI**, in tutte le sue parti.
- **L'alimentazione dall'interno del lettore** (versione B in [hardware](hardware.md)).
- **Il disco della v1.00 per la prima installazione.** La stessa procedura è stata usata con successo con un disco fatto da una versione precedente.
- **Il ritorno al firmware originale**, passo per passo.
- File AIFF, file a 48 e 88,2 kHz, FAT16, exFAT, NTFS e HFS+: dovrebbero funzionare, ma sono ancora da provare. Sono confermati FLAC 96 kHz, WAV 44,1 kHz/16 bit e MP3.

## Scelte e limiti voluti

- Una cartella o una playlist mostra al massimo 99 tracce, come un CD. Le cartelle più grandi vengono divise in parti; le playlist si fermano a 99.
- I cue, fino a 16 per pagina, arrivano da rekordbox. Dal lettore non si possono salvare.
- Niente M4A/AAC e niente OGG.
- L'audio esce sempre a 44,1 kHz/16 bit, perché è così che lavora il lettore.

Hai trovato altro? Apri una segnalazione col modello pronto. Scrivi se il lettore era appena acceso: spesso conta.
