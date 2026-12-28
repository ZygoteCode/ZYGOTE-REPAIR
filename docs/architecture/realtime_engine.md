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
| lo stesso con una rete nel gruppo | 256, 5,3 ms | 1536, 32 ms | 1536, 32 ms; De-Noise, De-Reverb o (dalla 0.3) De-Wind 4096, 85,3 ms |
| due di questi tre insieme | 256, 5,3 ms | 2048, 42,7 ms | 7168, 149 ms |
| tutti e tre | 256, 5,3 ms | 2560, 53,3 ms | 10240, 213 ms |
| De-Hum | 0 | 0 | 0 |
| De-Clip, autoregressivo, Lookahead Short / Normal / Long | 192 / 384 / 640 | uguale | uguale |
| De-Clip con la sua rete, Short / Normal / Long | 448 / 640 / 896, cioè 9 / 13 / 19 ms (dalla 0.3; prima lavorava l'autoregressivo) | 1856 / 2176 / 2688, cioè 39 / 45 / 56 ms | uguale |
| Mouth De-Click, Neural Repair (dalla 0.3) | 13,7 ms | 1536, 32 ms, con la rete grande accanto (senza: 23,7 ms) | uguale |
| Mouth De-Click con la rete della 0.2 | in Live lavora il rilevatore piccolo, 10,7 ms | 1536, 32 ms | uguale |

*Live* usa una finestra asimmetrica: analisi lunga (risoluzione), sintesi corta (ritardo). I moduli nel tempo dichiarano la
propria latenza secondo i parametri; quando stanno dopo uno stadio con latenza ne risparmiano una parte.

Sopra 88 kHz finestre e passi raddoppiano (stessi millisecondi); De-Click e De-Crackle lavorano internamente fra 44,1 e 88,2 kHz e aggiungono 0,63 ms.

**44,1 kHz e multipli (dalla 0.2).** Le reti hanno imparato a 48 kHz, su finestre di 21,3 ms. Con 1024 campioni a 44,1 kHz la finestra dura il 9 % in più: ogni voce sembra più lenta, ogni parziale cade in un altro posto.
La trasformata accetta ora anche i fattori 3 e 5, e a 44,1 kHz è di 960 campioni (1920 a 88,2, 3840 a 176,4): 21,8 ms, il 2 % in più. Che cosa perde una rete a 44,1 kHz rispetto alle stesse 24 registrazioni a 48 kHz:

| | 1024 campioni (0.1): errore, PESQ, ESTOI | 960 campioni |
|---|---|---|
| De-Noise, rete della 0.1 | -0,64 ± 0,17 dB, -0,061, -0,0043 | -0,18 ± 0,07 dB, -0,027, -0,0008 |
| De-Noise, pilota della 0.2 | -0,35 ± 0,29 dB, -0,104, +0,0008 | +0,09 ± 0,12 dB, -0,032, -0,0004 |
| De-Wind | -0,60 ± 0,11 dB, -0,063, -0,0024 | -0,06 ± 0,03 dB, -0,030, -0,0002 |
| De-Reverb | -0,22 ± 0,06 dB, -0,059, -0,0025 | -0,06 ± 0,03 dB, -0,020, -0,0008 |
| De-Bleed | -0,82 ± 0,35 dB, +0,000, +0,0001 | -0,22 ± 0,25 dB, -0,013, +0,0002 |

Restava un errore più nascosto. Le 40 bande di una rete erano calcolate sulle frequenze esatte, ma sotto i 500 Hz una banda è larga un bin o due: con bin di 45,9 Hz invece di 46,9 vi cadevano parziali diverse da quelle
dell'addestramento. La rete addestrata per quattro ore, più precisa del pilota, ci perdeva in media 0,38 dB e in tre registrazioni con voci basse da 1,2 a 3,1 dB, tutti sotto i 500 Hz. Ora le bande restano sui bin con cui
la rete ha imparato, come se la voce fosse più alta di un terzo di semitono, e la prima e l'ultima banda contano gli stessi bin: +0,03 ± 0,03 dB, -0,008, +0,0005 rispetto a 48 kHz, su nessuna registrazione peggio di 0,1 dB.

A 96 e 192 kHz l'ultima banda faceva la media fino a 48 e 96 kHz, e il fruscio che un convertitore sposta negli ultrasuoni passava per rumore acuto. Le reti della 0.2 ascoltano solo fino a 24 kHz, come nell'addestramento;
ciò che sta sopra riceve il guadagno dell'ultima banda. Prima 0,08 dB (96 kHz) e 0,12 dB (192 kHz) in meno rispetto a 48 kHz, ora 0,01.

Le reti finite della 0.2 rispetto alle stesse 24 registrazioni a 48 kHz (errore, PESQ, ESTOI):

| | 44,1 kHz | 96 kHz |
|---|---|---|
| De-Noise | +0,03 ± 0,03 dB, -0,008, +0,0005 | 0,00 dB, -0,002, 0,0000 |
| De-Noise, Live | -0,03 ± 0,05 dB, +0,013, +0,0003 | 0,00 dB, 0,000, 0,0000 |
| De-Reverb | +0,02 ± 0,02 dB, +0,006, +0,0003 | 0,00 dB, +0,001, 0,0000 |
| De-Wind, vento registrato | +0,02 ± 0,01 dB, +0,002, +0,0004 | 0,00 dB, 0,000, 0,0000 |
| De-Plosive | -0,33 ± 0,24 dB, +0,001, 0,0000 | -0,06 ± 0,06 dB, 0,000, 0,0000 |
| De-Bleed | +0,06 ± 0,07 dB, -0,015, +0,0002 | -0,01 ± 0,01 dB, -0,002, 0,0000 |

La latenza di una rete in Balanced scende da 34,8 a 32,7 ms. Le sessioni della 0.1 (*Networks: Version 0.1*) tengono la trasformata di allora: 265 confronti a 44,1, 48, 88,2 e 96 kHz fra i due motori, tutti uguali bit per bit.

**A turno (dalla 0.2).** In Balanced e Studio una rete pensa una volta per due frame, e lavora quindi un frame sì e uno no. Se più reti dello stesso stadio partissero insieme, tutto il lavoro cadrebbe nello stesso callback: con cinque reti,
cinque volte il lavoro in un frame e niente nel successivo. La seconda, la quarta e così via cominciano un frame dopo: il picco si dimezza, latenza e carico medio restano quelli. Conta con i buffer piccoli. Le reti proprie di Studio pensano due volte,
una per frame ([perché](neural_inference.md)): da sole il picco non cambia, insieme si somma.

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
