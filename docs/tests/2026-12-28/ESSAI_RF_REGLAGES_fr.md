# Essai radio par rafales : durées, silences courts et autre réglage radio, 28 décembre 2026

## Objet

Vérifier les réglages ajoutés à `TEST=BURST` : total de 300 s, rafales de 10 s
au plus, silences dès 1 s, fréquence, largeur et SF au choix.

## Matériel et versions

- Commandes : F4MLV-2, TTGO LoRa32 v2.1, par un programme de banc qui signe
  les commandes.
- GENATX (F4MLV-15) : Heltec V3.2 (SX1262), variante sans OTA de la branche
  `feature/rf-test`.
- Réglage habituel : 433,775 MHz, 125 kHz, SF12.

## Résultats

| Commande | Résultat |
|---|---|
| `TEST=BURST,11,10,30` | Refusée, `TEST MAX ON=10` |
| `TEST=BURST,5,10,30,450000,500,7` | Refusée, `TEST MAX SHIFT=10MHZ` |
| `TEST=BURST,5,10,30,434500,300,7` | Refusée, `TEST BAD COMMAND` |
| `TEST=BURST,5,10,30` | Réglage habituel, 4 trames, arrêt seul |
| `TEST=BURST,9,1,60,434500,500,7` | `NO REMOTE STOP`, 488 trames de 255 octets, arrêt seul |
| `TEST=BURST,9,1,30,434500,500,5` | `NO REMOTE STOP`, 600 trames de 255 octets, arrêt seul |
| `TEST=BURST,5,15,120,434500,125,9` puis `TEST=STOP` | Arrêt au premier ordre, pendant le premier silence |

Le même jour, avec la version OTA à publier, `4.0.2RXT-OTA2.10` :

| Commande | Résultat |
|---|---|
| `CFG=lora.txFreq,1000000000` | Refusée, `CFG RANGE` |
| `TEST=BURST,5,10,301` | Refusée, `TEST MAX TOTAL=300` |
| `TEST=BURST,9,1,300,434500,500,5` | 5 936 trames, arrêt seul à la fin des 300 s |
| `TEST=BURST` puis `TEST=STOP` | Réglage habituel, arrêt au premier ordre |

Après chaque essai, la station a de nouveau répondu à `TEST=?` sur son réglage
habituel. Deux commandes, l'une de refus et l'autre `TEST=?`, n'ont pas été
reçues au premier envoi et l'ont été au second.

Pendant une rafale, une trame part toutes les 111 ms en SF7 et toutes les 45 ms
en SF5, pour des durées calculées de 100 ms et 35 ms. L'émission occupe donc
environ 90 % du temps d'une rafale en SF7 et 78 % en SF5.

## Limites

- Le réglage radio est constaté par la console, les codes de retour de la puce
  et la cadence des trames. Aucun récepteur n'a mesuré la fréquence ni la
  largeur émises.
- Aucun essai sur QRP Labs, ni à 1 W. L'échauffement
  de l'amplificateur n'est pas connu.
- Avec l'OTA2.10, seule la Heltec a été essayée ; les versions TTGO et QRP Labs
  ont été compilées.
