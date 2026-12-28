# LACF 3.0.0-dev.2 — Tables réduites et réunion avec l’OTA2.9, 26 décembre 2026

Les deux tables de compression occupent 57 808 octets au lieu d’environ
160 000. **Les trames ne changent pas.** Le firmware OTA2.9 et LACF tiennent
ensemble sur les quatre variantes, table P2 comprise.

## Méthode

Dans le modèle, chaque contexte prolonge une entrée du contexte plus court,
et ses symboles font partie de ceux de son suffixe. Les clés et les positions
sont donc déduites au lieu d’être stockées. Les symboles sont écrits comme
des rangs dans le suffixe, et les comptes avec un code de Huffman. Le
générateur est `tools/lacf/pack_tables.py`, le décodeur
`lib/LacfFrame/src/impl/packed_freq.h`.

## Contrôles sur ordinateur

| Contrôle | Résultat |
|---|---|
| Distributions de probabilité, tables réduites et tables d’origine | 176 680 identiques |
| Vecteurs de référence dev.2 (trames, relais, capacités, passage opaque) | Aucun écart |
| Trames invalides de référence | Aucune acceptée |
| Corpus de 14 495 paquets TNC2, 28 990 relais | Aucun échec |

Commandes : `test/lacf_host/run_tables.sh <dépôt de la proposition>` et
`test/lacf_host/run.sh <corpus>`.

## Taille du firmware

| Variante | OTA2.9 | OTA2.9 avec LACF | Limite |
|---|---:|---:|---:|
| Heltec V3.2 | 1 806 304 | 1 762 944 | 1 966 080 |
| QRP Labs | 1 821 952 | 1 778 432 | 1 966 080 |
| TTGO, table d’origine | 1 869 472 | 1 825 952 | 1 966 080 |
| TTGO, table P2 | 1 869 472 | 1 825 968 | 1 900 544 |

La taille baisse parce que l’ancien décodeur APRS-PPM d’essai d’octobre,
environ 130 Ko, est retiré. Ces trames, distinctes de LACF, ne sont plus
décodées.

## Autres changements

Le codec reprend les deux corrections de relais de la référence `6a6dd07` :
le relais commence après le dernier élément portant un astérisque, et une
station déjà présente dans la partie utilisée du chemin ne relaie pas.

## Essai radio

Heltec V3.2 (GENATX) et TTGO en table P2 (BALEST), 433,775 MHz, SF12,
125 kHz, 20 dBm, dans la même pièce. Firmware de mesure construit avec
`-DLACF_RF_TEST`. Chaque carte a émis pendant que l’autre relayait, puis
l’inverse.

| Trame émise puis relayée | Heltec vers TTGO | TTGO vers Heltec |
|---|---|---|
| Statut, texte ASCII | Reçue, relayée, réentendue | Reçue, relayée, réentendue |
| Position avec commentaire compressé | Reçue, relayée, réentendue | Reçue, relayée, réentendue |
| Texte long compressé, 182 octets | Reçue, relayée, réentendue | Reçue, relayée, réentendue |
| Message | Reçu, relayé, réentendu | Reçu, relayé, réentendu |
| Contenu inconnu, CRC valide | Relayé sans être décodé | Relayé sans être décodé |
| CRC faux | Journal du récepteur non relevé | Rejetée |

| Mesure | Heltec V3.2 | TTGO P2 |
|---|---:|---:|
| Décodage d’une position (37 à 46 octets) | 39 à 40 ms | 48 ms |
| Décodage du texte long (182 à 191 octets) | 227 à 232 ms | 284 à 290 ms |
| Pile du codec jamais utilisée, minimum | 11 456 octets | 11 688 octets |
| Mémoire libre, minimum relevé | 109 140 octets | 74 580 octets |

`lora.txFormat` accepte maintenant 3 par commande signée, et le codec démarre
sans redémarrage. Les deux cartes ont ensuite retrouvé l’OTA2.9 et leurs
réglages d’origine.

## Réception séparée de l’émission

Une station reçoit maintenant LACF quel que soit `lora.txFormat`, qui ne
choisit plus que le format de ses propres trames. Une trame LACF est toujours
relayée en LACF. Le codec démarre avec la station et réserve 20 Ko de pile.

Second essai, mêmes cartes et même profil : l’une émet en LACF, l’autre reste
en texte avec le relais actif, puis l’inverse.

| Contrôle | BALEST en texte | GENATX en texte |
|---|---|---|
| Position et message LACF reçus | Oui | Oui |
| Relais en LACF, réentendu par l’émetteur | Oui | Oui |
| Statut propre émis en texte et reçu | Oui | Oui |
| Réponse en texte reçue par F4MLV-2 (OTA2.8) | Oui | Oui |

## Installation par LoRa

L’OTA2.9-LACF a remplacé l’OTA2.9 par correctifs différentiels signés, au
profil rapide 434,500 MHz, SF7, 500 kHz.

| Station | Route | Correctif | Durée totale |
|---|---|---:|---:|
| Heltec V3.2 (GENATX) | Directe | 257 955 octets | 10 min 7 s |
| TTGO P2 (BALEST), première étape | Relais GENATX | 159 433 octets | 13 min 43 s |
| TTGO P2 (BALEST), seconde étape | Relais GENATX | 207 536 octets | 14 min 58 s |

Le correctif direct de la TTGO, 256 389 octets, dépasse la partition `delta0`
de 229 376 octets. Une image de passage a réparti le changement : l’OTA2.9 sans
l’ancien décodeur PPM, portant déjà les tables LACF sans les utiliser. Les deux
stations ont été confirmées par radio, avec leurs réglages d’origine.

## Caractères de contrôle dans le JSON

ArduinoJson 7.4.3 écrit tels quels la plupart des caractères de contrôle, ce que
la RFC 8259 interdit. Une position Mic-E contenant l’octet `1C` rendait
`/received-packets.json` illisible. `include/json_text.h` les convertit en
`\u00XX` dans toutes les réponses JSON. Contrôles : `test/json_text_host`, puis
BALEST, dont la liste contenant une telle trame est lue par un analyseur strict.
La correction de la bibliothèque est proposée dans sa PR n° 2235.

## Même trafic en texte et en LACF, 28 décembre 2026

Heltec V3.2 (GENATX) vers TTGO P2 (BALEST), 433,775 MHz, SF12, 125 kHz, 20 dBm,
dans la même pièce. Cinq types de paquets, quatre envois chacun dans chaque
format, dans l’ordre texte, LACF, LACF, texte. Un paquet compte comme reçu si
son texte TNC2 est identique à celui émis.

| Format | Reçus à l’identique |
|---|---:|
| Texte | 19 sur 20 |
| LACF | 20 sur 20 |

La cause de la perte en texte n’est pas établie ; la fréquence portait aussi le
trafic habituel. L’écart d’un paquet ne montre pas une meilleure réception.

| Paquet | Texte | LACF | Temps d’antenne en moins |
|---|---:|---:|---:|
| Météo | 91 octets, 3 777 ms | 54 octets, 2 466 ms | 35 % |
| Position non compressée, commentaire | 92 octets, 3 777 ms | 63 octets, 2 793 ms | 26 % |
| Position compressée, commentaire | 67 octets, 2 957 ms | 56 octets, 2 630 ms | 11 % |
| Statut | 70 octets, 2 957 ms | 64 octets, 2 793 ms | 6 % |
| Message en français | 87 octets, 3 613 ms | 81 octets, 3 449 ms | 5 % |
| Total des cinq | 17 081 ms | 14 131 ms | 17 % |

Durées calculées à partir de la longueur réellement émise. En LACF, la durée
mesurée par la carte dépasse le calcul de 9 à 10 ms.

## Limites

Essais à courte distance : la portée en LACF n’a pas été mesurée. La QRP Labs, la réception par un
autre logiciel LACF et le fonctionnement prolongé n’ont pas été essayés.
