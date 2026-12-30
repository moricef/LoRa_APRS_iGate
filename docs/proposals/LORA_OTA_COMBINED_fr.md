---
title: "Mises à jour du firmware par LoRa : une approche combinée"
subtitle: "Proposition du 7 novembre 2026, état au 30 décembre 2026 (OTA2.13 publiée)"
lang: fr-FR
geometry: margin=2cm
---

[English version](LORA_OTA_COMBINED.md)

## Résumé

Le transfert par pages à travers un relais et les mises à jour entre voisins
directs, pilotées par l’opérateur, sont disponibles. Une station de 8 Mo peut
aussi stocker et servir une image destinée à un autre modèle de carte. Les
rapports d’avancement sur le profil normal et le manifeste signé par
l’opérateur sont dans les pré-versions du 15 décembre. La
[pré-version du 24 décembre](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.4-20261224)
modifie aussi par LoRa les réglages de la WebUI et les clés de signature de
l’opérateur. La
[pré-version du 25 décembre](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.6-20261225),
OTA2.6, installe aussi un correctif signé, créé et envoyé par Graywolf :
essais avec une [Heltec V3.2 en direct](../tests/2026-12-25/DELTA_APPLICATION_fr.md)
et une [TTGO en table P2 par un relais](../tests/2026-12-25/DELTA_RELAIS_fr.md).
Les campagnes pilotées par Graywolf et l’envoi groupé d’une image sont publiés
depuis l’OTA2.8. La version actuelle est
l’[OTA2.13](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.13-20261230).

**Limite principale.** Dans les versions publiées, une station ne peut servir
une image que si le contrôleur et la cible s’entendent aussi directement. Pour
une cible hors de portée du contrôleur, il faut le transfert relayé, où le
contrôleur envoie toute l’image. Le service à travers un ou plusieurs relais, les campagnes qui avancent de
proche en proche, l’envoi de pages compressées par Graywolf et le refus des
versions plus anciennes sont écrits sur des branches de développement (OTA2.14)
et testés sur ordinateur seulement, pas encore par radio.

P2 reste expérimentale. Le mécanisme actuel de mise à jour par radio ne peut
pas modifier la table de partitions : les sites conservent donc leur table
installée jusqu’au prochain flash sur place.

## Réalisé au 30 décembre 2026

- **Mises à jour servies par une station.** L’option **Served by** de Graywolf
  permet à l’opérateur de choisir une station qui sert à un voisin direct
  l’image qu’elle exécute ou une image de son dépôt. L’opérateur choisit chaque
  saut. Le contrôleur doit lui aussi entendre la cible et en être entendu.
- **Dépôt d’images.** Les cartes de 8 Mo prises en charge utilisent les 4 Mio
  supérieurs de la flash avec la table de partitions actuelle. Elles peuvent
  stocker et servir une image d’un autre modèle de carte sans l’installer. Un
  essai sur banc du 13 décembre a vérifié une image servie depuis le dépôt
  d’une Heltec V3.2 vers une TTGO LoRa32 V2.1, avec le contrôle du SHA-256 par
  la cible, l’activation par radio et la confirmation du démarrage. L’essai
  portait sur cette liaison directe.
- **Autorisation.** La station qui sert l’image fournit les octets. Graywolf
  autorise la cible et l’image par son SHA-256, et signe l’activation. Le
  manifeste signé par l’opérateur (Ed25519) est dans la
  [pré-version du firmware du 15 décembre](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.3-20261215) :
  une station qui l’exige refuse toute image que l’opérateur n’a pas signée,
  quelle que soit la station qui fournit les octets, et contrôle de nouveau la
  clé à la reprise, à l’activation et à la réactivation. Validé sur le banc le
  14 décembre 2026, y compris pour une mise à jour servie depuis un dépôt.
- **Réglages et clés par LoRa.** Le firmware accepte depuis l’OTA2.4 des commandes signées `CFG=` pour 80 réglages de la
  WebUI, et des commandes `KEY=` qui installent, remplacent ou retirent une clé
  de signature de l’opérateur et fixent la politique de signature, pour éviter
  un déplacement sur un site distant. Ces commandes ne sont acceptées que par
  LoRa. Une modification de la liaison radio est retenue jusqu’au redémarrage
  et s’annule d’elle-même après 10 minutes sans confirmation. Le panneau
  **Remote settings** de Graywolf les envoie. Validé sur le banc les 23 et
  24 décembre 2026, y compris le retour automatique après un changement de
  fréquence qui coupait la liaison.
- **Tables de partitions P2 (expérimentales).** Des builds optionnels
  réservent la place d’un correctif et déclarent le dépôt d’images dans la
  table. La TTGO a démarré depuis ses deux emplacements d’application, avec la
  Heltec V3.2 comme relais ; la table de la QRP Labs a seulement été compilée.
  Voir le [compte rendu](../tests/2026-12-24/PARTITIONS_P2_fr.md).
- **Mises à jour différentielles.** Graywolf crée et signe un correctif, et la
  station reconstruit l’image complète dans son emplacement inactif. Elle
  vérifie d’abord la signature et l’image qu’elle exécute, et n’active le
  résultat que si son SHA-256 est celui du manifeste signé. L’OTA2.6 a été
  installée ainsi depuis la fenêtre de Graywolf, sur une Heltec V3.2 en direct
  et sur une TTGO en table P2 à travers un relais. Voir le
  [compte rendu](../tests/2026-12-25/DELTA_FENETRE_OTA26_fr.md). Les cartes de
  8 Mo n’ont pas besoin de la table P2, la TTGO si. Le 26 décembre, un
  correctif a aussi été installé sur cette TTGO à travers deux relais, après
  des corrections dans Graywolf postérieures à la pré-version `rxt-74212ff9`.
  Voir le [compte rendu](../tests/2026-12-26/DELTA_CHAINE_fr.md).
- **Campagnes et envoi groupé.** Graywolf met plusieurs stations à jour l’une
  après l’autre : accord de chaque station, créneau horaire facultatif, arrêt à
  la première erreur, pause possible, confirmation et retour arrière inchangés.
  Il peut aussi envoyer une image complète une seule fois à un groupe de deux à
  quatre stations en liaison directe, avec réparation des pertes par parité
  (firmware OTA2.8). Essai par radio avec deux stations : voir le
  [compte rendu](../tests/2026-12-26/DIFFUSION_GROUPE_fr.md).
- **Vérification de la base du différentiel.** Graywolf compare le SHA-256 de
  la base signée à celui de l’image en cours, renvoyé par le `HELLO`
  authentifié. Sur le banc, à travers un relais, une base différente a été
  refusée et la base identique a été vérifiée. Voir le
  [compte rendu](../tests/2026-12-24/BASE_DIFFERENTIEL_fr.md).
- **Autres commandes.** Le redémarrage signé est disponible. La
  [pré-version de Graywolf](https://github.com/moricef/graywolf/releases/tag/rxt-af58bd56)
  conserve les compteurs de commande par clé et peut se resynchroniser avec les
  stations équipées du
  [firmware du 13 décembre](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.3-20261213).

Les transferts servis par une station demandent deux liaisons radio directes
avec la cible : celle de la station qui sert et celle du contrôleur, qui envoie
lui-même les commandes signées, l’activation et la confirmation. Dans
les versions publiées, Graywolf refuse **Served by** si un relais est réglé, et
une station occupée à relayer refuse de servir. Le transfert d’origine, du contrôleur vers la cible, accepte un relais,
mais n’utilise pas le dépôt d’images de ce relais. La TTGO de 4 Mo n’a pas de dépôt d’images
avec la table actuelle. Son lecteur microSD reste une piste à étudier.

## Premiers résultats de banc des transferts relayés

Banc, TTGO LoRa32 V2.1 avec SX1278, contrôleur → un relais → cible, même site.

| Fonction | État |
|---|---|
| Transfert par pages de 4 Ko, acquittements par bitmap, cache de réparation dans le relais | Validé : image complète à travers un relais |
| Reprise depuis la flash après un reset de la cible, un redémarrage du relais ou une coupure de courant | Validé sur des transferts courts |
| Profil rapide temporaire (BW500/SF7) par commande signée, retour automatique à l’expiration du bail | Validé |
| Activation par une commande signée distincte, confirmation par radio après le démarrage, sinon retour arrière | Validé (images non compressées) |
| Routes du relais et de la cible fixées par commandes APRS signées (`OTA=RELAY,<cible>`, `OTA=VIA,<relais>`) | Validé : les deux routes fixées par radio, transfert relayé démarré avec la nouvelle clé de route, 241 Ko écrits puis interruption volontaire |
| Image installée localement (page web ou USB) acceptée au démarrage ; les images activées par radio attendent toujours la confirmation par radio | Validé sur la carte relais |
| Pages compressées : chaque page de 4 Ko compressée séparément, décodée sur la cible avant l’écriture | Échantillon de 64 Ko à travers le relais, SHA-256 décodé vérifié sur la cible ; image complète réduite de 27 % (1 298 854 octets au lieu de 1 778 688) |

Dans les versions publiées, Graywolf n’envoie pas de pages compressées : il
transmet l’image complète sans compression, ou un correctif. La branche de
développement les envoie ; les quatre images OTA2.13 sont alors réduites à
environ 74 % de leur taille. Le dépôt peut aussi les garder compressées et les
servir ainsi ; cette dernière fonction n’a été testée que sur ordinateur.

Cette série d’essais ne couvrait pas l’activation d’une image compressée, les
transferts relayés sur ESP32-S3 / SX1262, les relais multiples, la portée ni le
fonctionnement sur un canal APRS chargé.

## Couches de l’approche combinée

| Couche | Proposition | État |
|---|---|---|
| Transport vers une station | Le transfert par pages ci-dessus | Essayé sur le banc et sur un réseau en service |
| Contenu | Différentiel (detools/bsdiff, puis xz avec un dictionnaire de 8 Ko) pour l’application ; codec et modèle envoyés entiers ; pages compressées en repli pour une image complète | Différentiel installé par radio sur une Heltec V3.2 et une TTGO en table P2 ; codec et modèle séparés non réalisés ; pages compressées décodées par le firmware, envoyées par Graywolf sur la branche de développement seulement |
| Organisation du firmware | Application, modèle et codec dans des partitions séparées, chacune en deux copies A et B | À convenir |
| Autorisation | Paquets signés par l’opérateur ; changements de profil demandés uniquement par des distributeurs autorisés | Manifeste signé (Ed25519, deux emplacements de clé par station) validé sur le banc ; clés remplaçables par radio avec `KEY=` depuis l’OTA2.4 ; refus des versions plus anciennes sur la branche de développement seulement |
| Plusieurs stations à la fois | Diffusion avec réparation par parité, à côté du transfert acquitté | Essayée sur banc avec deux stations |

### Tailles de correctifs mesurées

| Changement entre deux builds | Correctif | Outil |
|---|---:|---|
| Libellé de page web seul | 46,5 Ko (2,6 % de l’image) | xdelta3 |
| Ajout de la décompression des pages | 203 Ko (11,3 %) | xdelta3 |
| 17 lignes ajoutées | 20,6 Ko | detools + xz |
| PPM sur texte entier vers LACF 2.0 | 302 Ko | detools + xz |

L’essentiel d’un correctif vient du code qui se déplace : la même source
compilée deux fois diffère de 495 octets. Garder le modèle et le codec hors de
l’application est ce qui limite la taille des changements de format.

P2 réserve la place suivante pour un correctif :

| Carte | Place réservée |
|---|---|
| TTGO LoRa32 V2.1 (4 Mo) | Une zone de 224 Kio |
| Heltec V3.2, QRP Labs (8 Mo) | Deux zones séparées de 128 Kio |

Aucun code ne réunit les deux zones : un correctif doit donc tenir dans une
seule. Les correctifs de 203 Ko et 302 Ko ci-dessus dépassent 128 Kio, et celui
de 302 Ko dépasse aussi la zone de la TTGO. Sur les cartes de 8 Mo, le code
actuel n’utilise donc pas ces zones : le correctif va dans un emplacement du
dépôt d’images. Si un correctif ne tient pas, il faut envoyer l’image complète.

## Deux façons de mener une campagne

**Pilotée.** Disponible si le contrôleur entend aussi directement chaque cible. L’opérateur met à jour un
premier digipeater, puis lui demande de servir une station qu’il entend bien.
Dans les versions de développement du 14 décembre, la station qui sert l’image
revient brièvement au profil normal, à une limite de page, environ une fois par
minute. Elle indique les octets écrits et les blocs retransmis, puis reprend le
transfert. Elle signale aussi la fin ou l’échec. Pendant ce temps, le
contrôleur peut traiter le trafic APRS ordinaire. Les combinaisons plus
anciennes continuent de surveiller le canal de transfert.

Le 14 décembre, une Heltec V3.2 a servi depuis son dépôt une image TTGO de
1 806 144 octets. Graywolf a accepté 17 rapports signés, rapport final compris.
Après 150 secondes sans rapport valide, le contrôleur a écouté brièvement
l’acquittement de page signé de la cible. Il a repris son service normal en
moins de 1,2 seconde les trois fois. La réception APRS a continué pendant le
suivi. Graywolf a vérifié l’image installée après le redémarrage.

Le transfert de l’image, vérification comprise, a pris 26 min 27 s, contre
22 min 52 s le 13 décembre avec les mêmes profils. Le second passage comportait
121 blocs retransmis. Ces essais ne permettent pas d’isoler le coût des
rapports.

**Depuis Graywolf.** Disponible depuis la version `rxt-638f9df8` (voir plus haut).
L’accord de chaque station est une case de ses réglages OTA dans Graywolf, pas
un réglage de la station elle-même. Le profil de transfert de chaque station est celui
de ses réglages.

**Sur un iGate seul (idée, hors du chantier actuel).** Un iGate alimenté par MQTT ou Wi-Fi reçoit un
paquet signé et une campagne : stations, créneaux horaires et seuils de SNR
tirés des tuples RXT et de la table des voisins (SF7, SF9 ou SF10 selon la
liaison). Il procède seul et rend compte.

Garde-fous des campagnes automatiques :

- chaque station donne son accord par un réglage ;
- le nombre de digipeaters absents du canal APRS en même temps est limité ;
- arrêt à la première erreur ;
- pause et abandon possibles à tout moment par l’opérateur ;
- la confirmation du démarrage et le retour arrière restent inchangés.

### Deux droits distincts

La signature de paquet proposée et l’autorisation de demander un changement de
profil sont distinctes. La station qui sert l’image n’a déjà besoin d’aucune
clé de commande de la cible pour servir l’image que le contrôleur a autorisée.

## La table de partitions

Les emplacements d’application proposés font 1 664 Ko chacun. Le build actuel
capable de mise à jour fait 1 785 765 octets : il n’y tient qu’une fois le
modèle et le codec sortis de l’application ; l’application seule est estimée,
et non mesurée, à environ 1 450 Ko. Les tailles, la limite du modèle et
l’interface du module doivent être convenues avant la première version qui les
utilise, et avant que des sites destinés à devenir inaccessibles reçoivent un
firmware.

## Retour de terrain, 9 décembre 2026

Jon N7UV a effectué un transfert relayé sur son propre réseau et soulevé les
points ci-dessous. Ils confirment la campagne pilotée décrite plus haut et
ajoutent trois éléments.

**Disponibilité.** Le relais ne transmet pas trame par trame : il met en cache
une page de 4 Ko reçue du contrôleur, puis la transmet à la cible et la répare.
Mais pendant un transfert relayé, le contrôleur, le relais et la cible restent
tous sur le profil de transfert pendant toute l’opération : le relais et la
cible cessent donc tous deux de servir leurs usagers pendant toute sa durée. Un
transfert A → B, puis plus tard B → C, demande à peu près le même temps
d’antenne, puisque chaque octet franchit de toute façon les deux sauts, mais C
reste en service pendant la première moitié. Avec une image envoyée une fois de
A vers B, puis servie par B à plusieurs voisins, on économise aussi du temps
d’antenne.

**Deux usages, deux méthodes.** Diffuser une nouvelle version : chaque station
confirmée devient une source pour ses voisins directs, étape par étape, selon
les décisions de l’opérateur. B peut servir l’image qu’il exécute ou, sur une carte de 8 Mo, une image de son
dépôt. Dans les versions publiées, cette diffusion s’arrête aux stations que
le contrôleur entend directement. Envoyer une image particulière à une station hors de
portée du contrôleur : le transfert relayé existant.

**Dépôt d’images.** Un relais pourrait aussi conserver une image qu’il
n’exécute pas, pour un autre modèle de carte, et la servir sans l’installer. Il
faut pour cela environ 1,8 Mo. Avec la table actuelle de 4 Mo (deux
emplacements d’application de 1 920 Ko, SPIFFS de 128 Ko, coredump de 64 Ko),
la seule place est l’emplacement inactif du relais, qui contient sa propre mise
à jour et son point de reprise. Les variantes TTGO ont un lecteur microSD. QRP
Labs ne publie pas la taille de la flash de la LightGateway Plus. Le
10 décembre 2026, Jon N7UV a lu l’une de ses cartes par USB : 8 Mo de flash,
avec notre table de partitions (deux emplacements d’application de 1 920 Ko à
partir de 0x10000, SPIFFS à 0x3D0000, coredump à 0x3F0000) et les 4 Mo
supérieurs (4 194 304 octets) inutilisés. La Heltec V3.2 (ESP32-S3FN8) a elle
aussi 8 Mo. Seule la TTGO a 4 Mo.

**Droits.** Fournir les octets et autoriser une mise à jour restent séparés,
comme dans « Deux droits distincts » : le contrôleur autorise une cible et une
image (SHA-256), la station qui sert l’image ne fournit que des données, et
l’activation sur la cible reste signée par le contrôleur. Dans un transfert relayé, ces commandes signées passent par le relais. Pour une
image servie par une station, ce passage n’existe que sur la branche de
développement : dans les versions publiées, la cible doit être à portée directe
du contrôleur. Vérifier le SHA-256 seul n’autorise rien.

**Tailles des différentiels sur les builds OTA2.3 publiés (TTGO, xdelta3 -9).**
Elles dépassent les « quelques dizaines de Ko » espérées :

| Changement | Correctif |
|---|---:|
| Builds du 26 novembre → 8 décembre | 87 Ko |
| 8 décembre → 9 décembre (une fonction du chemin de retour modifiée) | 92 Ko |
| 9 décembre, ajout de l’observation de deux chemins | 214 Ko |

L’image complète fait 1 796 Ko, et 1 203 Ko avec zstd -19. Au débit du banc du
16 novembre (1 788 640 octets en 69 minutes), et en supposant que la durée soit
proportionnelle, un correctif de 90 Ko prendrait 3 à 4 minutes et un correctif
de 214 Ko environ 8 minutes. La raison pour laquelle la modification d’une
seule fonction donne 92 Ko n’est pas mesurée ; les causes probables sont la
date de build dans les pages web compressées, qui change la suite du flux
compressé, et le déplacement des adresses du code. Espressif propose un
composant de mise à jour différentielle (`esp_delta_ota`) ; il n’a pas été
vérifié avec notre cœur Arduino.

### Identifier la base du différentiel

Les réponses `HELLO` et `GET_STATUS` existantes donnent le SHA-256 du fichier de l’application en cours, après une
installation locale ou par radio. Une empreinte entièrement nulle signifie que
l’image est inconnue. Une simulation sur ordinateur a contrôlé les deux
emplacements pour les trois builds avec le décodeur de Graywolf.

Le 13 décembre, après une installation par USB sur une Heltec V3.2, Graywolf a
reçu par LoRa une réponse `HELLO` authentifiée. Son SHA-256 correspondait au
fichier de l’application et à l’image relue par USB. Le contrôle n’a envoyé
aucun firmware.

## Retour de terrain, 29 et 30 décembre 2026

Jon N7UV a mis à jour par radio trois stations QRP Labs de son réseau en
OTA2.11 : SOMTNP et WHTANK en direct, puis MINGMT à travers SOMTNP, avec un
contrôleur Heltec V3.2. Il a aussi stocké une image dans le dépôt de SOMTNP en
17,9 minutes.

Il voulait ensuite que SOMTNP serve cette image à MINGMT. Son contrôleur n’est
pas entendu de MINGMT, et la version publiée ne gère pas ce cas. La mise à jour a donc
utilisé le transfert relayé : le contrôleur a renvoyé toute l’image, sans
utiliser le dépôt.

## Travail restant, dans l’ordre proposé

1. Essayer par radio, en un seul passage de banc, ce que l’OTA2.14 ajoute et qui
   n’est testé que sur ordinateur : le service à une cible hors de portée du
   contrôleur à travers un relais, puis deux ; une campagne qui avance de proche
   en proche ; les pages compressées, activation comprise ; le refus d’une
   version plus ancienne.
2. Essayer le correctif sur une QRP Labs et en
   conditions réelles. Trancher sur P2 pour les TTGO : c’est la condition pour
   y stocker un correctif, et l’emplacement d’application y est plus petit. Sur
   les cartes de 8 Mo, le correctif va dans le dépôt d’images, sans P2.
3. Mesurer la réception des rapports et la disponibilité de l’APRS sur d’autres
   profils et en conditions réelles.
4. Essayer l’envoi groupé avec trois ou quatre stations et en conditions
   réelles.
5. Choisir le SF d’une campagne d’après le SNR des tuples RXT.

## Points ouverts

- Tailles définitives des partitions, limite du modèle et interface du module
  codec.
- Coût de l’intervalle initial de 60 secondes entre rapports selon les profils
  radio.
- Seuils de SNR pour choisir SF7, SF9 ou SF10.
- Prochains essais sur le terrain : d’abord des sites accessibles, jamais un site destiné
  à devenir inaccessible.
