# Réception d’un correctif signé par LoRa, 25 décembre 2026

Étape 3 de la mise à jour différentielle : la station reçoit le correctif
et le conserve. Son application n’est pas encore réalisée.

- **Contrôleur :** F4MLV-2, TTGO, build de 14:40:57 UTC, liaison directe.
- **Station :** GENATX (F4MLV-15), Heltec V3.2, firmware de la branche au
  commit `eec6c41`, SHA-256
  `8362383cf772bb4fe4d61b40775c075996af0ad0386720002d2181355eb9c650`.
- **Moteur Graywolf :** commit `36640791`, essai `TestBenchDeltaTransfer`.
- **Correctif :** 139 192 octets, de cette image vers l’OTA2.4 publiée
  (1 781 616 octets, SHA-256
  `02a6b79c97a19854b97ea0be9cf0c81064bd5c545a01ad5189602797bc112fd5`).
- **Stockage :** emplacement 1 du dépôt d’images.

| Essai | Résultat |
|---|---|
| Manifeste signé pour une autre base | Refusé par la station, statut 12, aucun bloc envoyé |
| Interruption après 10 pages | 40 960 octets conservés |
| Nouvelle session | Reprise à 40 960, fin de réception acceptée, aucun bloc répété |

Les 98 232 octets restants ont pris 101,6 secondes. Le correctif relu par
USB dans la flash est identique au fichier envoyé. Le décodeur du firmware,
exécuté sur ordinateur, en reconstruit exactement l’OTA2.4 publiée.

L’essai ne couvre ni un relais, ni la partition `delta0` d’une TTGO, ni une
perte de liaison radio pendant le transfert.
