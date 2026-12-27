# Roadmap tecnica

Ordine di lavoro: **prima il DSP di ogni modulo al suo meglio, poi le reti**, che devono migliorare una base già buona e non
coprirne i difetti. Una rete entra solo dove le misure mostrano che serve.

| Tappa | Contenuto | Stato |
|---|---|---|
| M0 | repository, toolchain, dipendenze fissate | fatto |
| M1 | prodotti concorrenti: [competitive_analysis](../research/competitive_analysis.md) | fatto, da completare con i test diretti |
| M2 | letteratura: [scientific_literature](../research/scientific_literature.md) | fatto |
| M3 | problemi degli utenti: [user_pain_points](../research/user_pain_points.md) | fatto |
| M4 | Z-CORE: piano, fusione spettrale, anticipo gratuito, grafo dei difetti | fatto |
| M5 | fondamenta DSP: FFT, finestre asimmetriche, modelli AR, solutori a banda, predittore multi-frame | fatto |
| M6 | De-Noise | fatto, DSP e rete |
| M7 | De-Hum, De-Click | DSP fatto |
| M8 | De-Ess, De-Plosive, Mouth De-Click | fatto; De-Plosive anche con la rete del vento |
| M9 | De-Reverb | fatto, DSP e rete una sopra l'altra |
| M10 | De-Breath, De-Wind | fatto; De-Wind con rete |
| M11 | De-Clip, De-Crackle | DSP fatto |
| M12 | De-Bleed | fatto; rete accanto al riferimento, o da sola senza |
| — | confronto DSP contro prodotti installati, chiusura dei divari | fatto (risultati con i nomi solo in locale) |
| M13 | Z-ML Lab: difetti sintetici, addestramento su RTX 2060, una notte in tutto (circa 8 ore) | fatto: rumore 227 min, riverbero 168, vento con esplosive 66, bleed 27 |
| M14 | inferenza nel plug-in: motore proprio in tempo reale, esportazione ONNX per la verifica | fatto; ONNX Runtime dentro il plug-in non serve |
| M15 | Z-ORCHESTRA: motore e vista di instradamento | fatto |
| M16 | ZARA, assistente: propone e spiega, non applica da solo | fatto |
| M17 | interfaccia nello stile ZYGOTE | fatto |
| M18 | almeno 300 preset, ognuno verificato su audio | fatto: [preset_results](../validation/preset_results.md) |
| M19 | validazione completa e combinazioni | fatto: [moduli](../validation/module_results.md), [combinazioni](../validation/combination_results.md), [assistente](../validation/assistant_results.md), [voci insolite](../validation/voice_results.md) |
| M20 | ottimizzazione del costo | fatto quanto serve (nuclei SSE2/AVX2, trasformata comune) |
| M21 | compatibilità con gli host | parziale: host di prova, nessuna DAW reale |
| M22 | versione 0.1.0 | fatto |
| M23 | reti nuove, addestrate in una notte (625 minuti): Balanced e Live, De-Clip e bocca, strumenti; confronto allargato con altri prodotti | fatto: [addestramento](../machine_learning/training_strategy.md) |
| M24 | reti a 44,1-192 kHz come a 48, a turno, e insieme quando sono della stessa famiglia | fatto: [motore](realtime_engine.md), [inferenza](neural_inference.md) |
| M25 | versione 0.2.0 | fatto |
| M26 | reti di Studio per De-Noise e De-Reverb, due risposte per frame; versione 0.2.1 | fatto: [addestramento](../machine_learning/training_strategy.md), [inferenza](neural_inference.md) |

## Decisioni prese e perché

- **Una sola trasformata per tutti i moduli spettrali**: la latenza non si somma.
- **Una tabella unica dei parametri**: niente disallineamenti fra motore, plug-in, documenti.
- **Un modello per problema**: nessuna rete unica per tutti i difetti.
- **Reti piccole con motore proprio nel tempo reale**, grandi solo in thread separato.
- **Peso dei dati**: i pesi distribuiti vengono solo da dati con licenza compatibile (CC0, CC BY, BSD, MIT, ODbL).

## Problemi noti

- Nessuna prova d'ascolto con un gruppo di persone e nessuna prova in una DAW reale finora. Il materiale per l'ascolto cieco è pronto ([listening_tests](../validation/listening_tests.md)).
- **Studio** ha reti proprie solo per De-Noise e De-Reverb. Costano 85 ms, e il 21 e 27 % di un core invece di 6 e 11 %: per il missaggio, non per parlare.
- Di una risata o di una tosse che sta da sola De-Noise perde il 2-3 % (misura rifatta il 27 dicembre 2026 su 32 clip pulite; la prima, "metà", contava anche rumori veri).
- De-Clip, tagli pesanti (6 dB): sull'intelligibilità un concorrente resta avanti. De-Noise e De-Wind: davanti c'è solo un modello molto più grande che lavora fuori linea sulla scheda video.
- Mouth De-Click nelle stanze aiuta (PESQ +0,15), ma la metà che all'asciutto.
- De-Click scambia di rado un colpo di voce fortissimo per un click.
- Le esplosive sono state misurate solo con turbolenza sintetica di due tipi; il vento anche con registrazioni vere.
- Senza side-chain De-Bleed non distingue due voci alla stessa distanza, e in una registrazione su quattro con una seconda voce vicina non toglie quasi niente: dove la 0.1 toglieva da 1 a 3 dB, ma consumava anche le voci nelle stanze. In media le due sono pari.
- Togliere una stanza alla musica rende poco (+0,4 dB, PESQ +0,22), e solo in Balanced e Studio. In musica con cassa De-Wind e De-Plosive non vanno usati.

## Dopo la 0.2.1

1. Prove d'ascolto, poi correzioni dove l'orecchio smentisce le misure.
2. Prove nelle DAW più usate.
3. Reti Studio anche per vento e rientri, se l'ascolto dice che quelle di De-Noise e De-Reverb valgono la latenza.
4. Risate, tosse e pianto: più scene in cui stanno da soli.
5. Fischi fissi (bobine, monitor): nelle pause la rete ne toglie da 28 a 42 dB (la 0.1 da 15 a 20), ma sotto la voce il DSP, che conosce ogni bin, fa ancora meglio: unire i due.
