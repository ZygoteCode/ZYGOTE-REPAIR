# Dai pesi al plug-in

```
stato di addestramento (PyTorch) -> file .zrn -> ricontrollo nel plug-in, sul computer dell'utente
```

`python -m zygote_ml.export noise-grid-b` fa tutto (`ML/zygote_ml/export.py`).

**ONNX non c'è più.** La 0.1 esportava anche un grafo ONNX, come seconda verifica e per chi volesse usare la rete altrove. La rete della 0.2 ha una memoria che corre lungo il tempo e una che corre lungo lo
spettro, a frame singoli: il grafo ONNX di una struttura così è grande, lento e diverso da ciò che suona nel plug-in. La seconda verifica la fanno i frame di prova dentro al file, calcolati da PyTorch e ripetuti dal
motore in C++. Nessuna dipendenza da ONNX Runtime, né nel plug-in né nell'ambiente di addestramento.

## Perché un motore proprio

Nel callback audio non si può allocare né aspettare; la rete avanza un frame alla volta con la sua memoria; un motore generale aggiungerebbe al VST3 più di dieci megabyte. Il motore
(`Source/DSP/Neural`) è di poche centinaia di righe e legge due strutture: quella della 0.1 (`Voice`) e quella della 0.2 (`Grid`).

## Il file .zrn

| Parte | Contenuto della versione 2 |
|---|---|
| intestazione | `ZRN2`, testo JSON: nome, compito, struttura, frequenza, dati di addestramento, passi, minuti, validazione, risultato misurato |
| compito | quale modulo può usarlo, e se è fatto per Live |
| struttura | larghezza, blocchi, blocchi che guardano avanti, anticipo, passo, parti dello spettro, seconda registrazione, che cosa ascolta dei bin bassi, rotore, parte aggiunta, quota intatta |
| pesi | mezza precisione (16 bit); ogni parte dello spettro porta l'elenco di ciò che ascolta |
| frame di prova | 48 frame di ingresso con le risposte di PyTorch, calcolate con gli stessi pesi arrotondati |
| firma | FNV-1a a 64 bit di tutto il file |

I file della 0.1 (`ZRN1`, pesi a 8 bit) si leggono ancora: servono a *Networks: Version 0.1*, e alle sessioni salvate con quella versione.

## Controlli prima che un modello suoni

1. firma e dimensioni: un file tagliato o cambiato viene rifiutato con un messaggio;
2. struttura conosciuta, numero di pesi giusto, nessun valore che non sia un numero;
3. i frame di prova si ricalcolano **sul computer dell'utente** e devono tornare;
4. solo allora il modulo può usarlo. Senza modello valido il modulo lavora con il DSP.

I test provano file corrotti in ogni parte, tagliati a ogni lunghezza e con strutture impossibili.

## Precisione

I pesi stanno nel file a 16 bit e in memoria a 32. Ingresso e uscita della rete coincidono con PyTorch entro un centomillesimo; l'audio finito entro 43-88 dB, secondo la struttura: il limite è il pavimento
di −48 dB del modo in cui si misura il livello, non i conti. I pesi a 8 bit della 0.1 servivano a leggere meno memoria; quelli della 0.2 sono pochi e si usano 32 volte a frame, quindi restano nella cache.

## GPU

Nel plug-in le reti girano sul processore. Una RTX non è mai necessaria e il callback non aspetta mai una GPU. Non è una rinuncia: misurato sulla RTX 2060 di questo progetto
(rete del rumore della 0.1, un frame dura 5,33 ms; le reti della 0.2 non sono state misurate così):

| Dove | Come | ms per frame | peggiore su cento | del tempo reale |
|---|---|---|---|---|
| RTX 2060, 32 bit | frame per frame | 3,07 | 6,62 | 58 % |
| RTX 2060, 16 bit | frame per frame | 6,58 | 13,4 | 123 % |
| RTX 2060, 32 o 16 bit | tutto l'audio insieme | 0,016-0,018 | – | 0,3 % |
| un core, PyTorch a 32 bit | frame per frame | 1,93 | 2,41 | 36 % |
| un core, ONNX Runtime | tutto l'audio insieme | 0,089 | – | 1,7 % |
| **un core, plug-in, 8 bit** | frame per frame, con ingresso e filtro complesso | circa 0,25 | – | 4-5 % |

La scheda è duecento volte più veloce quando riceve tutto insieme, e più lenta di un core quando deve rispondere ogni 5 ms: il viaggio di andata e ritorno costa più del calcolo, e un frame su cento
arriverebbe tardi. Una rete da 1,49 M di pesi occupa 43 MB di memoria video.
