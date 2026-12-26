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

## Limites

Aucune carte n’a reçu ce firmware. Le temps de décodage, la pile utilisée et
les échanges radio restent à mesurer sur ESP32.
