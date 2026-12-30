# LACF 3.0.0-dev.2 — Essai radio du 15 décembre 2026

[English](LACF_3_RF.md)

**26 cas vérifiés sur trois cartes.** BALEST a reçu les 26 trames émises
par F4MLV-2 et les 16 copies émises par GENATX. Dans les dix autres cas,
GENATX n’a émis aucune copie pendant la fenêtre d’observation.

## Première série à un relais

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

### Résultats de la première série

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

## Deux relais successifs

Pour cette série, le banc instrumenté de la même révision conserve le
profil SF7. BALEST entend la source directement. La boucle de test ne
l’autorise à traiter pour le relais que la copie portant `GENATX*`.
F4MLV-2 reçoit les deux copies et permet la comparaison des octets.
Cette sélection impose l’ordre des relais.

| Paquet | F4MLV-2 | GENATX | BALEST | Résultat final |
|---|---:|---:|---:|---|
| 03, statut en clair | 34 | 43 | 51 | Deux tuples RXT |
| 03, statut PPM | 40 | 49 | 57 | Deux tuples RXT |
| 03, message APRS | 41 | 45 | 49 | Aucun tuple RXT |
| 02, natif draft 0 | 31 | 40 | 48 | Type 02 conservé |
| 01, texte | 52 | 59 | 63 | Type 01 conservé |

Tailles en octets, préfixe compris. Pour les cinq paquets, le chemin
évolue de `WIDE1-1,WIDE2-1` à `GENATX*,WIDE2-1`, puis `GENATX,BALEST*`.
Les trois trames de type 03 conservent les octets protégés et leur CRC.

Exemple reproductible du premier statut, dans l’ordre des émissions.

```text
3cff0320822966f07000091100b45a3e4c41434633205445535420434841494e2041
3cff0328822966f07000a02b8a85781100b45a3e4c41434633205445535420434841494e204138481a2481
3cff0328822966f07000802b8a8578a00c67ea4c00b45a3e4c41434633205445535420434841494e204138481a245144082283
```

En comptant depuis zéro, `38 48 1A 24` reste associé à GENATX à l’indice 0.
BALEST ajoute `51 44 08 22` à l’indice 1. Le masque passe de `81` à `83`.

## Durée en SF12

F4MLV-2 émet chaque paquet une fois dans chacun des trois formats, sans
relais, à 434,100 MHz, SF12, BW 125 kHz, CR 4/5. Les deux autres cartes
restituent le même texte pour les trois formats. L’en-tête TNC2 commun
est `F4MLV-2>APLRG1,WIDE1-1:`. Les champs d’information sont, dans l’ordre
du tableau,

```text
>OK
>LoRa APRS iGate on the hill TEST LACF3
!4251.00N/00135.00E>LoRa APRS iGate on the hill TEST
```

| Paquet | Texte 01 | Natif 02 | LACF 03 | Gain 03 sur 01 | Gain 03 sur 02 |
|---|---:|---:|---:|---:|---:|
| Statut court | 29 o · 1 651 ms | 18 o · 1 323 ms | 17 o · 1 323 ms | 19,9 % | ≈ 0 % |
| Statut long | 65 o · 2 798 ms | 44 o · 2 143 ms | 35 o · 1 815 ms | 35,1 % | 15,3 % |
| Position commentée | 78 o · 3 290 ms | 47 o · 2 307 ms | 37 o · 1 979 ms | 39,8 % | 14,2 % |

Le chronomètre entoure `radio.transmit()`, hors attente du canal.
Les pourcentages utilisent les mesures en microsecondes. Les durées incluent
le traitement du pilote. Elles dépassent de 4,3 à 4,9 ms le temps d’antenne
calculé pour ces neuf longueurs avec un préambule de huit symboles, un
en-tête explicite, le CRC radio et l’optimisation bas débit. Sur ce profil,
le calcul en microsecondes est `32768 × (20,25 + 5 × ceil((8N − 4) / 40))`
pour N octets. Les trames de 17 et 18 octets utilisent le même nombre de
symboles.

Sur cette TTGO, le changement de SF seul dans le banc met à jour le registre
d’optimisation bas débit sans actualiser la variable `ldroEnabled` utilisée
par `getTimeOnAir()` de RadioLib 7.6.0. Les valeurs de cette fonction sont
donc écartées. Le firmware complet configure aussi la bande passante.

## Firmware complet sur BALEST

Le binaire TTGO de 1 953 712 octets du 14 décembre, sans
`LACF_RF_TEST`, a reçu les trois formats sur le profil SF7 du banc.
La WebUI propose **Tx frame format** → **LACF 3.0.0-dev.2 (RF test only)**.
La valeur 3 et les paramètres radio enregistrés ont été relus après
redémarrage.

- Les trois paquets sont restitués à l’identique sur TCP TNC2 et dans
  `/received-packets.json` après décodage des entités HTML.
- Un CRC invalide et un modèle inconnu ne produisent aucune entrée
  supplémentaire sur ces deux interfaces.
- Pour la copie de GENATX, les quatre mesures de la ligne TNC2 et de
  `/rxt.json` concordent (−74 dBm, +12,5 dB, −445 Hz, 166 ms).
- Dans le sens TNC2 vers radio, F4MLV-2 et GENATX reçoivent les octets
  prédits par la référence Python, y compris après redémarrage de BALEST.

La requête HTTP de sauvegarde a expiré côté client. Le contrôle porte sur
les réglages relus et le comportement de la radio après redémarrage.
La réception de la réponse HTTP de confirmation reste à vérifier.

## Interopérabilité avec le codec Tracker

Le portage Tracker `c10b26b9` a été compilé pour `ttgo_t_deck_plus_433`
et `ttgo-t-beam-v1_2`. Son adaptateur exécuté sur ordinateur a restitué
les 14 495 paquets TNC2 du corpus. Il décode les 546 trames valides du
fichier `vectors_hb3_v2.txt` et rejette les 51 trames invalides ainsi que les
537 trames dev.1 des fichiers de contrôle.

F4MLV-2 a transmis les octets préparés par cet adaptateur avec la
destination échappée `APLVGL` et les quatre octets de capacités. Ces octets
correspondent à la référence Python. BALEST a livré sur TNC2 le paquet
direct puis la copie relayée par GENATX. L’adaptateur a décodé cette copie
avec son tuple RXT, puis la réponse radio de BALEST recueillie séparément
par F4MLV-2 et GENATX.

Les deux firmwares partagent le même codec C. Cet essai utilise le portage
Tracker sur ordinateur et la radio d’une TTGO ; le T-Deck physique est
traité dans la section suivante.

## T-Deck physique

F4MLV-7, T-Deck Plus 433, build `2.13.1+dev-LACF3d2` (`7af28164`, avec
la cartographie raster locale), `Tx frame format` LACF. F4MLV-2 en iGate
et GENATX en relais (mode 2) portent le firmware complet
`4.0.2RXT-LACF3-dev.2` (`b5edf0d`), relié à Graywolf par TNC2 pour
F4MLV-2. Profil 434,100 MHz, SF12, BW 125 kHz, CR 4/5, 20 dBm, cartes à
environ un mètre. Les consoles USB des trois appareils sont enregistrées.

| Échange | Trame LACF | Équivalent texte | Résultat |
|---|---:|---:|---|
| Balise de F4MLV-2 (`kind=3`) | 59 o | 76 o | Décodée par le T-Deck ; station affichée sur la carte |
| Balise Mic-E du T-Deck | 36 o | 50 o | Décodée par F4MLV-2 et GENATX, puis relayée |
| Message de Graywolf au T-Deck | 44 o | 58 o | Affiché sur le T-Deck, direct puis relayé |
| Accusé du T-Deck | 37 o | 51 o | Reçu par Graywolf, message marqué acquitté |
| Message du T-Deck à Graywolf | 47 o | 61 o | Reçu par Graywolf |
| Accusé de Graywolf au T-Deck | 37 o | 37 o | Reçu par le T-Deck, réémissions arrêtées |

La copie de la balise du T-Deck relayée par GENATX porte le tuple de
GENATX à l’indice 0 (`48 3D 36 1E`, masque `81`). Le T-Deck reçoit cette
copie avec son bloc RXT. Les copies des messages et des accusés n’ont pas
de tuple.

Graywolf n’accuse réception d’un message reçu par TNC2 qu’avec l’option
`-tnc2-autoack` ; sans elle, ni Graywolf ni F4MLV-2 n’émettent d’accusé.
Avec l’option, les accusés suivent la forme reply-ack (`ackMM}AA`).

La carte est restée ouverte de 12:42 à 13:08 UTC avec une balise de
F4MLV-2 toutes les deux minutes. Aucun redémarrage n’a été enregistré
entre 12:22 et 13:08 UTC. À chacune des cinq ouvertures suivant la
première, la cartographie trouve 1 968 Ko de PSRAM libres après allocation
de ses 2 304 Ko ; la DRAM libre avant ouverture reste entre 102 203 et
102 787 octets, plus grand bloc 31 744 octets. La première ouverture
laissait 2 362 Ko de PSRAM et 109 979 octets de DRAM ; cet écart ne s’est
pas reproduit aux cycles suivants.

Limites de cette série. Un message du T-Deck émis pendant la balise de
GENATX n’a pas été reçu ; le Tracker émet sans attendre que le canal soit
libre. Un accusé émis par F4MLV-2 n’a pas été reçu par le T-Deck, sans
collision visible dans les consoles ; la réémission suivante a abouti.
L’affichage de l’acquittement sur le T-Deck et l’abandon d’un numéro
reply-ack déjà acquitté ont été vérifiés avec un build d’essai qui ajoute
la correction `bea75b75` (branche `fix/message-ack`) au build ci-dessus.
Le répéteur du Tracker n’a pas été activé.

## Portée

Les trois cartes sont à portée directe sur le banc. Ces séries ne mesurent
ni les pertes en exploitation, ni la précision des capteurs, ni la durée
moyenne sur un réseau. La sélection des relais, le renouvellement horaire
des capacités, les services externes et les cartes QRP Labs restent à
évaluer en conditions d’exploitation.

[Contrôles sur ordinateur et compilation du 14 décembre](../2026-12-14/LACF_3_DEV2_fr.md)
