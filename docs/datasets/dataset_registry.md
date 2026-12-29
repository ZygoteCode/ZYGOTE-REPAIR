# Registro dei dataset

Riferimento operativo: `ML/datasets/registry.json`. Verifica documentale delle licenze del 22 e 23 dicembre 2026; non è un parere legale.

## Regole

1. Nessun dataset è distribuito con il plug-in o con il repository. Il download è esplicito (`manager.py fetch NOME`).
2. I pesi distribuiti sono addestrati solo su dati con una licenza che lo permette: addestramento, distribuzione e uso commerciale.
3. Una licenza non chiara equivale a "non usabile nei pesi".
4. Un decimo di ogni raccolta di rumori e di risposte impulsive è tenuto da parte per le misure. La scelta dipende da un hash del nome del file.
5. L'attribuzione pubblicata comprende solo i dati effettivamente usati nell'addestramento.

Usi possibili: **addestramento** (può entrare nei pesi distribuiti), **valutazione** (solo misure interne), **escluso**.

Le dimensioni sono in unità decimali e, salvo indicazione, sono quelle dell'archivio dichiarate nel registro.

## Parte A: dataset del registro

### Addestramento

| Nome | Contenuto | Licenza | Attribuzione | Come si ottiene | Dimensione |
|---|---|---|---|---|---|
| `vctk`: CSTR VCTK Corpus 0.92 | parlato inglese letto, 110 parlanti, 48 kHz | CC BY 4.0 | Yamagishi, Veaux, MacDonald, University of Edinburgh, CSTR, doi:10.7488/ds/2645 | sottoinsieme (primo microfono, numero limitato di frasi per parlante) letto con richieste HTTP parziali da [DataShare](https://datashare.ed.ac.uk/handle/10283/3443); MD5 nel registro | archivio intero 11,75 GB; dimensione del sottoinsieme non riportata |
| `dns5_freesound`: DNS Challenge 5, rumore full-band, parte Freesound 000 | rumore ambientale e di apparecchi, 48 kHz | CC0 1.0 (parte Freesound) | Microsoft DNS Challenge; contributori di Freesound | [archivio tar.bz2](https://dnschallengepublic.blob.core.windows.net/dns5archive/V5_training_dataset/noise_fullband/datasets_fullband.noise_fullband.freesound_000.tar.bz2) | 3,47 GB |
| `dns5_freesound_1`: stessa raccolta, parte 001 | come sopra | CC0 1.0 (parte Freesound) | come sopra | [archivio tar.bz2](https://dnschallengepublic.blob.core.windows.net/dns5archive/V5_training_dataset/noise_fullband/datasets_fullband.noise_fullband.freesound_001.tar.bz2) | 0,99 GB |
| `tsp`: TSP Speech Database | frasi di Harvard, 24 parlanti, 48 kHz | tipo BSD (vedi file di licenza nell'archivio) | P. Kabal, McGill University. Vanno riprodotti l'avviso di copyright e la liberatoria | [48k.zip](https://mmsp.ece.mcgill.ca/Documents/Data/TSP-Speech-Database/48k.zip) | 254 MB |
| `motus`: MOTUS, selezione best_of | risposte impulsive di una stanza con arredi variabili | CC BY 4.0 | Götz, Schlecht, Pulkki, Aalto University, zenodo 4923187 | [Zenodo](https://zenodo.org/records/4923187), zip, MD5 nel registro | 461 MB |
| `vocalset`: VocalSet 1.1 | canto, 20 cantanti | CC BY 4.0 | Wilkins, Seetharaman, Wahl, Pardo, zenodo 1442513 | copia locale già presente (`VocalSet11.zip`), non riscaricata; fonte [Zenodo](https://zenodo.org/records/1442513) | 2,1 GB |

| `librivox`: pezzi di 3 minuti di audiolibri LibriVox (dalla 0.2) | parlato letto in 17 lingue, italiano compreso; 994 pezzi di 750 lettori; MP3 a 128 kbit/s, banda reale fino a 20 kHz | pubblico dominio | i volontari di LibriVox, librivox.org | un pezzo per lettore (di più dove i lettori sono pochi) con richieste HTTP parziali da archive.org; catalogo dall'interfaccia pubblica di LibriVox | 2,9 GB |
| `fsd50k_cc0`: FSD50K, solo le clip CC0 (dalla 0.2) | 6 054 rumori con 152 etichette diverse, 505 suoni di chi parla (risate, tosse, sospiri), 1 475 strumenti; 44,1 kHz | CC0 1.0, clip per clip, secondo il campo licenza dei metadati | Fonseca, Favory, Pons, Font, Serra, zenodo 4060432; contributori di Freesound | file singoli da uno specchio pubblico; `clips.json` conserva numero, titolo e autore di ognuno | 2,6 GB in FLAC |
| `fsd50k_by`: FSD50K, le clip CC BY che servono (dalla 0.2) | 6 092 rumori (il triplo del vento di prima), 469 suoni di chi parla, 1 397 strumenti; 44,1 kHz | CC BY 3.0, clip per clip | gli autori, uno per uno, in [fsd50k_authors.txt](fsd50k_authors.txt); Fonseca et al., zenodo 4060432 | file singoli dallo stesso specchio pubblico | 6,4 GB scaricati, metà in FLAC |
| `tum_wind`: vento della TU München (dalla 0.2) | 378 pezzi di vento vero su un telefono (19 minuti) e vento calcolato dagli stessi autori (30 minuti usati); 16 kHz | CC BY 4.0 | pagina Zenodo indicata nel registro | archivio unico | 137 MB |
| `aishell3`: AISHELL-3 (dalla 0.2) | cinese mandarino letto, 107 lettori (quelli presenti nella pagina dei proprietari), circa 60 frasi l'uno; 44,1 kHz | Apache 2.0 | Shi, Bu, Xu, Zhang, Li; Beijing Shell Shell Technology; openslr 93 | file singoli dalla pagina dei proprietari su Hugging Face | 1,8 GB |
| `emogator`: EmoGator (dalla 0.2) | risate, sospiri, gemiti, lamenti di 357 persone in trenta stati d'animo, 32 130 clip da due secondi scarsi; MP3 fino a 16 kHz | Apache 2.0: è la licenza del repository che contiene le registrazioni, non ce n'è una a parte per l'audio | Fred W. Buhl, arXiv 2301.00508 | [archivio del repository](https://github.com/fredbuhl/EmoGator), MD5 `cc9052c31113aebafb2af5ad635c82d6` | 503 MB |
| `guitarset`, `tinysol` (dalla 0.2, solo per De-Reverb sugli strumenti) | tre ore di chitarra acustica di 6 musicisti; 2 913 note singole di 14 strumenti d'orchestra; asciutti | CC BY 4.0 | Xi, Bittner, Pauwels, Ye, Bello; Cella, Ghisi, Lostanlen et al. | archivi interi | registro |
| `rooms`: stanze misurate di sei raccolte (dalla 0.2) | risposte impulsive di 36 ambienti: aule, uffici, corridoi, scale, bagno, cucina, chiesa, sala a pannelli mobili | CC BY 4.0; AIR: MIT | TH Köln (zenodo 5031335); Politecnico di Milano, HOMULA-RIR (zenodo 10479726); Multi Room Transition Dataset (zenodo 13341566); sala conferenze (zenodo 2593714); Aalto, Arni (zenodo 6985104); RWTH Aachen, AIR 1.4 | file singoli e, per Arni, letture parziali degli archivi | 0,9 GB |

**Dalla 0.4.** Scaricati il 29 dicembre 2026, con il permesso del proprietario.

| Nome | Contenuto | Licenza | Attribuzione | Uso |
|---|---|---|---|---|
| `hcrc`: HCRC Map Task Corpus | 128 dialoghi, 64 persone, un microfono vicino per ciascuna, 20 kHz; 4 512 schiocchi di labbra e 12 280 respiri segnati a mano | CC BY 4.0 (suono); annotazioni: uso libero con citazione | Anderson et al. 1991, HCRC, Università di Edimburgo e di Glasgow | addestra i rilevatori di Mouth De-Click e De-Breath; otto persone (gruppi q1ec e q5nc) servono solo per giudicare, altre otto per scegliere |
| `vocalset_breath` | inizio e fine di 215 respiri di cantanti | CC BY 4.0 | annotazioni di Ewakaa; registrazioni di VocalSet | rilevatore di De-Breath |
| `ok5`, `ilmenau`, `iot` | 25 stanze di un edificio di uffici (sale, corridoi, scale, cucina, bagno); 17 aule e uffici; un ingresso piastrellato fino all'aperto | CC BY 4.0 | de las Heras et al., Aalto (zenodo 18622201); Klein et al., TU Ilmenau (zenodo 6541444); Popp et al., TU Ilmenau (zenodo 24275634) | stanze di tutte le reti; nove stanze intere solo per le cifre finali, tre per la validazione |
| `outdoor` | registrazioni fatte all'aperto con il telefono; delle 10 000 sono tenute le 949 con raffiche sul microfono (2,6 ore) | CC BY 4.0 | Stowell, Pamula, Wood et al. (zenodo 1298604) | vento; le 193 di una delle due raccolte solo per le cifre finali |
| `aachen_wind`, `kiwi` | vento su un telefono, in cabina e fuori; vento moderato su registratori all'aperto, 25 minuti | MIT; CC BY 4.0 | Nelke, Vary, RWTH Aachen; zenodo 6383970 | vento |
| `emvd` | urla, growl e voci pulite di 27 cantanti, 100 minuti, 48 kHz | CC BY 4.0 | Tailleur et al. (zenodo 17813678) | voci da non rovinare; due cantanti per la validazione, tre per le cifre finali |
| `ursing` | la sola voce di 65 canzoni, quattro ore | CC BY 4.0 | Li, Wang, Duan (zenodo 6404999) | voci; otto canzoni per le cifre finali |
| `fma` | 1 000 canzoni del Free Music Archive, venti secondi l'una | CC0 1.0 e CC BY, canzone per canzone | gli autori, uno per uno, in [fma_authors.txt](fma_authors.txt); Defferrard et al., arXiv 1612.01840 | musica che esce dalle cuffie e arriva al microfono (De-Bleed) |
| `lmssd` | cantanti accanto alla propria chitarra: microfono vicino, microfono alla gola, pick-up | CC BY 4.0 | Schwär et al. (zenodo 20287765) | solo per giudicare: 24 riprese con la chitarra vera nel microfono della voce |

Dei registratori di Černobyl' e del Baltico, della stessa raccolta di `outdoor`, una registrazione su 200 aveva vento: scartati. `avp` e `fsd50k_mouth` sono scaricati ma nessuna rete della 0.4 ne impara.

**Una stanza vale una stanza (29 dicembre 2026).** Fino alla 0.3 le risposte misurate si estraevano una per una: 156 su 370 venivano da una scala e da un corridoio, 8 da bagni e cucine. Ora si estrae prima la stanza e poi la risposta, e una scena su due (prima una su tre) usa una stanza misurata. Le stanze misurate dell'addestramento passano da 36 a 66.

Le risposte impulsive misurate si alternano a 3 800 stanze calcolate dal progetto (`ML/zygote_ml/rooms.py`: sorgenti immagine in sette bande per i primi 80 ms, poi rumore con il decadimento di ogni banda, infine i bassi di una stanza misurata; per il riverbero una stanza su tre è misurata) e a code sintetiche generate durante l'addestramento. Quelle di `ace_single` servono solo per i confronti, mai per tarare o addestrare.

**Voci e rumori tenuti da parte.** Di `librivox` e `fsd50k_cc0` un ventesimo dei lettori e delle clip serve per la validazione e un altro ventesimo solo per le cifre finali; la scelta dipende da un hash del numero di lettore o di clip. Le clip CC BY servono solo ad addestrare, e fra loro non ce n'è nessuna di un autore che ha clip nella validazione o nelle cifre finali. Del vento di `tum_wind` decide la sessione di registrazione, non il singolo pezzo.

**Suoni umani che non sono parole (23 dicembre 2026).** Con le sole 832 clip di FSD50K ogni rete scambiava per rumore una risata lunga o un pianto di chi non aveva mai sentito. Si sono aggiunte 238 persone di EmoGator su 357: quelle il cui fondo sta almeno 48 dB sotto la voce nella
mediana e la cui banda passa i 9 kHz; di ognuna solo le clip con almeno 45 dB. 214 persone (7,6 ore) addestrano, 9 servono per la validazione, 15 solo per le cifre finali. Tre dei trenta stati d'animo non sono usati. Scartate per la licenza: Nonspeech7k (CC BY-NC-SA), VIVAE (CC BY-NC), Deeply
Nonverbal Vocalization (CC BY-NC-ND), VocalSound (CC BY-SA); per il contenuto ReCANVo (voci di persone che non parlano, registrate in casa e a scuola).

**Le stesse persone anche contro il vento (28 dicembre 2026).** Per De-Wind e De-Plosive erano escluse tutte, perché l'aria di un sospiro che colpisce il microfono è proprio ciò che quelle reti devono togliere. Misurate una per una con lo stesso criterio dei lettori (`prepare.pops`: il centesimo più forte dei frame fra 12 e 60 Hz,
contro la voce), 87 su 214 stanno sotto −28 dB: 3,1 ore che ora si usano, invece di 1,3 ore di clip brevi soltanto.

**Qualità delle voci.** Dei 994 pezzi di LibriVox ne restano 719: servono almeno 44 dB fra le parti forti e il fondo e una banda oltre 9 kHz. Per la rete del riverbero contano solo i lettori le cui parole si spengono in fretta (almeno 320 dB al secondo): un bersaglio che contiene già una stanza insegnerebbe a lasciarla.

**Difetti trovati nelle voci "pulite" (23 dicembre 2026), prima dell'addestramento della 0.2.**

| Difetto | Misura | Rimedio |
|---|---|---|
| rimbombo di studio e di strada sotto 47 Hz | in VCTK 21 dB sotto la voce nella mediana, 16 dB nel decimo peggiore; una rete addestrata lascia in tutto un errore 17 dB sotto la voce | le voci perdono tutto sotto 30 Hz, niente da 60 Hz in su, senza sfasamento (`mixer.without_rumble`); nei bersagli restano 44 dB sotto la voce |
| colpi d'aria di p e b dentro i libri letti | in un file su quattro oltre -20 dB sotto 60 Hz per l'1 % del tempo | la rete contro vento e plosive usa solo i 305 file su 653 (e 41 lettori di AISHELL-3 su 75) che ne sono privi (`prepare.pops`) |
| stanze udibili in AISHELL-3 | nessun lettore si spegne a 320 dB al secondo | non serve alla rete del riverbero |
| quattro lettori di AISHELL-3 su 79 con il fondo a meno di 42 dB | | esclusi |

### Solo valutazione

| Nome | Contenuto | Licenza | Attribuzione | Come si ottiene | Dimensione |
|---|---|---|---|---|---|
| `ace_single`: ACE Challenge, microfono singolo | risposte impulsive misurate di 7 stanze con rumore registrato | CC BY 4.0 | Eaton, Gaubitch, Moore, Naylor, Imperial College London, zenodo 6257551 | [Zenodo](https://zenodo.org/records/6257551), tar.bz2, MD5 nel registro | 417 MB |
| `ptdb`: PTDB-TUG | parlato inglese letto, 20 parlanti, 48 kHz; tenuto fuori del tutto | ODbL 1.0 (la pagina ufficiale indica ODbL con DbCL) | Pirker, Wohlmayr, Petrik, Pernkopf, TU Graz | copia locale già presente; [pagina ufficiale](https://www.spsc.tugraz.at/databases-and-tools/ptdb-tug-pitch-tracking-database-from-graz-university-of-technology.html) | non riportata nel registro; archivio ufficiale 3,9 GB |
| `vocadito` | brani di canto solista; tenuto fuori | CC BY 4.0 | Bittner et al., zenodo 5578807 | copia locale già presente; zenodo 5578807 | non riportata |
| `musdb18_7s`: estratti di 7 secondi di MUSDB18 | stem musicali | solo uso didattico, nessuna ridistribuzione | Rafii et al. | copia locale già presente | non riportata |

La licenza di `musdb18_7s` limita l'uso a scopi didattici: l'uso per valutare un prodotto va confermato.

**Giudici (dalla 0.3).** Due modelli pubblicati che hanno imparato da prove d'ascolto stimano il voto di chi ascolta, da 1 a 5. Confrontano versioni e scelgono fra le impostazioni dei preset; non entrano in nessuna perdita, nulla di loro sta nel plug-in o nel repository, e non si ridistribuiscono.

| Nome | Licenza dei pesi | Attribuzione |
|---|---|---|
| NISQA 2.0 | CC BY-NC-SA 4.0 | Mittag, Naderi, Chehadi, Möller 2021 |
| UTMOS22 strong | MIT | Saeki et al. 2022, pesi da `tarepan/SpeechMOS` |

### Esclusi (registrati nel registro, non usati)

| Nome | Licenza | Motivo |
|---|---|---|
| `demand` (DEMAND) | contraddittoria: CC BY-SA 3.0 nel testo, CC BY 4.0 nei metadati | non abbastanza chiara per i pesi distribuiti |
| `fsd50k_other` (FSD50K, clip CC BY-NC e Sampling+) | mista, per singola clip | si usano solo le clip CC0 (`fsd50k_cc0`) e CC BY (`fsd50k_by`) |
| `reverbfx` (ReverbFX) | CC BY-NC 4.0 nel file di licenza, CC BY 4.0 nei metadati | non commerciale |
| `ears` (EARS) | CC BY-NC 4.0 | non commerciale |
| `daps` (DAPS) | CC BY-NC 4.0 | non commerciale |
| `dns_audioset` (DNS Challenge, parte AudioSet) | CC BY solo per le etichette | diritti sull'audio non chiari |

## Parte B: considerati e scartati, o riservati alla valutazione

Questi dataset non sono nel registro, salvo dove indicato. L'uso "valutazione" è una proposta delle note di ricerca e richiede di essere inserito nel registro prima dell'uso.

### Utilizzabili in linea di principio ma non ancora nel registro

| Dataset | Licenza | Nota |
|---|---|---|
| DNS Challenge 5, voci (`Track1_Headset`) | `read_speech`: LibriVox; francese, italiano, russo: M-AILABS (tipo BSD); tedesco e parte dello spagnolo: CC BY-SA | archivi da 5 GB l'uno in cui vengono prima centinaia di file dello stesso lettore: LibriVox letto direttamente dà molti più lettori con un decimo dei dati |
| SC-Wind-Noise-Generator | MIT (codice) | generatore sintetico di vento; va incluso il testo di licenza se usato |
| Freesound, file CC0 scelti uno a uno | CC0 per file | click di bocca, plosive, crackle, respiri, vento; salvare ID, autore, licenza |
| ARCA23K, clip CC0 e CC BY | CC BY 4.0 la raccolta, licenza propria per clip | 8,9 GB; filtrare per licenza |
| LibriTTS-R, LibriTTS | CC BY 4.0 | 24 kHz: utili solo sotto 12 kHz |
| Hi-Fi TTS | CC BY 4.0 | 44,1 kHz, spesso da MP3: banda reale da verificare |
| MUSAN | CC BY 4.0 | 16 kHz |
| SLR28 RIRS_NOISES | Apache 2.0 dichiarata, include raccolte di terzi | 16 kHz, 1,3 GB |
| SLR26 (risposte simulate) | Apache 2.0 secondo DNS Challenge, pagina non riaperta | 16 kHz |
| BUT ReverbDB, dEchorate | CC BY 4.0 | dEchorate è un file unico di 83,9 GB |
| Common Voice | CC0 (alcune lingue hanno termini diversi), divieto di identificare i parlanti e di ri-ospitare | MP3 di qualità variabile: non adatto come riferimento pulito |
| SingStyle111 | CC BY 4.0, da riconfermare | canto a 44,1 kHz |
| Due raccolte Zenodo sul vento ([6383970](https://zenodo.org/records/6383970), [4279220](https://zenodo.org/records/4279220)) | CC BY 4.0, da riconfermare | pagine non lette direttamente |

### Scartati per la licenza

| Dataset | Licenza | Motivo | Eventuale uso interno |
|---|---|---|---|
| QUT-NOISE | CC BY-SA | share-alike: escluso dai pesi | rumori mai visti |
| VocalSound | CC BY-SA 4.0 | share-alike | rivelatori di eventi |
| ESC-50 (fuori da ESC-10) | CC BY-NC 3.0 | non commerciale; il sottoinsieme ESC-10 è CC BY | rivelatori di eventi |
| Nonspeech7k | discordante: CC BY-NC-SA nel testo, CC BY nei metadati | trattato come non commerciale | rivelatori di eventi |
| Deeply Nonverbal (campione) | CC BY-NC-ND 4.0 | non commerciale, niente derivati | nessuno |
| WHAM! | CC BY-NC 4.0 (fonte di terzi; sito ufficiale non raggiunto) | non commerciale | rumori mai visti |
| JVS | termini propri, ricerca e uso personale | non commerciale | nessuno |
| MIT IR Survey | nessuna licenza indicata | non chiara | nessuno |
| OpenAIR | CC diversa per ogni voce | usabili solo voci CC BY o CC0 controllate una a una | per voce |
| TAU Urban Acoustic Scenes | non verificata (storicamente non commerciale) | non chiara | nessuno |
| BBC Sound Effects (RemArc) | uso personale, didattico e di ricerca; addestramento vietato (fonti secondarie) | non consentito | nessuno |
| REVERB challenge 2014 | LDC, a pagamento o con accordo | di fatto non disponibile | nessuno |

### Insiemi di valutazione

| Set | Licenza | Nota |
|---|---|---|
| VoiceBank+DEMAND (test) | licenza sulla pagina non letta: non chiara; usa rumori DEMAND | circa 310 MB; risultati confrontabili con la letteratura |
| Test ciechi DNS Challenge | mista, non dettagliata per file | solo valutazione |
| URGENT 2025 cieco | mista | circa 900 campioni |
| Test cieco EARS e parlanti EARS | CC BY-NC 4.0 | respiri e dinamica estrema |
| DAPS | CC BY-NC 4.0 | stanze e dispositivi reali, 16,1 GB |
| Estratti EBU SQAM per il declipping | vietato l'uso commerciale salvo come strumento di ricerca e sviluppo | non ridistribuire |
| SMALL (inpainting audio) | non chiara | solo interno |

Attenzione: il registro classifica EARS, DAPS e DEMAND come "escluso", mentre le note di ricerca li propongono per la valutazione interna. Finché il registro non cambia, non vengono usati.

## Lacune coperte con dati sintetici

Non sono stati trovati corpora con licenza permissiva per click di bocca e lip smack etichettati, respiri etichettati, plosive e solo vento pulito. Voce italiana a banda intera con licenza adatta esiste solo in LibriVox (23 lettori con brani abbastanza lunghi). Non è stata trovata voce urlata o sussurrata, salvo poche clip CC0 di FSD50K. Clipping, hum, codec, banda limitata e guadagno si generano dal segnale pulito; il riverbero si può anche simulare.
