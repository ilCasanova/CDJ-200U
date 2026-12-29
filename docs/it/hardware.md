# Hardware

*[English](../en/hardware.md)* · Prima leggi le [avvertenze](../../DISCLAIMER.it.md).

## Materiale

| Pezzo | Cosa cercare | Note |
|---|---|---|
| Lettore | Pioneer CDJ-200 | |
| Scheda | **Waveshare RP2350-USB-A** | La USB-A è per la chiavetta, la USB-C per alimentazione e aggiornamenti |
| Connettore | **JST PH, 4 poli, passo 2,0 mm**, femmina, con cavetto già crimpato | Si innesta su CN106 (B4B-PH-K-S). Guscio PHR-4 se crimpi da te |
| Cavo interno | 3 fili, **almeno 40-45 cm** | Da CN106 fino a fuori, con un po' di agio. I cavetti pronti sono spesso di 10-20 cm: vanno allungati |
| Alimentazione, versione A | Alimentatore USB da 5 V e cavo USB-C | Nessuna saldatura nel lettore |
| Alimentazione, versione B | Vedi sotto | Servono saldature nel lettore |
| Per la prima installazione | Un CD-R vuoto e un masterizzatore | |
| Facoltativo | Custodia stampata in 3D: RP holder (supporto), RP cover (coperchio), Led diffuser (diffusore) | [Modelli](../../hardware/3d-models), ancora in lavorazione |

I fili vanno comunque collegati alla scheda RP2350: quella saldatura è sulla scheda, non sul lettore.

## Il collegamento: CN106

CN106 è un connettore a 4 poli sulla scheda MAIN del lettore. Il service manual lo chiama "UPDATE CONNECTOR, only designer uses". Porta una seriale a 3,3 V, lo stesso livello dell'RP2350, quindi non serve nessun adattatore.

| Piedino CN106 | Segnale | Va a |
|---|---|---|
| 1 | CPUTXD, trasmette il lettore | **GP1** (RX) |
| 2 | CPURXD, riceve il lettore | **GP0** (TX) |
| 3 | V+3, alimentazione a 3,3 V | **Non collegarlo** |
| 4 | GND (GNDD nello schema) | **GND** |

TX e RX sono incrociati: chi trasmette da una parte va a chi riceve dall'altra. Non fidarti dei colori dei cavetti già pronti, perché non sono standard: trova il piedino 1 sulla scheda e segui ogni filo col tester.

## Versione A: alimentazione esterna (consigliata)

![Versione A](../img/wiring-A-it.svg)

La scheda si alimenta dalla sua USB-C con un alimentatore da 5 V. Tre fili vanno a CN106 e nel lettore non si salda niente. Staccando il connettore, l'hardware torna originale.

Per l'uso normale accendi e spegni insieme scheda e lettore, per esempio con la stessa presa comandata, e non lasciare la scheda alimentata per giorni col lettore spento: il suo segnale arriva direttamente al processore del lettore. Lo dice lo schema ed è solo prudenza: finora nessun danno.

Se senti ronzio con la USB-C collegata a un computer o a un caricatore, prova un altro alimentatore. Non staccare mai la terra del mixer o del computer.

## Versione B: alimentazione dall'interno del lettore

![Versione B](../img/wiring-B-it.svg)

> [!WARNING]
> La versione B è **ricavata dallo schema del service manual e non è stata provata sull'hardware**. Richiede saldature vicino alla parte del lettore collegata alla rete. Un errore, o troppa corrente, può bruciare dei fusibili saldati sulla scheda, e il lettore non parte finché non si sostituiscono.

Così la scheda si accende e si spegne insieme al lettore. Puoi anche montarla all'interno, con un foro per la USB-A dove preferisci. Prima di forare controlla che il punto sia libero da meccanica del CD, trasformatore e schede, e togli tutti i trucioli di metallo.

Come il lettore ricava i suoi 5 V:

```
V+8B (C910) ─ IC907, fusibile 500 mA ─ IC911 BA05T, regolatore 5 V ─┬─ IC909, fusibile 400 mA ─ V+5D, logica del lettore
                                                                    └─ CN904 piedino 3
```

Scegli B1 **oppure** B2, mai tutte e due. Quella consigliata è B2. In entrambi i casi il filo dei 5 V va al piedino 5V della scheda. Prima di saldare: stacca la spina, lascia scaricare i condensatori e misura. Se un fusibile brucia, sostituiscilo solo con uno dello stesso tipo e valore.

**B1, direttamente dal regolatore a 5 V.** È il punto a 5 V con più corrente disponibile: **CN904 piedino 3** (5 V) e **CN904 piedino 2** (GND), sulla piccola scheda del regolatore. Sta prima del fusibile da 400 mA. Lettore, RP2350 e chiavetta si dividono comunque i **500 mA** di IC907, e il service manual non dice quanto assorbe il lettore da solo. Misuralo prima, e usa solo chiavette a basso consumo. La corrente in più scalda anche il regolatore IC911.

> [!CAUTION]
> I piedini accanto portano altre tensioni: **il 4 circa 10 V e l'1 circa 8 V**. Un ponte di stagno tra 3 e 4 manda 10 V alla scheda, alla chiavetta e alla logica del lettore. Controlla col tester prima di ridare corrente.

**B2, dalla linea a 8 V con un convertitore step-down.** La soluzione con più margine: si preleva **V+8B ai capi di C910** (circa 8 V), prima dei fusibili IC907 e IC913, passando per un **proprio fusibile da 1 A**, verso un piccolo **convertitore step-down a 5 V da almeno 1 A**. Il convertitore deve accettare in ingresso ben più di 8 V. Verifica che sia C910 e non il vicino C911, che è sulla linea a 10 V, e controlla la polarità. Regola e controlla i 5,0 V prima di collegare la scheda. La riserva del trasformatore non è documentata: controlla che non scaldi troppo.

Non prendere corrente dal piedino 3 di CN106: è l'alimentazione a 3,3 V della logica del lettore.

> [!CAUTION]
> Su questa scheda i 5 V della USB-A e della USB-C sono uniti, senza protezione in mezzo. Con la versione B non collegare mai la USB-C a un computer o a un alimentatore, a meno che nel cavo il filo dei 5 V sia scollegato (cavo solo dati) o che l'alimentazione interna sia staccata.

## Custodia

I [modelli 3D](../../hardware/3d-models) sono **ancora in lavorazione**: RP holder (supporto), RP cover (coperchio) e Led diffuser (diffusore). Puoi anche realizzare una soluzione tua, e condividerla se ti va. Derivano dalla *Waveshare RP2350-USB-A Case* di **barrenechea** (Printables 1261378, CC BY 4.0).
