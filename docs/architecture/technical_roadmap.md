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
| M28 | persone vere e riprese vere: schiocchi e respiri segnati da altri, riprese tagliate e passate da un gate, De-Bleed che sente la side-chain, stanze e vento nuovi; versione 0.4.0 | fatto: [addestramento](../machine_learning/training_strategy.md), [studio](../research/verso_la_0.4.0.md), [misure](../validation/module_results.md) |

## Decisioni prese e perché

- **Una sola trasformata per tutti i moduli spettrali**: la latenza non si somma.
- **Una tabella unica dei parametri**: niente disallineamenti fra motore, plug-in, documenti.
- **Un modello per problema**: nessuna rete unica per tutti i difetti.
- **Reti piccole con motore proprio nel tempo reale**, grandi solo in thread separato.
- **Peso dei dati**: i pesi distribuiti vengono solo da dati con licenza compatibile (CC0, CC BY, BSD, MIT, ODbL).

## Problemi noti

- Nessuna prova d'ascolto con un gruppo di persone e nessuna prova in una DAW reale finora. Il materiale per l'ascolto cieco è pronto ([listening_tests](../validation/listening_tests.md)). I voti di questi documenti sono stime di due modelli.
- **De-Reverb resta il punto più debole.** In una stanza spoglia arriva a 2,9 di voto, la voce asciutta sta a 3,8. Con le stanze nuove e quasi due ore di addestramento è salito di 0,04 in *Balanced*, 0,06 in *Studio* e 0,09 in *Live*: a questa rete, più minuti e più stanze non bastano più. Da provare sono una rete più grande e più futuro.
- **De-Wind** nelle raffiche forti arriva a 3,34 in Balanced (0.3: 3,25); un modello fuori linea molto più grande sta mezzo punto sopra. In Live le raffiche forti restano com'erano (2,74), e il vento dei telefoni, di cui ora se ne va quasi il doppio, costa 0,11 dB di voce in più.
- **Mouth De-Click**: uno schiocco vero su cinque non si trova o non scende di 10 dB. Sotto una parola non si toglie niente: né noi né i dati segnati a mano dicono dove sta lo schiocco e dove la voce. Di rado scambia per uno schiocco il soffio di una T alla fine di una parola, e lo assottiglia.
- **De-Breath in Live** abbassa metà dei respiri: 5 ms non bastano per distinguerne uno da una h.
- **Una band che rientra in una stanza**, con De-Bleed e De-Reverb insieme: voto 2,76 su 16 scene, la 0.3 stava a 2,88. In cambio si perde metà della voce di allora (0,45 dB invece di 0,86) e le parole si capiscono uguale.
- **De-Bleed senza side-chain** è fermo alla rete della 0.2. Quella nuova ha imparato con le guide; per farla migliore anche senza serve un addestramento suo.
- **De-Bleed dietro un gate** conosce la strada del suono solo dalle parole: 9 dB invece di 27. Senza side-chain non distingue due voci alla stessa distanza. Se nella side-chain c'è anche la voce, 10 dB sotto la musica, il rientro cala di 9 dB invece di 27.
- **Studio** costa 85 ms la prima rete e 64 ogni altra: per il missaggio, non per parlare. Il carico delle versioni 0.3 e 0.4 non è stato rimisurato.
- Di una risata o di una tosse che sta da sola De-Noise perde il 2-3 %. Un sussurro su otto si allontana dalla voce pulita di 3 dB più che con la 0.2.1.
- De-Clip, tagli pesanti (6 dB): sull'intelligibilità un concorrente resta avanti. De-Click scambia di rado un colpo di voce fortissimo per un click.
- Le esplosive sono state misurate solo con turbolenza calcolata, di due tipi.
- Togliere una stanza alla musica rende poco (+0,4 dB, PESQ +0,22), e solo in Balanced e Studio. In musica con cassa De-Wind e De-Plosive non vanno usati.
- I due giudici conoscono il parlato, non il canto né il sussurro.

## Dopo la 0.4.0

**Il piano della 0.5.0 è scritto:** [Verso la 0.5.0: Studio MAX](../research/verso_la_0.5.0.md), 30 dicembre 2026. Le misure di quel giorno cambiano due punti di questo elenco: un secondo di futuro non serve, ne basta un quarto; e il bersaglio di De-Reverb va reso più asciutto, non meno (con la coda di oggi il riferimento stesso prende mezzo voto in meno della voce asciutta). Aspetta le decisioni del proprietario.

In ordine di quanto può rendere, dalle misure di questa versione:

1. **Ascolto**, su registrazioni rovinate dal vero: può cambiare tutto l'ordine che segue.
2. **Reti più grandi per De-Reverb e De-Wind**, in una qualità che serve solo a esportare: circa un secondo di futuro, dieci volte i calcoli, sempre sul processore. È la sola strada rimasta verso i modelli fuori linea: con le reti di oggi la notte della 0.4 ha reso da 0 (De-Noise) a 0,2 punti (De-Bleed, De-Wind).
3. **De-Reverb**: un bersaglio che tiene le prime riflessioni quando la voce è lontana (non provato: cambia il significato di *Amount*).
4. **Esami con difetti veri**: di stanze, rumori e vento abbiamo registrazioni, di riprese rovinate dal vero con la loro versione buona nessuna.
5. **Schiocchi sotto le parole**: servono registrazioni con due microfoni, o uno schiocco posato su una voce pulita.
6. Prove nelle DAW più usate, e il carico di Studio con più reti insieme.
7. Un giudice che conosca il canto.
8. Musica: la rete di De-Reverb per gli strumenti è ancora quella della 0.2.
