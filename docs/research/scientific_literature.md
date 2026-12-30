# Letteratura scientifica

Metodi di riferimento per ZYGOTE REPAIR, ricognizione del 22 dicembre 2026.

## Come leggere questo documento

- Il campo "non riportato" indica un dato bibliografico assente dalle nostre note di ricerca. Non è stato completato a memoria.
- † : riferimento o formula non verificati sul testo originale (citati a memoria, da fonte secondaria o da risultati di ricerca). Vanno controllati prima di un uso formale. I riferimenti con DOI (autori, titolo, anno) sono stati controllati uno per uno su Crossref il 22 dicembre 2026.
- "[proposta]": scelta ingegneristica nostra, da tarare, non presa da un articolo.
- Notazione: $k$ bin di frequenza, $l$ frame STFT, $Y = X + D$, $\lambda_d(k,l)=E|D|^2$ densità spettrale del rumore.
- Le costanti ricorsive pubblicate valgono per un preciso hop $R_0/f_{s0}$. A hop diverso: $\alpha = \alpha_0^{(R/f_s)/(R_0/f_{s0})}$.

## 1. De-noise

### Stima del rumore

**Minimum statistics** †. Il rumore è il minimo, su circa 1-1,5 s, del periodogramma livellato, corretto del bias:

$$P(k,l)=\alpha(k,l)P(k,l-1)+(1-\alpha(k,l))|Y(k,l)|^2,\quad \hat\lambda_d=B_{min}\min\{P(k,l-D+1),\dots,P(k,l)\}$$

Limite: insegue in ritardo un rumore che sale.

**IMCRA**. Minimi mobili, rilevatore di assenza di voce a due passate e ricorsione pesata dalla probabilità di presenza $p$: $\tilde\alpha_d=\alpha_d+(1-\alpha_d)p$, correzione $\beta=1{,}47$ per $\gamma_1=3$. I porting pubblici differiscono dall'articolo in due punti: uno usa un OR dove il testo richiede la congiunzione, uno usa $\beta=2$. I valori di tabella vengono da quei porting †.

**MMSE senza bias con probabilità di presenza** (metodo preferito). Con $10\log_{10}\xi_{H1}=15$ dB e priori uguali:

$$P=\left(1+(1+\xi_{H1})\exp\left[-\frac{|y|^2}{\hat\lambda_d(l-1)}\frac{\xi_{H1}}{1+\xi_{H1}}\right]\right)^{-1}$$

$$\hat\lambda_d(l)=0{,}8\,\hat\lambda_d(l-1)+0{,}2\left[(1-P)|y|^2+P\,\hat\lambda_d(l-1)\right]$$

Anti-stallo: se la media ricorsiva di $P$ supera 0,99, $P$ è limitata a 0,99. Costo: poche operazioni e un esponenziale per bin.

**Profilo appreso** [proposta]: media del periodogramma su almeno 0,5 s di solo rumore; la mediana divisa per $\ln 2$ è più robusta ai click.

### Funzioni di guadagno

Con $\gamma=|Y|^2/\lambda_d$, $\xi=\lambda_x/\lambda_d$, $v=\gamma\,\xi/(1+\xi)$:

| Stimatore | Guadagno |
|---|---|
| Wiener | $G=\xi/(1+\xi)$ |
| MMSE-STSA † | $G=\frac{\sqrt\pi}{2}\frac{\sqrt v}{\gamma}e^{-v/2}[(1+v)I_0(v/2)+vI_1(v/2)]$ |
| Log-MMSE † | $G_{H1}=\frac{\xi}{1+\xi}\exp\left(\frac12\int_v^\infty\frac{e^{-t}}{t}dt\right)$ |
| OM-LSA † | $G=G_{H1}^{\,p}\,G_{min}^{\,1-p}$ |

SNR a priori, stima decision-directed (0,92-0,98; 0,98 nel riferimento):

$$\hat\xi(l)=\max\left(\alpha_{dd}\frac{|\hat X(l-1)|^2}{\lambda_d(l-1)}+(1-\alpha_{dd})\max(\gamma(l)-1,0),\ \xi_{min}\right)$$

**TSNR** † corregge il ritardo di un frame con un secondo passaggio, $\hat\xi_{TSNR}=|G_1Y|^2/\lambda_d$. **HRNR** † rigenera le armoniche con una non linearità; è pensato per la voce e va disattivato su materiale inarmonico.

### Rumore musicale

Nasce dalla varianza della stima a breve termine, che lascia picchi isolati di guadagno. Rimedi: decision-directed con $\xi_{min}$; pavimento di guadagno (circa -17 o -18 dB nelle fonti); lisciatura nel dominio del cepstrum, $\bar c(q,l)=\alpha(q,l)\bar c(q,l-1)+(1-\alpha(q,l))c(q,l)$, con $\alpha$ bassa sui coefficienti di inviluppo e sul pitch.

**Perché conta:** è la base della via DSP a bassa latenza. **Limiti:** rumore non stazionario mal inseguito; transienti attenuati; a riduzione forte si perdono dettagli deboli.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Martin | Noise power spectral density estimation based on optimal smoothing and minimum statistics | IEEE TSAP 9(5):504-512, 2001 | 10.1109/89.928915 |
| Martin | Bias compensation methods for minimum statistics noise power spectral density estimation | non riportato | 10.1016/j.sigpro.2005.07.037 |
| Cohen | Noise spectrum estimation in adverse environments: improved minima controlled recursive averaging (IMCRA) | IEEE TSAP 11(5):466-475, 2003 | 10.1109/TSA.2003.811544 |
| Gerkmann, Hendriks | Unbiased MMSE-Based Noise Power Estimation With Low Complexity and Low Tracking Delay | IEEE TASLP 20(4):1383-1393, 2012 | 10.1109/TASL.2011.2180896 |
| Ephraim, Malah | Speech enhancement using a minimum-mean square error short-time spectral amplitude estimator | 1984 | 10.1109/TASSP.1984.1164453 |
| Ephraim, Malah | Speech enhancement using a minimum mean-square error log-spectral amplitude estimator (log-MMSE) | 1985 | 10.1109/TASSP.1985.1164550 |
| Cohen, Berdugo | Speech enhancement for non-stationary noise environments | 2001 | 10.1016/S0165-1684(01)00128-1 |
| You, Koh, Rahardja | β-order MMSE spectral amplitude estimation for speech enhancement | IEEE TSAP, 2005 | 10.1109/TSA.2005.848883 |
| Erkelens, Hendriks, Heusdens, Jensen | Minimum Mean-Square Error Estimation of Discrete Fourier Coefficients With Generalized Gamma Priors | 2007 | 10.1109/TASL.2007.899233 |
| Plapous, Marro, Scalart | Improved Signal-to-Noise Ratio Estimation for Speech Enhancement (TSNR) | IEEE TASLP 14(6):2098-2108, 2006 | 10.1109/TASL.2006.872621 |
| Cappé | Elimination of the musical noise phenomenon with the Ephraim and Malah noise suppressor | 1994 | 10.1109/89.279283 |
| Breithaupt, Gerkmann, Martin | Cepstral Smoothing of Spectral Filter Gains for Speech Enhancement Without Musical Noise (lisciatura cepstrale del guadagno) | IEEE SPL 14(12):1036-1039, 2007 | 10.1109/LSP.2007.906208 |
| Breithaupt, Gerkmann, Martin | A novel a priori SNR estimation approach based on selective cepstro-temporal smoothing (lisciatura cepstrale dell'SNR a priori) | ICASSP, 2008 | 10.1109/ICASSP.2008.4518755 |

## 2. De-reverb

### Riverbero tardivo per sottrazione spettrale

Modello di Polack: $h(n)=b(n)e^{-\delta nT_s}$, con $b$ rumore bianco gaussiano e $\delta=3\ln10/T_{60}$. La densità spettrale tardiva è una copia ritardata e attenuata di quella riverberante:

$$\lambda_{zl}(k,l)=e^{-2\delta(k)T_l}\,\lambda_z(k,l-N_l),\qquad N_l=T_lf_s/R$$

con $T_l$ tra 20 e 100 ms (circa 50 ms nel lavoro originale). Il modello di Habets † rende $T_{60}$ dipendente dalla frequenza e tiene conto del rapporto diretto/riverbero; senza questa correzione il riverbero è sovrastimato quando il suono diretto è forte. Il guadagno si calcola con $\gamma=|Z|^2/(\lambda_d+\lambda_{late})$, così rumore e coda si trattano insieme. Pavimento -10 / -15 dB [proposta].

### Stima cieca di $T_{60}$

Massima verosimiglianza sui tratti di decadimento libero, con $a=e^{-\delta T_s}$:

$$\ln L(a)=-\frac N2\left[(N-1)\ln a+\ln\left(\frac{2\pi}{N}\sum_{i=0}^{N-1}a^{-2i}z^2(i)\right)+1\right],\quad \hat T_{60}=\frac{3\ln10}{-f_s\ln a}$$

In alternativa, regressione lineare del logaritmo dell'energia nelle code. Offrire sempre il controllo manuale.

### WPE (Weighted Prediction Error)

Predizione lineare ritardata per bin, con ritardo $\Delta$ e ordine $K$:

$$\hat x(l)=y(l)-\mathbf g^H\tilde{\mathbf y}(l),\qquad \tilde{\mathbf y}(l)=[y(l-\Delta),\dots,y(l-\Delta-K+1)]^T$$

Versione a blocco (3 iterazioni, pesi $\lambda(l)=\max(|\hat x(l)|^2,\epsilon)$) o ricorsiva RLS. Parametri pubblicati: $K=10$, $\Delta=3$, STFT 512/128, $\alpha=0{,}9999$ nell'esempio online a 8 canali. A un canale la riduzione è solo parziale, WPE non toglie il rumore, e può cancellare periodicità vere su note tenute †. Costo dell'ordine di $2\cdot10^8$ operazioni complesse al secondo con $K=20$, 513 bin e 375 frame/s.

### Prime riflessioni

L'energia entro circa 50 ms aiuta l'intelligibilità quanto il suono diretto †. Conseguenza: sopprimere di default solo la coda e offrire un controllo di conservazione (20-80 ms). Per le reti neurali i lavori letti usano target diversi:

| Lavoro | Target |
|---|---|
| codice di augmentation di DeepFilterNet | risposta intatta fino a picco + 20 ms, poi decadimento con RT60 0,5 s |
| DeepFilterNet3 secondo un articolo terzo | offset 5 ms, T60 massimo 500 ms |
| How much to Dereverberate? (2025) | scelta finale offset 0 ms, T60 300 ms; a microfono lontano le prime riflessioni migliorano SIG e OVRL |
| Reverberation Time Shortening | diretto intatto, coda accorciata a T60 = 0,15 s |
| Rethinking Training Targets (2026) | target anecoico ritardato del tempo di volo; conta l'allineamento temporale |

I valori di DeepFilterNet (20 ms nel codice, 5 ms nel resoconto terzo) non coincidono.

**Perché conta:** dà due controlli distinti, riflessioni e coda. **Limiti:** nessuno di questi metodi a un canale restituisce un segnale anecoico senza artefatti.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Lebart, Boucher, Denbigh | non riportato | Acta Acustica 87:359-366, 2001 | https://www.ee.columbia.edu/~dpwe/papers/LebBD01-ssdereverv.pdf |
| Löllmann, Vary | Low Delay Noise Reduction and Dereverberation for Hearing Aids | 2009 | 10.1155/2009/437807 |
| Habets, Gannot, Cohen | Late Reverberant Spectral Variance Estimation Based on a Statistical Model | IEEE SPL 16(9):770-773, 2009 | 10.1109/LSP.2009.2024791 |
| Ratnam, Jones, Wheeler, O’Brien et al. | Blind estimation of reverberation time | JASA 114:2877, 2003 | 10.1121/1.1616578 |
| Nakatani, Yoshioka, Kinoshita, Miyoshi et al. | Speech Dereverberation Based on Variance-Normalized Delayed Linear Prediction | IEEE TASLP 18(7):1717-1731, 2010 | 10.1109/TASL.2010.2052251 |
| Yoshioka, Nakatani | Generalization of Multi-Channel Linear Prediction Methods for Blind MIMO Impulse Response Shortening | 2012 | 10.1109/TASL.2012.2210879 |
| Drude et al. | non riportato (codice nara_wpe) | ITG, 2018 | https://github.com/fgnt/nara_wpe |
| Delcroix et al. | non riportato | REVERB challenge, 2014 | https://reverb2014.audiolabs-erlangen.de/workshop/reverb2014-papers/1569897299.pdf |
| Bradley, Sato, Picard | On the importance of early reflections for speech in rooms | JASA 113:3233, 2003 | 10.1121/1.1570439 |
| non riportato | How much to Dereverberate? | non riportato, 2025 | https://arxiv.org/html/2505.01338 |
| non riportato | Reverberation Time Shortening | non riportato | https://arxiv.org/html/2204.08765 |
| non riportato | Rethinking Training Targets | non riportato, 2026 | https://arxiv.org/html/2603.02641 |

## 3. De-click

Segnale modellato come autoregressivo (AR); degradazione $y_n=x_n+i_nv_n$ con $i_n\in\{0,1\}$. Filtrando con l'inverso AR si ottiene il residuo $\varepsilon_n=\sum_{k=0}^{p}a_ky_{n-k}$, dove l'impulso emerge. Soglia robusta:

$$\hat\sigma_e=\frac{\mathrm{median}(|\varepsilon_n|)}{0{,}6745},\qquad |\varepsilon_n|>K\hat\sigma_e$$

Filtro adattato sul residuo:

$$d_m=\frac{\sum_{k=0}^{p}a_k\varepsilon_{m+k}}{\sqrt{\sum_ka_k^2}},\qquad |d_m|>K\hat\sigma_e$$

Riparazione ai minimi quadrati (Janssen): con $b_l=\sum_ka_ka_{k+|l|}$ e $M$ insieme dei campioni mancanti,

$$\sum_{t\in M}b_{m-t}x_t=-\sum_{t\notin M,\,|m-t|\le p}b_{m-t}y_t,\qquad m\in M$$

Sistema simmetrico definito positivo, risolvibile con Cholesky o Levinson.

**Parametri** [proposta]: $p$ 32-64 per la rivelazione, blocco 2048, $K$ da circa 4 (aggressivo) a 8 (prudente), seconda passata; 1-3 iterazioni per click.

**Buchi lunghi:** con buchi di 10-80 ms il metodo Janssen "gap-wise" risulta il migliore fra gli AR, con ordini fino a 2048 e Burg preferibile a LPC; oltre circa 80 ms l'AR diventa in genere inefficace. Alternative: estrapolazione avanti e indietro con dissolvenza, modelli sinusoidali più AR, inpainting spettrale.

**Falsi positivi** [proposta]: predittore a lungo termine per gli impulsi glottali, confronto di energia prima e dopo per gli attacchi percussivi, predizione bidirezionale, durata massima.

**Perché conta:** la stessa catena serve de-click, crackle e mouth de-click breve. **Limiti:** batteria, ottoni e impulsi glottali possono essere scambiati per click.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Vaseghi, Rayner | Detection and suppression of impulsive noise in speech communication systems | IEE Proc. I, 137(1):38-46, 1990 | 10.1049/ip-i-2.1990.0007 |
| Godsill, Rayner † | Digital Audio Restoration | Springer, 1998 | https://sigproc.eng.cam.ac.uk/Main/SJGSpringer |
| Godsill, Rayner † | non riportato (formulazione bayesiana) | IEEE Trans. SAP, 1995 | non riportato |
| Janssen, Veldhuis, Vries | Adaptive interpolation of discrete-time signals that can be modeled as autoregressive processes | IEEE Trans. ASSP 34(2):317-330, 1986 | 10.1109/TASSP.1986.1164824 |
| Mokry, Rajmic | The best autoregressive approach to audio inpainting is gap-wise Janssen | arXiv 2403.04433v3, 2025 | https://arxiv.org/abs/2403.04433 |
| Lagrange, Marchand, Rault † | Long interpolation of audio signals using linear prediction in sinusoidal modeling | J. AES 53(10), 2005 | non riportato |
| non riportato † | non riportato (panoramica sull'inpainting, A-SPAIN) | arXiv | https://arxiv.org/abs/2001.02480 |
| non riportato † | non riportato (Janssen nel dominio tempo-frequenza) | arXiv | arXiv:2409.06392 |

## 4. Mouth de-click

Misure su click linguali di un solo parlante: durata 5-145 ms (media 40), centro di gravità del burst più forte 1,8-9,4 kHz (media 6,5); circa il 79 % degli eventi ha uno o due burst. Il livello relativo al parlato non è verificato. Per i click di saliva non sono state trovate misure pubblicate. Una descrizione brevettuale † indica 10-100 ms per i click di bocca e circa 100 ms per i lip smack.

**Distinzione dalle occlusive** [proposta]: il burst di /p t k/ segue un'occlusione ed è seguito da aspirazione o vocale; il rumore di bocca compare in pausa o dentro una vocale sostenuta, non avvia sonorità, è isolato dal ritmo sillabico.

**Metodo** [proposta]: due scale. Eventi sotto 4 ms: residuo AR con $p=32$, anche passa-alto oltre 2 kHz, riparazione Janssen. Eventi di 5-150 ms: cresta del residuo, energia alle alte frequenze, piattezza e contesto (voce, sonorità, attacchi); in pausa sostituzione con il rumore di stanza. La curtosi non va usata: vedi "Brevetti da evitare".

**Perché conta:** è uno dei compromessi più lamentati. **Limiti:** poche misure in letteratura; click e consonanti si somigliano.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Trouvain, Malisz | non riportato (click linguali in una presentazione) | non riportato, 2016 | https://www.coli.uni-saarland.de/~trouvain/Trouvain_Malisz_2016.pdf |

## 5. De-breath

| Misura (tedesco, 20 parlanti) | Letto, professionisti | Letto 2 | Spontaneo 1 | Spontaneo 2 |
|---|---|---|---|---|
| durata media dell'inspirazione, ms (dev. std) | 291 (112) | 418 (89) | 408 (114) | 441 (229) |
| dB sotto il parlato circostante (dev. std) | 29 (5) | 28 (2) | 28 (4) | 16 (8) |

Lo spettro è relativamente piatto e decrescente, con il massimo intorno a 1,85 kHz nelle donne e 1,7 kHz negli uomini. Un altro studio dà 408 ms nel parlato e 535 ms a inizio enunciato. Per l'espirazione udibile non sono state trovate misure affidabili.

**Rivelazione:** modello di MFCC con verifica di energia, attraversamenti per lo zero, pendenza e durata; in alternativa reti (U-Net sul log-spettrogramma). Le prestazioni riferite da terzi per il metodo di Ruinskiy e Lavner sono discordanti: sensibilità 98 % e specificità 96 %, oppure precisione 97,6 % e richiamo 95,7 %.

**Ricetta** [proposta]: frame non sonoro, fra 10 e 45 dB sotto il parlato recente, energia fra 0,3 e 4 kHz, durata 100-1200 ms; riduzione di 8-12 dB con dissolvenze di 20-50 ms, mantenendo la pausa.

**Perché conta:** il respiro è già 16-29 dB sotto il parlato, quindi va ridotto e non azzerato. **Limiti:** nessun test d'ascolto trovato fissa la riduzione ottimale.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Trouvain, Werner, Möbius | An acoustic analysis of inbreath noises in read and spontaneous speech | Speech Prosody, 2020 | https://www.coli.uni-saarland.de/~moebius/documents/trouvain_etal_sp2020.pdf |
| Werner et al. | Inhalations in speech | Interspeech, 2021 | https://www.coli.uni-saarland.de/~trouvain/docs/Werner_et_al_2021b.pdf |
| Werner, Fuchs, Trouvain, Kürbis et al. | Acoustics of Breath Noises in Human Speech: Descriptive and Three-Dimensional Modeling Approaches | JSLHR, 2023 | 10.1044/2023_JSLHR-23-00112 |
| Ruinskiy, Lavner † | non riportato | IEEE TASLP 15(3):838-850, 2007 | non riportato |
| Nakano et al. † | non riportato (MFCC e HMM su canto) | non riportato | arXiv:1602.07767 (fonte secondaria) |
| Elgiriyewithana, Kodikara | non riportato | arXiv 2409.04949, 2024 | https://arxiv.org/abs/2409.04949 |

## 6. De-ess

Valori da fonte secondaria †: picco spettrale di /s z/ circa 6839 Hz e di /ʃ ʒ/ circa 3820 Hz; centroidi circa 6133 Hz (alveolari) e 4229 Hz (post-alveolari). Momenti spettrali su $p_k=|X_k|^2/\sum|X_k|^2$: $\mu=\sum f_kp_k$, $\sigma^2=\sum(f_k-\mu)^2p_k$, poi asimmetria e curtosi.

**Metodo** [proposta]: banda 4-10 kHz estendibile a 2,5-12 kHz; soglia indipendente dal livello, per esempio $r=10\log_{10}(E_{sib}/E_{tot})$ o meglio lo scarto dalla statistica a lungo termine per banda ERB; conferma con centroide o attraversamenti per lo zero; attacco 0,5-5 ms con anticipo 2-5 ms, rilascio 30-100 ms; riduzione massima 6 dB di default, intervallo 0-12 dB.

**Perché conta:** troppa riduzione porta /s/ verso un suono da difetto di pronuncia (inferenza fonetica, non misurata). **Limiti e brevetti:** diverse combinazioni di rivelazione sono rivendicate da brevetti attivi, compreso il confronto fra banda sibilante e banda larga e quello con un livello a lungo termine. Il progetto del rivelatore va controllato; la compressione split-band classica è l'alternativa indicata come libera †. Uno studio di ascolto non trova preferenze nette fra le tecniche provate.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Jongman, Wayland, Wong | Acoustic characteristics of English fricatives | JASA 108(3):1252-1263, 2000 | 10.1121/1.1288413 |
| Reidy | non riportato | Interspeech, 2012 | https://www.isca-archive.org/interspeech_2012/reidy12_interspeech.pdf |
| Nordblad | non riportato (tesi triennale) | Luleå, anno non riportato | https://www.diva-portal.org/smash/get/diva2:1028540/FULLTEXT02 |
| Wolters, Sapp, Becker-Schweitzer † | Adaptive algorithm for detecting and reducing sibilants | AES, 1998 | https://aes.org/publications/elibrary/elibrary-page/?id=8503 |

## 7. De-clip

Il riferimento è una rassegna sull'hard clipping. I metodi consistenti lasciano intatti i campioni affidabili e impongono che quelli clippati stiano oltre la soglia $\pm c$.

| Metodo | Giudizio nella rassegna |
|---|---|
| SS PEW (sparsità sociale) | il migliore in SDR, fra i migliori percettivamente |
| A-SPADE, S-SPADE | simili, molto buoni a tutti i livelli |
| NMF | il migliore in ODG a clipping medio-lieve; molto lento |
| $\ell_1$ pesata a parabola | semplice e sempre buona |
| Janssen | buono solo con SDR d'ingresso alta; può divergere |

**A-SPADE**: DFT ridondante 2x, blocco di 8192 campioni a 44,1 kHz (186 ms), sovrapposizione 75 %. A ogni iterazione: si tengono i $k$ coefficienti maggiori, $z=H_k(Ax+u)$; si proietta $x$ sui vincoli; si aggiorna $u\leftarrow u+Ax-z$; $k$ cresce fino a $\|Ax-z\|_2\le\epsilon$, con $\epsilon=0{,}1$.

**PEW**: $z_{kl}\leftarrow z_{kl}\max\left(0,1-\mu^2/\sum_{\mathcal N}|z|^2\right)$ †.

**Percorso leggero** [proposta]: spline cubica di Hermite per tratti di pochi campioni (qualità non verificata).

**Soft clipping:** escluso dalla rassegna. Se la curva è nota si inverte, per esempio $y=c\tanh(x/c)$, limitando il guadagno di inversione.

**Rilevamento della soglia** [proposta]: istogramma su 0,5-2 s, soglie positive e negative separate, conferma con almeno 3 campioni consecutivi; controllo manuale.

**Perché conta:** è un modulo con metriche oggettive chiare. **Limiti:** i tempi in MATLAB per 1 s di audio vanno da decine di secondi (SPADE) a circa 30 minuti (NMF); il tempo reale in C++ è plausibile ma non dimostrato.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Záviška, Rajmic, Ozerov, Rencker | A Survey and an Extensive Evaluation of Popular Audio Declipping Methods (rassegna sul declipping) | IEEE JSTSP 15(1):5-24, 2021 | 10.1109/JSTSP.2020.3042071 ; https://arxiv.org/abs/2007.07663 |
| Kitić, Bertin, Gribonval | Sparsity and Cosparsity for Audio Declipping: A Flexible Non-convex Approach (A-SPADE) | 2015 | 10.1007/978-3-319-22482-4_28 |
| Záviška et al. † | non riportato (S-SPADE corretto) | non riportato, 2019 | non riportato |
| Gaultier et al. † | non riportato | arXiv | https://arxiv.org/abs/2005.10228 |
| Siedenburg et al. † | non riportato (PEW) | non riportato, 2014 | non riportato |

## 8. De-bleed

### Con traccia di riferimento

Modello $y=s+\sum_r h_r*x_r$. Filtro adattativo NLMS:

$$e(n)=y(n)-\mathbf w^T\mathbf x(n),\qquad \mathbf w\leftarrow\mathbf w+\frac{\mu}{\|\mathbf x\|^2+\delta}e(n)\mathbf x(n),\quad 0<\mu<2$$

Deve coprire il ritardo di volo (circa 2,9 ms per metro) e le prime riflessioni, 50-200 ms: conviene il dominio della frequenza a blocchi partizionati. Si adatta solo quando il riferimento domina.

Wiener multicanale sulle densità spettrali:

$$W_m=\frac{\hat\Phi_{SS,m}}{\hat\Phi_{SS,m}+\sum_{i\ne m}\hat\Phi_{DD,m,i}},\qquad \hat\Phi_{DD,m,i}=\alpha_{m,i}\hat\Phi_{SS,i}$$

con $\alpha_{m,i}$ aggiornato quando la sorgente $i$ suona da sola. Non richiede risposte impulsive né coerenza di fase. Il rilevamento dei tratti di solo su registrazioni reali ha raggiunto 84,85 % (dal vivo, falsi 4,69 %) e 75,49 % (studio, falsi 2,82 %).

**KAMIR**: modello di interferenza $\lambda_{ij}(\omega)P_j(\omega,t)$, aggiornamento moltiplicativo di tipo Itakura-Saito e guadagno $\hat Y_{ij}=X_i\,\lambda_{ij}P_j/\sum_l\lambda_{il}P_l$. Offline; in tempo reale si possono congelare i $\lambda$ dopo un apprendimento [proposta].

**Catena proposta** [proposta]: allineamento con GCC-PHAT, filtro adattativo opzionale, Wiener spettrale con pavimento -12 / -20 dB.

### Senza riferimento

Possibile solo in parte: espansore nelle pause, profilo stazionario, reti di separazione per sorgenti di classe diversa. Una seconda voce simile non si distingue in modo affidabile.

**Perché conta:** il side-chain del DAW offre il riferimento. **Limiti:** la sottrazione lineare toglie solo ciò che è coerente col riferimento.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Kokkinis, Reiss, Mourjopoulos † | non riportato | IEEE TASLP 20(3):767-779, 2012 | non riportato |
| Meyer, Elshamy, Fingscheidt | Multichannel speaker interference reduction using frequency domain adaptive filtering | EURASIP JASMP 2020:14 | 10.1186/s13636-020-00180-6 |
| Kokkinis, Reiss, Mourjopoulos | non riportato (rilevamento dei solo) | AES 130th Convention, 2011 | https://joshreiss.github.io/documents/2011/KokkinisReissMourjopoulos-2011-AES130.pdf |
| Prätzlich, Bittner, Liutkus, Müller | non riportato (KAMIR) | ICASSP, 2015 | https://www.audiolabs-erlangen.com/content/05_fau/professor/00_mueller/03_publications/2015_PraetzlichBittnerLiutkusMueller_KAMIR_ICASSP.pdf |
| Malik, Enzner † | non riportato (versione Kalman) | non riportato | non riportato |

## 9. De-hum

Intervallo di ricerca consigliato $f_0\in[47,63]$ Hz, perché la registrazione può avere errore di clock o variazioni di velocità. L'errore sulla $h$-esima armonica è $h\,\Delta f$. Stima: FFT di 1-4 s, somma armonica meno il fondo locale, interpolazione parabolica, poi inseguimento dalla rotazione di fase.

**Cancellazione sinusoidale LMS** † (metodo preferito), per ogni armonica:

$$\hat v=\sum_h(a_h\cos\theta_h+b_h\sin\theta_h),\quad e=y-\hat v,\quad a_h\mathrel{+}=2\mu e\cos\theta_h,\quad b_h\mathrel{+}=2\mu e\sin\theta_h$$

Equivale a un notch con banda $B\approx\mu f_s/\pi$ Hz e costante di tempo $\tau\approx1/(\pi B)$ (derivazione da verificare con un test). $B$ fra 0,1 e 1 Hz [proposta].

**Notch:**

$$H(z)=\frac{1-2\cos\omega_0z^{-1}+z^{-2}}{1-2\rho\cos\omega_0z^{-1}+\rho^2z^{-2}},\qquad B\approx(1-\rho)f_s/\pi$$

**Protezione delle note** [proposta]: ampiezza appresa su solo rumore e congelata; adattamento sospeso quando l'energia supera di molto il modello; ampiezza massima; armoniche pari e dispari separate.

**Perché conta:** la sottrazione sinusoidale può conservare il contenuto musicale alla stessa frequenza. **Limiti:** una nota tenuta e stazionaria esattamente su $hf_0$ è indistinguibile dal hum. Più selettività significa risposte impulsive più lunghe.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| Widrow, Glover, McCool, Kaunitz et al. | Adaptive noise cancelling: Principles and applications | Proc. IEEE 63(12):1692-1716, 1975 | 10.1109/PROC.1975.10036 |
| Brandt, Bitzer † | Hum removal filters: overview and analysis | AES Convention 132, 2012 | https://aes.org/publications/elibrary-page/?id=16276 |
| Brandt, Bitzer † | non riportato (rilevamento automatico del hum) | JAES 62(9), 2014 | non riportato |

## 10. De-crackle

Il crackle è una sequenza fitta di click piccoli. Si usa la catena del de-click con soglia più bassa ($K$ 3-4), durata massima di 0,1-0,3 ms per evento e un criterio di densità [proposta]. Modello di prova: processo di Poisson da 50 a 2000 eventi al secondo con ampiezze lognormali [proposta].

**Perché conta:** riusa rivelatore e interpolatore. **Limiti:** a soglia bassa aumentano i falsi positivi su segnali ricchi di impulsi.

**Riferimenti:** quelli della sezione 3. Riferimenti specifici: non riportati.

## 11. De-wind

Origine dominante: turbolenza nello strato limite sul microfono. Formula empirica di Strasberg, riportata da Nelke †:

$$L(f)=67+63\log_{10}U-33\log_{10}f-23\log_{10}D_c\ \text{(dB re 20 µPa)}$$

con $U$ velocità del vento e $D_c$ dimensione caratteristica. In ampiezza questo equivale a $P\propto U^{3{,}15}/(f^{1{,}65}D_c^{1{,}15})$, cioè a 33 dB per decade. Una seconda fonte † indica circa -26,7 dB per decade fino a $f_c\approx V/(3D)$. Le due pendenze non coincidono.

**Rivelazione:** centroide spettrale fra 0 e 3000 Hz,

$$\Xi=\frac{f_s}{M}\frac{\sum_{\mu=0}^{\mu_2}\Phi_{xx}(\mu)\,\mu}{\sum_{\mu=0}^{\mu_2}\Phi_{xx}(\mu)}$$

sotto 200 Hz solo vento, 200-550 Hz misto, oltre 550 Hz voce sonora. Con due microfoni, la coerenza $C_{xy}=|\Phi_{xy}|^2/(\Phi_{xx}\Phi_{yy})$ è quasi nulla per la turbolenza e alta per la voce; con sorgenti stereo vere è solo un indizio.

**Riduzione:** stima della densità del vento, guadagno con SNR decision-directed e pavimento $G_{min}$, peso di coerenza, eventuale risintesi delle armoniche basse della voce a partire da $F_0$, mai nei frame non sonori.

**Parametri** [proposta]: STFT 20-32 ms, banda 0-1 kHz estendibile, attacco 10 ms, rilascio 150-300 ms.

**Perché conta:** il vento è molto non stazionario (raffiche da meno di 1 s a diversi secondi) e uno stimatore di rumore ordinario non lo segue. **Limiti:** a SNR molto basso la voce è persa; la saturazione della capsula non si recupera con questo metodo.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| C. M. Nelke | Wind Noise Reduction - Signal Processing Concepts | tesi, RWTH, 2016 | https://www.iks.rwth-aachen.de/fileadmin/publications/nelke16a.pdf |
| Nelke, Vary | Single microphone wind noise PSD estimation using signal centroids | ICASSP, 2014 | non riportato |
| non riportato † | non riportato (maschere binarie adattate al pitch) | ICASSP, 2015 | non riportato |
| non riportato † | non riportato (pendenza del rumore di vento) | BYU, anno non riportato | https://physics.byu.edu/docs/publication/4676 |
| Schmidt, Larsen, Hsiao † | Wind noise reduction using non-negative sparse coding | IEEE MLSP, 2007 | non riportato |

## 12. De-plosive

Il flusso d'aria di /p b t/ sulla capsula produce un transiente di bassa frequenza. Il manuale di un produttore indica 20-300 Hz (a volte 500), con rivelazione fra 20 e 80 Hz, e consiglia di non mettere un passa-alto a monte. Nessuna misura primaria della durata è stata trovata.

**Metodo** [proposta]: crossover a 80-100 Hz; evento se l'energia bassa supera di 12 dB la mediana degli ultimi 1-2 s e il rapporto con la banda 200-2000 Hz è alto; anticipo 10-20 ms; passa-alto dinamico fra 80 e 300 Hz solo durante l'evento, proteggendo le armoniche di $F_0$. Controlli: Sensitivity, Strength, Frequency Limit (80-500 Hz).

**Perché conta:** è un intervento breve e localizzato, a basso costo. **Limiti:** durata non documentata; rischio di colpire voci gravi.

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| iZotope | manuale RX 9, De-plosive | documentazione del produttore | https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/de-plosive/index.html |

## 13. Enhancement neurale

### Modelli causali leggeri

Confronto su VoiceBank+DEMAND, come riportato dagli autori. Le righe non sono del tutto confrontabili: banda nativa e tabella di origine variano. Segnale rumoroso: PESQ 1,97, STOI 0,921.

| Modello | Banda | Parametri (M) | MACs/s | PESQ | STOI |
|---|---|---|---|---|---|
| RNNoise (2018) | 48 kHz | 0,06 | 0,04 G | 2,33 (2,29 in un'altra fonte) | 0,922 |
| NSNet2 | 48 kHz nella tabella di origine | 6,17 | 0,43 G | 2,47 | 0,903 |
| PercepNet | 48 kHz | 8,00 | 0,80 G | 2,73 | - |
| DeepFilterNet 2 | 48 kHz | 2,31 | 0,36 G | 3,08 | 0,943 |
| DeepFilterNet 3 | 48 kHz | non verificato | non verificato | 3,17 | 0,944 |
| GTCRN | 16 kHz | 0,048 | 33 M | 2,87 | 0,940 |
| UL-UNAS | 16 kHz | 0,17 | circa 30-35 M | 2,96 (3,09 con loss PESQ) | 0,941 |
| LiSenNet | 16 kHz | 0,037 | 56 M | 3,07 (2,95 senza loss PESQ) | 0,939 |

**DeepFilterNet** lavora a due stadi: 32 guadagni su bande ERB, poi deep filtering complesso di ordine 5 sulle basse frequenze (fino a circa 5 kHz). STFT 20 ms con hop 10 ms, anticipo di 2 frame, latenza algoritmica 40 ms. La loss è spettrale compressa e multirisoluzione. È la famiglia scelta come riferimento: costo basso e licenza MIT/Apache su codice e pesi.

**RNNoise** 0.2 usa 32 bande, frame di 10 ms, due convoluzioni e tre GRU; la cifra di costo in tabella riguarda la versione 2018.

### Aggiornamento: dicembre 2026

Letto prima di progettare gli addestramenti lunghi della 0.2. Tutte le cifre sono degli autori, su VoiceBank+DEMAND a 16 kHz, e **non si confrontano** con le nostre a 48 kHz.

| Lavoro | Che cosa dice | Che cosa ne segue qui |
|---|---|---|
| FastEnhancer, Ahn et al. 2025, [arXiv 2509.21867](https://arxiv.org/abs/2509.21867) | reti causali da 0,055 a 11 miliardi di moltiplicazioni al secondo: PESQ 2,99 · 3,13 · 3,19 · 3,24 · 3,26. Oltre 3 miliardi non si guadagna quasi più. Perdita con un piccolo termine derivabile di tipo PESQ | la rete Balanced (1,5 miliardi) è già nella zona piatta: rendono di più dati e passi, non altri pesi |
| BASENet, Martins Gomes et al. 2026, [arXiv 2606.12662](https://arxiv.org/abs/2606.12662) | causale con 7,1 miliardi: 3,44; non causale: 3,55. Senza lo scambio fra bande −0,13. Una GRU lungo il tempo vale quanto un modello Mamba (3,55 e 3,53) | lo scambio fra le parti dello spettro è la metà importante della rete, e la GRU lungo il tempo resta |
| CoFi-Lite, Yang et al. 2026, [arXiv 2607.10142](https://arxiv.org/abs/2607.10142) | 200 ore di dati, 250 000 passi da 80 s | la nostra rete del rumore ne aveva visti quindici volte meno: il collo di bottiglia è la velocità di addestramento |
| CleanUMamba, 2024, [arXiv 2410.11062](https://arxiv.org/abs/2410.11062) | a parità di pesi Mamba 2,42, LSTM 2,32 | una ricorrenza lineare è stata provata per il tempo di calcolo: sulla RTX 2060 è da tre a cinque volte più lenta della GRU di cuDNN (41-59 ms contro 12 per blocco e passo) |

### Pesi a metà strada fra due reti

Wortsman et al. 2022 (WiSE-FT, CVPR): fra i pesi di una rete e quelli della stessa rete riaddestrata su dati nuovi si può interpolare in linea retta, $w=(1-\alpha)\,w_{prima}+\alpha\,w_{dopo}$. La via di mezzo tiene ciò che il riaddestramento aveva fatto perdere fuori dai dati nuovi, senza calcoli in più né in
addestramento né in uso. Provato dagli autori su immagini, non su audio.

**Che cosa ne segue qui [misurato]:** le reti della 0.4 ripartono da quelle della 0.3, quindi la retta esiste. Su vento e stanze il mezzo perde meno voce della rete nuova con quasi lo stesso voto, o ha un voto migliore di tutte e due ([addestramento](../machine_learning/training_strategy.md)).

### Separazione e generazione

Le reti di separazione (MDX23C, HT Demucs, BS e Mel-Band RoFormer, SCNet) lavorano offline su blocchi di secondi. I modelli generativi (SGMSE+, VoiceFixer, Resemble Enhance, Miipher) ricostruiscono il segnale: a SNR basso possono inventare suoni simili al parlato, e le metriche senza riferimento possono non accorgersene. Un confronto del 2026 colloca il contenuto spurio sotto circa -7 dB di SNR.

**Perché conta:** i modelli causali piccoli permettono il tempo reale su CPU. **Limiti:** un modello generativo va tenuto offline, opzionale ed etichettato come ricostruzione. La licenza dei pesi non risolve la provenienza dei dati di addestramento.

### Riferimenti

| Autori | Titolo | Sede, anno | DOI o link |
|---|---|---|---|
| non riportato | DeepFilterNet2 | arXiv 2205.05474 | https://arxiv.org/pdf/2205.05474 |
| non riportato | DeepFilterNet3 | arXiv 2305.08227 | https://arxiv.org/html/2305.08227 |
| non riportato | LiSenNet | ICASSP, 2025 | https://arxiv.org/html/2409.13285v1 |
| non riportato | UL-UNAS | arXiv 2503.00340, 2025 | https://arxiv.org/html/2503.00340v2 |
| non riportato | GTCRN (repository) | non riportato | https://github.com/Xiaobin-Rong/gtcrn |
| non riportato | PercepNet | arXiv 2008.04259 | https://arxiv.org/html/2008.04259 |
| non riportato | FRCRN | arXiv 2206.07293 | https://arxiv.org/pdf/2206.07293 |
| non riportato | TF-Refiner (preprint non revisionato) | arXiv, 2026 | https://arxiv.org/pdf/2609.29463 |
| non riportato | non riportato (SGMSE+, allucinazioni) | arXiv 2208.05830 | https://arxiv.org/html/2208.05830 |
| non riportato | non riportato (confronto generativo e discriminativo) | arXiv, 2026 | https://arxiv.org/html/2606.02913v1 |
| non riportato | VoiceFixer | arXiv 2109.13731 | https://arxiv.org/abs/2109.13731 |
| non riportato | Miipher | arXiv 2303.01664 | https://arxiv.org/abs/2303.01664 |
| M. Wortsman, G. Ilharco, J. W. Kim, M. Li, S. Kornblith, R. Roelofs, R. Gontijo-Lopes, H. Hajishirzi, A. Farhadi, H. Namkoong, L. Schmidt | Robust fine-tuning of zero-shot models | CVPR, 2022, pp. 7959-7971 | https://arxiv.org/abs/2109.01903 |

## 14. Metriche di qualità

Le note non riportano le formule né i riferimenti bibliografici delle metriche: per tutti, "riferimento non riportato".

| Metrica | Uso | Cautele |
|---|---|---|
| PESQ (wideband) | qualità percettiva del parlato con riferimento | calcolata a 16 kHz; gonfiata nei modelli addestrati con loss PESQ |
| STOI | intelligibilità | campo di variazione stretto nei confronti citati |
| SI-SNR / SI-SDR, SDR | fedeltà del segnale | nel declipping la SDR si calcola sui campioni clippati |
| SIR, SAR | separazione e de-bleed | richiedono le sorgenti di riferimento |
| PEAQ (ODG), PEMO-Q | qualità percettiva audio | usate nella rassegna sul declipping |
| Rnonlin | distorsione non lineare | usata nella rassegna sul declipping |
| DNSMOS (SIG, BAK, OVL) | senza riferimento | può non rilevare allucinazioni |
| WER, CER | contenuto conservato | richiedono un riconoscitore vocale |

**Perché conta:** nessuna metrica basta da sola; servono più misure e ascolti. **Limiti:** i numeri pubblicati a 16 kHz non descrivono un plug-in a 48 kHz.

## Brevetti da evitare

Questa lista **non è una ricerca di libertà di operare** (freedom to operate) e non è un parere legale. Non è esaustiva. Lo stato e le scadenze sono stime lette su Google Patents il 22 dicembre 2026. Le descrizioni sono parafrasi.

| Numero | Titolare | Tecnica coperta | Stato o scadenza |
|---|---|---|---|
| [US 12682911 B2](https://patents.google.com/patent/US12682911) | Dolby International | rivelazione di eventi articolatori (click di bocca, plosive) con la curtosi confrontata a una soglia; rivendicazioni dipendenti su due finestre, differenza seconda, rapporto di picchi per i lip smack | attivo, 2042-05-12 |
| US 11322170 B2 | Dolby International | de-esser con energia sibilante rispetto all'inviluppo del buffer precedente e attraversamenti per lo zero | attivo, 2039-05-12 |
| US 12051435 B2 | Dolby International | de-esser con confronto fra banda sibilante e banda larga, curva di compressione, buffer e attraversamenti per lo zero | attivo, 2038-11-05 |
| US 10867620 B2 | Dolby Laboratories | sibilanza in voce attiva confrontata con il livello non sibilante a lungo termine | attivo, 2037-08-10 |
| US 9858942 B2 | Cerence | soppressione di interferenze impulsive tramite derivate temporali per componente in frequenza | attivo, 2032-10-22 |
| US 10839309 B2 | Meta (ex Accusonus) | separazione di sorgenti con dati di addestramento e STFT a due risoluzioni | attivo, 2039-08-10 |
| US 9414158 B2 | Meta (ex Accusonus) | de-reverb e de-noise basati sulla coerenza | attivo, scadenza non riportata |
| US 7979487 B2 | Sennheiser | rumori da pop con microfono di controllo e passa-alto variabile | decaduto |
| US 5781643 | Shure | soluzione acustica antiplosive | decaduto |
| US 7978862 B2 | CEDAR | rimozione per selezione manuale sullo spettrogramma e interpolazione | scaduto il 2023-12-05 |
| [US 8126578 B2](https://patents.google.com/patent/US8126578B2/en) | University of Washington | riparazione del clipping: stima iterata dell'autocovarianza, soluzione ai minimi quadrati, raddrizzamento dei picchi oltre la soglia (il più vicino al nostro stadio autoregressivo di De-Clip) | decaduto il 2016-02-28 per tasse non pagate; nessun membro della famiglia fuori dagli Stati Uniti nella pagina (letta il 23 dicembre 2026) |
| WO 2024006514 A1 | Google | separazione delle sorgenti in base alla distanza dal microfono con una rete neurale | domanda; stato nazionale non verificato |

Altri numeri citati, non in forma di analisi delle rivendicazioni: US 9426592 (rilevamento del clipping da istogramma, solo come letteratura) e CA 1157953 (de-esser storico, indicato come scaduto da fonte secondaria).

Punti di attenzione per il progetto:

- Non usare la curtosi nei rivelatori di click di bocca e plosive.
- Un rivelatore di sibilanti basato su rapporto fra bande, o su scarto dal livello a lungo termine, è vicino a rivendicazioni attive: va fatto controllare.
- Il de-reverb o de-noise a due microfoni basato sulla coerenza va confrontato con US 9414158.
- De-Bleed senza side-chain non usa né stima una distanza: impara da scene in cui la voce voluta è la più forte. Così deve restare, vista la domanda WO 2024006514.
