# Addestramento delle reti (Z-ML Lab)

Ambiente separato dal plug-in: `ML/`, Python 3.11, PyTorch con CUDA. Niente di quella cartella finisce nel VST3 tranne i pesi
esportati. Dati, copie di lavoro e stati intermedi restano fuori dal repository.

## Che cosa deve saper fare una rete qui

Le misure sul DSP dicono dove una rete può servire (scene di messa a punto, `benchmarks/`):

- **De-Noise**: il DSP è al 96 % di ciò che otterrebbe conoscendo *esattamente* il livello del rumore. Oltre serve sapere com'è fatta
  una voce, e riconoscere rumori che cambiano (tastiera, porte, folla).
- **De-Reverb**: il DSP è già sopra un guadagno che conosce esattamente la potenza della coda. Stesso discorso.
- **De-Wind, De-Plosive**: il soffio copre le prime armoniche; una rete può ricostruirle.
- **De-Bleed senza riferimento**: distinguere la voce principale da un'altra voce non è un problema di statistica del rumore.

Click, crackle, hum, clipping e sibilanti restano al DSP: lì i modelli del segnale sono esatti o quasi. Due rilevatori minuscoli
(respiri e rumori di bocca, 6305 e 3145 pesi) decidono solo **dove** agire, la riparazione è del DSP.

## Reti

| Nome | Compito | Pesi | Ingresso | Uscita |
|---|---|---|---|---|
| Z-NoiseNet-L | rumore | 1,49 M | 120 misure per bande + 128 bin complessi | 40 guadagni, filtro complesso a 5 frame sotto 6 kHz, presenza |
| Z-ReverbNet-L | riverbero | 1,49 M | uguale | uguale |
| Z-WindNet-L | vento ed esplosive | 1,49 M | uguale | uguale |
| Z-BleedNet-L | altre sorgenti, senza riferimento | 1,49 M | uguale | uguale |
| Z-BreathNet | respiri | 6 305 | 37 misure su 51 frame | probabilità |
| Z-MouthNet | rumori di bocca | 3 145 | 117 misure | probabilità |

Le quattro grandi hanno la stessa struttura: un piccolo ingresso convolutivo sui bin bassi, tre strati di tre GRU da 128 unità con
i canali rimescolati fra uno strato e l'altro, e due uscite. Il filtro complesso sugli ultimi frame segue l'idea del *deep filtering*
(Mack e Habets 2020; Schröter et al. 2022). Gruppi di 128 unità perché sulla RTX 2060 gli strati più larghi costano venti volte
più chiamate alla GPU, e nel plug-in più moltiplicazioni.

Gli stessi pesi servono due latenze: un ingresso dice se l'uscita appartiene al frame più nuovo o a quello di due frame prima.

## Dati

Voci VCTK (CC BY 4.0) e TSP (BSD), canto VocalSet (CC BY 4.0), rumori della parte Freesound di DNS Challenge 5 (CC0), stanze MOTUS
(CC BY 4.0) più stanze sintetiche. Voci, cantanti, rumori e stanze di validazione non compaiono mai in addestramento; PTDB-TUG, le stanze
ACE e un decimo dei rumori restano fuori da tutto e servono solo per le cifre finali. Dettagli e licenze:
[dataset_registry](../datasets/dataset_registry.md).

Le scene si mescolano **sulla GPU** a ogni passo (`mixer.py`), con intervalli casuali diversi da quelli del generatore usato per i
test (`Analysis/Python/zr/defects.py`): una rete non deve essere giudicata sul proprio generatore. Una scena su dodici è quasi pulita,
perché la rete impari a lasciare stare una buona registrazione. Il 60 % delle voci gira fino a un quinto più veloce o più lento:
altre altezze e altri tratti vocali oltre a quelli dei parlanti registrati.

**Ciò che le raccolte non contengono.** Dopo i primi 180 minuti la rete del rumore era ottima sulle voci lette e disastrosa su altre: un sussurro spariva (−15 dB, PESQ −1,1), di due
persone che parlano insieme una si indeboliva, i respiri naturali scendevano di 24 dB anche in registrazioni pulite. Per una rete, ciò che non ha mai sentito è rumore. Da
allora le scene lo costruiscono, e tutto fa parte del **bersaglio**:

| Che cosa | Come | Quota |
|---|---|---|
| sussurro | rumore con l'inviluppo della voce in tempo e frequenza (500-900 Hz di larghezza nascondono le armoniche), meno energia in basso | 8 % |
| voce velata | la stessa cosa sommata alla voce | 5 % |
| voce robotica | impulsi di altezza fissa, 70-320 Hz, con lo stesso inviluppo | 4 % |
| due persone insieme | un secondo parlante da −8 a +1 dB | 8 % |
| respiri | registrazioni CC0 negli spazi fra le parole, da −32 a −10 dB; un decimo resta fuori per le cifre finali | 40 % delle scene |
| microfono sovraccarico | tangente iperbolica fra il 15 e il 70 % del picco | 5 % |

La prova è separata (`Analysis/Python/voices.py`, altri generatori): [voice_results](../validation/voice_results.md).

## Perdita

- guadagni per banda contro quelli ideali, pesati dove c'è segnale;
- spettro compresso (esponente 0,3), modulo e parte complessa, con una penalità in più dove manca voce;
- **errore in decibel**: logaritmo del rapporto errore/voce, almeno −40 dB. Ogni decibel conta uguale anche in una registrazione quasi
  pulita: senza questo termine la rete rovinava le buone registrazioni e in media sembrava comunque migliore;
- presenza della voce.

## Scene lunghe, memoria continua

Prima versione: spezzoni separati di 4 s. Misurata nel motore del plug-in su audio continuo, la rete **peggiorava dopo sei
secondi** (da +2,0 a −1,4 dB): non aveva mai incontrato la propria memoria, né il volume e il pavimento correnti del suo ingresso, come
sono più avanti. Ora ogni scena dura 16 s e si legge in sei pezzi; lo stato della rete passa da un pezzo al successivo, il gradiente
no. Quattro gruppi di scene sono in lavorazione insieme, così passi consecutivi vedono voci diverse. La validazione ignora il primo pezzo.

## Tempo

RTX 2060, 6 GB: precisione mista, lotti da 28 scene, circa 0,21 s per passo, 76 s di audio a passo. Il tempo è un limite, non un
risultato: 180 minuti per il rumore più 45 per le voci insolite, 150 per il riverbero, 62 per vento ed esplosive, 30 per il bleed. Le ultime partono dai pesi
della prima. `python -m zygote_ml.night` le esegue in fila, riprende da dove era dopo un'interruzione, e si ferma se trova
il file `ML/runs/stop`.

## Che cosa ne è uscito

Misurato nel motore C++ con i pesi interi, su voci, rumori e stanze mai visti dalla rete (errore, PESQ, ESTOI rispetto all'ingresso):

| Rete | Minuti | Passi | Scene | DSP | Rete da sola | Nel prodotto |
|---|---|---|---|---|---|---|
| Z-NoiseNet-L | 180 + 47 | 63 900 | 24 rumori registrati | +5,4 / +0,60 / +0,017 | +7,9 / +1,02 / +0,064 | da sola |
| Z-ReverbNet-L | 16 + 152 | 45 000 | 14 in 7 stanze misurate | +2,8 / +0,66 / +0,072 | +2,8 / +0,86 / +0,093 | sopra la predizione: **+3,8 / +1,11 / +0,105** |
| Z-WindNet-L | 66 | 15 300 | 12 di vento, 8 di esplosive (sintetici) | +9,6 / +0,52 / +0,002 | +15,6 / +1,30 / +0,049 | da sola |
| Z-BleedNet-L, senza side-chain | 30 | 6 300 | 20 con un'altra sorgente | −0,1 / −0,03 / −0,030 | +7,2 / +0,92 / +0,104 | solo se scelta |
| la stessa, con side-chain | | | 16 | +17,4 / +2,34 / +0,275 | – | dopo il riferimento: **+18,2 / +2,63 / +0,275** |

Lezioni. Le scene lunghe con la memoria continua hanno contato più della durata. Dopo i primi due terzi del tempo l'errore di validazione scende di 0,1 dB o meno: altre ore sugli stessi dati
renderebbero poco, più voci e più rumori renderebbero di più. La rete dei rientri è la più debole: con mezz'ora ha imparato a tenere
la sorgente vicina e chiara, e una voce in una stanza o al telefono per lei non lo è; voci così vanno aggiunte ai suoi dati. E il riverbero è il caso in cui il DSP vale quanto la rete, perché può sottrarre con la fase.

## Quando una rete entra nel plug-in

1. esportata e verificata ([onnx_pipeline](onnx_pipeline.md));
2. misurata nel motore C++, dopo che ha girato per un po', su voci e rumori mai visti;
3. migliore del DSP, da sola o accanto a esso, senza rovinare le voci pulite;
4. altrimenti resta fuori, e la modalità corrispondente non compare come consigliata.
