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
| M27 | niente resti sotto la voce: dieci reti nuove con un'altra perdita, preset scelti dal voto stimato di chi ascolta, difetti trovati nelle catene; versione 0.3.0 | fatto: [addestramento](../machine_learning/training_strategy.md), [preset](../validation/preset_results.md) |
| M28 | persone vere e riprese vere: schiocchi e respiri segnati da altri, riprese tagliate e passate da un gate, De-Bleed che sente la side-chain, stanze e vento nuovi; versione 0.4.0 | codice fatto; reti da addestrare: [addestramento](../machine_learning/training_strategy.md), [studio](../research/verso_la_0.4.0.md) |

## Decisioni prese e perché

- **Una sola trasformata per tutti i moduli spettrali**: la latenza non si somma.
- **Una tabella unica dei parametri**: niente disallineamenti fra motore, plug-in, documenti.
- **Un modello per problema**: nessuna rete unica per tutti i difetti.
- **Reti piccole con motore proprio nel tempo reale**, grandi solo in thread separato.
- **Peso dei dati**: i pesi distribuiti vengono solo da dati con licenza compatibile (CC0, CC BY, BSD, MIT, ODbL).

## Problemi noti

- Nessuna prova d'ascolto con un gruppo di persone e nessuna prova in una DAW reale finora. Il materiale per l'ascolto cieco è pronto ([listening_tests](../validation/listening_tests.md)).
- **Studio** ha reti proprie per De-Noise, De-Reverb e, dalla 0.3, De-Wind. Costano 85 ms la prima e 64 ogni altra: per il missaggio, non per parlare. Dalla 0.3 rispondono una volta per frame invece di due; il carico non è stato rimisurato.
- **La voce persa è calata poco.** De-Noise in Balanced da 1,61 a 1,53 dB nel confronto (rumore da leggero a più forte della voce), da 0,85 a 0,61 con un rumore medio; in Live sale da 2,12 a 2,29. Ciò che è migliorato molto è il fondo. Dei due giudici solo NISQA lo premia, UTMOS resta fermo.
- **De-Wind**: nelle raffiche forti 3,25 di voto in Balanced (0.2.1: 3,20) e 3,41 in Studio; in Live resta la rete della 0.2.
- **De-Reverb** in una stanza spoglia arriva a 2,8, la voce asciutta sta a 4,0. Il volume scende con la stanza, fino a 5 dB, e niente lo compensa.
- **Mouth De-Click** ha imparato da schiocchi calcolati, e quelli veri sono un'altra cosa: [studio](../research/rumori_di_bocca.md).
- **De-Bleed** è quello della 0.2.1: le due reti nuove hanno perso.
- Un sussurro su otto si allontana dalla voce pulita di 3 dB più che con la 0.2.1; in media ne va perso quanto prima (circa 0,6 dB, in Studio da 0,3 a 0,4).
- Di una risata o di una tosse che sta da sola De-Noise perde il 2-3 % (misura rifatta il 27 dicembre 2026 su 32 clip pulite; la prima, "metà", contava anche rumori veri).
- De-Clip, tagli pesanti (6 dB): sull'intelligibilità un concorrente resta avanti. De-Noise e De-Wind: davanti c'è un modello molto più grande che lavora fuori linea sulla scheda video; per De-Noise in Studio di poco.
- Mouth De-Click nelle stanze aiuta (PESQ +0,15), ma la metà che all'asciutto.
- De-Click scambia di rado un colpo di voce fortissimo per un click.
- Le esplosive sono state misurate solo con turbolenza sintetica di due tipi; il vento anche con registrazioni vere.
- Senza side-chain De-Bleed non distingue due voci alla stessa distanza, e in una registrazione su quattro con una seconda voce vicina non toglie quasi niente: dove la 0.1 toglieva da 1 a 3 dB, ma consumava anche le voci nelle stanze. In media le due sono pari.
- Togliere una stanza alla musica rende poco (+0,4 dB, PESQ +0,22), e solo in Balanced e Studio. In musica con cassa De-Wind e De-Plosive non vanno usati.

## Dopo la 0.3.0

Il piano, con i dati da prendere e le prove che decidono, è in [verso_la_0.4.0](../research/verso_la_0.4.0.md) (29 dicembre 2026). In ordine di quanto manca:

1. **Ascolto**, su registrazioni rovinate dal vero: può cambiare tutto l'ordine che segue.
2. **De-Reverb**: stanze più varie, sorteggiate per ambiente, più minuti (migliorava ancora all'ultimo), volume compensato.
3. **De-Wind**: vento registrato, oggi 84 minuti in tutto; in Live un'altra strada.
4. **De-Bleed**: la rete deve sentire anche il side-chain. È la causa trovata, non i minuti.
5. **Mouth De-Click con bocche vere**: il [progetto](../research/rumori_di_bocca.md) dice dati, rete, giudice e minuti; i primi passi non chiedono la scheda.
6. **De-Noise**: niente altri minuti con la ricetta di oggi; prima si misura quanto perde delle voci urlate.
7. Senza scheda: De-Click insieme a Mouth De-Click, il motore nuovo di De-Ess, l'assistente sui rumori di bocca.
8. Un giudice che conosca il canto e il sussurro: NISQA e UTMOS conoscono il parlato.
9. Prove nelle DAW più usate, e il carico di Studio con più reti insieme.
10. Musica: la rete di De-Reverb per gli strumenti è ancora quella della 0.2.
