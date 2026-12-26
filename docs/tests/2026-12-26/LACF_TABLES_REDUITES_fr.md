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

## Limites

Une seule passe par cas et par essai, à courte distance. La QRP Labs, la réception par un
autre logiciel LACF et le fonctionnement prolongé n’ont pas été essayés.
