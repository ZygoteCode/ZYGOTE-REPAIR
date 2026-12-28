# Rumori di bocca: che cosa serve per toglierli davvero

Studio, 28 dicembre 2026. **Niente di ciò che segue è implementato, e per scriverlo non è stato fatto alcun addestramento, rendering o ascolto automatico**: solo lettura di codice, registri, articoli, licenze e manuali. Domanda: come si costruisce un *Mouth De-Click* che conosce ogni
rumore indesiderato di una bocca, lo toglie del tutto e non tocca mai la voce?

Segni: **[misurato qui]** su REPAIR, in prove precedenti; **[codice]** letto nei sorgenti, con file e riga; **[F…], [D…], [P…]** fonte aperta e letta, elencata in fondo; **[conto]** calcolato qui da numeri citati; **[idea]** nostra, senza prova;
**non verificato** dove una fonte letta non c'è.

## In breve

1. **Né il rilevatore né la rete grande hanno mai imparato da una bocca vera.** Gli schiocchi di addestramento sono calcolati (85 %) o pezzi taglienti di porte, tasti e stoviglie (15 %); le registrazioni di bocca della raccolta sono escluse per regola. Quelli
   veri, che le nostre voci contengono, vengono ignorati oppure insegnati come «non è uno schiocco», con peso quadruplo proprio se sono doppi o seguiti da un respiro. Anche gli schiocchi di *prova* sono della stessa famiglia calcolata: le nostre
   tabelle non potevano accorgersene.
2. **Quelli veri sono un'altra cosa.** Precedono quasi ogni frase, durano in media 40 ms (i nostri si spengono in uno e mezzo), sono fatti di più scoppi, e il caso più comune è uno scatto seguito dall'inspirazione: per le nostre regole, il ritratto di una T.
3. **Progetto.** Un solo rilevatore, da 22 mila a 132 mila pesi, che dice *in quale fascia di frequenza* lo schiocco sporge sulla voce e guarda avanti quanto la latenza già pagata permette (17 ms in Balanced, 64 in Studio). Tre riparazioni
   calcolate, scelte dal contesto. La rete grande esce dal modulo.
4. **Dati.** Fra 10 e 20 mila eventi veri di oltre 900 persone, con licenze CC0, CC BY e pubblico dominio, quasi tutti già sul disco o in archivi da circa 5 GB in tutto. In più, dieci minuti di registrazione che nessun altro ha: parlare *mimando*, senza
   voce, dovrebbe dare rumori di bocca veri al loro posto, anche sotto le parole, con la verità esatta **[idea]**.
5. **Costo.** 175 minuti di scheda. I primi dieci bastano per sapere se l'idea è sbagliata, e prima ancora c'è una prova senza addestramento.
6. **Che cosa resterà impossibile**: uno schiocco esattamente sopra uno scoppio di consonante; sapere se un «tsk» era voluto; in Live, distinguere sempre una T da uno scatto prima della parola.

---

## 1. Tassonomia

### 1.1 Tre fatti che cambiano il problema

**Prima di quasi ogni frase c'è un rumore di bocca.** In un esperimento controllato (8 parlanti, 501 inizi) ogni rumore mancava solo nell'1 % delle frasi e nel 5-8 % delle parole singole, e quasi tutti gli altri inizi contenevano scatti. Nascono quando labbra e lingua lasciano la posizione di riposo e si staccano
di colpo, con piccole sacche di pressione negativa. Quasi tutti sono deboli; circa il 5 % sono schiocchi forti. Nelle frasi il tipo più frequente, circa il 60 %, è uno scatto **seguito dall'inspirazione**. Il rumore comincia 80-120 ms prima di
una parola singola e 360-375 ms prima di una frase [F1].

**Un evento non è uno scatto solo.** In 323 schiocchi di un'oratrice il 35 % aveva uno scoppio, il 40 % due, il 18 % tre, il 7 % quattro o cinque; durata intera da 5 a 145 ms, media 40; baricentro dello scoppio più forte da 1,8 a 9,4 kHz, media 6,5
(audio a 22 kHz, una sola persona) [F2]. In 38 ore di interviste a 38 persone, 2 857 schiocchi: l'82 % involontario, un effetto collaterale dell'articolare [F3]; sono 2,7 pezzi di rumore ciascuno [conto dai gradi di libertà in F3].

**Conta dove cadono, non quanti sono.** Un suono copre ciò che lo segue per 50-300 ms, ma ciò che lo precede solo per 1-2 ms [F18]. Gli schiocchi stanno di norma nella *seconda* metà della pausa, verso la parola che arriva [F2]: proprio dove niente li
copre. Inoltre l'orecchio somma nel tempo: con le costanti pubblicate del modello di Cambridge un suono di 3 ms raggiunge il 13 % della propria sonorità, uno di 40 ms l'84 % [F17, conto]. A pari livello i rumori lunghi suonano molto più forti, e sono
quelli che noi non generiamo.

Quanti se ne sentono? Chi annota a orecchio ne segna pochi:

| Materiale | Schiocchi al minuto |
|---|---|
| dialoghi registrati a Glasgow, microfono vicino alla bocca (4 512 «lip smack» in 14,5 ore) | 5,2 [F6] |
| dialoghi inglesi, 7,3 ore | 2,7 [F6] |
| radiogiornale e dialoghi tedeschi | 4,0 e 3,6 [F4] |
| conferenza di un'oratrice che ne fa molti | 9,2 [F2] |
| interviste americane | 1,25 [F3, conto] |

Il nostro rilevatore piccolo ne conta da 120 a 160 al minuto nelle voci pulite **[misurato qui]**. I due numeri convivono se quasi tutti sono scatti deboli: il 5 % di 120-160 fa 6-8 al minuto [conto su F1]. È una coincidenza che incoraggia, non una
prova: nessuno ha ancora ascoltato quei 120. Chi annota avverte che molti si vedono nello spettrogramma e non si sentono nel contesto [F4].

### 1.2 Che cosa si vuole togliere

| Suono | Come nasce | Durata e forma | Frequenze | Quando | Quanto si sente | A mano |
|---|---|---|---|---|---|---|
| **Distacco di labbra o lingua** | superfici bagnate che si separano [F1] | uno o più scatti; i deboli precedono i forti [F1] | misure non trovate | 80-370 ms prima della voce [F1] | piano, ma scoperto | tono di stanza al suo posto [P3] |
| **Schiocco di labbra** | labbra che si aprono con forza | circa 100 ms [P17]; il tipo bilabiale è lungo e rumoroso, come un'affricata [F13]; i singoli scatti, per chi monta, 1-5 ms [P12] | sopra 2 kHz [P12], di solito fra 4 e 8 [P13] | subito prima della frase [P17] | il più evidente: forte e lungo [P17] | ridisegno spettrale: l'automatico non basta [P2] |
| **Schiocco di lingua** | lingua da denti, alveoli o palato, con o senza risucchio | netto, come quello degli ecolocatori: circa 3 ms [F9]; dentale e laterale: lungo e rumoroso [F13]; spesso più scoppi [F2] | massimi fra 2 e 4 kHz ed energia attorno a 10 [F9] | seconda metà della pausa; 46 % accanto a un respiro, 43 % accanto a un «ehm» [F2] | varia di 40 dB nella stessa persona [F2] | dissolvenza brevissima, matita, volume [P3, P14] |
| **Crepitio di saliva** | bolle che scoppiano [P15], pellicole che si tendono e si rompono [P16] | ogni scatto si spegne in pochi millisecondi [P11], a grappoli; nessuna misura scientifica trovata | non verificato | ovunque, anche dentro le parole | piano ma fitto; la compressione lo alza [P3] | se è fitto si rifà la frase [P16] |
| **Bocca secca** | muco denso, superfici che si incollano [P14, P16] | come sopra, più fitto | come sopra | cresce con ora, tensione, caffeina [P16] | peggio con la voce bassa: il rumore resta, la voce scende [P14] | acqua, mela, rifare |
| **Rumore bagnato nelle vocali** | crepitio e distacchi mentre si parla | circa 5 ms [P17] | sporge in alto: oltre 5 kHz la voce sta 20-40 dB sotto i propri bassi [F19] | sopra il suono | solo la parte alta | si abbassa la sola parte alta; mai silenzio dentro una parola [P3] |
| **Deglutizione** | salita della laringe, passaggio, ritorno | 0,25-0,8 s; tre parti di 106, 185 e 72 ms in media [F7] | non verificato | nelle pause, anche fra due parole [F7] | piano; spesso si nota solo lo schiocco finale di lingua o labbra [F7] | tono di stanza |
| **Denti che si toccano** | urto | 23 ms in media nei sani [F16] | non verificato | non verificato | non verificato | come uno schiocco |
| **Mandibola, protesi, apparecchi, piercing** | articolazione, urti, risucchi | nessuna misura letta: non verificato | non verificato | in chi li ha, a ogni movimento | non verificato | come uno schiocco |
| **Masticare, gomma, caramella** | impasto bagnato, urti | catene lunghe (non verificato) | non verificato | anche sotto le parole | non verificato | si rifà |

Il livello degli schiocchi *rispetto alla voce dello stesso parlante* non è riportato da nessuna fonte letta: **non verificato**, da misurare noi (passo 0).

### 1.3 Che cosa non va mai toccato, e perché si confonde

| Suono | Perché somiglia | Che cosa lo distingue |
|---|---|---|
| **Rilascio di P, T, K** | uno scoppio dopo un silenzio: 7-10 ms per /p/, 11-16 per /t/, non aspirate [F10] | ciò che viene dopo. Il soffio di una consonante dura in media 44-81 ms e sta 7-13 dB sotto la voce attorno; l'inspirazione dura 290-440 ms e sta 16-29 dB sotto [F5]. A fine frase, dove dopo non viene nulla, resta solo ciò che c'era prima: vocale, poi chiusura |
| **Affricate** (*pazzo*, *ciao*) | scoppio più fruscio | il fruscio finisce nella vocale; tempi non verificati |
| **Schiocchi deboli fra due consonanti** (T seguita da K) | *sono* schiocchi, nati dalla sovrapposizione dei gesti [F2, F12] | stanno dentro la parola: è pronuncia |
| **Consonanti schioccanti** (zulu, xhosa, lingue khoisan) | identiche per natura; anche lì alcune nette, altre rumorose [F13] | la vocale che segue, e la lingua |
| **Eiettive** (georgiano, amarico, hausa; in inglese a fine frase enfatica) [F14] | scoppio secco | quasi nulla: a fine frase è il caso peggiore **[idea]** |
| **Voce che gratta** | impulsi smorzati, udibili uno per uno [F11] | ritornano, e con loro saltano i bassi |
| **Colpo di glottide, R battuta** | scatto breve | comincia o continua la voce; tempi non verificati |
| **Percussioni con la bocca, baci, «tsk» voluti** | sono gli stessi suoni | soltanto l'intenzione; a volte la serie, con «tsk» ripetuti ogni 150-440 ms [F8]. Decide chi usa il plug-in |

### 1.4 Che cosa ne segue

- L'unità è l'**evento** (uno-cinque scoppi, fino a 150 ms), non il frame né lo scatto.
- Conta ciò che si **sente**, non ciò che c'è. Va misurato fascia per fascia, contro la soglia di mascheramento.
- Il sosia più importante si riconosce dal **dopo**: quanto è forte e quanto dura il soffio che segue. Serve futuro.
- Il caso più comune, scatto più inspirazione, va insegnato con esempi veri, perché è proprio quello che somiglia a una consonante.

---

## 2. Perché il nostro non basta ancora

**Com'è fatto oggi.** Un rilevatore da 22 593 pesi risponde ogni 0,67 ms. Uno schiocco isolato e corto si ricostruisce con un modello autoregressivo; il resto va a una rete grande (0.2), che agisce solo dove il rilevatore ha un sospetto.

### 2.1 Difetti, dal più grave

**a) Nessuna bocca fra i dati. [codice]** `ML/zygote_ml/mixer.py:425-459`: due toni smorzati più rumore (40 %), tono che cala (20 %), rumore (25 %), pezzi taglienti di suoni registrati (15 %). Questi ultimi vengono da FSD50K, ma `ML/datasets/more.py:123-124`
mette `Chewing_and_mastication`, `Human_voice` e simili fra le classi vietate (riga 162). La raccolta ha 201 clip di masticazione con licenza utilizzabile (122 CC0, 79 CC BY, contate nei suoi metadati): sul disco ce ne sono due, scelte per altre etichette, e stanno fra i suoni di chi parla, cioè fra ciò che si
conserva. L'unica traccia di bocche vere sta nel piccolo rilevatore della 0.1, che pescava scatti anche da file chiamati *munching* e *chew* (`mouth.py:33`).

**b) La forma è un'altra.**

| | addestramento (`mixer.py:428-447`) | prova (`Analysis/Python/zr/defects.py:154-183`) | veri |
|---|---|---|---|
| scoppi per evento | uno; nel 40 % dei casi un altro dopo 3-30 ms, con timbro e livello indipendenti | da uno a tre, di timbro indipendente | da uno a cinque; due o più nel 65 % [F2] |
| quanto dura uno scoppio, fino a −20 dB | 0,4-5,8 ms, mediana 1,5 [conto] | 0,7-4,6 ms [conto] | non misurato; evento intero in media 40 ms [F2] |
| durata massima | 13,3 ms | 9 ms | 145 ms [F2] |
| centro | toni fra 0,7 e 10,5 kHz, mediana 2,7 [conto] | 1,2-9 kHz | 1,8-9,4 kHz, media 6,5 [F2] |
| coda di fruscio più lunga dello scoppio | no | no | nei tipi labiali, dentali, laterali [F13] |
| respiro subito dopo | solo per caso | no | circa 60 % degli inizi di frase [F1] |

I due generatori sono separati, come promesso, ma sono **la stessa idea**: un attacco solo, una caduta esponenziale. È già successo ad altri: una rete addestrata a trovare clic inseriti ad arte li trova al 99 % e, scrivono gli autori, ignora gli altri
clic presenti nella musica [F20].

**c) Quelli veri si insegnano al contrario. [codice]** `ML/zygote_ml/where.py:109-114`. Un frame che spicca di 8 dB su tutto ciò che sta fra 2,7 e 14 ms da entrambe le parti non insegna nulla (`alone`): giusto. Ma se prima c'era quiete e *dopo*, fra 2,7 e 14 ms, c'è
qualcosa entro 8 dB, il frame diventa `onset`: «non è uno schiocco», con peso **quattro**. Così è etichettato il primo scoppio di uno schiocco doppio e stretto, uno schiocco di labbra che dura, uno scatto seguito da un respiro non molto più debole. In una
scena di 4 s gli schiocchi inseriti sono in media 12; quelli naturali, se valgono i 120-160 al minuto, da 8 a 11 [conto]. Quanti ne restino dopo `quieted`, che toglie il fondo alle voci, e quanti siano doppi o con respiro non è misurato: la lezione sbagliata
può essere frequente quasi quanto quella giusta.

**d) L'etichetta guarda la fascia sbagliata. [codice]** `where.py:103-106` confronta la potenza *totale* sopra 1 kHz: sopra −2 dB è uno schiocco, sotto −14 dB è «no». Una vocale ha la sua energia in basso, e oltre 5 kHz sta 20-40 dB più giù [F19]; uno
schiocco centrato a 6,5 kHz può essere 14 dB sotto la voce nel conto totale e sporgere nettamente nella propria fascia, che è dove l'orecchio lo giudica. La rete impara a ignorare schiocchi udibili. Per la stessa ragione la classe di misura «sotto la voce»
mescola schiocchi inudibili e schiocchi evidenti.

**e) Guarda troppo poco avanti, e il tempo c'era. [codice]** Vede 83 ms, di cui 9 di futuro (`where.py:33-34`). Il soffio di una consonante dura in media 44-81 ms [F5]: con 9 ms non si può sapere se dopo arriva una vocale. In Balanced però il modulo aspetta già
la rete grande (`MouthDeClick.cpp:133`): a pari latenza, 32 ms, il rilevatore può guardare avanti 17,6 ms; in Studio, con gli 85 ms degli altri moduli, 66 [conto dalla formula di latenza, che riproduce i 23,7 e 13,7 ms dichiarati].

**f) La rete grande ha per maestro il rilevatore della 0.1. [codice]** Il suo bersaglio è la voce «pulita» dal rilevatore da 3 145 pesi (`pairs.py:35`, `mixer.py:461-471`), con cinque ore di scene e 15 minuti di scheda (`night.py:45`). Sui rumori veri
difficilmente può saperne più di lui, e quel rilevatore prendeva molti rilasci di consonante per schiocchi (`where.py:13-15`). Da sola toglie 2 dB, e un guadagno *ideale* attraverso la sua finestra si ferma a 7 (`train.py:389-391`). Il confronto già pubblicato dice quanto
aggiunge: in Live, dove non c'è, 89, 74 e 18 schiocchi su cento contro 94, 79 e 20 in Balanced ([capitolo 10](../mathematics/dsp_formulation.md)).

**g) Le regole dopo la rete escludono i casi comuni. [codice]** `MouthDeClick.cpp:115`: si ricostruisce al massimo per 10 ms (4 in Live, 10,8 in Studio con *Event Size* di fabbrica). `:587-599`: con la rete accanto solo ciò che spicca di 20 dB su quanto c'era prima, e molta più certezza se dopo
continua qualcosa. Una regola pensata per le T ferma anche lo scatto con il respiro. In più *Adaptive Detection*, accesa di fabbrica (`:519-520`), alza la soglia dove gli impulsi sono fitti: cioè nella bocca secca.

**h) Registrazioni che non ha mai sentito. [codice]** Le scene del rilevatore non passano da `limited` (`where.py:89-101`): niente telefoni né file senza acuti. Mai uno schiocco già passato da un riduttore di rumore, anche se nella catena il modulo lavora *dopo* De-Noise. E le voci VCTK
arrivano senza i silenzi iniziali (`ML/datasets/manager.py:175`, cartella *silence_trimmed*), poi tagliati ancora a 0,15 s (`prepare.py:58`): proprio il posto degli schiocchi di [F1].

**i) L'errore è contato in frame. [codice]** «74,5 % trovati con 1 frame sbagliato su mille» (`where.py:184-195`) vuol dire 90 frame sbagliati al minuto di voce, contro 1-9 schiocchi udibili al minuto. La cifra che serve è *eventi falsi al minuto*.

**l) Le prove non potevano accorgersene. [codice]** Anche i preset *Lip Smacks*, *Dry Mouth* e *Tongue Clicks* sono provati con lo stesso generatore, cambiando solo numero e livello (`Analysis/Python/presets.py:129-132`). Nessuna prova contiene uno schiocco di labbra vero o
lungo. E i due modelli di voti danno 4,47 alla voce rovinata e 4,50 alla pulita **[misurato qui]**: sono sordi a questo difetto.

**m) L'assistente quasi non lo propone. [codice]** `RepairAssistant.cpp:415` e `:579`: il modulo si spunta da circa 190 eventi al minuto pesati per la forza, si mostra da 142 [conto]. Con 5 schiocchi evidenti al minuto non succede nulla. È forse la spiegazione più banale di
«non fa niente».

### 2.2 Che cosa invece va bene

- **La ricostruzione dei campioni** nei buchi corti. Fra i metodi autoregressivi quello a singolo buco è il migliore [F29]; una sua versione batte una rete in ogni misura e all'ascolto [F30]; i modelli a diffusione eguagliano i metodi classici a 50 ms e li superano solo oltre [F31].
- **Il passo di 0,67 ms**: uno scoppio di 2-5 ms non si può mettere a fuoco con finestre da 21.
- **La grandezza non è il collo di bottiglia**: quasi quattro volte i pesi, a pari dati e a pari passi, hanno dato 2,7 punti (`where5.txt`). Più passi hanno reso un po' di più, 4,5 punti da 1 400 a circa 2 400 (`where3.txt`), ma sono punti presi su schiocchi calcolati.

### 2.3 Il sospetto principale: come confermarlo o smentirlo

All'ascolto su registrazioni vere la 0.2.1 è sembrata non fare quasi nulla. Prima di addestrare si misura, senza scheda:

| Prova | Se il sospetto è giusto | Se è sbagliato |
|---|---|---|
| Due registrazioni CC0 fatte apposta per i de-click, voce con schiocchi bagnati [D2]: ascoltare *Delta* a impostazioni di fabbrica e con sensibilità al massimo. L'autore indica gli istanti dentro il testo | in *Delta* manca la maggior parte | ci sono quasi tutti |
| Otto dialoghi del corpus HCRC [D1], circa 280 schiocchi segnati a mano: quanti ne trova il rilevatore di oggi | sotto il 50 % | sopra l'80 % |
| Controllo: i nostri schiocchi di prova tagliati a 10 kHz, come quel corpus | restano trovati | crollano anche loro: allora è la banda, non la forma |
| Cento dei 120-160 «click» al minuto delle voci pulite, ascoltati e guardati uno per uno | quasi tutti inudibili, o consonanti | quasi tutti schiocchi udibili |
| La registrazione che ha deluso, riaperta: il modulo era acceso? | sì, e non ha fatto nulla | no: l'assistente non l'aveva spuntato |

**Se il rilevatore trova oltre l'80 % degli schiocchi veri nelle pause e li abbassa di 10 dB, il sospetto è smentito**: il guaio sta dentro le parole o nell'assistente, e i dati nuovi non sono la cura.

---

## 3. Dati veri

### 3.1 Dove sono, con quale licenza

Regola: nei pesi solo CC0, CC BY, pubblico dominio, MIT, Apache, BSD.

**Utilizzabili**

| | Raccolta | Licenza, sulla sua pagina | Che cosa contiene | Banda e peso | Eventi utilizzabili, stima e base |
|---|---|---|---|---|---|
| D1 | **HCRC Map Task** | audio CC BY 4.0 (anche nel file accanto ai suoni); annotazioni 1.0: uso libero citando HCRC; annotazioni 2.2: CC BY-SA, quindi **no** | 128 dialoghi di 64 studenti di Glasgow, microfono Shure SM10A vicino alla bocca, un canale a testa | fino a 10 kHz; 3,9 GB (128 file), annotazioni 1.0: 9,9 MB | **4 512 «lip smack» segnati a mano** [F6]; che abbiano gli istanti va controllato aprendo il file |
| D2 | **Freesound** | per file | «mouth click» 238 suoni (114 CC0, 108 CC BY), «lip smack» 49 (33, 10), «tongue click» 52 CC0, «mouth noises» 523 (374, 91). Fra questi le due registrazioni di prova 861352 e 861353, CC0, 48 kHz, 10 s l'una | in gran parte 44,1-48 kHz; meno di 1 GB | 150-300 file buoni, 1 000-3 000 eventi: stima; molti risultati non c'entrano. Serve un account |
| D3 | **FSD50K**, classe masticazione | CC0 e CC BY, per clip | 201 clip utilizzabili su 256 | 44,1 kHz; circa 25 minuti | 1 000-2 500 bagnati; il resto è croccante: stima senza ascolto |
| D4 | **Le nostre voci** | pubblico dominio, CC BY, Apache, BSD | LibriVox (994 pezzi, 49,7 h, 750 lettori), AISHELL-3, TSP, VCTK (25 172 frasi, silenzi iniziali tagliati) | fino a 20 kHz | 4 al minuto [F4] su 50 ore farebbero 12 000; molti lettori puliscono i file: ne conto 4 000-10 000 |
| D5 | **ICSI Meeting Corpus** | CC BY 4.0, segnali e trascrizioni | 72 ore, 75 riunioni, microfoni vicini; un articolo dice che gli schiocchi di labbra sono trascritti [F32], un altro che le istruzioni non li nominano [F6] | 350 MB a riunione | ignoto: riserva |
| D6 | **Vaani, eventi di rumore** | CC BY 4.0, accesso con i propri dati | telefoni, 16 kHz | 17,7 GB | 1 437 «lip smack» [F27]: riserva, banda stretta |

**Per insegnare che cosa non toccare**

| | Raccolta | Licenza | Uso |
|---|---|---|---|
| D7 | **NCHLT isiZulu** | CC BY 3.0 | 56 h, 210 persone, 16 kHz, 4,4 GB: consonanti schioccanti |
| D8 | **South African Next Voices** | CC BY 4.0, più il divieto di sintesi e clonazione vocale; accesso con i propri dati | 500 h di zulu, 500 di xhosa, 252 di ndebele a **48 kHz**. Bastano 2-3 ore. La condizione in più va accettata consapevolmente |
| D9 | **Amateur Vocal Percussion** | CC BY 4.0 | 9 780 percussioni con la bocca di 28 persone, 231 MB |
| D10 | **VimSketch** | CC BY 4.0 | imitazioni di suoni con la bocca, 4,5 GB: riserva |

**Solo per giudicare, mai nei pesi**

| | Raccolta | Licenza | Perché vale |
|---|---|---|---|
| D11 | **DAPS** | CC BY-NC 4.0 | 20 persone, 4,5 ore: la registrazione in studio com'era *e* la stessa dopo che un tecnico professionista ha tolto a mano quasi tutti i rumori di bocca e i respiri. È l'unica verità umana trovata. 16,1 GB in un archivio solo |

**Scartate**: Nonspeech7k (non commerciale nel testo, CC BY nei metadati), VocalSound (share-alike), Deeply Nonverbal (NC, ND), NonVerbalSpeech-38K (NC), Santa Barbara Corpus (ND), voci sudafricane OpenSLR 32 (share-alike), Basis Click Speech (licenza propria, su richiesta), Buckeye (accordo
per laboratorio: licenza non verificata). Del corpus degli ecolocatori [F9] sono pubblici i parametri e un programma di sintesi, non le registrazioni. AMI è CC BY 4.0 ma vi sono segnati tre schiocchi in tutto [F6]. Common Voice è CC0 ma in MP3: utile al più per le eiettive del georgiano (pagina di quella lingua non verificata).

**In tutto**: fra 10 000 e 20 000 eventi veri, da oltre 900 persone (750 lettori LibriVox, 107 AISHELL-3, 64 HCRC, 110 VCTK, più Freesound). Oggi, insegnati come schiocchi: zero.

### 3.2 Come ottenere le coppie

1. **Miniera nelle pause.** Dai file *originali*, non dalla cache tagliata. Il rilevatore di oggi alla massima sensibilità e un criterio di livello propongono i candidati. In una pausa la verità è il tono della stanza: si prende da prima e da dopo.
2. **Trapianto.** Lo schiocco (la pausa meno la sua stanza, solo se spicca di almeno 20 dB) passa in un'altra voce, in un posto naturale, con un altro microfono simulato, al livello deciso dall'udibilità.
3. **Trapianti finti.** Pezzi di pausa *senza* schiocco si incollano con la stessa procedura e con l'etichetta «niente». Altrimenti la rete impara a riconoscere la cucitura, non la bocca.
4. **Pulire le voci prima.** Una rete **maestra**, che non deve lavorare in tempo reale e vede 340 ms da ogni lato, impara dalle etichette umane (D1), dai trapianti e da esempi positivi e non etichettati (la stima non negativa del rischio [F25]). Poi rilegge tutte le voci: probabilità sopra 0,9 è uno
   schiocco, sotto 0,1 è voce, in mezzo non insegna nulla. Due giri.

Perché reggono. Mascherare la piccola parte di etichette mancanti più sospette dà quasi tutto il guadagno possibile [F23]. Imparare da soli positivi e non etichettati è arrivato a 14,6 dB contro i 15,9 dell'apprendimento con le coppie, su rumore e parlato [F24]. E un rilevatore di suoni addestrato solo su scene sintetiche si
ferma a 20 punti su 100; con metà registrazioni vere, anche etichettate grossolanamente, arriva a 32 [F22].

### 3.3 Dieci minuti che nessun altro ha

Lo stesso microfono di sempre a 10-15 cm, 48 kHz, 24 bit, mono; nessun riduttore, gate, compressore o equalizzatore; picchi della voce normale attorno a −12 dBFS; cuffie chiuse a volume basso. Due tracce: sulla prima si legge, sulla seconda si mima ascoltando la prima. Prima di ogni blocco dirne il numero ad alta voce.

| Minuto | Che cosa fare | A che cosa serve |
|---|---|---|
| 0:00-0:30 | fermi, bocca chiusa, respiro dal naso | tono della stanza |
| 0:30-2:00 | **senza voce**, otto volte ciascuno, un secondo fra l'uno e l'altro: labbra che si aprono piano; schiocco di labbra; lingua che si stacca piano dal palato; «tsk»; schiocco di lato, come a un cavallo; denti che si toccano. Poi 10 s di lingua che si muove nella bocca bagnata e tre deglutizioni | un'etichetta certa per ogni tipo |
| 2:00-3:15 | **i sosia**: «pa ta ka» lento quattro volte, poi sussurrato; «stop, set, tic, bip»; «atta, acca, appa, azza, accia»; «ah! ah! ah!» a colpi di gola; una E grave e gracchiata per 5 s; «trrr»; tre baci e tre «tsk tsk» fatti apposta | ciò che deve restare |
| 3:15-4:30 | un «mmm» tenuto su una nota, tre volte 20 s (grave, media, acuta), schioccando la lingua una volta al secondo: piano, medio, forte | schiocchi veri *sopra* una voce che si può prevedere |
| 4:30-5:30 | leggere il testo A con voce normale | |
| 5:30-6:30 | riascoltare A in cuffia e **mimarlo**: labbra e lingua come prima, senza voce, trattenendo il fiato o lasciandolo uscire piano dal naso | i rumori di bocca, veri, al loro posto, anche sotto le parole |
| 6:30-7:00 | mangiare un cracker senza bere | bocca secca |
| 7:00-8:00 | leggere il testo B | |
| 8:00-9:00 | mimare B | |
| 9:00-9:45 | testo C sottovoce, vicino al microfono | il rapporto peggiore fra voce e bocca |
| 9:45-10:00 | silenzio | |

**Il mimo [idea].** La traccia mimata sommata alla lettura dà una registrazione con rumori di bocca naturali e la verità *campione per campione*, che nessuna raccolta ha. Nessuna fonte trovata lo ha fatto: potrebbe non riuscire (senza aria i distacchi potrebbero suonare più piano). Si controlla subito: nelle pause, rumori
mimati e rumori della lettura devono avere livello e numero simili. **Il «mmm»** funziona perché lo schiocco usa l'aria chiusa dalla lingua e la voce esce dal naso: due correnti indipendenti, come nelle consonanti schioccanti nasali [F13, F15].

I testi B e C servono solo a giudicare, mai ad addestrare. I testi sono in appendice. Dieci amici con la stessa scaletta varrebbero, credo, più di qualunque archivio **[idea]**.

---

## 4. Lo stato dell'arte

### 4.1 Pubblicazioni

- **Un metodo pubblicato apposta per togliere i rumori di bocca con una rete non è stato trovato.** Nel 2021 un gruppo scriveva che, a sua conoscenza, automatizzare il lavoro del tecnico su respiri e schiocchi non era stato studiato. Hanno insegnato a una rete a regolare un gate a quattro bande su 213 minuti di DAPS: all'ascolto
  mediana 0,89 contro 0,96 della versione del tecnico [F26]. Un gate basta *nelle pause*; dentro le parole non può nulla.
- **I riconoscitori generali falliscono proprio qui.** Il più recente trovato (ottobre 2026, 54 classi, una risposta ogni 40 ms, 16 kHz) ha precisione media 0,05 su «lip smack» contro 0,50 sui respiri; lo schiocco di lingua è rimasto fuori per troppo pochi esempi [F27].
- **Con esempi veri si può.** 710 persone e 15 suoni di bocca *voluti*: precisione e richiamo attorno all'88 %. Aggiungere parlato fra i negativi porta i falsi allarmi da 304 a 4,7 all'ora. Cinque esempi della persona recuperano l'84,5 % dei suoni che il modello generale mancava, e lo schiocco è quello che guadagna di più [F21].
- **Impulsi contro sfondo.** Una rete da 2,2 milioni di pesi (finestre da 46 ms) separa impulsi e sfondo meglio delle wavelet e della separazione armonico-percussiva, su scene sintetiche; gli impulsi ripetuti o sovrapposti contano come sfondo [F28].

### 4.2 Prodotti

| Prodotto | Che cosa dichiara | Limiti dichiarati o riferiti |
|---|---|---|
| iZotope RX, Mouth De-click [P1] | trova e riduce click e schiocchi di labbra; sensibilità, spostamento verso l'alto o il basso, allargamento per gli schiocchi con coda | più sensibilità rovina le esplosive; due passate possono servire, perché i click forti nascondono i deboli |
| NoiseWorks VoiceAssist [P4, P5] | modulo automatico; sensibilità e passa-alto del rilevatore, da automatizzare | nessuna cifra |
| Greenlit Mouth De-Click [P6] | rilevatore per click e labbra, riparazione sopra 2 kHz con un tetto, seconda passata dopo il riduttore di rumore | un passaggio solo può mancarne; quelli gravi a mano |
| Cleanvoice [P7] | schiocchi, saliva, lingua, tolti nel cloud | dentro una parola togliere può rovinare; i deboli possono restare |
| Descript [P8] | «con l'AI» | nessun limite dichiarato, nessuna cifra |
| Acon DeClick 3 [P9] | click, crepitio, tonfi di P e B | i rumori di bocca non sono nominati |
| accusonus ERA (cessato) [P10] | due modi, per crepitio e per schiocchi larghi | una prova: toglie i deboli, gli schiocchi forti restano udibili |
| De-Clicker di Paul L per Audacity [P11, P12] | cerca in più fasce aumenti che si spengono in pochi millisecondi | può togliere click della parola; attacchi delle consonanti un po' toccati, per ammissione dell'autore |

### 4.3 Di che cosa si lamenta chi li usa

- **Forte: spariscono le consonanti. Piano: restano i rumori.** Lo chiede un utente e lo conferma lo staff del produttore: i due suoni si somigliano, l'automatico va tenuto basso, gli schiocchi grandi si ridisegnano a mano [P2].
- I de-clicker automatici tolgono anche suoni voluti; c'era chi temeva per le consonanti finlandesi [P14].
- Un gate toglie anche il tono della stanza e si sente pompare [P13].
- Il controllo tecnico automatico degli audiolibri non vede i rumori di bocca [P6]: li sente chi ascolta.

**Dove si può vincere.** Tutti riconoscono l'evento dal suo profilo in pochi millisecondi e offrono una manopola fra due errori. Il compromesso cade solo con **contesto** (che cosa viene dopo), **esempi veri** e **riparazione della sola fascia che sporge**. Nessun prodotto letto dichiara queste tre cose insieme.

---

## 5. Il progetto

### 5.1 In una riga

**Una rete dice dove, che cosa e in quali fasce; tre calcoli riparano; si tocca solo ciò che si sente.**

Perché un rilevatore e una riparazione, e non una rete sola:

- **I dati veri possono insegnare soltanto il «dove».** Di uno schiocco naturale dentro una parola nessuno sa com'era la voce sotto: a una rete che la restituisce mancherebbe il bersaglio proprio sui casi veri. Dove sta, invece, si vede e si segna.
- **Il tempo.** Uno scoppio di 2-5 ms chiede passi sotto il millisecondo; una rete che ridisegna la voce lavora a finestre di 21 e abbassa voce e schiocco insieme.
- **La garanzia.** Dove il rilevatore tace l'uscita è l'ingresso, bit per bit.
- **La riparazione corta non è il punto debole** (2.2).

### 5.2 Ricetta dei dati

Scene di 4 s, come oggi. Le quote sono il punto di partenza **[idea]**, da cambiare solo se la prova breve lo chiede.

| Quota | Scene |
|---|---|
| 30 % | nessuno schiocco inserito; un terzo di queste con i sosia: consonanti schioccanti (D7, D8), percussioni con la bocca (D9), voce che gratta, i blocchi «sosia» di 3.3 |
| 70 % | da 0,5 a 4 eventi al secondo |

| Quota | Eventi inseriti |
|---|---|
| 45 % | veri, trapiantati (D1-D4), uno ogni tre con la sua inspirazione attaccata |
| 25 % | costruiti sulle statistiche vere: da uno a cinque scoppi (35, 40, 18, 5, 2 %), durata intera 5-145 ms con media 40, **stesso timbro** in tutto l'evento, centro 1,8-9,4 kHz, metà netti e metà con coda di fruscio, come le due famiglie di [F13] |
| 15 % | crepitio: da 5 a 40 pezzi veri brevissimi al secondo, per 0,1-1 s |
| 10 % | tracce mimate e «mmm» di 3.3; finché non ci sono, altri trapianti |
| 5 % | il generatore di oggi |

- **Dove**: 45 % nella pausa, soprattutto 50-400 ms prima della voce [F1, F2]; 15 % subito dopo una parola; 40 % dentro.
- **Quanto forte**: da −6 a +35 dB *sulla soglia di udibilità* nella fascia migliore, non sulla voce. Un quinto resta sotto: la rete deve imparare a lasciarli stare.
- **Registrazione**: 40 % in una stanza (come oggi), 30 % senza acuti sopra 8-16 kHz, 20 % ripulita dal rumore *dopo* aver messo gli schiocchi, come a valle di De-Noise, 15 % compressa. Il taglio degli acuti è obbligatorio: gli esempi veri di HCRC finiscono a 10 kHz, e senza di esso la rete imparerebbe che «senza acuti» vuol dire «schiocco».
- Per persona: chi sta in addestramento non sta nella convalida né nel giudizio.

### 5.3 Etichette

Per ogni frame di 0,67 ms e ogni fascia $b$ si conoscono il livello dello schiocco $C_b$ e quello di voce e stanza $V_b$ (dB, con lo spandimento sulle fasce vicine). La soglia di mascheramento, abbastanza semplice da girare sulla scheda:

$$ M_b(t)=\max\Bigl(\max_{t'\le t}\bigl[V_b(t')-0{,}2\,(t-t')/\text{ms}\bigr]-k,\;Q_b\Bigr) $$

con $Q_b$ la soglia nel silenzio e $k$, circa 6 dB, da tarare a orecchio (6.3) **[idea, forma semplificata]**. È lo stesso massimo con memoria che `where.py:63-64` usa già per il volume.

- $C_b>M_b+3$: «qui sporge». $C_b<M_b-6$: «no». In mezzo: niente.
- Schiocchi naturali delle voci: dalla maestra (3.2), non da una regola di livello. **La regola `onset` con peso quattro si toglie dalle pause.**
- HCRC: gli intervalli segnati a mano possono avere bordi larghi. Vale «almeno un frame qui dentro», non «tutti».

### 5.4 La rete

| | |
|---|---|
| Passo | 0,67 ms, come oggi |
| Ingressi, 23 | 12 fasce in 2,7 ms (quelle di oggi); 8 fasce sotto 4 kHz in 10,7 ms, per formanti, sonorità e chiusure; quanto ogni frame *sorprende* il modello della voce, prima e dopo aver tolto il periodo precedente; livello contro il momento più forte |
| Struttura | sette strati da 64 unità, nucleo 5, dilatazioni 1-64: vede 339 ms |
| Uscite, 19 | 12 fasce «qui lo schiocco sporge»; sei tipi: labbra, lingua, crepitio, altro rumore di bocca, scoppio di consonante, impulso della voce; una probabilità complessiva |
| Pesi | 131 923 |
| Calcolo | 198 milioni di moltiplicazioni al secondo per canale; oggi 34. Un settimo della rete di De-Noise in Live |
| Futuro | Live 5,3 ms, Balanced 17,3, Studio 64: tre reti, le stesse scene |

La *sorpresa* è il residuo del modello autoregressivo: dentro una vocale la voce si prevede e uno schiocco no, quindi lo schiocco emerge anche dove il livello di fascia non lo mostra. Né curtosi né altre statistiche di forma confrontate con una soglia: è il territorio del brevetto [P17]
([letteratura, brevetti](scientific_literature.md)).

### 5.5 Perdita

$$ L=\underbrace{\overline{\mathrm{BCE}(\hat s_e,1)}+\overline{\mathrm{BCE}(\hat s_w,0)}}_{\text{eventi, e finestre senza eventi}}+0{,}5\,L_{fasce}+0{,}5\,L_{danno}+0{,}2\,L_{tipo},\qquad \hat s_e=\tfrac1\beta\ln\overline{e^{\beta z}} $$

- $\hat s_e$ riassume i frame *udibili* di un evento: ogni evento conta uno, lungo o corto. $\hat s_w$ fa lo stesso su finestre vuote di 20 ms: si addestra ciò che si misurerà, eventi falsi al minuto.
- $L_{fasce}$: entropia incrociata per fascia, sui soli frame noti.
- $L_{danno}$: dove non c'è nulla da togliere, probabilità di intervento per decibel di voce udibile che verrebbero toccati.

### 5.6 La riparazione

| Dove | Che cosa si fa | Codice |
|---|---|---|
| **Pausa** (o respiro), qualunque durata | tono di stanza al posto dell'evento, scoppio per scoppio o in continuo; il respiro accanto resta | c'è già in De-Breath (`DeBreath.cpp:399`, `:520`) |
| **Dentro la voce, fino a 10 ms** (4 Live, 15 Studio) | ricostruzione autoregressiva **della sola parte alta**: sotto la prima fascia che sporge non si tocca un campione | motore di oggi, più una divisione a fase lineare dentro la memoria già presente: nessuna latenza in più |
| **Dentro la voce, più a lungo** | solo le fasce che sporgono, abbassate all'inviluppo fra prima e dopo | c'è già (`MouthDeClick.cpp:524-554`) |

È ciò che fa un tecnico con il ridisegno spettrale: sceglie il rettangolo che sporge e lo riempie con ciò che ha ai lati. Le regole `goesOn`, `cameBefore` e `isOver` spariscono: il loro lavoro lo fa il contesto. Restano le garanzie: mai più forte di prima, e senza eventi l'uscita è l'ingresso bit per bit.

### 5.7 I suoni nascosti sotto la voce

Ciò che non si sente **non si tocca**: ogni riparazione rischia qualcosa, e lì non c'è nulla da guadagnare. La classe di misura «sotto la voce» si abolisce; al suo posto due classi, *udibile* e *non udibile*. Uno schiocco 10 dB sotto la voce in totale ma 15 dB sopra di lei attorno a 8 kHz è udibile, e si ripara lassù.

### 5.8 Le manopole

- **Reduction**: quota della differenza che se ne va. Al massimo, fino al tono della stanza e mai sotto; a 12-18 dB una bocca resta, lontana.
- **Mouth Sensitivity** e **Click Sensitivity** diventano le soglie di due famiglie: lunghi (labbra, lingua con coda, deglutizione) e corti (scatti, crepitio). Chi vuole tenere un tipo abbassa la sua.
- **Suoni voluti**: un evento isolato, forte quasi quanto la voce e lungo oltre 60 ms è più spesso recitazione che difetto **[idea]**: di fabbrica scende di 12 dB al massimo. Ogni evento sta nel grafo dei difetti e si può escludere; per il resto c'è l'automazione.
- **Consonant Protection**: la soglia sul tipo «scoppio di consonante».
- **Adaptive Detection**: spenta di fabbrica.

### 5.9 Che cosa gira dove

| | Live | Balanced | Studio |
|---|---|---|---|
| Latenza | 13,7 ms, come oggi | 32 ms, come oggi | 85 ms, come De-Noise |
| Futuro del rilevatore | 5,3 ms | 17,3 ms | 64 ms |
| Ricostruzione dentro la voce | fino a 4 ms | 10 ms | 15 ms |
| Che cosa sa del «dopo» | se il suono continua | quanto è *forte* il soffio: fra consonante e respiro ci sono da 9 a 19 dB [F5, conto] | anche se arriva la *vocale*: dopo una consonante, in media, entro 44-81 ms [F5] |
| Dove resta il dubbio | lo scatto subito prima di una parola: si lascia | la T molto soffiata a inizio frase | la consonante rilasciata a fine frase, come negli altri due |

### 5.10 Alternative scartate

1. **Una rete grande che restituisce la voce pulita** (quella di oggi più a lungo, o generativa). Con finestre da 21 ms il guadagno ideale si ferma a 7 dB; gli schiocchi occupano meno di un centesimo del tempo e nella media non pesano; può inventare; costa otto volte tanto. Si riprende solo se l'esame lascia aperti gli sfregamenti
   lunghi *dentro* le parole (passo 8).
2. **Solo elaborazione del segnale, con regole migliori.** È ciò che fanno gli altri, e il compromesso fra consonanti e schiocchi sta scritto nei loro manuali [P1, P2].
3. **Più pesi e più minuti sugli stessi dati.** Qualche punto si prende ancora (2.2), ma su schiocchi calcolati: si imparerebbe meglio la cosa sbagliata.

---

## 6. Il giudice

### 6.1 La misura: schiocchi udibili al minuto

I modelli di voti sono sordi agli schiocchi. Esiste invece un modello pubblicato, con tutte le equazioni, che predice se un suono che cambia nel tempo si sente dentro un altro: sonorità *parziale* nel tempo (Glasberg e Moore 2005, descritto in [F17]). Sei trasformate insieme, da 64 ms per i bassi a 2 ms sopra 4 kHz, una risposta ogni
millisecondo, salita 0,045 e discesa 0,02 per millisecondo. Soglia: 0,014 sone. Su sei segnali in nove rumori: correlazione 0,94 con gli ascoltatori, errore 3 dB.

- *Segnale* = uscita meno verità. *Sfondo* = verità. Se il massimo supera la soglia, l'evento **si sente**.
- **Rimasti**: eventi udibili al minuto dove c'era uno schiocco. **Danni**: eventi udibili al minuto dove non c'era. La stessa unità per entrambi, e si legge da soli.
- Ascolto simulato a 70 dB SPL, e a 80 per chi monta in cuffia.
- La soglia pubblicata vale per suoni lunghi: quella per i click si tara con un orecchio vero (6.3), un solo numero.
- Si scrive da zero dalle equazioni, come `ear.py`; fuori linea, sul processore, non entra in nessuna perdita.

Nelle pause vere, dove la verità non c'è, lo sfondo è il tono della stanza preso ai lati.

### 6.2 L'insieme di prova, tutto vero

| Insieme | Verità | A che cosa risponde | Pubblicabile |
|---|---|---|---|
| Le due registrazioni CC0 [D2] | istanti indicati dall'autore | il primo colpo d'occhio, dentro le parole | sì |
| HCRC, 16 dialoghi tenuti da parte [D1] | circa 560 schiocchi segnati da altri [conto] | quanti se ne trovano; quante consonanti si perdono | sì |
| Testi B e C con le tracce mimate (3.3) | **esatta** | quanto resta e quanto si rovina, sotto le parole | da decidere |
| LibriVox, 25 lettori mai usati (`books.final`), un minuto l'uno | a mano: si segna sullo spettrogramma e si conferma all'ascolto | molte bocche, molte lingue | sì |
| DAPS [D11] | la mano di un tecnico | si toglie ciò che toglie lui? | no: uso interno, da decidere |
| Zulu e xhosa [D7, D8], percussioni [D9] | tutto va lasciato | danni sui sosia | sì |

Le verità si segnano guardando lo spettrogramma, non solo ascoltando: dentro una frase chi ascolta colloca male uno schiocco (esperimenti classici di Ladefoged e Broadbent, 1960: articolo non aperto, **non verificato**).

### 6.3 Dieci minuti di ascolto alla cieca

1. **Tre minuti, taratura.** 24 frammenti di 3 s, 16 con uno schiocco vero a −6, 0, +6, +12 dB dalla soglia del modello, 8 senza. Un tasto: *lo sento*, *non lo sento*. Ne escono la soglia del giudice e $k$.
2. **Sei minuti, preferenza.** 16 coppie di 6 s, ordine casuale, livello uguale, nessun nome: il nuovo contro il migliore degli altri, regolato al meglio. Domanda unica: *quale terresti?* Due coppie in più con l'originale, come controllo.

Dodici su sedici capitano per caso nel 3,8 % delle volte. `Analysis/Python/listening_kit.py` fa già quasi tutto.

### 6.4 Quali cifre direbbero «meglio di tutti»

Obiettivi scelti da noi, non misure:

| | Obiettivo |
|---|---|
| Schiocchi udibili rimasti nelle pause vere, Balanced | meno di 5 su 100 |
| Rimasti dentro le parole | meno di 40 su 100 |
| Danni udibili su voci pulite, sosia compresi | meno di uno ogni due minuti |
| Contro il migliore concorrente, **a pari danni**, sulle stesse registrazioni vere di almeno 20 persone | meno schiocchi rimasti, con l'intervallo al 95 % tutto dalla nostra parte |
| Ascolto alla cieca | almeno 12 su 16 |

Senza le ultime due righe la frase non si può scrivere. I confronti con i concorrenti restano privati.

### 6.5 Quale cifra direbbe che l'idea è sbagliata, presto e con poco

- **Prima di addestrare**: se si danno alla riparazione le posizioni *esatte* e la sola parte alta, e gli schiocchi da 0 a 10 dB sopra la voce non passano dal 20 % ad almeno il 50 %, il tetto è della matematica e nessun rilevatore lo alzerà.
- **Dopo dieci minuti di scheda** (passo 4): la rete di oggi, stessa forma e stessi pesi, solo dati ed etichette nuovi. Su schiocchi veri mai sentiti, regolata a un evento falso al minuto sulla voce delle stesse registrazioni, deve trovarne **almeno 15 su 100 in più**. Meno di 5: i dati non erano il problema, ci si ferma.

---

## 7. Il piano

**La base dei minuti.** Un passo del rilevatore di oggi, 24 scene di 4 s, due reti: 245 ms (200 passi in 49 s, `where3.txt`), circa 0,2 s dei quali per fabbricare le scene. Una rete in più da 86 145 pesi costava 70 ms (`where5.txt`): circa 10¹² moltiplicazioni utili al secondo [conto]. Da qui: 0,3 s a passo per la prova breve, 0,52 per la
maestra, 0,57 per le tre reti finali, contando 0,05 s in più per le etichette nuove. I registri possono essere stati presi con la scheda occupata da altro: margine del 30 %.

| # | Passo | Che cosa dimostra | Scheda |
|---|---|---|---|
| 0 | Le prove di 2.3, più il tetto della riparazione (6.5) | se gli schiocchi veri sono davvero diversi; se è la ricerca o la riparazione a mancare | 0 |
| 1 | Il giudice: misura, insieme di prova, taratura con l'orecchio | che cosa si sente davvero; quanti dei 120-160 sono veri | 0 |
| 2 | Riparazioni senza rete: tono di stanza, sola parte alta, soglia dell'assistente, *Adaptive* spenta; una prova del modulo *prima* di De-Noise | quanto si guadagna subito | 0 |
| 3 | Miniera (66 ore a circa 100 volte il tempo reale con 4 processi, dal registro `pairs3_mouth.txt`: 40 minuti di processore), trapianti veri e finti, etichette per fascia | una scena si guarda e si ascolta prima di addestrare | 0 |
| 4 | **Prova breve**: la rete di oggi con dati ed etichette nuovi, 2 000 passi | l'idea è giusta? (6.5) | **10 min** |
| 5 | Maestra, 336 mila pesi, due giri da 3 400 passi; rilettura delle voci dopo ogni giro | le voci diventano pulite *nelle etichette*; cento eventi controllati a mano per giro | **65 min** |
| 6 | Le tre reti finali, 9 400 passi | il risultato | **90 min** |
| 7 | Esame nel plug-in, soglie scelte su registrazioni che non danno le cifre, ascolto alla cieca | se si pubblica o no | **10 min** |
| | **Somma** | | **175 min** |
| 8 | Solo se restano sfregamenti lunghi dentro le parole: la rete grande con i dati nuovi, 14 500 passi a 248 ms | se serve ancora | 60 min |

I passi 0-3 sono lavoro di codice e di ascolto, non di scheda. La notte intera non serve: servono i passi prima.

**Che cosa si può fare senza alcun addestramento**: tutto il passo 2. È anche il modo più rapido di far *sentire* il modulo: gli eventi lunghi nelle pause oggi li abbassa soltanto la rete grande, e dove non succede nulla può darsi che l'assistente non l'abbia acceso.

**Rischi**

| Rischio | Rimedio |
|---|---|
| la maestra impara che una T è uno schiocco | etichette umane di HCRC, che hanno parole e rumori; cento casi a mano per giro |
| la rete riconosce la cucitura o la banda stretta | trapianti finti; taglio degli acuti in tutte le scene |
| poche persone fra i suoni più belli | divisione per persona; nessuna oltre il 2 % degli eventi |
| il mimo non somiglia | si scopre in un minuto di confronto (3.3); restano trapianti e «mmm» |
| si tolgono baci e «tsk» recitati | 5.8, e l'ascolto di *Delta* |
| una consonante persa in una lingua rara | sosia nei negativi, danni contati per lingua |
| brevetto sul riconoscimento degli eventi articolatori | nessuna curtosi, nessuna soglia su statistiche di forma; controllo legale prima di pubblicare affermazioni forti |

**Che cosa resterà impossibile, onestamente**

- Uno schiocco esattamente sopra lo scoppio di una consonante o dentro una S: la voce di quell'istante, in quelle fasce, non c'è.
- Sapere se un suono di bocca era voluto. Il suono è lo stesso.
- In Live, con 5 ms di futuro, separare sempre lo scatto che precede una parola dalla sua prima consonante.
- Consonanti schioccanti, eiettive e consonanti rilasciate a fine frase, senza sapere che cosa si sta dicendo: si può solo essere prudenti.
- Registrazioni in cui un limitatore o un encoder ha già reagito allo schiocco: tolto quello, resta la traccia di chi l'ha schiacciato.
- Restituire la voce vera sotto uno schiocco. Si restituisce una voce plausibile, per pochi millisecondi e nelle sole fasce alte.

**Che cosa va deciso prima di cominciare**: se scaricare HCRC e le clip di Freesound (serve un account, e il clic di una persona); se usare DAPS come solo giudice, dato che non è commerciale; se accettare la condizione in più di Next Voices o fermarsi al corpus NCHLT; quando registrare i dieci minuti.

---

## 8. Punti deboli di questo studio

1. Nulla è stato eseguito: i difetti di 2.1 sono letti nel codice, ma quanto pesi ciascuno non è misurato. In particolare **(c)** dipende da quanti degli schiocchi naturali sono doppi o seguiti da un respiro *nelle nostre* voci.
2. Le cifre migliori sulla forma vengono da **una** oratrice [F2] e quelle sugli inizi di frase da **otto** persone in laboratorio [F1].
3. Il livello degli schiocchi contro la voce non è scritto in nessuna fonte letta.
4. Il numero di eventi utilizzabili è una stima fatta senza ascoltare. Che le annotazioni di HCRC abbiano gli istanti dei rumori non è stato controllato aprendo il file, e la loro etichetta «lip smack» può comprendere schiocchi di lingua: in certi corpora le due cose stanno insieme [F2].
5. La soglia del modello dell'udito è tarata su suoni più lunghi di uno schiocco.
6. Il guadagno della riparazione per fasce è una previsione, non un risultato: per questo il tetto si misura al passo 0.
7. Il mimo è un'idea senza precedenti trovati.
8. Le quote di 5.2, le soglie di 5.3, gli obiettivi di 6.4 e le percentuali di 2.3 sono scelte nostre, non risultati.
9. Diverse pagine sono state lette attraverso un estratto automatico e non parola per parola: è indicato nelle fonti.

## 9. Da scaricare, se si va avanti

| Che cosa | Dove | Peso | Licenza | Perché |
|---|---|---|---|---|
| Due voci con schiocchi | [861353](https://freesound.org/people/qubodup/sounds/861353/), [861352](https://freesound.org/people/qubodup/sounds/861352/) | 0,7 MB | CC0 | passo 0 |
| HCRC, 8 dialoghi, poi tutti | [cartella](https://groups.inf.ed.ac.uk/maptask/signals/dialogues/) | 0,25 GB, poi 3,9 | CC BY 4.0 | passo 0, dati, giudizio |
| HCRC, annotazioni **1.0** | [archivio](https://groups.inf.ed.ac.uk/maptask/maptask-2001-6.tar.gz), [licenza](https://groups.inf.ed.ac.uk/maptask/originalxml.html) | 9,9 MB | libera, con citazione | gli istanti; non la 2.2, che è share-alike |
| FSD50K, 201 clip di masticazione | [Zenodo](https://zenodo.org/records/4060432), o lo specchio già usato | circa 0,15 GB | CC0, CC BY | suoni bagnati |
| Freesound, scelta a mano | [ricerca](https://freesound.org/search/?q=mouth+click) | meno di 1 GB | CC0, CC BY | varietà di bocche; serve un account |
| Zulu | [NCHLT](https://repo.sadilar.org/items/49959109-d0b6-4900-9292-8493d0039206/full), oppure poche ore a 48 kHz da [Next Voices](https://huggingface.co/datasets/dsfsi-anv/za-african-next-voices) | 4,4 GB, o 1-2 | CC BY 3.0; CC BY 4.0 con una condizione | i sosia |
| Percussioni con la bocca | [AVP](https://zenodo.org/records/3250230/latest) | 0,23 GB | CC BY 4.0 | i sosia |
| DAPS | [Zenodo](https://zenodo.org/records/4660670) | 16,1 GB | **NC: solo giudizio** | la mano di un tecnico; da decidere |

---

## 10. Appendice: i testi da leggere

Scritti per questo studio. Punti e virgole sono pause vere: lì la bocca si apre e si chiude.

**A.** Questa mattina il treno per Pescara parte tardi. Aspetto sul marciapiede, con un caffè tiepido in mano e la borsa piena di carte. Accanto a me un bambino batte i piedi, conta i gradini, poi si ferma. «Quando arriva?», chiede. Nessuno risponde. Più in là un uomo apre un pacchetto
di biscotti, ne prende due, richiude tutto con calma. Il vento porta odore di mare, di ferro, di pane. Guardo l'orologio, e penso che è ancora presto. A volte l'attesa è la parte migliore del viaggio: non tocca fare niente, basta stare attenti. Poi un fischio, lontano. Una porta sbatte. Tutti prendono
le valigie, tutti parlano insieme. E io, per un momento, resto fermo ad ascoltare.

**B.** Per fare un buon pane servono poche cose: acqua, farina, sale, tempo. Prima si mescola tutto piano, senza fretta. Poi si copre la ciotola con un panno, e si aspetta. Dopo un'ora l'impasto è cresciuto, è tiepido, quasi vivo. Si rovescia sul tavolo, si piega quattro volte, si lascia ancora un poco
in pace. Attenzione al forno: deve essere caldo davvero, altrimenti la crosta non canta. Quando il colore è quello giusto, si batte con le dita sul fondo. Se suona vuoto, è pronto. A questo punto viene la parte più difficile: non tagliarlo subito. Chi ha pazienza trova dentro una mollica morbida, umida,
piena di buchi. Chi non ne ha, si brucia le dita. Di solito, a casa mia, ci si brucia le dita.

**C, sottovoce.** Parla piano, che qualcuno dorme. Sotto la finestra passa un gatto, si ferma, guarda in su, poi riprende la sua strada. La luce del corridoio è accesa da ore. Sento il ticchettio di una sveglia, il respiro della casa, un'auto che si allontana. Potrei alzarmi, bere un po' d'acqua, leggere ancora
due pagine. Invece resto qui, con gli occhi aperti, e conto le cose che ho fatto oggi. Non sono tante. Ma una, forse, è venuta bene.

---

## 11. Fonti

*(e)* = letta con un estratto automatico della pagina; le altre lette nel testo.

**Fonetica e acustica**

- **F1** Scobbie, Schaeffler, Mennen 2011, *Audible aspects of speech preparation*, ICPhS XVII. [PDF](https://www.internationalphoneticassociation.org/icphs-proceedings/ICPhS2011/OnlineProceedings/RegularSession/Scobbie/Scobbie.pdf). Rumori prima della voce: quanto spesso, di che tipo, quanto prima, perché.
- **F2** Trouvain, Malisz 2016, *Inter-speech clicks in an Interspeech keynote*. [PDF](https://www.coli.uni-saarland.de/~trouvain/Trouvain_Malisz_2016.pdf). Durata, numero di scoppi, baricentro, posto nella pausa, 9,2 al minuto; schiocchi deboli fra consonanti.
- **F3** Pillion 2019, *Acoustic properties of para-phonemic sounds*, ICPhS. [PDF](https://www.internationalphoneticassociation.org/icphs-proceedings/ICPhS2019/papers/ICPhS_2709.pdf). 2 857 schiocchi in 38 persone, 82 % involontari, più pezzi di rumore per schiocco.
- **F4** Belz, Trouvain 2019, *Are «silent» pauses always silent?*, ICPhS. [PDF](https://www.internationalphoneticassociation.org/icphs-proceedings/ICPhS2019/papers/ICPhS_2793.pdf). Schiocchi al minuto; molti si vedono e non si sentono.
- **F5** Trouvain, Werner, Möbius 2020, *An acoustic analysis of inbreath noises*, Speech Prosody. [PDF](https://www.isca-archive.org/speechprosody_2020/trouvain20_speechprosody.pdf). Soffio delle consonanti contro inspirazione: durata e livello.
- **F6** Trouvain, Truong 2012, *Comparing non-verbal vocalisations in conversational speech corpora*. [PDF](https://www.coli.uni-saarland.de/~trouvain/Trouvain_Truong_2012b.pdf). 4 512 «lip smack» in HCRC, 1 182 in DiapixUK, 3 in AMI (tabella ricontrollata sommando le colonne).
- **F7** Ogden 2021, *Swallowing in conversation*, Frontiers in Communication. [Pagina](https://www.frontiersin.org/journals/communication/articles/10.3389/fcomm.2021.657190/full) *(e)*. Parti e durata della deglutizione, schiocco finale.
- **F8** Ogden 2020, *Audibly not saying something with clicks*, ROLSI. [PDF](https://eprints.whiterose.ac.uk/165376/1/RoLSI_clicks_revisions.pdf) *(ricerca nel testo)*. Che cos'è uno schiocco; serie di schiocchi a 150, 270 e 440 ms.
- **F9** Thaler e altri 2017, *Mouth-clicks used by blind expert human echolocators*, PLOS Comput. Biol. [Pagina](https://journals.plos.org/ploscompbiol/article?id=10.1371/journal.pcbi.1005670) *(e, più ricerca nel testo)*. Schiocchi di circa 3 ms, massimi a 2-4 kHz; pubblici i parametri e il codice, non i suoni.
- **F10** Poort, *Stop consonant production*, MIT. [PDF](https://dspace.mit.edu/server/api/core/bitstreams/edec85d4-ed41-42d8-83e1-9bf16c6b5b1b/content). Durata dello scoppio di /p/ e /t/ non aspirate.
- **F11** Keating, Garellek, Kreiman 2015, *Acoustic properties of different kinds of creaky voice*. [PDF](https://pages.ucsd.edu/~mgarellek/files/Keating_etal_2015_ICPhS.pdf). Impulsi smorzati, udibili uno per uno.
- **F12** Fuchs, Koenig, Winkler 2007, *Weak clicks in German?* [Riassunto](https://www.icphs2007.de/conference/Papers/1678/index.html) *(e)*.
- **F13** *Click consonant*, Wikipedia. [Pagina](https://en.wikipedia.org/wiki/Click_consonant) *(e)*. Lingue; schiocchi netti e schiocchi rumorosi; versione nasale.
- **F14** *Ejective consonant*, Wikipedia. [Pagina](https://en.wikipedia.org/wiki/Ejective_consonant) *(e)*.
- **F15** Università di Monaco, *Nama*. [Pagina](https://www.phonetik.uni-muenchen.de/studium/skripten/languagedemos/Demos/nama.html) *(e)*. Lo schiocco si combina con l'aria che esce dal naso.
- **F16** Studio coreano sulla durata dei suoni di occlusione, 1989. [Riassunto](https://koreascience.kr/article/JAKO198911919404204.page) *(e)*. 22,8 ms nei sani, 36,3 nei pazienti.

**Udito**

- **F17** Moore 2014, *Development and current status of the «Cambridge» loudness models*, Trends in Hearing. [Pagina](https://pmc.ncbi.nlm.nih.gov/articles/PMC4227665/), letta tramite Europe PMC. Equazioni, finestre, costanti; il modello del 2005 per suoni in altri suoni e la sua precisione.
- **F18** Painter, Spanias 2000, *Perceptual coding of digital audio*, Proc. IEEE. [PDF](https://www.csd.uoc.gr/~hy438/lectures/PerceptualCodingAudio.pdf). Mascheramento prima e dopo un suono. Sul «prima» la letteratura non è concorde.
- **F19** Monson e altri 2014, *The perceptual significance of high-frequency energy in the human voice*. [Pagina](https://pmc.ncbi.nlm.nih.gov/articles/PMC4059169/), letta tramite Europe PMC. Quanto stanno sotto gli acuti della voce.

**Apprendimento e riparazione**

- **F20** Wolff, Mignot, Roebel 2021, *Audio defect detection in music with deep networks*. [2202.05718](https://arxiv.org/abs/2202.05718). Una rete addestrata su clic inseriti trova quelli e ignora gli altri.
- **F21** Lea e altri 2022, *Nonverbal sound detection for disordered speech*. [2202.07750](https://arxiv.org/abs/2202.07750). Negativi di parlato; cinque esempi della persona.
- **F22** Turpault, Serizel 2020, *Training sound event detection on a heterogeneous dataset*. [2007.03931](https://arxiv.org/abs/2007.03931). Solo sintetico contro sintetico più vero (tabella 1).
- **F23** Fonseca e altri 2020, *Addressing missing labels in large-scale sound event recognition*. [2005.00878](https://arxiv.org/abs/2005.00878) *(e, riassunto)*.
- **F24** Ito, Sugiyama 2023, *Audio signal enhancement with learning from positive and unlabelled data*. [2210.15143](https://arxiv.org/abs/2210.15143).
- **F25** Kiryo e altri 2017, *Positive-unlabeled learning with non-negative risk estimator*. [1703.00593](https://arxiv.org/abs/1703.00593) *(e, riassunto)*.
- **F26** Martínez Ramírez e altri 2021, *Differentiable signal processing with black-box audio effects*. [2105.04752](https://arxiv.org/abs/2105.04752). Gate regolato da una rete su DAPS; prova d'ascolto.
- **F27** *Speech event detector* 2026. [2610.14232](https://arxiv.org/abs/2610.14232) *(e)*. Eventi per raccolta, precisione per classe, licenze.
- **F28** *IS³, generic impulsive-stationary sound separation* 2025. [2509.02622](https://arxiv.org/abs/2509.02622) *(e)*.
- **F29** Mokrý, Rajmic, interpolazione autoregressiva a singolo buco. [2403.04433](https://arxiv.org/abs/2403.04433) *(e, riassunto)*.
- **F30** *Janssen 2.0*. [2409.06392](https://arxiv.org/abs/2409.06392) *(e, riassunto)*.
- **F31** Moliner, Välimäki, *Diffusion-based audio inpainting*. [2305.15266](https://arxiv.org/abs/2305.15266) *(e, riassunto)*.
- **F32** Knox, Mirghafori 2007, *Automatic laughter detection using neural networks*. [PDF](https://www.isca-archive.org/interspeech_2007/knox07_interspeech.pdf). Le trascrizioni ICSI segnano anche gli schiocchi di labbra.

**Raccolte**

- **D1** HCRC Map Task: [pagina e licenza](https://groups.inf.ed.ac.uk/maptask/maptasknxt.html), [annotazioni 1.0](https://groups.inf.ed.ac.uk/maptask/originalxml.html), [descrizione](https://groups.inf.ed.ac.uk/maptask/maptask-description.html), [elenco dei suoni](https://groups.inf.ed.ac.uk/maptask/signals/dialogues/) (pesi sommati dall'elenco).
- **D2** Freesound: [861353](https://freesound.org/people/qubodup/sounds/861353/), [861352](https://freesound.org/people/qubodup/sounds/861352/); ricerche [mouth click](https://freesound.org/search/?q=mouth+click), [lip smack](https://freesound.org/search/?q=lip+smack), [mouth noises](https://freesound.org/search/?q=mouth+noises) *(e)*. Conteggi del 28 dicembre 2026.
- **D3** FSD50K: [Zenodo 4060432](https://zenodo.org/records/4060432) *(e)*; classi e licenze contate nei metadati già sul disco.
- **D4** LibriVox: [pubblico dominio](https://librivox.org/pages/public-domain/) *(e)*; per le altre voci il [registro](../datasets/dataset_registry.md).
- **D5** ICSI: [licenza](https://groups.inf.ed.ac.uk/ami/icsi/license.shtml), [pagina](https://groups.inf.ed.ac.uk/ami/icsi/), [scaricamento](https://groups.inf.ed.ac.uk/ami/icsi/download/) *(e)*. AMI: [licenza](https://groups.inf.ed.ac.uk/ami/corpus/license.shtml) *(e)*.
- **D6** Vaani: [eventi di rumore](https://huggingface.co/datasets/ARTPARK-IISc/Vaani-Noise-Event-Dataset), [articolo](https://arxiv.org/abs/2603.28714) *(e)*.
- **D7** NCHLT isiZulu: [SADiLaR](https://repo.sadilar.org/items/49959109-d0b6-4900-9292-8493d0039206/full) *(e)*.
- **D8** South African Next Voices: [Hugging Face](https://huggingface.co/datasets/dsfsi-anv/za-african-next-voices), [articolo](https://arxiv.org/abs/2512.02201), [Zenodo](https://zenodo.org/records/17776289) *(e)*.
- **D9** Amateur Vocal Percussion: [Zenodo](https://zenodo.org/records/3250230/latest) *(e)*. **D10** VimSketch: [Zenodo](https://zenodo.org/records/2596911) *(e)*.
- **D11** DAPS: [Zenodo](https://zenodo.org/records/4660670) *(e)*, [descrizione delle versioni](https://huggingface.co/datasets/corvj/daps/blob/main/README.md).
- Scartate: [Nonspeech7k](https://zenodo.org/records/6967442), [Deeply Nonverbal](https://www.openslr.org/99/), [OpenSLR 32](https://www.openslr.org/32/), [Santa Barbara Corpus](https://linguistics.ucsb.edu/research/santa-barbara-corpus-spoken-american-english), [Basis Click Speech](https://huggingface.co/datasets/basis-ai/basis-click-speech) *(e)*.

**Prodotti e pratica**

- **P1** iZotope, [manuale di RX 12, Mouth De-click](https://docs.izotope.com/rx12/en/mouth-de-click.html) *(e)*. Comandi, avviso sulle esplosive, consiglio delle due passate.
- **P2** Forum del produttore, [limiti di Mouth De-click](https://community.native-instruments.com/discussion/48879/rx11-advanceds-mouth-de-click-capability-limit), con risposta dello staff. Consonanti contro schiocchi; gli schiocchi grandi a mano.
- **P3** Guide indipendenti: [togliere gli schiocchi](https://soundforgepro.com/remove-mouth-clicks-from-audio/), [impostazioni](https://soundforgepro.com/izotope-rx-mouth-de-click/) *(e)*. Che cosa si fa in pausa e che cosa dentro una parola; la compressione alza gli schiocchi.
- **P4** Sound On Sound, [NoiseWorks VoiceAssist](https://www.soundonsound.com/news/noiseworks-audio-add-mouth-de-click-voiceassist) *(e)*: comandi. **P5** Production Expert, [lo stesso, in uso](https://www.production-expert.com/production-expert-1/how-to-remove-mouth-clicks-from-dialogue-with-noiseworks-voiceassist) *(e)*: come si regola.
- **P6** Greenlit Audio, [guida](https://greenlitaudio.com/blog/how-to-remove-mouth-clicks-from-audiobook-narration) *(e)*: come dichiara di lavorare, limiti, controllo tecnico sordo ai rumori di bocca. **P7** Cleanvoice, [rumori di bocca](https://cleanvoice.ai/th/mouth-sounds/) *(e)*: tipi e limiti dichiarati. **P8** Descript, [pagina](https://www.descript.com/tools/remove-mouth-clicks-from-audio) *(e)*: solo affermazioni. **P9** Acon Digital, [Restoration Suite](https://acondigital.com/products/restoration-suite/) *(e)*: non nomina i rumori di bocca.
- **P10** accusonus ERA, recensioni: [ProVideo Coalition](https://www.provideocoalition.com/review-accusonus-era-mouth-de-clicker-plugin/), [Sonic Boom Bap](https://sonicboombap.com/accusonus-mouth-de-clicker-review) *(e)*. I due modi; i rumori deboli se ne vanno, gli schiocchi forti restano.
- **P11** Forum di Audacity, [il De-Clicker spiegato dall'autore](https://forum.audacityteam.org/t/updated-de-clicker-and-new-de-esser-for-speech/34283) *(e)*: come cerca, che cosa tocca delle consonanti. **P12** [Discussione del 2023](https://forum.audacityteam.org/t/mouth-noise-and-mouth-clicks/82036) *(e)*: scatti di 1-5 ms sopra 2 kHz; può togliere click della parola.
- **P13** Forum Adobe, [schiocchi di labbra](https://community.adobe.com/t5/audition/how-to-elimate-quot-lip-smacking-mouth-noises-quot/td-p/3737332?page=1) *(e)*: fra 4 e 8 kHz, il gate pompa. **P14** FilmSound, [montatori del dialogo](http://www.filmsound.org/QA/mouthclicks_remove.htm) *(e)*: correzioni a mano, voce bassa, muco denso, de-click automatici sconsigliati sul parlato.
- **P15** Alitu, [con una logopedista](https://alitu.com/creator/how-to-remove-mouth-noises-in-audio/) *(e)*: bolle di saliva; nessuno strumento li prende tutti. **P16** VoiceEditSuite, [cause](https://voiceeditsuite.com/blog/fix-mouth-clicks-plosives-sibilance/) *(e)*: pellicole che si rompono, secchezza, quando conviene rifare.
- **P17** Brevetto [US 12682911 B2](https://patents.google.com/patent/US12682911B2/en) *(e, solo la prima parte della descrizione)*: usato qui per le durate che riporta, non per il metodo.

**Cercato e non verificato**: livello degli schiocchi contro la voce; misure scientifiche del crepitio di saliva; suoni di protesi, apparecchi e mandibola; Ladefoged e Broadbent 1960; Gold, French, Harrison 2013 e Wright 2011 (citati solo attraverso [F2]); licenza di Buckeye; pagina di Common Voice in georgiano; discussioni
di Gearspace (accesso negato); requisiti di ACX per gli audiolibri (la pagina ufficiale non si è aperta).
