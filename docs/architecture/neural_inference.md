# Inferenza neurale nel plug-in (ZAME)

## Dove sta la rete

Una rete non è un effetto a parte: è un modo in cui un modulo spettrale calcola il suo risultato. De-Noise, De-Reverb, De-Wind,
De-Plosive e De-Bleed hanno un motore DSP e, se il modello c'è, uno neurale e uno ibrido. La rete vive **dentro lo stadio spettrale
comune**, quindi usa la stessa trasformata degli altri moduli: niente seconda analisi, niente latenza in più oltre al suo anticipo.

```
finestra 1024, passo 256 -> [vento] -> [esplosive] -> [rumore] -> [riverbero] -> uscita
                              rete o DSP, frame per frame
```

Un modulo con rete chiede la finestra Balanced e il passo di 256 campioni: su quelli è addestrata.

## Un frame

1. 40 bande di potenza; volume corrente e pavimento corrente per banda; quanto ogni banda conserva la fase da una finestra all'altra;
2. i 128 bin più bassi divisi per il loro livello recente;
3. la rete avanza di un passo e aggiorna la sua memoria;
4. guadagni per banda sul frame da restituire, e sotto 6 kHz un filtro complesso sugli ultimi cinque frame;
5. la riduzione massima e le altre manopole del modulo valgono anche qui.

In *Balanced* l'uscita appartiene al frame di due passi prima (10,7 ms): la rete sente già un po' di ciò che segue. In *Live* appartiene al
frame più nuovo. La latenza dichiarata all'host comprende tutto.

## Motore

`Network` contiene i pesi (condivisi fra tutte le istanze del plug-in), `NeuralStage` la memoria di un'istanza. Pesi a 8 bit, somme intere,
nuclei SSE2 e AVX2 scelti all'avvio, risultati identici. Nessuna allocazione dopo `prepare()`. Una rete costa circa il 5 % di un core.

## Se qualcosa manca

| Situazione | Che cosa succede |
|---|---|
| modello assente o corrotto | il modulo usa il DSP, la vista Models dice perché |
| processore senza AVX2 | versione SSE2, stesso risultato, più lenta |
| frequenza diversa da 48 kHz | le bande si ricalcolano in hertz sulla trasformata attuale |
| cambio di motore durante l'ascolto | dissolvenza verso l'originale, nuovo piano, ritorno |

Il caricamento avviene nel thread dei messaggi, prima dell'uso: il callback vede un modello completo o nessuno.

## Accanto, non al posto

Rete e DSP sbagliano in modo diverso. Il DSP non inventa e non rovina una voce che conosce male, ma non riconosce i rumori che cambiano; la
rete il contrario. Nelle modalità *Hybrid* i due risultati si combinano nello stesso frame.
