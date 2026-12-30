# Verso la 0.5.0: Studio MAX

Studio del 30 dicembre 2026. Misure sulle reti della 0.4.0 e sui rivali di oggi, conti, letture. Nessun addestramento: **niente parte senza un ordine del proprietario.**

Segni: **[misurato]** oggi, su registrazioni che nessuna rete ha mai sentito; **[conto]**; **[letto]** nella fonte indicata; **[idea]** nostra, senza prova.

## 1. In breve

- **Dei prodotti provati nessuno ha insieme una bella voce e la voce vera.** Chi prende i voti più alti rifà la voce, e cambia parole e persona. Chi è più fedele di noi è una rete fuori linea venti volte più pesante di quella proposta qui. Studio MAX punta a tutte e due le cose.
- **I voti si perdono solo dove il difetto copre la voce, e quasi solo sotto i 3 kHz.** Nelle raffiche sono 21 punti su 100. Dove la voce si sente siamo già quasi al posto giusto; nelle stanze un po' meno.
- **Togliamo troppo, e buona parte la spiega la formula con cui abbiamo addestrato.** Riguarda tutte le qualità, e correggerla non costa un calcolo in più.
- **La proposta:** una seconda rete, larga e profonda, che lavora solo sotto i 3 kHz. Dove la voce si sente deve dire il vero; dove è coperta deve essere verosimile, e il plug-in lo mostra.
- **Quanto costa** un modulo in Studio MAX: circa 0,36 s di latenza, 0,7–0,85 core, 75 MB di memoria, niente scheda video. Da addestrare: circa 28 ore di scheda, in quattro notti.
- **Che cosa non promettiamo** è nel capitolo 12.

## 2. Dove siamo davvero

Medie di due o tre esami da 24 registrazioni ciascuno **[misurato]**. *Voto*: stima di quello che darebbero degli ascoltatori, da 1 a 5 (NISQA 2.0 e UTMOS). *Lettere*: quelle che un riconoscitore scrive in modo diverso rispetto alla voce pulita. *Persona*: somiglianza con la voce pulita, 1 = identica.

| | | Registrazione | Noi, Studio 0.4 | Il migliore che rifà la voce | Il migliore fuori linea | Voce pulita |
|---|---|---|---|---|---|---|
| **Rumore** | voto | 2,6 | 3,74 | **4,16** | 3,86 | 3,99 |
| | PESQ | 1,9 | 2,78 | 2,42 | **3,21** | |
| | ESTOI | 0,87 | 0,927 | 0,883 | **0,948** | |
| | lettere, persona | 1,9 %, 0,86 | **1,4 %**, 0,87 | 8,4 %, 0,79 | **1,4 %, 0,93** | |
| **Raffiche** | voto | 2,2 | 3,31 | **4,01** | 3,68 | 4,09 |
| | PESQ | 1,4 | 2,07 | 1,97 | **2,38** | |
| | ESTOI | 0,69 | 0,836 | 0,833 | **0,877** | |
| | lettere, persona | **3,9 %**, 0,83 | 8,4 %, 0,85 | 13,4 %, 0,79 | 7,2 %, **0,90** | |
| **Stanze** | voto | 1,9 | 2,97 | **3,98** | 2,06 | 4,05 |
| | PESQ | 1,4 | **2,57** | 1,88 | 1,56 | |
| | ESTOI | 0,63 | **0,857** | 0,788 | 0,663 | |
| | lettere, persona | **3,3 %**, 0,84 | 5,8 %, **0,86** | 8,5 %, 0,70 | – | |

Valori di registrazione, lettere e persona: uno o due esami. Tre cose da dire chiare:

1. **Nei voti siamo dietro a un prodotto generativo in tutti e tre i problemi**, di 0,4 nel rumore, 0,7 nelle raffiche, 1,0 nelle stanze. Fino alla 0.4 non l'avevamo mai provato, e nelle stanze ci credevamo davanti a tutti. Nel rumore il suo voto supera quello della voce pulita: la abbellisce.
2. **Il prezzo che paga è la voce**: sei volte le nostre lettere sbagliate nel rumore, una volta e mezza nelle raffiche e nelle stanze, e una persona meno riconoscibile che nella registrazione rovinata.
3. **Anche noi facciamo danni**: nelle raffiche e nelle stanze un riconoscitore capisce la nostra uscita peggio della registrazione. Nessun esame lo mostrava, perché non lo misuravamo.

Altri punti: con il vento calcolato siamo a 0,07 dalla voce pulita; De-Clip sui tagli forti è di poco dietro a un rivale in PESQ e ESTOI (+1,68 e +0,086 contro +1,73 e +0,092), davanti nell'errore; De-Bleed con side-chain, De-Plosive, De-Hum, De-Click e De-Crackle sono davanti in tutte le misure che abbiamo.

## 3. Che cosa abbiamo scoperto

Tutto **[misurato]** oggi. Per sapere dove si perde, si mette la verità in una parte sola della nostra risposta e si guarda quanto sale il voto.

**3.1 Conta dove il difetto copre la voce.** Un punto è un quadratino di circa 100 Hz per 40 ms; è *coperto* se lì il difetto è più forte della voce.

| | Punti coperti | Noi | Verità solo dove si sente | Verità solo dove è coperto | Voce pulita |
|---|---|---|---|---|---|
| Raffiche | 21 % (7 % dell'energia) | 3,47 | 3,52 | **4,05** | 4,12 |
| Raffiche, secondo esame | 23 % (5 %) | 3,14 | 3,24 | **3,92** | 4,07 |
| Rumore | 15 % (1 %) | 3,87 | 3,89 | **4,05** | 4,07 |
| Stanze | 34 % (26 %) | 3,00 | 3,27 | **3,39** | 3,77 |

Nelle stanze servono tutte e due: la coda di una sillaba sta anche sotto la voce che si sente.

**3.2 E conta sotto i 3 kHz.** Raffiche: se prendiamo dal modello fuori linea solo ciò che sta sotto i 3 kHz il voto va da 3,47 a 3,86, cioè al suo (3,87); se prendiamo solo ciò che sta sopra scende a 3,44. Secondo esame: 3,46 contro 3,13. Stanze con la verità sotto i 3 kHz: 3,65 di 3,77.

**3.3 Prima il livello, poi la fase.** Con il livello giusto sotto i 3 kHz, la nostra fase e dieci passi di un calcolo che la rende coerente, si chiude dal 69 all'83 % della distanza dalla voce pulita; con la fase giusta e il nostro livello, dal 31 al 46 %. PESQ nel rumore: 2,80 noi, 3,80 con il livello giusto, 2,99 con la fase giusta. La parte più grossa si perde dove siamo **troppo bassi**: correggere solo quei punti porta PESQ a 3,80, solo quelli troppo alti a 3,28.

**3.4 Perché siamo troppo bassi.** Una rete che risponde con un numero complesso, e viene punita per la distanza dal vero, abbassa il livello dove è incerta sulla fase: è la media di tutte le voci possibili. È noto in letteratura **[letto: [Wang, Wichern, Le Roux 2021](https://arxiv.org/abs/2108.05470)]**. Con la nostra perdita il livello che conviene alla rete è

$$ \frac{|Y|}{|S|}=\left(\frac{1+\lambda R}{1+\lambda}\right)^{1/c},\qquad R=\left|\mathbb E\,e^{\,i(\varphi_Y-\varphi_S)}\right|,\quad c=0{,}3,\ \lambda=0{,}35 . $$

Nel rumore, sotto i 400 Hz, dove la fase è incerta con $R$ = 0,88, 0,78, 0,67, la formula dice −0,9, −1,7, −2,6 dB. Le nostre reti sbagliano di −0,9, −1,8, −3,1. Nelle raffiche va allo stesso modo, con uno scarto fino a 1 dB; dove $R$ è ancora più piccolo si perde di più, perché è incerto anche il livello. **Il difetto è prima di tutto nella perdita**, e quindi riguarda anche Live e Balanced.

**3.5 Il futuro serve, ma poco.** Il modello fuori linea, se gli si tolgono i secondi che verranno:

| Futuro | 30 ms | 64 ms (il nostro Studio) | 128 ms | 250 ms | 500 ms | 1 s | tutto |
|---|---|---|---|---|---|---|---|
| Raffiche | 3,72 | 3,78 | 3,81 | 3,86 | 3,88 | 3,91 | 3,96 |
| Rumore | 3,79 | 3,81 | 3,85 | 3,89 | 3,90 | 3,95 | 3,96 |

In questo esame del rumore, a parità di futuro, la nostra rete da 2 milioni di pesi (3,87) è già davanti alla sua da 427 (3,81). Un quarto di secondo dà circa metà di ciò che dà la registrazione intera.

**3.6 Una memoria della persona vale 2 dB.** 66 lettori: dati i suoni sopra 1 kHz, indovinare i livelli sotto 1 kHz, cioè quelli che una raffica copre. Dai momenti più simili di altre voci: errore 10,6 dB. Dagli ultimi due minuti della stessa voce insieme alle altre: **8,6 dB**. Dai suoi ultimi 6 secondi: 10,9, niente. Chi taglia l'audio in pezzi di dieci secondi questa memoria non può averla.

**3.7 Riempire solo ciò che è coperto funziona.** Nostra risposta dove la voce si sente, risposta di un modello generativo dove è coperta (prova privata, solo per misurare):

| | Voto | PESQ | ESTOI | Lettere sbagliate | Persona |
|---|---|---|---|---|---|
| Raffiche: noi | 3,47 | 2,25 | 0,861 | **8,1 %** | 0,851 |
| Raffiche: solo il generativo | **4,06** | 2,09 | 0,848 | 13,2 % | 0,793 |
| **Raffiche: riempiti solo i punti coperti** | 3,80 | **2,38** | **0,878** | 11,4 % | **0,862** |
| Rumore: noi | 3,87 | 2,80 | 0,944 | **1,4 %** | 0,870 |
| **Rumore: riempiti solo i punti coperti** | 3,99 | **2,98** | **0,945** | 3,1 % | **0,877** |

Sale tutto tranne le parole: chi riempie deve essere addestrato anche su quelle.

**3.8 Nelle stanze il bersaglio era basso per scelta nostra.** La rete impara una voce in una stanza che muore in 50 ms. Quella voce prende 3,56 e 3,77; la stessa voce asciutta 4,05 e 4,07. Con una coda di 20 ms 3,98, di 10 ms 4,03.

## 4. Studio MAX

```mermaid
flowchart LR
  A[Registrazione] --> B[Studio di oggi<br/>2,1 M pesi, 64 ms]
  A --> L
  B -- risposta e memoria interna --> L[Lente, sotto 3 kHz<br/>12 M pesi, 256 ms di futuro]
  M[Memoria della voce<br/>momenti puliti degli ultimi minuti] --> L
  L --> V[Livello su due griglie]
  L --> F[Fase]
  L --> C[Che cosa è coperto]
  V & F & C --> R[Ricomposizione]
  B -- sopra 3 kHz --> R
  R --> U[Uscita]
```

**La base resta.** Lo Studio di oggi continua a lavorare: dà tutto ciò che sta sopra i 3 kHz, la prima stima di ciò che sta sotto, e la risposta di riserva se il computer non ce la fa.

**4.1 La lente.** 16 fette da 187,5 Hz fra 0 e 3 kHz, un passo ogni 10,7 ms, larghezza 256, dieci blocchi. Ogni blocco: una memoria lungo il tempo (GRU) con due o tre passi di futuro, uno scambio fra le 16 fette, uno strato denso con porta. Tre blocchi su dieci guardano anche quattro secondi indietro e la memoria della voce. Sente la registrazione su finestre da 21 e da 85 ms, la risposta di Studio e ciò che Studio pensa.

| | Live | Balanced | Studio | **Studio MAX** | Modello fuori linea |
|---|---|---|---|---|---|
| Pesi, milioni | 0,6 | 1,5 | 2,1 | **14** | 427 |
| Blocchi × larghezza | 5 × 64 | 5 × 96 | 10 × 96 | **10 × 96 + 10 × 256** | 12 doppi × 512 |
| Miliardi di moltiplicazioni al secondo | 1,4 | 1,6 | 2,9 | **22** | circa 490 |
| Futuro | 0 | 11 ms | 64 ms | **256 ms** | fino a 12 s |

Perché 22 e non 100: fino a 15 miliardi ogni raddoppio vale circa 0,09 di PESQ **[letto: [Chen et al. 2023](https://arxiv.org/abs/2309.07757)]**, poi la curva si piega **[letto: [Zhang et al. 2024](https://arxiv.org/abs/2406.04269)]**. E i nostri calcoli vanno tutti dove si perdono i voti.

**4.2 Livello e fase, due uscite.** La fase viene dal filtro su cinque frame di oggi, il livello da un'uscita sua. Nella perdita la fase si confronta a livello vero, così sbagliarla non conviene più pagarla in volume:

$$ \ell=\big(|Y|^c-|S|^c\big)^2+2\lambda\,|S|^{2c}\big(1-\cos(\varphi_Y-\varphi_S)\big) . $$

Il minimo in $|Y|$ è $|S|$ per qualunque incertezza della fase. Che stimare livello e fase in parallelo renda è già stato visto **[letto: [Lu, Ai, Ling 2023](https://arxiv.org/abs/2308.08926)]**.

**4.3 Dove si sente, il vero; dove è coperto, il verosimile. [originale nella forma]** In ogni punto, durante l'addestramento, si sa quanto il difetto copre la voce: $\kappa=\sigma\!\big(-r/1{,}5\ \mathrm{dB}\big)$, con $r$ il rapporto locale fra voce e difetto. La perdita del 4.2 conta $1-\kappa$. Il critico, la seconda rete che distingue una voce vera da una finta, non vede la risposta ma un composto:

$$ Z=(1-\kappa)\,S+\kappa\,Y,\qquad \frac{\partial\mathcal L_{\text{critico}}}{\partial Y}=\kappa\,\frac{\partial\mathcal L_{\text{critico}}}{\partial Z} . $$

Dove la voce si sente il critico vede la verità, e non può chiedere niente. Il livello esce in due versioni: una *prudente*, che impara ovunque dalla perdita del 4.2, e una *piena*, che dove è coperto impara dal composto e resta legata alla prima solo da un vincolo largo. Nel plug-in una manopola passa dall'una all'altra. Finora critico e fedeltà tiravano da parti opposte sullo stesso punto ([addestramento](../machine_learning/training_strategy.md)). Nella parte finale una rete che riconosce i suoni della lingua, con licenza libera e **diversa da quella che fa da giudice**, ascolta il composto, perché ciò che si riempie dica le stesse parole.

**4.4 Memoria della voce. [originale nella forma, idea]** Fino a 128 momenti puliti e diversi fra loro degli ultimi dieci minuti, più gli ultimi quattro secondi interi. Si cerca con ciò che si sente e si legge ciò che non si sente: con $\rho_i$ quanto si sente la fetta $i$,

$$ w_m=\operatorname*{softmax}_m\ \frac{1}{\sqrt d}\sum_i \rho_i\,\langle q_i,k_{i,m}\rangle,\qquad u_i=\sum_m w_m\,v_{i,m} . $$

I pesi $w_m$ sono gli stessi per tutte le fette: quelle che si sentono trovano il momento, quelle coperte ne leggono i bassi. Cercano anche le fette sopra i 3 kHz della base, che una raffica copre di rado. Resta nella memoria dell'istanza, non si salva e non esce dal computer.

**4.5 Due griglie, un suono. [idea]** Il livello esce su finestre da 21 e da 85 ms: la prima vede gli attacchi, la seconda separa le parziali. Il suono è quello che le soddisfa meglio tutte e due, trovato in pochi passi di FFT a partire dalla fase del filtro:

$$ y\leftarrow\sum_g\omega_g\,\mathrm{STFT}_g^{-1}\!\Big[A_g\,e^{\,i\angle\mathrm{STFT}_g\,y}\Big] . $$

In simulazione, nelle raffiche e con livelli sbagliati a caso di 4 dB, il voto passa da 3,2 (una griglia, il caso migliore) a 3,5, PESQ da 2,7 a 3,2 **[misurato]**. Gli errori erano indipendenti; quelli di una rete lo saranno meno. Per questo è una prova con una soglia.

**4.6 Stanze: voce asciutta.** Bersaglio con una coda di 15 ms invece di 50.

**4.7 Reti separate.** Una rete per difetto, come sempre. Imparano insieme solo la prima parte: che cos'è una voce.

## 5. Le altre qualità e gli altri moduli

La scoperta del 3.4 vale per tutte. **Live, Balanced e Studio di De-Noise, De-Wind e De-Reverb**: poche decine di minuti a testa con la perdita nuova, a partire dai pesi di oggi. Nessun calcolo in più nel plug-in. È il lavoro che rende di più per minuto.

| Modulo | Che cosa si fa |
|---|---|
| De-Reverb, De-Wind, De-Noise | Studio MAX, e perdita nuova nelle tre qualità |
| De-Bleed | Studio MAX dopo i primi tre; senza side-chain la memoria della voce può dire chi tenere **[idea]** |
| De-Clip | perdita nuova; Studio MAX solo se non basta per i tagli forti |
| De-Plosive, Mouth De-Click, De-Breath, De-Ess, De-Hum, De-Click, De-Crackle | in Studio MAX usano ciò che hanno in Studio: una rete più grande non li migliorerebbe |

## 6. Il motore

**Colonne invece di blocchi.** Un core di questo processore (Ryzen 5 3600) fa 35–41 miliardi di moltiplicazioni al secondo quando una matrice incontra 16 colonne o più, 14–22 quando ne incontra una **[misurato]**. Le 16 fette *sono* 16 colonne: si va al massimo a ogni passo, senza aspettare blocchi lunghi. Lo scambio fra le fette è un'attenzione e non una GRU perché così resta un prodotto fra matrici.

**Quanto pesa un modulo.** Oggi Studio usa il 9,6 % di un core per De-Noise e De-Wind, il 21,8 % per De-Reverb **[misurato, un canale]**; due canali legati condividono la rete.

| Per modulo | Studio | Studio MAX **[conto]** |
|---|---|---|
| Processore | 0,1–0,2 core | 0,7–0,85 core, quasi tutti su thread separati |
| Memoria | 8 MB | 48 MB di pesi condivisi fra le istanze, 25 MB a istanza |
| Scheda video | niente | niente |
| Latenza | 85 ms | 363 ms: finestra 21, futuro 256, blocco 43, riserva 43 |
| Nel pacchetto | 4,6 MB | circa 12 MB con pesi a 8 bit, 24 con pesi a 16 |

**Thread.** Il callback audio fa Studio, come oggi, e scambia dati senza mutex con pochi thread di lavoro, comuni a tutte le istanze. Ogni 43 ms consegna quattro passi e ritira quelli pronti.

**Se un pezzo arriva tardi** si sente la risposta di Studio, con una dissolvenza; il plug-in conta i pezzi in ritardo e li mostra. Il suono non salta mai.

**In esportazione** nessun ripiego: il callback calcola da sé, quindi il file è sempre Studio MAX. Alcuni programmi non dicono che stanno esportando; il motore lo capisce anche dal ritmo delle chiamate.

**Stessa risposta sempre.** Ogni passo dipende solo da quali passi ha davanti e dietro, non da come sono raggruppati: tempo reale ed esportazione danno lo stesso suono. È un test, non una speranza.

**Senza AVX2** Studio MAX non si accende e il plug-in lo dice. **La scheda video** resta fuori: a questo peso non serve.

## 7. Nell'interfaccia

- *Quality*: una quarta voce, **Studio MAX**. Le sessioni e le automazioni di prima restano uguali: il meccanismo c'è già (`GrownChoice`).
- ***Rebuild***, 0–100 %, solo in Studio MAX: quanto riempire dove la voce era coperta. A 0 resta la stima prudente.
- **I punti ricostruiti hanno un altro colore** nello spettro, e un numero dice quanti sono. Ciò che è perduto non si ritrova: si può solo immaginarlo bene, e l'utente deve saperlo.
- L'assistente può proporre Studio MAX, mai accenderlo.

## 8. Addestramento

**Che cosa costa un passo** (4 pezzi da 5,5 s, RTX 2060) **[misurato con numeri a caso]**: la lente da 256 prende 0,54 s e 5,3 GB, oppure 0,76 s e 1,2 GB se ricalcola invece di ricordare. Ricalcolandone poco più di metà, con base, perdite e critico: circa 0,8 s e poco più di 4 GB **[conto]**; di giorno ne sono liberi 4,9. Otto ore sono 36 000 passi, 218 ore di suono.

Come si risparmia:

1. **Si cresce, non si ricomincia.** La base è già addestrata e resta ferma. La lente parte con cinque blocchi; a un quarto del tempo ogni blocco si sdoppia, e l'uscita del nuovo parte da zero, così la rete non peggiora nel passaggio. Con le reti per i testi si risparmia molto **[letto: [Bu 2025](https://arxiv.org/abs/2511.04981)]**; sull'audio non è stato misurato.
2. **Una notte per la voce, poche ore per difetto.** Che cos'è una voce sotto i 3 kHz è uguale per tutti: si impara una volta, con i quattro difetti mescolati, poi ogni rete va per la sua strada.
3. **Perdite solo dove si lavora**: sotto i 3 kHz bastano 8 000 campioni al secondo, un sesto.
4. **Il critico entra nell'ultimo quarto**, non a metà.
5. Muon, scene mescolate sulla scheda, mezza precisione: come oggi.

## 9. I dati

Per cominciare bastano quelli che ci sono. In letteratura contano i tipi di rumore e la varietà di stanze, non le ore **[letto: [Zhang et al. 2024](https://arxiv.org/abs/2412.14890), [Li et al. 2025](https://arxiv.org/abs/2506.23859)]**. Da aggiungere, solo se autorizzati:

| Per | Raccolta | Licenza | Peso |
|---|---|---|---|
| stanze | Università di Rochester, 14 ambienti ([figshare 26801089](https://api.figshare.com/v2/articles/26801089)) | CC BY 4.0 | 0,1 GB |
| stanze | [BUT ReverbDB](https://speech.fit.vut.cz/software/but-speech-fit-reverb-database): 9 ambienti, fra cui una camera d'albergo e una scala | CC BY 4.0 | 8,7 GB |
| rumori | [GESMA](https://zenodo.org/records/18315044), 2026: mercati, mezzi di trasporto, scuole; 62 ore da telefoni | CC BY 4.0 | 18,5 GB |
| rumori, in alternativa | [Freesound, copia LAION](https://huggingface.co/datasets/benjamin-paine/freesound-laion-640k): circa 9 000 clip CC0 e CC BY; molta più varietà, ma la pagina dice «solo per ricerca»: da chiarire prima | per clip | circa 12 GB |
| microfono in mano | [colpi e fruscii](https://zenodo.org/records/6414673) | CC BY 4.0 | 0,01 GB |
| solo per giudicare | due modelli aperti usciti in autunno | da controllare | meno di 1 GB |

Licenza e peso delle prime due sono stati ricontrollati oggi sulla pagina; gli altri si ricontrollano prima di scaricare. Restano validi i cinque minuti di vento e di stanza registrati con i microfoni di casa, che nessun archivio sostituisce.

## 10. Prima le prove brevi

Prima si scrive tutto: rete, perdite, esami, motore, interfaccia, test. Poi **un solo giro** di prove, in una notte: ognuna parte dalla migliore di quelle prima, e la scelta la fa la condizione scritta qui, senza aspettare nessuno. Chi non la supera resta fuori.

| | Prova | Minuti | Passa se |
|---|---|---|---|
| P1 | Livello e fase separati nella perdita, Studio di oggi, vento e rumore | 40 | PESQ +0,10; lettere non peggio; voto non sotto −0,02 |
| P2 | Vero e verosimile (4.3), vento | 40 | voto +0,10 nelle raffiche; ESTOI, lettere e persona non peggio |
| P3 | Lente larga 192 e 256, vento | 120 | voto +0,10 su P2; se differiscono meno di 0,03 vince la piccola |
| P4 | 128 ms di futuro invece di 256 | 60 | se perde meno di 0,03 si sceglie 128: 0,24 s di latenza invece di 0,36 |
| P5 | Memoria della voce | 45 | errore nei bassi coperti −0,5 dB, o voto +0,04 |
| P6 | Due griglie | 30 | voto +0,03 o PESQ +0,10 |
| P7 | Stanze con bersaglio da 15 ms, Studio di oggi | 30 | voto +0,10; lettere non peggio |
| | **Somma** | **365** | |

## 11. Esami

Quelli della 0.4 (silenzio davanti, tagli, gate, ogni modalità, voci pulite, rivali), più:

1. **lettere e persona**, sempre: mai peggio dello Studio di oggi, e nelle raffiche e nelle stanze si deve scendere verso la registrazione;
2. **voto, errore e livello separati fra punti che si sentono e punti coperti**;
3. dove la voce si sente, voce persa non più di oggi (0,3 dB nel rumore e nelle raffiche);
4. tempo reale ed esportazione uguali; pezzi in ritardo zero con il processore al 70 %; otto istanze insieme;
5. **ascolto**: i voti sono modelli di ascoltatori, non ascoltatori. Una pagina con coppie alla cieca, anche contro i rivali, resta il giudice finale.

**Obiettivi**, dalle misure dei capitoli 2 e 3. Sono obiettivi, non promesse; si pubblica un modulo se fa almeno metà della strada e non peggiora niente.

| Studio MAX | Voto | PESQ | ESTOI | Lettere | Persona |
|---|---|---|---|---|---|
| Rumore | 3,74 → 3,90 | 2,78 → 3,15 | 0,927 → 0,945 | 1,4 → 1,4 % | 0,87 → 0,91 |
| Raffiche | 3,31 → 3,70 | 2,07 → 2,35 | 0,836 → 0,875 | 8,4 → 6 % | 0,85 → 0,88 |
| Stanze | 2,97 → 3,55 | da rifare con il bersaglio nuovo | | 5,8 → 4,5 % | 0,86 → 0,88 |

## 12. Rischi, e che cosa non promettiamo

- **Nei soli voti il prodotto generativo può restare davanti.** Nel rumore e nel vento calcolato prende più della voce vera: per superarlo bisognerebbe abbellire la voce, cioè cambiarla. La distanza può scendere da 0,4–1,0 a 0,3–0,4. In PESQ, chiarezza, parole e persona l'obiettivo è stargli davanti ovunque.
- **Nelle raffiche il modello fuori linea è l'avversario più duro**: ha venti volte i calcoli e tutto il futuro.
- **Riempire può sbagliare parole.** È il rischio più serio, ed è per questo che ha un esame, un riconoscitore nell'addestramento e una manopola.
- **Otto ore per la base potrebbero non bastare.** Le prove brevi dicono in fretta se la strada è giusta, non dove finisce.
- **0,36 s** vanno bene per montare e mixare, non per registrare. Un equalizzatore molto diffuso ha una modalità da [1,5 s](https://www.fabfilter.com/help/pro-q/using/processingmode), quindi i programmi reggono ritardi così; ognuno va provato.
- **Brevetti.** [US 12,542,148](https://patents.google.com/patent/US12542148B2/en) rivendica la combinazione di una rete per ogni banda, transformer alternati nel tempo e nella frequenza e una maschera complessa. La nostra struttura è un'altra (GRU, livello e fase separati, memoria), ma non è un parere legale: serve prima di vendere.
- **Pacchetto**: da 116 a circa 165 MB con i pesi a 8 bit, 210 a 16.

## 13. Guardato e lasciato

| Idea | Perché no |
|---|---|
| Risolvere di nuovo la predizione della stanza con la risposta della rete | recupera 0,397 dell'errore contro 0,388 di quella che c'è già **[misurato]** |
| Ridare il livello con una tabella, senza addestrare | PESQ +0,11 ma voto −0,04: rialza anche il rumore **[misurato]** |
| Correggere i livelli di banda nelle stanze | 2,84 → 2,88: conta la struttura fine **[misurato]** |
| Copiare la struttura dei modelli fuori linea | venti volte i calcoli, e un brevetto |
| Imparare dalle risposte di un rivale | non è nostro, e i suoi dati non si conoscono |
| Diffusione | molti passi per ogni frame |
| Pesi a 8 bit nei calcoli | da 1 a 1,6 volte più veloci senza istruzioni apposite, e perdita di qualità da curare; nel file sì |
| Attenzione guidata dalle armoniche | da 0,05 a 0,14 di PESQ in letteratura: dopo |
| Studio MAX che insegna a Live | promettente, ma prima deve esistere |

## 14. Calendario

| | Che cosa | Scheda |
|---|---|---|
| 1 | Codice di tutto, test compresi; documenti | – |
| 2 | **Notte 1**: prove brevi | 6 h 05 |
| 3 | Scelte secondo le condizioni, correzioni | – |
| 4 | **Notte 2**: la base della lente | 8 h |
| 5 | **Notte 3**: De-Reverb 3 h, De-Wind 2 h 30, De-Noise 2 h 30 | 8 h |
| 6 | **Notte 4**: nove reti piccole 3 h 45, De-Bleed MAX 2 h | 5 h 45 |
| 7 | Esami, preset, pubblicazione della 0.5.0 | – |
| | **Somma** | **27 h 50** |

Su una RTX 4090 a noleggio sarebbero fra 6 e 10 ore **[stima, da classifiche pubbliche]**, fra [0,4](https://aicomputeradar.dev/compute/rent/vast-ai) e [0,9](https://www.runpod.io/pricing) dollari l'ora, più 45–60 GB da caricare.

## 15. Che cosa deve decidere il proprietario

1. **Ricostruire dove la voce è coperta?** Consigliato: sì, solo in Studio MAX, con *Rebuild* e i punti in un altro colore. Senza, metà del guadagno nei voti se ne va.
2. **Quanto pesante?** Consigliato: 0,36 s e 0,7–0,85 core a modulo; meno futuro se la prova P4 dice che basta.
3. **Dove addestrare?** Consigliato: su questa scheda, quattro notti separate, ognuna con il suo via.
4. **Download?** Consigliato: stanze, colpi sul microfono e GESMA, circa 28 GB; i due modelli aperti solo per giudicare.
