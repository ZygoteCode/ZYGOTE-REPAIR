# Registro dei dataset

Riferimento operativo: `ML/datasets/registry.json`. Verifica documentale delle licenze del 22 dicembre 2026; non è un parere legale.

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
| `ace_single`: ACE Challenge, microfono singolo | risposte impulsive misurate di 7 stanze con rumore registrato | CC BY 4.0 | Eaton, Gaubitch, Moore, Naylor, Imperial College London, zenodo 6257551 | [Zenodo](https://zenodo.org/records/6257551), tar.bz2, MD5 nel registro | 417 MB |
| `motus`: MOTUS, selezione best_of | risposte impulsive di una stanza con arredi variabili | CC BY 4.0 | Götz, Schlecht, Pulkki, Aalto University, zenodo 4923187 | [Zenodo](https://zenodo.org/records/4923187), zip, MD5 nel registro | 461 MB |
| `vocalset`: VocalSet 1.2 | canto, 20 cantanti | CC BY 4.0 | Wilkins, Seetharaman, Wahl, Pardo, zenodo 1193957 | copia locale già presente, non riscaricata; fonte [Zenodo](https://zenodo.org/records/1193957) | non riportata nel registro (vedi nota) |

Nota su VocalSet: il registro indica la versione 1.2 con il record 1193957. Le note di ricerca indicano 2,1 GB per quel record e attribuiscono le versioni 1.1 (2,1 GB) e 1.2 (6,0 GB) al record [1442513](https://zenodo.org/records/1442513). Il record effettivamente usato va confermato.

### Solo valutazione

| Nome | Contenuto | Licenza | Attribuzione | Come si ottiene | Dimensione |
|---|---|---|---|---|---|
| `ptdb`: PTDB-TUG | parlato inglese letto, 20 parlanti, 48 kHz; tenuto fuori del tutto | ODbL 1.0 (la pagina ufficiale indica ODbL con DbCL) | Pirker, Wohlmayr, Petrik, Pernkopf, TU Graz | copia locale già presente; [pagina ufficiale](https://www.spsc.tugraz.at/databases-and-tools/ptdb-tug-pitch-tracking-database-from-graz-university-of-technology.html) | non riportata nel registro; archivio ufficiale 3,9 GB |
| `vocadito` | brani di canto solista; tenuto fuori | CC BY 4.0 | Bittner et al., zenodo 5578807 | copia locale già presente; zenodo 5578807 | non riportata |
| `musdb18_7s`: estratti di 7 secondi di MUSDB18 | stem musicali | solo uso didattico, nessuna ridistribuzione | Rafii et al. | copia locale già presente | non riportata |

La licenza di `musdb18_7s` limita l'uso a scopi didattici: l'uso per valutare un prodotto va confermato.

### Esclusi (registrati nel registro, non usati)

| Nome | Licenza | Motivo |
|---|---|---|
| `demand` (DEMAND) | contraddittoria: CC BY-SA 3.0 nel testo, CC BY 4.0 nei metadati | non abbastanza chiara per i pesi distribuiti |
| `fsd50k` (FSD50K) | mista, per singola clip | gli autori chiedono di essere contattati per l'uso commerciale |
| `ears` (EARS) | CC BY-NC 4.0 | non commerciale |
| `daps` (DAPS) | CC BY-NC 4.0 | non commerciale |
| `dns_audioset` (DNS Challenge, parte AudioSet) | CC BY solo per le etichette | diritti sull'audio non chiari |

## Parte B: considerati e scartati, o riservati alla valutazione

Questi dataset non sono nel registro, salvo dove indicato. L'uso "valutazione" è una proposta delle note di ricerca e richiede di essere inserito nel registro prima dell'uso.

### Utilizzabili in linea di principio ma non ancora nel registro

| Dataset | Licenza | Nota |
|---|---|---|
| Arni (Aalto) | CC BY 4.0 | risposte impulsive a T60 variabile; 50,9 GB, parte 0-5 di 4,3 GB |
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

Non sono stati trovati corpora con licenza permissiva per click di bocca e lip smack etichettati, respiri etichettati, plosive e solo vento pulito. Non è stata individuata voce italiana a 48 kHz, né voce urlata o sussurrata, con licenza adatta. Clipping, hum, codec, banda limitata e guadagno si generano dal segnale pulito; il riverbero si può anche simulare.
