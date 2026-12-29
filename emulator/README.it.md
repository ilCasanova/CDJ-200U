# Emulatore del CDJ-200

*[English](README.md)*

Fa girare sul computer il vero firmware del CDJ-200, originale o modificato. È uno strumento **solo per sviluppo e prove**. Non serve per installare o usare CDJ-200U, non è un programma per DJ e **non produce suono**.

## A cosa serve

- Controllare una modifica al firmware del lettore **prima** di scriverla su un lettore vero.
- Guardare dentro il firmware: leggere variabili, fermarsi a un indirizzo, vedere chi scrive in memoria.
- Ripetere la stessa prova sempre allo stesso modo.

Esegue il codice del processore principale e simula quello che ha intorno: tasti e jog, collegamento col display, timer, porte seriali, servo del CD con un disco virtuale, e la scheda RP2350 come la vede il lettore. In modo USB ogni settore porta il proprio numero, così l'emulatore sa se l'audio salta, si ripete o manca.

## Cosa serve

- Python 3.8 o successivo e `pip install unicorn` (provato con la versione 2.1.4)
- Una tua copia del firmware originale 1.40 in `firmware/cdj-patch/original/CDJ_200.HEX`. Qui non è inclusa: sta dentro `CDJ-200_original_1.40_restore.iso`, nella release
- Il firmware modificato: esegui `python build.py` in `firmware/cdj-patch` ([dettagli](../docs/it/build.md))

## Come si usa

Apri un terminale in questa cartella. Per prima cosa la prova automatica, che dura circa un minuto. Prova il modo CD col firmware originale e il modo USB con quello modificato:

```sh
python selftest.py
```

Poi scrivi la tua sequenza di tasti e pause. I numeri sono millisecondi:

```sh
python cdjsim.py --source usb "1000 PAUSE 300 PLAY 700 TRACK+ 700"
python cdjsim.py --source cd "2000 PAUSE 300"
python cdjsim.py --source cd --original "2000 PAUSE 300"
```

Dopo ogni passo vedi cosa sta facendo il lettore:

```
ready          play         track 1  disc 00:02.00  buffer  0.3 s
1000           play         track 1  disc 00:02.68  buffer  0.8 s
PAUSE          pause        track 1  disc 00:02.69  buffer  1.0 s
```

| Parola | Cosa fa |
|---|---|
| `500` | Aspetta 500 ms |
| `PLAY`, `CUE`, `TRACK+`, `SEARCH-`, `JET`, `AUTO_CUE`... | Preme il tasto. Con un nome sbagliato stampa l'elenco completo |
| `CUE:800` | Tiene premuto il tasto per 800 ms |
| `unplug`, `plug` | Solo USB: toglie la chiavetta, la rimette |

Per la jog non c'è una parola: si muove da Python con `p.c.panel.jog`.

`disc` è il tempo dall'inizio del disco e comprende i 2 secondi che ogni CD ha prima della traccia 1. `--hex file.HEX` usa un altro firmware.

Su un normale PC Windows parte in circa 10 secondi, poi un secondo del lettore richiede all'incirca 2-5 secondi. La parte veloce è per Windows a 64 bit. Sugli altri sistemi se ne usa una più lenta: i risultati sono gli stessi, ma ci vuole varie volte di più. L'emulatore è stato provato solo su Windows.

### Da Python

```python
from cdjsim import Player, PATCHED
from unicorn import UC_HOOK_MEM_WRITE
import snap

p = Player(PATCHED, 'usb')
c = p.c                                   # la macchina: c.r8, c.r32, c.w8, c.w32, c.uc
saved = snap.save(c)                      # copia dello stato di tutto il lettore

def written(uc, access, address, size, value, data):
    print('state ->', value, 'from pc %08x' % c.pc)
c.uc.hook_add(UC_HOOK_MEM_WRITE, written, begin=0x3005D81C, end=0x3005D81C)
c.uc.ctl_flush_tb()                       # serve dopo aver aggiunto un hook a macchina avviata

p.press('PAUSE'); p.wait(200); print(p.status())
snap.load(c, saved); print(p.status())    # torna dov'era
```

### Da sapere quando scrivi una prova

- **Dopo aver aggiunto un hook a macchina avviata, chiama `c.uc.ctl_flush_tb()`.** Altrimenti Unicorn non lo applica al codice che ha già tradotto, e il tuo hook può restare muto anche se quel codice viene eseguito.
- **Leggi il registro di stato con `c.sr()`**, mai con `reg_read(UC_M68K_REG_SR)`. In Unicorn 2.1.4 quella lettura rovina i flag che il firmware sta per usare, e vedi difetti che non esistono.
- **Le prove lunghe vanno bene.** Il codice tradotto si svuota ogni 20 milioni di istruzioni. Prima della v1.01 una prova di più di circa un minuto di lettore poteva far cadere Python.
- **Confronta due versioni.** Fai la stessa prova col firmware che hai modificato e con quello di prima. Se si comportano allo stesso modo, la causa non è la tua modifica.
- `EMU_SLOW=1` spegne il contatore veloce, se vuoi controllare che un risultato non dipenda da quello.

## Cosa non ti dice

Una prova riuscita qui **non sostituisce una prova su un lettore vero**.

| Non simulato | Quindi non puoi controllare |
|---|---|
| Il processore audio (DSP) | Suono, tempo, Master Tempo, JET, ZIP, WAH |
| Velocità vera del processore e tempi della seriale | Glitch dovuti al carico, ritardi esatti. In modo USB i timer del firmware vanno circa al doppio rispetto alla musica, in confronto a un lettore vero |
| Lettere sul display | Come appare il testo. La scritta del safe buffer si legge dalla memoria |
| Scrittura della memoria flash | Aggiornamenti del firmware |
| Firmware dell'RP2350 e chiavetta USB | Formati dei file, rekordbox, problemi della chiavetta, hot cue preparati dalla scheda |
| Meccanica del lettore CD | Dischi graffiati o lenti da leggere |

Due cose che sembrano difetti e non lo sono:

- Dopo una pausa in modo USB l'elenco dei salti può mostrare lo stesso ritorno indietro di 12 o 13 settori, per esempio `(71, 58)`. In pausa il lettore continua a girare su un piccolo pezzo di disco.
- Dopo TRACK+ in modo CD possono comparire per circa un secondo la traccia 1 e il suo tempo, prima della traccia 2. Succede anche col firmware originale. Qui la ricerca lunga del laser è semplificata.

## File

| File | Contenuto |
|---|---|
| `cdjsim.py` | Il comando e la classe `Player` |
| `selftest.py` | Prova automatica |
| `core.py` | Processore, memoria, interrupt |
| `periph.py` | Timer, porte seriali, tasti e collegamento col display, trasferimento dell'audio |
| `servo.py` | Servo del CD e disco virtuale |
| `board.py` | Mette insieme le parti |
| `usbdisc.py`, `rpsim.py` | L'RP2350 visto dal lettore e i messaggi del collegamento |
| `snap.py` | Salva e ripristina tutto lo stato |
