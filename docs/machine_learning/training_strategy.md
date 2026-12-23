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
risultato: 180 minuti per il rumore, 170 per il riverbero, 85 per vento ed esplosive, 40 per il bleed. Le ultime tre partono dai pesi
della prima. `python -m zygote_ml.night` le esegue in fila, riprende da dove era dopo un'interruzione, e si ferma se trova
il file `ML/runs/stop`.

## Quando una rete entra nel plug-in

1. esportata e verificata ([onnx_pipeline](onnx_pipeline.md));
2. misurata nel motore C++, dopo che ha girato per un po', su voci e rumori mai visti;
3. migliore del DSP, da sola o accanto a esso, senza rovinare le voci pulite;
4. altrimenti resta fuori, e la modalità corrispondente non compare come consigliata.
