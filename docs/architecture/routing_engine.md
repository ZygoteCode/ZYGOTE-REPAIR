# Instradamento (Z-ORCHESTRA)

## Piano di elaborazione

A ogni cambio strutturale il motore costruisce un piano:

1. moduli accesi, ordinati per *Order* (a parità, ordine predefinito);
2. quelli in *Main* prima del primo modulo di corsia formano la catena **prima**;
3. quelli in **A** e **B** formano il blocco parallelo;
4. i restanti *Main* formano la catena **dopo**;
5. moduli spettrali vicini nella stessa catena si fondono in uno stadio con una sola trasformata.

Il blocco parallelo è uno solo: due corsie coprono i casi emersi dalle ricerche (parallelo, per bande, per centro/lati, per
canali) e tengono il piano leggibile e la latenza esatta.

## Divisione e unione

| Divisione | Corsia A | Corsia B | Unione |
|---|---|---|---|
| Full Band | segnale intero | segnale intero | *Blend*: $A+\beta(B-A)$ oppure *Sum Of Repairs*: $A+B-x$ |
| Low / High | sotto la frequenza | sopra | somma; filtro a fase lineare complementare, somma esatta |
| Mid / Side | centro | lati | decodifica |
| Left / Right | sinistro | destro | canali |

**Sum Of Repairs [originale]**: ogni corsia ripara la stessa sorgente $x$; le *correzioni* si sommano,
$x+(A-x)+(B-x)=A+B-x$. Due moduli leggeri in parallelo tolgono ciascuno il proprio difetto senza elaborarsi a vicenda.

## Latenza

$$ L=L_{prima}+L_{divisione}+\max(L_A,L_B)+L_{dopo}+L_{ceiling} $$

La corsia più corta è ritardata fino alla più lunga; la copia asciutta segue $L$. La latenza riportata all'host è quella
misurata dai test su un impulso, non una stima.

Ogni stadio conosce la latenza a monte $U$: i moduli nel tempo la usano come anticipo gratuito sull'analisi condivisa.

## Side-chain

La side-chain alimenta De-Bleed in modalità *Reference*, ritardata di $U$ così da essere allineata al segnale che il modulo
riceve. Senza side-chain il modulo non toglie nulla.

## Ascolto

*Solo*: solo i moduli segnati agiscono. *Listen → Removed*: da lì in poi si sente ciò che il modulo toglie, i moduli a valle
diventano trasparenti. Dentro una corsia si sente solo quella corsia. *Delta* globale: ingresso allineato meno uscita.
