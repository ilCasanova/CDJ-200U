# Domande frequenti

*[English](../en/faq.md)*

**I CD funzionano ancora?**
Sì. In modo CD è il lettore di sempre. Si cambia tenendo premuto TEXT MODE per 1 secondo.

**Quale versione installo?**
La v1.01 ha più funzioni e corregge molti difetti, ma è stata provata solo in simulazione. La v1.00 è più vicina a quella che ha girato sul mio lettore, con [più difetti noti](known-issues.md#se-usi-la-v100). Nemmeno i file esatti della v1.00 sono ancora stati su un lettore vero. Sono tutte e due nella tendina del Patcher: vedi [installazione](install.md#quale-versione).

**Devo saldare?**
Dentro il lettore no, se alimenti la scheda da fuori. Devi però collegare tre fili alla scheda RP2350. Vedi [hardware](hardware.md).

**Posso tornare all'originale?**
Sì, è pensato per questo: stacchi il cavetto e rimetti il firmware originale. Il file 1.40 di Pioneer è nella release. I passi non sono ancora stati provati uno per uno: vedi [installazione](install.md#tornare-alloriginale).

**Posso rendere inutilizzabile il lettore?**
Il rischio c'è, e te lo prendi tu. **NON MI ASSUMO ALCUNA RESPONSABILITÀ per danni causati al CDJ, a persone o cose per l'utilizzo di questi tool.** Leggi le [avvertenze](../../DISCLAIMER.it.md). Il firmware di fabbrica non viene mai sovrascritto, e per recuperare il lettore c'è l'aggiornamento da CD di Pioneer.

**Può rovinare la mia chiavetta?**
Non dovrebbe: la scheda scrive solo la cronologia. Un difetto che poteva danneggiare dei file è stato trovato su una versione di prova e corretto, ma la correzione è stata provata solo in simulazione. **Usa una copia e tieni un backup.** I dettagli sono nei [problemi noti](known-issues.md#da-leggere-per-primo-le-scritture-sulla-chiavetta).

**Quanto costa?**
I pezzi sono stati scelti per restare sotto i 20 euro, senza contare il lettore e gli attrezzi.

**Funziona su altri CDJ?**
No. Il firmware è solo per il CDJ-200. Non provarlo su altri modelli. Lo stesso approccio e la stessa scheda dovrebbero andare bene anche per il **CDJ-800MK2**, che è costruito sulla stessa piattaforma, ma servirebbe una modifica fatta apposta: [dettagli](how-it-works.md#altri-lettori-il-cdj-800mk2).

**Perché devo creare i file da solo?**
Perché il firmware del lettore è di Pioneer: qui pubblico solo la mia patch. Il [Patcher](install.md#crea-i-tuoi-file) la unisce all'originale in pochi secondi, sul tuo computer.

**Posso usare un'altra scheda RP2350?**
I file della release sono per la Waveshare RP2350-USB-A. Per un'altra scheda bisogna adattare il sorgente e compilarlo.

**Serve rekordbox?**
No, bastano delle cartelle con la musica. Con rekordbox hai anche playlist, hot cue, memory cue, loop salvati, beat grid e tonalità.

**Posso salvare gli hot cue dal lettore?**
No. Si preparano in rekordbox.

**Che chiavetta uso?**
FAT32, con una buona velocità di lettura. Se i brani hanno dei buchi, prova prima un'altra chiavetta.

**Suona peggio di un CD?**
I file a 44,1 kHz/16 bit arrivano al lettore senza modifiche, e la compressione usata tra la scheda e il lettore non perde nulla. Da lì in poi la strada è la stessa del CD.

**Posso suonare file a 96 kHz?**
FLAC sì, confermato. WAV e AIFF a 96 kHz/24 bit sono al limite. Tutto esce a 44,1 kHz/16 bit.

**Perché nel titolo vedo dei punti interrogativi?**
Il display mostra le lettere latine e, dalla v1.01, quelle cirilliche. Gli altri alfabeti appaiono come `?`. La v1.00 mostra solo lettere latine. Il cirillico è stato provato solo in simulazione.

**Posso usarlo in serata?**
È un progetto sperimentale. Prima provalo a lungo a casa, e tieni sempre un secondo modo per far suonare la musica.

**Posso mettere la scheda dentro il lettore?**
Sì, con un foro per la USB-A dove preferisci. Puoi anche alimentarla dall'interno, ma quella parte è stata solo ricavata dallo schema, mai provata. Vedi [hardware](hardware.md).

**È un prodotto ufficiale Pioneer?**
No. È un progetto indipendente, senza legami con Pioneer, Pioneer DJ o AlphaTheta.

**Posso usarlo in un mio progetto?**
Sì. Cita Andrea Casanova come creatore originale: vedi [LICENSE](../../LICENSE) e [NOTICE](../../NOTICE).

**Per cosa sta la U?**
USB, Unlocked, Ultimate, oppure *"Uat"ever you want*: quello che vuoi tu.
