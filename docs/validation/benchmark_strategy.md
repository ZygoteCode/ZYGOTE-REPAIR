# Strategia di misura

## Principi

1. **Riferimento noto.** Ogni prova parte da un segnale pulito a cui si aggiunge un difetto registrato nei parametri
   (`zr/defects.py`, `zr/scenes.py`). Così l'errore si misura, non si stima.
2. **Due domande per modulo.** Quanto scende il difetto? Quanto cambia un segnale che il difetto non ce l'ha? La seconda conta
   quanto la prima.
3. **Materiale separato.** Voci, stanze e rumori usati per tarare non compaiono nelle cifre finali.

| Uso | Voci | Stanze | Rumori e respiri |
|---|---|---|---|
| taratura | VCTK | MOTUS, sintetiche | 90 % delle raccolte (divisione per nome del file) |
| cifre finali | PTDB-TUG, VocalSet | ACE | 10 % mai usato |

   **Il riferimento deve essere pulito davvero (dal 24 dicembre 2026).** Molte registrazioni "pulite" portano un rimbombo di studio o di strada sotto i 47 Hz, spesso solo 20 dB sotto la voce. Come parte del riferimento, contava come danno a
   chi lo toglieva: con un rumore 38 dB sotto la voce una rete che lo leva risultava 12 dB peggiore di una che lo lascia, mentre è 2,7 dB migliore. Le voci perdono perciò tutto sotto 30 Hz, niente da 60 Hz in su, senza sfasamento
   (`zr/material.py`, come nell'addestramento). Le cifre della 0.1 nei documenti precedenti erano prese con il rimbombo nel riferimento.

4. **Nessuna metrica è giudice da sola.** PESQ e ESTOI sono nati per la telefonia e la voce, non per il canto né per
   l'ascolto in cuffia. Le decisioni finali passano dall'ascolto ([listening_tests.md](listening_tests.md)).
5. **Si annota anche ciò che non è servito.**

## Misure per modulo

| Modulo | Il difetto scende | Il segnale resta |
|---|---|---|
| De-Noise | SI-SDR, PESQ, ESTOI a 5/15/25 dB; livello nelle pause | danno ai bin forti della voce |
| De-Reverb | SI-SDR, PESQ, ESTOI contro diretto + primi 50 ms; livello dove domina la coda | voce asciutta |
| De-Click, De-Crackle | energia d'errore negli eventi, richiamo | falsi allarmi e fedeltà su voce e canto puliti |
| Mouth De-Click | energia d'errore negli eventi, dentro e fuori dalla voce | cambio su voce pulita, consonanti |
| De-Hum | riga e armoniche contro il vero ronzio | falsi allarmi su parlato e canto |
| De-Plosive | errore sotto 300 Hz negli eventi | identità bit per bit altrove |
| De-Ess | eccesso di banda alta nelle sibilanti forti | corpo della voce nelle stesse sibilanti, voce normale |
| De-Breath | livello dei respiri | consonanti dentro le parole abbassate |
| De-Clip | SDR sui soli campioni tagliati | identità bit per bit senza clipping |
| De-Wind | SI-SDR a −5/5/15 dB, livello nelle pause | voce pulita, linea di basso |
| De-Bleed | SDR, livello nelle pause | side-chain attiva senza rientro |

**Combinazioni.** Rumore + riverbero, rumore + sibilanti, rumore + respiro, click + bocca, clip + click, vento + plosive,
rientro + riverbero, rientro + rumore, catena completa. Una combinazione non deve essere peggiore del modulo singolo.

**Script.** `Analysis/Python/modules.py` (ogni modulo da solo), `combinations.py` (difetti insieme), `assistant.py` (assistente),
`presets.py` (preset). Stessi semi, stesse registrazioni: chi ha i dati ottiene le stesse cifre.

**Tetti teorici.** Prima di tarare un modulo si calcola quanto farebbe un metodo che conosce la verità: potenza del vento
nota, coda nota, percorso noto. Dice se il limite è nella stima o nel metodo. Esempio: De-Bleed con 8 prese poteva al massimo
−5…−9 dB, da cui la scelta di 24.

## Come si sceglie una rete (dalla 0.3, completato nella 0.4)

**Il voto.** Media di NISQA 2.0 e UTMOS, due modelli che hanno imparato da prove d'ascolto. Confrontano versioni; non addestrano niente e non stanno nel plug-in. Fra due registrazioni una differenza conta da 0,1 punti in su.

**La voce che si sentiva.** La voce persa in media dice poco: una voce coperta dal difetto se ne va con lui, qualunque cosa si faccia. Conta quella che in quel punto e in quella banda si sentiva. Pezzi di 64 ms per 25 bande, risposta proiettata sulla voce vera; un pezzo conta da quando la voce è forte quanto il difetto, per intero
da 6 dB sopra (la stessa pesatura del vincolo nell'[addestramento](../machine_learning/training_strategy.md)):

- *voce che si sentiva, persa*: quanti dB le mancano in media;
- *sparita*: la quota di quei pezzi a cui mancano più di 6 dB. È quella che si sente come un buco.

**La regola**, scritta prima di vedere le cifre: entra la rete, o la miscela di pesi, con il voto migliore fra quelle che non tolgono più voce di quella che si sentiva (0,05 dB di margine), lasciano le parole altrettanto comprensibili (ESTOI, 0,002) e sono migliori in più registrazioni di quante ne peggiorano. Le eccezioni si dicono, con il motivo.

**Due esami.** Il primo sceglie. Il secondo, fatto dopo e usato una volta sola, ha altre voci, altri rumori, altro vento, altri posti nelle stanze: dice se la scelta vale anche dove non è stata fatta.

**Riprese tagliate.** Le registrazioni di prova cominciano con la voce e non si fermano mai. Le tracce no. Ogni modulo che impara qualcosa dalla registrazione si prova quindi anche con otto secondi di silenzio davanti, con il dither di una traccia muta, tagliata a metà, dietro un gate, e dopo un minuto del solo difetto.

**Persone vere.** Schiocchi e respiri si misurano su registrazioni in cui li ha segnati a mano qualcun altro (HCRC Map Task Corpus), con parlanti che non hanno addestrato niente. Un difetto calcolato dice se il calcolo torna, non se il modulo serve.

## Taratura automatica

`zr/optimise.py` tara insieme tutte le costanti di un modulo con CMA-ES su scene di taratura. L'obiettivo è scritto prima di
partire e punisce il danno alla voce e il caso peggiore, non solo la media. Il risultato è una proposta: vale solo se conferma
il guadagno sul materiale mai visto.

## Confronto con altri prodotti

- Stessi file, frequenza, canali e livello; ogni prodotto in un unico host offline (`Tools/BenchHost`).
- Ritardo riportato verificato con la correlazione: non sempre è esatto, e la differenza si dichiara.
- Ogni prodotto provato a più intensità e giudicato **alla sua migliore**, scelta con la stessa metrica.
- Due passate per i prodotti che si adattano; conta la seconda.
- Si misura anche il danno su voce pulita con le stesse impostazioni.
- I risultati con nomi restano locali finché l'autore del progetto non decide di pubblicarli.

## Costo e latenza

Tempo di processore del thread (non orologio), singolo core, a 48 kHz stereo, per ogni qualità. Latenza misurata su un impulso
e confrontata con quella riportata all'host.

## Stabilità

Blocchi da 1 a 8192 campioni e variabili, 44,1-192 kHz, mono, stereo, mono verso stereo, side-chain presente e assente,
cambi di parametro a caso, reset, bypass, ingressi non finiti, silenzio, sessioni danneggiate. Atteso: uscita finita, nessuna
allocazione, latenza esatta.
