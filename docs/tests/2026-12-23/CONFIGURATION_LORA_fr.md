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
les 81 proposés par le panneau.
