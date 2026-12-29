# La storia di CDJ-200U

*[English](../en/story.md)*

Ho lavorato sul CDJ-200 per un motivo semplice: è l'unico modello che ho.

Negli ultimi anni non usavo più i CD, e lui restava fermo. Ho sempre pensato che sarebbe stato bello dare una seconda vita a questo hardware, che la sua parte di storia l'ha già fatta. Con gli strumenti di oggi ho finalmente potuto sbizzarrirmi, e metterci tutto quello che avevo sempre desiderato, nei limiti di quello che l'hardware può fare.

Il problema da risolvere era uno: legge solo CD. La mia musica sta su una chiavetta USB preparata con rekordbox, con le sue playlist, i suoi hot cue e le sue beat grid. Volevo usare quella chiavetta sul lettore che avevo già.

## Le regole che mi sono dato

Oggi un CDJ-200 non vale molto. È una buona notizia se ne vuoi comprare uno, ma cambia il modo di pensare una modifica. Non ha senso spendere più per la modifica che per il lettore. Ha ancora meno senso rovinare un apparecchio che nessuno costruirà più. Così sono partito da quello che *non* volevo fare.

- **Non volevo perdere il CD.** Non volevo svuotare il lettore e mettere qualcos'altro nella stessa scatola. Doveva restare un CDJ-200 che sa leggere anche la USB.
- **Non volevo saldarci dentro.** Sulla scheda principale c'è un piccolo connettore a quattro poli, pensato per chi il lettore l'ha progettato. Se la scheda è alimentata da fuori, innesti un cavetto e basta.
- **Non volevo un viaggio di sola andata.** Stacchi il cavetto, rimetti il firmware originale, e il lettore torna quello che era. Fra qualche anno a qualcuno potrebbe interessare averne uno originale. Quel qualcuno potrei essere io.
- **E doveva costare poco.** Una piccola scheda RP2350, un connettore, un po' di filo: i pezzi dovevano restare sotto i 20 euro.

È anche qui che volevo un progetto diverso. Di solito, per rimodernare un vecchio lettore, si sostituisce quello che c'è dentro o lo si trasforma in un controller per il computer. Io volevo il contrario: toccare il meno possibile, e lasciare che il lettore continui a fare il suo mestiere.

## L'idea che ha deciso tutto

Il primo contatto col lettore vero è stato il 14 dicembre 2026: la scheda ha salutato, il lettore ha risposto, e sul suo display è comparso un testo scelto da me.

Il giorno dopo lo stesso piccolo connettore seriale portava l'audio alla velocità di un CD. Per un pelo: porta circa il 4% in più di quello che serve a un CD. Quel margine sottile spiega metà dei problemi venuti dopo.

A quel punto la scheda sapeva già leggere una chiavetta e decodificare la musica, ma il lettore non sapeva cosa farsene. C'erano due strade. Una era riscrivere le funzioni del lettore una per una: play, cue, loop, search. L'altra era più strana: **far credere al lettore che dentro ci sia un CD**.

Ho preso la seconda, fino in fondo. La scheda costruisce un disco che non esiste, con le sue tracce e i suoi tempi. Quando il firmware chiede un punto del disco, a rispondere è la scheda e non il laser. Da lì in poi è tutto lavoro di Pioneer: il cue, i loop, il tempo, il Master Tempo, JET, ZIP e WAH. Ecco perché sembra ancora un CDJ-200.

## Cosa è stato difficile

La prima volta che ha "suonato", sul display il tempo scorreva e dalle casse usciva rumore. I byte erano nell'ordine sbagliato.

Poi è arrivata la musica, ma coi buchi. Ogni quindici, venti, quaranta secondi, un salto. Le cause erano tante, una nascosta dietro l'altra. Comprimere l'audio sembrava la via d'uscita più ovvia, ma il primo tentativo rallentava tutto il lettore: il display, la jog, ogni cosa. L'ho buttato e sono tornato indietro. Ha funzionato più tardi, fatto in tutt'altro modo, e allora anche il pitch è potuto tornare al suo posto, nel processore audio del lettore.

Il difetto più antipatico compariva solo su un lettore appena acceso che non aveva ancora suonato un CD. Ogni volta che provavo dopo aver usato un disco, era tutto perfetto. Un'impostazione che di solito viene sistemata quando suona un CD era rimasta al valore dell'accensione. Da allora ho una regola in più: si prova sempre da freddo, senza CD dentro.

L'ultima parte è quella a cui tenevo di più, perché è quella che senti sotto le mani: gli hot cue che partono subito e ti riportano dov'eri, la frenata e lo scratch in modo VINYL, la musica che continua se qualcuno sfila la chiavetta.

## Il nome

L'ho chiamato **CDJ-200U**. La U sta per *USB*, *Unlocked*, *Ultimate*, o *"Uat"ever you want*: quello che vuoi tu.

Il logo nasce dalla stessa idea: una J che si completa e diventa una U.

## A che punto siamo

La v1.00 è la versione che ha girato sul mio lettore, più un'ultima correzione per ora controllata solo in simulazione. La v1.01 è arrivata subito dopo, con le correzioni e le funzioni che volevo ancora, e per adesso è stata provata solo in simulazione. Nessuna delle due è perfetta. I [problemi noti](known-issues.md) sono tutti scritti.

Pubblico tutto, sorgenti compresi, perché ci sono tanti CDJ-200 fermi su uno scaffale che potrebbero ancora suonare. Se lo provi, raccontami com'è andata. Se lo migliori, ancora meglio. Ti chiedo solo di dire da dove è partito.

Questo hardware ha già fatto la storia una volta. Mi piace pensare che non abbia ancora finito.

**Andrea Casanova**
