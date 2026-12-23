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
| M6 | De-Noise | DSP fatto; rete in addestramento |
| M7 | De-Hum, De-Click | DSP fatto |
| M8 | De-Ess, De-Plosive, Mouth De-Click | DSP fatto |
| M9 | De-Reverb | DSP fatto; rete in coda |
| M10 | De-Breath, De-Wind | DSP fatto |
| M11 | De-Clip, De-Crackle | DSP fatto |
| M12 | De-Bleed | DSP fatto |
| — | confronto DSP contro prodotti installati, chiusura dei divari | fatto (risultati con i nomi solo in locale) |
| M13 | Z-ML Lab: difetti sintetici, addestramento su RTX 2060, una notte in tutto (circa 8 ore) | in corso: rumore, poi riverbero, vento con esplosive, bleed |
| M14 | inferenza nel plug-in: motore proprio in tempo reale, esportazione ONNX per la verifica | fatto; ONNX Runtime dentro il plug-in non serve |
| M15 | Z-ORCHESTRA: motore e vista di instradamento | fatto |
| M16 | ZARA, assistente: propone e spiega, non applica da solo | fatto |
| M17 | interfaccia nello stile ZYGOTE | fatto |
| M18 | almeno 300 preset, ognuno verificato su audio | in corso: mancano quelli con le reti |
| M19 | validazione completa e combinazioni | combinazioni e robustezza fatte, tabella finale dopo le reti |
| M20 | ottimizzazione del costo | fatto quanto serve (nuclei SSE2/AVX2, trasformata comune) |
| M21 | compatibilità con gli host | parziale: host di prova, nessuna DAW reale |
| M22 | versione 0.1.0 | dopo le reti |

## Decisioni prese e perché

- **Una sola trasformata per tutti i moduli spettrali**: la latenza non si somma.
- **Una tabella unica dei parametri**: niente disallineamenti fra motore, plug-in, documenti.
- **Un modello per problema**: nessuna rete unica per tutti i difetti.
- **Reti piccole con motore proprio nel tempo reale**, grandi solo in thread separato.
- **Peso dei dati**: i pesi distribuiti vengono solo da dati con licenza compatibile (CC0, CC BY, BSD, MIT, ODbL).

## Problemi noti

- Il gate cieco di De-Bleed non distingue i colpi acuti dalle consonanti.
- In *Live* De-Bleed con riferimento rende meno (finestra asimmetrica).
- De-Reverb a un canale resta lontano dal suo tetto teorico: è il candidato principale per una rete.
- Nessuna prova d'ascolto e nessuna prova in una DAW reale finora.
