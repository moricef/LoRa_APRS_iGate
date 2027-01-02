# Retrait des relais d’une ancienne route

Essai sur banc du 31 décembre 2026, sans envoi d’image. Ordres sur le canal APRS,
433,775 MHz, SF12.

Un relais garde son rôle en mémoire permanente. Lors de l’essai du 30 décembre,
F4MLV-17 répétait encore les ordres de l’ancienne route. Graywolf enregistre
maintenant les rôles qu’il donne et retire, pendant la préparation, ceux que la
route de la cible n’utilise plus.

## Matériel et versions

| Rôle | Station | Carte |
|---|---|---|
| Contrôleur (USB) | F4MLV-2 | TTGO LoRa32 V2.1 |
| Relais | F4MLV-17 | T-Beam 1 W |
| Relais | GENATX (F4MLV-15) | Heltec V3.2 |
| Cible | BALEST (F4MLV-16), OTA2.15-P2 | TTGO LoRa32 V2.1 |

Graywolf : branche `feature/serve-relay`, code du commit `951fbebd`.

## Résultats

| Route de BALEST | Durée | Résultat |
|---|---|---|
| F4MLV-17 puis GENATX | 5 min 11 s | rôles configurés, route authentifiée jusqu’à BALEST |
| GENATX seule | 3 min 36 s | F4MLV-17 annonce encore `RELAY F4MLV-2>F4MLV-16`, reçoit `OTA=ROUTE,OFF`, puis annonce `ROUTE OFF` ; route authentifiée jusqu’à BALEST |

## Limites

- Un ancien relais qui ne répond pas ou refuse n’arrête pas la préparation. Ce
  cas est testé sur PC seulement, avec une clé de commande absente.
- Les réponses des relais aux commandes de rôle ne sont pas signées.
