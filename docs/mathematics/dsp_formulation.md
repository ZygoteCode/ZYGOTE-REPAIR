# Formulazione matematica dei moduli DSP

Questo documento descrive ciò che il codice fa, modulo per modulo, con le formule usate. Dove un metodo viene dalla
letteratura la fonte è citata (dati completi in `docs/research/scientific_literature.md`); dove la formulazione è di
ZYGOTE REPAIR è segnata con **[originale]**. "Originale" significa che è stata ricavata qui e non trovata in questa
forma nelle fonti lette: non è una ricerca di anteriorità brevettuale.

I valori numerici sono quelli attuali. Le misure che li hanno decisi sono in `docs/validation/`.

Convenzioni: $f_s$ frequenza di campionamento; $x[n]$ ingresso; $X(k,t)$ trasformata del frame $t$ nel bin $k$;
$P=|X|^2$ normalizzata con $1/N^2$; "dB" è sempre $10\log_{10}$ di una potenza.

## 0. Principi comuni

**Nessun difetto, nessuna modifica.** Ogni modulo nel tempo restituisce l'ingresso ritardato, bit per bit, quando non
trova il suo difetto. I moduli spettrali tendono a guadagno 1. È la prima cosa che i test controllano.

**Una sola trasformata.** De-Wind, De-Bleed, De-Noise, De-Reverb e De-Ess spettrale lavorano uno dopo l'altro sullo
stesso spettro: la latenza si paga una volta.

| Qualità | Finestra (48 kHz) | Passo | Latenza |
|---|---|---|---|
| Live | 1024, asimmetrica | 64 | 256 campioni |
| Balanced | 1024, radice di Hann | 256 | 1024 |
| Studio | 2048, radice di Hann | 256 | 2048 |

A frequenze di campionamento doppie finestre e passi raddoppiano, quindi i tempi in millisecondi restano uguali.

**Anticipo gratuito [originale].** L'analisi della voce gira una volta sola sull'ingresso del motore. Un modulo che sta
dopo una latenza $U$ legge frame che per lui sono nel futuro: gli serve un anticipo proprio di
$\max(0,\,L-(U-U_a))$, con $L$ anticipo richiesto e $U_a$ ritardo dell'analisi.

**Analisi condivisa.** Ogni 5,3 ms: livello in 14 bande, pavimento di rumore per banda (minimo su 1,6 s di medie a
memoria finita di 8 frame, per un fattore di correzione misurato banda per banda), altezza e sonorità
dall'autocorrelazione dello spettro compresso, sibilanza, respiro, attacchi. Sotto una nota tenuta il pavimento sale di
1,2 dB/s al massimo (punto 4). Una media a memoria finita e non ricorsiva:
quella ricorsiva ricorda una voce per un terzo di secondo dopo la sua fine.

**Il silenzio non insegna.** Una registrazione montata contiene zeri. Un pavimento di rumore che li segue vale zero anche dopo, e
un modello che continua per conto suo li riempie. Perciò: un frame digitalmente muto non aggiorna alcun pavimento, uno 30 dB sotto il
pavimento noto solo dopo 3 s; De-Hum e De-Bleed non tolgono mai più di quanto c'è. Prima di questa regola De-Hum scriveva il suo ronzio nei tagli e De-Wind perdeva
5,5 dB su 9,2 nei secondi seguenti.

**Offset costante [originale nella forma].** Un convertitore con un offset disturba quasi ogni modello (De-Crackle −9 dB con 0,05). Si riconosce
dalla **fermezza**: medie di 0,1 s, mediana $m$ e distanza interquartile $d$ delle ultime 32; è un offset se $|m|>0{,}001$ e
$d<|m|/4$. Vento, esplosive e ronzio hanno medie grandi ma non d'accordo fra loro, e il segnale resta bit per bit com'era. I moduli non lo vedono mai; in uscita torna
al suo posto, a meno che De-Hum sia acceso: nessuna riparazione non richiesta.

*Numero di armoniche* **[originale]**: con $a_h$ altezza dell'armonica $h$ sopra gli avvallamenti vicini nello spettro
compresso,

$$ N_{arm}=\frac{\left(\sum_h a_h\right)^2}{\sum_h a_h^2}, $$

numero di partecipazione: vale 1 per un tamburo o un tono, tipicamente 2-7 per una voce. Evita che una cassa o un
rullante passino per voce.

## 1. De-Clip

**Livello di taglio.** Per ogni polarità si cercano corse di almeno 3 campioni uguali entro lo 0,15 %, entrate e uscite
con uno spigolo (salto ai bordi maggiore di 6 volte le differenze interne) e raggiunte *in salita*: in un segnale
quantizzato grossolanamente ogni gradino è piatto ma arriva da un altro piatto. Il livello vale quando due corse
concordano entro lo 0,4 %, e decade appena un campione lo supera dell'1 %. Corse oltre 5 ms non sono clipping.

*Livello sfocato* **[originale]**. Quasi ogni file tagliato che si incontra è stato poi ricampionato o codificato: due campioni di un piatto non sono più uguali, e la ricerca di
piatti non trova nulla (+0,1 dB su un taglio seguito da un filtro a 16 kHz). Restano due segni. La *densità* delle ampiezze ha una gobba stretta (±0,25 dB) al vecchio livello: mezzo
decibel contiene almeno il doppio di campioni di quanti ne aspetterebbero i due decibel sotto. E le semionde che finiscono lì sono *piatte*: il tempo sopra −0,5 dB è più del 55 % di quello
sopra −3 dB (una sinusoide 43 %, una voce meno). Insieme non sono mai comparsi in 90 voci pulite, compresse e limitate. Un piatto resta esatto finché niente lo supera: qualunque filtro fa
oltrepassare di più di 0,05 dB almeno lo 0,4 % dei campioni, un taglio vero nessuno.

Il filtro sbava anche gli spigoli, tanto più quanto più stretta è la banda $B$ (misurata dall'analisi comune: spettro medio sotto il bordo contro il momento più forte oltre il
bordo). Contano come tagliati i campioni entro 0,6 dB dal livello per $B>17$ kHz, 1,8 dB a 12 kHz, 2,1 dB a 8 kHz con un campione in più per lato. Dopo i primi 1,5 s, autoregressivo:

| dopo il taglio | nessun filtro | 44,1 kHz e ritorno | fino a 16 kHz | 11 kHz | 7,8 kHz | 3,8 kHz |
|---|---|---|---|---|---|---|
| ricerca di piatti | +10,3 | +4,2 | +0,3 | 0,0 | 0,0 | 0,0 |
| con il livello sfocato | +10,3 | +8,3 | +6,1 | +3,7 | +3,8 | +1,1 |

Da solo il modulo ha bisogno di qualche picco per trovare il livello, e la prima sillaba resta com'è. L'assistente lo misura prima e lo fissa come soglia: su sei file tagliati e passati a 16 kHz, dal primo
campione, +9,2 dB invece di +5,2.

**Informazione disponibile.** Di un campione tagliato si sa solo che $|y|\ge\theta$. Solo quei campioni cambiano, e
possono solo crescere.

**Autoregressivo.** Modello $x[n]=-\sum_{j=1}^{p}a_jx[n-j]+e[n]$ stimato su una finestra attorno al punto (Janssen et al.
1986). I campioni ignoti $u$ minimizzano $\sum_n e[n]^2$ sotto il vincolo:

$$ \min_u \|A\,(x_0+Eu)\|^2 \quad\text{con}\quad s_iu_i\ge\theta_i , $$

risolto con un insieme attivo: si risolve senza vincoli, chi scende sotto la soglia vi viene fissato e diventa noto, si
ripete (al più 4 volte). La matrice normale è a banda (larghezza $p$) e simmetrica definita positiva: fattorizzazione di
Cholesky per righe di larghezza variabile.

*Soluzione ricorsiva con orizzonte mobile* **[originale]**: a sinistra ci sono campioni già riparati, a destra (contesto di
128-512 campioni) quelli ancora ignoti si risolvono insieme ai correnti e vengono risolti di nuovo quando arriva altro
segnale. Le somme dell'errore si troncano dove finisce il segnale noto. Così bastano pochi millisecondi di anticipo
(latenza totale 384 campioni in modalità normale).

**Sparso.** A-SPADE (Kitić et al. 2015; Záviška et al. 2021): si tengono i $q$ coefficienti maggiori della trasformata
con ridondanza 2, si proietta sul vincolo, $q$ cresce. Il lavoro di un frame è diviso in piccoli passi lungo il passo
successivo.

**Ibrido [originale].** L'iterazione sparsa parte dalla soluzione autoregressiva, con $q$ iniziale già alto (una buona
partenza non ha bisogno dei primi tentativi molto sparsi). Le due ricostruzioni $A$ e $S$ non hanno niente in comune tranne i campioni
noti: dove concordano hanno probabilmente ragione, e la loro differenza dice **quanto sbagliano**, bin per bin, senza conoscere
l'originale. Con errori indipendenti, la media pesata $Z=wA+(1-w)S$ porta un errore di potenza $w(1-w)|A-S|^2$, che un guadagno
di Wiener toglie:

$$ \hat X=Z\,\max\!\left(0{,}02,\;1-\frac{w(1-w)\,\overline{|A-S|^2}}{|Z|^2}\right) . $$

$w$ sale da 0,55 a 0,78 oltre 1,5 kHz, dove la soluzione sparsa è più ruvida. Vale solo per i campioni tagliati, che non possono
scendere sotto il livello di taglio. Su 14 voci mai usate per la messa a punto: errore +8,1 dB e PESQ +1,48, contro +7,5 e +1,29 della
media semplice. In questa modalità la soluzione autoregressiva guarda avanti 512 campioni (latenza totale 5120).

**Neural (dalla 0.2, predefinito).** Una rete sente la soluzione autoregressiva e la registrazione tagliata, e dice com'era la voce. Ne prende la risposta solo chi è stato tagliato, e nessuno scende sotto il livello di taglio; il resto esce bit per
bit. La rete aspetta comunque 32 ms, quindi la soluzione autoregressiva può guardare avanti il doppio (512 campioni invece di 256, latenza totale 2176): ne ha imparata una più corta, ma di una migliore fa di più.

**Una stima sola da due testimoni (dalla 0.3) [originale nella forma].** Fino alla 0.2 la risposta della rete *prendeva il posto* di quella del modello. Ma le due non combaciano ai bordi: ogni gruppo di campioni rifatti cominciava e finiva con un gradino. Ora decidono insieme. Sia $y$ la
risposta della rete, $v$ la varianza dell'eccitazione del modello, $r$ l'errore quadratico medio della rete misurato sui campioni *noti* degli ultimi 21 ms, dove si sa quanto sbaglia, e $c$ l'insieme dei campioni tagliati:

$$ \min_s\;\frac{\|A\,s\|^2}{v}+\frac{\|s_c-y_c\|^2}{\kappa\,r}\qquad\text{con}\quad s_iu_i\ge\theta_i,\quad\kappa=24 . $$

È la stima più probabile se rete e modello sbagliano ciascuno per conto suo. Dove la rete è buona $r$ è piccolo e conta lei; dove il modello prevede bene conta lui; ai bordi il modello obbliga la rete a passare per i campioni veri. Il sistema è a banda come prima, la latenza la stessa, la rete quella già
pubblicata. 24 registrazioni tagliate, voto di un modello degli ascoltatori da 1 a 5:

| | com'era | autoregressivo | 0.2, rete | **0.3, insieme** | voce pulita |
|---|---|---|---|---|---|
| voto | 2,03 | 3,98 | 3,83 | **4,19** | 4,24 |
| errore | −9,0 dB | −17,5 dB | −19,9 dB | **−20,1 dB** | |

**In Live (dalla 0.3).** Fino alla 0.2 qui lavorava l'autoregressivo da solo: la rete aspettava 32 ms. Una rete addestrata per Live sente e risponde attraverso le finestre di Live (finestra lunga 21 ms che finisce ripida, un frame ogni 1,3 ms, sintesi degli ultimi 5,3 ms). La soluzione autoregressiva resta quella corta.
Latenza totale 640 campioni, 13,3 ms, invece di 384.

**Quanto vicino al livello è "tagliato".** Dove il livello si conosce esattamente, i campioni tagliati ci stanno sopra entro un centesimo di decibel. Il margine di 0,2 dB dei metodi più vecchi dà via campioni buoni: per Neural è
$0{,}02+0{,}3\,s^3$ dB con $s$ la *Severity* (0,06 dB al valore predefinito). Con rumore fino a −58 dB sui pianerottoli regge; più in alto, o dopo un filtro, il livello si cerca comunque nella densità delle ampiezze.

| 16 voci tagliate a 6 e 12 dB | errore | PESQ | ESTOI |
|---|---|---|---|
| Autoregressive | +8,5 dB | +1,28 | +0,077 |
| Hybrid | +9,1 dB | +1,43 | +0,078 |
| Neural, con la soluzione corta e il margine largo | +10,2 dB | +1,53 | +0,085 |
| + soluzione lunga | +10,6 dB | +1,58 | +0,086 |
| **+ margine stretto** | **+10,8 dB** | **+1,59** | **+0,087** |

**Regolare.** Cubica di Hermite sui due bordi.

**Picchi arrotondati: la curva si legge dai livelli [originale].** Nastro, valvole e limitatori morbidi non lasciano un bordo da trovare:
$y=T\tanh(x/T)$ con $T$ ignoto. Ma i campioni più forti di una voce si distribuiscono sempre in modo simile. Sia $q_\alpha$ il livello
superato da una quota $\alpha$ dei campioni attivi: fra $q_{0{,}0005}$ e $q_{0{,}02}$ ci sono da 5 a 8 dB nelle voci pulite, 1,7 con una
saturazione di 9 dB, 0,1 con una di 16 dB. $T$ è l'altezza alla quale l'inversa restituisce la distanza abituale $D$:

$$ \frac{\operatorname{artanh}(q_{0{,}0005}/T)}{\operatorname{artanh}(q_{0{,}02}/T)}=10^{D/20},\qquad \hat x=T\operatorname{artanh}(y/T). $$

L'equazione ha una sola incognita e un lato monotono: si risolve per bisezione su un istogramma con memoria di 12 s. Se la distanza misurata
è già quella giusta, $T=\infty$ e non cambia nulla. Nessuna latenza. Su dodici voci: errore +10 dB e PESQ +0,75 con saturazione di
9 dB, +12 dB e +1,2 con 12 dB; funziona anche con curve diverse dalla tangente iperbolica (arcotangente +6, ginocchio morbido +9), non
con una che finisce piatta.

## 2. De-Click e De-Crackle

**Rilevazione.** Residuo del modello autoregressivo in avanti e all'indietro, filtro adattato, scala robusta.

**Impulso come disturbo sommato [originale nella forma].** Invece di buttare i campioni colpiti, si stima quanto
disturbo contengono. Nella zona $[a,a+L)$: $y=x+b$, $b\sim\mathcal N(0,\sigma_b^2I)$, $x$ segue il modello con varianza
dell'eccitazione $\sigma^2$. Allora

$$ \hat x=(B+\lambda I)^{-1}(r+\lambda y),\qquad \lambda=\sigma^2/\sigma_b^2 , $$

con $B$ matrice di Toeplitz dell'interpolazione e $r$ il contributo del contesto; $\sigma_b^2$ si trova iterando
(attesa-massimizzazione): $\sigma_b^2=\frac1L\sum(y-\hat x)^2+\frac{\sigma^2}{L}\operatorname{tr}(B+\lambda I)^{-1}$.
Con $\lambda\to0$ si torna all'interpolazione classica (Godsill e Rayner), con $\lambda\to\infty$ non si tocca nulla.

**Estensione dell'evento dalla verosimiglianza esatta.** Il confronto "disturbo in $[a,a+L)$" contro "nessun disturbo" ha

$$ \Lambda=\tfrac12\left[\frac{\Delta E}{\sigma^2}-\frac{\lambda\|y-\hat x\|^2}{\sigma^2}+L\ln\lambda-\ln\det(B+\lambda I)\right], $$

con $\Delta E$ energia di residuo risparmiata. Gli estremi si spostano finché $\Lambda$ cresce; sotto soglia l'evento è
rifiutato. L'ultimo termine paga da solo la lunghezza: non serve una penalità arbitraria.

**Eccitazione della voce.** Se la zona dista un periodo da una chiusura glottidale, il residuo atteso viene dal periodo
precedente e si sottrae prima del confronto: un impulso glottidale non è un click.

**Click o consonante? [originale].** Il rilascio di una P, T o K è un click per natura. Lo tradisce ciò che sta attorno: esce dal
silenzio e *dopo* continua qualcosa di più forte (soffio, voce), mentre la coda di un click vero si spegne. Si confrontano le mediane
prima dell'evento e nella seconda metà del tratto che segue: oltre 18 dB di salita (12 per eventi più lunghi di 1,2 ms) la soglia cresce in
fretta. Su 40 voci pulite il cambio più grande scende da −20 a −34 dB; la riparazione dei click veri resta uguale.

**Più è lungo, più deve spiccare (dalla 0.3) [originale].** Tre quarti di ciò che il modulo cambiava in voci senza click erano eventi lunghi e deboli: impulsi glottidali ruvidi e code di esplosive, da uno a tre millisecondi, appena sopra
la soglia. I click veri sono corti *o* forti. Con $e$ picco dell'evento contro la soglia, $L$ la sua durata in millisecondi e $t$ la *Transient Protection* (0-1):

$$ e\;\ge\;2^{\min\left(3,\;2t\,(1{,}25+L/0{,}78)\right)} . $$

Con valori più severi (4,5 e 1,5) i falsi calavano ancora, ma due click su nove registrazioni restavano, uno di 15 dB più forte della voce: qui la misura che conta è che **nessuna** registrazione perda qualcosa. Così è: su 64 voci pulite 27 interventi al minuto invece di 47, cambiamento da −44,8 a −46,9 dB, e su
nove registrazioni con click errore +16,0 dB invece di +15,4, nessuna peggiore. Dove la registrazione non ha acuti ogni click è lungo e debole: lì la regola tace. Tace anche nelle pause (residuo entro 1,4 volte quello del momento più quieto degli ultimi secondi): lì un click debole si sente, e niente gli somiglia.

La regola da sola lasciava i click deboli di un vecchio disco (qualità stimata 4,56 invece di 4,67 su otto scene di click e crepitio). Ma una voce senza click e un disco non sono lo stesso posto: ogni evento che la supera conta come prova, con memoria di quattro secondi, e fra due e sei prove la richiesta si
azzera. Nei dischi il risultato torna quello di prima, bit per bit nelle otto scene; nelle voci pulite restano 10 interventi al minuto invece di 31.

**Nel silenzio digitale (dalla 0.3).** Dopo un gate o un taglio attorno a un click non c'è nulla: ogni soglia vale zero, l'evento sembra senza fine, e restava proprio il click che sentono tutti. Un tratto più corto dell'evento più lungo, con niente che si muove da entrambe le parti per tutto il
contesto, non è voce: sparisce.

**Dove i crepitii sono una folla (dalla 0.3) [originale].** Un disco rovinato dà 51 crepitii al secondo che nessuno può negare (picco oltre quattro volte la soglia), uno leggero 5,8, una voce pulita al massimo 2,2. Dove sono tanti, anche i deboli fra l'uno e l'altro sono crepitii. Con $n$ il loro numero negli ultimi
quattro secondi la soglia di De-Crackle diventa $\theta\,\bigl(1-c\,\operatorname{smoothstep}(n;12,48)\bigr)$, con $c=0{,}6$ vicino al silenzio della registrazione e $0{,}3$ altrove: lì qualcuno parla, copre i più deboli, e le consonanti somigliano a crepitii. In una voce pulita la regola non può scattare.

| De-Crackle | voto | errore | PESQ | nelle pause | voce pulita cambiata |
|---|---|---|---|---|---|
| 0.2.1 | 3,94 | +8,6 dB | +1,69 | −16,9 dB | −41,5 dB |
| **0.3** | **4,28** | **+9,2 dB** | **+1,73** | **−20,0 dB** | **−42,9 dB** |

**Thump.** Stesse formule sul segnale decimato di 16, dove un colpo a bassa frequenza è corto.

**Frequenze alte: si ricampiona la modifica, non la registrazione [originale nella forma].** Un file a 48 kHz in una sessione a 96 è sovracampionato: metà
dello spettro è vuota, il modello predice fino all'ultimo bit e scambia l'arrotondamento per un evento. Il motore lavora quindi fra 44,1 e 88,2 kHz
($D$, filtro a fase lineare, −80 dB a 28 kHz). Con $u$ segnale a bassa frequenza e $\hat u$ quello riparato:

$$ y=x_{-L}+I(\hat u-u)-g\,\bigl(x_{-L}-I(u)\bigr),$$

$I$ interpolazione, $g\in[0,1]$ diverso da zero solo durante una riparazione: anche la banda ultrasonica del click sparisce. Senza eventi $y=x_{-L}$ bit per
bit. A 96 kHz De-Click passa da +1,5 a +14,7 dB, De-Crackle da +3,1 a +7,8. Costo: 0,63 ms di latenza in più, solo sopra 88 kHz.

**Registrazioni a banda stretta** **[originale nella forma]**. Una telefonata, un file nato a 16 kHz o passato per un encoder è vuoto sopra il suo bordo. Un processo a banda limitata e
sovracampionato si predice fino agli ultimi bit: il modello prediceva anche il click, che il filtro ha reso liscio come la voce, e non si trovava più nulla (0,0 dB). Due rimedi insieme.

1. *Il modello non vede il vuoto.* Alle autocorrelazioni si aggiunge quella di un rumore che occupa solo la banda da $b$ (bordo, in frazione della frequenza di campionamento) in su, con la densità $S$ che
   il modello stesso trova appena sotto il bordo (media geometrica di quattro punti fra 0,65 e 0,95 $b$, dimezzata):

$$ r'[0]=r[0]+S\,(1-2b),\qquad r'[l]=r[l]-S\,\frac{\sin 2\pi bl}{\pi l}, \qquad S=\tfrac12\exp\,\overline{\ln\frac{\varepsilon}{|A(e^{j2\pi f})|^2}} . $$

   Si risolve due volte per Levinson; al suono non si aggiunge nulla.

2. *Il motore gira alla frequenza giusta*: 24 kHz se la registrazione finisce sotto 10 kHz, 12 kHz sotto 5 (non in *Live*). Passi più corti pagano il ritardo dei filtri, quindi la latenza è la stessa. Il motore
   nuovo ascolta per 0,1 s accanto al vecchio, poi subentra in 10 ms.

Una registrazione finisce dove la densità media degli ultimi 800 Hz supera di 10 dB il momento *più forte* di tutto ciò che sta oltre, e di 20 dB quello che sta molto oltre. Il momento più forte, non la media: dopo una
vocale sopra i 3 kHz c'è poco, ma alla prima S c'è; e un vecchio disco finisce a 5 kHz, i suoi click no (lì serve il motore a banda intera). Voci a banda intera: da −50 a −1 dB; file a 16 bit filtrati: da 22 a 59.

| dopo il primo secondo, 8 scene | intera | fino a 16 kHz | 11 kHz | 7,8 kHz | 3,8 kHz |
|---|---|---|---|---|---|
| De-Click, prima | +18,1 | 0,0 | 0,0 | 0,0 | 0,0 |
| De-Click, ora | +18,1 | +6,9 | +6,4 | +4,7 | +2,3 |
| De-Crackle, prima | +9,9 | 0,0 | 0,0 | 0,0 | 0,0 |
| De-Crackle, ora | +9,9 | +8,5 | +7,2 | +6,9 | +3,6 |

## 3. De-Ess

Due motori. *Leveler* (di fabbrica) e *Adaptive* usano il motore di ZYGOTE DEESS 0.5.0 (`Source/DSP/Zyda`, stesso autore e
licenza): un test controlla che l'uscita sia la stessa, campione per campione. *Wide*, *Split*, *Spectral* e *Hybrid* sono di
questo progetto.

**3.1 Chi è una sibilante.** Banco di 22 filtri a terzi d'ottava, 28 descrittori ogni 0,25 ms, una rete di 16 unità addestrata su
parlato reale: sei classi (sibilante, altra fricativa, voce, occlusiva, respiro, silenzio). Gli eventi hanno inizio e fine
con isteresi e durata minima.

**3.2 Leveler: un guadagno per sibilante.** Non c'è soglia: si sceglie quanto forti devono essere le S rispetto alla voce.

$$ G=L-L^{*},\qquad L^{*}=T+(1-E)\,(L-\tilde L), $$

$T$ livello chiesto (*S Level*), $E$ uniformità (*S Evenness*), $\tilde L$ mediana delle ultime 20 sibilanti di quella voce. $L$ si
conosce solo a suono finito, quindi si prevede mentre cresce, a partire dal massimo $m$ raggiunto finora:

$$ L(a)=w\,m+(1-w)\,\tilde L-3{,}2+6{,}4\,e^{-a/27},\qquad w=1-0{,}55\,e^{-a/21}\qquad (a\text{ in ms}). $$

Il riferimento è la **potenza media** dei frame sonori dell'ultimo secondo, non i picchi delle vocali. Il guadagno resta fermo per
tutta la sibilante e agisce con uno scaffale che comincia sotto la sua energia. *Listen Ahead* (0,3 s di latenza) misura
la sibilante intera prima di farla uscire.

**3.3 Modalità a soglia di questo progetto.** Due rapporti **[originale]**: *è una sibilante?* banda alta (passa-alto a $0{,}72f$,
4° ordine) contro corpo (120-3000 Hz) nello stesso istante; *è troppo forte?* banda alta contro il livello **tenuto delle
vocali vicine** (sale in 15 ms, scende di 6 dB/s). Ginocchio di 6 dB, rapporto e limite; i primi 20 ms sono protetti, perché
lo scoppio di una *t* porta significato.

**Ipotesi scartata con i dati.** Prevedere la S naturale di una voce dalla brillantezza delle sue vocali: su 198 sibilanti di 48
parlanti lo scarto scende solo da 7,1 a 6,7 dB. La S naturale varia troppo; nessun de-esser può sapere quanto era forte.

## 4. De-Noise

**Due stimatori che si controllano [originale].** Il primo è una ricorsione pesata con la probabilità di presenza della voce
(Gerkmann e Hendriks 2012); il secondo il minimo, su 0,9-3,4 s, di medie a memoria finita di circa 70 ms, corretto con una
tabella misurata per durata e qualità (l'idea del minimo è di Martin 2001). La ricorsione può allontanarsi dal minimo
solo di un fattore che dipende dal fatto che qualcuno stia parlando.

**Note tenute [originale].** Un minimo cercato per 1,8 s scambia per rumore una nota cantata più lunga. Un tratto sonoro da un capo
all'altro (oltre il 92 % dei frame con almeno due armoniche) non dice nulla sul fondo: lì la stima può salire solo di 0,25 dB
ogni 0,2 s, circa 1,2 dB/s. La stessa regola vale per il pavimento dell'analisi condivisa.

**Fischi delle macchine [originale].** La stima è liscia in frequenza, quindi un picco è di solito voce e si taglia. Fa eccezione
un picco che mantiene la **fase** a distanza di mezzo secondo. Con $X_t$ spettro del bin e $\Delta\approx0{,}51$ s,

$$ R=\left|\left\langle \frac{X_t\,X^{*}_{t-\Delta}}{|X_t|\,|X_{t-\Delta}|}\right\rangle_{2\,s}\right| . $$

Un fischio o un ronzio danno $R\approx1$. Una voce no: una deriva di 1 Hz ruota la fase di $2\pi\Delta\approx3$ rad. La media delle sole
direzioni fa sì che le parole forti non pesino più delle pause. Resta anche la regola di durata per le bande strette di
rumore, che non hanno fase.

**Silenzio digitale.** Una registrazione con zeri esatti fra le parole è stata tagliata o passata in un gate: il fondo che si
sente sotto le parole è soprattutto voce, quindi per qualche secondo la stima resta attaccata al minimo.

**Guadagno.** Ampiezza log-spettrale (Ephraim e Malah 1985) con SNR a priori *decision-directed* in due passi (Plapous et
al. 2006) e peso di presenza; mascheramento simultaneo (12 dB per banda critica verso l'alto, 27 verso il basso): il
rumore già nascosto dal segnale tenuto non si toglie; media in frequenza dove il segnale è poco, contro il rumore
musicale; attacchi protetti.

**Profilo.** Automatico, appreso, o forma appresa con livello inseguito.

**Musica [originale nella forma].** La musica non ha pause: le note tenute e quelle che si spengono sono la cosa più quieta che ci sia, e il minimo le prende per rumore. Su batteria,
chitarra e band la prima versione *peggiorava* l'errore di 7 dB, in una sala da 2 s di 11. Con *Content* su Music o Mixed valgono due regole in più.

1. *Una nota mantiene la fase.* Fra un frame $X_t$ e quello che non condivide con lui nessun campione, $X_{t-L}$, con medie di 60 ms:

$$ \rho^2=\frac{|\overline{X_tX_{t-L}^*}|^2}{\overline{|X_t|^2}\;\overline{|X_{t-L}|^2}},\qquad P'=P\,(1-\rho^2)^2 . $$

   Al rumore resta quasi tutta la potenza, a una nota un centesimo o meno. Il quadrato sottostima il rumore sotto una nota forte, dove però è nascosto.

2. *Il rumore non sale ripido verso i bassi.* Accordi vicini battono nello stesso bin e sembrano incoerenti. Ma fra 2,5 e 7 kHz il rumore si sente spesso da solo: sotto, la stima non può
   superare quel livello più 6 dB per ottava e 3 dB di margine. Un rombo più ripido è compito di De-Wind o De-Hum.

Fruscio 26 dB sotto, riduzione 12 dB: +3,9 dB a secco, +2,9 in una sala da 1 s, +0,4 in una da 2 s.

## 5. De-Hum

Il ronzio è **sottratto, non filtrato**: latenza zero e nessun buco nella voce **[originale]**.

$$ h[n]=\sum_{m=1}^{M}\operatorname{Re}\{A_m\,e^{jm\varphi[n]}\},\qquad \varphi[n+1]=\varphi[n]+2\pi f_0/f_s . $$

Ogni 20 ms circa si legge ciascuna armonica in una finestra di 8 periodi, insieme a ciò che sta *a metà strada* verso le
armoniche vicine: questo secondo valore $v$ dice quanta voce c'è in quel momento. L'ampiezza è il valore su cui
concordano le letture degli ultimi secondi, stima di posizione con errori a coda pesante:

$$ \hat A=\frac{\sum_i w_iz_i}{\sum_iw_i},\qquad w_i=\frac{e^{-t_i/\tau}}{\epsilon+v_i+|z_i-\hat A|^2}, $$

iterata da più partenze. Una parziale della voce che passa sopra l'armonica non "vota". Un'ampiezza che non esce dalla
propria incertezza non è ronzio e non si sottrae. La rotazione comune di tutte le armoniche guida la frequenza (anello del
secondo ordine, veloce quanto le letture sono chiare). La modalità automatica cerca il pettine di righe più netto nello
spettro medio.

**Trovarlo.** Se lo spettro medio non mostra un pettine, si guarda uno spettro in cui ogni istante pesa per l'inverso della sua
potenza **[originale nella forma]**: decidono le pause, dove il ronzio continua e la voce no. Così si trova un ronzio 32 dB sotto la voce
in 29 registrazioni su 32. La modalità automatica accetta solo le frequenze di rete, entro 0,6 Hz (0,25 se decidono le pause): una nota di
basso è altrettanto ferma, ma la più vicina sta a un hertz. Per un nastro a velocità sbagliata c'è *Manual*.

**Trovarlo in un quarto di secondo (dalla 0.3) [originale].** Lo spettro medio ha bisogno di due secondi, e per due secondi il ronzio restava. Quasi ogni registrazione però comincia, o fa una pausa, con il ronzio quasi solo. Su 240 ms si misurano le
prime dieci righe di 50 e 60 Hz e i punti a metà fra l'una e l'altra. È un ronzio se

1. almeno quattro righe escono di 10 dB dai vuoti accanto, e tengono il 70 % della potenza;
2. i loro numeri non hanno divisori comuni: una voce a 100 Hz accende le righe 2, 4, 6, una a 150 Hz le 3, 6, 9. Nessuna gola sta a 50;
3. da una metà dei 240 ms all'altra tutte ruotano di **un solo angolo moltiplicato per il loro numero**. Con $Z_h,Z'_h$ le ampiezze della riga $h$ nelle due metà:

$$ \rho=\max_{\vartheta}\frac{\sum_h\operatorname{Re}\{Z_h^*Z_h'\,e^{-jh\vartheta}\}}{\sqrt{\sum_h|Z_h|^2\sum_h|Z_h'|^2}}\ge0{,}97,\qquad f_0=f_{\text{rete}}+\frac{\vartheta}{2\pi\,T/2}; $$

4. nessuna cresce o cala: una nota lo fa, la rete elettrica no.

L'angolo dà la frequenza esatta. Il modello di ogni armonica riascolta poi i 240 ms già passati e parte sapendo. La scoperta vale tre secondi; se lo sguardo lento non la conferma, decade. Ronzio da −26 dB dopo mezzo secondo (prima 0 dB per due secondi), e di
fabbrica 48 armoniche invece di 16.

**Sotto una voce che parla subito (dalla 0.3) [originale].** Se la voce comincia dal primo campione, un quarto di secondo non mostra quasi niente e gli spettri hanno bisogno di due secondi. Ma il ronzio ha una cosa che nient'altro ha: tiene la fase dal primo campione, in tutte le sue righe insieme.
Il modulo demodula quindi 50 e 60 Hz da subito, prima di sapere se c'è un ronzio. Con $z_h[i]$ la lettura della riga $h$ al tempo $t_i$ e $v_h[i]$ la voce che le sta intorno, per ogni scarto $\delta$ entro ±0,14 Hz:

$$ \hat A_h(\delta)=\frac{\sum_iw_i\,z_h[i]\,e^{-j2\pi h\delta t_i}}{\sum_iw_i},\qquad w_i=\frac1{v_h[i]+|z_h[i]e^{-j2\pi h\delta t_i}-\hat A_h|^2},\qquad C_h=\frac{|\hat A_h|^2}{\widehat{\operatorname{var}}(\hat A_h)} . $$

È un ronzio se per uno stesso $\delta$ almeno quattro righe hanno $C_h>12$ e nessun numero da 2 a 7 divide tutte quelle righe meno una: una nota tenuta ha solo multipli, più al massimo una riga per caso. Appena trovato, il modello riceve tutte le letture dei due secondi già sentiti, girate di $\delta$, e
parte da quelle: prima partiva dai primi istanti e poteva scambiare una parziale della voce per ronzio.

**Quanta memoria: la più lunga che non viene smentita (dalla 0.3).** Un secondo di letture basta a seguire un ronzio che cambia, ma di uno fermo se ne può sapere di più. Accanto alla stima $\hat A$ con $\tau\approx1$ s se ne tiene una con memoria cinque volte più lunga, $\hat A_L$ (dieci secondi di letture). Vale finché le due
distano meno della loro incertezza, come nell'intersezione degli intervalli di confidenza (Goldenshluger e Nemirovski 1997):

$$ \hat A\leftarrow\hat A+s\,(\hat A_L-\hat A),\qquad s=1-\operatorname{smoothstep}\!\left(\frac{|\hat A_L-\hat A|^2}{\widehat{\operatorname{var}}(\hat A)+\widehat{\operatorname{var}}(\hat A_L)};\,1,\,4\right) . $$

Se l'ampiezza cambia, le due si allontanano e si torna alla memoria corta. 48 voci (metà parla dal primo campione) con ronzio da 10 a 30 dB sotto la voce, resto del ronzio in dB per ogni mezzo secondo dal secondo in poi, e 480 registrazioni senza ronzio:

| | 0,5 s | 1 s | 1,5 s | 2 s | 2,5 s | 3 s | quarto peggiore a 1,5 s | mezzi secondi peggiorati | cantanti toccati | note toccate |
|---|---|---|---|---|---|---|---|---|---|---|
| prima | −9,6 | −13,1 | −15,6 | −19,9 | −22,2 | −23,9 | −0,8 | 3 | 10 di 140 | 11 di 140 |
| **adesso** | **−11,7** | **−17,1** | **−19,9** | **−24,9** | **−26,2** | **−27,4** | **−13,6** | **0** | **3** | **9** |

## 6. De-Plosive

**Trovarla.** Il livello che la voce **può spiegare** sotto la frequenza di fuoco è il maggiore fra il suo livello basso abituale e il
suo livello medio attuale più la differenza abituale **[originale]**. Un evento comincia quando il livello basso supera
questo valore di un margine e sale in fretta. Il margine scende di 6 dB se lo spettro è più forte in fondo, com'è l'aria; e un
evento deve spiccare sull'ultimo secondo, perché vento e rumble hanno raffiche di continuo. Per lo stesso motivo il vento si toglie
prima delle esplosive. L'evento finisce quando il soffio stimato torna sotto ciò che c'era prima, o quando dura
troppo (vento, musica: da lì in poi non si tocca).

Dopo un evento che non era un soffio il modulo restava sordo un quarto di secondo, e la prima esplosiva dopo un rimbombo passava intera. Dalla 0.3 ne chiede solo uno più netto, di 6 dB: prima esplosiva da −2 a −25 dB.

**Motore spettrale: banco di forme [originale].** Un soffio è turbolenza filtrata: cambiano solo il livello $g$ e l'angolo $f_c$. Dodici
forme $S_j(f)=1/(1+(f/f_c)^{p})$ (sei angoli da 30 a 200 Hz, 12 e 18 dB per ottava) girano in parallelo finché dura l'evento. Ciascuna
si scala sui bin $\mathcal A$ dove la voce **non può stare** (sotto la fondamentale, o sotto circa 200 Hz nei suoni sordi) e si giudica da
quanto li spiega (potenze esponenziali):

$$ g_j=\frac1{|\mathcal A|}\sum_{k\in\mathcal A}\frac{P_k}{S_j(k)},\qquad \ell_j=-\sum_{k\in\mathcal A}\left(\ln g_jS_j(k)+\frac{P_k}{g_jS_j(k)}\right). $$

La media a posteriori di $\ln g_jS_j$ dà la potenza del soffio a **tutte** le frequenze, anche sotto la voce. Prima si sottrae la
*colatura della fondamentale*: la finestra della trasformata sparge ogni armonica nei bin vicini con una legge nota,
$W(d)=\cos(\pi d)/(1-4d^2)$, che altrimenti sembrerebbe soffio e terrebbe aperto l'evento.

**Guadagno.** Log-spettrale pesato con la probabilità che lì ci sia voce (Cohen e Berdugo 2001); la probabilità *a priori* viene
dall'altezza: alta sulle armoniche, quasi nulla fra l'una e l'altra **[originale nella combinazione]**.

**Motore con la rete: che cosa è un colpo (dalla 0.3) [originale].** La rete lavora sempre, il modulo prende la sua risposta solo durante un colpo. Conta la potenza che la rete toglie sotto quattro volte la frequenza di fuoco, $q_t=\sum_k|X_k-Y_k|^2$ in dB. Fino
alla 0.2.1 bastava che salisse in fretta sopra il suo minimo di 25-70 ms prima; ma in una voce con rumore $q_t$ è il rumore, e ondeggia: senza un solo colpo il modulo agiva per il 60 % del tempo. Ora un colpo deve anche superare di 10 dB (con *Sensitivity* al centro) ciò che la rete toglie di solito, cioè la media in decibel

$$ \bar q_t=\bar q_{t-1}+\max\left(\tfrac{\Delta t}{1\,\text{s}},\tfrac1n\right)(q_t-\bar q_{t-1}) . $$

Nel primo mezzo secondo una media non c'è, e la prima parola può cominciare con una P: decide la forma, $q_t$ almeno 35 dB sopra la stessa somma fra 1,5 e 4 kHz. Un soffio scende di 12-18 dB per ottava, il rumore bruno di 3 (sommato per ottava).

**Il fondo resta (dalla 0.3).** La rete toglie il rumore insieme al soffio, e per un decimo di secondo sarebbe un buco. In venti bande $b$ si segue il fondo $F_b$ dell'ingresso del modulo (minimo di 1,5 s della potenza su 50 ms, per 1,6 perché il minimo di molti sta sotto la media), e durante un colpo ogni banda riceve indietro
ciò che manca:

$$ Y\leftarrow Y+\eta\,\beta_b\,(X-Y),\qquad \beta_b=\sqrt{\min\left(1,\frac{\max(0,\,F_b-\|Y\|_b^2)}{\|X-Y\|_b^2}\right)} . $$

$\eta$ va da 0 a 1 fra 36 e 26 dB di rumore sotto la voce: in una stanza silenziosa il fondo non manca a nessuno, e ciò che starebbe al suo posto è un resto del soffio.

| 20 voci con rumore e colpi, voto stimato | De-Plosive e poi De-Noise | solo De-Noise |
|---|---|---|
| 0.2.1 | 3,90 | |
| 0.3 senza queste regole, rete nuova del vento | 3,97 | 4,20 |
| 0.3 | 4,16 | 4,20 |

(La seconda riga su 12 voci.) Nel rumore senza un solo colpo il modulo agisce ora per il 10 % del tempo invece del 61, e ciò che cambia sta 56 dB sotto la registrazione invece di 27 (16 voci).

**Motore a filtri.** Quattro bande a fase lineare con lo stesso rilevatore, per la latenza più bassa (12 ms). Nelle due bande alte, dove
sta la prima formante, il soffio si prevede dalle due basse.

## 7. De-Wind

La turbolenza si distingue per tre proprietà misurabili **[originale nella combinazione]**:

1. lo spettro cade lungo una **retta** in scala log-log: $\log_2W(f)=c-B\log_2(f/100)$;
2. non ha **memoria di fase**: la trasformata di una finestra non dice nulla su quella successiva;
3. due capsule la sentono in modo indipendente.

**È vento?** Con $L$ passi pari a una finestra intera (nessun campione in comune):

$$ \rho^2(k)=\frac{|\langle X(k,t)X^*(k,t-L)\rangle|^2}{\langle|X(k,t)|^2\rangle\langle|X(k,t-L)|^2\rangle} , $$

vicino a 1 per qualunque suono che mantiene la fase (note, armoniche), vicino a 0 per la turbolenza. Il modulo agisce
solo se, mediata su 0,2 s, la quota di bassa frequenza *senza* memoria è alta: una linea di basso passa intatta (cambio
misurato −138 dB), anche se i suoi attacchi per un attimo non hanno memoria. La retta serve a questa decisione.

**Voce o aria? [originale].** Anche una voce maschile bassa e ruvida, alla fine di una frase, non ha memoria di fase. L'aria in
movimento però è più forte *in fondo* (sotto 62 Hz), una voce alla sua fondamentale: sotto una voce conta solo la turbolenza con quella
forma; in una pausa conta qualunque turbolenza (i registratori con taglio basso tolgono proprio il fondo). Mentre la voce copre tutto,
la convinzione resta ferma: non è né una prova né il contrario. Prima di questa regola 11 voci pulite su 24 cambiavano, ora nessuna in modo udibile.

**Quanto vento? Livello per forma [originale].** Una raffica cambia il livello del vento di continuo, la **forma** del suo spettro quasi
per niente. Sotto 60 Hz la voce non esiste, quindi lì il livello $\Lambda(t)$ si sente sempre, anche mentre si parla. Nel rapporto

$$ R(k,t)=\frac{\overline{P}(k,t)}{\Lambda(t)} $$

le raffiche si cancellano: un problema non stazionario diventa stazionario. La voce può solo alzare $R$, quindi un quantile basso
(2,6 % su 3,6 s, esatto, a costo costante con istogrammi) è la forma, e $W(k,t)=\Lambda(t)\,2^{2{,}4}\,Q_{0{,}026}[R(k)]$.

**Dove può stare la voce?** Come nel De-Plosive: sulle armoniche dell'altezza, non fra l'una e l'altra; nei suoni sordi non sotto qualche
centinaio di hertz. È la probabilità a priori del guadagno. Con ingresso stereo si aggiunge la parte non condivisa dai canali.

Su otto scene mai usate per la messa a punto l'errore scende di 9,0 dB (9,6 in Studio), contro 5,6 della versione precedente, che
modellava il vento con la sola retta, e 5,7 di un semplice passa-alto a 120 Hz.

## 8. De-Bleed e predittore multi-frame

**Percorso da una sorgente nota.** Il microfono riceve $Y(k,t)=S(k,t)+\sum_{m=0}^{M-1}h_m(k)R(k,t-m)$ con $R$ side-chain. Il
filtro minimizza l'errore **pesato con l'inverso di ciò che non spiega**:

$$ h(k)=\arg\min\sum_t\gamma^{T-t}\,\frac{|Y-h^HR|^2}{\sigma_S^2(k,t)}+\sum_m\lambda_m|h_m|^2 . $$

È la massima verosimiglianza per $S$ gaussiano di potenza variabile (stesso principio di WPE, Nakatani et al. 2010): i
momenti in cui la sorgente voluta tace decidono da soli, senza un rilevatore di doppio parlato. $\lambda_m$ cresce con il
ritardo, perché le parti tarde di un percorso sono più deboli. Equazioni normali $24\times24$ complesse per bin, a memoria
esponenziale, risolte con Cholesky a turno (ogni bin circa 10 volte al secondo). Il limite teorico misurato con 8 prese
(43 ms) era −5…−9 dB di residuo, con 24 prese (128 ms) −20…−23 dB: da qui la lunghezza.

**Fiducia nel percorso [originale].** Anche segnali indipendenti "spiegano" una quota di circa $M/T$. Si usa la statistica $F$
della regressione, mediata geometricamente con quella dei bin vicini (un percorso vero si vede in molti bin):

$$ F=\frac{R^2}{1-R^2}\cdot\frac{T-M}{M},\qquad \text{fiducia}=\max(0,\,1-0{,}6/F). $$

Con side-chain attiva ma nessuna rientranza il segnale cambia di meno di −38 dB.

**Residuo.** Rapporto fra resto e stima come *quantile basso nel tempo* (la sorgente voluta può solo aumentarlo), più una coda
che decade; guadagno log-spettrale.

**La rete ha due guide (dalla 0.4) [originale nella forma].** Un filtro toglie ciò che *segue linearmente* dalla side-chain. Quanto è? In 18 riprese vere di chi canta accanto alla propria chitarra, il filtro migliore possibile (24 frame per bin, minimi quadrati a posteriori sulle sole pause del canto) lascia −5 dB nella mediana, fra −2 e −12: il pick-up sente le corde, il
microfono ciò che ne fa la cassa, e ogni corda in modo diverso. Il resto tocca alla rete, che fino alla 0.3 riceveva il residuo del filtro senza averne mai visto uno in addestramento, e senza sapere nulla della side-chain. Ora, con $E=Y-\hat h^HR$ il residuo, sente per ogni bin $k<128$ anche

$$ a_k=\tfrac1{1{,}5}\bigl(\log_{10}|R_k|^2-\ell_R\bigr),\qquad b_k=\tfrac1{1{,}5}\bigl(\log_{10}|Y_k-E_k|^2-\ell_E\bigr), $$

con $\ell_R$ e $\ell_E$ il volume corrente della side-chain e della registrazione (media di 150 ms, in calo di 2,5 dB al secondo al più; $\ell_R\ge-8$, così da una side-chain muta non spicca nulla). $a$ dice dove suona l'altro, $b$ quanto ne è già uscito: ciò che ne resta va di pari passo.

**Che cosa non dice niente del percorso (dalla 0.4).** Ogni frame pesa $1/P$, con $P$ la potenza di ciò che il filtro non spiega: decidono le pause della voce, ed è ciò che si vuole. Ma se la traccia è stata *tagliata a silenzio* mentre la side-chain suona, $Y=0$ con $R\ne0$ vuol dire "non arriva niente" con peso $10^{15}$: contro i $10^{10}$ di una pausa
vera e una memoria di 10 s servono due minuti per dimenticarlo. Fino alla 0.3 il filtro dopo un taglio, un attacco in ritardo o un gate non toglieva più nulla (0,0 dB in sei scene su sei). Ora non si impara:

- dove il microfono tace (60 dB sotto il suo massimo recente), né finché la finestra ne contiene ancora una parte, e per 100 ms dopo un silenzio più lungo di 0,3 s: la dissolvenza di un taglio;
- dove il microfono ha 20 dB meno di quanto il percorso predice, per 20 s al più: è un gate, non un'altra strada;
- dove la side-chain tace da più di 130 ms (50 dB sotto il suo massimo recente): altrimenti il percorso si dimentica, e quando torna si ricomincia da capo.

**Due microfoni in un file** si tagliano e si passano da un gate ognuno per conto suo, quindi tutto questo si decide canale per canale. Ma i due filtri dividono la covarianza $\mathbf R$ della side-chain, che va avanti per tutti e due: fermare la sola correlazione $\mathbf r_c$ del canale assente lo lascerebbe con metà dei conti vecchi e metà nuovi. A un canale
assente si racconta quindi ciò che già sa, $y_c:=\mathbf h_c^H\mathbf x$: così $\mathbf r_c$ segue $\mathbf R$ e $\mathbf h_c=\mathbf R^{-1}\mathbf r_c$ non cambia, comunque suoni la side-chain **[originale]**. La potenza non spiegata cresce nella stessa misura (si divide per la quota spiegata all'ultima soluzione): il silenzio non rende nessuno più sicuro di sé. Un canale che entra dopo l'altro fa
ricominciare tutti e due, mezzo secondo invece dei dieci che servirebbero a dimenticare.

E ciò che si è imparato dal fruscio di una traccia muta davanti alla ripresa si dimentica quando la ripresa comincia (fino a un attimo prima tutto sotto −60 dBFS, e ora 20 dB di più). Dopo dieci secondi di silenzio restano −26,7 dB del rientro (0,0 nella 0.3), dopo un taglio a metà −25,4, dietro un gate −8,9; senza tagli −26,9.

**Nessuno si fida di un filtro prima del tempo (dalla 0.4).** Con tanti frame quante incognite un filtro spiega qualunque cosa, anche la voce; il test F, che divide per i gradi di libertà rimasti, lì non ne ha. La fiducia ora cresce da 0 a 1 fra $n$ e $1{,}5\,n$ frame indipendenti (24 incognite sotto i 3 kHz: fra 0,3 e 0,46 s dall'inizio). Su 24 registrazioni l'errore dell'intera
ripresa scende da −13,7 a −15,4 dB; su voci accanto a cui non rientra niente da −34 a −53 dB.

L'addestramento passa dal motore vero, side-chain compresa. Le scene imitano il pick-up con un guadagno e un angolo casuali ogni 100 Hz e ogni pochi decimi di secondo; più sorgenti insieme, di cui la side-chain ne sente solo alcune; un percorso che cambia (chi canta muove la testa) e un altoparlante che distorce. Tre scene su dieci sono senza side-chain: allora la rete
distingue da sola vicino e lontano. Un quarto non contiene alcun rientro.

**Profilo appreso.** Fino a 12 spettri raccolti mentre si sente solo il rientro (somiglianza di Bhattacharyya). In uso, il
livello è un quantile del rapporto fra bande e spettro: alto se il frame *somiglia* a uno spettro appreso, basso se sopra
c'è altro.

**Gate cieco.** Senza riferimento: ogni banda ricorda quanto è forte di solito la sorgente voluta. I colpi che somigliano a
consonanti passano di proposito.

**Un canale vuoto non vota (dalla 0.4).** Senza rete ogni canale ha il suo guadagno e, collegati, i due vanno a metà strada. Ma una voce registrata su un canale solo ha accanto un canale vuoto, il cui guadagno si chiude: fino alla 0.3 le toglieva 5,7 dB in tutti e tre i modelli senza rete. Ora un canale che sta 40 dB sotto l'altro prende
il guadagno dell'altro e non gli dà il suo. (Gli altri undici moduli, controllati allo stesso modo in ogni motore e qualità, non avevano il difetto.)

## 9. De-Reverb

Tre stadi.

**9.1 Predizione dal proprio passato.** Stesso predittore del punto 8, con $R=Y$ e prima presa dopo 48 ms: ciò che segue
linearmente dal passato è riverbero e si sottrae **con la sua fase** (WPE ricorsivo, Nakatani et al. 2010; Yoshioka e
Nakatani 2012). Una sottrazione che *aumenta* la potenza di un bin è un errore e si annulla.
Una nota tenuta segue dal suo passato quanto un'eco: su accordi asciutti la predizione cambiava il segnale quasi per intero (−2 dB). Con *Content* su Music o Mixed questo stadio
tace, e resta quello statistico: −19 dB di cambiamento su musica asciutta, +0,5…+0,7 dB in una sala. Poco, ma senza danni: togliere una sala dalla musica resta un problema aperto.

*Peso limitato* **[originale nella forma]**. Il peso di un frame è l'inverso della potenza $p$ del suono diretto stimato all'uscita. Nella forma nota è
senza limite: dopo un silenzio digitale pochi frame quasi vuoti pesano milioni di volte più della voce, e la stima della stanza resta sbagliata per
mezzo minuto (+0,6 dB invece di +2,6). Con $\bar p$ livello abituale del bin (massimo che scende con costante di 10 s) e $|Y|^2$ potenza del frame:

$$ w=\frac{1}{p+10^{-2{,}5}\,\bar p},\qquad w'=\frac{w}{1+0{,}01\,w\,|Y|^2}. $$

Il secondo limite riguarda gli attacchi: il peso viene dal frame precedente, e il suono che comincia adesso è diretto, non deve decidere della stanza.

**Dalla 0.3 le reti vogliono la voce asciutta**, e davanti a loro la predizione comincia dopo 21 ms invece di 48 (quattro frame: due finestre che non hanno campioni in comune). Contro la voce asciutta l'errore scende di 4,6 dB invece di 3,5; con un frame in meno
soffre la voce stessa.

**9.2 Banco di stanze [originale].** 42 modelli $(T_{60},\kappa)$, sette tempi di decadimento per sei rapporti fra energia
riverberata e diretta, girano in parallelo in 40 bande. Ognuno segue la ricorsione

$$ r(t)=\alpha\left[(1-\kappa)\,r(t-1)+\kappa\,P(t-1)\right],\qquad \alpha=10^{-6\Delta/T_{60}}, $$

(modello statistico di Lebart et al. 2001 con la correzione del suono diretto di Habets et al. 2009) e predice la potenza
tarda $\lambda(t)=\alpha^{D-1}r(t-D+1)$. Con $e=10\log_{10}P/(\lambda+N)$, la verosimiglianza di un frame è una miscela:

$$ p(e)=\pi\,\mathcal N(e;0,\sigma_b)+(1-\pi)\,\frac{1}{\mu}e^{-e/\mu}\,[e>0] , $$

prima parte: si sente solo riverbero e il modello deve centrarlo; seconda: sopra c'è suono diretto. Superare il segnale
costa molto, starne sotto poco. I punteggi si sommano con memoria di alcuni secondi, si condividono fra bande vicine, e i
modelli si pesano come probabilità a posteriori: **nessuna stima unica del $T_{60}$**, ma una media di stanze plausibili.

Le costanti che suonano meglio non sono quelle che misurano meglio: preferiscono decadimenti lunghi, compensati da un peso
basso della potenza tarda. Il tempo **mostrato** viene quindi da una seconda distribuzione a posteriori, con costanti neutre: su 22 stanze
di durata nota (0,2-1,65 s) errore medio 2 %, dispersione di un fattore 1,3, correlazione 0,94.

**9.3 Guadagno.** Log-spettrale contro la potenza tarda; per stereo si può aggiungere la parte diffusa (ciò che i canali non
condividono). Armoniche della voce e attacchi protetti. *Early Reflections* accorcia $D$ da circa 79 a 34 ms.

**9.4 La rete sopra la predizione (Hybrid) [originale nella forma].** Predizione e rete sanno fare cose diverse. La prima toglie ciò che segue linearmente dal passato **con la sua fase**,
quindi senza toccare il suono diretto, ma non arriva alla parte diffusa; la seconda riconosce la coda dove la predizione non può nulla, ma in un bin occupato da entrambi può solo
abbassare tutto. Fare la media delle due risposte spreca entrambe. Qui si moltiplicano. Con $X$ frame ricevuto, $N$ risposta della rete (che ascolta $X$, com'è abituata) e $Z$ ciò che la
predizione lascia di $X$:

$$ R=\frac{Z\,X^*}{|X|^2},\quad |R|\le1,\qquad \hat S=N\,\bigl(1-m+m\,R\bigr),\qquad m=0{,}7\ (\text{1 in Live}). $$

$|R|\le1$ perché una sottrazione che alza la potenza di un bin è già rifiutata al punto 9.1. Il banco di stanze continua a lavorare con impostazioni neutre: la predizione ha bisogno
della sua stima del suono diretto.

| 18 scene di taratura (stanze MOTUS e sintetiche) | errore | PESQ | ESTOI |
|---|---|---|---|
| predizione e banco di stanze (DSP) | +2,3 dB | +0,44 | +0,080 |
| rete da sola | +3,1 dB | +0,77 | +0,115 |
| **prodotto (Hybrid)** | **+3,9 dB** | **+0,93** | **+0,127** |
| DSP in Live | +1,9 dB | +0,40 | +0,068 |
| prodotto in Live, latenza 5,3 ms | +2,7 dB | +0,66 | +0,102 |

Quote $m$ fra 0,5 e 1 cambiano l'errore di 0,1 dB. Su 14 voci in sette stanze misurate (ACE) mai usate per addestrare o tarare: DSP +2,8 dB, PESQ +0,66; prodotto +3,8 dB, +1,11.

**Dalla 0.2** il prodotto resta alle reti della 0.1. Quelle nuove sentono sia $Z$ sia $X$ e prendono da entrambi, bin per bin (capitolo 12.1): stesse 18 scene +4,0 dB, PESQ +1,04, ESTOI +0,135. *Late Tail Reduction* limita quanto della coda può andare via: con una rete
conviene lasciarla scendere (18 dB: PESQ +0,89; 30 dB: +1,04; 40 dB: +1,06), il DSP non arriva comunque a 18.


**Il volume resta quello (dalla 0.4).** Tolta la stanza, una voce a due metri dal microfono esce circa 5 dB più piano: la stanza era parte del suo volume. *Keep Level* misura fra 200 Hz e 8 kHz la potenza che entra, $E$, e quella che esce, $U$, solo nei frame in cui l'uscita sta entro 20 dB dal suo momento più forte (qualcuno parla),
con una media di tre secondi, e restituisce

$$ g=\operatorname{clip}\bigl(\sqrt{E/U},\;1,\;2{,}82\bigr), $$

cioè da 0 a 9 dB, uguali su tutta la banda e su tutti i canali, perché l'immagine stereo resti com'è; con *Dual Mono*, due microfoni in un file, un volume ciascuno. Dove si ascolta la differenza (*Removed*, *Delta*) si misura ma non si restituisce: là dentro si vuole sentire la stanza, non la voce. Non abbassa mai. $g$ si muove in 0,4 s e segue medie lente: è un volume, non un compressore. Il prezzo è onesto e va detto: anche il fondo che resta sale di altrettanto.

## 10. Mouth De-Click

Un click di bocca è un'esplosione di pochi millisecondi sopra 1 kHz che **si riprende tutta la sua salita [originale]**: dopo,
il suono è quello di prima. Una consonante sale e resta su; un impulso glottidale ritorna a ogni periodo.

**Riconoscerlo: Z-MouthNet.** Per ogni frame di 2,7 ms (passo 0,67 ms) in cui qualcosa è salito e ridisceso di 4 dB entro 3,3 ms, una rete
di 3145 pesi legge 117 valori: livello di 12 bande contro la voce, differenza con sette punti prima e dopo (da 18 ms prima a 6 ms
dopo) e con un periodo di altezza prima, più nove misure dell'analisi condivisa. È addestrata da questo progetto
(`ML/zygote_ml/mouth.py`) su voci VCTK e TSP. I click di addestramento e quelli di prova vengono da **due generatori diversi**:
con lo stesso generatore i risultati sarebbero gonfiati (provato: AUC 0,998 contro 0,989). Il criterio a regole resta come *DSP*.

**Toglierlo.** Solo l'eccesso sopra la mediana dei due lati, banda per banda. Senza click l'uscita è l'ingresso ritardato, bit per
bit. Nessuna statistica di curtosi, di proposito.

**Neural Repair (dalla 0.3, predefinito): la rete dice *dove*, la matematica *che cosa c'era* [originale].** Abbassare un frame non toglie un click: lo rimpicciolisce insieme alla voce degli stessi 21 ms, e anche il guadagno ideale si ferma a −7 dB dentro una parola. Se invece si sa
dove sta, i suoi campioni si buttano e si ricostruiscono da quelli attorno (capitolo 2: modello autoregressivo, eccitazione del periodo precedente, estremi di massima verosimiglianza).

*Dove*: Z-WhereNet (22 593 pesi, `ML/zygote_ml/where.py`). Ogni 0,67 ms riceve i livelli di 12 bande contro il momento più forte degli ultimi secondi; cinque strati da 32 unità guardano 83 ms, di cui 9 avanti (5 in Live). Con quattro strati e 30 ms non poteva sapere che lo scoppio viene dopo la chiusura di una T,
né che gli impulsi di una voce ruvida ritornano: con lo stesso numero di errori trovava 65 schiocchi su 100, ora 70. Le voci hanno click propri che nessuno ha segnato: un frame che spicca di 8 dB su
tutto ciò che sta fra 2,5 e 14 ms da entrambe le parti non insegna nulla. Contano invece quattro volte i due sosia: il rilascio di T, K e P, e gli impulsi di una voce che gratta a fine frase, che portano con sé anche i bassi.

*È finito davvero?* Con $p$ il massimo livello del tratto sopra 1 kHz e $m$ la mediana fra 3 e 14 ms dopo, più $m-p$ è alto più certezza si chiede: una consonante continua, un click no. La mediana e non il massimo, perché i click vengono a due o tre per volta.

*Spicca, o comincia qualcosa?* Due altre domande dello stesso genere. Se 3-14 ms *prima* il suono era già entro 12 dB dal picco, l'evento spicca appena sulla voce: sono il 40 % dei falsi allarmi e due terzi di tutto il danno, ma solo il 12 % degli schiocchi che si sentono. E se *dopo* c'è più di 10 dB di quanto c'era
prima, comincia una consonante.

*Che cosa c'era*: metà strada fra togliere il disturbo stimato e sostituire i campioni. Fuori da un evento l'uscita è l'ingresso ritardato, bit per bit.

*Mai più forte di prima.* Uno schiocco si somma alla voce e non ne sa nulla: insieme hanno la potenza di tutti e due. Con $x$ ciò che c'era e $\hat x$ la ricostruzione, se $\sum x^2<\tfrac12\sum\bigl(\hat x^2+(x-\hat x)^2\bigr)$ la parte aggiunta e quella tolta sono l'una lo specchio dell'altra: il modello inventa, e non si tocca
niente. Succedeva dopo lo scoppio di una T: preso lo scoppio per voce, dove c'era silenzio nasceva un tonfo di 0,7.

*Due metodi, ciascuno dove è il migliore* **[originale]**. Ricostruire vale per lo schiocco che sta da solo. Tre schiocchi attaccati, 45 ms, non li ricostruisce nessuno, e uno appena sopra la voce nemmeno. Lì lavora la rete grande della 0.2, che dice com'era la voce senza: ma solo dove il rilevatore ha almeno un sospetto
(3 unità logaritmiche sotto la sua soglia), non più ovunque. Un campione appartiene a uno solo dei due, con un millisecondo di passaggio. In questo assetto si ricostruisce solo ciò che spicca di 20 dB. Latenza 32 ms come nella 0.2; senza rete (Live) si ricostruisce tutto, in 13,7 ms.

| quanto resta (quanti calano di 10 dB) | nelle pause | da 10 a 20 dB sopra la voce | da 0 a 10 | altrove |
|---|---|---|---|---|
| 798 schiocchi di un altro generatore, 0.2.1 | −13,6 dB (77 %) | −8,9 dB (45 %) | −4,2 dB (8 %) | −46,4 dB |
| **0.3** | **−16,0 dB (84 %)** | **−10,7 dB (54 %)** | **−4,5 dB (10 %)** | −45,0 dB |
| 638 schiocchi delle scene fisse, 0.2.1 | −18,5 dB (96 %) | −12,9 dB (74 %) | −6,7 dB (10 %) | −41,3 dB |
| **0.3** | **−21,5 dB** (94 %) | **−14,0 dB (77 %)** | **−7,1 dB (20 %)** | −40,6 dB |
| le stesse in Live, 0.2.1 | −17,1 dB (83 %) | −12,2 dB (62 %) | −4,3 dB (13 %) | −39,3 dB |
| **0.3** | **−20,7 dB (89 %)** | **−14,0 dB (74 %)** | −2,5 dB (18 %) | **−42,6 dB** |

*Un errore da ricordare*: lo strumento di taratura guardava solo sopra 1 kHz, dove gli schiocchi stanno. Il tonfo di cui sopra stava sotto, e la tabella non lo vedeva. Il danno alla voce si misura su tutta la banda.

**Schiocchi interi (dalla 0.4, predefinito) [originale nella forma].** Fino alla 0.3 il modulo era misurato su schiocchi calcolati. Su 229 schiocchi di labbra segnati a mano da altri, di persone che dialogano (HCRC Map Task Corpus), ne abbassava di 10 dB 26 su 100, e toccava le parole cento volte al minuto.
Uno schiocco vero non è un click: dura 74 ms nella mediana, ha due o più scoppi, e quasi sempre finisce dentro il respiro che segue. Non c'è niente da ricostruire campione per campione: finché dura, ogni banda scende al livello che ha la stanza quando nessuno fa rumore.

*Quando*: Z-SmackNet (37 489 pesi, `ML/zygote_ml/smack.py`). Ogni 2,7 ms riceve, di nove bande fino a 9 kHz, il livello più alto e quello medio di quattro frame; sei strati da 48 unità ricordano 340 ms e guardano avanti 16 ms (5 in Live). Ha imparato da 48 persone: gli schiocchi segnati a mano, più quelli che una prima rete
ha trovato accanto e che a guardarli erano veri (chi segnava ne ha saltati molti). Metà della perdita chiedeva di riconoscere *l'evento*, e la rete si accontentava dello scoppio più forte: ora otto decimi chiedono *tutti* i suoi frame. Su persone mai sentite trova l'82 % degli schiocchi con un falso al minuto, il 90 % con due.

*Quanto*: sia $o$ la sicurezza (logaritmo del rapporto di probabilità) e $\theta$ la soglia. Uno schiocco comincia quando $o>\theta$ e finisce quando $o<\theta-4$: fra due scoppi la rete esita. Finché dura, la banda $b$ scende al livello

$$ L_b^\ast=\max\bigl(N_b+2{,}5\;\text{dB},\;\;P_b-200\,\tfrac{\text{dB}}{\text{s}}\,(t-t_0)\bigr), $$

con $N_b$ il più quieto fra i tratti di 21 ms degli ultimi quattro secondi e $P_b$ il livello subito prima dell'inizio $t_0$: dopo una parola lo schiocco sta sulla sua coda, e la coda deve finire da sola. Sotto una voce che continua $P_b$ resta fermo. $N_b$ vuole medie a finestra netta: con una media esponenziale il livello non
scendeva mai alla stanza nella pausa fra due parole, e in Live restava un residuo 24 dB sopra. Il silenzio digitale non è una stanza: un taglio di 30 ms nel tono di fondo non deve far scavare un buco negli schiocchi dei quattro secondi dopo.

*Dietro un gate* la stanza non c'è: il gate si apre per lo schiocco e si richiude, e ciò che si è sentito di più quieto può essere lo schiocco stesso. Se almeno metà dei 32 ms prima di $t_0$ è silenzio digitale, lo schiocco scende fino al silenzio. Anche la rete lì si perdeva: aveva imparato da registrazioni con un fondo, e nel
silenzio tutte le bande stanno 80 dB sotto la voce, dove in addestramento non era mai stata. Ora sente sotto ogni cosa un fondo fermo, 35 dB sotto il momento più forte (tutte le bande insieme); nell'audio non arriva **[originale]**. Gli stessi 231 brani con il silenzio digitale fra le parole e attorno agli
schiocchi, 281 schiocchi: calano di 10 dB 72 su 100 invece di 33 (Live 63 invece di 28), e nelle registrazioni com'erano 81 (80 senza il fondo).

*Il click breve* (fino a 10 ms) si ricostruisce come prima. Quello che è più lungo, ma che la prima rete riconosce e la seconda no, segue la via degli schiocchi. La rete grande della 0.2 esce dal modulo, e con lei 8 ms: 24 ms, in Live 14.

| 557 schiocchi di 16 persone mai sentite, 33 minuti | calano di 6 dB | di 10 dB | cambiamento mediano | parole toccate al minuto |
|---|---|---|---|---|
| 0.3 | 38 % | 27 % | 3,2 dB | 97 |
| **0.4** | **83 %** | **79 %** | **24,7 dB** | **19** |
| **0.4, Live** (0.3: 2 % di 10 dB) | **78 %** | **74 %** | 24,3 dB | 20 |

Nelle registrazioni di chi legge ad alta voce toglie anche gli schiocchi del lettore: contro la "voce pulita" sembra un errore, e per questo qui l'errore non decide. Un errore vero c'è: di rado il soffio di una T alla fine di una parola passa per uno schiocco e si assottiglia.

Sui 638 schiocchi calcolati delle scene fisse nelle pause va come prima (93 % contro 94 %), da 10 a 20 dB sopra la voce meglio (84 % contro 77), in Live molto meglio (nelle pause 94 % contro 66).

**Neural Repair nella 0.2.** Una rete grande dice com'era la voce senza il click, e con quale probabilità $p$ in quel frame ce n'è uno. Si toglie la differenza fra registrazione e risposta, per una quota che dipende da $p$. In una stanza un click
arriva spalmato e la rete non è mai sicura: una soglia a metà ($p=0{,}5$) la fermava quasi sempre. Ma *quanto* togliere lo dice già la risposta; $p$ serve solo a sapere dove non deve cambiare nulla. La soglia sta quindi sulla scala delle probabilità relative,
in basso, con $\sigma$ il gradino morbido e $s$ la *Sensitivity*:

$$ o=\sigma\!\left(\ln\frac{p}{1-p}\;;\;c-1{,}2,\;c+1{,}2\right),\qquad c=-5-12\,(s-0{,}5). $$

Sotto $p=0{,}002$ l'uscita è l'ingresso, bit per bit.

| 16 voci | asciutte: errore, PESQ, pause | nelle stanze |
|---|---|---|
| rilevatore piccolo e DSP | −2,1 dB, +0,15, −8,0 dB | −1,4 dB, +0,02, −1,1 dB |
| rete, soglia a metà | +0,1 dB, +0,18, −5,7 dB | −0,4 dB, 0,00, −0,2 dB |
| **rete, soglia sulle probabilità relative** | **−0,5 dB, +0,28, −9,3 dB** | **−1,4 dB, +0,15, −3,2 dB** |

*Pause*: quanto resta di un click dove nessuno parla, che è dove si sente di più.

## 11. De-Breath

**Riconoscerlo: Z-BreathNet.** Una rete piccola (13 681 pesi, circa 25 000 moltiplicazioni ogni 5,3 ms) legge 37 valori per frame
dell'analisi condivisa: 24 unità per frame, poi 48 sui frame di 245 ms di passato e, quando la latenza lo consente, 21 ms
di futuro. È addestrata da questo progetto (`ML/zygote_ml/breath.py`) su voci VCTK e TSP con respiri e altri rumori veri (Freesound,
CC0), e su 3000 brani di lettori LibriVox che respirano per conto loro: nella registrazione asciutta la rete della 0.1 trova quei respiri con sicurezza, poi lo stesso brano suona in una stanza misurata, e lì la rete nuova
li deve ritrovare. La rete della 0.1, grande la metà, resta per le sessioni di quella versione.

**Sussurro.** Per questo modulo ogni parola sussurrata è un respiro. L'analisi condivisa misura quanta parte del tempo *attivo* ha un'altezza (memoria di 8 s di
attività: le pause non contano): zero in un sussurro, da 0,2 a 0,9 in ogni altra voce provata, anche con rumore a 16 dB. Sotto 0,04-0,15 De-Breath resta fermo e De-Ess accetta S più forti di 9 dB, perché
le vocali sussurrate sono deboli per natura.

**Stanze.** Dopo ogni parola la coda di una stanza somiglia a un respiro. La prima versione, addestrata su voci asciutte, ne trovava 27-75 falsi al minuto in
stanze da 0,3 a 2 s. Ora sei voci su dieci dell'addestramento stanno in una stanza (sintetica o MOTUS) e la coda che segue una parola è un esempio negativo difficile. In stanze da
0,4 e 1 s il resto del segnale cambiava così di −63 e −59 dB invece di −34 e −30, con gli stessi respiri veri trovati. Voci a banda stretta nell'addestramento hanno tolto l'ultimo punto debole: a 7,8 kHz
le S tagliate passavano per respiri (resto −24 dB, ora −84), a 3,8 kHz sfuggivano 7 respiri su 16.

**Il livello della stanza [originale].** *Natural* lascia il respiro un po' sopra il tono della stanza, quindi serve sapere quanto è forte quel tono. L'analisi condivisa prende il momento più quieto degli ultimi
1,6 secondi. Ma dove qualcuno parla senza fermarsi in una stanza, quel momento è la coda dell'ultima parola, forte quanto un respiro: la rete lo riconosceva quasi sempre (sicurezza da 0,9 a 1), e la
regola non lasciava abbassare niente. Ora il livello $N$ usato qui passa dal minimo su 1,6 s al minimo su otto secondi, $N_8$, tanto quanto la rete è sicura:

$$ N = N_{1,6} + \big(N_8 - N_{1,6}\big)\;\mathrm{smoothstep}(p;\,0{,}8,\,0{,}95). $$

Così la coda di una parola, su cui la rete è incerta, resta protetta come prima.

Con la rete nuova la soglia diventa 0,7-0,9. Voci mai usate per addestrare, 53 respiri veri, abbassati di oltre 3 dB:

| | 0.1 | adesso |
|---|---|---|
| voci asciutte | 51 | 51 |
| stanza da 0,4 s | 37 | **43** |
| stanza da 1 s | 27 | **39** |
| stanze misurate dal vero | 30 | **38** |

**Forte come la voce non è un respiro.** Le S arrivano al livello della voce, i respiri quasi mai. Fra 13 e 5 dB sotto la voce un frame conta solo se la rete è sicura (oltre 0,8-0,95), da 7 a 2 dB sotto smette di contare.

**La parola dopo comincia intera.** La 0.1 risaliva in 40 ms dopo la fine del respiro, e i primi 30 ms della parola uscivano fino a 18 dB più bassi. Ora il primo frame più forte del respiro, che respiro non è, segna l'inizio del suono
seguente: niente di ciò che viene prima è più trattenuto, e il livello torna in 8 ms, 5 ms prima di quel frame.

**Prima della prima parola (dalla 0.3).** Quasi ogni registrazione comincia con un respiro, e lì "forte come la voce" non vuol dire nulla: la voce non si è ancora sentita. Finché non ha parlato per un decimo di secondo decide la rete da sola (0,45-0,7). E il rimbombo di uno studio, 60-80 Hz con quasi
niente sopra, non passa più per una voce a bassa voce. Di fabbrica *Remove* con il tono della stanza: respiri fra le parole da −16,5 a −26,9 dB.

**Mai sotto il livello della stanza (dalla 0.3) [originale nella forma].** *Remove* mette al posto del respiro il tono della stanza. Ma quel tono va prima registrato, e quasi ogni registrazione comincia con un respiro: l'uscita scendeva a −100 dB dove la stanza stava a −65, e un buco si sente quanto un respiro. Era così
nel 26 % delle pause. Ora in ogni istante $t$ la riduzione è al più $L(t)-N$, con $L$ il livello di quell'istante e $N$ quello della stanza (12 dB in più se c'è il tono da metterci sotto). $N$ non viene più dall'analisi condivisa: i suoi primi frame contengono anche ciò che c'era *prima* della registrazione, cioè nulla, e per otto
secondi il fondo risultava 12 dB troppo basso. È il più quieto fra i 43 ms *interi* degli ultimi otto secondi. Buchi: 1,1 % delle pause.

**La h, la f e la s con cui comincia una parola (dalla 0.3).** Suonano come un respiro, e la rete le prendeva per tali. La causa stava nelle etichette: nelle pause delle registrazioni ci sono respiri veri che nessuno ha segnato, quindi tutto ciò che vi si sente era "non si sa", e fra quello anche le consonanti iniziali. A
nessuno era venuto in mente di dirle alla rete. Ciò che porta dal livello della stanza a una vocale, o da una vocale alla stanza, in meno di 140 ms è una consonante. Con queste etichette, e un peso triplo per gli inizi:

| | inizi di parola presi per respiro | respiri trovati, 1 % di falsi | nel primo secondo |
|---|---|---|---|
| prima | 8,0 % | 77,4 % | 61,8 % |
| **adesso** | **1,9 %** | **80,2 %** | **64,3 %** |

Tre regole fanno il resto. *Chi ha inspirato ferma l'aria prima di parlare*, quindi fra respiro e parola il livello scende ancora una volta; una consonante sale dritta nella vocale: se non c'è avvallamento e il tratto è corto, è della parola. *Un respiro si gonfia e si spegne*: se torna al livello della stanza è finito, se salta
di 8 dB è cominciato un altro suono. E l'analisi riconosce una voce 30-60 ms dopo che è cominciata, più dell'anticipo di *Balanced*: fa fede il salto di livello, che è immediato. Finché non è sicuro, il modulo toglie al più 5 dB.

| 24 registrazioni con respiri, 24 senza | respiro sopra la stanza | inizi di parola abbassati di 6 dB | code | dentro le parole |
|---|---|---|---|---|
| 0.2.1, di fabbrica (*Natural*) | 16,3 dB | 10,4 % | 0,6 % | 0,0 % |
| 0.2.1, *Remove* | 2,7 dB | 15,3 % | 0,9 % | 0,3 % |
| **0.3, di fabbrica (*Remove*)** | **6,9 dB** | **9,0 %** | **0,5 %** | 0,0 % |
| 0.3, Studio | 3,5 dB | 8,6 % | 1,3 % | 0,0 % |
| 0.2.1, Live | 18,2 dB | 7,6 % | 0,3 % | 0,0 % |
| **0.3, Live** | **9,8 dB** | **7,2 %** | 0,4 % | 0,0 % |

È uno scambio: chi nella 0.2.1 sceglieva *Remove* toglieva più respiro, e con lui un inizio di parola su sette. Oltre questo punto serve tempo: in Studio, con un decimo di secondo di anticipo, migliorano tutte e due le colonne.

**Una nota tenuta non è un respiro (dalla 0.3).** La rete ha imparato da chi parla, e prendeva per respiri note piane e soffiate di chi canta: fra le voci cantate senza alcun respiro aggiunto, tratti con un'altezza stabile per 200 ms e più. Nei respiri veri l'altezza, se l'analisi ne vede una, dura 20 ms. Dove la periodicità sta
sopra 0,6 per più di 50 ms c'è una voce, dal primo di quei frame in poi, qualunque cosa dica la rete. Pezzi di canto abbassati di più di 2 dB: 0,62 % nella 0.2.1, 0,93 senza la regola, **0,25** con. (24 voci; i respiri veri scendono quanto prima. Un caso costruito a mano non inganna la rete, quindi la regola non ha un
test automatico: la misura si rifà con le voci.)

**Persone vere (dalla 0.4).** Fin qui i respiri dell'addestramento erano aggiunti alle voci, o trovati da una rete precedente. Su 150 respiri segnati a mano da altri ne scendeva di 6 dB uno su tre. Ora un terzo di ciò che la rete sente sono 48 persone che dialogano e 10 che cantano, con 12 280 respiri segnati a mano; le unità
raddoppiano (48 e 96). Trovati con l'1 % di falsi: 65 % invece di 11 % su persone mai sentite, 72 % invece di 64 % nel primo secondo, 80 % come prima nel vecchio esame.

*Fuori si soffia più forte di quanto si credesse*: un'espirazione vera sta 11 dB sotto la voce nella mediana, proprio dove la regola "forte come la voce non è un respiro" cominciava a dubitare. Le sue quattro soglie salgono di 6 dB.

*Un respiro si misura dove si sente* **[originale]**. Il livello del respiro e quello della stanza erano misurati su tutto lo spettro. Ma il rombo di una stanza può essere forte quanto un respiro che, sopra 300 Hz, spicca di 20 dB: allora non c'era quasi nulla da togliere. Ora tutti e due si misurano da 300 Hz in su.

| 109 respiri veri, 12 dB o più sopra la stanza | calano di 6 dB | di 10 dB | quanto resta sopra la stanza (prima: 23 dB) | inizi di parola abbassati di 6 dB |
|---|---|---|---|---|
| 0.3 | 51 % | 30 % | 15 dB | 8,6 % |
| **0.4** | **75 %** | **61 %** | **8 dB** | **5,1 %** |
| 0.3, Studio | 53 % | 41 % | 13 dB | |
| **0.4, Studio** | **80 %** | **72 %** | **4 dB** | 3,6 % |
| 0.3, Live | 29 % | 12 % | 19 dB | 7,5 % |
| **0.4, Live** | **50 %** | **33 %** | 15 dB | **3,9 %** |

**Trattarlo.** Un respiro è un evento, non un frame: più lungo di una consonante e più corto di un passaggio di rumore. La durata
richiesta si accorcia quanto più la rete è sicura. Prima della conferma la riduzione cresce con il quadrato del tempo
trascorso. *Natural* porta i respiri forti a un livello sotto la voce, *Controlled* li abbassa tutti della stessa quantità,
*Remove* li sostituisce con il tono della stanza registrato nella stessa ripresa (ultimi 0,35 s di quiete, in un ciclo con
dissolvenza).

## 12. Reti: il filtro che gira con la voce [originale nella forma]

**Il problema.** Sotto 6 kHz una rete della 0.2 non dà un guadagno ma un filtro complesso su cinque frame, $Y_a=\sum_j q_j X_j$ (deep filtering: Mack e Habets 2020). Una parziale di frequenza $f$ dentro il bin $k$ gira da un
frame all'altro di $\theta=2\pi f H/f_s$. I cinque frame si sommano solo se ognuno è riportato indietro del suo giro: il filtro migliore ha la forma $q_j=w_j\,e^{i\theta(a-j)}$. La rete dovrebbe quindi conoscere $\theta$ per ogni bin e moltiplicare per
un esponenziale: proprio ciò che somme e tangenti iperboliche fanno peggio. Con cinque pesi uguali e senza conoscere $\theta$, una parziale a 215 Hz perde 9,5 dB e una a 1010 Hz sparisce.

**Il rotore.** L'angolo si legge dai frame stessi. Un bin contiene al massimo una parziale; per una parziale nel rumore la stima di massima verosimiglianza del giro è la fase della somma dei prodotti fra un frame e quello prima:

$$ u=\frac{\sum_{j}X_j\,\overline{X_{j-1}}}{\left|\sum_{j}X_j\,\overline{X_{j-1}}\right|},\qquad Y_a=\sum_{j} q_j\,u^{\,a-j}X_j . $$

Alla rete resta da dire *quanto* di ogni frame serve, non più *dove* sarà la voce. Con pesi uguali ogni parziale passa intera (entro 0,15 dB nel motore, in Live, Balanced e Studio); nel rumore puro il filtro toglie comunque 1,9 dB. Dove il rumore copre tutto
l'angolo è casuale, e la rete usa il frame centrale da solo, come prima.

**Ingressi che non dipendono dall'inizio.** Se si girano tutti i frame di un bin dello stesso angolo $\alpha$, l'uscita gira di $\alpha$ e il filtro migliore resta uguale. Parte reale e immaginaria di un bin contengono quindi un angolo che non serve, e la rete spendeva pesi ed
esempi per imparare a ignorarlo. Ora riceve solo ciò che resta uguale:

$$ \tau_t[k]=(-i)^k\,X_t[k]\,\overline{X_{t-1}[k]},\qquad \beta_t[k]=-X_t[k]\,\overline{X_t[k-1]},\qquad z\mapsto z/\sqrt{|z|\,P_t[k]} , $$

con $P$ la potenza corrente del bin. La fase di $\tau$ è lo scarto di frequenza dal centro del bin (zero al centro), quella di $\beta$ il momento del frame in cui sta l'energia (zero a metà): le due derivate della fase. Di una seconda versione della registrazione conta la fase rispetto alla prima.

**Quanto rende.** Prova del 23 dicembre 2026: due reti uguali salvo questo, 3000 passi ognuna dagli stessi dati, 64 scene mai sentite. Il calcolo in più è lo 0,6 %.

| | errore | PESQ | ESTOI |
|---|---|---|---|
| parte reale e immaginaria, filtro fermo | +6,58 dB | +0,466 | +0,0312 |
| giri, filtro che gira | **+6,78 dB** | **+0,500** | **+0,0369** |
| differenza, con il suo errore | +0,20 ± 0,12 | +0,035 ± 0,019 | +0,0057 ± 0,0019 |

### 12.1 Quota intatta [originale nella forma]

**Il problema.** Un filtro i cui coefficienti escono da una rete non è mai esattamente "prendi il frame com'è". Ogni frame di una registrazione già buona esce un po' cambiato.

**Il rimedio.** La rete dice in più, per ognuna delle 40 bande, quanta parte passa com'è arrivata:

$$ Z=r\,B+(1-r)\,Y,\qquad B=w\,X+(1-w)\,S . $$

$Y$ è la risposta di prima (filtro e guadagni), $X$ la registrazione, $S$ la seconda versione per le reti che ne sentono due, $w$ la quota fra le due che la rete dà già. L'errore del filtro si moltiplica per $1-r$: con $r=0{,}9$ scende di 20 dB, e dove $r\to1$ la registrazione passa intatta.
La riduzione massima scelta dall'utente continua a valere. Costa 40 numeri per frame.

**Quanto rende.** Otto registrazioni di studio con il loro fondo a −52 dB, che non chiedono nessuna riparazione. Errore che la rete vi lascia:

| Rete | Minuti di addestramento | Errore |
|---|---|---|
| 0.1 | 230 | −35 dB |
| primo pilota della 0.2, senza quota | 150 | −34 dB |
| ricetta nuova senza quota | 13 | −35 dB |
| **ricetta nuova con la quota** | 13 | **−41 dB** |
| **la stessa, pilota** | 26 | **−45 dB** |

Su 64 scene di ogni genere, a pari passi: errore +0,51 ± 0,15 dB, PESQ e ESTOI uguali (+0,004 ± 0,012 e −0,0004 ± 0,0016). Non aiuta dove la rete scambia per rumore ciò che non conosce: una risata lunga può restare a −5 dB.

### 12.2 Reti della stessa famiglia [originale]

De-Wind e De-Noise insieme. La seconda rete non sente ciò che la prima ha lasciato, ma la registrazione $X$ come l'aveva sentita la prima. Con $Y_1$ e $Y_2$ le due risposte allo stesso frame e $P_1$, $P_2$ le loro potenze per bin, medie su dieci millisecondi:

$$ Z=Y_2+\frac{P_2^2}{\beta P_1^2+P_2^2}\,(Y_1-Y_2),\qquad \beta=10 . $$

Dove una delle due toglie nettamente di più conta quasi solo quella, dove sono d'accordo soprattutto De-Noise. Misure e casi in cui non vale: [neural_inference](../architecture/neural_inference.md).

### 12.3 La legge di chiusura [originale nella forma]

**Il problema.** Una rete che non è sicura risponde con la media fra *voce* e *niente*. Nelle pause e fra un'armonica e l'altra quella media è ciò che si sente come fondo: un velo 40 dB sotto le parole. I voti stimati di 48 registrazioni pulite da cinque sistemi vanno con il velo (correlazione −0,8 fra versioni
dello stesso brano, contando fino a 60 dB sotto la voce) e quasi per niente con il rapporto segnale/errore (0,3).

**La legge.** Con $g$ guadagno della banda, interpolato fra i centri, la risposta $Y$ si moltiplica per

$$ c(g)=\min\left(1,\;\frac{g}{0{,}3}\right)^2 . $$

Sopra −10 dB non cambia nulla. Sotto, ciò che la rete abbassa di 20 dB scende di 40: nessuno sente la mancanza di una voce 20 dB sotto ciò che la circonda. La rete impara *con* la legge, quindi sa che un dubbio costa. *Reduction* al massimo vuol dire tutto: non resta più nessuna quota della registrazione sotto
la risposta.

### 12.4 I bassi: quattro volte la risoluzione, nessuna latenza in più [originale]

**Il problema.** Una finestra di 21 ms non distingue la fondamentale di una voce dal vento che le sta accanto: tre quarti dell'errore che resta nel vento registrato sta sotto 400 Hz. E il livello che misura del vento salta di 5 dB da un frame all'altro. Una finestra lunga separa, ma costa latenza e una seconda trasformata.

**Vedere.** Una parziale al posto $p$ (in bin) gira da un frame all'altro di $\tfrac{\pi}{2}p$, perché finestra e passo stanno in rapporto quattro. I sedici frame di un bin, ognuno riportato indietro del giro di una riga, si sommano solo per quella riga:

$$ L_{k,d}=\Big|\sum_{j=0}^{15}\sin\!\big(\tfrac{\pi(j+\frac12)}{16}\big)\,X_{t-j}[k]\,e^{\,i\frac{\pi}{2}p_{k,d}\,j}\Big|^2,\qquad p_{k,d}=k+\tfrac{d-1{,}5}{4},\quad d=0..3 . $$

Sono 64 righe distanti 11,7 Hz sotto 750 Hz, senza una seconda trasformata: circa quattromila moltiplicazioni per frame.

**Togliere.** La rete dà un guadagno $G_m$ per ogni riga. Un guadagno per la riga che gira di $a_m$ è il filtro $G_m\,w_n\,e^{ia_mn}/16$ sui frame $n=-8..8$ attorno a quello risposto, e le righe attorno a un bin si sommano:

$$ Y_t[k]=\sum_{n=-8}^{8}X_{t-n}[k]\;\frac{w_n}{16}\sum_{m}G_m\,e^{\,i\,a_m n} . $$

Con tutti i $G_m=1$ la somma su $m$ è zero per ogni $n\neq0$: ciò che è buono passa esatto. Un'ultima quota per bin dice quanto conta questa risposta rispetto al filtro su cinque frame. Un filtro lungo con coefficienti liberi era stato provato prima, e non si imparava: sedici numeri complessi per bin devono essere
giusti al centesimo, un guadagno fra 0 e 1 no.

Servono otto frame futuri: solo le reti di Studio li hanno già (12 frame, 64 ms). La latenza resta 85 ms. In Balanced, con due frame futuri, non rendeva niente.

**De-Clip senza piatti.** Dopo un passa-alto, un cambio di frequenza o un encoder nessun campione dice più se è sbagliato. Dove i piatti non sono intatti (qualcosa supera il livello di oltre 0,05 dB) ogni campione prende la risposta della rete, che ha imparato quelle catene e che cos'è una registrazione buona. Dove
sono intatti vale la regola del capitolo 1.

## 13. Limiti dichiarati

- Un campione tagliato, una banda coperta dal vento, una parola sotto il rumore sono **informazione persa**: ciò che si
  ricostruisce è plausibile, non originale.
- Il gate cieco non distingue un colpo di piatto da una sibilante: senza riferimento non c'è l'informazione per farlo.
- La predizione lineare a un canale toglie solo parte del riverbero; con due microfoni reali rende di più.
- Le prove usano difetti sintetici con riferimento noto e stanze e rumori registrati; non sostituiscono l'ascolto.
