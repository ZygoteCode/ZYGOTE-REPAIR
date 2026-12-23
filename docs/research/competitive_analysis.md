# Analisi della concorrenza

Ricognizione documentale del 22 e 23 dicembre 2026 per ZYGOTE REPAIR. Le fonti sono manuali ufficiali, pagine dei produttori, stampa di settore e forum.

## Nessuna misura comparativa

Questo documento non riporta misure comparative. Confronti con alcuni prodotti installati sono stati fatti in privato, con le stesse registrazioni e la latenza dichiarata; restano locali, perché alcune licenze ne limitano la pubblicazione. Prove d'ascolto con un gruppo di persone non ne sono ancora state fatte. Il documento descrive funzioni, formati, latenze dichiarate o riferite e limiti documentati. Non dice quale prodotto suoni meglio.

## Convenzioni

- "non verificato": non confermato da una fonte letta.
- "da terzi, da riverificare": cifra che viene da una recensione, da un utente o da un forum, non dal produttore.
- Un trattino in una tabella significa "non trovato nelle fonti lette". Non dimostra che la funzione manchi.
- I dodici problemi: de-noise, de-reverb, de-click, mouth de-click, de-breath, de-ess, de-clip, de-bleed, de-hum, de-crackle, de-wind, de-plosive.
- Alcune pagine sono state lette solo tramite riassunti di motori di ricerca. Vanno riaperte prima di citarle altrove.

## iZotope RX 12

Fonte: [manuale online RX 12](https://docs.izotope.com/rx12/en/rx-overview.html).

- Edizioni: Elements (6 plug-in: De-click, De-clip, De-hum, De-reverb, Repair Assistant, Voice De-noise; senza editor), Standard, Advanced.
- Formati: AU, AAX, AudioSuite, VST3, ARA; solo 64 bit.
- Copre tutti i dodici problemi, considerando l'Audio Editor.
- La catena di moduli (Module Chain) esiste solo nell'Audio Editor. Fra i plug-in, l'unico che riunisce più funzioni è Repair Assistant.

| Modulo RX | Problema | Disponibilità | Limiti documentati nel manuale |
|---|---|---|---|
| Spectral De-noise | de-noise | plug-in e editor (Standard, Advanced) | artefatti "chirpy"/"watery"; sbuffi di rumore dopo la caduta del segnale; qualità C e D sconsigliate in tempo reale |
| Voice De-noise | de-noise | plug-in e editor | la modalità Surgical sacrifica timbro e può produrre rumore musicale; la modalità Dialogue non è adatta al canto |
| Dialogue Isolate | de-noise, de-reverb | plug-in e editor (Standard, Advanced); controllo di qualità e multibanda solo Advanced | sensibilità alta produce artefatti; orientato al parlato |
| De-reverb | de-reverb | plug-in e editor | pesante in tempo reale; il manuale consiglia l'editor per l'alta qualità |
| De-click | de-click | plug-in e editor | sensibilità alta intacca le plosive |
| Mouth De-click | mouth de-click | plug-in e editor (Standard, Advanced) | può intaccare le plosive; a volte servono due passate |
| Breath Control | de-breath | plug-in e editor (Standard, Advanced) | rilevazione migliore con clip di almeno 3 s (algoritmi Real-time e Offline) |
| De-ess | de-ess | plug-in e editor (Standard, Advanced) | velocità sbagliata: pompaggio o transienti ammorbiditi |
| De-clip | de-clip | plug-in e editor | qualità High lenta; per distorsione grave rimanda ad altri strumenti |
| De-bleed | de-bleed | editor; plug-in da RX 12 (Standard, Advanced) | la modalità neurale non ha una classe per il parlato né per archi e fiati; forza alta rimuove materiale utile |
| De-hum | de-hum | plug-in e editor | Dynamic con Adaptive nel plug-in non è ottimizzato per il tempo reale |
| De-crackle | de-crackle | plug-in e editor (Standard, Advanced) | da usare dopo De-click |
| De-wind | de-wind | solo editor, solo Advanced | inefficace su raffiche che saturano la capsula; il vento costante viene preservato |
| De-plosive | de-plosive | plug-in e editor (Standard, Advanced) | la rilevazione lavora a 20-80 Hz: un passa-alto a monte può impedirla |

Altri strumenti collegati:

- Repair Assistant (tutte le edizioni, modulo e plug-in): in modalità Voice agisce su rumore, riverbero, hum, click, tono, sibilanti e clipping. Non comprende de-breath, mouth de-click, de-crackle, de-bleed, de-plosive, de-wind. In AudioSuite richiede clip di almeno 7 s.
- Spectral Repair: solo modulo dell'editor (nei DAW c'è uno Spectral Editor via ARA, limitato a pochi host).
- De-rustle: solo Advanced; come plug-in solo AudioSuite, quindi non in VST3.

### Latenza di RX

Il manuale non pubblica cifre in ms o campioni. L'unica eccezione dichiarata è Voice De-noise, a latenza zero.

| Cosa | Valore | Origine |
|---|---|---|
| Voice De-noise | zero | manuale |
| Dialogue Isolate in tempo reale, RX 11 (AAX) | 2048 campioni | da terzi, da riverificare ([recensione](https://www.production-expert.com/production-expert-1/izotope-rx-11-review-deep-dive-from-post-expert)) |
| Dialogue Isolate in tempo reale, RX 11 rispetto a RX 12 (host VST) | 42,3 ms e 85,3 ms | da terzi, da riverificare (un solo utente, [discussione](https://community.native-instruments.com/discussion/50782/rx-12-dialogue-isolate-latency)) |
| Altri moduli | non verificata | - |

## Waves

- Clarity Vx e Vx Pro ([manuale](https://assets.wavescdn.com/pdf/plugins/clarity-vx-pro.pdf)): rete neurale per de-noise e de-ambience. In tempo reale e offline, elaborazione locale. Il manuale avvisa che in loop la rete accumula storia e il risultato può cambiare: serve un Reset. Latenza non indicata nel manuale; 2048 campioni a 44,1/48 kHz e 4096 a 88,2/96 kHz da terzi, da riverificare ([recensione](https://pluginerds.com/waves-clarity-vx-pro-review/)).
- Clarity Vx DeReverb e Pro: de-reverb neurale in insert; latenza non verificata.
- Suite classica:

| Plug-in | Problema | Latenza dichiarata dal manuale |
|---|---|---|
| X-Noise | de-noise con profilo; non consigliato dal vivo | 5120 campioni (circa 116 ms a 44,1 kHz) |
| Z-Noise | de-noise con profilo | 34702 campioni (circa 0,79 s a 44,1 kHz) |
| X-Click | de-click | 2624 campioni |
| DeBreath | de-breath | 32384 campioni a 44,1/48 kHz; 64768 a 88,2/96 kHz |
| X-Crackle, X-Hum, DeEsser, NS1 | de-crackle, de-hum, de-ess, de-noise | manuali non letti |

## FabFilter

Nessun prodotto dichiarato per il restauro: nell'[elenco](https://www.fabfilter.com/products) l'unico che tocca uno dei dodici problemi è un de-esser.
Pagine lette il 23 dicembre 2026.

- [Pro-DS](https://www.fabfilter.com/products/pro-ds-de-esser-plug-in): due rilevatori, *Single Vocal* (riconosce le sibilanti di una voce sola) e *Allround* (soglia su una
  fascia fra 2 e 20 kHz, per mix interi). Riduzione su tutta la banda oppure solo sugli acuti con divisione a fase lineare. Ascolto del solo tratto rilevato, side-chain esterno, solo centro o solo lati.
- Latenza ([manuale](https://www.fabfilter.com/help/pro-ds/using/advancedcontrols)): zero senza anticipo, a banda intera e senza sovracampionamento; con l'anticipo acceso 15 ms, più un
  piccolo resto per divisione di banda e sovracampionamento (2 o 4 volte). Il manuale indica circa 10 ms di anticipo come tipici per la voce.
- [Pro-Q 4](https://www.fabfilter.com/products/pro-q-4-equalizer-plug-in): equalizzatore dinamico con dinamica spettrale, che agisce solo sulle frequenze oltre la soglia. Può domare una risonanza o un ronzio a mano; il produttore non
  lo presenta come riduzione di rumore. [Pro-G](https://www.fabfilter.com/products/pro-g-gate-expander-plug-in): gate ed expander, anticipo fino a 10 ms; può chiudere le pause, non togliere il rumore sotto la voce.
- Che cosa insegna: comandi pochi e leggibili, ascolto di ciò che si rileva, latenza dichiarata caso per caso.

## Accentize

- [dxRevive e dxRevive Pro](https://www.accentize.com/dxrevive/): restauro della voce con de-noise, de-reverb, recupero di banda ed EQ. Insert in tempo reale, locale, senza GPU obbligatoria; il produttore dichiara un uso di CPU più alto. Latenza 3880 campioni a 44,1 kHz da terzi, da riverificare ([recensione](https://www.recordproduction.com/reviews/accentize-dxrevive)).
- DeRoom Pro: de-reverb neurale, con modalità ad alta precisione e a bassa latenza. Latenza non verificata. Una recensione segnala documentazione scarsa.
- VoiceGate: riduzione del rumore per la voce; un rivenditore lo indica come non più disponibile.

## Acon Digital

- [Restoration Suite 3](https://acondigital.com/products/restoration-suite): DeNoise (anche vento e buzz, senza profilo), DeHum (modi Automatic, Precision, Notch), DeClick (click, pop, crackle, tonfi da plosive), DeClip, più un plug-in unico che analizza il segnale e propone gli strumenti. VST, VST3, AAX, AU. Il modo Notch di DeHum dichiara latenza zero; le altre latenze non sono verificate.
- Extract:Dialogue 2: separa voce, riverbero e rumore. Latenza circa 66 ms a 96 kHz da terzi, da riverificare ([recensione](https://www.soundonsound.com/reviews/acon-digital-extractdialogue-2)). La stessa recensione segnala difficoltà con prime riflessioni forti, uso limitato al dialogo e inadeguatezza al monitoraggio dal vivo.
- DeVerberate 3: de-reverb con filtro per le prime riflessioni. Latenza 1536 campioni a 44,1 kHz per la soppressione della coda da terzi, da riverificare (commento di un utente, pagina non verificata).
- DeBleed:Drums: bleed di batteria in tempo reale. Limiti riferiti: un tom forte può essere scambiato per cassa; debole su bleed non di batteria ([recensione](https://www.soundonsound.com/reviews/acon-digital-drum-production-suite)).

## CEDAR Audio

[Catalogo](https://cedaraudio.com/plugins_all): DNS One, ScreenVox e altri riduttori di rumore per voce, Declick, Declip 2, Decrackle, Debuzz, Dethump, Auto Dehiss, Retouch (editor spettrale).

- [DNS One](https://cedaraudio.com/plugins/dnsone): apprendimento del rumore, anche riverbero eccessivo; latenza 14 campioni (pagina del produttore).
- ScreenVox: 14 campioni (circa 0,3 ms a 48 kHz) da terzi, da riverificare ([recensione](https://www.soundonsound.com/reviews/cedar-screenvox)).
- [Declip 2](https://cedaraudio.com/plugins/declip2): modalità automatica che segue l'ampiezza di clipping anche su materiale elaborato in seguito; latenza non verificata.
- Uso di CPU e GPU non verificato.

## Sonnox Oxford Restore

[Manuale](https://dload.sonnoxplugins.com/pub/plugins/manuals/SonnoxRstMan.pdf). DeNoiser, DeClicker (con sezioni DePop, DeClick, DeCrackle), DeBuzzer. Plug-in in tempo reale, nella versione del manuale solo da 44,1 a 96 kHz.

| Plug-in | 44,1 kHz | 48 kHz | 88,2 kHz | 96 kHz |
|---|---|---|---|---|
| DeClicker | 3250 | 3328 | 6180 | 6336 |
| DeBuzzer | 7169 | 7169 | 14337 | 14337 |
| DeNoiser | 12288 | 12288 | 24576 | 24576 |

Valori in campioni, da manuale. Limite dichiarato: i rilevatori restano attivi e consumano CPU anche a sezioni disattivate.

## Supertone Clear (indicato come Antinode Clear)

Separa voce, ambiente e riverbero. Latenza 36 ms di default e 24,5 ms in modalità Eco, da terzi, da riverificare ([recensione](https://theroamoffice.com/reviews/2025/12/supertone-clear/)). Una fonte secondaria, non verificata direttamente, riferisce un cambio di proprietà del prodotto nel 2026. Recensioni secondarie segnalano voce leggermente innaturale in solo e artefatti al massimo dell'intensità su file molto rumorosi.

## Accusonus ERA (fuori produzione)

Plug-in a una manopola (Noise Remover, Reverb Remover, De-Esser, Plosive Remover, Voice Leveler; elenco parziale). Vendite e sviluppo cessati nel 2022 dopo l'acquisizione da parte di Meta ([avviso](https://mackie.com/en/blog/all/Accusonus_discontinued.html)). Latenza non verificata.

## CrumplePop (Boris FX)

Plug-in monofunzione: vento, pop e plosive, fruscio di vestiti, eco, rumore ([recensione](https://www.provideocoalition.com/review-crumplepop-audio-suite-from-borisfx/)). Tempo reale sulla timeline; latenza non verificata. Fonti secondarie segnalano CPU alta e pulizia incompleta del vento in clip senza voce.

## Steinberg SpectraLayers

Editor spettrale offline e via ARA: Unmix, Voice DeNoise, DeReverb, DeClip, Voice Enhance, strumenti per plosive, rumore e sibilanti. Non è un insert in tempo reale. Sui forum del produttore si segnalano GPU poco usata, lentezza e crash ([discussione](https://forums.steinberg.net/t/spectralayers-12-wont-utilize-gpu/999279)).

## Adobe Audition

DeNoise, DeReverb, riduzione con profilo, Click/Pop Eliminator, DeClicker, Automatic Click Remover ([tutorial](https://helpx.adobe.com/si/audition/how-to/use-click-pop-eliminator-audition.html)). Controlli di DeNoise, DeReverb e DeHummer e latenze non verificati. Limite documentato: i click grandi si riparano uno per uno.

## Adobe Podcast Enhance / Enhance Speech

Restauro generativo, nel cloud e integrato in Premiere. Offline. Sui forum Adobe si segnalano spesso parole inventate, voce artificiale o alterata, controllo di intensità poco graduale, risate cancellate.

## Audacity

[Noise Reduction](https://manual.audacityteam.org/man/noise_reduction.html) con profilo (offline; il profilo non resta fra le sessioni) e [Click Removal](https://manual.audacityteam.org/man/click_removal.html). Il manuale documenta il rumore musicale, i falsi positivi a soglia bassa, l'incapacità di trattare crepitio fitto e click di 10 ms o più, e una selezione minima di 4096 campioni.

## Auphonic

Servizio offline nel cloud: riduzione di rumore, riverbero e respiri con quantità separate, taglio di silenzi, tosse e filler, de-bleed multitraccia ([algoritmi](https://auphonic.com/help/algorithms/multitrack.html)). Limiti dichiarati: artefatti a riduzioni alte, difficoltà con riverbero forte; sconsigliati gate e leveler prima del denoiser.

## Modelli e strumenti aperti

### UVR5 e famiglie di separazione

UVR (Ultimate Vocal Remover) è un'applicazione offline che usa reti VR Architecture, MDX-Net, MDX23C, Demucs e RoFormer. Lavorano su blocchi di alcuni secondi con sovrapposizione, quindi non sono adatte al monitoraggio dal vivo.

| Famiglia | Nota |
|---|---|
| [VR Architecture](https://github.com/tsurumeso/vocal-remover), [MDX-Net](https://github.com/kuielab/mdx-net) | codice MIT |
| [MDX23C / TFC-TDF-UNet v3](https://arxiv.org/html/2306.09382) | 30-90 M parametri |
| [HT Demucs](https://arxiv.org/html/2211.08553) | ibrida tempo e spettro |
| [BS-RoFormer](https://arxiv.org/html/2309.02612), [Mel-Band RoFormer](https://arxiv.org/html/2310.01809) | 72-95 M parametri |
| [SCNet](https://arxiv.org/html/2401.13276) | 10,08 M parametri (large 41,2 M) |

Esistono checkpoint della comunità per de-noise, de-reverb, de-echo, rumore di folla e respiri. Non è stato trovato un modello dedicato al de-breath oltre a un checkpoint "Aspiration" con licenza non commerciale.

Il limite principale è la licenza. Il codice di UVR è MIT, ma la licenza [non copre i modelli](https://raw.githubusercontent.com/Anjok07/ultimatevocalremovergui/master/THIRD_PARTY_NOTICES.md). Molti checkpoint non hanno una licenza scritta o sono non commerciali, e i pesi HT Demucs sono dichiarati dall'autore [solo per scopi scientifici](https://github.com/facebookresearch/demucs/issues/327).

### Enhancement generativo

| Strumento | Cosa fa | Licenza | Uso |
|---|---|---|---|
| [Resemble Enhance](https://github.com/resemble-ai/resemble-enhance) | denoise ed enhancement con estensione di banda, parlato a 44,1 kHz; esiste l'opzione solo denoise | MIT codice e pesi (model card) | offline |
| [VoiceFixer](https://github.com/haoheliu/voicefixer) | rumore, riverbero, banda ridotta, clipping; risintetizza la voce con un vocoder | codice MIT; licenza dei pesi non dichiarata | offline |
| [SGMSE+](https://github.com/sp-uhh/sgmse) | enhancement a diffusione, 16 kHz | MIT codice e pesi | non in tempo reale su CPU |
| [Miipher](https://arxiv.org/abs/2303.01664) | restauro guidato da trascrizione | nessun rilascio ufficiale trovato | poco adatto a un plug-in |

Limite documentato di questa classe: a SNR basso i modelli generativi possono produrre suoni simili al parlato dove non c'era voce ([studio](https://arxiv.org/html/2208.05830)).

### Enhancement leggero in tempo reale

| Modello | Cosa fa | Latenza nota | Licenza |
|---|---|---|---|
| [RNNoise](https://github.com/xiph/rnnoise) | de-noise a 48 kHz | non verificata | codice BSD-3-Clause |
| [DeepFilterNet](https://github.com/Rikorose/DeepFilterNet) | de-noise a 48 kHz (l'addestramento include riverbero) | 40 ms algoritmici (versioni 2 e 3, da articolo) | MIT / Apache-2.0, anche per i pesi |

## Tabella di copertura

S: presente. P: parziale o indiretto. ?: probabile ma non verificato. -: non trovato.

NR de-noise, REV de-reverb, CLK de-click, MTH mouth de-click, BRT de-breath, ESS de-ess, CLP de-clip, BLD de-bleed, HUM de-hum, CRK de-crackle, WND de-wind, PLS de-plosive.

| Prodotto | NR | REV | CLK | MTH | BRT | ESS | CLP | BLD | HUM | CRK | WND | PLS | Uso |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| iZotope RX 12 | S | S | S | S | S | S | S | S | S | S | S | S | DAW e editor; de-wind solo editor |
| Waves | S | S | S | ? | S | S | - | - | S | S | - | - | DAW |
| FabFilter | - | - | - | - | - | S | - | - | - | - | - | - | DAW |
| Accentize | S | S | - | - | - | - | - | - | - | - | - | - | DAW |
| Acon Digital | S | S | S | ? | - | ? | S | P (batteria) | S | S | S | P | DAW |
| CEDAR | S | P | S | ? | - | - | S | - | S | S | - | P | DAW |
| Sonnox Restore | S | - | S | ? | - | - | - | - | S | S | - | P | DAW |
| Supertone/Antinode Clear | S | S | - | - | - | - | - | - | - | - | ? | - | DAW |
| Accusonus ERA (cessato) | S | S | ? | ? | ? | S | ? | - | ? | - | ? | S | DAW |
| CrumplePop | S | S | ? | - | - | - | ? | - | ? | - | S | S | host video e audio |
| SpectraLayers | S | S | ? | ? | ? | S | S | P (unmix) | ? | ? | ? | S | editor e ARA |
| Adobe Audition | S | S | S | ? | - | ? | ? | - | ? | ? | - | - | editor |
| Adobe Podcast Enhance | S | S | - | - | - | - | - | - | - | - | - | - | cloud |
| Audacity | S | - | S | - | - | - | ? | - | P (notch) | P | - | - | editor |
| Auphonic | S | S | - | - | S | ? | ? | S (multitraccia) | ? | - | ? | - | cloud |
| UVR (modelli della comunità) | S | S | - | - | P | - | - | P | - | - | - | - | offline |
| Resemble Enhance | S | P | - | - | - | - | - | - | - | - | - | - | offline |
| VoiceFixer | S | S | - | - | - | - | S | - | - | - | - | - | offline |
| SGMSE+ | S | - | - | - | - | - | - | - | - | - | - | - | offline |
| RNNoise, DeepFilterNet | S | P | - | - | - | - | - | - | - | - | - | - | tempo reale |

## Che cosa manca

Fra i prodotti letti, escluso RX, nessuno copre in modo verificato tutti i dodici problemi. RX li copre, ma non tutti dentro un plug-in per DAW. Da qui le lacune che ZYGOTE REPAIR intende colmare. Sono obiettivi di progetto, non risultati ottenuti.

1. Catena completa in un solo plug-in VST3. In RX la catena esiste solo nell'editor, e Repair Assistant non copre diversi problemi.
2. Tutti i moduli utilizzabili nel DAW, oppure dichiarati apertamente come offline.
3. Latenza visibile per modulo e totale, in ms e campioni, con profili per monitoraggio, mix e render, riportata correttamente all'host.
4. Una via DSP leggera accanto ai modelli neurali, per contenere CPU e latenza.
5. Mouth de-click con protezione esplicita delle consonanti.
6. De-bleed per la voce, sia senza riferimento sia con riferimento in side-chain.
7. Ascolto di ciò che viene rimosso, per modulo e sull'intera catena.
8. Riduzione, non cancellazione, di respiri ed eventi vocali; protezione di risate e transienti musicali.
9. Nessuna generazione di contenuto per impostazione predefinita; l'eventuale ricostruzione generativa separata ed etichettata.
10. Stesso ingresso, stessa uscita; versione del modello salvata nella sessione.
11. Elaborazione locale, codice aperto, nessun server obbligatorio. Il rischio di abbandono di un prodotto chiuso è documentato.
12. Controlli con unità e intervalli visibili, e limiti dichiarati nell'interfaccia.

La superiorità acustica non è dimostrata per nessun modulo. Andrà verificata con misure e ascolti ciechi.
