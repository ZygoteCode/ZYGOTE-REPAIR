# Dove l'intelligenza artificiale alza davvero la qualità

Studio, 27 dicembre 2026. **Niente di ciò che segue è implementato**: qui si decide che cosa abbia senso. Domanda: oltre alle reti che puliscono, dove una rete piccola, che ascolta una registrazione
breve o segue il suono in tempo reale accanto al DSP, migliora ciò che si sente? E dove sarebbe solo decorazione?

Segni: **[misurato qui]** su REPAIR, oggi; **[letto]** nella fonte indicata; **[idea]** nostra, senza prova.

## In breve

| | Dove | Che cosa si sentirebbe | Prova che regge | Peso | Giudizio |
|---|---|---|---|---|---|
| 1 | **Regolatore di forza**: quanto può togliere ogni modulo, tratto per tratto | niente voce mangiata sui passaggi facili, niente fondo su quelli difficili | ascoltatori (Fraunhofer 2020-21), e nostre misure | 0,1-1 M di pesi, una risposta ogni 1-4 s | **sì, per primo** |
| 2 | **Soglie cercate al computer**, fuori dal plug-in, contro la voce vera | taratura migliore di quella a mano | ascoltatori (Giacobello 2014) | zero nel plug-in | **sì** (lo si fa già per i preset) |
| 3 | **Diritto di veto** su click, rumori di bocca, esplosive | meno consonanti e chiusure glottidali "riparate" | indiretta | 20-100 mila pesi | **sì, dopo una prova** |
| 4 | **Risate, tosse, grida, note tenute** riconosciute come voce | niente risate cancellate | da noi il difetto è piccolo (2-3 % perso) | zero se sta nell'addestramento | **già nei dati**; un rilevatore non serve |
| 5 | **Rete che guida un filtro classico** (pettine sull'altezza nei bassi) | bassi più puliti sotto la voce | ascoltatori, su altri sistemi | 5-300 mila | da provare |
| 6 | **Misuratore dei difetti** per l'assistente (rumore, stanza, banda, codec) | nulla da solo: serve al punto 1 | errori misurati, non ascolto | 50-300 mila | dopo il punto 1 |
| 7 | **Adattarsi al file** (rumore, stanza, voce di chi parla) | poco | mezzo decibel; peggio se il campione è sbagliato | piccolo | per ultimo |

## 1. Il regolatore di forza

**Che cosa.** Una rete che sente l'ingresso *e* l'uscita di un modulo per qualche secondo e dice l'attenuazione massima che la voce sopporta. Non toglie niente: decide quanto il modulo può spingere.

**Perché proprio questo.**

- [misurato qui] La stessa legge sui guadagni piccoli (docs/mathematics/dsp_formulation.md, 12.3) alza il voto stimato con il **rumore** (da 3,34 a 3,57 su 5) e lo abbassa con il **vento** forte (da 3,89 a 3,69), dove il
  difetto rimasto sotto le parole non viene coperto e le pause mute si notano. Un numero solo per tutto è sbagliato in partenza.
- [letto] Due reti da 1,26 e 0,96 milioni di pesi hanno scelto da 3 a 26 dB a seconda del brano, con un voto stabile di 4,0 ± 0,58; spingere 12 dB oltre la proposta lo faceva scendere da 3,7 a 2,5
  ([2107.10562](https://arxiv.org/abs/2107.10562), [2107.10151](https://arxiv.org/abs/2107.10151)).
- [letto] Chi ascolta dà 2,30 a una voce troppo ripulita e 3,02 alla registrazione rumorosa lasciata com'era ([2608.07781](https://arxiv.org/abs/2608.07781)).
- [letto] Tutti gli assistenti in commercio esaminati ascoltano una volta, propongono, e basta. Nessuno, nei documenti che si sono potuti leggere, controlla il proprio risultato. Il nostro lo fa già (*prima* e *dopo*): il
  regolatore è il passo che manca.

**Come si insegna.** Senza votanti: per ogni scena si fa lavorare il *nostro* modulo a sei-otto forze, si conosce la voce vera, si tiene la forza più alta che non la rovina oltre una soglia. Le registrazioni già buone hanno come
risposta "non toccare".

**Limite dichiarato.** Vale solo per gli errori dei moduli su cui ha imparato: quella da 0,96 milioni non seguiva più gli ascoltatori su materiale diverso. Va rifatta ogni volta che cambia una rete.

**Regole.** Propone, non applica: l'utente approva, come adesso (regola 20). In tempo reale si muove piano, in un secondo o più, mai frame per frame: i salti fra suono trattato e no sono ciò di cui si lamentano gli utenti di Adobe v2.

**Prova che lo promuove o lo boccia.** Ascolto alla cieca a −6, 0, +6, +12 dB dalla sua proposta, contro la forza fissa migliore, a pari rumore tolto; i file puliti restano identici.

## 2. Soglie e preset cercati fuori

[letto] Un algoritmo genetico sui parametri di una catena classica ha guadagnato 0,36 punti POLQA sulla taratura a mano, e tutti e 18 gli ascoltatori l'hanno preferita
([Giacobello 2014](https://giacobello.github.io/files/giacobello14hscma.pdf)). REPAIR fa già così per i 395 preset e per molte costanti. Che cosa cambiare: il giudice. Fino alla 0.2 era il PESQ, e il PESQ ci ha ingannati (vedi in fondo).
Il giudice nuovo conta *velo* e *buchi* contro la voce vera.

**Da non fare mai**: cercare le impostazioni sul file dell'utente con un voto *previsto*. I punteggi salgono, chi ascolta non sente niente ([2609.39028](https://arxiv.org/abs/2609.39028)).

## 3. Il veto sui candidati

Il DSP trova un click, una rete piccola guarda 20-50 ms attorno e può solo dire "no, è voce".

- [misurato qui] De-Click faceva 61 riparazioni al minuto su voci da studio senza click. Una regola sola, più un evento è lungo più deve spiccare, le porta a circa 5 senza perdere click veri. Una rete parte quindi da un residuo
  già piccolo: ha senso solo se batte la regola.
- [letto] Gli esempi negativi contano più della grandezza: con 30 ore di parlato fra i negativi i falsi allarmi di un rilevatore di suoni di bocca sono scesi da 304 a 4,7 all'ora ([2202.07750](https://arxiv.org/abs/2202.07750)).

## 4. Risate, tosse, grida

[misurato qui] Su 32 risate, colpi di tosse e sospiri registrati bene De-Noise della 0.2.1 perde il 2,2 % delle parti forti, le reti di prova della 0.3 fra 2,8 e 3,1. (Una prima misura diceva 30-40 %: era sbagliata. Fra le clip di prova c'erano bocconi di mela e rimbombi, che è giusto togliere.) [letto] È la lamentela più ripetuta
contro Adobe v2, Descript e Krisp.

Un rilevatore di risate non serve: quelli pubblicati ne mancano circa il 40 %. Il posto giusto è l'addestramento, e lì già ci sono: sono voce, fanno parte del bersaglio, e perderle costa.

## 5. Una rete che guida un filtro classico

[letto] Un pettine sull'altezza della voce con la forza decisa da una rete vale +0,12 punti all'ascolto ([PercepNet](https://arxiv.org/abs/2008.04259)); una rete da 0,86 milioni dentro un declipper sparso circa +2 dB
([2202.08028](https://arxiv.org/abs/2202.08028)).

[misurato qui] Lo stesso principio nei nostri bassi: sedici coefficienti complessi liberi per bin non si imparano (0,1 dB in 1200 passi), 64 guadagni su righe da 11,7 Hz con il filtro calcolato in forma chiusa sì. **La rete dica quanto, la
matematica dica come.**

Con un solo microfono, invece, una rete dentro la predizione lineare di De-Reverb non rende (letto: nessun guadagno fuori linea).

## 6. Il misuratore dei difetti

Fattibile e leggero: 2 541 pesi stimano il tempo di riverbero meglio del vincitore della gara ACE; una rete stima il rapporto segnale/rumore con 2,3 dB d'errore contro gli 8,4 di una regola
([2210.13248](https://arxiv.org/abs/2210.13248)). Per ronzio e clipping il DSP basta e avanza. Da solo non si sente: serve a scegliere moduli e forza, cioè al punto 1. E deve battere un rivale semplice e forte: *misura poche cose e
prendi il preset più vicino*.

## 7. Imparare dal file

- La voce di chi parla: con il solo rumore non aiuta quasi niente, e il parlante perde più voce. Utile solo dove va tolta *un'altra* voce: De-Bleed.
- Un secondo di rumore da solo: +0,5 dB ([2501.10525](https://arxiv.org/abs/2501.10525)); con un campione sbagliato peggio di niente.
- Ritoccare i pesi sul file: +1,5 dB in simulazione. Rischio: la rete impara dai propri errori, e una risata tolta resta tolta.

## Solo decorazione

Un voto di qualità sullo schermo da una rete senza riferimento (d'accordo con chi ascolta nel 31-53 % dei confronti); comandi a parole; "suona come questo riferimento"; reti per riconoscere ronzio e tagli netti; passaggi bruschi fra
trattato e no.

## Che cosa ci ha insegnato questa giornata

Prima di aggiungere intelligenza conveniva controllare a chi si dava retta. Le nostre tabelle dicevano "primi in PESQ in ogni prova"; chi ha ascoltato gli esempi ha sentito fondo rimasto e voce intaccata, e aveva ragione:

| Causa | Come si vedeva | Dove |
|---|---|---|
| il primo secondo non entrava nelle tabelle | De-Hum restava fermo due secondi | DSP |
| le voci "pulite" dell'addestramento hanno il fondo a −42 dB | le nostre pause restavano a −40, quelle dei rivali a −50 | dati |
| il bersaglio di De-Reverb teneva 50 ms di stanza | voto stimato 2,59 contro 2,46 della stanza intera: imparato alla perfezione non bastava | dati |
| PESQ ed ESTOI dentro la perdita | noi primi nel PESQ, i rivali preferiti dai giudici addestrati sui voti | perdita |
| ogni hertz contava uguale | tre quarti del peso sopra i 6 kHz, meno di un cinquantesimo sotto i 400 Hz | perdita |
| "Reduction" al massimo lasciava sempre un −40 dB | un velo garantito per costruzione | motore |

I giudici automatici (NISQA, UTMOS) qui servono per confrontare versioni, non decidono e non entrano in nessuna perdita: chi ha addestrato una rete su di loro ha alzato tutti i punteggi senza che gli ascoltatori notassero
niente ([2612.16096](https://arxiv.org/abs/2612.16096)). **L'ultima parola è dell'orecchio.**

## Proposta

1. Nella 0.3: punti 2 e 4, perché stanno nell'addestramento che si rifà comunque.
2. Subito dopo, con le reti nuove ferme: una prova del punto 1 su De-Noise e De-Wind, i due casi in cui oggi serve una forza diversa. Costo stimato: qualche ora di rendering sul processore e pochi minuti di scheda. Se all'ascolto
   non batte la forza fissa migliore, si butta.
3. Punto 3 solo se restano falsi allarmi che danno fastidio. Punti 5, 6 e 7 dopo.

Brevetti da far leggere prima di copiare una catena altrui: Dolby, US 12,682,911 (click di bocca) e US 12,597,432 (ronzio), entrambi del 2026, e la domanda US 2024/0290341 (risate ed enhancement). Qui nessuna di quelle catene è stata seguita.
