# Tempo reale e latenza (ZRLE)

## Regole del callback audio

Nel callback non si alloca memoria, non si prendono mutex, non si leggono file, non si usa la rete, non si caricano modelli e
non si aspetta la GPU. `prepare()` alloca tutto per il caso peggiore (qualità Studio, due canali, ogni metodo);
`configure()` può girare nel thread audio perché usa solo memoria già presente. I test contano le allocazioni durante
l'elaborazione, anche attraverso cambi di qualità, metodo e modulo: il numero atteso è zero.

Il motore lavora a pezzi di al più 256 campioni; l'uscita non dipende dalla dimensione dei blocchi dell'host (test con blocchi
da 1 a oltre la dimensione annunciata).

## Cambi strutturali

Un cambio che altera piano o latenza (accendere un modulo, qualità, corsia, alcuni metodi) avviene in quattro fasi:

1. dissolvenza in 6 ms verso il segnale originale allineato;
2. nuovo piano, azzeramento degli stati interessati;
3. attesa che la nuova catena si riempia (latenza + 30 ms);
4. dissolvenza di ritorno in 12 ms.

Anche la copia ritardata passa dalla vecchia latenza alla nuova con una dissolvenza. L'host viene informato della nuova
latenza dal thread dei messaggi.

## Latenza per qualità (48 kHz)

| | Live | Balanced | Studio |
|---|---|---|---|
| stadio spettrale (uno o più moduli fusi) | 256 campioni, 5,3 ms | 1024, 21,3 ms | 2048, 42,7 ms |
| lo stesso con una rete nel gruppo | 256, 5,3 ms | 1536, 32 ms | 1536, 32 ms |
| De-Hum | 0 | 0 | 0 |
| De-Clip, autoregressivo, Lookahead Short / Normal / Long | 192 / 384 / 640 | uguale | uguale |

*Live* usa una finestra asimmetrica: analisi lunga (risoluzione), sintesi corta (ritardo). I moduli nel tempo dichiarano la
propria latenza secondo i parametri; quando stanno dopo uno stadio con latenza ne risparmiano una parte.

Sopra 88 kHz finestre e passi raddoppiano (stessi millisecondi); De-Click e De-Crackle lavorano internamente fra 44,1 e 88,2 kHz e aggiungono 0,63 ms.

Il motore riporta zero soltanto quando la latenza è zero davvero: tutti i moduli accesi sono senza anticipo.

## Dati verso l'interfaccia

Misure in un triplo buffer senza lock; campioni ed eventi in code ad anello a scrittore e lettore unici. Se l'interfaccia è
lenta si perdono dati per il disegno, mai audio.

## Valori non finiti

Ingressi NaN o infiniti diventano zero all'ingresso; uscite non finite diventano zero. Gli stati ricorsivi hanno pavimenti
contro i numeri denormali.

## Costo

Il carico per modulo è misurato con l'orologio del sistema e mostrato nell'interfaccia. Le misure per i documenti usano il
**tempo di processore del thread** (`QueryThreadCycleTime`), che non cambia se altri programmi occupano la macchina.
