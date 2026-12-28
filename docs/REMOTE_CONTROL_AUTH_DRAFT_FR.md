# Authentification des commandes distantes en LoRa APRS — brouillon

Statut : v1 en cours d'implémentation, **désactivée tant qu'aucune clé n'est installée**. Il s'agit
d'un protocole applicatif distinct transporté par messages LoRa APRS. Il ne
modifie ni le protocole LoRa APRS JSON ni RXT.

## Périmètre v1 validé — principe KISS

La première version reste volontairement minimale : une clé secrète aléatoire
par iGate, un seul contrôleur Graywolf, un compteur persistant, une commande
lisible en clair et un HMAC calculé par les bibliothèques cryptographiques
standard. Elle protège `?EM=ON/OFF`, `?TX=ON/OFF` et `?COMMIT`.
Les commandes `RXT=ON`, `RXT=OFF` et `RXT=?` exigent également une signature,
y compris lorsque l’authentification n’est pas configurée.
Dès son activation, ces commandes d'écriture non signées sont refusées.

La v1 ne comporte ni comptes multiples, ni certificats, ni synchronisation
temporelle, ni partage d'une clé entre plusieurs contrôleurs. La rotation
avancée des clés et la gestion multi-contrôleur restent hors périmètre.

## Fonctionnement actuel et périmètre

`src/query_utils.cpp` accepte les commandes privilégiées `?EM=ON/OFF`,
`?TX=ON/OFF` et `?COMMIT` si l'indicatif apparent de l'émetteur figure dans la
liste des gestionnaires. `src/station_utils.cpp` autorise aussi le joker final
`*` dans cette liste. Le réglage « RF uniquement » limite le transport, mais
n'empêche pas l'usurpation d'indicatif. Un ACK APRS confirme le transport, pas
l'authentification ni l'exécution de la commande.

La première étape devrait protéger ces commandes qui modifient l'état de
l'iGate. Les requêtes publiques en lecture seule (`?APRSV`, `?APRSP`,
`?APRSL`, `?APRSSR`) peuvent rester inchangées. Aucun mécanisme nouveau ne
doit être activé dans le firmware avant d'avoir validé le format, les vecteurs
de test, la persistance et la récupération.

## Propriétés de sécurité nécessaires

1. Le récepteur n'exécute qu'une commande destinée à son identité de contrôle
   **exacte**. Une copie adressée à un autre équipement échoue.
2. L'identité du contrôleur et de la cible, la version, l'identifiant de clé,
   le compteur et les **octets exacts de la commande** sont authentifiés
   ensemble. Le chemin TNC2, les marques de relais et les q-constructs
   APRS-IS peuvent changer en transit : ils ne sont pas signés.
3. Une trame enregistrée ne peut pas réexécuter sa commande, même après un
   redémarrage ou si plusieurs chemins RF en apportent des copies.
4. Une signature incorrecte, une clé inconnue, un compteur déjà consommé ou
   trop ancien, un message mal formé ou une action non autorisée ne changent
   rien. L'authentification précède l'appel aux traitements de commandes
   existants.
5. L'état anti-rejeu est enregistré **avant** l'exécution. Une coupure peut
   consommer un compteur sans exécuter la commande, mais ne doit jamais
   permettre de l'exécuter deux fois. Le contrôleur peut interroger l'état
   puis réessayer avec un nouveau compteur.
6. L'ACK APRS et le résultat applicatif authentifié sont distincts. Un ACK ou
   une mise en file TNC2 dans Graywolf ne prouvent pas la réussite de l'action.

## Mécanisme proposé

Utiliser une clé secrète propre à l'iGate et à son unique contrôleur Graywolf,
ainsi qu'un compteur alloué dans l'ordre croissant par l'émetteur. La RF peut
livrer plusieurs commandes dans le désordre : le récepteur conserve donc une
fenêtre anti-rejeu bornée au lieu d'imposer leur arrivée dans l'ordre strict.
Calculer un code d'authentification sur une enveloppe versionnée, définie octet
par octet et contenant les champs du point 2. HMAC-SHA-256 est le premier candidat ; la longueur de la signature
transmise et son encodage restent à fixer après examen de la sécurité et du
temps d'occupation radio. Il ne s'agit **pas** d'ajouter un simple code HOTP
à six chiffres : celui-ci ne serait pas lié à l'action demandée. Le compteur
évite de dépendre d'une horloge, tandis que le HMAC protège toute la commande.

### Format radio v1

Le corps du message APRS est :

```text
!RC1:A:<compteur-base36>:<commande>:<tag-base64url>
```

`A` est l'identifiant de clé v1. Le compteur est un entier non nul sur 64 bits,
en base 36 majuscule sans zéro initial. Les commandes de gestion admises sont
`EM=ON`, `EM=OFF`, `TX=ON`, `TX=OFF`, `COMMIT`, `RXT=ON`, `RXT=OFF` et `RXT=?`. Le tag contient les 12
premiers octets de HMAC-SHA-256, encodés en Base64URL sans remplissage, soit
exactement 16 caractères.

Les octets authentifiés sont concaténés dans cet ordre :

```text
"LORA-APRS-RC"
0x01
uint16_be(longueur contrôleur) || contrôleur exact
uint16_be(longueur cible)      || cible exacte
"A"
uint64_be(compteur)
uint16_be(longueur commande)   || commande exacte
```

Les chaînes sont leurs octets ASCII transmis, sans terminateur. Le chemin APRS,
les marques `*`, les q-constructs et le numéro de message APRS `{nnn` ne sont
pas signés, car ils peuvent changer en transit.

Vecteur v1 : clé Base64URL
`AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8`, contrôleur `F4MLV-2`, cible
`F4MLV-10`, compteur 71 (`1Z`), commande `TX=OFF`, tag
`OLkaJxyKIXBM9SrF`. Le corps complet est :

```text
!RC1:A:1Z:TX=OFF:OLkaJxyKIXBM9SrF
```

Conserver sur chaque équipement la clé, le plus grand compteur accepté et un
bitmap anti-rejeu de 64 bits. Le bit zéro représente le plus grand compteur et
les autres bits les 63 valeurs précédentes. Un compteur correctement
authentifié, encore jamais vu et situé dans cette fenêtre est accepté une seule
fois, même si un compteur supérieur est arrivé avant lui. Une valeur hors de
la fenêtre ou dont le bit est déjà positionné est refusée comme rejeu.
Les compteurs ne doivent ni boucler ni repartir à zéro
après redémarrage. L'émetteur enregistre son prochain compteur avant l'envoi ;
le récepteur enregistre l'état anti-rejeu complet avant d'agir. Ne pas partager
la clé avec une autre application d'opérateur.

Une copie peut recevoir la réponse « déjà acceptée », mais ne doit jamais
réexécuter la commande. Le résultat applicatif devrait identifier la demande
et distinguer « exécutée », « refusée » et « déjà acceptée ». Si le
contrôleur doit se fier à cette réponse, elle doit aussi être authentifiée.
La persistance et l'authentification des résultats restent à concevoir ; un
ACK APRS ordinaire ne les remplace pas.

### Resynchronisation du compteur (`RCC`) — 13 décembre 2026

Un contrôleur qui a perdu son compteur (base perdue, nouvelle fiche de clé)
enverrait des compteurs déjà acceptés par l'iGate, qui les ignore sans
répondre. L'iGate communique donc son plus haut compteur accepté à son
contrôleur autorisé, dans une réponse authentifiée :

```text
RCC <plus haut compteur accepté, base 36> <nonce> <étiquette>
```

L'étiquette est un HMAC-SHA-256 sous la clé de commande portant sur le domaine
ASCII `LORA-APRS-RCC`, un octet de version `1`, puis l'indicatif-SSID du
contrôleur, le `Config.callsign` de l'iGate et le nonce, chacun précédé de sa
longueur sur 2 octets gros-boutiens, et le compteur sur 8 octets
gros-boutiens ; tronqué à 12 octets et encodé en Base64URL sans remplissage
(16 caractères), comme les étiquettes de commande. Le marqueur ` *xy*` qui
termine toute réponse de l'iGate n'en fait pas partie.

La réponse est envoyée dans deux cas :

- à la requête non signée `?RCC <nonce>` (nonce : 1 à 13 caractères
  `0-9A-Z`), seulement si une clé est installée, si l'expéditeur est le
  contrôleur autorisé et si la requête ne vient pas d'APRS-IS alors que les
  commandes sont limitées à la RF ;
- d'elle-même, quand une commande signée (ordinaire ou `OTA=`) arrive avec un
  compteur inférieur d'au moins 64 au plus haut accepté. Cette commande n'est
  pas exécutée ; le nonce est son compteur, en base 36. Une répétition à
  l'intérieur de la fenêtre reste un doublon silencieux.

Le contrôleur n'accepte une réponse que si l'étiquette est valide et si le
nonce est l'un des siens, et il ne fait jamais que monter son compteur. Une
réponse authentique rejouée ne peut annoncer qu'un compteur réellement atteint
par l'iGate, ce qui ne change rien ; un compteur élevé falsifié est rejeté par
l'étiquette. Après une réponse spontanée, le contrôleur peut signer de nouveau
la commande refusée avec un nouveau compteur : elle n'a pas été exécutée. Il
ne doit pas renvoyer une commande simplement faute de réponse.

Implémentation : `REMOTE_AUTH::counterAnswer` (`src/remote_auth.cpp`), appelée
depuis `src/query_utils.cpp` et, pour les commandes `OTA=`, depuis
`src/rf_ota.cpp`. Graywolf `rxt-af58bd56` implémente le côté contrôleur.
Vérifié en RF le 13 décembre 2026 avec une TTGO : `?RCC` a reçu le compteur de
l'iGate, et une commande refusée au compteur 2 face à un iGate à 101 a reçu la
réponse, puis a été exécutée une fois au compteur 102.

## Déploiement et compatibilité

- Installer les secrets par une voie locale ou administrative de confiance,
  jamais par commande RF en clair. Ne pas les exposer dans les sauvegardes
  JSON, les journaux, les réponses GET de la WebUI, APRS-IS, RXT ou les
  diagnostics. Prévoir le remplacement et la récupération des clés.
- Désactiver les commandes protégées tant qu'aucune clé n'est installée.
  Décider si les anciennes commandes fondées sur le seul indicatif seront
  ensuite refusées : accepter les deux annulerait la protection.
- Maintenir la réception JSON sans émission automatique. Un événement JSON,
  même représentable en AX.25, n'autorise jamais une commande de gestion.
- Graywolf peut être le premier contrôleur grâce à son compositeur de messages
  et à son canal TX TNC2 autorisé, mais le format doit rester indépendant de
  Graywolf pour que d'autres applications puissent l'utiliser.
- Le destinataire d'un message APRS classique est limité à neuf caractères.
  Limiter l'identité de contrôle à cette longueur en v1, ou définir un
  datagramme de contrôle TNC2 distinct. Toutes les identités étendues ne
  tiennent pas dans le champ APRS historique.
- Vérifier les règles applicables au trafic de contrôle authentifié sur les
  bandes radioamateur avant le déploiement. Ce brouillon ne se prononce pas
  sur toutes les juridictions ni sur tous les codages envisagés.

## Tests nécessaires avant activation sur RF

Vecteurs indépendants émetteur/récepteur ; modification de l'action, de la
cible, de la source ou du compteur ; mauvaise clé ; copies reçues par deux
iGates ; livraison dans le désordre ; redémarrage à chaque étape de
persistance ; champs mal formés ou trop longs ; absence d'exécution sur le
seul ACK APRS ; résultats explicites ; comparaison exacte des identités
étendues ; taille et temps d'occupation maximaux selon le profil radio. Un
essai matériel doit confirmer qu'une commande n'est jamais exécutée deux
fois après réémission ou coupure d'alimentation.

## Décisions encore ouvertes après la v1

1. Retour, déduplication et affichage des résultats authentifiés.
2. Récupération d'un site inaccessible et rotation avancée des clés.
3. Migration de la liste actuelle des gestionnaires et du réglage « RF
   uniquement ».

Références : [RFC 4226 (HOTP)](https://www.rfc-editor.org/rfc/rfc4226) et
[RFC 2104 (HMAC)](https://www.rfc-editor.org/rfc/rfc2104).

## Activation RXT à distance

Dans Graywolf, signer `RXT=ON`, `RXT=OFF` ou `RXT=?` ; ne pas ajouter `?`
devant la commande à signer. La réponse est `RXT=ON` ou `RXT=OFF`. Le réglage
modifie immédiatement `rxtEnabled`, comme la WebUI : il autorise ou non
l’ajout des mesures locales aux paquets RF relayés éligibles. Le décodage
et la transmission des mesures déjà présentes restent actifs.

Le changement reste en RAM. Envoyer ensuite `COMMIT` signé pour sauvegarder
la configuration ; sans sauvegarde, le redémarrage recharge la valeur
enregistrée. Les commandes RXT non signées sont refusées, même pour un
gestionnaire et même sans clé configurée. La restriction RF uniquement
existante s’applique aussi aux commandes RXT.

La variante expérimentale OTA accepte en plus les commandes de profil
[documentées ici](proposals/LORA_OTA_BENCH_fr.md#commandes-aprs-authentifiées--premier-essai-radio).

## Essai radio par rafales (`TEST=`) — 26 décembre 2026

Pour vérifier si une station gêne d'autres équipements sur son site.
Commandes signées, acceptées uniquement par LoRa :

| Commande | Effet |
|---|---|
| `TEST=BURST` | Rafales de 5 s, silences de 10 s, 30 s au total |
| `TEST=BURST,<émission>,<silence>,<total>` | Mêmes rafales avec ces durées, en secondes ; rafale de 10 s et total de 300 s au plus |
| `TEST=BURST,<émission>,<silence>,<total>,<kHz>,<largeur>,<SF>` | Même essai sur une autre fréquence (en kHz), une autre largeur (`62`, `125`, `250` ou `500`) et un autre SF |
| `TEST=STOP` | Arrêt immédiat |
| `TEST=?` | État, temps restant et nombre de trames émises |

- **Émission :** puissance habituelle ; fréquence, SF et largeur habituels, ou
  ceux de la commande, à 10 MHz au plus de la fréquence d'émission habituelle et dans les
  limites de la puce. Les trames, de 48 octets ou de 255 sur les réglages
  rapides, contiennent l'indicatif, le nom tactique et un numéro ;
  leur type `3C FF 7C` n'est décodé par aucune station, donc elles ne sont ni
  relayées ni envoyées à APRS-IS. Une rafale n'attend pas que le canal soit
  libre.
- **Silences :** la station écoute sur son réglage habituel et accepte `TEST=STOP`, `TEST=?`, `TX=` et
  `RESTART`. Toute autre commande signée reçoit l'état de l'essai et n'est
  pas exécutée. Un silence complet suit chaque réponse. Un silence plus court
  que deux fois la durée d'une commande, plus une seconde, ne laisse pas
  passer `TEST=STOP` : la réponse porte alors `NO REMOTE STOP`, et l'essai ne
  s'arrête qu'à la fin prévue ou sur place.
- **Fin :** la station s'arrête seule à la fin de la durée totale. Rien n'est
  enregistré, un redémarrage ne relance donc pas l'essai.
- **Service :** relais, balises et trafic iGate sont suspendus, puis rétablis.
- **Refus :** mise à jour OTA en cours, mode éco, TX coupé. L'OTA par LoRa est
  refusée pendant l'essai.

## Diagnostic local et rôle digi — correction du 8 décembre 2026

Dans la branche OTA, les messages RF locaux sont traités même si le digi
et APRS-IS sont désactivés. L'authentification, les restrictions de gestion
et la protection contre les doubles exécutions restent inchangées. Ce
traitement n'autorise aucun relayage quand le digi est désactivé ; TX off
empêche toujours les émissions jusqu'à l'exécution d'un TX on autorisé.

`?APRSV` renvoie désormais la date et l'heure UTC du build, identiques au
champ **Build date** de la WebUI, à la place de l'ancienne date de version
fixe. Cette correction nécessite un nouveau firmware ; elle ne permet pas
de dater rétroactivement les anciens builds OTA2.3. Tests hôte et compilation
ne remplacent pas un essai radio de ce nouveau build.
