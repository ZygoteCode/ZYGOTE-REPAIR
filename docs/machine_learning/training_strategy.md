# Addestramento delle reti (Z-ML Lab)

Ambiente separato dal plug-in: `ML/`, Python 3.11, PyTorch con CUDA. Niente di quella cartella finisce nel VST3 tranne i pesi esportati. Dati, copie di lavoro e stati intermedi restano fuori dal repository.

## Quando una rete entra nel plug-in

1. esportata e verificata ([onnx_pipeline](onnx_pipeline.md));
2. misurata nel motore C++, dopo che ha girato per un po', su voci e rumori mai visti;
3. migliore del DSP, da sola o accanto a esso, senza rovinare le voci pulite;
4. senza perdere più voce della rete precedente in nessuna delle situazioni di `stress.py`;
5. altrimenti resta fuori, e la modalità corrispondente non compare come consigliata.

# Le reti della 0.4

La struttura e la perdita restano quelle della 0.3. Cambia **che cosa le reti hanno sentito**, dove la 0.3 era rimasta più lontana dalla voce pulita nei voti stimati: stanze difficili 2,83 su 3,96, rientri 3,47 su 4,07, raffiche vere 3,25 su 4,12.

## Che cosa mancava, e come lo si è saputo senza addestrare niente

| Compito | Causa trovata | Rimedio |
|---|---|---|
| De-Reverb | le stanze misurate erano estratte risposta per risposta: 156 su 370 da una scala e da un corridoio, 8 da bagni e cucine | si estrae la stanza, poi la risposta; 66 stanze invece di 36; una scena su due invece di una su tre |
| De-Wind | 84 minuti di vento registrato, saputi a memoria | 4,4 ore, quasi tutte da telefoni portati all'aperto; sette scene su dieci invece di cinque |
| De-Bleed | la rete non aveva mai visto ciò che lascia un filtro, né sentito la side-chain | coppie fatte dal motore vero, due guide in ingresso ([dsp_formulation 8](../mathematics/dsp_formulation.md)) |
| De-Noise, De-Wind | il limite sulla voce persa era un numero che nessuna rete può tenere (sotto) | limiti che si possono tenere |
| tutte | nessuna voce che urla, nessuna canzone | 1,8 ore di urla e growl, 3,2 ore di canzoni senza la base |

**Dove la notte della 0.3 è andata sprecata.** Errore di convalida (senza il critico e senza il prezzo della voce) all'inizio, nel punto migliore e alla fine:

| Rete, 28 dicembre 2026 | inizio | migliore | fine |
|---|---|---|---|
| De-Reverb Balanced, 60 min | 0,564 | 0,508, ultimo minuto | 0,508 |
| De-Reverb Live, 25 min | 0,606 | 0,510, min 24 | 0,511 |
| De-Noise Balanced, 60 min | 1,939 | 1,912, min 40 | **2,017** |
| De-Noise Studio, 40 min | 2,021 | 1,913, min 24 | **1,992** |
| De-Wind Balanced, 30 min | 0,852 | 0,827, min 4 | **0,848** |
| De-Wind Studio, 60 min | 0,817 | 0,795, min 32 | **0,804** |
| De-Wind Live, 30 min | 1,117 | 1,039, min 16 | **1,067** |

De-Reverb è l'unico compito in cui il limite sulla voce persa non è mai stato raggiunto, e l'unico che ha imparato fino alla fine. Negli altri il limite era ciò che perdeva la rete della 0.2.1 (o l'80 %), senza un decimo in più: sopra i 2,5 kHz di De-Wind lo 0,22 % dei posti, dove 0,12 e 0,29 sono due misure della stessa cosa; per le risate un numero che dipende da poche clip (la stessa rete: 2,9 % su un
insieme di scene, 1,1 % su un altro). Il prezzo saliva a 8, a 14, a 20 per quel decimo di punto, il critico tirava dall'altra parte, e tutto il resto pagava. Ora il limite è ciò che perde la rete da battere, più un margine: nelle prove e per De-Wind in Balanced mezzo punto per le parole e due per le risate, poi 0,3 e uno. Per le risate nessuna delle quattro regioni vale meno di 1,2 volte la loro media, e il loro prezzo si ferma a 3 (`train.py`, `fair`).
Quindi De-Noise **non era arrivato in fondo**, come diceva lo [studio](../research/verso_la_0.4.0.md): era tenuto fermo.

**Quanto vale una notte.** La prova breve di De-Reverb da cui partì la 0.3 (10 minuti) e la rete dopo altri 60, sulle stesse registrazioni: 3,32 → 3,43 in 24 stanze, 2,73 → 2,84 in 24 difficili, 2,64 → 2,83 nelle nove mai sentite da nessuna rete. Dieci minuti dalla rete della 0.3 perdono 0,04 di voto anche se l'errore scende: ciò che il critico aveva pulito va ripreso, e quello entra solo a
metà del tempo. Una prova breve dice se una rete impara, non quanto suonerà bene.

**De-Reverb non impara a memoria.** Errore sulle scene già viste 0,45 / 0,41, su scene nuove 0,45 / 0,32, su voci e stanze di validazione 0,36: altre ore dello stesso materiale non servono, tempo e stanze diverse sì.

**Provato a tavolino e lasciato: la stanza stimata dalla rete.** Con la propria risposta la rete può stimare il percorso della stanza e toglierlo (Wang et al. 2021). Su un file intero 2,80 → 2,90 voti; in tempo reale 3,00 → 2,95, e con la voce *vera* al posto della risposta non più di 3,04. Il tetto è troppo basso per un altro filtro per bin.

**Il corpo della voce c'è.** Livello di lungo periodo della voce che resta, per bande, dopo De-Noise e De-Bleed: entro 0,5 dB da 100 Hz a 9,5 kHz. Dopo De-Wind manca qualcosa solo sotto i 200 Hz (−2,4 dB). Dopo De-Reverb 1–3 dB: è la stanza che se ne va, e *Keep Level* la restituisce come volume.

**Urla e canto sopravvivono già a De-Noise**: 27 cantanti mai sentiti, rumore 12 dB sotto, in *Balanced* si perdono fra 0,6 e 1,7 dB secondo la banda, in *Studio* fra 0,2 e 0,9.

## Le prove brevi

| Prova del 29 dicembre 2026 | Minuti | Voto su 24 scene (0.3: 3,472) | Voce persa (0.3: 1,03 dB) | 18 chitarre vere (0.3: 3,169) |
|---|---|---|---|---|
| De-Bleed, il microfono come seconda versione da cui prendere | 9 | 3,334 | 0,22 | 3,016 |
| lo stesso, con la side-chain come guida | 8 | 3,334 | 0,25 | 3,014 |
| la rete della 0.2.1 dietro il solo filtro, senza addestrare | 0 | 3,470 | 0,58 | 3,290 |
| **due guide, il microfono non entra nell'uscita** | 8 | **3,450** | **0,50** | **3,259** |

La terza riga insegna più delle altre: bastava guardarla prima. Le prime due prove non servivano.

Quando il filtro dietro la side-chain non impara più dai silenzi e non si fida di sé troppo presto ([dsp_formulation 8](../mathematics/dsp_formulation.md)) la stessa rete, senza altri minuti, prende 3,491 (0.3: 3,472) con mezza voce persa in meno.

| Prova del 29 dicembre 2026 | Minuti | Telefoni all'aperto (24) | Raffiche (24) | Vento registrato e calcolato (24) |
|---|---|---|---|---|
| 0.3 | | 2,522 | 3,245 | 3,988 |
| De-Wind, dati nuovi, limite della 0.3 | 8 | 2,726 | 3,162 | 3,882 |
| **De-Wind, lo stesso con limiti che si possono tenere** | 8 | **2,811** | 3,228 | 3,989 |

Con i limiti nuovi la rete li usa tutti: perde 0,2–0,5 dB di voce più della 0.3 dove il vento era già tolto. Nella notte il limite è quindi ciò che perde la rete *della 0.3*, non quella della 0.2.

Nei primi quindici minuti della notte il prezzo degli acuti oscillava ancora fra 1 e 8, un giro ogni otto minuti, e con lui la convalida del 3 %: la rete risponde dopo qualche centinaio di passi, il regolatore si muoveva più in fretta. Smorzato (0,06 invece di 0,15 ogni venti passi) e ripreso dallo stesso punto. Negli ultimi dieci minuti il prezzo è salito di nuovo da 2 a 8 per un decimo di punto, quando il passo di apprendimento era ormai così piccolo che la rete non poteva più rispondere: tornava solo il velo (convalida 1,109 al minuto 34, 1,137 alla fine). Dalla seconda rete in poi il prezzo si muove quanto la rete.

De-Reverb, 9 minuti con le stanze nuove: errore di convalida 0,552 → 0,544, voto 3,03 → 2,99 su 72 registrazioni. *Keep Level* non sposta il voto (3,032 senza, 3,030 con).

**Un minuto di solo rumore prima della voce** costa a De-Noise 1,2 dB di errore nella media e 5 in una ripresa su sei; otto minuti di parlato davanti niente. Le scene di addestramento non erano mai così: ora una su otto fa aspettare la voce fino a sette secondi, e una su cinque comincia dietro qualcosa di molto più basso.

## Il piano

`python -m zygote_ml.night balanced4 live4 studio4`: otto reti, 450 minuti. `noise4` aggiunge De-Noise in tutte e tre le qualità: 110 minuti.

| | Balanced | Live | Studio | Somma |
|---|---|---|---|---|
| De-Reverb | 110 | 60 | 70 | 240 |
| De-Wind | 45 | 45 | 45 | 135 |
| De-Bleed | 45 | 30 | quella di Balanced | 75 |
| De-Noise | 40 | 30 | 40 | 110 |

## Metà vecchia, metà nuova

Una rete che riparte dai pesi di un'altra finisce nella stessa valle, e la retta fra le due ci resta dentro ([Wortsman et al. 2022](https://arxiv.org/abs/2109.01903), *Robust fine-tuning of zero-shot models*). Alla fine della notte una rete ha imparato il nuovo e ha ceduto un poco di ciò che la vecchia sapeva; ciò che sanno tutte e due sta in mezzo, e gli errori che
fa una sola delle due lì si dimezzano. `python -m zygote_ml.between vecchia nuova quota` mescola i pesi: resta una rete sola, con lo stesso carico. Registrazioni mai sentite, dentro il motore vero (`voce che si sentiva`: dB persi dove la voce stava sopra il difetto):

| De-Wind, Balanced, 72 registrazioni | voto | meglio, peggio della 0.3 | voce che si sentiva, persa | ESTOI | PESQ |
|---|---|---|---|---|---|
| 0.3 | 3,252 | | 0,22 dB | 0,853 | 2,25 |
| 30 % della nuova | 3,380 | 23, 0 | 0,26 dB | 0,864 | 2,33 |
| **50 %** | **3,431** | **28, 1** | **0,28 dB** | **0,867** | **2,36** |
| 70 % | 3,445 | 30, 1 | 0,31 dB | 0,868 | 2,37 |
| 100 % | 3,446 | 31, 2 | 0,36 dB | 0,866 | 2,37 |

| De-Reverb, Balanced, 96 registrazioni | voto | meglio, peggio della 0.3 | voce che si sentiva, persa | ESTOI | PESQ |
|---|---|---|---|---|---|
| 0.3 | 2,950 | | 0,90 dB | 0,858 | 2,61 |
| **50 %** | **2,994** | **28, 4** | **0,84 dB** | **0,864** | **2,66** |
| 100 % | 2,972 | 26, 16 | 0,84 dB | 0,863 | 2,65 |

**La regola con cui si sceglie** è stata scritta prima di vedere questi numeri: fra le quote 50, 70, 85 e 100 % entra quella con il voto migliore, purché non tolga più voce di quella che si sentiva (0,05 dB di margine), lasci le parole altrettanto comprensibili (ESTOI, 0,002) e PESQ altrettanto alto (0,02), e sia migliore in più registrazioni di
quante ne peggiora. De-Wind in Balanced non passa da solo: al 50 % toglie 0,07 dB più della 0.3. Guardato insieme per insieme: 0,02 e 0,03 dove la 0.3 toglieva già il vento, 0,17 sui telefoni all'aperto, dove la 0.3 lasciava quasi tutto il vento (−8 dB; ora −14) e con esso la voce. Le parole si capiscono di più in tutti e tre. Entra al 50 %, la più prudente
delle quattro. La quota è stata scelta sulle stesse registrazioni delle tabelle: con quattro candidate su decine di registrazioni il vantaggio di chi sceglie è piccolo, ma c'è.

## Che cosa è uscito

Undici reti in 560 minuti, dalle 20:55 del 29 alle 06:54 del 30 dicembre 2026. Tutte dentro il motore, ognuna contro la rete che aveva la 0.3, su registrazioni che nessuna delle due ha mai sentito:

| Rete | minuti | registrazioni | quota presa | voto 0.3 → 0.4 | meglio, peggio | voce che si sentiva, persa | ESTOI | PESQ |
|---|---|---|---|---|---|---|---|---|
| De-Bleed *Live* | 30 | 24 | 100 % | 3,02 → **3,21** | 18, 2 | 0,60 → 0,30 dB | 0,881 → 0,908 | 2,32 → 2,48 |
| De-Bleed *Balanced* | 45 | 24 | 100 % | 3,47 → **3,64** | 15, 2 | 0,38 → 0,13 dB | 0,938 → 0,958 | 3,03 → 3,20 |
| De-Wind *Live* | 45 | 72 | 50 % (a mano) | 2,83 → **2,96** | 36, 17 | 0,53 → 0,64 dB | 0,810 → 0,822 | 2,18 → 2,02 |
| De-Wind *Balanced* | 45 | 72 | 50 % (a mano) | 3,25 → **3,43** | 28, 1 | 0,21 → 0,28 dB | 0,853 → 0,867 | 2,25 → 2,36 |
| De-Wind *Studio* | 45 | 72 | 85 % | 3,40 → **3,54** | 28, 8 | 0,26 → 0,21 dB | 0,866 → 0,877 | 2,35 → 2,42 |
| De-Reverb *Live* | 60 | 96 | 85 % | 2,44 → **2,53** | 40, 7 | 1,20 → 1,13 dB | 0,796 → 0,804 | 2,15 → 2,22 |
| De-Reverb *Balanced* | 110 | 96 | 50 % | 2,95 → **2,99** | 28, 4 | 0,90 → 0,84 dB | 0,858 → 0,863 | 2,61 → 2,66 |
| De-Reverb *Studio* | 70 | 96 | 70 % | 3,06 → **3,11** | 29, 7 | 0,82 → 0,73 dB | 0,864 → 0,872 | 2,65 → 2,70 |
| De-Noise *Live* | 30 | 48 | 30 % (a mano) | 3,42 → **3,42** | 3, 6 | 0,96 → 0,82 dB | 0,894 → 0,897 | 2,34 → 2,35 |
| De-Noise *Balanced* | 40 | 48 | 30 % | 3,66 → **3,67** | 4, 3 | 0,45 → 0,43 dB | 0,921 → 0,922 | 2,73 → 2,72 |
| De-Noise *Studio* | 40 | 48 | 30 % | 3,74 → **3,74** | 2, 1 | 0,32 → 0,29 dB | 0,924 → 0,927 | 2,77 → 2,78 |

**Dove i dati erano nuovi c'è guadagno, dove erano gli stessi no.** De-Bleed ha imparato da canzoni e chitarre vere e sente due cose in più; De-Wind da vento registrato con i telefoni; De-Reverb da quarantatré stanze in più. De-Noise ha ripassato ciò che sapeva: stesso voto, un poco meno voce persa. Altri minuti con gli stessi dati e la stessa
grandezza non serviranno.

**Tre scelte a mano**, con il motivo scritto nel file della scelta:

- *De-Wind, Balanced* (50 %): 0,07 dB di voce in più invece dei 0,05 permessi. Detto sopra.
- *De-Wind, Live* (50 %): nessuna quota passa la regola. La rete della 0.3, che era quella della 0.2, lasciava metà del vento nelle registrazioni dei telefoni (−5,6 dB; ora −10,4). Voto +0,13 (intervallo al 95 % da +0,05 a +0,21), parole più comprensibili; ma 0,11 dB di voce in più e PESQ −0,16. Un limite a 30 o 24 dB alla riduzione restituisce
  PESQ e non la voce, e lascia sentire il vento.
- *De-Noise, Live* (30 %): il voto è lo stesso (−0,001, da −0,03 a +0,03) e la regola lo vuole non più basso; ma si perde il 15 % di voce in meno, in 92 registrazioni su 100.

**Rientri veri.** Diciotto cantanti accanto alla propria chitarra (LM-SSD, solo per giudicare), il pick-up nella side-chain: voto 2,48 com'erano, 3,17 con la 0.3, **3,37** con la 0.4; in Live 2,93 → **3,12**. Meglio di com'era in 18 riprese su 18 (Live 17). Con la 0.3 qui valeva di più fare a meno della side-chain (3,33); ora non più.

**Senza side-chain De-Bleed tiene la rete della 0.2.** Quella nuova sente la side-chain e ciò che il filtro ha tolto; tre scene di addestramento su dieci non avevano né l'una né l'altro, e l'esame della scelta non le guardava. Le ha guardate la misura dei preset: *Guitar Behind Voice* da 3,11 a 2,60. Allora
88 registrazioni (24 con un'altra voce, 16 ciascuna con batteria, band, chitarra, cassa), solo il microfono, dalla rete vecchia alla nuova: voto 3,36 → 3,32, ESTOI 0,882 → 0,867, PESQ 2,42 → 2,14; in Live 2,75 → 2,65, con la batteria 3,15 → 2,75 (peggio in 16 casi su 16). Con la side-chain, sulle stesse scene, la nuova vince quasi
ovunque (batteria 3,96 → 4,19, cassa 3,80 → 3,89, chitarra 3,89 → 3,90, band 3,96 → 3,92) e perde un terzo della voce di prima. Ognuna lavora dove è migliore: *Neural* usa quella della 0.2, *Reference + Neural* la nuova. Lezione: una rete si esamina in ogni modo in cui il plug-in la usa.

**Che cosa non è servito**, provato sulle stesse registrazioni:

- un po' di De-Noise dentro De-Wind, e il contrario (le due reti hanno la stessa antenata): al 15 % niente, dal 30 % in su peggio;
- tre reti invece di due per De-Reverb (2,983 contro 2,994);
- la media fra le due ultime reti di De-Clip (3,961 contro 3,958), che stanotte non si è addestrato.

### Il secondo esame

Chi sceglie fra cinque candidate su un esame ne esce un po' più bravo di quanto è. Perciò 24 registrazioni nuove per modulo, fatte dopo la scelta e usate una volta sola: altre voci, altri rumori, altri tratti di vento (quello dei telefoni compreso), altri punti delle stanze, tutti fuori da ogni addestramento.

| 24 registrazioni nuove ciascuno | com'è | 0.3 → 0.4 *Live* | *Balanced* | *Studio* | meglio, peggio | voce pulita |
|---|---|---|---|---|---|---|
| De-Noise | 2,51 | 3,23 → **3,24** | 3,47 → **3,46** | 3,53 → **3,53** | 1/0, 1/2, 0/2 | 3,88 |
| De-Wind | 2,18 | 2,33 → **2,57** | 2,64 → **2,99** | 2,88 → **3,27** | 17/6, 17/0, 20/1 | 4,09 |
| De-Reverb | 2,06 | 2,23 → **2,35** | 2,83 → **2,86** | 2,91 → **2,95** | 16/2, 5/1, 7/2 | 3,52 |
| De-Bleed | 2,23 | 2,87 → **3,10** | 3,37 → **3,57** | 3,37 → **3,57** | 15/2, 14/2, 14/2 | 3,98 |

I guadagni restano quelli del primo esame, e De-Noise resta fermo. *Meglio, peggio*: registrazioni che cambiano di più di un decimo di voto, nell'ordine Live, Balanced, Studio.

# Le reti della 0.3

La struttura resta quella della 0.2: cambia **che cosa si chiede alle reti**. Le tabelle della 0.2 dicevano "primi in PESQ"; chi ha ascoltato ha sentito un fondo sotto le parole e la voce intaccata. Aveva ragione chi ascoltava.

## Il giudice

Due modelli di voti umani pubblicati, NISQA 2.0 (qualità, rumore, salti, colore, da 1 a 5) e UTMOS, su 24 registrazioni per difetto. Servono a confrontare versioni; non entrano in nessuna perdita e nulla di loro sta nel plug-in. L'ultima parola è dell'ascolto.

Che cosa spiega i voti? Quattro sistemi sulle stesse 48 registrazioni di rumore e vento, differenze entro la stessa registrazione (correlazione di rango):

| Misura | qualità | rumore | salti | colore |
|---|---|---|---|---|
| **velo**: livello in più della voce vera, contato fino a 60 dB sotto | **−0,58** | −0,74 | −0,31 | −0,38 |
| **tremolio**: sussulti del livello di ogni banda che la voce vera non ha | **−0,59** | −0,55 | −0,39 | −0,45 |
| rapporto segnale/errore | 0,29 | 0,22 | 0,22 | 0,19 |
| buchi: livello in meno della voce vera | 0,06 | 0,16 | −0,05 | 0,03 |

Il tremolio conta anche a parità di velo (−0,33). Quanta voce manca, da solo, i voti non lo vedono: resta nella perdita perché chi restaura una voce non la può perdere, non perché alzi un voto.

## Cause trovate, e rimedi

| Causa | Misura | Rimedio |
|---|---|---|
| le voci "pulite" hanno il loro fondo (studio −42 dB, lettori −48) | le reti lasciavano le pause a −39 dB, i rivali a −50 | `Mixer.quieted`: il fondo esce dal bersaglio, la voce cambia di 0,01-0,07 dB |
| il bersaglio di De-Reverb teneva 50 ms di stanza | voto 2,59, la stanza intera 2,46, la voce asciutta 4,30 | la stanza del bersaglio muore di 60 dB in 50 ms: voto 4,18 |
| ogni hertz contava uguale | tre quarti del peso sopra 6 kHz, meno di un cinquantesimo sotto 400 Hz | pesi per bande dell'orecchio (Glasberg e Moore 1990), un quinto uniforme |
| PESQ ed ESTOI nella perdita | chi ascolta preferisce la rete senza PESQ, 60 a 40 e 84 a 16 ([2609.35054](https://arxiv.org/abs/2609.35054)) | PESQ via, ESTOI a 0,15 |
| nel vento il rumore attorno faceva parte del bersaglio | pause a −30 dB; la rete del rumore, sullo stesso vento, a −47 | tutto ciò che non è voce se ne va; la rete del vento nasce da quella del rumore |
| De-Clip conosceva solo piatti intatti | nessun effetto dopo un passa-alto a 80 Hz | curve, catene e encoder veri; ogni campione può cambiare, ma solo se la rete dice che qualcosa è stato piegato |
| la prima prova di quella rete rovinava il rumore forte mai tagliato | fino a +13 dB di cambiamento | rumore, stanze, strumenti e file codificati mai tagliati fra le scene; voci pulite di nuovo identiche bit per bit |
| ogni somma di perdite contratta voce contro rumore | in Live la voce persa saliva da 3,5 a 5,1 dB, nel vento i bassi della voce da −1,7 a −4,0 | la voce diventa una condizione, non una voce del conto: vedi *Vincolo* |
| i toni fermi (bobine, monitor, alimentatori, rete elettrica) quasi non ci sono nelle raccolte | passavano intatti attraverso ogni prova | `Mixer.whistles`: da uno a tre toni fermi, o la rete elettrica con 32 armoniche, in un ottavo dei rumori |
| a Z-BreathNet nessuno aveva detto che la f, la s o la h con cui comincia una parola non sono respiri: nelle etichette erano "non si sa" | l'8 % di quegli inizi preso per respiro, il 20 % nel primo secondo | ciò che lega la stanza a una vocale in meno di 140 ms è una consonante, con peso triplo: 1,9 % e 3,8 %, e più respiri trovati di prima |
| Z-WhereNet sentiva 30 ms: non poteva sapere che uno scoppio segue la chiusura di una T | 65 schiocchi trovati su 100 | un quinto strato, 83 ms, nessuna latenza in più: 70 su 100 a pari errori |
| Z-BreathNet non aveva mai sentito l'inizio di una registrazione | il primo respiro restava a una regola | 4 secondi che cominciano con un respiro (`breath.py first`), con la memoria piena del primo frame come nel plug-in |

## Perdita

$$ L = 0{,}4\,L_{bande}+L_{spettro}+L_{componenti}+0{,}5\,V+0{,}8\,B+0{,}8\,T+0{,}15\,L_{chiarezza}+0{,}08\,L_{errore} $$

Con $\ell(x)$ il livello di una banda in bel, limitato in basso a un pavimento contato dal momento più forte della voce (6 bel per il velo, 4,5 per i buchi, 5,5 per il tremolio), $y$ la risposta e $s$ la voce:

$$ V=\overline{\max(0,\ell(y)-\ell(s))},\qquad B=\overline{\max(0,\ell(s)-\ell(y))},\qquad T=\overline{\left|\Delta_t\ell(y)-\Delta_t\ell(s)\right|} . $$

**Componenti** (Xu et al. 2021). Il filtro è lineare: si applica alla sola voce e al solo difetto, e si giudicano separatamente. Confrontando la somma, il rumore rimasto può passare per voce mancante. Dove entrano due versioni della registrazione (De-Reverb, De-Clip) non esiste una scomposizione, e questa parte manca.

**Vincolo sulla voce che si sentiva [originale nella forma].** I pesi fissi di una somma dicono "tanta voce per tanto rumore", e ogni rete trovava un altro compromesso. Ora la voce non si contratta. In quattro regioni $r$ (sotto 400 Hz, 1 kHz, 2,5 kHz, sopra) si misura quanta se ne perde: la risposta $Y$ proiettata sulla voce $S$, a
bande e a pezzi $k$ di 64 ms, dove la voce è entro 25 dB dalla sua banda più forte:

$$ P_r=-\frac{\sum_kw_k\log_{10}\left(|\langle Y,S\rangle_k|/\|S\|_k^2\right)}{\sum_kw_k},\qquad w_k=\mathrm{clamp}\!\left(\frac{10\log_{10}\left(\|S\|_k^2/\|X-S\|_k^2\right)}{6\text{ dB}},\,0,\,1\right) . $$

Il peso $w_k$ è la correzione decisiva: un pezzo conta da 0 dB sopra il difetto in su, e per intero da 6 dB. La voce già coperta se ne va con il difetto qualunque cosa faccia un filtro, e finché contava anche lei il vincolo combatteva contro la pulizia. Un errore vero, una risata o un sussurro presi per rumore, nella media invece spariva.
Prova: 12 situazioni difficili, voce che stava 6 dB o più sopra il rumore e che è calata di più di 6 dB. La misura senza peso metteva le tre reti in un altro ordine, quella nuova nello stesso.

| | 0.2.1 | prova senza vincolo | prova vincolata |
|---|---|---|---|
| parti udibili perse | 5,5 % | 7,1 % | **3,9 %** |
| $P$ con il peso, media delle regioni | 1,00 dB | 1,32 dB | **0,71 dB** |

**Risate, tosse e sospiri hanno un limite proprio.** In una media sola una rete li può comprare: la prova sul vento perdeva meno parole della 0.2.1 (0,57 dB contro 0,61 sotto 400 Hz) e tre volte più risate (6,7 contro 2,2), e il conto tornava. Le scene sanno dove qualcuno ride o tossisce, quindi i limiti sono otto: quattro regioni per
le parole e quattro per il resto.

$P_r$ ha una pendenza ovunque si perda qualcosa, quindi è ciò che entra nella perdita. A giudicare è invece la **quota** $Q_r$ dei pezzi udibili calati di più di 6 dB: un pezzo non può essere più che perso, e una sola risata sparita del tutto non pesa quanto cento parole. Con $P_r$ anche come giudice, poche scene sfortunate a fine
corsa hanno portato il prezzo da 14 a 200, e la rete ha smesso di pulire. La nuova rete non può superare $\bar Q_r$, una quota decisa nel piano di ciò che perde quella della 0.2.1 sulle stesse scene. Il prezzo $\lambda_r$, fra 0,2 e 20, sale finché la supera e scende, più piano, quando c'è margine (ascesa duale: Platt e
Barr 1988). Da solo arriva tardi: quando a metà strada entrava il critico, il limite restava superato fino alla fine (nel vento, 14 % invece di 10). Perciò accanto alla memoria c'è una spinta immediata, su ciò che si perde di troppo negli ultimi quaranta pezzi (un regolatore proporzionale e integrale: Stooke, Achiam, Abbeel 2020):

$$ L\leftarrow L+\sum_r\lambda_r\Bigl(1+2\,\mathrm{clamp}\bigl(Q_r^{40}/\bar Q_r-1,0,1\bigr)\Bigr)P_r,\qquad \lambda_r\leftarrow\lambda_r\,e^{\,0{,}15\,\mathrm{clamp}(Q_r^{200}/\bar Q_r-1,\,-0{,}5,\,1)} . $$

**Voci mai sentite.** Lo stesso limite si controlla a ogni verifica anche sulle 32 scene tenute da parte, contro la rete vecchia sulle stesse scene. Dopo l'ingresso del critico resta la versione migliore fra quelle che lo rispettano, non l'ultima. Sul vento ha scoperto un difetto dei dati: le risate venivano da 832 clip brevi (1,3 ore),
imparate a memoria. La raccolta grande era esclusa perché alcune persone soffiano nel microfono; misurate una per una (`pops`), 87 su 214 non lo fanno: 3,1 ore in più. Risate perse da voci mai sentite, sotto 400 Hz: 0.2.1 5,5 %, senza quelle persone 6,5 %, con loro **3,6 %**; parole 2,6, 2,0 e **1,4 %**.
De-Clip in Live, che prima non c'era, non può perdere più voce di quanta ne manca già in ciò che riceve. De-Noise deve perderne un quinto di meno della 0.2.1.

**Critico.** Una perdita che confronta con l'unica voce vera premia la media di tutte le voci possibili, e la media è più debole di ognuna. Nell'ultima parte dell'addestramento una seconda rete impara a distinguere le risposte dalle voci vere (tre spettri, uno per passo, coppie dallo stesso istante) e la sua quota è fissata
dove le perdite si incontrano, sul suono finito. Non entra nel plug-in.

## Prove brevi

Ogni prova: 1200 passi dai pesi della 0.2, 5-14 minuti. Voti su 24 voci naturali della parte di convalida.

| Rumore | qualità | rumore | pause | voce persa |
|---|---|---|---|---|
| voce pulita | 4,27 | 4,29 | | |
| 0.2 | 3,34 | 3,30 | −35 dB | 3,0 dB |
| 0.2 con la legge di chiusura | 3,57 | 3,96 | −42 | 3,3 |
| perdita nuova, componenti a 0,3 | 3,44 | 3,67 | −45 | 3,4 |
| perdita nuova, componenti a 1 | 3,69 | 3,86 | −48 | 4,5 |
| la stessa con il critico | 3,68 | 3,95 | −48 | 3,5 |
| **e con il tremolio nella perdita** | **3,69** | **3,95** | **−48** | **3,4** |

Sul vento il tremolio è ciò che ancora manca: a pari difetto rimasto (−57 dB) e a pari voce persa, il miglior sistema fuori linea ha sussulti più piccoli del 25-30 %, soprattutto fra 100 e 400 Hz (1,28 dB da un frame all'altro contro 1,78). In 1200 passi la perdita non lo cambia: è incertezza della stima,
e la curano più addestramento e, in Studio, 64 ms di futuro.

In Balanced non hanno reso un filtro più lungo con coefficienti liberi per i bassi (0,1 dB, tolto) e i guadagni su righe da 11,7 Hz (0,2 dB, nessun voto): con due soli frame futuri quel che manca nei bassi non è risoluzione. In Studio, con dodici, guadagni ideali su una finestra di 85 ms sotto 800 Hz alzavano invece il voto da 3,96 a 4,17 nel
rumore e da 3,10 a 3,47 nel vento: le righe ([12.4](../mathematics/dsp_formulation.md)) stanno quindi solo nelle reti di Studio.

Le reti di prova dentro il plug-in, in Balanced (32 ms, sul processore), su 24 registrazioni per difetto che non hanno scelto nulla:

| | rumore, qualità | vento, qualità |
|---|---|---|
| voce pulita | 4,24 | 4,37 |
| 0.2.1 | 3,75 | 3,55 |
| prova della 0.3 | **4,24** | **3,71** |

Il vento resta il punto debole.

## Prove con il vincolo

Pezzi mai provati prima, dai pesi della 0.2 (De-Reverb e De-Clip da una prova precedente). Dentro il plug-in, sul processore, 24 registrazioni per difetto che non hanno scelto nulla; *persa*: quanta voce manca.

| | minuti | qualità | persa | 0.2.1 | voce pulita |
|---|---|---|---|---|---|
| De-Noise, Balanced, senza vincolo | 14 | **4,24** | 1,59 dB | 3,75, 1,61 dB | 4,24 |
| De-Noise, Balanced, primo vincolo: contava anche la voce già coperta | 13 | 4,04 | **1,11 dB** | 3,75, 1,61 dB | 4,24 |
| **De-Noise, Balanced, vincolo sulla voce che si sentiva, 80 % della 0.2.1** | 9 | **4,19** | **1,47 dB** | 3,75, 1,61 dB | 4,24 |
| De-Noise, Live, vincolata | 8 | 3,80 | 1,83 dB | 3,56, 2,12 dB | 4,24 |
| De-Wind, Studio, righe dei bassi, primo vincolo | 12 | 3,90 | 3,18 dB | 3,55, 2,81 dB | 4,37 |
| De-Wind, Balanced, senza vincolo | 14 | 3,71 | 4,26 dB | 3,55, 2,81 dB | 4,37 |
| De-Wind, Balanced, vincolo sulla voce che si sentiva | 9 | 3,68 | 2,97 dB | 3,55, 2,81 dB | 4,37 |
| De-Wind, Balanced, con i limiti per le risate e i dati nuovi | 33 | 3,53 | 3,22 dB | 3,55, 2,81 dB | 4,37 |
| De-Clip, Live (prima non c'era una rete) | 6 | 4,09 | 0,36 dB | 3,98, 0,37 dB | 4,24 |
| De-Reverb, Balanced, vincolata (otto voci in stanze misurate) | 16 | 3,33 | 2,08 dB | 3,18, 1,12 dB | 4,49 |

- **Il voto più alto non bastava.** La prova senza vincolo sembrava la migliore: votata come la voce pulita, voce persa quanto la 0.2.1. Ma nelle situazioni di `stress.py` ne perdeva di più quasi ovunque: canto 4,6 % invece di 3,6, sussurro 7,3 invece di 5,6, risate e tosse 68 invece di 53. Il primo vincolo le proteggeva tutte e
  lasciava rumore che si poteva togliere. Quello nuovo, che conta solo la voce che si sentiva, tiene insieme le due cose: pause a −47,8 dB (0.2.1 −38,6), e della voce udibile perde meno della 0.2.1 (5,0 % contro 5,5).
- **Sul vento, in Balanced, il voto non sale più.** Ciò che resta del vento cala molto (voto per il rumore da 3,06 a 4,09, pause da −30 a −42 dB) e la voce udibile è pari alla 0.2.1 in 11 situazioni su 12, ma la qualità complessiva resta quella: con due soli frame futuri i bassi di una voce sotto il vento sono una stima. In
  Studio, con dodici, la prova è a 3,90: lì vanno i minuti.
- **De-Reverb ha un tetto, e non è 4,49.** Risposte ideali, calcolate conoscendo la voce asciutta, dietro la predizione del DSP: guadagni perfetti per ogni bin 3,8-4,0, per ogni banda 3,1. La prova da 16 minuti è a 3,33 con un errore di −6,4 dB, i guadagni perfetti arrivano a −7,3. Resta da guadagnare qualche decimo di voto; oltre
  servirebbero le fasi esatte sotto 6 kHz (4,43), cioè una rete che la voce la inventa. Non è ciò che questo plug-in deve fare.
- **De-Clip dopo una catena** era il caso in cui la 0.2 non faceva nulla. Otto voci tagliate a 6, 9 e 12 dB, qualità:

| | com'era | 0.2.1 | prova, Balanced | prova, Live | voce pulita |
|---|---|---|---|---|---|
| taglio netto, intatto | 2,57 | 4,26 | 4,51 | 4,49 | 4,56 |
| taglio netto, poi un passa-alto a 80 Hz | 2,86 | 2,86 | **3,76** | **3,22** | 4,57 |
| taglio netto, poi 44,1 kHz e ritorno | 2,60 | 4,17 | 4,42 | 4,22 | 4,55 |
| curva morbida, poi un passa-alto | 2,89 | 2,89 | **3,80** | **3,29** | 4,57 |

## Il piano della notte

`python -m zygote_ml.night small3 balanced3 live3 studio3`, avviato solo a mano. Ogni rete riparte da dove si è fermata la sua prova migliore.

| | De-Noise | De-Reverb | De-Clip | De-Wind e De-Plosive | De-Bleed | somma |
|---|---|---|---|---|---|---|
| Balanced | 60 min | 60 | 45 | 30 | 20 | 215 |
| Live | 45 | 25 | 30 | 30 | 12 | 142 |
| Studio | 40 | 40 | come Balanced | 60 | come Balanced | 140 |

Più 11 minuti per Z-WhereNet e 5 di giudizio: 513 minuti di scheda. Ogni rete entra nel plug-in solo se batte quella che c'è, nel motore, su registrazioni mai viste.

## Che cosa ne è uscito (28 dicembre 2026)

Tredici reti in 513 minuti, senza interruzioni. Giudicate dentro il plug-in, con le impostazioni di fabbrica, su registrazioni che non hanno scelto nulla. *Voto*: media di NISQA 2.0 e UTMOS. *Meglio / peggio*: registrazioni in cui il voto cambia di più di un decimo. *Persa*: di quanto cala la voce dov'è forte, in dB.

| Rete | Minuti | Registrazioni | Com'era | 0.2.1 | 0.3 | Meglio / peggio | Persa | Dentro |
|---|---|---|---|---|---|---|---|---|
| De-Noise, Live | 45 | 24 | 2,61 | 3,38 | **3,55** | 13 / 5 | 2,12 → 2,29 | sì |
| De-Noise, Balanced | 60 | 24 | 2,61 | 3,59 | **3,78** | 14 / 1 | 1,61 → 1,53 | sì |
| De-Noise, Studio | 40 | 24 | 2,61 | 3,64 | **3,86** | 17 / 1 | 1,50 → 1,39 | sì |
| De-Reverb, Live | 25 | 72 | 2,25 | 2,45 | **2,49** | 22 / 14 | 1,34 → 2,85 | sì |
| De-Reverb, Balanced | 60 | 72 | 2,25 | 2,67 | **2,99** | 58 / 7 | 1,05 → 2,53 | sì |
| De-Reverb, Studio | 40 | 72 | 2,25 | 2,66 | **3,09** | 62 / 2 | 1,06 → 2,45 | sì |
| De-Clip, Live | 30, prima non c'era | 24 | 2,53 | 3,77 | **3,88** | 9 / 0 | 0,37 → 0,35 | sì |
| De-Clip, Balanced | 45 | 24 | 2,53 | 3,80 | **3,96** | 10 / 0 | 0,22 → 0,31 | sì |
| De-Wind, Balanced | 30 | 48 | 2,64 | 3,56 | **3,62** | 14 / 13 | 1,86 → 1,89 | sì |
| De-Wind, Studio | 60, prima non c'era | 48 | 2,64 | 3,56 | **3,72** | 24 / 8 | 1,86 → 2,07 | sì |
| De-Wind, Live, raffiche | 30 | 24 | | 2,73 | 2,70 | 8 / 10 | 3,27 → 3,62 | no |
| De-Wind, Live, vento calcolato | (la stessa) | 24 | | 3,68 | 3,74 | 9 / 4 | 1,06 → 1,31 | no |
| De-Bleed, Balanced | 20 | 24 | | 3,47 | 3,43 | 1 / 4 | 1,03 → 0,91 | no |
| De-Bleed, Live | 12 | 24 | | 3,02 | 2,91 | 2 / 10 | 1,21 → 1,08 | no |

- **Dieci su tredici.** De-Bleed con la ricetta nuova perde contro la 0.2.1 in tutte e due le qualità: ha avuto 20 e 12 minuti, e non si sa ancora se manchi il tempo o l'idea. De-Wind in Live toglie più vento ma anche più voce, e nelle raffiche forti la spezzetta: resta la rete di prima.
- **I due giudici non dicono la stessa cosa del rumore.** NISQA sale molto (Balanced da 3,75 a 4,19), UTMOS resta fermo (da 3,44 a 3,38). Ciò che è migliorato è il fondo: la voce non è più naturale di prima, solo non più sporca.
- **La misura della voce persa ingannava su De-Reverb.** Contro il riferimento della 0.2 (i primi 50 ms di stanza restano) sembrava salire da 1,5 a 6,3 dB: contava come voce la stanza che la rete ha imparato a togliere. Contro il riferimento giusto la fedeltà passa da 0,7 a 6 dB. Nella tabella la voce resta comunque più bassa di prima (Balanced da 1,05 a 2,53 dB): regolato il volume, l'errore scende di 7,1 dB invece di 2,1, quindi è soprattutto volume, e per ora niente lo compensa.
- **Di una stanza qualcosa deve restare.** Con *Tail* a 40 (tutto) i voti sono più bassi che a 30: nelle stanze pesanti 2,63 contro 2,70, in quelle leggere 3,36 contro 3,43, con meno voce persa. Per rumore e vento è il contrario: tutto è meglio di quasi tutto. Il valore di fabbrica è rimasto quello della 0.2.1.
- **Risate e tosse.** Persone mai sentite, nel rumore: parti udibili perse da 5,3 a 3,0 % (Live da 7,6 a 3,2, Studio da 5,4 a 3,0); nel vento da 4,5 a 3,3 (Studio 4,1). Una seconda prova, 21 clip brevi di risate e tosse isolate, dice il contrario per il vento: da 4 a 11 %, in Studio 14. Alcune di quelle clip non sono voci, ma non tutte.
- **Z-WhereNet** trova 74,5 schiocchi su 100 invece di 70 a pari errori; dentro il modulo la differenza quasi sparisce, perché i casi dubbi vanno comunque alla rete grande. In Live i pesi nuovi toccavano un po' più voce: sono rimasti i vecchi.

**Ciò che le prove modulo per modulo non mostravano.** Tre difetti sono usciti solo provando le catene, le voci pulite e l'assistente con le reti nuove:

1. De-Plosive prendeva per colpi le oscillazioni del rumore (60 % del tempo, già nella 0.2.1), e con la rete nuova del vento ogni falso colpo era un buco nel rumore ([capitolo 6](../mathematics/dsp_formulation.md)). Tiene le reti della 0.2.
2. Un respiro prima della prima parola apriva De-Clip su 16 voci pulite su 24.
3. La rete del vento toglie anche il rumore: dopo di lei l'assistente non lo trovava più, e non proponeva De-Noise.

Prima di dire che una rete è migliore si provano quindi anche le catene (`Analysis/Python/combinations.py`), ogni modulo su voci che non hanno niente, e l'assistente (`Analysis/Python/assistant.py`).

# Le reti della 0.2

La 0.1 aveva una rete per compito, uguale per tutte le qualità. La 0.2 ne ha una per ogni qualità, con un'altra struttura.

| Qualità | Struttura | Anticipo oltre alla finestra | Moltiplicazioni al secondo |
|---|---|---|---|
| Live | larghezza 64, cinque blocchi, un passo ogni 5,3 ms, finestra propria | nessuno | 1,4 miliardi, 0,75 milioni di pesi |
| Balanced | larghezza 96, cinque blocchi (dal terzo solo sotto 6 kHz), un passo ogni 10,7 ms per due frame | 10,7 ms | 1,6 miliardi, 1,9 milioni di pesi |
| Studio | la Balanced più cinque blocchi che guardano avanti | 64 ms | 2,9 miliardi, 2,5 milioni di pesi |

Reti per Studio ne hanno De-Noise e De-Reverb, dalla 0.2.1; gli altri moduli in Studio usano quelle di Balanced.

## Due strade nel piano tempo-frequenza

Il frame si taglia in 32 parti: quattro bin l'una fino a 3 kHz, otto fino a 6 kHz, sopra gruppi delle 40 bande. In ogni blocco una GRU corre lungo il tempo, **la stessa per tutte le parti**, e una coppia di GRU corre lungo le parti, in su e in giù
(*dual-path*: Luo et al. 2020; in frequenza Le et al. 2021). La struttura della 0.1 metteva tutto lo spettro in un solo vettore largo.

I pesi sono pochi e si usano 32 volte per frame, quindi restano nella cache del processore: a pari carico si fanno cinque volte più moltiplicazioni. E la rete vede la stessa cosa in ogni punto dello spettro: ciò che impara su un'armonica vale per tutte.

- **Un passo ogni due frame**, con una risposta diversa per ognuno dei due: il calcolo si dimezza e la rete può essere più grande. In Live no: lì ogni millisecondo conta.
- **Studio nasce da Balanced.** I primi blocchi prendono i suoi pesi, gli altri cominciano aggiungendo zero: al primo passo la risposta è identica bit per bit, solo dieci frame più tardi. Da lì impara a usare il futuro.
- **Reti che ascoltano il DSP.** De-Clip e De-Reverb hanno un DSP che risolve una parte del problema con la matematica giusta. Le loro reti ne sentono il risultato e la registrazione com'era, e prendono da entrambi. I dati escono dal motore del plug-in (`pairs.py`), non da una sua
  imitazione.
- **Il filtro gira con la voce**, e gli ingressi non dipendono dalla fase iniziale: [dsp_formulation](../mathematics/dsp_formulation.md), capitolo 12.

## Prima si controlla, poi si addestra

La 0.1 ha insegnato che gli errori si scoprono dopo le ore di scheda. Per la 0.2 l'ordine è: difetti dei dati, prove brevi con una cosa cambiata alla volta, controllo automatico di ogni rete, e solo dopo l'addestramento, avviato a mano.

**Difetti dei dati trovati prima.** Le voci "pulite" portavano rimbombo, colpi d'aria delle esplosive e stanze: tabella in [dataset_registry](../datasets/dataset_registry.md). Gli altri:

| Difetto | Misura | Rimedio |
|---|---|---|
| risate, tosse e sospiri da soli passano per rumore | la rete della 0.1 ne perdeva il 69 %, il primo pilota della 0.2 il 77 % | un quarto delle scene ne contiene, quasi sempre senza parole attorno |
| registrazioni molto basse (−55 dB) | il pilota perdeva più voce della 0.1 | livelli da −52 a −8 dB invece che da −40 a −10 |
| De-Clip: la rete non poteva toccare i campioni che la soluzione autoregressiva lasciava al livello di taglio | nei tagli pesanti dal 7 al 33 % dei campioni persi: nemmeno la voce esatta sarebbe scesa sotto −9 dB d'errore | la rete può alzare ogni campione tagliato, nel motore e nell'addestramento; con la voce esatta ora si arriva a −40 e oltre |
| De-Clip: un campione proposto sotto il livello non insegnava nulla (pendenza zero) | | il vincolo vale per il risultato, non per l'apprendimento |
| la regola del sussurro della 0.1 scavalcava le reti nuove, anche quando nel rumore forte credeva di sentire un sussurro | −3,3 dB sui sussurri, −2,7 dB con il rumore più forte della voce | vale solo per la rete della 0.1 |
| De-Plosive lasciava agire la rete solo sui colpi forti e sulle frequenze più basse | PESQ +1,29 con i limiti, +1,56 senza (24 registrazioni, rete della 0.1) | per le reti nuove tutte le frequenze, inizio 6 dB prima, rilascio più lento: +1,55 e nessuna registrazione peggiore |
| le voci di riferimento hanno rumori di bocca propri | 120-160 al minuto | bersaglio ripulito dal rilevatore piccolo di Mouth De-Click (`pairs.py mouth`) |
| finestra di analisi spostata di mezzo campione fra addestramento e motore | −56 dB | uguale nei due |
| le stanze calcolate gonfiavano i bassi | fra 75 e 125 Hz +9,5 dB nella mediana e +20 dB nel decimo peggiore, contro da −1,5 a +5,7 delle stanze misurate | ognuna prende i bassi di una stanza misurata, con un filtro a fase minima (`rooms.grounded`): ora +1,3 dB e +7,3. Una stanza su tre è misurata. Coppie di riverbero e musica rifatte |
| De-Reverb con il motore Neural: la rete riceve due volte la registrazione, e non lo aveva mai visto | | il 15 % delle scene è così |
| De-Clip: scene suonate più in fretta o più piano, e gli angoli del taglio si smussavano | | le registrazioni tagliate restano com'erano; dove mancano gli acuti, mancavano alla voce prima del taglio |
| Hybrid di De-Noise e De-Wind usava accanto alle reti nuove le quote della 0.1 | 7,0 dB contro gli 8,5 della rete da sola (16 registrazioni, pilota) | quote proprie per le reti nuove: 8,3 |
| un trabocco a 16 bit nelle pendenze di un ottimizzatore scriveva valori non numerici nei pesi dell'altro | in prova: tutte le matrici perse in un solo passo | `steps.py`: un passo traboccato da qualunque parte non cambia nulla; gli altri passi sono identici bit per bit a prima |
| una registrazione già buona esce un po' cambiata, per quanto si addestri | otto registrazioni di studio con il fondo a −52 dB: errore a −35 dB (0.1), −34 (primo pilota, 150 minuti) | la rete dice di ogni banda quanta parte passa intatta: −45 dopo 26 minuti ([dsp_formulation 12.1](../mathematics/dsp_formulation.md)) |
| le situazioni difficili si misuravano su voci con il loro rimbombo | chi lo toglieva sembrava perdere voce: −18 dB su registrazioni pulite | `stress.py` usa le voci come stanno nei bersagli |
| clip di addestramento "sorelle" di quelle di prova: stesso autore, titolo quasi uguale | 1 192 clip | tolte: avrebbero abbellito le nostre cifre |

**Il modello dell'orecchio era tarato troppo piano.** La perdita comprende un modello semplice dell'udito, scritto da zero sulla descrizione di ITU-T P.862 (`ear.py`). Con il livello sbagliato il rumore residuo nelle pause finiva sotto la soglia di udibilità, e nessuno imparava a toglierlo. Ora le due voci
passano per il passa-alto e l'allineamento di livello della misura; confronto col PESQ vero su 120 registrazioni:

| | correlazione | del guadagno di una rete | fra due reti |
|---|---|---|---|
| prima | 0,951 | 0,876 | 0,704 |
| **adesso** | **0,993** | **0,985** | **0,877** |

**E quello dell'intelligibilità era solo un parente.** La perdita usava bande e frame comodi, con le pause dentro. Rifatta come la misura ufficiale (Jensen e Taal 2016: frame da 25,6 ms, frame muti tolti, 30 frame per segmento), su 200 registrazioni:

| | correlazione | del guadagno di una rete | fra due reti simili | guadagno medio stimato (vero 0,0658) |
|---|---|---|---|---|
| prima | 0,982 | 0,944 | 0,806 | 0,0841 |
| **adesso** | **0,999** | **0,986** | **0,920** | **0,0658** |

Conseguenza da dichiarare: una parte del guadagno in PESQ ed ESTOI viene dal fatto che la rete è addestrata su queste misure. Per questo le tabelle portano sempre anche l'errore in dB, e l'ultima parola è dell'ascolto.

**`preflight.py`** controlla ogni rete in due minuti: scene finite e non sovraccariche, bersaglio e registrazione allineati al campione, niente rimbombo nel bersaglio, stessa risposta a pezzi e tutta insieme, 16 bit contro 32, una scena imparata a memoria, ripresa dopo un'interruzione.

**`night.py --rehearsal`** percorre tutta la notte con mezzo minuto per rete, sotto altri nomi: caricamento, pesi di partenza presi dalla rete precedente, addestramento, cifre, situazioni difficili. Quello che si romperebbe alle tre di notte si rompe lì.

Il 23 dicembre ha trovato quello che i controlli singoli non potevano vedere: una rete Live che sente due registrazioni non stava in memoria accanto al giudizio di quella prima. Ora sente una scena in meno per volta, e un addestramento a cui manca memoria per un momento aspetta e riprova.

**La memoria della scheda si guarda prima.** Con i programmi di una giornata di lavoro aperti ne sono liberi 4,9 GB, e l'addestramento ne prendeva 5,3: il resto finiva nella memoria del computer, e i passi con il critico duravano quattro volte tanto. Ora prende ciò che è libero, e se è poco una scena in meno per volta: 1520 passi
in otto minuti invece di 940.

**L'orologio conta tutto**, anche caricamento e validazione: un addestramento finisce quando ha promesso. Se il computer è occupato i passi sono meno, i minuti no.

**`stress.py`** cerca le situazioni in cui una rete fa danni e la media non lo dice: sussurro, voce robotica, canto, due persone, risate, versi di persone mai sentite, respiri, telefono, voce bassissima, registrazione pulita. Una rete nuova entra solo se non perde più voce della precedente.

## Prove brevi

Ogni prova: 3000 passi da zero (circa 14 minuti), sempre la stessa scaletta, 64 scene fisse mai sentite. Differenza con il suo errore standard.

| Prova | contro | errore | PESQ | ESTOI | Tempo per passo | Scelta |
|---|---|---|---|---|---|---|
| ogni blocco ha un suo bersaglio (meno rumore di quello prima) | base vecchia | +0,14 ± 0,20 dB | +0,019 ± 0,013 | +0,0032 ± 0,0013 | +80 % | no: a pari tempo perde |
| dati puliti, il doppio dei rumori, lettori di mandarino | base vecchia | **+0,50 ± 0,20 dB** | +0,020 ± 0,016 | +0,0029 ± 0,0015 | uguale | sì |
| filtro che gira con la voce, ingressi senza fase iniziale | base nuova | +0,20 ± 0,12 dB | **+0,035 ± 0,019** | **+0,0057 ± 0,0019** | uguale | sì |
| quinto blocco, e dal terzo in poi solo sotto 6 kHz | base nuova | +0,09 ± 0,15 dB | **+0,055 ± 0,015** | **+0,0055 ± 0,0018** | uguale | sì |
| passi ortogonali per le matrici delle GRU (`muon.py`) | base nuova | 0,00 ± 0,13 dB | **+0,044 ± 0,014** | **+0,0063 ± 0,0017** | uguale | sì |

**Tutte insieme, su scene più dure.** Dopo le correzioni ai dati le scene fisse sono nuove (risate e tosse da sole, stanze giuste, voci bassissime, un decimo quasi pulite). Stesse 64 scene per tutte:

| Rete | Minuti | errore | PESQ | ESTOI |
|---|---|---|---|---|
| base nuova | 14 | +4,22 dB | +0,357 | +0,0211 |
| tutte le scelte insieme, con l'immagine dell'altezza | 14 | +4,94 dB | +0,439 | +0,0406 |
| **tutte le scelte insieme, con la quota intatta** | 14 | **+5,45 dB** | **+0,443** | **+0,0402** |
| rete della 0.1 | 230 | +5,58 dB | +0,491 | +0,0316 |
| primo pilota della 0.2 | 150 | +6,09 dB | +0,618 | +0,0506 |

Contro la base a pari passi: +1,23 ± 0,29 dB, PESQ +0,086 ± 0,025, ESTOI +0,0191 ± 0,0035. In un quarto d'ora la rete nuova si fa capire meglio di quella della 0.1 dopo quasi quattro ore. L'immagine dell'altezza non porta niente di misurabile e resta fuori.

**Dove sbagliano tutte.** Tre delle 64 scene contengono risate, pianti o versi lunghi di chi parla (21 clip di prova): lì la 0.1 lascia un errore a −3, −11 e −8 dB, la ricetta nuova a −5, −13 e −14. Le registrazioni buone normali restano buone. Rimedio prima dell'addestramento: 214 persone in più che ridono, piangono e sospirano ([dataset_registry](../datasets/dataset_registry.md)).

**Quanto costa perdere voce.** La ricetta nuova toglie di più, e con il rumore se ne andavano parti deboli della voce: nel canto il 9,1 % delle parti udibili (0.1: 3,2 %). Con la penalità sulla voce persa a 1,5 invece di 0,6, a pari passi:

| | canto | lettori | due persone | in una stanza | voci di studio | errore | PESQ | ESTOI |
|---|---|---|---|---|---|---|---|---|
| 0,6 | 9,1 % | 11,0 % | 12,5 % | 5,9 % | 10,2 % | | | |
| 1,5 | **4,4 %** | 9,1 % | 9,9 % | 4,6 % | 9,1 % | −0,38 ± 0,19 dB | −0,015 ± 0,018 | −0,0023 ± 0,0022 |

Per la notte vale 1,0, la via di mezzo, e una voce su quattro canta invece di una su sette.

## Pilota

Forma e dati della notte (ma ancora con penalità 0,6 e meno canto), 6000 passi, sulle stesse 80 scene (23 dicembre 2026):

| Rete | Minuti | errore | PESQ | ESTOI |
|---|---|---|---|---|
| rete della 0.1 | 230 | +4,92 dB | +0,445 | +0,0285 |
| primo pilota della 0.2 | 150 | +5,82 dB | +0,573 | +0,0442 |
| **secondo pilota** | **26** | +5,69 dB | +0,547 | **+0,0490** |

Fra i due piloti la differenza sta dentro l'incertezza (−0,14 ± 0,18 dB, −0,026 ± 0,031, +0,0049 ± 0,0044). Sulle 24 registrazioni del confronto, nel motore del plug-in, il secondo resta un po' indietro: +7,0 dB, PESQ +1,06, ESTOI +0,058 contro +7,8, +1,17 e +0,068; la 0.1 è a +7,4, +1,03
e +0,053. Quindi circa la stessa qualità in un sesto del tempo, non la stessa ovunque. Raddoppiando il tempo da 13 a 26 minuti le stesse 24 registrazioni guadagnano 0,9 dB, PESQ 0,20 ed ESTOI 0,014, dati nuovi compresi.

## Quanto dura

I minuti sono un limite fisso: ogni rete finisce quando ha finito il suo tempo, caricamento e validazione compresi. Il tempo va dove rende. Una rete che parte da zero guadagna ancora 0,6 dB a ogni raddoppio; quelle che partono dai suoi pesi solo 0,2 (registri della 0.1: riverbero da 16 a
149 minuti +0,65 dB, bleed da 4 a 30 minuti +0,57 dB).

| Parte | Reti (minuti) | Somma |
|---|---|---|
| `balanced` | rumore 240, clipping 50, riverbero 45, vento ed esplosive 35, bleed 25, bocca 15 | 410 |
| `live` | rumore 80, riverbero 20, vento 20, bleed 15 | 135 |
| `studio` | rumore 40, riverbero 20, musica 20 | 80 |

Insieme 625 minuti, più 3 per le cifre: di ogni rete finita chiedono la scheda da 6 a 20 secondi, il resto lo calcola il processore mentre la scheda allena già la successiva.

```powershell
cd ML
.venv\Scripts\python -m zygote_ml.night balanced live studio              # tutta la notte
.venv\Scripts\python -m zygote_ml.night --status                          # a che punto è
.venv\Scripts\python -m zygote_ml.night balanced live studio --hours 8    # le stesse reti in otto ore, ognuna con la sua parte
```

Parte solo a mano. Un file vuoto `ML/runs/stop` ferma tutto al passo successivo, con tutto salvato; lo stesso comando riprende da lì. Una rete che si rompe (driver che riparte, un gioco che prende la memoria) lascia il posto alle altre e riprova dopo, fino a sette volte, ogni volta da dov'era. La prima rete parte dai pesi del pilota.

## Che cosa ne è uscito nella 0.2

Una notte, 24 dicembre 2026, dalle 00:44 alle 11:13: tredici reti in 625 minuti, senza interruzioni. Misurate nel motore del plug-in su 24 registrazioni per riga, con voci (PTDB-TUG e lettori LibriVox in sei lingue), rumori e stanze che nessun addestramento
ha visto. I riferimenti sono senza il rimbombo degli studi, che nessuno deve essere giudicato per aver tolto. Errore in dB, PESQ, ESTOI rispetto all'ingresso:

| Rete | Minuti | Passi | 0.1: errore dB, PESQ, ESTOI | 0.2 |
|---|---|---|---|---|
| De-Noise | 240 | 59620 | +7,3 / +1,03 / +0,053 | +8,9 / +1,45 / +0,082 |
| De-Reverb | 45 | 10720 | +4,1 / +1,07 / +0,102 | +4,6 / +1,23 / +0,116 |
| De-Clip | 50 | 12140 | +8,1 / +1,63 / +0,075 | +10,2 / +1,80 / +0,089 |
| De-Bleed, con side-chain | 25 | 5620 | +13,2 / +2,16 / +0,206 | +15,8 / +2,31 / +0,218 |
| De-Bleed, senza | 25 | 5620 | +1,8 / +0,43 / +0,046 | +3,5 / +0,63 / +0,078 |
| De-Wind, vento registrato | 35 | 8260 | +1,2 / +0,10 / +0,017 | +7,6 / +1,11 / +0,172 |
| De-Wind, vento calcolato | 35 | 8260 | +10,9 / +1,49 / +0,065 | +11,6 / +1,64 / +0,073 |
| De-Plosive | 35 | 8260 | +17,2 / +1,28 / +0,024 | +18,0 / +1,57 / +0,028 |
| Mouth De-Click | 15 | 3600 | -0,6 / +0,26 / -0,001 | +0,7 / +0,37 / 0,000 |
| De-Noise, Live | 80 | 18720 | +3,7 / +0,48 / +0,021 | +6,8 / +0,99 / +0,058 |
| De-Reverb, Live | 20 | 5180 | +2,9 / +0,73 / +0,081 | +3,3 / +0,89 / +0,094 |
| De-Wind, Live, vento registrato | 20 | 4540 | +1,0 / +0,13 / +0,014 | +5,4 / +0,70 / +0,106 |
| De-Wind, Live, vento calcolato | 20 | 4540 | +6,2 / +0,89 / +0,038 | +9,5 / +1,27 / +0,055 |
| De-Plosive, Live | 20 | 4540 | +11,7 / +0,82 / +0,018 | +15,0 / +1,37 / +0,024 |
| De-Bleed, Live | 15 | 3280 | +4,3 / +1,25 / +0,136 | +9,7 / +1,46 / +0,179 |
| De-Noise, Studio | 40 | 11500 | +7,3 / +1,03 / +0,053 | +8,9 / +1,42 / +0,082 |
| De-Reverb, Studio | 20 | 5820 | +4,1 / +1,07 / +0,102 | +4,6 / +1,23 / +0,118 |
| De-Reverb, strumenti | 20 | 4860 | 0,0 / +0,01 / -0,010 | +0,4 / +0,22 / +0,025 |

**Undici reti sono entrate.** Nessuna è peggiore della 0.1 in una delle tre misure. Le situazioni difficili di `stress.py` (De-Noise, Balanced): meno voce persa della 0.1 in 15 casi su 16; nel sedicesimo, voci da studio, l'8,1 % invece del 7,4 %.
Risate e tosse da sole: ne perde il 52 % invece del 67 %. Meglio, non risolto.

**Le due reti per Studio sono rimaste fuori.** Partivano dai pesi di quelle di Balanced, con cinque blocchi in più che guardano 64 ms avanti. Il passo pieno per il primo terzo del tempo ha disfatto ciò che era già imparato: De-Noise partiva da
0,225 di validazione, dopo mille passi stava a 0,252, e quaranta minuti sono bastati solo a tornare a 0,228. Nel plug-in valgono quanto quelle di Balanced, con 53 ms di latenza e due terzi di calcolo in più. La media delle due, De-Noise: +0,1 dB. La prossima volta:
passo cinque volte più piccolo sui blocchi che sanno già, pieno solo su quelli nuovi. Chi parte da un'altra rete per un compito **diverso** (vento, rientri, clipping, bocca) con il passo pieno impara bene.

**La seconda volta (0.2.1).** I blocchi presi da Balanced imparano a un decimo del passo, i cinque nuovi al passo pieno, e ogni giro misura prima da che cosa parte. 24 dicembre 2026, dalle 12:03 alle 14:04, 120 minuti; prima è la validazione di Balanced:

| Rete | Minuti | Passi | Validazione: prima, dopo | 24 registrazioni: errore dB / PESQ / ESTOI | Balanced |
|---|---|---|---|---|---|
| De-Noise, Studio | 10 + 70 | 23480 | 0,2242, 0,2069 | +9,2 / +1,51 / +0,086 | +8,9 / +1,45 / +0,082 |
| De-Reverb, Studio | 20 (la notte) + 40 | 17240 | 0,0400, 0,0299 | +4,7 / +1,31 / +0,121 | +4,6 / +1,23 / +0,116 |

Le registrazioni sono misurate nel plug-in, dove le reti di Studio rispondono due volte per frame ([neural_inference](../architecture/neural_inference.md)). Differenza da Balanced, registrazione per registrazione: De-Noise +0,22 ± 0,05 dB, PESQ +0,061 ± 0,015, ESTOI +0,0038 ± 0,0010; De-Reverb +0,14 ± 0,04 dB, PESQ +0,075 ± 0,010, ESTOI +0,0046 ± 0,0005. Nelle 16 situazioni difficili di `stress.py` De-Noise
Studio non perde mai più voce di Balanced.

**Strumenti.** Con *Content: Music* fino alla 0.1 De-Reverb lavorava solo con l'elaborazione del segnale, che alla musica non dava niente. La rete nuova (20 minuti, partita da quella per le voci) è il primo motore del plug-in che toglie una stanza a uno strumento e migliora
tutte e tre le misure. Resta il compito in cui si guadagna meno: +0,4 dB in media, e cinque registrazioni su 24 ne escono un poco peggio nell'errore, al massimo di 0,8 dB (prima dieci, al massimo di 1,3 dB). In Live non c'è: lì lavora ancora la sola elaborazione del segnale.

**Regole tarate dopo, sulle reti finite** (scene di taratura, mai quelle della tabella):

| Che cosa | Prima | Dopo |
|---|---|---|
| De-Noise, riduzione predefinita da 20 a 40 dB | +7,5 dB, +1,06, +0,074 | +8,0 dB, +1,30, +0,079 |
| De-Reverb, coda da 18 a 30 dB | +3,8 dB, +0,89, +0,131 | +4,0 dB, +1,04, +0,135 |
| De-Clip, soluzione più lunga e margine più stretto | +10,2 dB, +1,53, +0,085 | +10,8 dB, +1,59, +0,087 |
| Mouth De-Click, soglia sulle probabilità relative | +0,1 dB, +0,18 | −0,5 dB, +0,28 |
| lo stesso, nelle stanze | −0,4 dB, 0,00 | −1,4 dB, +0,15 |
| De-Wind e De-Noise insieme | +12,7 dB, +1,09, +0,094 | +12,9 dB, +1,35, +0,094 |
| De-Noise a 44,1 kHz, bande sui bin dell'addestramento | +8,6 dB, +1,41, +0,082 | +9,0 dB, +1,44, +0,082 |

## Perdita

Tutto si misura sul suono finito, dopo la sovrapposizione dei frame:

- spettro compresso (esponente 0,3) a tre risoluzioni, modulo e parte complessa, con una penalità in più dove manca voce;
- correlazione degli inviluppi in bande di un terzo d'ottava su 384 ms, cioè ciò che misura l'intelligibilità (Jensen e Taal 2016);
- errore in decibel: ogni decibel conta uguale anche in una registrazione quasi pulita;
- il disturbo che si sente (`ear.py`);
- guadagni per banda contro quelli ideali, e presenza della voce.

La metà delle scene sta fra −6 e 14 dB: è lì che la rete della 0.1 perdeva contro il concorrente più forte.

---

# Com'erano le reti della 0.1

## Che cosa deve saper fare una rete qui

Le misure sul DSP dicono dove una rete può servire (scene di messa a punto, `benchmarks/`):

- **De-Noise**: il DSP è al 96 % di ciò che otterrebbe conoscendo *esattamente* il livello del rumore. Oltre serve sapere com'è fatta
  una voce, e riconoscere rumori che cambiano (tastiera, porte, folla).
- **De-Reverb**: il DSP è già sopra un guadagno che conosce esattamente la potenza della coda. Stesso discorso.
- **De-Wind, De-Plosive**: il soffio copre le prime armoniche; una rete può ricostruirle.
- **De-Bleed senza riferimento**: distinguere la voce principale da un'altra voce non è un problema di statistica del rumore.

Click, crackle, hum, clipping e sibilanti restano al DSP: lì i modelli del segnale sono esatti o quasi. Due rilevatori minuscoli
(respiri e rumori di bocca, 6305 e 3145 pesi) decidono solo **dove** agire, la riparazione è del DSP.

## Reti

| Nome | Compito | Pesi | Ingresso | Uscita |
|---|---|---|---|---|
| Z-NoiseNet-L | rumore | 1,49 M | 120 misure per bande + 128 bin complessi | 40 guadagni, filtro complesso a 5 frame sotto 6 kHz, presenza |
| Z-ReverbNet-L | riverbero | 1,49 M | uguale | uguale |
| Z-WindNet-L | vento ed esplosive | 1,49 M | uguale | uguale |
| Z-BleedNet-L | altre sorgenti, senza riferimento | 1,49 M | uguale | uguale |
| Z-BreathNet | respiri | 6 305 | 37 misure su 51 frame | probabilità |
| Z-MouthNet | rumori di bocca | 3 145 | 117 misure | probabilità |

Le quattro grandi hanno la stessa struttura: un piccolo ingresso convolutivo sui bin bassi, tre strati di tre GRU da 128 unità con
i canali rimescolati fra uno strato e l'altro, e due uscite. Il filtro complesso sugli ultimi frame segue l'idea del *deep filtering*
(Mack e Habets 2020; Schröter et al. 2022). Gruppi di 128 unità perché sulla RTX 2060 gli strati più larghi costano venti volte
più chiamate alla GPU, e nel plug-in più moltiplicazioni.

Gli stessi pesi servono due latenze: un ingresso dice se l'uscita appartiene al frame più nuovo o a quello di due frame prima.

## Dati

Voci VCTK (CC BY 4.0) e TSP (BSD), canto VocalSet (CC BY 4.0), rumori della parte Freesound di DNS Challenge 5 (CC0), stanze MOTUS
(CC BY 4.0) più stanze sintetiche. Voci, cantanti, rumori e stanze di validazione non compaiono mai in addestramento; PTDB-TUG, le stanze
ACE e un decimo dei rumori restano fuori da tutto e servono solo per le cifre finali. Dettagli e licenze:
[dataset_registry](../datasets/dataset_registry.md).

Le scene si mescolano **sulla GPU** a ogni passo (`mixer.py`), con intervalli casuali diversi da quelli del generatore usato per i
test (`Analysis/Python/zr/defects.py`): una rete non deve essere giudicata sul proprio generatore. Una scena su dodici è quasi pulita,
perché la rete impari a lasciare stare una buona registrazione. Il 60 % delle voci gira fino a un quinto più veloce o più lento:
altre altezze e altri tratti vocali oltre a quelli dei parlanti registrati.

**Ciò che le raccolte non contengono.** Dopo i primi 180 minuti la rete del rumore era ottima sulle voci lette e disastrosa su altre: un sussurro spariva (−15 dB, PESQ −1,1), di due
persone che parlano insieme una si indeboliva, i respiri naturali scendevano di 24 dB anche in registrazioni pulite. Per una rete, ciò che non ha mai sentito è rumore. Da
allora le scene lo costruiscono, e tutto fa parte del **bersaglio**:

| Che cosa | Come | Quota |
|---|---|---|
| sussurro | rumore con l'inviluppo della voce in tempo e frequenza (500-900 Hz di larghezza nascondono le armoniche), meno energia in basso | 8 % |
| voce velata | la stessa cosa sommata alla voce | 5 % |
| voce robotica | impulsi di altezza fissa, 70-320 Hz, con lo stesso inviluppo | 4 % |
| due persone insieme | un secondo parlante da −8 a +1 dB | 8 % |
| respiri | registrazioni CC0 negli spazi fra le parole, da −32 a −10 dB; un decimo resta fuori per le cifre finali | 40 % delle scene |
| microfono sovraccarico | tangente iperbolica fra il 15 e il 70 % del picco | 5 % |

La prova è separata (`Analysis/Python/voices.py`, altri generatori): [voice_results](../validation/voice_results.md).

## Perdita

- guadagni per banda contro quelli ideali, pesati dove c'è segnale;
- spettro compresso (esponente 0,3), modulo e parte complessa, con una penalità in più dove manca voce;
- **errore in decibel**: logaritmo del rapporto errore/voce, almeno −40 dB. Ogni decibel conta uguale anche in una registrazione quasi
  pulita: senza questo termine la rete rovinava le buone registrazioni e in media sembrava comunque migliore;
- presenza della voce.

## Scene lunghe, memoria continua

Prima versione: spezzoni separati di 4 s. Misurata nel motore del plug-in su audio continuo, la rete **peggiorava dopo sei
secondi** (da +2,0 a −1,4 dB): non aveva mai incontrato la propria memoria, né il volume e il pavimento correnti del suo ingresso, come
sono più avanti. Ora ogni scena dura 16 s e si legge in sei pezzi; lo stato della rete passa da un pezzo al successivo, il gradiente
no. Quattro gruppi di scene sono in lavorazione insieme, così passi consecutivi vedono voci diverse. La validazione ignora il primo pezzo.

## Tempo

RTX 2060, 6 GB: precisione mista, lotti da 28 scene, circa 0,21 s per passo, 76 s di audio a passo. Il tempo è un limite, non un
risultato: 180 minuti per il rumore più 45 per le voci insolite, 150 per il riverbero, 62 per vento ed esplosive, 30 per il bleed. Le ultime partono dai pesi
della prima. `python -m zygote_ml.night` le esegue in fila, riprende da dove era dopo un'interruzione, e si ferma se trova
il file `ML/runs/stop`.

## Che cosa ne è uscito

Misurato nel motore C++ con i pesi interi, su voci, rumori e stanze mai visti dalla rete (errore, PESQ, ESTOI rispetto all'ingresso):

| Rete | Minuti | Passi | Scene | DSP | Rete da sola | Nel prodotto |
|---|---|---|---|---|---|---|
| Z-NoiseNet-L | 180 + 47 | 63 900 | 24 rumori registrati | +5,4 / +0,60 / +0,017 | +7,9 / +1,02 / +0,064 | da sola |
| Z-ReverbNet-L | 16 + 152 | 45 000 | 14 in 7 stanze misurate | +2,8 / +0,66 / +0,072 | +2,8 / +0,86 / +0,093 | sopra la predizione: **+3,8 / +1,11 / +0,105** |
| Z-WindNet-L | 66 | 15 300 | 12 di vento, 8 di esplosive (sintetici) | +9,6 / +0,52 / +0,002 | +15,6 / +1,30 / +0,049 | da sola |
| Z-BleedNet-L, senza side-chain | 30 | 6 300 | 20 con un'altra sorgente | −0,1 / −0,03 / −0,030 | +7,2 / +0,92 / +0,104 | solo se scelta |
| la stessa, con side-chain | | | 16 | +17,4 / +2,34 / +0,275 | – | dopo il riferimento: **+18,2 / +2,63 / +0,275** |

Lezioni. Le scene lunghe con la memoria continua hanno contato più della durata. Dopo i primi due terzi del tempo l'errore di validazione scende di 0,1 dB o meno: altre ore sugli stessi dati
renderebbero poco, più voci e più rumori renderebbero di più. La rete dei rientri è la più debole: con mezz'ora ha imparato a tenere
la sorgente vicina e chiara, e una voce in una stanza o al telefono per lei non lo è; voci così vanno aggiunte ai suoi dati. E il riverbero è il caso in cui il DSP vale quanto la rete, perché può sottrarre con la fase.
