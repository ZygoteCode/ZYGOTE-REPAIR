# Verso la 0.4.0: che cosa manca, perché, e con quali dati

Studio, 29 dicembre 2026, mattina. Sono stati letti i risultati della 0.3.0, i registri della notte di addestramento, il codice, le pagine dei dataset e l'indice dei loro archivi. Il proprietario ha poi autorizzato i download e il lavoro; il testo resta com'era, con l'esito qui sotto.

## 0. Che cosa ne è venuto fuori (stessa giornata, prima dell'addestramento)

| Idea dello studio | Esito |
|---|---|
| De-Bleed: la rete riceve microfono e residuo | **no** come seconda versione da cui prendere (voto 3,33 contro 3,47): ogni centesimo preso dal microfono riportava dentro il rientro. **Sì** come guida che non entra nell'uscita: 3,45 in otto minuti, voce persa dimezzata |
| De-Reverb: stanze per ambiente | fatto: 66 ambienti invece di 36, nove tenuti fuori per l'esame |
| De-Reverb: volume compensato | fatto, *Keep Level*, acceso di fabbrica |
| De-Reverb: bersaglio più lungo per voci lontane | non provato: il riferimento cambierebbe con la distanza, e con esso il significato di *Amount* |
| De-Reverb: percorso della stanza stimato dalla rete | provato a tavolino e lasciato: con la voce vera al posto della stima il tetto è 3,04 contro 3,00 |
| Mouth De-Click: tono di stanza e parte alta | superato: un rilevatore di schiocchi interi, che scendono al livello della stanza banda per banda. Schiocchi veri abbassati di 10 dB: dal 21 al 74 % |
| De-Click e Mouth De-Click insieme | con i nuovi rilevatori la catena toglie quanto Mouth De-Click da solo; una regola in più peggiorava |
| De-Ess 0.6 | fatto; uguale al plug-in fratello entro 3·10⁻⁶ |
| De-Noise: quanto perde delle urla | quasi niente (0,6–1,7 dB a 12 dB di rumore): non era un buco |
| De-Noise: "la ricetta è arrivata in fondo" | **sbagliato**: era tenuta ferma da un limite che nessuna rete poteva tenere ([addestramento](../machine_learning/training_strategy.md)). Rientra nel piano |
| Vento della Nuova Zelanda, registratori di Černobyl' e del Baltico | lasciati: 4,4 ore vengono da telefoni all'aperto (DCASE 2018) e dal Wind Noise Database |
| De-Breath su respiri veri | non era nello studio: il modulo ne abbassava la metà, ora tre su quattro |

**Trovato mentre si scrivevano i test, e più grave di tutto il resto:** su una traccia tagliata a silenzio, o passata da un gate, De-Bleed non toglieva più niente per minuti, e il dither di una traccia muta davanti alla ripresa faceva lavorare male tutte le reti per 40 secondi. Nessun esame lo mostrava, perché tutte le registrazioni di prova cominciano con la voce e non si fermano mai
([dsp_formulation 8](../mathematics/dsp_formulation.md), [neural_inference](../architecture/neural_inference.md)). **Lezione:** ogni esame ora ha anche la stessa ripresa con silenzio davanti, tagliata a metà e dietro un gate.

Segni: **[misurato]** sulla 0.3.0; **[registro]** letto nei registri di addestramento; **[codice]** letto nei sorgenti; **[letto]** nella fonte indicata; **[idea]** nostra, senza prova.

## 1. Quanto manca

Punti di voto (da 1 a 5, media di NISQA 2.0 e UTMOS) fra la nostra uscita e la voce pulita, stesse registrazioni di [module_results](../validation/module_results.md) e dell'[addestramento](../machine_learning/training_strategy.md) **[misurato]**.

| Modulo | Live | Balanced | Studio | |
|---|---|---|---|---|
| De-Wind, vento registrato | 1,39 | 0,87 | 0,71 | il vento calcolato è quasi risolto: 0,38, 0,08, 0,04 |
| De-Reverb | 1,28 | 0,78 | 0,69 | 25 dei suoi 42 preset con un voto finiscono sotto 3 |
| De-Bleed, con side-chain | 1,05 | 0,60 | 0,60 | senza side-chain: da 2,66 a 3,15 su otto registrazioni |
| De-Noise | 0,52 | 0,29 | 0,20 | |
| De-Clip | 0,19 | 0,11 | 0,11 | |
| De-Plosive | 0,12 | 0,02 | 0,02 | |
| Mouth De-Click | – | – | – | i due giudici non sentono gli schiocchi: [studio](rumori_di_bocca.md) |

I due punti deboli sono quindi le stanze e il vento vero, poi i rientri. Mouth De-Click è il meno conosciuto, non per forza il peggiore: su schiocchi veri non è mai stato misurato.

## 2. Perché

**De-Bleed: la rete non sente il side-chain. [codice]** Il filtro usa il riferimento, poi la rete pulisce ciò che resta, ma riceve solo il microfono (`DeBleed.cpp`, `answerWhereItLeaks`), e ha imparato da registrazioni senza riferimento (`mixer.py`, `make_bleed`). Deve quindi indovinare che cosa sia il rientro anche quando il plug-in lo sa. La ricetta della 0.3 in Balanced
le ha fatto tenere più voce (buchi da 0,37 a 0,26) e lasciare più rientro (velo da 0,45 a 0,51) **[registro]**: il voto è sceso. Non erano i minuti. Nella cancellazione d'eco, che è lo stesso problema, alla gara di ICASSP 2021 le reti che ricevono il riferimento, da sole o dopo un filtro lineare, hanno superato di molto i metodi classici, e ha vinto una mista **[letto: [Cutler et al. 2021](https://microsoft.com/en-us/research/uploads/prod/2021/08/245_Full-Paper.pdf)]**.

**De-Reverb: poche stanze, e quasi sempre le stesse.**
- Nel terzo di registrazioni con più stanza mancano 1,22 punti, nel terzo più asciutto 0,30 **[misurato]**.
- Le risposte misurate usate per addestrare sono 370, sorteggiate una per una: 156 vengono da una scala e da un corridoio con la sua aula, otto da un bagno e una cucina **[codice e dati]**.
- È l'unico compito che migliorava ancora all'ultimo minuto, in tutte e tre le qualità: convalida da 0,564 a 0,508 in Balanced, da 0,749 a 0,507 in Studio **[registro]**.
- Per voci lontane dal microfono un bersaglio che tiene le prime riflessioni è più facile da raggiungere: punteggio automatico da 2,38 a 2,69 **[letto: [2505.01338](https://arxiv.org/abs/2505.01338)]**. Il nostro bersaglio è lo stesso per vicino e lontano.

**De-Wind: 84 minuti di vento vero**, 549 pezzi in tutto **[dati]**. Un lavoro recente sullo stesso problema ne registra 10 ore con 20 microfoni **[letto: [2507.01821](https://arxiv.org/abs/2507.01821)]**. Anche l'esame è piccolo: 19 pezzi, meno di due minuti. In Balanced la convalida è scesa dell'1,7 % in mezz'ora **[registro]**: con questi dati i minuti non servono.

**De-Noise: la ricetta è arrivata in fondo.** La rete pubblicata è quella del minuto 40 su 60 (Live 29 su 45, Studio 30 su 40): dopo l'ingresso del critico la convalida risale. Fra le dieci reti entrate, circa 90 minuti su 435 non sono finiti nel plug-in **[registro]**. Il critico e il vincolo sulla voce tirano da parti opposte **[idea]**: va chiarito prima di un'altra notte.
Più dati qualsiasi non aiutano: 700 ore scelte battono 2 500 ore intere, e oltre 157 ore si guadagna poco **[letto: [2506.23859](https://arxiv.org/abs/2506.23859)]**. Mancano invece voci che la rete non ha mai sentito: nelle nostre raccolte non c'è quasi nessuna voce urlata.

**Mouth De-Click: nessuna bocca vera nei dati.** Tutto nello [studio](rumori_di_bocca.md).

**E un limite di tutti gli esami:** ogni registrazione di prova è una voce pulita a cui il difetto l'abbiamo messo noi. Nessuna è rovinata dal vero.

## 3. Che cosa si può fare senza la scheda video

| | Lavoro | Perché |
|---|---|---|
| 1 | De-Bleed: la rete riceve due ingressi, microfono e ciò che il filtro stima del rientro | la struttura c'è già per De-Clip e De-Reverb, che sentono due registrazioni |
| 2 | De-Reverb: stanze sorteggiate per ambiente, non per risposta | si corregge in poche righe, prima di addestrare |
| 3 | De-Reverb: volume compensato | la voce scende fino a 5 dB; regolato il volume l'errore cala di 7,1 dB invece di 2,1. Va deciso se di fabbrica o con un interruttore |
| 4 | Mouth De-Click: tono di stanza nelle pause, riparazione della sola parte alta, soglia dell'assistente | passo 2 dello [studio](rumori_di_bocca.md); oggi l'assistente quasi non lo propone |
| 5 | De-Click e Mouth De-Click insieme | la catena toglie meno errore del solo Mouth De-Click (+3,3 contro +4,7 dB) |
| 6 | De-Ess: il motore di ZYGOTE DEESS 0.6.0 | qui gira ancora quello della 0.5.0; i motori *Neural* e *Studio* esistono e sono già addestrati |
| 7 | Quanto spingere, tratto per tratto | la prima idea dello [studio sull'AI](ai_nel_plugin.md): meno voce toccata dove basta poco |
| 8 | Preset di De-Reverb e *Gentle* cercati di nuovo | dopo le reti nuove |

Per De-Bleed senza side-chain resta un'altra strada **[idea]**: far sentire al plug-in dieci secondi della voce da tenere. In letteratura si fa anche con reti leggere e in tempo reale ([TargetVoice](https://www.isca-archive.org/interspeech_2025/pallala25_interspeech.html)), ma il risultato dipende molto dal campione. È una funzione nuova: da decidere.

## 4. I dati

Licenza, peso e formato controllati il 29 dicembre 2026 sulla pagina o nell'indice dell'archivio. Un archivio zip si legge a pezzi: si prendono solo i file che servono.

### Primo gruppo: circa 8 GB

| Per | Raccolta | Licenza | Che cosa si prende | Peso |
|---|---|---|---|---|
| bocca | [HCRC Map Task](https://groups.inf.ed.ac.uk/maptask/signals/dialogues/), con le [annotazioni 1.0](https://groups.inf.ed.ac.uk/maptask/originalxml.html) | CC BY 4.0; annotazioni libere citando HCRC | 8 dialoghi con schiocchi segnati a mano | 0,26 GB |
| bocca | [FSD50K](https://zenodo.org/records/4060432), masticazione; [percussioni con la bocca](https://zenodo.org/records/5036529) | CC0 e CC BY; CC BY 4.0 | 201 clip; 9 780 colpi che non vanno toccati | 0,4 GB |
| stanze | [OK5](https://zenodo.org/records/18622201), Aalto 2026 | CC BY 4.0 | 25 ambienti: sale riunioni, uffici, corridoi, scale, una cucina, un bagno | 0,54 GB |
| stanze | [TU Ilmenau](https://zenodo.org/records/6541444) | CC BY 4.0 | uffici, aule, sale | 1,0 GB |
| stanze | [IOT-SRIR](https://zenodo.org/records/24275634), 2026 | CC BY 4.0 | ingresso con piastrelle, vetri e scala: 8 posizioni su 43 | 0,34 GB |
| vento | [registratori all'aperto](https://zenodo.org/records/1298604) di DCASE 2018: Chernobyl, costa del Baltico, telefoni | CC BY 4.0 | 300 pezzi a caso, per contare quanti hanno vento | 0,27 GB |
| vento | [Wind Noise Database](https://www.iks.rwth-aachen.de/forschung/tools-downloads/databases/wind-noise-database/), RWTH Aachen | MIT | tutto; 16 kHz | 0,02 GB |
| rientri | [LM-SSD](https://zenodo.org/records/20287765), cantanti con chitarra | CC BY 4.0 | 24 brani con la chitarra che entra davvero nel microfono della voce, e il segnale della chitarra | 0,85 GB |
| rientri | [Free Music Archive](https://github.com/mdeff/fma) | per brano: solo CC0 e CC BY, circa 500 ore su 8 100 | 1 000 pezzi da 30 s: musica intera, come esce da una cuffia | 0,9 GB, più 0,34 di indice |
| voci | [EMVD](https://zenodo.org/records/17813678), voci metal | CC BY 4.0 | 27 cantanti, 100 minuti: urla, growl, voce pulita; 48 kHz, 24 bit | 1,0 GB |
| voci | [URSing](https://zenodo.org/records/6404999) | CC BY 4.0 | solo le voci di 65 canzoni, 4 ore, senza i video | 1,8 GB (2,6 sul disco) |

### Secondo gruppo, se il primo convince

| Per | Raccolta | Peso |
|---|---|---|
| vento | il resto dei registratori all'aperto (12 620 pezzi da 10 s, 44,1 kHz): si tiene solo chi ha vento | 9 GB letti, circa 1 tenuto |
| vento | [notti in Nuova Zelanda](https://zenodo.org/records/6383970), CC BY 4.0, 16 ore a 32 kHz | 3 GB |
| bocca | HCRC, gli altri 120 dialoghi | 3,7 GB |
| bocca | Freesound, scelti a mano: CC0 e CC BY | meno di 1 GB; serve un account |

### Solo per giudicare, mai nei pesi

| Giudice | Licenza | Perché | Peso |
|---|---|---|---|
| [Audiobox Aesthetics](https://github.com/facebookresearch/audiobox-aesthetics) | CC BY 4.0 | parlato, musica e suoni | 0,42 GB |
| [SingMOS-Pro](https://github.com/South-Twilight/SingMOS) | MIT; voti CC BY 4.0 | è fatto per il canto, che NISQA e UTMOS non conoscono | 1,3 GB |

### Da registrare, e valgono più di un archivio

1. **Vento**: cinque minuti di ventilatore e cinque all'aperto, *senza parlare*, con il microfono di sempre e con il telefono.
2. **Stanze**: uno sweep suonato in bagno, cucina, camera, scale.
3. **Bocca**: la scaletta da dieci minuti dello [studio](rumori_di_bocca.md), 3.3.
4. **Esame vero**: dieci registrazioni già rovinate. Servono solo a giudicare.

### Guardati e lasciati

| Raccolta | Motivo |
|---|---|
| Dagstuhl ChoirSet, Choral Singing Dataset, ESMUC, Cantoría, MYRiAD, RAVes | non commerciali |
| SynthSOD, The Spheres, PAN-AR | share-alike |
| AISHELL6-Whisper, EARS, Expresso | sussurri buoni, ma non commerciali |
| [sussurri paralleli](https://zenodo.org/records/17084973), CC BY 4.0 | 22 kHz: utile al massimo come esame |
| [separazione di parlato, traffico e vento](https://zenodo.org/records/4279220), CC BY 4.0 | contiene AudioSet, i cui diritti sull'audio non sono chiari |
| laion/singing-voice-1k, CC BY 4.0 | mille ore, ma cantate da un generatore |
| BUT ReverbDB, CC BY 4.0 | 8,7 GB in un archivio che non si legge a pezzi, per 9 ambienti: riserva |

Sussurri a banda intera con licenza adatta non ne sono stati trovati.

## 5. Prima la prova breve, poi la notte

| Compito | Prova breve | Che cosa deve succedere |
|---|---|---|
| De-Reverb | stessi pesi di partenza, stanze nuove sorteggiate per ambiente | nel terzo più riverberato almeno 0,1 punti in più che con le stanze di prima |
| De-Reverb | bersaglio che tiene 30 ms quando la voce è lontana | come sopra, senza peggiorare il terzo più asciutto |
| De-Wind | vento nuovo | meglio di oggi su almeno 100 pezzi di vento mai sentiti |
| De-Bleed | rete a due ingressi | meno chitarra rimasta sui 24 brani veri, e più di 3,47 sulle 24 registrazioni di sempre |
| Mouth De-Click | nessuna: prima si misura quella di oggi su schiocchi veri | [studio](rumori_di_bocca.md), 2.3 |
| De-Noise | nessuna: prima si misura quanto perde delle urla | se perde meno del 5 % delle parti forti, non si tocca |

Stima dei minuti di scheda, dalla velocità dell'ultima notte. Quelli precisi si dicono dopo le prove brevi, e **niente parte senza un ordine**.

| | Balanced | Studio | Live | Somma |
|---|---|---|---|---|
| De-Reverb | 90 | 90 | 45 | 225 |
| De-Wind | 40 | 60 | 40 | 140 |
| De-Bleed | 45 | come Balanced | 25 | 70 |
| **prima notte** | | | | **435** |
| Mouth De-Click | | | | 175 |
| De-Noise, solo se serve | 30 | 30 | 30 | 90 |
| prove brevi, prima di tutto | | | | 75 |

**Disco.** Il primo gruppo occupa 8 GB; le registrazioni a due ingressi per De-Bleed altri 10 circa, e quelle di De-Reverb vanno rifatte al posto delle vecchie (12 GB).

## 6. Che cosa non cambierà

- **De-Reverb non arriverà alla voce asciutta.** Guadagni perfetti si fermano a 3,8-4,0 dove la voce asciutta prende 4,49. Oltre bisogna inventare la voce, e questo plug-in non lo fa.
- **Live resterà dietro**: 5 ms non bastano per capire una stanza o una raffica.
- **De-Noise può migliorare poco**: in Studio mancano due decimi.
- **De-Clip, De-Plosive, De-Hum, De-Crackle**: restano come sono, salvo difetti sentiti da qualcuno.
- Su vento e rumore un modello fuori linea molto più grande resta davanti. Per raggiungerlo servirebbe una qualità solo per l'esportazione, con una rete più grande e circa un secondo di anticipo **[idea]**: dopo la 0.4.
