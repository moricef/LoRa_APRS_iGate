# OTA2.14 : service à travers un puis deux relais, pages compressées, version ancienne

Essais sur banc du 30 décembre 2026, à 434,500 MHz, transfert en SF7, 500 kHz, CR 4/5.

## Matériel et versions

| Rôle | Station | Carte |
|---|---|---|
| Contrôleur (USB) | F4MLV-2 | TTGO LoRa32 V2.1 |
| Station qui sert | GENATX (F4MLV-15) | Heltec V3.2, 8 Mo |
| Relais supplémentaire | F4MLV-17 | T-Beam 1 W |
| Cible | BALEST (F4MLV-16) | TTGO LoRa32 V2.1, table P2 |

Firmware `4.0.2RXT-OTA2.14`, branche `feature/serve-relay`. F4MLV-2 et F4MLV-17
l’ont reçu par USB. Graywolf : branche de même nom, `04b21064` pour l’essai à
deux relais.

## Résultats

| Essai | Durée totale | Résultat |
|---|---|---|
| GENATX, OTA2.13 vers OTA2.14, liaison directe, pages compressées | 27 min 03 s | 1 344 143 octets envoyés pour une image de 1 771 904 (75,9 %) ; activée, confirmée et relue par radio |
| Image TTGO P2 rangée dans le dépôt de GENATX | 32 min 57 s | 1 835 008 octets non compressés, SHA-256 vérifié |
| BALEST servie par GENATX, ordres à travers GENATX | 33 min 15 s | 21 blocs renvoyés ; activée, confirmée et relue par radio |
| BALEST servie par GENATX, ordres à travers F4MLV-17 puis GENATX | 37 min 38 s | 29 blocs renvoyés ; activée, confirmée et relue par radio |

Les trois premiers essais forment une seule campagne : Graywolf a choisi seul
GENATX comme station qui sert BALEST, puisqu’elle tenait l’image. Dans l’essai à
deux relais, cette station était désignée dans le plan. BALEST exécutait déjà la
même image ; l’emplacement actif est passé de `0x1E0000` à `0x10000`.

Une première tentative à deux relais a échoué avant tout envoi d’image. BALEST
avait fermé sa session après 60 s, car l’ordre suivant est arrivé 63,6 s après
le précédent. Graywolf rouvre maintenant la session avant ce délai (`04b21064`).

À la fin de l’essai à deux relais, BALEST n’a pas répondu aux trois demandes de
fermeture de session. Graywolf a attendu son expiration ; l’installation était
déjà vérifiée.

## Version plus ancienne

Manifestes signés par l’opérateur, proposés à GENATX en OTA2.14, sans envoi
d’image :

| Version annoncée | Contrôle | Résultat |
|---|---|---|
| OTA2.13 | firmware de GENATX, contrôle de Graywolf contourné | refusée, statut 13 |
| OTA2.14 | firmware de GENATX | acceptée |
| OTA2.13 | Graywolf | refusée avant l’envoi du manifeste |

## Limites

- Toutes les stations du banc s’entendent directement. Les ordres passaient par
  les relais, mais l’essai ne mesure ni la portée ni les pertes d’un site réel.
- Le dépôt compressé n’était pas dans ces firmwares : il n’est testé que sur
  ordinateur.
- L’accord explicite pour installer une version plus ancienne n’a pas été essayé
  par radio.
