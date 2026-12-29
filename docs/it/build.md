# Compilare dai sorgenti

*[English](../en/build.md)*

Serve solo se vuoi cambiare qualcosa. Per usare il progetto basta il Patcher della release.

## 1. Modifica del lettore

Serve solo Python 3. Serve anche una tua copia del firmware originale **1.40** del CDJ-200 (`CDJ_200.HEX`, 1.276.557 byte), che non è in questo repository. Puoi prenderlo da `CDJ-200_original_1.40_restore.iso`, nella release.

```sh
cp /percorso/CDJ_200.HEX firmware/cdj-patch/original/
cd firmware/cdj-patch
python build.py
```

| Risultato | Uso |
|---|---|
| `CDJ_200_patch.HEX` | Per il CD: rinominalo `CDJ_200.HEX` e mettilo nella radice di un disco ISO 9660 |
| `CDJ_200_patch_rp.HEX` | Va dentro il firmware della scheda |
| `CDJ_200_patch.map` | Indirizzi dei simboli |

Se un indirizzo si sposta o una zona è piena, lo script si ferma con un errore invece di creare un file guasto. Non togliere quei controlli. Quando cambi la modifica, alza `BUILDLO` in `build.py`.

## 2. Firmware dell'RP2350

Servono il [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.x con TinyUSB (compilato con la 2.3.1), la toolchain Arm GNU (14.2), CMake e Ninja.

Serve anche un compilatore C++ per il computer, perché l'SDK si compila i propri strumenti. Se manca picotool, l'SDK lo scarica.

Dalla cartella principale del repository:

```sh
cp firmware/cdj-patch/CDJ_200_patch_rp.HEX firmware/rp2350/src/CDJ_200.HEX
cd firmware/rp2350
export PICO_SDK_PATH=/percorso/pico-sdk
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
```

Il risultato è `build/cdj200u.uf2`. Le librerie in `lib/` contengono modifiche fatte per questo progetto: non sostituirle con quelle originali.

## 3. Prima di usare la tua versione

- Prova prima la modifica del lettore nell'[emulatore](../../emulator/README.it.md). Trova molti errori, ma non i glitch audio né i problemi di aggiornamento.
- Installa sempre firmware della scheda e modifica del lettore **in coppia**.
- Provala da freddo: lettore appena acceso, senza CD.
- Tieni a portata di mano i file della release ufficiale e un CD di ripristino.

## Lo strumento della release (Patcher)

Il Patcher è una sola pagina HTML. Contiene solo i byte diversi dal firmware originale, l'immagine disco vuota e l'UF2 senza il firmware del lettore. Si crea con Python 3 dai due file finiti:

```sh
python patcher/make_patcher.py --original CDJ_200.HEX --build 1.01 CD-update-1.01.iso cdj200u-1.01.uf2 --build 1.00 CD-update-1.00.iso cdj200u-1.00.uf2 --simulated 1.01 --out CDJ-200U_Patcher.html
```

`--build` vuole la versione, un'immagine ISO 9660 con il tuo `CDJ_200.HEX` nella radice e l'UF2. Ripetilo, come qui, per offrire più versioni nella tendina della pagina, dalla più recente. Con `--simulated` la pagina avverte che quella versione è stata provata solo in simulazione. Lo script si ferma se la ISO e l'UF2 non contengono lo stesso firmware. Testi e grafica sono in `patcher/template.html`.

La pagina non va rifatta a ogni versione. Quando c'è la connessione legge l'elenco in `patcher/versions/index.json`, sul ramo `main`, e scarica la versione scelta dalla stessa cartella. Per pubblicare una versione nuova basta aggiungerla lì e fare push:

```sh
python patcher/make_patcher.py --original CDJ_200.HEX --build 1.02 CD-update-1.02.iso cdj200u-1.02.uf2 --versions patcher/versions
```

La pagina controlla lo SHA-256 di quello che scarica e dei due file che crea. `"sim"` nell'elenco accende o spegne l'avviso sulla simulazione, anche per le versioni contenute nella pagina. Se pubblichi versioni tue, cambia l'indirizzo `ONLINE` nel template.
