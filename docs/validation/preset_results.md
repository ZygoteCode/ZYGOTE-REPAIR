# Preset di fabbrica: misure

9 preset. Per ogni situazione le impostazioni sono cercate su quattro registrazioni e misurate su altre quattro, con voci, rumori e stanze diversi
(`Analysis/Python/presets.py`). Errore: quanto si riduce la distanza dalla voce pulita (dB, positivo è meglio); PESQ ed ESTOI: variazione rispetto all'ingresso.
Sono misure automatiche: dicono che un preset fa il suo lavoro, non che suoni bene a tutti. Un preset che non aiuta non viene scritto.

## Noise

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Fan Noise | De-Noise | +2.8 (+0.1) | +0.24 | +0.011 | 21 | 1.8 |
| Fan Noise - Gentle | De-Noise | +2.5 (+0.1) | +0.21 | +0.011 | 21 | 1.8 |
| Fan Noise - Strong | De-Noise | +2.9 (+0.1) | +0.24 | +0.010 | 21 | 2.0 |

## Click & Mouth

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Vinyl Clicks | De-Click, De-Crackle | +4.3 (+0.4) | +1.59 | +0.015 | 46 | 4.7 |
| Vinyl Clicks - Gentle | De-Click, De-Crackle | +3.6 (+0.5) | +1.47 | +0.015 | 46 | 4.6 |
| Vinyl Clicks - Strong | De-Click, De-Crackle | +4.2 (+0.3) | +1.59 | +0.015 | 46 | 4.9 |

## Wind & Plosive

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| P and B Repair | De-Plosive | +15.1 (+10.9) | +1.30 | +0.021 | 21 | 0.9 |
| P and B Repair - Gentle | De-Plosive | +12.9 (+10.4) | +1.22 | +0.019 | 21 | 0.9 |
| P and B Repair - Strong | De-Plosive | +15.3 (+10.9) | +1.34 | +0.021 | 21 | 1.0 |
