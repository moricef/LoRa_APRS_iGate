# Configuration signée de GENATX par LoRa, 23 décembre 2026

GENATX a reçu un texte de 62 caractères en quatre commandes signées.
Après enregistrement et redémarrage, la relecture par LoRa a restitué
les 62 caractères à l’identique, espaces et casse compris.

## Banc et portée

- F4MLV-2, TTGO LoRa32 V2.1, firmware `4.0.2RXT-OTA2.3` du
  15 décembre à 17:14:15 UTC. GENATX, identité signée F4MLV-15,
  Heltec V3.2, firmware `4.0.2RXT-OTA2.3` du 23 décembre à 20:36:12 UTC
  vérifié par `?APRSV`. Base `644dc66` avec les changements locaux.
- Liaison directe avec chemin `RFONLY`, 433,775 MHz, SF12, BW 125 kHz,
  CR 4/5. Les réponses ont été relevées sur le TNC2 de F4MLV-2
  et dans son historique de réception.
- Graywolf `feature/dec406`, base `ef9f456d` avec les changements locaux.
  Le banc a appelé les fonctions JavaScript du panneau pour découper
  le texte et la clé publique, puis `ReserveEnvelope` de Graywolf pour
  signer chaque commande et réserver son compteur. Il a transmis les
  trames par TNC2 en attendant la réponse de GENATX avant chaque envoi.
  Le parcours par le navigateur, la file d’émission de Graywolf et les
  reprises après perte de trame restent à tester.

## Texte et réglage radio

Le statut était désactivé. Le texte d’essai était
`Le Carla Bayle au Test de Texte Mixte avec espaces 0123456789!`.
Les quatre commandes sur `beacon.statusPacket` ont donné une longueur
de 62 et une empreinte FNV-1a `732735AB`, identique à celle calculée
par Graywolf.

Le réglage `lora.power` est passé de 20 à 19 pour déclencher la procédure
de confirmation. Après `COMMIT`, une tentative de `CFG=CONFIRM` a reçu
`CFG RESTART FIRST`. La réponse à `RESTART` est arrivée à 20:43:14 UTC.
Après redémarrage, le fichier lu par la WebUI contenait le texte exact
et la valeur 19. La lecture par LoRa a renvoyé `lora.power=19`.
Les quatre extraits du texte relus aux décalages 0, 20, 39 et 58
ont permis une comparaison caractère par caractère. L’essai porte sur
la valeur configurée, sans mesure de la puissance émise.

## Retour automatique après dix minutes

Aucune confirmation n’a été envoyée pendant les dix minutes suivant le
redémarrage. À 20:53:15 UTC, la WebUI donnait encore 19 et un texte de
62 caractères. À 20:53:30, elle donnait 20 et un texte vide. Le SHA-256
du JSON complet de configuration, recalculé après tri des clés, était
identique à celui relevé avant l’essai. La station a ensuite répondu par
LoRa `lora.power=20`, `beacon.statusPacket=` et `CFG NOTHING TO CONFIRM`.
Ce retour a été observé pour une modification de puissance qui laissait
la liaison opérationnelle.

## Confirmation après redémarrage

Lors d’un second passage de 20 à 19, F4MLV-2 a reçu `CFG CONFIRMED`
après redémarrage de GENATX. La réponse figure dans les paquets reçus
par F4MLV-2. Une nouvelle confirmation a donné `CFG NOTHING TO CONFIRM`,
puis la lecture a donné `lora.power=19`.

## Clé opérateur

La signature était obligatoire et le premier emplacement contenait
déjà la clé de l’opérateur. Les deux parties de cette même clé publique
ont été envoyées sous l’identifiant 2 dans l’emplacement libre.
GENATX a confirmé la partie A, puis l’enregistrement de la clé.
Après redémarrage, `KEY=?` a renvoyé les deux identifiants avec
l’empreinte attendue et la politique `REQUIRED`. Après `KEY=2,CLEAR`,
la lecture radio a confirmé la présence de la seule clé initiale et
la politique `REQUIRED`. L’essai couvre l’ajout et le retrait dans
le second emplacement. La première installation sur station vierge et
la rotation vers une autre clé restent à vérifier.

## Contrôle d’accès et format

Les requêtes non signées `?CFG=LORA.TXFORMAT,1` et `?KEY=?` ont reçu
`AUTH REQUIRED`. La lecture signée `CFG=TXFORMAT,?` a renvoyé
`lora.txFormat=0`. L’écriture signée de 1 et sa relecture ont renvoyé
`lora.txFormat=1`. Ces vérifications couvrent les réglages cités parmi
les 81 proposés par le panneau à cette date ; `lora.rxActive` en a été
retiré le 24 décembre (commit `a254d19`), il en reste 80.

## Clés : remplacement, effacement et station sans clé

Le 23 décembre entre 21:58 et 22:06 UTC, mêmes cartes et même firmware.
Les commandes ont été signées par `ReserveEnvelope` de Graywolf et envoyées
par le TNC2 de F4MLV-2 (outil `tools/remote_config_bench/`), chaque commande
après la réponse à la précédente. Les clés des emplacements 2 sont des clés
Ed25519 générées pour l’essai.

| Commande | Réponse de GENATX |
|---|---|
| clé d’essai dans l’emplacement 2, id 2 | `KEY SAVED 2 2 bf79f9` |
| autre clé d’essai dans le même emplacement, id 3 | `KEY SAVED 2 3 244166`, puis `KEY=?` → `2=3 244166` |
| `KEY=2,CLEAR` | `KEY 1=1 9f67a0 2=-` |
| `KEY=1,CLEAR`, signature obligatoire | `KEY LAST KEY, SET REQUIRED,0 FIRST` |
| `KEY=REQUIRED,0` puis `KEY=1,CLEAR` | `KEY OPTIONAL`, puis `KEY 1=- 2=-` |
| `KEY=REQUIRED,1` sans clé | `KEY NO KEY INSTALLED` |
| clé de l’opérateur dans l’emplacement 1, id 1 | `KEY SAVED 1 1 9f67a0` |
| `KEY=REQUIRED,1` puis `KEY=?` | `KEY REQUIRED`, puis `KEY 1=1 9f67a0 2=- REQUIRED` |

L’empreinte `9f67a0` installée sur la station vide est celle de la clé de
Graywolf. L’état final est celui du début de l’essai.

## Parcours depuis le navigateur

Le 23 décembre entre 22:12 et 22:48 UTC, depuis le volet ⚡ de la
conversation avec GENATX, avec la file d’émission de Graywolf. Les commandes
partent avec le chemin `WIDE1-1,WIDE2-1` et un numéro de message ; GENATX
les acquitte avant de répondre.

| Action | Réponse de GENATX |
|---|---|
| Read `lora.txFormat` | `lora.txFormat=0` |
| Install signing key, emplacement 1 | `KEY 1 PART A OK`, puis `KEY SAVED 1 1 9f67a0` |
| Read keys | `KEY 1=1 9f67a0 2=- REQUIRED` |
| Confirm radio change | `CFG NOTHING TO CONFIRM` |
| Set `beacon.statusPacket` à `Essai Navigateur depuis Graywolf du 23 decembre` | quatre parties, puis `beacon.statusPacket LEN=47 FNV=70184A8E` |
| Set `beacon.statusPacket` vide | `beacon.statusPacket=` |

L’empreinte `70184A8E` est celle du texte saisi. Le texte long n’a été
reçu entier qu’après deux corrections de Graywolf (commit `dc59b1d6`) :
des parties de 41 caractères dépassaient les 67 caractères du message signé
dès que le compteur s’écrit sur deux chiffres, et la file d’émission ne
garde pas l’ordre des messages. Le panneau coupe maintenant le texte à
38 caractères et attend l’acquittement de chaque partie avant la suivante.
Une réponse acquittée par GENATX n’est pas arrivée lors d’un premier Read ;
Graywolf ne renvoie pas une commande déjà acquittée.

## Retour automatique après une coupure de liaison

Le 24 décembre, GENATX sur le firmware `a254d19` (build 10:08:37 UTC).
`lora.rxFreq` et `lora.txFreq` ont été passés de 433 775 000 à 433 900 000 Hz,
puis `COMMIT` (`New Config Saved, radio link after RESTART`) et `RESTART`
à 10:25:49 UTC. À 10:26:40, la WebUI indiquait 433 900 000 Hz pour les
deux fréquences et `?APRSV` envoyé sur 433,775 MHz est resté sans réponse.
Aucune confirmation n’a été envoyée. À 10:36:53, la WebUI indiquait de
nouveau 433 775 000 Hz, avec un SHA-256 du JSON complet de configuration,
après tri des clés, identique à celui relevé avant l’essai (`97b829b0…`).
GENATX a ensuite répondu par LoRa : `?APRSV`, `lora.rxFreq=433775000` et
`CFG NOTHING TO CONFIRM`. Le même jour, `CFG=LORA.RXACTIVE,?` a reçu
`CFG UNKNOWN`.

## Limites

Seuls `lora.txFormat`, `beacon.statusPacket`, `lora.power`,
`lora.rxFreq`, `lora.txFreq` et `beacon.beaconFreq` ont été essayés par
radio parmi les 80 réglages. Les autres ne sont vérifiés que par le test
hôte et la correspondance avec la WebUI. Le délai observé pour le retour
automatique, environ 11 minutes après le redémarrage, ne mesure pas la
précision du minuteur.
