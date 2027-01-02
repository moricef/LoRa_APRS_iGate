# OTA2.14 publiée : mise à jour directe, puis à travers deux relais

Essais radio du 31 décembre 2026 au 2 janvier 2027, lancés depuis la fenêtre OTA de Graywolf,
avec les images publiées sous le nom OTA2.14. Transferts à 434,500 MHz, SF7, 500 kHz, CR 4/5.

Les numéros OTA2.14, OTA2.15 et OTA2.16 des comptes rendus des 30 et 31 décembre désignent des
images de banc, différentes et jamais publiées.

| Rôle | Station | Carte |
|---|---|---|
| Contrôleur (USB) | F4MLV-2 | TTGO LoRa32 V2.1 |
| Premier relais | F4MLV-17 | T-Beam 1 W |
| Second relais, station qui sert | GENATX (F4MLV-15) | Heltec V3.2 |
| Cible à travers les relais | BALEST (F4MLV-16) | TTGO LoRa32 V2.1, table P2 |
| Cible directe | F4MLV-10 | TTGO LoRa32 V2.1 |

## Résultats

| Essai | Durée | Résultat |
|---|---|---|
| F4MLV-10, de l’OTA2.13 à l’OTA2.14, en direct | 28 min 29 s | installée et confirmée, 13 pages réparées |
| Image P2 rangée dans le dépôt de GENATX, en direct | 25 min 56 s | vérifiée par la station, 1 page réparée |
| BALEST, image servie par GENATX à travers les deux relais | 20 min 16 s d’envoi | image vérifiée, puis coupure d’alimentation de BALEST avant la confirmation |
| BALEST, reprise après la coupure | 7 min 41 s | installée et confirmée sans renvoyer l’image |

L’image voyage compressée : 1 384 532 octets au lieu de 1 842 064.

Après la coupure, BALEST est revenue d’elle-même à son image précédente et a gardé la nouvelle,
complète. Une première reprise a échoué : Graywolf demandait à GENATX de servir une image à laquelle
il ne manquait rien. Graywolf passe désormais directement à la vérification (`3577f351`).

Une première tentative vers BALEST avait échoué parce que F4MLV-17 refusait le profil à 20 dBm,
au-dessus de la limite de 18 dBm de sa carte. Elle l’accepte maintenant et garde sa propre
puissance (`6deea6e`).

## Limites

- Essai sur banc : les stations s’entendent toutes, la portée n’est pas mesurée.
- Pendant l’envoi vers BALEST, Graywolf n’a reçu aucun rapport de GENATX de 00 h 25 à 00 h 35.
  L’envoi a continué. La cause n’est pas connue.
- L’arrêt d’un relais ou de la station qui sert pendant l’envoi n’est vérifié que par simulation.
- L’image QRP Labs est compilée, sans essai sur une carte.
