# Tables P2 sur TTGO et Heltec, 24 décembre 2026

L’essai vérifie le démarrage depuis les deux adresses du TTGO, la lecture
de la configuration après réduction de SPIFFS et le passage d’un HELLO par
une Heltec dont le dépôt figure désormais dans la table.

## Images et montage

Firmware `4.0.2RXT-OTA2.4-P2`, base `cc818ee` avec les changements P2.
Le client Python du dépôt utilise le pont USB F4MLV-2. GENATX (Heltec
V3.2) relaie vers BALEST (TTGO v2.1). Profil 433,775 MHz, SF12,
BW 125 kHz, CR 4/5. Les applications et les tables sont chargées par USB.

| Modèle | Build UTC | Octets du fichier | Marge en octets | SHA-256 |
|---|---|---:|---:|---|
| TTGO | 16:12:48 | 1 846 304 | 54 240 | `cc506ab0fe5123ddb74e8654651ff4b8d8cba9216e46dc24951f93c4b17cbe72` |
| Heltec | 16:12:24 | 1 783 392 | 182 688 | `0f8bab113f1a50e4c41820ef3a4bbe9bc0a6bc090e482498c1fa266129215d42` |
| QRP Labs | 16:13:12 | 1 798 864 | 167 216 | `4c423742064a83d847d6dc4f8e9fa164af8af071cf9dfcb627ba79ee43d35a07` |

## Résultats

- Sur le TTGO, les deux fichiers SPIFFS (4 601 octets) sont identiques
  après extraction de la nouvelle image de 64 Kio. Les deux démarrages
  montent SPIFFS et indiquent 1 900 544 octets par application et
  229 376 octets réservés au différentiel.
- La Heltec démarre sur app1. La console indique 1 966 080 octets par
  application, 262 144 octets de réserve en deux zones et deux emplacements
  de dépôt de 1 966 080 octets chacun. Les deux stations conservent
  leur identité, leur rôle radio et l’exigence de signature.
- Les deux réponses HELLO authentifiées contiennent le SHA-256 du binaire
  TTGO du tableau, avec `pending=false`. Entre les deux, l’outil ESP-IDF
  `otatool` sélectionne app1 sur le TTGO.

| Compteur HELLO | Application TTGO constatée sur USB | Adresse active reçue par LoRa | Prochain démarrage reçu par LoRa |
|---|---|---|---|
| 1798128900 | app0 | `0x10000` | `0x10000` |
| 1798129024 | app1 | `0x1e0000` | `0x1e0000` |

Sur ordinateur, le test C++ du dépôt accepte la dernière page, refuse
la première page de la réserve et écarte une reprise trop grande. Les
tests Python comparent les trois tables compilées aux CSV et contrôlent
le modèle et la longueur de chaque application.

## Limites

La QRP Labs a uniquement été compilée et contrôlée sur ordinateur.
Le changement de partition de démarrage a été commandé localement.
L’essai ne porte pas sur le transfert d’une application, le retour arrière
automatique, l’écriture physique du dépôt, l’application d’un différentiel
ou le stockage sur microSD. Voir le [guide de migration](../../LORA_OTA_GUIDE_fr.md#table-p2-en-essai-sur-le-banc).
