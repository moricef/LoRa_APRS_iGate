# OTA2.16 : image compressée servie à travers deux relais

Essais sur banc du 31 décembre 2026, transfert à 434,500 MHz, SF7, 500 kHz, CR 4/5.
GENATX garde dans son dépôt l’image TTGO OTA2.15-P2 compressée et la sert à BALEST.
Les ordres passent par F4MLV-17 puis GENATX.

| Rôle | Station | Firmware |
|---|---|---|
| Contrôleur (USB) | F4MLV-2 | OTA2.14 |
| Premier relais | F4MLV-17 | OTA2.15, puis OTA2.16 |
| Second relais, station qui sert | GENATX (F4MLV-15) | OTA2.15 |
| Cible | BALEST (F4MLV-16) | OTA2.15-P2, réinstallée |

| F4MLV-17 | Durée totale | Résultat |
|---|---|---|
| OTA2.15 | 38 min 58 s | installée, mais envoyée non compressée : 1 836 352 octets, 173 blocs renvoyés |
| OTA2.16 | 30 min 50 s | installée, envoyée compressée : 1 379 555 octets (75,1 %), 119 blocs renvoyés |

Dans les deux cas, l’image est activée, confirmée et relue par radio.

Graywolf demande à la station qui sert l’inventaire de son dépôt. Un relais en
OTA2.15 ne transmettait pas cette demande, et Graywolf envoyait alors l’image
complète sans le dire. L’OTA2.16 la transmet (`87a49de`) et Graywolf signale
désormais l’absence de réponse (`9ab9ecc6`).

## Limites

- Essai sur banc : ni la portée ni les pertes d’un site réel ne sont mesurées.
- F4MLV-17 exécute une image d’essai, avec un repli de position qui n’est pas
  enregistré dans Git.
- L’OTA2.16 n’a été essayée que sur le T-Beam 1 W, comme premier relais.
