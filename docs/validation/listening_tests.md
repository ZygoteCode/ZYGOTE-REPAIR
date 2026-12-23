# Prove d'ascolto

Le metriche dicono dove guardare; decide l'orecchio. Queste prove non sono ancora state fatte: qui c'è il protocollo.

## Kit pronto

```powershell
ML/.venv/Scripts/python.exe Analysis/Python/listening_kit.py
```

prepara `validation/generated/listening/index.html`: una pagina che suona insieme, allo stesso livello e senza nomi, la registrazione pulita, quella rovinata e ogni
versione riparata (DSP, rete, insieme). Si passa dall'una all'altra senza salti, si vota da 0 a 100, e solo alla fine la pagina dice quale era quale. Un numero dopo il
comando moltiplica le prove. Il kit resta sul computer: le voci vengono da raccolte che non si ridistribuiscono.

## Domande

1. Si preferisce l'originale o il riparato?
2. Si sente un artefatto (acqua, metallo, buchi, consonanti mangiate, fiato innaturale)?
3. A parità di difetto rimosso, quale versione suona più vera?

## Formati

- **ABX** per "si sente una differenza?": X è A o B a caso; servono almeno 12 risposte giuste su 16 per dire di sì
  (probabilità del caso 3,8 %).
- **MUSHRA semplificato** per "quale è meglio?": riferimento nascosto, originale degradato come ancora, 3-5 versioni senza
  nome, voto 0-100. Chi dà meno di 90 al riferimento nascosto in più di un quarto dei casi si esclude.
- **Preferenza a coppie** per confronti fra impostazioni.

## Regole

- Livello allineato in LUFS (entro 0,1 dB) sull'intero brano e su tutte le versioni.
- Tempo allineato al campione.
- Ordine casuale, versioni senza nome; chi prepara non è chi giudica quando possibile.
- Cuffie o monitor conosciuti, livello fisso, pause ogni 20 minuti.
- Brani di 6-12 secondi, voci diverse: maschile, femminile, sussurrata, forte, cantata.

## Materiale minimo per modulo

Tre registrazioni **vere** con il difetto, più una pulita (deve restare indistinguibile in ABX).

## Cosa si annota

Versione, impostazioni, materiale, cuffie, ascoltatore (sigla), risposte, note libere. Un difetto sentito da una persona sola è
un indizio, sentito da tre è un errore da correggere.

## Prima di ascoltare

Il file *Delta* (ciò che è stato tolto) è la prova più rapida: se dentro ci sono parole riconoscibili il modulo sta togliendo
voce.
