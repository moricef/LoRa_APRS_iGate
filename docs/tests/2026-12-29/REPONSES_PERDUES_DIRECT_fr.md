# Réponses de page perdues en liaison directe

29 décembre 2026. Graywolf `548615fa`, station BALEST (TTGO LoRa32 V2.1,
`4.0.2RXT-OTA2.11-P2`), contrôleur F4MLV-2 (Heltec V3.2, `4.0.2RXT-OTA2.11`).

## Objet

Après chaque page de 32 blocs, Graywolf demande à la station ce qu'elle a reçu.
Il attendait la réponse 20 secondes et ne posait la question que deux fois :
deux réponses perdues de suite comptaient comme une coupure de liaison, et la
sixième coupure arrêtait le transfert. Sur un transfert réel de 1,8 Mo où 11 %
des questions restaient sans réponse, avec un signal stable, l'envoi s'est
arrêté ainsi à 41,55 %.

En liaison directe, Graywolf attend maintenant 3 secondes aux profils rapides et
pose la question jusqu'à huit fois, sans dépasser les 40 secondes d'avant. Le
comportement à travers un relais ne change pas.

## Essai

Image complète signée de 1 871 424 octets, profil de transfert 434,500 MHz,
BW500, SF7, CR4/5. L'outil d'essai (`TestBenchAnswerLoss`) masque au hasard 11 %
des réponses reçues par le contrôleur.

| | Première partie | Reprise |
|---|---|---|
| Octets transférés | 0 à 741 376 | 741 376 à 1 871 424 |
| Réponses masquées | 32 sur 241 | 39 sur 335 |
| Questions posées une 3e fois | 2 | 4 |
| Pertes de liaison déclarées | 0 | 0 |

La première partie s'est terminée par la déconnexion du port USB du contrôleur,
sans rapport avec la radio. La reprise est repartie du dernier octet enregistré,
puis l'image a été activée, confirmée et relue. Les réglages de la station sont
identiques avant et après.

Dans six cas, deux réponses de suite ont manqué : l'ancien réglage aurait
déclaré six coupures.

## Limites

- Les pertes sont simulées à la réception, sur des cartes proches ; aucun essai
  n'a été fait sur une liaison réellement faible.
- Seules les réponses de page sont masquées, pas les blocs de l'image.
- Le réglage à travers un relais n'a pas été modifié ni essayé.
