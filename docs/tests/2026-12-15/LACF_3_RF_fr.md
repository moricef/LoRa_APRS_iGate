# LACF 3.0.0-dev.2 — Essai radio du 15 décembre 2026

**26 cas vérifiés sur trois cartes.** BALEST a reçu les 26 trames émises
par F4MLV-2 et les 16 copies émises par GENATX. Dans les dix autres cas,
GENATX n’a émis aucune copie pendant la fenêtre d’observation.

## Montage et méthode

| Station | Carte | Rôle |
|---|---|---|
| F4MLV-2 | TTGO LoRa32 V2.1 | Émission |
| GENATX | Heltec WiFi LoRa 32 V3.2 | Réception et relais, mode 2 |
| BALEST | TTGO LoRa32 V2.1 | Réception indépendante, émission désactivée |

Profil commun à 434,100 MHz, SF7, BW 125 kHz, CR 4/5, puissance configurée
à 2 dBm. Le banc utilise une version instrumentée de
`4.0.2RXT-LACF3-dev.2` (`ae61208`, option `LACF_RF_TEST`). Une boucle USB
pilote les suites de test avec les fonctions radio et de relais du firmware.
GENATX ne relaie que la source d’essai. Les services réseau sont désactivés.

Les captures USB distinguent les octets reçus avant décodage, les paquets
livrés en TNC2 et les octets soumis à la radio pour émission. Pour chaque
cas, BALEST a reçu les mêmes octets que GENATX en direct et, lorsqu’il y a
eu relais, les mêmes octets que ceux émis par GENATX. La fenêtre de
contrôle dure 1,6 s à partir de la commande d’émission.

## Résultats

| Cas | Trames sources | Copies reçues | Observation |
|---|---:|---:|---|
| Deux balises successives | 2 | 2 | Les quatre octets de capacités sont présents sur la première et sa copie uniquement. |
| Positions, contenu PPM et destination échappée | 4 | 4 | Les deux positions, la destination directe `APLRT1` et la destination échappée `APXYZ9` sont restituées. |
| Message et accusé de réception APRS | 2 | 2 | GENATX n’ajoute aucun tuple RXT. |
| Chemins `WIDE2-2` et `WIDE1-2` | 2 | 1 | Le premier devient `GENATX*,WIDE2-1`. Le second est livré littéralement, sans relais. |
| Tuple RXT antérieur incomplet | 1 | 1 | Les quatre octets sont conservés dans la trame binaire. |
| Modèle 1 inconnu ou code de destination 100 inconnu | 2 | 2 | Le relais conserve le contenu protégé. Aucune livraison TNC2 sur GENATX ou BALEST. |
| Trames invalides | 7 | 0 | Les deux stations refusent les sept trames sans livraison TNC2. |
| Types `3C FF 01` et `3C FF 02` | 2 | 2 | Chaque copie garde son type et son contenu APRS. Le type 01 transporte aussi le RXT du relais. |
| Limite de 255 octets | 4 | 2 | Les quatre trames sont décodées en direct. Deux copies tiennent dans la limite. |

Les dix premiers cas utilisent l’encodeur du firmware. Les quatre valeurs
du champ `kind` du type 03 sont couvertes, avec et sans position, en clair
et en PPM. Les dix trames sont identiques à celles produites par la
référence Python `hb3` de la proposition `c6f91d6`. Les autres cas utilisent
l’injection d’octets par USB, sauf le type 02 produit par l’encodeur natif
draft 0. Le contrôle des copies de type 03 reprend le tuple mesuré par le
relais et vérifie le chemin, les octets protégés, le CRC et le bloc RXT.

### Première balise reçue par BALEST

Le paquet source est `F4MLV-2>APLRG1,WIDE1-1:>LACF3 TEST CAP A`.
Les deux lignes donnent la réception directe (35 octets) puis la copie
(44 octets). Le mot de capacités `20 24 84 00` et le CRC `06 BF` sont
inchangés.

```text
3cff0310822966f0700009802024840006bf3e4c414346332054455354204341502041
3cff0318822966f07000a02b8a8578802024840006bf3e4c4143463320544553542043415020412e481a2481
```

### Déplacement de l’astérisque

Un saut antérieur est simulé dans la trame injectée. Le chemin passe de
`F4MLV-16*,WIDE2-1` à `F4MLV-16,GENATX*`. La fonction générique
`hb3.relay` garde les deux astérisques. Pour ce cas, le contrôle applique
la règle de chemin de l’iGate, comme le permet `hb3_relay_to`.

En comptant les indices du chemin depuis zéro, le tuple incomplet
`32 5D 7F 0A` reste associé à l’élément d’indice 0. Il est absent du texte
livré. GENATX ajoute `2E 48 19 23` à l’indice 1. Le masque final vaut `83`.

### Refus et limite de taille

Les sept trames ont un CRC radio valide. Les défauts injectés sont une
altération du contenu dans trois contextes (modèle connu, modèle inconnu,
destination inconnue), un CRC calculé sans le préfixe `3C FF 03`, le code
de destination réservé 126, un `WIDE1-2` compact interdit et un bloc RXT
privé de son dernier octet.

Pour le chemin testé, remplacer `WIDE1-1` par `GENATX*` coûte quatre
octets. Un premier tuple et son masque en occupent cinq de plus.

| Taille reçue par GENATX | Résultat observé sur BALEST après relais |
|---:|---|
| 246 octets | 255 octets avec le tuple de GENATX |
| 251 octets | 255 octets sans ajout de tuple |
| 252 ou 255 octets | Aucune copie, refus de relais enregistré sur GENATX |

## Portée

L’essai couvre un saut radio réel sur un seul profil. Il ne mesure ni
la portée, ni le taux de perte en exploitation, ni la précision des
mesures RXT. Le renouvellement horaire des capacités, les services réseau
et les cartes QRP Labs restent à vérifier séparément.

[Contrôles sur ordinateur et compilation du 14 décembre](../2026-12-14/LACF_3_DEV2_fr.md)
