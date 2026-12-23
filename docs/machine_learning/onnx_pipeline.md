# Dai pesi al plug-in

```
stato di addestramento (PyTorch) -> controllo -> file .zrn -> controllo nel plug-in
                                 \-> ONNX -> controllo del grafo -> ONNX Runtime contro PyTorch
```

`python -m zygote_ml.export noise-voice` fa tutto (`ML/zygote_ml/export.py`).

## Due uscite, due scopi

- **`.zrn`** è quello che usa il plug-in: un formato proprio, letto da un motore proprio di poche centinaia di righe
  (`Source/DSP/Neural`). Motivi: nel callback audio non si può allocare né aspettare, la rete deve avanzare di un frame alla volta con la
  sua memoria, e un motore generale aggiungerebbe al VST3 più di dieci megabyte.
- **ONNX** serve a chi vuole usare la rete altrove e come seconda verifica: ONNX Runtime e PyTorch devono dare lo stesso risultato.

## Il file .zrn

| Parte | Contenuto |
|---|---|
| intestazione | `ZRN1`, testo JSON: nome, compito, versione, struttura, frequenza, dati e licenze, passi, minuti, validazione |
| struttura | tipo, gruppi, strati, canali |
| pesi | matrici a 8 bit con una scala per riga; il resto in mezza precisione |
| frame di prova | 40 frame di ingresso con l'uscita che PyTorch calcola con gli stessi pesi |
| firma | FNV-1a a 64 bit di tutto il file |

## Controlli prima che un modello suoni

1. firma e dimensioni: un file tagliato o cambiato viene rifiutato con un messaggio;
2. struttura conosciuta, numero di pesi giusto;
3. i 40 frame di prova si ricalcolano **sul computer dell'utente** e devono tornare;
4. solo allora il modulo può usarlo. Senza modello valido il modulo lavora con il DSP.

I test provano file corrotti in ogni parte, tagliati a ogni lunghezza e con strutture impossibili.

## Precisione

I pesi a 8 bit si sommano in aritmetica intera: il risultato è identico bit per bit fra le versioni SSE2 e AVX2. Contro PyTorch a 32 bit
l'uscita audio coincide entro 52-70 dB, molto sotto la differenza fra due reti qualsiasi. Il passaggio a 8 bit ha dimezzato il carico
(da 11,6 a 5,3 % di un core): il costo era leggere i pesi dalla memoria, non moltiplicare.

## GPU

Nel plug-in le reti girano sul processore. Una RTX non è mai necessaria e il callback non aspetta mai una GPU. Non è una rinuncia: misurato sulla RTX 2060 di questo progetto
(`python -m zygote_ml.speed`, rete del rumore, un frame dura 5,33 ms):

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
