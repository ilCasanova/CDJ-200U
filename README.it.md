<p align="center"><img src="docs/img/cdj200u-render.jpg" alt="CDJ-200 con l'anello blu della jog acceso e la scritta CDJ-200U sul display" width="100%"><br><sub>Render 3D fatto da zero per questo progetto</sub></p>

<h1 align="center">CDJ-200U</h1>
<p align="center"><b>Il tuo Pioneer CDJ-200, ora con la USB. E il CD funziona ancora.</b></p>
<p align="center"><a href="README.md">English</a> · <a href="docs/it/install.md">Installazione</a> · <a href="docs/it/user-guide.md">Guida all'uso</a> · <a href="docs/it/features.md">Funzioni</a> · <a href="docs/it/known-issues.md">Problemi noti</a> · <a href="CHANGELOG.it.md">Changelog</a></p>

> [!WARNING]
> **NON MI ASSUMO ALCUNA RESPONSABILITÀ per danni causati al CDJ, a persone o cose per l'utilizzo di questi tool.** Progetto sperimentale: apri un apparecchio collegato alla rete elettrica e ne sostituisci il firmware, interamente a tuo rischio. Leggi le [avvertenze](DISCLAIMER.it.md) prima di iniziare.
>
> **La v1.01 non è mai stata su un lettore vero: è stata provata solo in simulazione.** La v1.00 si può ancora scaricare, e si sceglie nella tendina del Patcher. È la versione che ho usato sul mio lettore, più una correzione per le scritture sulla chiavetta controllata solo in simulazione. Nemmeno i file esatti della v1.00 sono ancora stati su un lettore vero. Vedi i [problemi noti](docs/it/known-issues.md).
>
> **Suona da una copia della chiavetta.**

## Perché

Ho un CDJ-200 a cui tengo, ma ormai nessuno masterizza più CD. Volevo suonare da una chiavetta USB senza rovinare il lettore, e mi sono dato qualche regola:

- **Il CD continua a funzionare.** Resta un CDJ-200, e passi da CD a USB senza spegnerlo.
- **Nessuna saldatura nel lettore**, se alimenti la scheda da fuori. Innesti un cavetto in un connettore che c'è già.
- **Pensato per essere reversibile.** Stacchi il cavetto, rimetti il firmware Pioneer 1.40 e torna originale. Il file è nella release, ma il ritorno non l'ho ancora provato passo per passo: [dettagli](docs/it/install.md#tornare-alloriginale).
- **Il costo più basso possibile.** Un CDJ-200 usato non vale molto, quindi i pezzi dovevano restare sotto i 20 €.

Di solito, per rimodernare un vecchio lettore, si sostituisce quello che c'è dentro o lo si trasforma in un controller per il computer. Qui il lettore continua a fare il suo mestiere.

L'ho chiamato **CDJ-200U**. U come *USB*, *Unlocked*, *Ultimate*, oppure *"Uat"ever you want*: quello che vuoi tu.

La storia completa è [qui](docs/it/story.md).

## Cosa fa

- Suona **FLAC, WAV e MP3** da chiavette **FAT32**. Dovrebbero funzionare anche AIFF, FAT16, exFAT, NTFS e HFS+, ma sono ancora da provare su un lettore vero
- Legge la tua chiavetta **rekordbox**: playlist, hot cue, memory cue, loop, beat grid, tonalità e BPM sul display originale
- Mantiene **Tempo, Master Tempo, JET, ZIP e WAH**, sempre elaborati dal DSP del lettore (il suo processore audio)
- **Vinyl mode**: scratch, frenata e reverse con la jog
- **Titoli in cirillico**, non solo in caratteri latini: novità della v1.01, mai vista su un display vero
- **Safe buffer**: togli la chiavetta per sbaglio e la musica continua mentre la rimetti
- Aggiorna il lettore **da USB**: il CD serve solo la prima volta

Ogni funzione, com'è stata pensata e come funziona: [funzioni](docs/it/features.md).

## Come funziona

![Schema a blocchi](docs/img/block-diagram-it.svg)

Il lettore crede di leggere ancora un CD. Una scheda RP2350, cioè una piccola scheda a microcontrollore, legge la chiavetta, decodifica la musica e costruisce un *disco virtuale*. L'audio viaggia, compresso senza perdita, su una porta seriale che nel lettore c'era già. Una modifica al firmware originale lo prende da lì invece che dal laser. Play, cue, loop, tempo ed effetti restano quelli di Pioneer. [Altri dettagli](docs/it/how-it-works.md).

## Per iniziare

1. **Procurati i pezzi**: una Waveshare RP2350-USB-A, un cavetto JST PH a 4 poli, un alimentatore USB da 5 V e un CD-R vuoto. Servono anche un masterizzatore, e un saldatore per tre fili sulla scheda. [Hardware](docs/it/hardware.md)
2. **Scarica l'[ultima release](https://github.com/ilCasanova/CDJ-200U/releases) e crea i tuoi file**: apri il Patcher nel browser, scegli la versione, trascinaci il firmware originale, salva la ISO per il CD e il file UF2 per la scheda.
3. **Collega e installa**: [guida passo per passo](docs/it/install.md)
4. **Suona**: [guida all'uso](docs/it/user-guide.md), anche in [PDF](docs/CDJ-200U_User_Guide_IT.pdf)

| File della release | A cosa serve |
|---|---|
| `CDJ-200U_Patcher.html` | Lo strumento: una sola pagina per tutte le versioni, che funziona anche senza internet. Unisce la patch al firmware originale e crea i file da installare. Contiene la v1.01 e la v1.00, e con la connessione trova da solo quelle successive |
| `CDJ-200_original_1.40_restore.iso` | Il firmware originale Pioneer, non modificato: da dare al Patcher, e per tornare indietro |

## Compilarlo da soli

Tutto il sorgente è in [`firmware/`](firmware): la modifica del lettore, con il suo assemblatore, e il firmware dell'RP2350. Lo strumento della release è in [`patcher/`](patcher). [Come si compila](docs/it/build.md)

C'è anche un [emulatore](emulator/README.it.md) che fa girare il firmware del lettore sul computer. Serve solo a provare le modifiche: non produce suono e non occorre per usare il progetto.

## Dai una mano

L'hai provato sul tuo lettore? Raccontami com'è andata, anche se ha funzionato tutto. Per i difetti apri una segnalazione col modello pronto. Per le modifiche vedi [CONTRIBUTING](CONTRIBUTING.md). Cosa arriverà è nella [roadmap](docs/it/roadmap.md).

## Licenza e crediti

Ideato e sviluppato da **Andrea Casanova** ([@ilCasanova](https://github.com/ilCasanova)).

Codice: [Apache License 2.0](LICENSE). Documentazione, disegni e modelli 3D: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Puoi usare, modificare e condividere tutto, ma **devi citare l'autore originale**: vedi [NOTICE](NOTICE), che elenca anche i componenti di terzi.

Non affiliato a Pioneer, Pioneer DJ o AlphaTheta. I marchi appartengono ai rispettivi proprietari.
