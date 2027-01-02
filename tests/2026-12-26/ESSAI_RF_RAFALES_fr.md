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
- Commandes signées par un programme de banc, sauf mention contraire. Les trames émises sont constatées par la console de l'autre carte.

## Résultats

| Cas | Émetteur | Résultat |
|---|---|---|
| Essai complet, `TEST=BURST`, aucune commande ensuite | GENATX | 2 rafales de 2 trames, arrêt seul au bout de 30 s |
| Essai complet lancé depuis le panneau de Graywolf | GENATX | 2 rafales de 5 s séparées de 10 s, vues sur 433,775 MHz avec un récepteur SDR |
| `TEST=STOP` lancé depuis le panneau, Graywolf `5bf4d4c7` | GENATX | **Échec** : reçu au troisième envoi, après la fin de l'essai |
| `TEST=STOP` envoyé juste avant une rafale, répété 22,5 s après | GENATX | Premier envoi perdu, arrêt à la répétition, 32 s après le premier envoi |
| `TEST=STOP` lancé depuis le panneau, Graywolf `03b27b54` | GENATX | Arrêt au premier envoi, réponse reçue 20 s après, un relais ayant occupé le canal |
| Démarrage et `TEST=STOP` avec les builds `4.0.2RXT-OTA2.9` et `4.0.2RXT-OTA2.9-P2` | GENATX, BALEST | Arrêt au premier ordre sur les deux cartes |
| `CFG=` pendant un silence | BALEST | Non exécutée, réponse `TEST ON LEFT=110 FRAMES=2` |
| `TEST=STOP` pendant un silence | BALEST | Arrêt au premier ordre, réponse reçue 9 s après l'envoi |
| Commandes envoyées avec un relais dans le chemin | BALEST | Démarrage et arrêt confirmés ; copie relayée du démarrage non réexécutée |
| Trame à relayer reçue par l'émetteur | GENATX, digi | Aucun relayage reçu par le contrôleur |
| `RESTART` pendant l'essai | GENATX | Essai arrêté, aucune trame après le redémarrage |

Aucune trame d'essai n'a été décodée ni relayée : l'autre carte les écarte
comme type inconnu.

## Défauts trouvés et corrigés

Avec le firmware `2091837`, un `TEST=STOP` envoyé juste après une réponse a
été perdu : la carte comptait sa propre réponse dans la durée du silence. Un
silence complet suit désormais chaque réponse (`162ad9b`).

Un ordre commencé moins de 0,7 s environ avant une rafale est perdu : la
carte ne reconnaît une trame qu'après son en-tête. Graywolf répétait ses
messages toutes les 30 s environ, soit deux cycles de 15 s, et la répétition
retombait sur une rafale. Graywolf `03b27b54` répète `TEST=STOP` après un
cycle et demi. Cette répétition a été vérifiée avec le programme de banc ;
depuis le panneau, l'ordre est passé au premier envoi.

## Limites

- BALEST entend F4MLV-2 en direct. L'essai avec relais ne montre donc pas une
  station joignable uniquement par un relais.
- Les émissions hors de la bande de 125 kHz et les harmoniques n'ont pas été
  mesurées.
- Aucun essai sur QRP Labs, ni à 1 W.
