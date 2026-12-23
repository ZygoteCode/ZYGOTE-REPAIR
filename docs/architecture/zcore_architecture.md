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
   Le raffiche di vento sporgono al più di 16 dB dalla mediana di ciò che De-Wind toglie, il soffio di una P di 23 e oltre. Sopra 18 dB si cercano prima le esplosive, poi di nuovo il vento in ciò che resta: la
   rete del vento toglierebbe anche quelle, e la diagnosi sarebbe sbagliata.
2. La misura diventa una gravità da 0 a 1 con quattro punti (niente, lieve, chiaro, forte) presi da voci pulite e da difetti graduati.
3. Le impostazioni seguono dalla misura, non solo dalla presenza: 28 dB di distanza dal rumore chiedono un'altra riduzione che 40.
4. La catena proposta si esegue per intero una volta: latenza vera, carico misurato su quel computer, e la stessa misura sul risultato. Ciò che
   l'interfaccia mostra come "dopo" è questo, non una previsione.

Rumore, stanza, respiri, bocca e sibilanti appartengono anche a una registrazione buona: se sono lievi l'assistente li mostra ma non li spunta. Nulla
cambia finché l'utente non preme APPLY: un solo passo per l'annullamento, impostazioni di prima nell'altro slot A/B. Misure:
[assistant_results](../validation/assistant_results.md).

**Voce o musica?** La rete del rumore, addestrata a sentire voci di ogni genere, dà probabilità zero a batteria e piatti: se nessuno parla (e il rumore sta almeno 20 dB sotto, perché in un rumore
forte può perdere una voce vera) l'assistente misura come musica da solo. Una chitarra invece passa per voce: qui l'indizio è l'altezza, ferma per più del 70 % del tempo (voci: al massimo 53 %).
Un robot supera quella soglia anche lui, quindi l'assistente non decide: consiglia di impostare *Content* su Music. Provato su 96 voci fino a −5 dB dal rumore: mai prese per musica.

## Registrazioni che non sono come le altre

Un modulo tarato su voci pulite a livello normale può fallire in silenzio su registrazioni del tutto comuni. Ognuno di questi casi è stato trovato misurando, e ognuno ha un test:

| Registrazione | Che cosa succedeva | Che cosa succede ora |
|---|---|---|
| tagli e silenzio digitale | ronzio e rientri scritti nel silenzio; vento e reti fuori strada per secondi | un silenzio non insegna nulla e resta silenzio |
| molto bassa (−30, −50 dB) | De-Plosive perdeva due terzi dell'effetto | il livello della voce si corregge al primo decimo di secondo |
| offset costante | quasi ogni modulo dimezzato | tolto prima dei moduli, rimesso dopo (o tolto davvero con De-Hum) |
| un solo canale pieno | De-Hum e De-Wind quasi fermi | il canale vuoto non ha voce in capitolo |
| 88-192 kHz da file a 48 | De-Click e De-Crackle fermi | il motore degli impulsi lavora fra 44 e 88 kHz |
| nate a 16 o 8 kHz, ricampionate, passate per un MP3 | De-Clip, De-Click e De-Crackle non trovavano niente | l'analisi comune misura dove finisce la banda; livello di taglio cercato nella densità, motore degli impulsi a 24 o 12 kHz |
| sussurro | De-Breath abbassava le parole, la rete le toglieva | riconosciuto: nessuna altezza in tutto il tempo attivo |
| due persone sui due lati | una risposta sola per entrambe | *Dual Mono* dà a ogni lato il suo motore; l'assistente lo propone da solo |
| musica (batteria, chitarra, band) | De-Noise toglieva le note tenute, De-Reverb le cancellava; l'assistente proponeva vento, plosive e respiri | *Content: Music*: conta come rumore solo ciò che perde la fase, niente predizione; l'assistente salta i moduli che ascoltano una bocca |
| riproduzione che parte a metà parola | la prima sillaba si abbassava di 5 dB | la prima stima del rumore sta nelle valli fra le armoniche |

Come ultima difesa, se un filtro impazzisse (uscita oltre 16 volte il fondo scala e 32 volte l'ingresso) si sente subito l'originale e la catena riparte; la vista Performance lo dice.
Un test casuale (`[soak]`: impostazioni, blocchi, frequenze, ingressi guasti, reti) cerca di farlo accadere e non deve riuscirci.

## Orologio e grafo dei difetti

Ogni tempo è espresso in campioni dell'**orologio d'ingresso**. Un evento trovato da un modulo a valle si confronta quindi con
quelli trovati a monte senza conoscere le latenze. Il registro è un anello di 1024 eventi scritto solo dal thread audio; altri
thread leggono con un contatore, senza bloccare.

## Aggiungere un modulo

1. `Source/DSP/Modules/X.{h,cpp}` con una delle due interfacce;
2. una riga in `ModuleFactory.cpp` e una in `Source/DSP/CMakeLists.txt`;
3. i parametri in `ParameterTable.def`;
4. test: il difetto scende, il segnale sano resta identico, nessuna allocazione, più frequenze di campionamento.
