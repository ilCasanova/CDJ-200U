# Problemi noti della v1.01

*[English](../en/known-issues.md)*

> [!WARNING]
> **La v1.01 non è mai stata su un lettore vero.** Tutto quello che ha di nuovo, funzioni e correzioni, è stato controllato solo in simulazione. La simulazione fa girare il firmware del lettore su un computer: non produce suono, e non ha una chiavetta, una jog o una linea seriale vere. Quello che resta da confermare è nella [roadmap](roadmap.md#da-confermare-su-un-lettore-vero).
>
> **La v1.00 si può ancora scaricare**, e si sceglie nella tendina del Patcher. È la versione che ho usato sul mio lettore, più un'ultima correzione. Nemmeno i suoi file esatti sono ancora stati su un lettore vero. I suoi difetti sono [in fondo a questa pagina](#se-usi-la-v100).

Qui trovi quello che nella v1.01 non va o ha dei limiti, e cosa puoi fare. Per ogni voce c'è scritto come è stata trovata:

- **Visto**: è successo su un lettore vero, con la v1.00 o con una versione di prova.
- **Simulato**, **letto nel codice**, **calcolato**: non visto su un lettore vero, dove può essere più raro o diverso.

Il 26 dicembre una versione di prova a metà strada tra la v1.00 e la v1.01 ha girato sul mio lettore. La riproduzione da freddo, le ricerche normali e la riserva di un brano fermo sul cue andavano bene. Sono usciti anche tre difetti: il caricamento con AUTO CUE, un lungo silenzio dopo molti CUE di seguito e un blocco dopo un SEARCH lungo. La v1.01 li corregge tutti e tre, per ora solo in simulazione.

## Da leggere per primo: le scritture sulla chiavetta

> [!CAUTION]
> **Usa una copia della chiavetta, e tieni sempre un backup della musica e della libreria rekordbox.**

La scheda scrive sulla chiavetta una cosa sola: l'elenco dei brani suonati, in `PIONEER/CDJ200/HISTORY`. Dopo un brano ascoltato per almeno 30 secondi, scrive quando il lettore è in pausa da circa 30 secondi, **oppure circa 30 secondi dopo che sei tornato al CD, anche mentre il CD suona**.

**Un difetto trovato e corretto prima della v1.00.** Se in quel momento la chiavetta perdeva una risposta, la scheda poteva riscrivere dati sbagliati. **Visto** una volta, su una versione di prova: si è rovinato l'inizio della cartella `HISTORY`, e i brani erano ancora tutti in elenco. Ora ogni risposta deve corrispondere alla sua richiesta. Se non corrisponde, la scheda scollega e ricollega la chiavetta invece di fidarsi dei dati. La correzione c'è sia nella v1.00 sia nella v1.01. È stata provata in **simulazione** e non è ancora confermata su un lettore vero.

- **Non sfilare la chiavetta in modo CD**: potrebbe esserci una scrittura in corso, e una scrittura interrotta può rovinare qualunque chiavetta. Torna in modo USB e tieni EJECT.
- **Per evitare la scrittura**: tieni EJECT per 1,5 secondi in modo USB, prima che passino 30 secondi di pausa e prima di tornare al CD. L'elenco si perde e non viene scritto niente.
- Se il computer segnala errori sulla chiavetta, copia quello che ti serve, formattala e rifai l'esportazione.
- Le chiavette NTFS e HFS+ per la scheda sono in sola lettura, quindi lì non scrive mai.

## Riproduzione e cue

| Problema | Trovato | Cosa fare |
|---|---|---|
| CUE premuto molte volte di seguito su un hot cue con la riserva quasi vuota: al rilascio il brano può fermarsi per circa 0,1-0,4 s, e fino a 0,1 s può sentirsi due volte | Simulato | Dopo il caricamento lascia suonare il brano per qualche secondo |
| CUE **tenuto per più di circa 24 s** su un hot cue: il ritorno esatto al brano è stato controllato solo fino a lì | Simulato | Per restare su quel punto usa PLAY/PAUSE |
| **TRACK SEARCH toccato subito dopo CUE**: se tieni CUE su un hot cue e tocchi TRACK SEARCH entro circa 0,4 s, il tocco va perso | Simulato | Premilo di nuovo, o tienilo un po' di più |
| Il primo lancio di un hot cue è più lento (circa 0,2-0,4 s) se il cue non è ancora pronto: file pesanti, tempo alto, brano appena caricato | Simulato | Aspetta qualche secondo dopo il caricamento |
| PLAY/PAUSE premuto entro circa 0,2 s da un hot cue: il lettore va in pausa, ma alla ripresa può esserci fino a 0,1 s di silenzio | Simulato | Di solito non è un problema |
| **In modo CD**, PLAY premuto mentre una traccia si carica con AUTO CUE acceso, o subito dopo CUE, può essere ignorato. È il comportamento originale e non è stato toccato. In modo USB PLAY viene ricordato | Simulato | Premi di nuovo PLAY |

## Buchi nell'audio

| Problema | Trovato | Cosa fare |
|---|---|---|
| Può esserci un breve buco poco dopo la partenza, soprattutto con file pesanti (FLAC 96 kHz/24 bit) e tempo alzato. La v1.01 manda l'audio un po' più in fretta, e in simulazione il buco non c'è più | Visto, versione precedente | Finché non è confermato, aspetta qualche secondo sul cue prima di premere PLAY |
| Un buco alla partenza dopo essere rientrati in USB una seconda volta. Non si sa se la v1.01 lo faccia ancora | Visto, versione precedente | Durante il brano non si è ripetuto |
| WAV e AIFF a 96 kHz/24 bit sono al limite di quanto la scheda riesce a leggere da una chiavetta. A +16% non ce la fanno. Può succedere anche con un FLAC che si comprime pochissimo, o con una chiavetta molto lenta. In questi casi anche molti CUE di seguito possono lasciare dei silenzi | Calcolato e simulato | Convertili in FLAC, o a 44,1 kHz. Usa una chiavetta più veloce |
| Se tra la scheda e il lettore si perdono circa nove o più pezzi di audio di seguito, mentre la riserva è sotto circa 0,3 s, la musica si ferma per circa 0,1 s | Simulato | Se lo senti spesso controlla il cavetto |
| Se la chiavetta non manda niente per diversi secondi mentre tieni CUE, c'è silenzio finché non risponde | Simulato | Prova un'altra chiavetta |

## Safe buffer (chiavetta tolta)

| Problema | Trovato | Cosa fare |
|---|---|---|
| La riserva è corta dopo un caricamento, un salto o una ripresa, e dopo ogni CUE su un hot cue. Se togli la chiavetta in quel momento, `BUFFER` può partire da 1 o 2 secondi | Visto e simulato | Dopo un ascolto lungo arriva a circa 16-17 s. Con AUTO CUE acceso si riempie anche mentre il brano aspetta sul cue |

## Formati e nomi

| Problema | Trovato | Cosa fare |
|---|---|---|
| **Le lettere cirilliche non si sono mai viste sul display vero.** Alcune potrebbero leggersi male, per esempio Ш, Щ, Й e Ы. Є, Ґ e Ў appaiono come E, Г e У | Simulato | Raccontami come si vedono |
| Nei tag vecchi che non dicono quale alfabeto usano, l'alfabeto viene indovinato. Qualcuno può uscire sbagliato, soprattutto quelli molto corti. Le codifiche KOI8-R e CP866 non vengono riconosciute | Simulato | Salva di nuovo i tag in Unicode |
| Greco, lingue asiatiche e altri alfabeti compaiono come `?`. Le lettere latine accentate perdono l'accento | Visto | |
| Un nome di file più lungo di 127 lettere cirilliche non si legge | Letto nel codice | Usa un nome più corto |
| **MP3 a bit rate variabile**, lunghi e appena caricati: un hot cue aspetta che la scheda abbia esaminato il file fino a quel punto. Se il brano suona, intanto continua. Se il lettore è fermo, resta muto. Coi brani oltre i cinque minuti possono volerci da 5 a 20 s. In quel tempo il SEARCH può ancora cadere un po' spostato | Simulato | Aspetta qualche secondo, o usa bit rate costante o FLAC |
| I file AIFF e le chiavette FAT16, exFAT, NTFS e HFS+ dovrebbero funzionare, ma sono ancora da provare su un lettore vero. FAT32 è la scelta sicura | | |

## VINYL

- **La jog girata all'indietro dentro un loop** ora ha il suono, in simulazione, nei loop fino a circa 10 secondi. In quelli più lunghi il suono si ferma quando arrivi all'inizio del loop. Oltre i 15 secondi all'indietro è muta.
- **In pausa dentro un loop** la jog è muta nei due versi.
- La jog del CDJ-200 non sente il tocco. Il lettore reagisce al *movimento*, quindi appoggiare la mano non ferma la musica.

## Aggiornamento

| Problema | Trovato | Cosa fare |
|---|---|---|
| Dopo un aggiornamento **il lettore può non riavviarsi da solo**: il display resta spento. La v1.01 corregge la causa trovata, in simulazione | Visto due volte, versioni precedenti | Finché non è confermato, aggiorna un lettore appena acceso, che non abbia ancora suonato niente. Se resta spento, segui [questi passi](install.md#se-qualcosa-va-storto) |
| `UPDATE OK` può non comparire, perché la scheda si riavvia subito | Letto nel codice | È normale: controlla che il modo USB funzioni |

## Mai provato su un lettore vero

- **Tutta la v1.01**: il file della scheda, il disco per la prima installazione e l'aggiornamento dalla v1.00.
- **I file esatti della v1.00**: sul mio lettore ho usato la versione appena prima. In più hanno la correzione per le scritture sulla chiavetta.
- **Il MIDI**, in tutte le sue parti, e la **schermata delle versioni**.
- **L'alimentazione dall'interno del lettore** (versione B in [hardware](hardware.md)).
- **Il ritorno al firmware originale**, passo per passo.
- File AIFF, file a 48 e 88,2 kHz, FAT16, exFAT, NTFS e HFS+: dovrebbero funzionare, ma sono ancora da provare. FLAC 96 kHz, WAV 44,1 kHz/16 bit e MP3 sono confermati con versioni precedenti.

La prima installazione da CD è riuscita con un disco fatto da una versione precedente.

## Scelte e limiti voluti

- Una cartella o una playlist mostra al massimo 99 tracce, come un CD. Le cartelle più grandi vengono divise in parti; le playlist si fermano a 99.
- I cue, fino a 16 per pagina, arrivano da rekordbox. Dal lettore non si possono salvare.
- Niente M4A/AAC e niente OGG.
- L'audio esce sempre a 44,1 kHz/16 bit, perché è così che lavora il lettore.
- Il MIDI funziona solo in modo CD, e lo slider del tempo non viene mandato.

## Se usi la v1.00

La v1.00 ha i limiti scritti qui sopra, a parte quelli che riguardano cose nuove, e in più i difetti di questa tabella. La v1.01 li corregge, **per ora solo in simulazione**. Se ne vedi uno anche nella v1.01, dimmelo.

"Visto, versione successiva" vuol dire che è successo su una versione di prova fatta dopo la v1.00.

| Problema nella v1.00 | Trovato | Cosa fare |
|---|---|---|
| **CUE premuto molte volte di seguito** su un hot cue mentre il brano suona: brevi silenzi (circa 0,1-0,6 s) o ritorno al brano un po' spostato. Su una versione di prova successiva il silenzio è durato 10 s o più | Visto e simulato | Lascia un attimo tra un lancio e l'altro |
| CUE **tenuto** su un hot cue: può esserci un breve silenzio (circa 0,1 s) dopo circa mezzo secondo, con file FLAC pesanti | Visto | Per saltare a quel punto e restarci usa PLAY/PAUSE |
| CUE toccato per meno di circa 0,2 s su un hot cue: un frammento del cue può sentirsi nel brano circa 3 s dopo | Simulato | Tieni CUE un po' di più |
| CUE **tenuto oltre circa 20 s** su un hot cue: il ritorno può essere sbagliato, o il brano può non ripartire | Simulato | Premi PLAY/PAUSE, o ricarica il brano |
| PLAY premuto subito dopo CUE a lettore fermo può essere ignorato fino a circa 2 s | Simulato | Premi di nuovo PLAY |
| PLAY premuto **mentre un brano si carica** con AUTO CUE acceso viene ignorato | Simulato | Aspetta che il brano sia pronto |
| Caricamento con AUTO CUE acceso: il brano può restare bloccato, o può caricarsi quello sbagliato | Visto, versione successiva | Ricarica il brano. Se il lettore non reagisce, spegnilo e riaccendilo |
| Dopo un **SEARCH lungo**, soprattutto con la jog, il lettore può bloccarsi alla ripresa. In simulazione la v1.00 ha lo stesso difetto | Visto, versione successiva | Spegni e riaccendi. Fai ricerche più corte, o usa TRACK SEARCH |
| PLAY/PAUSE può non mettere in pausa entro circa 0,3 s da un hot cue, o dentro un loop molto corto | Simulato | Premilo di nuovo |
| Dopo una pausa dentro il loop di un hot cue, il loop vecchio può tornare quando metti un nuovo punto cue o premi EXIT | Simulato | Ricarica il brano |
| Di rado, `READ ERROR` passando tra FLAC fatti con encoder diversi, a scheda appena accesa | Simulato | Ricarica il brano, o riavvia la scheda |
| File non a 44,1 kHz: minimo errore di livello per un istante dopo un salto. Il passaggio tra due brani con frequenze diverse può tagliare qualche centesimo di secondo | Simulato | Di solito non si sente |
| Se la chiavetta viene tolta mentre il lettore la sta leggendo, la scheda può smettere di rispondere: niente `BUFFER`, e non rivede più la chiavetta. Lo stesso difetto è nel codice della v1.00 | Visto, versione successiva | Stacca e riattacca l'alimentazione della scheda |
| Il **cirillico** compare come `?` | Visto | |
| Percorsi rekordbox molto lunghi (oltre 159 byte; le lettere cirilliche contano doppio) perdono cue e griglia, o non si aprono dalla playlist | Letto nel codice | Usa nomi di cartelle e file più corti |
| **MP3 a bit rate variabile**: appena caricati, durata, SEARCH e hot cue possono essere un po' spostati, finché il file non è stato esaminato | Visto e simulato | Aspetta qualche secondo, o usa bit rate costante o FLAC |
| Il SEARCH va a passi fino a circa 0,4 s su alcuni FLAC | Simulato | |
| VINYL: la jog girata all'indietro dentro un loop è muta, e le luci della jog non girano al contrario | Visto | |
| Se il lettore legge l'aggiornamento dalla chiavetta e tu la togli, riparte col firmware di fabbrica | Simulato | Non toccare la chiavetta. Se succede, installa di nuovo dal CD |

Hai trovato altro? Apri una segnalazione col modello pronto. Scrivi quale versione usi e se il lettore era appena acceso: spesso conta.
