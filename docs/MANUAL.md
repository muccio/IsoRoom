# Manuale Utente — IsoRoom (v1.1.0)

**IsoRoom** è un plugin audio multipiattaforma (JUCE 8 / C++20) progettato per la **compensazione della loudness secondo lo standard ISO 226:2003** e la gestione del volume di ascolto in **Control Room** o sul **Master Bus**.

---

## Indice

1. [Perché usare IsoRoom](#1-perché-usare-isoroom)
2. [Formati supportati e installazione](#2-formati-supportati-e-installazione)
3. [Posizionamento nella DAW (Control Room e Master Bus)](#3-posizionamento-nella-daw-control-room-e-master-bus)
4. [Calibrazione iniziale dello studio](#4-calibrazione-iniziale-dello-studio)
5. [Guida completa ai parametri e ai controlli](#5-guida-completa-ai-parametri-e-ai-controlli)
6. [Preset rapidi da studio](#6-preset-rapidi-da-studio)
7. [Lettura del grafico e dei meter](#7-lettura-del-grafico-e-dei-meter)
8. [Architettura tecnica e motore DSP](#8-architettura-tecnica-e-motore-dsp)
9. [Workflow consigliati, headroom e controllo MIDI](#9-workflow-consigliati-headroom-e-controllo-midi)
10. [Compilazione da sorgente e test C++20](#10-compilazione-da-sorgente-e-test-c20)
11. [Domande frequenti e risoluzione problemi](#11-domande-frequenti-e-risoluzione-problemi)

---

## 1. Perché usare IsoRoom

L'udito umano non ha una risposta in frequenza lineare al variare del livello di pressione sonora (SPL). Come descritto dalle curve di isofonia normalizzate dallo standard **ISO 226:2003**, quando si riduce il volume di ascolto:

- la sensibilità alle **basse frequenze** (`20–250 Hz`) cala drasticamente;
- la sensibilità alle **alte frequenze** (`6–12.5 kHz`) si riduce in misura minore ma percepibile;
- la regione media (`1–4 kHz`) rimane proporzionalmente più presente.

In pratica, un mix perfettamente bilanciato al livello di riferimento di studio (es. `80 phon`) appare "magro", privo di sub e leggermente opaco quando viene ascoltato a basso volume (es. `55–65 phon`, tipico del lavoro notturno o in ambienti domestici). Se si compensa quel deficit modificando l'EQ delle tracce nel mix, il risultato suonerà poi eccessivamente carico di bassi sugli impianti riprodotti a volume normale.

**IsoRoom** risolve il problema alla radice:

- applica in tempo reale la **differenza esatta tra la curva ISO 226:2003 del livello di riferimento e quella del livello di ascolto attuale**;
- in modalità **Control Room (`LINK VOL` attiva)**, la sola manopola `LISTEN VOL` controlla contemporaneamente il volume di uscita e l'equalizzazione correttiva appropriata;
- opera a **latenza zero (`0` campioni)** con filtri IIR a fase minima in doppia precisione.

> **Nota importante:** IsoRoom è uno strumento di **monitoraggio**. Se lo inserisci sul Master Bus (anziché su un bus di Control Room / Monitoring FX), ricordati di **disattivarlo/bypassarlo prima di esportare (bounce/render)** il brano finale.

---

## 2. Formati supportati e installazione

Gli archivi ufficiali sono disponibili nella pagina [GitHub Releases](https://github.com/muccio/IsoRoom/releases).

### macOS Universal (`arm64` + `x86_64`, macOS 11.0+)

Estrai `IsoRoom-macOS-Universal.zip` e copia i bundle nelle cartelle di sistema (o utente `~/Library/...`):

| Formato | File | Percorso di installazione consigliato |
| --- | --- | --- |
| **Audio Unit (AU)** | `IsoRoom.component` | `/Library/Audio/Plug-Ins/Components/` |
| **VST3** | `IsoRoom.vst3` | `/Library/Audio/Plug-Ins/VST3/` |
| **Standalone** | `IsoRoom.app` | `/Applications/` |

#### Rimozione quarantena macOS (se necessario)

Poiché le build open-source non sono notarizzate con un certificato Apple Developer a pagamento, macOS Gatekeeper potrebbe bloccare il primo caricamento. Puoi autorizzare i bundle da Terminale:

```bash
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/IsoRoom.component
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/IsoRoom.vst3
xattr -dr com.apple.quarantine /Applications/IsoRoom.app
```

Riavvia quindi la DAW (o esegui un rescan dei plugin).

### Windows x64 (Windows 10/11)

Estrai `IsoRoom-Windows-x64.zip` e copia i file:

| Formato | File / Cartella | Percorso di installazione consigliato |
| --- | --- | --- |
| **VST3** | `IsoRoom.vst3` | `C:\Program Files\Common Files\VST3\` |
| **Standalone** | `IsoRoom.exe` | Qualsiasi cartella (es. `C:\Program Files\IsoRoom\`) |

### Configurazione I/O supportata

- **Mono → Mono**
- **Stereo → Stereo**
- Sample rate supportati: da `8 kHz` fino a `192 kHz+` (verificati in CI a `44.1`, `48`, `96` e `192 kHz`).

---

## 3. Posizionamento nella DAW (Control Room e Master Bus)

IsoRoom deve essere posizionato **alla fine della catena di monitoraggio** (dopo eventuali limiter di mastering e prima delle uscite fisiche verso i monitor/cuffie).

### DAW con bus di monitoraggio dedicato (consigliato)

Questi percorsi vengono esclusi automaticamente dal bounce/export:

- **Cubase / Nuendo**: apri *Audio Connections → Control Room*, attiva la Control Room e inserisci **IsoRoom** negli **Insert della Control Room** (Main Monitor).
- **REAPER**: apri *View → Monitoring FX* e aggiungi **IsoRoom** come ultimo effetto della catena Monitoring FX.
- **Studio One**: abilita il *Listen Bus* nella console e inserisci **IsoRoom** sul percorso di ascolto.

### DAW senza bus di monitoraggio dedicato

- **Logic Pro / Ableton Live / Pro Tools / FL Studio**: inserisci **IsoRoom** nell'**ultimo slot del Stereo Out / Master Bus**.
- Prima del bounce finale, attiva il bypass dell'host sul plugin (oppure spegni lo slot insert) per esportare il segnale non alterato.

---

## 4. Calibrazione iniziale dello studio

Per ottenere una compensazione psicoacusticamente coerente bastano 3 minuti di calibrazione:

1. **Imposta il punto di riferimento (`0 dB`)**:
   - Lascia `LINK VOL` **attivo** (`ON`), `LISTEN VOL` a **`0.0 dB`**, `COMPENSATION` a **`100 %`** e `CAL TRIM` a **`0.0 dB`**.
2. **Misura il livello di riferimento dei tuoi monitor** (facoltativo ma consigliato):
   - Riproduci rumore rosa (pink noise) a `-20 dBFS RMS` su entrambi i monitor (o `-20 dBFS` per canale secondo lo standard K-20 / ITU).
   - Con un fonometro (o microfono calibrato + REW/app SPL) impostato su **pesatura C, risposta Slow**, regola il potenziometro hardware dell'interfaccia audio finché leggi il tuo livello di riferimento preferito (tipicamente **79–83 dB SPL** in nearfield; **80 phon** è il default di IsoRoom).
   - Imposta il parametro **`REFERENCE`** di IsoRoom esattamente su quel valore (es. `80.0 phon`).
   - *Senza fonometro*: imposta il volume hardware al livello "confortevole da lavoro pieno" che usi normalmente per giudicare i bassi e lascia `REFERENCE` su `78–80 phon`.
3. **Usa `LISTEN VOL` come manopola del volume di ascolto**:
   - Non toccare più il potenziometro hardware della scheda audio.
   - Quando vuoi ascoltare più piano (es. di sera), abbassa **`LISTEN VOL`** a `-15 dB` o `-25 dB`: IsoRoom attenuerà l'uscita di esattamente `-15` / `-25 dB` e applicherà nello stesso istante la curva ISO 226:2003 corrispondente a `65 phon` o `55 phon`.
   - Quando vuoi ascoltare più forte del riferimento (es. `+6 dB`), alza `LISTEN VOL`: IsoRoom applicherà una leggera attenuazione compensativa su bassi e alti coerente con `86 phon`.

### Uso con controller monitor hardware esterno (`LINK VOL = OFF`)

Se preferisci continuare a regolare il volume da un monitor controller analogico esterno (es. Big Knob, Grace, RME ARC):

1. Disattiva **`LINK VOL`** (`OFF`).
2. `LISTEN VOL` viene escluso dal percorso del guadagno (`0 dB` fissi, salvo `CAL TRIM`).
3. Imposta manualmente **`MANUAL MON`** (parametro `monLevel`) sul livello SPL attuale a cui stai ascoltando (es. `60 phon` quando premi il tasto DIM `-20 dB` sul controller hardware).

---

## 5. Guida completa ai parametri e ai controlli

Tutti i parametri sono esposti alla DAW per automazione, richiamo di progetto (state save/load) e mappatura MIDI/OSC.

| Controllo UI | Parametro DAW (ID) | Intervallo | Step | Default | Descrizione |
| --- | --- | --- | --- | --- | --- |
| **LISTEN VOL** | `listenVolume` | `-45.0` .. `+10.0 dB` | `0.1 dB` | `0.0 dB` | Volume di ascolto in uscita relativo al riferimento calibrato (`0 dB`). Con `LINK VOL` attivo, pilota sia il livello d'uscita sia la curva ISO 226:2003 (`Ref + ListenVol`, limitato a `20–90 phon`). |
| **LINK VOL** | `linkVolume` | `Off` / `On` | Bool | `On` | Collega `LISTEN VOL` al guadagno di uscita e al calcolo automatico dei phon di monitoraggio. Disabilitare per uso manuale con controller monitor esterno. |
| **REFERENCE** | `refLevel` | `40.0` .. `90.0 phon` | `0.1 phon` | `80.0 phon` | Livello di riferimento calibrato dello studio a `LISTEN VOL = 0.0 dB` (punto in cui la correzione EQ è `0 dB` piatta). |
| **AUTO MON / MANUAL MON** | `monLevel` | `20.0` .. `90.0 phon` | `0.1 phon` | `65.0 phon` | Con `LINK VOL = ON`, mostra in sola lettura (`AUTO MON`) il livello effettivo calcolato da `REFERENCE + LISTEN VOL`. Con `LINK VOL = OFF`, diventa controllabile (`MANUAL MON`) per impostare manualmente i phon di ascolto. |
| **COMPENSATION** | `amount` | `0` .. `150 %` | `1 %` | `100 %` | Fattore di scala lineare della curva ISO 226:2003. `100 %` = compensazione standard esatta; `50–80 %` = compensazione più leggera (utile su cuffie o stanze molto riverberanti); `0 %` = curva piatta; `>100 %` = enfatizzazione extra. |
| **SUB GUARD** | `subGuardOn` | `Off` / `On` | Bool | `Off` | Abilita un filtro passa-alto Butterworth del 2° ordine (`12 dB/oct`) prima del banco di equalizzazione per proteggere nearfield di piccole dimensioni ed evitare di eccitare risonanze subsoniche della stanza quando il boost sui bassi è elevato. |
| **SUB GUARD HPF** | `subGuardHz` | `20.0` .. `60.0 Hz` | `0.5 Hz` | `30.0 Hz` | Frequenza di taglio (`-3 dB`) del filtro Sub Guard (attivo solo quando `SUB GUARD` è `ON`). |
| **CAL TRIM** | `outputTrim` | `-18.0` .. `+18.0 dB` | `0.1 dB` | `0.0 dB` | Trim fine di calibrazione in uscita. Si somma a `LISTEN VOL` (quando `LINK VOL` è attivo) ed è utile per allineare l'headroom in modalità manuale o tarare con precisione il livello di riferimento. |
| **EQ BYPASS** | `eqBypass` | `Off` / `On` | Bool | `Off` | Bypassa **solo** il banco filtri ISO 226:2003 e il Sub Guard mantenendo **invariata** l'attenuazione di `LISTEN VOL`. Consente confronti A/B immediati della compensazione senza alcun salto di volume sulle casse. |
| *(Host Bypass)* | `bypass` | `Off` / `On` | Bool | `Off` | Parametro di bypass nativo esposto all'host DAW: effettua un crossfade morbido verso il segnale dry 1:1 (disattiva sia EQ sia attenuazione di volume). |

---

## 6. Preset rapidi da studio

Nella barra superiore destra sono presenti 4 pulsanti di richiamo rapido pensati per i casi d'uso quotidiani in Control Room (tutti attivano `LINK VOL = ON` e disattivano `EQ BYPASS`):

| Preset | `REFERENCE` | `LISTEN VOL` | Phon effettivi | `COMPENSATION` | `SUB GUARD` | Caso d'uso tipico |
| --- | --- | --- | --- | --- | --- | --- |
| **Night -25** | `80.0 phon` | `-25.0 dB` | `55.0 phon` | `100 %` | `ON` | Ascolto notturno / molto silenzioso con protezione subsonica attiva |
| **Desk -15** | `80.0 phon` | `-15.0 dB` | `65.0 phon` | `100 %` | `OFF` | Lavoro prolungato a scrivania a volume moderato senza affaticamento |
| **Loud +8** | `80.0 phon` | `+8.0 dB` | `88.0 phon` | `100 %` | `OFF` | Controllo ad alto volume (riduce leggermente l'eccesso percepito di bassi/alti) |
| **0 dB Ref** | `80.0 phon` | `0.0 dB` | `80.0 phon` | `100 %` | `OFF` | Riferimento calibrato: guadagno `0 dB` e curva EQ perfettamente piatta |

---

## 7. Lettura del grafico e dei meter

Il pannello centrale (aggiornato a `30 fps`) fornisce riscontro visivo immediato sul comportamento del plugin:

- **Scala orizzontale**: frequenze logaritmiche da `20 Hz` a `20 kHz` con griglia su `20`, `50`, `100`, `200`, `500`, `1k` (evidenziata come frequenza di ancoraggio), `2k`, `5k`, `10k`, `20k`.
- **Scala verticale**: guadagno relativo EQ da `-15 dB` a `+25 dB` (righe ogni `6 dB`, linea `0 dB` evidenziata).
- **Linea tratteggiata ambra (`ISO 226:2003 Target`)**: curva differenziale teorica esatta secondo lo standard ISO 226:2003 scalata per `COMPENSATION`.
- **Linea piena ciano (`Filter Response`)**: risposta in magnitudine reale (a tempo discreto, al sample rate corrente della DAW) della cascata di 8 biquad IIR più l'eventuale `SUB GUARD HPF`. Quando `EQ BYPASS` è attivo diventa grigia piatta su `0 dB` e mostra `EQ Bypassed`.
- **Barra di riepilogo in alto a destra**: mostra in tempo reale:
  - in modalità `LINK VOL`: `Out ±X.X dB (YY.Y phon) | 50Hz ±Z.Z dB | 10kHz ±W.W dB`
  - in modalità manuale: `Manual YY.Y phon | 50Hz ±Z.Z dB | 10kHz ±W.W dB`
- **Meter `IN` / `OUT` (destra)**: meter di picco su scala `-60` .. `0 dBFS` con decadimento morbido:
  - **Verde**: livello sicuro (`≤ -6 dBFS`)
  - **Ambra**: attenzione (`-6` .. `-0.5 dBFS`)
  - **Corallo/Rosso**: prossimo o oltre `0 dBFS` (`> -0.5 dBFS`)

La finestra del plugin è **ridimensionabile** liberamente da `720×460` fino a `1240×780` px (dimensione iniziale `860×520` px).

---

## 8. Architettura tecnica e motore DSP

### 8.1 Standard ISO 226:2003 (`source/dsp/Iso226.{h,cpp}`)

IsoRoom implementa integralmente la **Tabella 1** dello standard **ISO 226:2003** sulle **29 bande a 1/3 di ottava** da `20 Hz` a `12.5 kHz` (`20`, `25`, `31.5`, `40`, `50`, `63`, `80`, `100`, `125`, `160`, `200`, `250`, `315`, `400`, `500`, `630`, `800`, `1000`, `1250`, `1600`, `2000`, `2500`, `3150`, `4000`, `5000`, `6300`, `8000`, `10000`, `12500 Hz`) con i coefficienti normati $\alpha_f$, $L_U$ e $T_f$.

Per ogni frequenza $f$ e livello di loudness $L_N$ (in phon), il livello di pressione sonora $L_p(f, L_N)$ (in dB SPL) è calcolato tramite le equazioni (1) e (2) dello standard:

$$
A_f = 4.47 \times 10^{-3} \left(10^{0.025 \, L_N} - 1.15\right) + \left[0.4 \times 10^{\left(\frac{T_f + L_U}{10} - 9\right)}\right]^{\alpha_f}
$$

$$
L_p(f, L_N) = \frac{10}{\alpha_f} \log_{10}(A_f) - L_U + 94
$$

- **Interpolazione tra bande**: per qualsiasi frequenza intermedia, $\alpha_f$, $L_U$ e $T_f$ vengono interpolati in spazio $\log_{10}(f)$ tramite spline cubica di Hermite monotona (**PCHIP**), che evita overshoot oscillatori tra i nodi tabellati.
- **Curva differenziale ancorata a `1 kHz`**:

$$
\Delta L(f, L_{\text{ref}}, L_{\text{mon}}) = \left[L_p(f, L_{\text{mon}}) - L_p(1000, L_{\text{mon}})\right] - \left[L_p(f, L_{\text{ref}}) - L_p(1000, L_{\text{ref}})\right]
$$

In questo modo $\Delta L(1000\text{ Hz}) = 0\text{ dB}$ esatti e la compensazione è perfettamente antisimmetrica ($\Delta L(f, A, B) = -\Delta L(f, B, A)$).

- **Mappatura dal volume di ascolto**:

$$
L_{\text{mon,eff}} = \operatorname{clamp}\!\left(L_{\text{ref}} + V_{\text{listen,dB}},\; 20.0,\; 90.0\right)
$$

### 8.2 Flusso del segnale e banco filtri IIR (`source/dsp/ContourFilterBank.{h,cpp}`)

```text
Input ──┬─────────────────────────────────────────────────────────────┐
        │                                                             │
        ├──► [Sub Guard HPF (opz.)] ──► [8x Biquad IIR Cascade] ──┐   │
        │                                                         ▼   │
        └───────────────────────────────────────► [EQ Bypass Mix] ┼──►│
                                                                  │   │
                                                                  ▼   │
                                        [× Output Gain (Listen + Trim)]
                                                                  │   │
                                                                  ▼   ▼
                                                      [Host Bypass Mix] ──► Output
```

#### Specifiche del banco IIR a 8 bande

Le 8 sezioni biquad RBJ operano in **doppia precisione (`double`)** con topologia **Transposed Direct Form II (TDF-II)**, scelta per la stabilità numerica alle basse frequenze anche a `96–192 kHz`:

| Banda | Tipo filtro | Frequenza | Fattore Q |
| --- | --- | --- | --- |
| 1 | Low Shelf | `28 Hz` | `0.65` |
| 2 | Peaking | `55 Hz` | `0.85` |
| 3 | Peaking | `110 Hz` | `0.85` |
| 4 | Peaking | `230 Hz` | `0.80` |
| 5 | Peaking | `480 Hz` | `0.80` |
| 6 | Peaking | `1600 Hz` | `0.85` |
| 7 | Peaking | `4200 Hz` | `0.85` |
| 8 | High Shelf | `9500 Hz` | `0.65` |

#### Fitting e prestazioni real-time

- **Ottimizzazione Gauss-Newton smorzata (8×8)**: ogni volta che cambiano `REFERENCE`, `LISTEN VOL` / `MON LEVEL` o `COMPENSATION`, i guadagni delle 8 bande (`[-24, +24] dB`) sono calcolati su `36` punti log-spaziati tra `20 Hz` e `min(15 kHz, 0.42 · fs)` con 5 iterazioni di Gauss-Newton regolarizzate ($\lambda = 10^{-2}$). L'errore RMS tipico rispetto alla curva teorica ISO 226:2003 su `25 Hz – 12.5 kHz` è inferiore a `0.25 dB` per `80 → 65 phon` e inferiore a `0.45 dB` anche a `80 → 50 phon`.
- **Zero click e zero latenza**:
  - i guadagni delle bande vengono filtrati con costante di tempo `15 ms` aggiornando i coefficienti ogni `32` campioni;
  - il guadagno di uscita (`listenVolume + outputTrim`), `eqBypass` e `bypass` vengono filtrati **campione per campione** (`15 ms`);
  - nessuna allocazione dinamica in `processBlock()`, `ScopedNoDenormals` attivo e **latenza dichiarata pari a `0` campioni**.

---

## 9. Workflow consigliati, headroom e controllo MIDI

### Trasformare IsoRoom in un Monitor Controller fisico via MIDI

1. Inserisci IsoRoom nella **Control Room** o nel **Monitoring FX** della DAW.
2. Associa una manopola rotary (o fader) del tuo controller MIDI al parametro DAW **`Listen Volume`** (`listenVolume`), e un pulsante MIDI al parametro **`EQ Bypass`** (`eqBypass`).
3. Ora puoi controllare il volume di ascolto direttamente dal desk hardware con compensazione ISO 226:2003 automatica e A/B istantaneo.

### Gestione dell'headroom e prevenzione del clipping

- **Con `LINK VOL = ON` (consigliato)**: quando abbassi `LISTEN VOL` (es. `-20 dB`), il boost ISO 226:2003 sui bassi (circa `+6` / `+11 dB` a `50 Hz`) è sempre **inferiore** all'attenuazione globale di `-20 dB`. Di conseguenza il livello di picco in uscita rimane comodamente al di sotto di `0 dBFS` senza rischi di clipping.
- **Quando alzi `LISTEN VOL > 0 dB`** (es. `Loud +8`): tieni d'occhio il meter `OUT` (diventa rosso sopra `-0.5 dBFS`) se il tuo mix è già vicino a `0 dBFS`, perché un guadagno positivo di `+8 dB` può portare in saturazione il DAC. In alternativa, calibra i monitor a un livello di riferimento leggermente più alto (`83–85 phon`) in modo da lavorare quasi sempre in attenuazione (`LISTEN VOL ≤ 0 dB`).
- **Con `LINK VOL = OFF` (modalità manuale)**: poiché `LISTEN VOL` non attenua il segnale digitale, i boost sui bassi potrebbero superare `0 dBFS` su master già limitati. In questo scenario riduci **`CAL TRIM`** (es. `-6` .. `-12 dB`) e compensa sul controller monitor esterno.

### Ascolto in cuffia

Le curve ISO 226:2003 sono definite in campo libero frontale (monitor). In cuffia la compensazione completa al `100 %` può talvolta sembrare leggermente abbondante sull'estremo sub: in quel caso imposta **`COMPENSATION`** tra **`60 %` e `80 %`** e attiva **`SUB GUARD`** intorno a `25–30 Hz`.

---

## 10. Compilazione da sorgente e test C++20

### Prerequisiti

- CMake `3.22+`
- Compilatore C++20 (Clang / Xcode su macOS, MSVC / Visual Studio su Windows, GCC 11+ / Clang su Linux)
- Connessione Internet alla prima configurazione per scaricare JUCE `8.0.17-security` via `FetchContent` (non necessaria se si compilano solo i test DSP con `-DISOROOM_BUILD_PLUGIN=OFF`)

### Solo libreria DSP + test unitari C++20

```bash
cmake -B build -DISOROOM_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build --output-on-failure -C Release -V
```

### Plugin completo JUCE 8

- **macOS Universal (`arm64` + `x86_64`)**:

```bash
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

- **Windows x64**:

```powershell
cmake -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build --output-on-failure -C Release
```

### Suite di test inclusa (`tests/Iso226Tests.cpp`)

La suite CTest verifica 7 scenari automatici su Ubuntu, macOS e Windows:

1. `TableConstantsAndExactNodes` — integrità delle 29 bande ISO 226:2003 e coincidenza esatta sui nodi.
2. `Iso226StandardReferenceValues` — verifica contro i valori pubblicati della curva a `40 phon` (`31.5 Hz – 8 kHz`), ancoraggio a `1 kHz` e monotonicità con i phon.
3. `InterpolationContinuityAndBounds` — continuità e clamping fuori da `[20 Hz, 12.5 kHz]`.
4. `DifferentialContourSymmetry` — zero-delta quando `Ref == Mon`, antisimmetria e ancoraggio `0 dB @ 1 kHz`.
5. `FilterBankFittingPrecision` — accuratezza RMS e di picco del banco IIR a `44.1`, `48`, `96` e `192 kHz`.
6. `FilterBankAudioProcessingAndSubGuard` — risposta misurata su segnali sinusoidali reali, attenuazione del Sub Guard a `15 Hz` e bypass bit-accurate.
7. `ControlRoomListenVolumeCoupling` — mappatura `listenVolumeDb → phon`, attenuazione effettiva a `1 kHz`, boost ISO 226 relativo a `63 Hz` e tenuta dell'attenuazione con `eqBypass`.

---

## 11. Domande frequenti e risoluzione problemi

**Il mix esportato suona troppo carico di bassi o troppo basso di volume.**
IsoRoom era inserito sul Master Bus ed è rimasto attivo durante il render/bounce. Spostalo nella Control Room / Monitoring FX oppure bypassa il plugin prima di esportare.

**Muovendo `MON LEVEL` la manopola non risponde.**
È il comportamento previsto quando **`LINK VOL`** è attivo (`AUTO MON`): in questa modalità il livello di monitoraggio è guidato automaticamente da `REFERENCE + LISTEN VOL`. Per impostarlo manualmente, disattiva `LINK VOL`.

**Vorrei confrontare il suono con e senza compensazione ISO 226 senza cambiare volume.**
Usa il pulsante **`EQ BYPASS`** (in alto a destra nell'interfaccia di IsoRoom) invece del bypass della DAW: `EQ BYPASS` disattiva la sola equalizzazione mantenendo identica l'attenuazione impostata su `LISTEN VOL`.

**Su macOS la DAW non vede il plugin o mostra un avviso di sviluppatore non identificato.**
Esegui il comando `xattr -dr com.apple.quarantine` indicato nella [Sezione 2](#2-formati-supportati-e-installazione) e riavvia la DAW per forzare la scansione AU/VST3.

**Le mie casse nearfield da 5" distorcono leggermente sui sub a volumi molto bassi.**
Attiva **`SUB GUARD`** e imposta **`SUB GUARD HPF`** intorno a `35–45 Hz` (in base al limite inferiore dei tuoi monitor), oppure riduci `COMPENSATION` a `75–85 %`.

---

## Licenza

IsoRoom è distribuito con licenza **GNU General Public License v3.0 (GPLv3)**, compatibile con la licenza open-source di JUCE 8.
