# Inferenza neurale nel plug-in (ZAME)

## Dove sta la rete

Una rete non è un effetto a parte: è un modo in cui un modulo calcola il suo risultato. Ci sono due posti.

**Dentro lo stadio spettrale comune** (De-Noise, De-Reverb, De-Wind, De-Plosive, De-Bleed). La rete usa la stessa trasformata degli altri moduli: niente seconda analisi, niente latenza oltre al suo anticipo.

```
finestra 1024, passo 256 -> [vento] -> [esplosive] -> [riverbero] -> [rumore] -> uscita
                              rete o DSP, frame per frame
```

**In una corsia propria** (`NeuralLane`: De-Clip e Mouth De-Click). Questi moduli lavorano sul tempo, campione per campione. La corsia fa finestre, trasformata e ritorno solo per la rete, e il modulo prende dal risultato quello che gli
serve: De-Clip soltanto i campioni tagliati, Mouth De-Click soltanto dove il suo rilevatore ha un sospetto e i campioni non si possono ricostruire. Il resto esce bit per bit com'era.

## Una rete per qualità

| Posto | Rete | Anticipo oltre alla finestra |
|---|---|---|
| Live | addestrata nella catena di Live: finestra lunga che finisce ripida, frame ogni 64 campioni | nessuno |
| Balanced | una risposta ogni 10,7 ms per due frame | 10,7 ms |
| Studio | De-Noise, De-Reverb e, dalla 0.3, De-Wind: quella di Balanced con cinque blocchi in più che guardano avanti | 64 ms |
| Studio, altri moduli | la stessa di Balanced | 10,7 ms |
| Musica | solo De-Reverb: strumenti invece di voci | 10,7 ms |

Una qualità senza rete propria usa quella di Balanced. In Live, senza, lavora il DSP (per De-Clip c'è una rete di Live dalla 0.3). Le due reti di Studio sono arrivate con la 0.2.1; le prime due addestrate non rendevano niente, e
si sa [perché](../machine_learning/training_strategy.md).

**Due modi di accoppiare i frame [originale].** Una rete che pensa una volta per due frame li può accoppiare in due modi: 1-2, 3-4, … oppure 2-3, 4-5, … Le reti di Studio li usano tutti e due: lo stesso modello lavora due volte, sfasato di un frame. Ogni frame riceve
due risposte, una da primo della coppia e una da secondo, con altri vicini e un frame di anticipo di differenza, e conta la media. Ciò che le due sbagliano in modo diverso si dimezza. Il carico della rete raddoppia, il picco no: in ogni frame pensa una sola delle due.

| Scene di taratura: errore dB / PESQ / ESTOI | un modo | tutti e due |
|---|---|---|
| De-Noise, Studio | +8,2 / +1,32 / +0,082 | +8,3 / +1,38 / +0,083 |
| De-Reverb, Studio | +4,1 / +1,08 / +0,137 | +4,2 / +1,12 / +0,139 |

In Balanced varrebbe +0,09 dB e PESQ +0,03 (De-Noise) per il doppio del carico: lì resta un modo solo. Una seconda griglia di finestre spostata di mezzo passo toglie lo stesso errore, ma vuole una seconda trasformata per tutti i moduli e rende meno in PESQ; riusare su quella griglia le risposte già date
non rende niente.

**Non due reti diverse.** In prova rispondevano in due: la media di due reti addestrate in modo diverso sbaglia meno di ciascuna, finché sono brave uguali. La rete della 0.1 accanto al secondo pilota rendeva 0,9 dB in più; accanto a
quelle addestrate per intero nulla (De-Noise +8,26 contro +8,25 dB, PESQ +1,26 contro +1,28; De-Reverb +4,04 contro +3,97 dB, PESQ +1,01 contro +1,04; De-Bleed +8,54 contro +8,76 dB), e costava due terzi di calcolo in più. È stata tolta.

**Reti della stessa famiglia [originale].** Raffiche, colpi d'aria e rumore si assomigliano, e la rete di ogni modulo conosce anche gli altri due. In fila, la seconda sentiva ciò che la prima aveva lasciato: non più una
registrazione, ma tracce, che prendeva per qualcosa. Con vento e rumore insieme De-Wind e poi De-Noise facevano PESQ +1,09, De-Noise da solo +1,31. Ora la seconda rete sente la registrazione come l'aveva sentita la prima, e
delle due risposte conta la più bassa, bin per bin. Su un frame grezzo, prima della sovrapposizione, un bin oscilla, e il più piccolo di due sarebbe sempre troppo piccolo: decidono le potenze P₁ (De-Wind) e P₂ (De-Noise) su
dieci millisecondi, con peso P₂² / (10 P₁² + P₂²) alla risposta di De-Wind. Il 10 è la fiducia nella rete di De-Noise, che ha sentito ogni tipo di rumore per quattro ore: quella del vento prevale dove toglie nettamente di più.

| 12 registrazioni ciascuno, PESQ | De-Wind da solo | De-Noise da solo | in fila | insieme |
|---|---|---|---|---|
| vento e rumore | +0,94 | +1,31 | +1,09 | **+1,35** |
| solo vento | **+1,76** | +1,51 | +1,44 | +1,54 |
| solo rumore | +0,57 | **+1,35** | +1,22 | +1,33 |
| strada con vento leggero | +0,51 | **+1,47** | +1,26 | +1,46 |
| all'aperto con vento | +0,68 | **+1,47** | +1,17 | +1,44 |
| vento forte in una stanza tranquilla | +1,22 | +1,31 | +1,22 | **+1,38** |

De-Plosive dopo De-Wind lascia passare: la rete del vento conosce anche i colpi, e li ha già tolti. Da solo passa a De-Noise il suo risultato e basta: fuori da un colpo la registrazione è intatta. Vale solo se il primo modulo dà la sua risposta intera (Mix al 100 %, guadagni a zero, non in Mid/Side), e solo per le reti della 0.2. Difetti di
specie diversa restano in fila, perché rendono di più: stanza e poi rumore +3,9 contro +3,6 dB, rientri e poi rumore +12,3 contro +10,2.

**Dalla 0.4 di nuovo in fila [misurato].** Con le reti della 0.2 contava la risposta più bassa, e il giudice era PESQ. Ma la più bassa di due conta anche dove una sola delle due ha preso la voce per rumore: gli errori si sommano. Le reti di oggi chiudono i guadagni piccoli e non lasciano tracce che la seconda possa scambiare per
qualcosa: ciò che ricevono già pulito lo fanno passare. Sette insiemi (raffiche registrate, telefoni all'aperto, solo rumore, vento e rumore, strada, vento con rumori all'aperto, vento forte in una stanza tranquilla; 152 registrazioni), De-Wind e De-Noise accesi insieme in Balanced, media degli insiemi:

| | voto | ESTOI | PESQ | voce che si sentiva, persa | sparita | rumore, salti, colore |
|---|---|---|---|---|---|---|
| insieme, la più bassa (0.3) | 3,813 | 0,901 | 2,43 | 0,59 dB | 2,2 % | 4,27, 4,31, 4,06 |
| **in fila** | 3,800 | **0,905** | 2,37 | **0,33 dB** | **1,2 %** | **4,33, 4,37, 4,12** |
| la media delle due | 3,776 | 0,906 | 2,50 | 0,38 dB | 1,3 % | 4,24, 4,29, 4,06 |
| la più bassa, ma la media dove una sente chiaramente la voce | 3,788 | 0,904 | 2,45 | 0,41 dB | 1,4 % | 4,27, 4,31, 4,06 |
| la più alta | 3,704 | 0,905 | 2,46 | 0,28 dB | 0,9 % | 4,20, 4,22, 4,02 |

Nel vento vero in fila è meglio anche nei voti (+0,02, +0,01, +0,05); dove di vento non ce n'è affatto è peggio (3,79 → 3,70), perché la rete del vento, che parla per prima, dei rumori ne conosce meno. Le sessioni della 0.2 e della 0.3 tengono la regola di allora. Provato anche: lasciare a De-Noise i colpi d'aria quando lavora dopo
De-Plosive. I voti salgono di 0,02-0,05, ma si perdono da 0,03 a 0,18 dB di voce in più e le parole si capiscono meno: De-Plosive resta al lavoro.

La tabella ha deciso la regola, con le reti di quel momento. Con quelle definitive, stessi insiemi, da insieme a in fila: voto 3,82 → 3,80, ESTOI 0,903 → 0,905, voce persa **0,54 → 0,33 dB**, sparita 1,9 → 1,1 %; in Live 3,50 → 3,50, ESTOI 0,867 → 0,870, 1,02 → 0,91 dB, 3,7 → 3,3 %.

## Le reti della 0.3 (file ZRN3)

Stessa struttura, altre regole attorno. Il motore le riconosce dalla versione del file; quelle della 0.1 e della 0.2 rispondono come prima, bit per bit.

- **I guadagni piccoli si chiudono** ([dsp_formulation 12.3](../mathematics/dsp_formulation.md)): 128 moltiplicazioni per frame.
- ***Reduction* al massimo vuol dire tutto.** Prima restava sempre una quota della registrazione sotto la risposta, a −36…−48 dB: un velo per costruzione.
- **Una risposta sola anche in Studio.** La media di una risposta aperta e di una chiusa rifà il velo. Voti stimati su 24 voci nel rumore con la prima rete di prova: 3,68 con una risposta; 3,46-3,59 con cinque modi di unirne due. Il carico della rete in Studio si dimezza.
- **De-Reverb**: la predizione davanti alla rete comincia dopo 21 ms invece di 48, perché la rete vuole la voce asciutta.
- **De-Clip** può cambiare ogni campione, ma solo dopo che la rete ha detto che qualcosa è stato piegato (sale in 30 ms, dura due secondi). Senza quel sì esce ciò che è entrato, bit per bit, con i soli campioni tagliati ricostruiti. Dove i piatti sono intatti valgono le regole di prima. Il sì vale solo dove si
  sente una nota: delle voci pulite la rete chiama piegato meno di un passo sonoro su 100, di quelle tagliate tre su quattro; nei respiri, nel rumore e nel silenzio prima della prima parola tira a indovinare (da 5 a 11 su 100, tagliato o no). Senza questa regola un respiro apriva i primi secondi di 16 voci pulite su 24; ora 5,
  tutte sotto −44 dB.
- **De-Plosive tiene le reti della 0.2.** Quelle nuove del vento tolgono anche il rumore fermo: giusto contro il vento, sbagliato per un decimo di secondo, perché lascia un buco nel rumore. E un difetto era già della 0.2: su una voce con rumore, senza un solo colpo d'aria, il modulo agiva per il 60 % del tempo, perché prendeva per colpi le
  oscillazioni di ciò che la rete toglie sempre. Ora un colpo deve stare 10 dB sopra la sua media in decibel (un secondo); nel primo mezzo secondo, quando una media non c'è, decide la forma: ciò che manca sotto i 800 Hz almeno 35 dB sopra ciò che manca fra 1,5 e 4 kHz. Dove un fondo si sente (entro 26-36 dB dalla voce), un colpo
  scende fino al fondo, banda per banda, e non oltre. De-Plosive e De-Noise in fila, 20 voci con rumore e colpi, voto di un modello di ascoltatori: 3,90 con la 0.2.1, 4,16 ora.
- **Restano della 0.2** anche le reti di De-Bleed, quella di De-Wind in Live, quella per la musica e quella grande di Mouth De-Click: le nuove non le hanno battute, o non c'erano ([addestramento](../machine_learning/training_strategy.md)).
- **De-Clip ha una rete anche in Live**, addestrata per le finestre di Live: 5,3 ms in più dell'autoregressivo, 13,3 in tutto.
- **I bassi in Studio** ([dsp_formulation 12.4](../mathematics/dsp_formulation.md)): 64 righe distanti 11,7 Hz sotto 750 Hz, viste su sedici frame e tolte su diciassette. Circa 15 000 moltiplicazioni per frame e altrettante nella rete, nessuna latenza in più. Il file dice con un numero se la rete le usa.
- **Mouth De-Click ha due reti, ciascuna per il suo mestiere** ([capitolo 10](../mathematics/dsp_formulation.md)). Una da 22 593 pesi, 34 milioni di moltiplicazioni al secondo per canale, dice dove sta un click; quello che sta da solo si ricostruisce per calcolo. Quelli attaccati fra loro o
  nascosti nella voce vanno alla rete grande della 0.2. Questa ascolta sempre, perché deve ricordare la voce, ma cambia qualcosa solo lì: il carico resta quello della 0.2. In Live non c'è.

Provate e scartate: far scendere piano la chiusura (nessuna differenza nei voti) e tenere fermo dopo la rete il livello delle bande (peggio: 3,77-3,82 invece di 3,86, perché spiana anche la voce).

## Le reti della 0.4 (file ZRN4)

Stessa struttura e stesse regole della 0.3; il file ha un numero in più, la guida.

- **De-Bleed sente due segnali che non sono la registrazione** ([dsp_formulation 8](../mathematics/dsp_formulation.md)): quanto è forte la side-chain in ognuno dei 128 bin più bassi, contro il suo volume corrente, e quanto il filtro ha già tolto, sulla scala della registrazione. Sono due canali in più all'ingresso, 256 valori ogni 5,3 ms; nel filtro in uscita non
  entrano. La prima versione metteva anche il microfono originale fra le cose da cui prendere, come in De-Reverb e De-Clip: ogni centesimo che la rete ne prendeva riportava dentro la rientranza che il filtro aveva tolto.
- **Fra il filtro e la rete non c'è più alcun guadagno.** Quello della 0.3 costava metà della voce persa (1,03 dB contro 0,50 a parità di voto).
- **La rete decide da sola quando non rientra niente**: lo sente dalle guide. Le reti precedenti contavano solo dove il filtro toglieva qualcosa, e quella prudenza valeva un decimo di voto. Senza side-chain, in *Reference + Neural*, passa tutto com'è.
- **Senza side-chain lavora un'altra rete.** Chi sente due guide e le trova mute capisce la voce un po' meno della rete che non ne ha mai avute ([misure](../machine_learning/training_strategy.md)). *Neural* usa perciò quella della 0.2, in due posti suoi (`NetworkSet`, 4 e 5), e *Reference + Neural* la nuova. Il ritardo è lo stesso.
- **Una ripresa comincia quando comincia.** Il pavimento di una rete segue in giù subito e risale di 1,5 dB al secondo. Davanti a una ripresa la traccia è muta, ma quasi mai del tutto: il dither del suo file sta a −96 dBFS, il modello di un preamplificatore soffia a −85. Quel fruscio passava per la stanza, e per 40 secondi la ripresa stava "altissima sopra il pavimento":
  vento e rumore passavano per voce. Errore di De-Wind in *Balanced* dopo otto secondi di dither −10,8 dB invece di −17,5. Ora, finché tutto ciò che si è sentito è fioco (−74 dBFS di rumore bianco) e arriva qualcosa 20 dB più forte di quanto c'era un attimo prima, pavimento, volume e memoria della rete ripartono come all'inizio di una registrazione (`Beginning`): −17,5 dB, come senza
  fruscio, da −96 a −80 dBFS. Una soglia fissa non andrebbe: ci sono registrazioni intere così basse. Dentro la ripresa valgono le regole di prima (silenzio digitale; 25 dB sotto il pavimento è un gate), e un gate su un fondo che nessun livello sa più esprimere lo è per quanto dura. Per i rumori fra −75 e −60 dBFS non c'è regola che valga: li imparano le reti nuove (`mixer.py`,
  `arriving`: una scena su cinque comincia dopo qualcosa di 20–65 dB più basso).
- **Mouth De-Click non ha più una rete grande.** Due reti piccole dentro il modulo dicono dove sono i click e quando schioccano le labbra ([capitolo 10](../mathematics/dsp_formulation.md)).
- **De-Ess** ha le reti di ZYGOTE DEESS 0.6 (`Source/DSP/Zyda/Engine/ZNSE`), con un motore loro: convoluzioni dilatate, una risposta al millisecondo.

## Un frame

1. 40 bande di potenza; volume corrente e pavimento corrente per banda; quanto ogni banda conserva la fase da una finestra all'altra;
2. i 128 bin più bassi divisi per il loro livello recente, e il loro livello;
3. la rete avanza di un passo e aggiorna la sua memoria;
4. guadagni per banda sul frame da restituire, e sotto 6 kHz un filtro complesso su cinque frame, con quello da restituire in mezzo se la latenza lo permette;
5. la riduzione massima e le altre manopole del modulo valgono anche qui.

**Reti che ascoltano due registrazioni.** De-Reverb e De-Clip hanno un DSP che risolve una parte del problema con la matematica giusta. La rete sente il suo risultato e la registrazione com'era, e prende da entrambi: un coefficiente in più per bin,
una quota in più per banda.

## Motore

`Network` contiene i pesi, condivisi fra tutte le istanze del plug-in; `NeuralStage` la memoria di un'istanza. Due strutture: quella della 0.1 (GRU larghe, pesi a 8 bit, somme intere) e quella della 0.2 (`Grid`: la stessa GRU piccola per ogni parte dello
spettro). Nuclei SSE2 e AVX2 scelti all'avvio. Nessuna allocazione dopo `prepare()`.

I prodotti fra una matrice e tutte le parti insieme (`spread`) tengono in registro due vettori per sei righe; quelli della GRU che corre lungo le parti (`columns`) scorrono le colonne. Così i pesi restano nella cache più vicina.

## Se qualcosa manca

| Situazione | Che cosa succede |
|---|---|
| modello assente o corrotto | il modulo usa il DSP, la vista Models dice perché |
| processore senza AVX2 | versione SSE2, stesso risultato, più lenta |
| frequenza diversa da 48 kHz | a 44,1 kHz e multipli la trasformata è di 960 campioni (o multipli): tempi entro il 2 %, e le bande restano sui bin dell'addestramento; a 96 e 192 kHz la trasformata raddoppia, e di ciò che sta sopra i 24 kHz la rete non sente nulla |
| cambio di motore durante l'ascolto | dissolvenza verso l'originale, nuovo piano, ritorno |
| taglio, gate, silenzio digitale | la rete aspetta: pavimento e memoria restano quelli di prima, e ripartono con il suono |
| voce mono su traccia stereo, moduli per canale | una rete sola, finché i due canali sono uguali; quando si separano la seconda parte da ciò che la prima ha sentito |

La riga del silenzio vale mezzo decibel: senza, dopo ogni silenzio il pavimento di rumore restava per molti secondi quello degli zeri, e ogni riproduzione comincia da un silenzio.

Il caricamento avviene nel thread dei messaggi, prima dell'uso: il callback vede un modello completo o nessuno.

**All'apertura solo le intestazioni (dalla 0.4).** Nel plug-in ci sono anche le reti delle versioni precedenti: più di metà dei file, che servono solo alle sessioni fatte allora. Fino alla 0.3 la prima istanza in un programma le leggeva e le controllava tutte prima di aprirsi, e restavano in memoria finché ce n'era una. Ora all'apertura legge di ogni rete la descrizione. I pesi si
leggono, e si controllano (somma, struttura, frame di prova), quando una sessione li chiede: una volta per tutte le istanze, su quattro thread, mentre l'audio continua. Quando nessuno li usa più si restituisce la memoria. Misurato sul computer su cui è nato (Ryzen 5 3600): le 38 intestazioni in 4 ms, le 18 reti di oggi
in 0,12 s; le 27 della 0.3 una dopo l'altra, come allora, in 0,59 s. In memoria restano 18 reti invece di 27.

## Sessioni delle versioni precedenti

Le reti della 0.1 restano nel plug-in. Una sessione salvata con quella versione si apre con *Networks: Version 0.1* e suona come allora, bit per bit; chi vuole passa a *Current*. Vale anche per la rete e le regole di De-Breath.
Provato con il plug-in 0.1.0 pubblicato: 17 sessioni salvate da quello (ogni modulo, catene, Live, Studio, musica, side-chain, 44,1 e 48 kHz), aperte in un host con la 0.2.0, danno gli stessi campioni.

Lo stesso vale per la 0.3 (*Version 0.3*): 36 confronti con il motore della 0.3.0 (ogni modulo, tre qualità), identici campione per campione.

Lo stesso vale per la 0.2 (*Version 0.2*): le sue reti e le regole di De-Hum, De-Breath, De-Click, De-Plosive, Mouth De-Click e dell'analisi della voce. 270 confronti con il motore della 0.2.1 (ogni modulo, catene, tre qualità, 44,1, 48 e 96 kHz): identici campione per campione.
