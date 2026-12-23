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

## Decisioni prese e perché

- **Una sola trasformata per tutti i moduli spettrali**: la latenza non si somma.
- **Una tabella unica dei parametri**: niente disallineamenti fra motore, plug-in, documenti.
- **Un modello per problema**: nessuna rete unica per tutti i difetti.
- **Reti piccole con motore proprio nel tempo reale**, grandi solo in thread separato.
- **Peso dei dati**: i pesi distribuiti vengono solo da dati con licenza compatibile (CC0, CC BY, BSD, MIT, ODbL).

## Problemi noti

- Nessuna prova d'ascolto con un gruppo di persone e nessuna prova in una DAW reale finora. Il materiale per l'ascolto cieco è pronto ([listening_tests](../validation/listening_tests.md)).
- Vento ed esplosive sono stati misurati con turbolenza sintetica di due tipi, mai con vento registrato dal vero.
- Il gate cieco di De-Bleed non distingue i colpi acuti dalle consonanti: senza side-chain conviene la rete.
- In *Live* De-Bleed con riferimento rende meno (finestra asimmetrica), e ogni rete ha bisogno del DSP accanto.
- Mouth De-Click aiuta poco in stanze riverberanti: la coda del click non è più un click.
- Togliere una sala dalla musica rende poco (+0,5…+0,7 dB); in musica con cassa De-Wind e De-Plosive non vanno usati.

## Dopo la 0.1.0

1. Prove d'ascolto, poi correzioni dove l'orecchio smentisce le misure.
2. Prove nelle DAW più usate.
3. Vento vero, voci di altre lingue, più rumori: i dati contano più di altre ore di addestramento.
4. Una rete per il clipping, dove un concorrente ha un PESQ migliore nonostante un errore più alto.
