# Essai radio par rafales commandé à distance, 26 décembre 2026

## Objet

Vérifier qu'une station émet par rafales sur commande signée, s'arrête sur
ordre ou d'elle-même, et suspend son service APRS pendant l'essai.

## Matériel et versions

- Commandes : F4MLV-2, TTGO LoRa32 v2.1, `4.0.2RXT-OTA2.8`.
- GENATX (F4MLV-15) : Heltec V3.2, `4.0.2RXT-OTA2.9-dev`.
- BALEST (F4MLV-16) : TTGO LoRa32 v2.1 en table P2, `4.0.2RXT-OTA2.9-dev-P2`.
- Firmware `2091837` pour l'essai complet, `162ad9b` pour les suivants.
- Profil : 433,775 MHz, 125 kHz, SF12, 20 dBm.
- Commandes signées par un programme de banc, et non depuis la fenêtre de
  Graywolf. Les trames émises sont constatées par la console de l'autre carte.

## Résultats

| Cas | Émetteur | Résultat |
|---|---|---|
| Essai complet, `TEST=BURST`, aucune commande ensuite | GENATX | 2 rafales de 2 trames, arrêt seul au bout de 30 s |
| `CFG=` pendant un silence | BALEST | Non exécutée, réponse `TEST ON LEFT=110 FRAMES=2` |
| `TEST=STOP` pendant un silence | BALEST | Arrêt au premier ordre, réponse reçue 9 s après l'envoi |
| Commandes envoyées avec un relais dans le chemin | BALEST | Démarrage et arrêt confirmés ; copie relayée du démarrage non réexécutée |
| Trame à relayer reçue par l'émetteur | GENATX, digi | Aucun relayage reçu par le contrôleur |
| `RESTART` pendant l'essai | GENATX | Essai arrêté, aucune trame après le redémarrage |

Aucune trame d'essai n'a été décodée ni relayée : l'autre carte les écarte
comme type inconnu.

## Défaut trouvé et corrigé

Avec le firmware `2091837`, un `TEST=STOP` envoyé juste après une réponse a
été perdu : la carte comptait sa propre réponse dans la durée du silence. Un
silence complet suit désormais chaque réponse (`162ad9b`).

## Limites

- BALEST entend F4MLV-2 en direct. L'essai avec relais ne montre donc pas une
  station joignable uniquement par un relais.
- Le spectre émis n'a pas été mesuré.
- Aucun essai sur QRP Labs, ni à 1 W.
