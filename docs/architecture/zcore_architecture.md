# Architettura di Z-CORE

Z-CORE è il motore comune ai dodici moduli: decide l'ordine, fonde ciò che si può fondere, tiene i conti della latenza e
condivide un'unica analisi. Codice: `Source/DSP/Engine/RepairEngine.{h,cpp}`. La libreria DSP non dipende da JUCE; il
plug-in è un guscio sottile sopra di essa.

```
ingresso ──┬──────────────── copia ritardata (bypass, Delta, Gain Match, misure) ─────────────┐
           │                                                                                  │
           ├─► analisi forense (una volta) ─► frame della voce, grafo dei difetti             │
           │                                                                                  │
           └─► catena prima ─► [corsia A ∥ corsia B] ─► catena dopo ─► Ceiling ─► uscita ◄────┘
```

## I sottosistemi e dove vivono

| Sigla | Compito | Stato | Dove |
|---|---|---|---|
| ZAFE | analisi forense: livello, rumore per banda, voce, altezza, armoniche, sibilanza, respiro, attacchi, coerenza | attivo | `Analysis/VoiceAnalyzer` |
| ZDGM | grafo dei difetti: eventi con tipo, inizio, durata, severità, fiducia, banda, canale, riparato o no | attivo | `Analysis/EventLog` |
| ZRSM | scelta della strategia: metodo per modulo secondo parametri, anticipo disponibile e qualità | attivo, dentro i moduli | `Modules/*::configure` |
| ZMCM | matrice di coordinazione fra moduli | attivo come regole di ordine e fusione | [module_coordination.md](module_coordination.md) |
| ZQRE | controlli di qualità: valori finiti, nessun cambio senza difetto, nessuna potenza aggiunta | attivo, dentro i moduli e nei test | moduli, `Tests/` |
| ZAME | motore dei modelli neurali: pesi, controlli, versioni, ripiego sul DSP | attivo | [neural_inference.md](neural_inference.md), `Neural/`, `Source/Models` |
| ZARA | assistente: misura, propone, spiega, verifica la propria proposta | attivo | `Assistant/RepairAssistant`, più sotto |
| ZRLE | tempo reale e latenza | attivo | [realtime_engine.md](realtime_engine.md) |
| ZVME | misure: solo valori misurati | attivo | `RepairEngine::Telemetry` |

## Interfacce dei moduli

Due tipi, scelti dalla natura del difetto:

- **`TimeModule`**: lavora sul segnale (De-Clip, De-Click, De-Crackle, De-Hum, De-Plosive, Mouth De-Click, De-Breath, De-Ess
  Wide/Split). `configure()` riceve l'anticipo già disponibile gratis e restituisce la propria latenza.
- **`SpectralModule`**: lavora su frame di spettro (De-Wind, De-Plosive, De-Bleed, De-Noise, De-Reverb, De-Ess Spectral/Hybrid). Moduli
  spettrali vicini nella catena formano **un solo stadio** con una sola trasformata.

De-Ess e De-Plosive hanno entrambe le forme: la modalità scelta decide quale entra nel piano.

Il motore, non il modulo, gestisce: guadagno d'ingresso e d'uscita, Mix, Bypass, Solo, Listen (*Removed*: ciò che viene tolto;
*Detector*: ciò che il rilevatore sente), modalità dei canali (Linked, Dual Mono, Mid/Side, solo Mid, solo Side). Un modulo
nuovo li ottiene senza scrivere codice.

## Una sola tabella dei parametri

`Engine/ParameterTable.def` è l'unica fonte: da quella nascono enumerazione, descrittori, parametri del plug-in, chiavi del
renderer offline, pannelli dell'interfaccia e documentazione. Aggiungere un parametro è una riga.

## L'assistente (ZARA)

Tiene gli ultimi 12 secondi d'ingresso in un anello scritto dal thread audio con campioni atomici: nessuno aspetta nessuno. L'analisi gira su
una copia, in un thread a bassa priorità, con **motori propri**; il plug-in in ascolto non se ne accorge.

1. Un tipo di difetto dopo l'altro, nell'ordine della catena: il rilevatore del suo modulo lo misura **sulla registrazione già riparata dai
   passi precedenti**. Così il crackle non passa per click, il rumble per rumore, i picchi tagliati per rumori di bocca. Due eccezioni:
   il crackle prima dei click, e la stanza prima del rumore, che ne coprirebbe la fine della coda.
2. La misura diventa una gravità da 0 a 1 con quattro punti (niente, lieve, chiaro, forte) presi da voci pulite e da difetti graduati.
3. Le impostazioni seguono dalla misura, non solo dalla presenza: 28 dB di distanza dal rumore chiedono un'altra riduzione che 40.
4. La catena proposta si esegue per intero una volta: latenza vera, carico misurato su quel computer, e la stessa misura sul risultato. Ciò che
   l'interfaccia mostra come "dopo" è questo, non una previsione.

Rumore, stanza, respiri, bocca e sibilanti appartengono anche a una registrazione buona: se sono lievi l'assistente li mostra ma non li spunta. Nulla
cambia finché l'utente non preme APPLY: un solo passo per l'annullamento, impostazioni di prima nell'altro slot A/B. Misure:
[assistant_results](../validation/assistant_results.md).

## Orologio e grafo dei difetti

Ogni tempo è espresso in campioni dell'**orologio d'ingresso**. Un evento trovato da un modulo a valle si confronta quindi con
quelli trovati a monte senza conoscere le latenze. Il registro è un anello di 1024 eventi scritto solo dal thread audio; altri
thread leggono con un contatore, senza bloccare.

## Aggiungere un modulo

1. `Source/DSP/Modules/X.{h,cpp}` con una delle due interfacce;
2. una riga in `ModuleFactory.cpp` e una in `Source/DSP/CMakeLists.txt`;
3. i parametri in `ParameterTable.def`;
4. test: il difetto scende, il segnale sano resta identico, nessuna allocazione, più frequenze di campionamento.
