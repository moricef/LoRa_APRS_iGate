# Flasher une cible par LoRa : mode opératoire

[PDF français](LORA_OTA_GUIDE_fr.pdf) · [English PDF](LORA_OTA_GUIDE.pdf)

[English](LORA_OTA_GUIDE.md)

> **Graywolf est désormais l’outil de référence** pour les mises à jour par
> radio : images signées, mise à jour servie, dépôt d’images et rapports de
> progression. Voir son [guide OTA radio](https://github.com/moricef/graywolf/blob/7cac73b8/docs/handbook/Graywolf_radio_OTA_fr.pdf). Le client
> `send_integrated.py` décrit ici n’envoie pas de manifeste signé : une
> station qui exige des images signées le refuse.

Guide de la branche expérimentale `experiment/lora-ota`, vérifié contre
`tools/lora_ota/send_integrated.py`. Les exemples concernent les TTGO
LoRa32 V2.1 / SX1278 du banc. Ils ne constituent pas une procédure validée
pour tous les matériels du flasher public.

**La commande de transfert complet ci-dessous envoie l’image, la vérifie,
l’active, puis confirme son démarrage automatiquement.** Elle ne s’arrête
pas pour demander une validation à l’opérateur entre ces étapes.

## 1. Ce qui doit être prêt

```text
PC ── USB ── pont radio ── LoRa ── cible
                         ou
PC ── USB ── pont radio ── LoRa ── relais ── LoRa ── cible
```

| Équipement | Rôle et prérequis |
|---|---|
| Contrôleur USB | Firmware iGate OTA unifié, relié au PC à 921600 bauds. Il conserve aussi les fonctions normales de l’iGate. |
| Cible | Le même firmware iGate OTA unifié, deux partitions application et un bootloader compatibles avec le retour arrière, clé REMOTE_AUTH et indicatif du contrôleur provisionnés. |
| Relais éventuel | Le même firmware iGate OTA unifié, avec le rôle relais et la route provisionnés. La cible doit aussi être configurée pour ce relais. |
| Image à envoyer | Application `firmware.bin` compatible avec la carte, assez petite pour sa partition inactive. Le nouveau firmware doit conserver le service OTA radio et la confirmation différée. |

Le transfert radio ne remplace ni le bootloader ni la table des partitions.
La première installation compatible nécessite un accès préalable à la carte.
Pendant le transfert, le programme n’ouvre que l’USB du pont : il n’utilise
ni l’USB ni le Wi-Fi de la cible.

Les champs binaires source, cible et relais sont limités à **huit caractères**.
`--target` désigne le **Callsign-SSID configuré**, par exemple `F4MLV-15`,
même si la carte se présente en APRS sous `GENATX`.

Pour le relayage, deux clés distinctes sont nécessaires : la clé de la cible
pour l’authentification de bout en bout, et une clé de transport commune au
contrôleur, au relais et à la cible. Toutes deux sont des clés de 32 octets
représentées en base64url, soit 43 caractères sans remplissage.

### Table P2 en essai sur le banc

Les environnements `-ota` gardent la table historique. Pour produire la
table P2 et son application, compiler `ttgo-lora32-v21-ota-p2`,
`heltec_wifi_lora_32_V3_2-ota-p2` ou `QRPLabs_LightGateway_Plus_1_0-ota-p2`.
Les deux [tables CSV](../tools/lora_ota/partitions/) conservent la NVS et
`otadata`. Les plafonds concernent le fichier `firmware.bin` complet.

| Carte | Début app0 / app1 | Maximum par application | Réserve pour correctif | Dépôt interne |
|---|---|---:|---|---|
| TTGO 4 Mio | `0x10000` / `0x1e0000` | 1 900 544 octets | 224 Kio | Aucun |
| Heltec et QRP Labs 8 Mio | `0x10000` / `0x1f0000` | 1 966 080 octets | 2 × 128 Kio | 2 × 1 920 Kio |

Sur 8 Mio, chaque emplacement du dépôt commence à son ancienne adresse
(`0x400000` et `0x600000`). Les zones `delta0` et `delta1` occupent les
128 derniers Kio de chacun. Elles sont disjointes. Avant migration, vérifier
que chaque image et chaque reprise dans le dépôt tient dans 1 920 Kio.
Un troisième firmware complet ne tient pas en flash avec les deux applications.

À partir de l’OTA2.6, une station peut installer un correctif
signé, créé et envoyé par Graywolf. Le TTGO le garde dans `delta0`, ce qui
demande la table P2. Les cartes de 8 Mio utilisent un emplacement du dépôt
d’images, avec la table historique : `delta0` et `delta1` n’y servent pas.
Le flasher installe la table historique : une TTGO flashée ainsi se met à
jour par image complète. L’OTA2.4 ne sait pas appliquer un correctif. Voir
les essais sur [Heltec V3.2](tests/2026-12-25/DELTA_APPLICATION_fr.md) et
sur [TTGO à travers un relais](tests/2026-12-25/DELTA_RELAIS_fr.md), puis
l’[installation de l’OTA2.6 depuis Graywolf](tests/2026-12-25/DELTA_FENETRE_OTA26_fr.md).

À partir de l’OTA2.8, deux à quatre stations peuvent recevoir ensemble une
image complète envoyée une seule fois. Elles doivent entendre directement le
contrôleur, sans relais, et avoir les mêmes réglages radio OTA. Le contrôleur
envoie 32 blocs, demande à chaque station ceux qui lui manquent, puis émet des
trames de parité utiles à toutes. Chaque station vérifie ensuite l’empreinte
signée, et est activée et confirmée séparément. Voir
l’[essai avec deux stations](tests/2026-12-26/DIFFUSION_GROUPE_fr.md).

Sur TTGO, SPIFFS passe de 128 à 64 Kio et le coredump de 64 à 32 Kio.
Le nouveau plafond peut empêcher l’enregistrement d’un diagnostic de panne
volumineux. Pour agrandir le dépôt, le lecteur microSD utilise déjà un bus
SPI distinct et le verrou de `sd_utils.cpp`. Un futur dépôt devra partager
ce verrou avec le journal APRS, réserver la place du journal, vérifier
l’image après réouverture et retirer l’entrée en cas de carte absente
ou remplacée. La microSD ne sert actuellement qu’au journal.

#### Migration locale unique à préparer

1. Sur le banc, relever le modèle, la capacité physique, la table et
   l’application active. Terminer toute mise à jour ou configuration en
   attente. Sauvegarder la flash entière et vérifier la sauvegarde. Garder
   cette copie privée avec le moyen de restauration USB.
2. Sur TTGO avec table `min_spiffs`, préparer le nouveau SPIFFS hors ligne
   avec `python3 tools/lora_ota/repack_ttgo_spiffs.py sauvegarde.bin spiffs-p2.bin`.
   L’outil compare les fichiers après réextraction et s’arrête en présence
   de fichiers inattendus. Vérifier la marge pour une deuxième copie de
   la configuration lors du retour automatique. Sur 8 Mio, SPIFFS ne bouge pas.
3. En une intervention USB, charger la table du bon modèle à `0x8000`,
   l’application à l’adresse **P2** sélectionnée par `otadata` et, sur TTGO,
   le SPIFFS reconstruit à `0x3e8000`. Préserver le bootloader compatible,
   la NVS et la sélection de démarrage. Sur TTGO, l’ancienne app1 a changé
   d’adresse. Avant de compter sur le retour arrière, installer et tester
   une application valide dans chacun des deux emplacements.
4. Vérifier au redémarrage `[RFOTA] Layout=P2`, les capacités, l’identité,
   les clés et le profil. Vérifier via HELLO l’adresse active, celle du
   prochain démarrage et le SHA-256. Une application seule envoyée par
   LoRa ne migre pas la table. Le plafond générique de Graywolf ne suffit
   pas pour un TTGO P2. Vérifier la longueur du binaire avant signature.

Les [essais du banc](tests/2026-12-24/PARTITIONS_P2_fr.md) délimitent
la validation. Réserver la suite aux sites accessibles après validation
du modèle concerné sur le banc.

## 2. Préparer le poste et les fichiers

Le [Web Flasher](index.html) publie les trois variants OTA unifiés et le
[client Python téléchargeable](firmware/lora-ota-client.zip). Le cycle complet
a été vérifié sur cartes pour TTGO/SX1278 et, en liaison directe, pour
[Heltec V3.2](tests/2026-12-25/OTA_HELTEC_fr.md). Le port QRP Labs compile
mais reste à tester sur son matériel avant déploiement distant.
Indiquer le modèle de la cible dans les commandes : `--board-id 0x54474732`
pour TTGO (défaut), `--board-id 0x484C5633` pour Heltec V3.2 ou
`--board-id 0x51524C50` pour QRP Labs LightGateway Plus 1.0.

Travailler dans un checkout durable déjà placé sur `experiment/lora-ota`.
Vérifier son état avant de changer de branche ou de remplacer des fichiers.
Les commandes de ce guide supposent Bash ou Zsh, PlatformIO, Python 3 et
PySerial disponibles.

```bash
git status --short --branch
git log -3 --oneline
python3 -c 'import serial; print(serial.__version__)'
python3 tools/lora_ota/send_integrated.py --help
```

Définir les chemins et identités. Les ports ci-dessous sont à remplacer.
Réutiliser les clés et le compteur existants si la chaîne est déjà préparée.

```bash
export OTA_BRIDGE='/dev/serial/by-id/PORT_DU_PONT'
export OTA_SOURCE='F4MLV-2'
export OTA_TARGET='F4MLV-15'
export OTA_VIA='F4MLV-10'
export OTA_PRIVATE='docs/local/ota'
export OTA_KEY="$OTA_PRIVATE/target.key"
export OTA_ROUTE_KEY="$OTA_PRIVATE/route.key"
export OTA_COUNTER="$OTA_PRIVATE/F4MLV-2--F4MLV-15.counter"
export OTA_PROFILES="$OTA_PRIVATE/profiles.json"
export OTA_IMAGE='.pio/build/ttgo-lora32-v21-ota/firmware.bin'
export OTA_RUN="logs/radio-ota-$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$OTA_PRIVATE" "$OTA_RUN"
chmod 700 "$OTA_PRIVATE" "$OTA_RUN"
```

Les fichiers privés et les journaux ne doivent pas être publiés. Le compteur
reste le même d’un transfert à l’autre pour cette paire contrôleur/cible ;
le journal, lui, doit avoir un nouveau chemin à chaque lancement, car le
client ouvre son fichier de log en écriture.

### Clés : seulement lors du premier provisionnement

Si les clés sont déjà installées, **sauter ce bloc** et utiliser leurs
fichiers existants. Il refuse de remplacer un fichier présent et n’affiche
aucune clé.

```bash
python3 - <<'PY'
import os, secrets, base64
from pathlib import Path
for name in ('OTA_KEY', 'OTA_ROUTE_KEY'):
    path = Path(os.environ[name])
    key = base64.urlsafe_b64encode(secrets.token_bytes(32)).rstrip(b'=')
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'wb') as out:
        out.write(key)
PY
```

### Clés de signature de l’opérateur sur la station

Le firmware de la pré-version `fw-ota2.3-20261215` ou plus récent vérifie les
images signées avec la clé Ed25519 de l’opérateur. Les clés s’installent en
local, ou par LoRa avec le firmware de la branche `experiment/lora-ota` à
partir du commit `c1e340c` (voir la section 10, *Réglages et clés par LoRa*) :

- **WebUI**, *Operator signing keys (radio updates)* (*Radio update signing keys* jusqu’à l’OTA2.10) : saisir l’identifiant de clé et la
  clé publique de 43 caractères copiée avec **Copy public key** dans
  Graywolf, puis **Save key**. Vérifier que l’empreinte affichée est celle
  qu’affiche Graywolf. Deux emplacements permettent un changement de clé.
- **Console USB** : `OTASIGNKEY <1|2> <id> <clé publique>`,
  `OTASIGNKEY <1|2> CLEAR`, et `OTASIGN?` pour la politique, les identifiants
  et les empreintes.

*Require an operator-signed image for every radio update* (console :
`OTASIGNREQUIRE ON|OFF`) fait refuser les transferts non signés ; sans cette
option, les images non signées restent acceptées. Des réglages de signature
signalés illisibles bloquent toute mise à jour par radio jusqu’à ce qu’ils
soient enregistrés de nouveau. Conserver la sauvegarde exportée depuis
Graywolf : si la clé privée est perdue, il faut installer une nouvelle clé
publique sur chaque station, en local ou par LoRa.

### Profils radio

Copier le fichier d’exemple seulement s’il n’existe pas encore :

```bash
test -e "$OTA_PROFILES" || cp tools/lora_ota/radio-profiles.example.json "$OTA_PROFILES"
python3 -m json.tool "$OTA_PROFILES"
```

`normal` doit correspondre aux réglages **déjà enregistrés sur la cible et
le relais**. L’exemple du dépôt utilise 434,100 MHz/BW125/SF12/CR4/5/2 dBm,
qui est le profil du banc, pas le 433,775 MHz du réseau habituel.
`transfer` contient le profil temporaire : l’exemple utilise
434,550 MHz/BW250/SF8/CR4/6/3 dBm.

Fréquence et bande passante sont en Hz, SF est entier, `coding_rate` est
le dénominateur de 4/CR, et `power_dbm` la puissance demandée. Le client
transmet ce profil par RF et règle le pont. Aucun `OTA=FAST` manuel n’est
nécessaire avant le lancement.

## 3. Première installation, uniquement si nécessaire

**Sauter cette section lorsque les cartes portent déjà le firmware iGate OTA
unifié.** Ne pas les reflasher entre les passages d’une même campagne.

Compiler le firmware iGate OTA unifié :

```bash
pio run \
  -e ttgo-lora32-v21-ota \
  -e heltec_wifi_lora_32_V3_2-ota \
  -e QRPLabs_LightGateway_Plus_1_0-ota
```

Chaque matériel conserve nécessairement son propre binaire, mais ces trois
variants fournissent exactement les mêmes rôles : contrôleur USB, relais et
cible. Le rôle radio est configuré sur chaque station ; aucun firmware de pont
ou de relais séparé n'est nécessaire. Les variants `-ota-a`, `-ota-b`,
`-ota-relay` et le pont `bridge_fast` ne servent plus que pour reproduire les
anciens essais.

Pour une TTGO à flash de 4 Mio, sauvegarder le contenu complet avant une
installation USB, avec le port réel de la carte concernée :

```bash
export OTA_TARGET_USB='/dev/serial/by-id/PORT_USB_DE_LA_CIBLE'
esptool.py --chip esp32 --port "$OTA_TARGET_USB" --baud 921600 read_flash 0 0x400000 "$OTA_RUN/target-before.bin"
sha256sum "$OTA_RUN/target-before.bin" > "$OTA_RUN/target-before.sha256"
```

Faire également les sauvegardes des configurations et des autres cartes
qui recevront pour la première fois le firmware iGate OTA unifié. Ne pas supposer que la
même taille de flash ou les mêmes offsets conviennent à un autre matériel.

Installation initiale sur la cible :

```bash
pio run -e ttgo-lora32-v21-ota -t upload --upload-port "$OTA_TARGET_USB"
```

L’installation USB écrit aussi les artefacts de démarrage/partitions du
variant. Vérifier leur compatibilité avant de remplacer une disposition
existante. Les essais ont utilisé deux slots de 1 966 080 octets.

Avant de couper son accès réseau, provisionner dans la WebUI de la cible la
clé de contrôle distant, l'indicatif du contrôleur et la clé de route OTA.
Ne pas changer ces clés sur une cible déjà préparée. La désactivation du
Wi-Fi ou de l'AP est un réglage normal de la station, pas une variante de
firmware. Ne pas ouvrir son port USB pendant un transfert : l'ouverture peut
provoquer un reset.

### Ajouter un relais

Le relais utilise la même image iGate OTA. Installer la même clé de route OTA
dans sa WebUI et dans celle de la cible, puis envoyer depuis Graywolf les
commandes APRS authentifiées suivantes :

```text
vers F4MLV-10 : OTA=RELAY,F4MLV-15
vers F4MLV-15 : OTA=VIA,F4MLV-10
```

Relire les deux rôles avec `OTA=ROUTE?`. Ces commandes enregistrent la route sans
remplacer les paramètres radio habituels. Une cible ainsi configurée exige le
passage par son relais : retirer `--via` ne la transforme pas en cible directe.

## 4. Compiler l’image destinée au transfert

Cette commande compile sur le PC ; elle ne flashe aucune carte :

```bash
pio run -e ttgo-lora32-v21-ota
test -s "$OTA_IMAGE"
sha256sum "$OTA_IMAGE" | tee "$OTA_RUN/image.sha256"
```

Transmettre **firmware.bin**, pas une image fusionnée, un bootloader ou
une image SPIFFS. Conserver ce fichier exact pour une éventuelle reprise.
Une image dont l’en-tête ESP32 est valide mais qui ne fournit pas le service
OTA/confirmation attendu ne constitue pas une mise à jour compatible.

## 5. Lancer un transfert complet par un relais

Fermer tout moniteur utilisant le port du pont. Le relais et la cible
doivent initialement écouter le profil `normal` du JSON.

**Cette commande active et confirme automatiquement l’image reçue.**

```bash
python3 tools/lora_ota/send_integrated.py \
  --bridge "$OTA_BRIDGE" \
  --source "$OTA_SOURCE" --target "$OTA_TARGET" \
  --key-file "$OTA_KEY" --counter-file "$OTA_COUNTER" \
  --via "$OTA_VIA" --route-key-file "$OTA_ROUTE_KEY" \
  --negotiate-profile --radio-profiles "$OTA_PROFILES" \
  --windowed --block-size 128 \
  --image "$OTA_IMAGE" --log "$OTA_RUN/transfer.jsonl"
```

Pour un essai de transport sans démarrer le nouveau firmware, ajouter
`--no-activate`. Le client transfère et vérifie l'image entière, revient au
profil radio habituel, enregistre `verified_not_activated`, puis s'arrête sans
envoyer `WINDOW_ACTIVATE`. L'image reste dans la partition inactive.

Ajouter `--require-offline` seulement si le Wi-Fi et l’AP de la cible ont
déjà été désactivés : le client vérifie cet état avant et après la mise à
jour. Il ne les désactive pas lui-même.

Depuis la décision du 14 novembre 2026, 128 octets est la taille par défaut.
Les mesures répétées du 8 novembre lui donnent la meilleure médiane sur ce
montage. Les cycles complets des 13 et 14 novembre utilisaient encore
160 octets : ils valident le transport et l'activation, pas la taille par
défaut. Les tailles explicites vont de 32 à 175 octets par relais.

## 6. Variante directe

Pour une cible configurée sans relais, omettre `--via` et `--route-key-file`.
Voici le mode direct historique, avec ACK par bloc :

```bash
python3 tools/lora_ota/send_integrated.py \
  --bridge "$OTA_BRIDGE" \
  --source "$OTA_SOURCE" --target "$OTA_TARGET" \
  --key-file "$OTA_KEY" --counter-file "$OTA_COUNTER" \
  --negotiate-profile --radio-profiles "$OTA_PROFILES" \
  --image "$OTA_IMAGE" --log "$OTA_RUN/direct.jsonl"
```

Il utilise des blocs de 204 octets. Le mode par fenêtres est aussi disponible
en direct en ajoutant `--windowed --block-size 128` ; les essais matériels
de l’extension directe par fenêtres ont vérifié des échantillons de 8 Ko.
`--block-size` ne règle pas la taille du mode historique sans fenêtres.

## 7. Vérifier la fin réelle du transfert

Le client enchaîne : HELLO authentifié, négociation du profil, transfert,
vérification de l’image entière, retour au profil habituel, activation,
redémarrage, contrôle de la nouvelle partition et de son SHA-256, CONFIRM.
La cible vérifie de nouveau son image pour la confirmation.

Si l'acquittement de `RETURN_NORMAL` manque, le client revient localement au
profil habituel, attend l'expiration du bail temporaire augmentée de cinq
secondes, puis ouvre une nouvelle session par `HELLO` avant de demander
`STATUS`. Il ne réutilise pas le nonce de la session expirée.

```bash
python3 - "$OTA_RUN/transfer.jsonl" <<'PY'
import json, sys
rows = [json.loads(line) for line in open(sys.argv[1])]
for row in rows:
    if row.get('event') in ('image', 'verified', 'normal_profile_confirmed',
                            'boot_pending_confirmation', 'radio_confirmed'):
        print(json.dumps(row, indent=2))
assert any(row.get('event') == 'radio_confirmed' for row in rows), 'Confirmation radio absente'
PY
```

Un simple ACK APRS, la fin d’une page, ou le compteur arrivé au nombre
d’octets ne suffit pas. Le succès complet doit inclure la vérification
et la confirmation du nouveau démarrage, avec une sortie du programme sans
erreur. CONFIRM valide le démarrage radio et le hash, pas tous les capteurs
et services fonctionnels de l’application.

`block_bench.py`, qui vérifie des préfixes de 8 ou 64 Ko sans activation,
est un autre outil. Il ne remplace pas cette validation d’image complète.

## 8. Reprendre après interruption

Arrêter l’émetteur défaillant et laisser expirer le bail radio, jusqu’à
60 secondes après la dernière activité ; garder une petite marge avant
de reprendre sur le profil habituel. Réutiliser les mêmes clés, le même
compteur et **exactement le même fichier image**.

En mode `--windowed`, relancer la commande avec un **nouveau fichier de log**.
WINDOW_START retrouve le point de reprise durable sur la cible : les pages
complètes sont conservées, la page partielle est renvoyée. Après reset du
relais, son cache perdu est rempli à nouveau par le contrôleur.
Ne pas ajouter `--resume-log` : cette option est incompatible avec le mode
par fenêtres et avec la négociation de profil.

Si le manifeste est différent d’un transfert conservé, la cible répond BUSY.
Il faut soit reprendre l’ancienne image, soit l’abandonner explicitement
avec ABORT avant de commencer la nouvelle.

## 9. État, abandon explicite et confirmation manuelle

Ce bloc réutilise les variables précédentes, sur le profil habituel. En
direct, définir `OTA_VIA` vide ; sinon conserver le relais réellement
provisionné. Aucun programme de transfert ne doit occuper le port du pont.

```bash
export OTA_ACTION='status'
python3 - <<'PY'
import os, sys, json, base64, hashlib
from pathlib import Path
sys.path.insert(0, 'tools/lora_ota')
from send_integrated import Client, STATUS, ABORT, CONFIRM, printable
from radio_profiles import load_profiles
from route_transport import RouteTransport
action = os.environ['OTA_ACTION']
assert action in ('status', 'abort', 'confirm')
key = base64.urlsafe_b64decode(Path(os.environ['OTA_KEY']).read_text().strip() + '=')
expected = hashlib.sha256(Path(os.environ['OTA_IMAGE']).read_bytes()).digest() if action == 'confirm' else None
c = Client(os.environ['OTA_BRIDGE'], key, os.environ['OTA_SOURCE'].encode(),
           os.environ['OTA_TARGET'].encode(), Path(os.environ['OTA_COUNTER']), lambda *a, **k: None)
try:
    if os.environ.get('OTA_VIA'):
        hop_key = base64.urlsafe_b64decode(Path(os.environ['OTA_ROUTE_KEY']).read_text().strip() + '=')
        c.route = RouteTransport(hop_key, c.source, c.target, os.environ['OTA_VIA'].encode())
    c.set_radio_profiles(load_profiles(Path(os.environ['OTA_PROFILES'])))
    c.enable_profiles()
    print(json.dumps(printable(c.hello(attempts=3)), indent=2))
    op = STATUS if action == 'status' else ABORT if action == 'abort' else CONFIRM
    reply = c.request(op, 0, expected or b'', attempts=3)
    print(json.dumps(printable(reply), indent=2))
finally:
    c.close()
PY
```

- `status` ouvre une session authentifiée et lit l’état ; il ne supprime
  pas le point de reprise. La session est ensuite laissée à son expiration.
- `abort` : remplacer `OTA_ACTION` par `abort`, puis réexécuter le bloc.
  Cela supprime explicitement le point de reprise et ferme la session.
  Cela ne réinstalle pas l’ancien firmware.
- `confirm` : remplacer `OTA_ACTION` par `confirm`, avec `OTA_IMAGE` pointant
  vers le fichier attendu. À utiliser si l’activation a eu lieu mais que
  le client s’est arrêté avant sa confirmation, tant que la cible attend
  cette confirmation. La fenêtre de confirmation est de 180 secondes
  depuis le début du setup ; en son absence le firmware demande le retour
  arrière. Le watchdog de démarrage peut aussi provoquer un retour avant.

## 10. Commandes APRS depuis Graywolf

Les envoyer comme commandes authentifiées à la bonne station avec une
radio APRS opérationnelle. Le firmware unifié conserve l’interface TNC2
habituelle utilisable par Graywolf.

| Commande à faire signer | Effet |
|---|---|
| `OTA=?` | État OTA, armement et profil temporaire préparé |
| `OTA=PROFILE,434550000,250000,8,6,3` | Prépare ce profil en RAM ; ne bascule pas encore |
| `OTA=FAST,30` | Bascule deux secondes après la réponse, bail d’inactivité de 30 s |
| `OTA=NORMAL` | Répond sur le profil courant puis revient au profil habituel |
| `OTA=ROUTE?` | Affiche le rôle et la route OTA enregistrés |
| `OTA=RELAY,F4MLV-15` | Configure la station destinataire de la commande comme relais vers `F4MLV-15` |
| `OTA=RELAY,F4MLV-15,<amont>,<aval>` | Relais d'une chaîne : `<amont>` est le contrôleur ou le relais précédent, `<aval>` le relais suivant ou la cible ; réponse `OTA ROUTE RELAY C>T FROM <amont> TO <aval> KEY=1` (firmware `4.0.2RXT-OTA2.2` ou ultérieur) |
| `OTA=VIA,F4MLV-10` | Configure la station destinataire de la commande comme cible atteinte via `F4MLV-10` |
| `OTA=ROUTE,OFF` | Supprime le rôle et la route OTA de cette station |

Après FAST, la radio de commande doit elle aussi utiliser le profil
temporaire pour joindre la station. Graywolf ne le règle pas automatiquement.
Ces commandes ne transportent pas le firmware et ne coordonnent pas une
bascule de plusieurs relais : le client binaire ci-dessus réalise le cycle
de transfert. Ne pas précéder son lancement d’une bascule FAST manuelle.

### Réglages et clés par LoRa

À partir du commit `c1e340c` de `experiment/lora-ota`, la station accepte deux
familles de commandes de plus. Elles doivent être signées et reçues par LoRa :
une commande non signée, ou arrivée par APRS-IS, reçoit `AUTH REQUIRED`.
Dans Graywolf, la partie **Remote settings** du volet ⚡ de la conversation
les envoie sans avoir à les écrire.

| Commande à faire signer | Effet |
|---|---|
| `CFG=<réglage>,?` | Lit un réglage ; réponse `<réglage>=<valeur>` |
| `CFG=<réglage>,<valeur>` | Change un réglage en mémoire |
| `CFG=<réglage>+,<suite>` | Ajoute la suite à un texte trop long pour un message |
| `CFG=<réglage>,?<position>` | Relit un texte long à partir de cette position |
| `CFG=CONFIRM` | Confirme un changement de liaison radio après le redémarrage |
| `COMMIT` | Enregistre les réglages |
| `KEY=<emplacement>,<id>,A,<22 caractères>` puis `KEY=<emplacement>,<id>,B,<21 caractères>` | Installe une clé publique de signature, en deux messages ; une clé déjà présente dans l’emplacement est remplacée |
| `KEY=<emplacement>,CLEAR` | Efface une clé, sauf la dernière quand la signature est obligatoire |
| `KEY=REQUIRED,1` ou `KEY=REQUIRED,0` | Rend la signature des images obligatoire ou facultative ; `1` est refusé sans clé |
| `KEY=?` | Clés installées, empreintes et politique de signature |

`<emplacement>` vaut 1 ou 2. Le `<réglage>` est le nom du champ de la WebUI, par exemple `lora.txFormat`
ou `beacon.comment`, sans tenir compte de la casse. La partie après le dernier
point suffit quand elle ne désigne qu’un réglage (`TXFORMAT`). La station
accepte 80 réglages, chacun avec son type et ses bornes ; elle répond
`CFG UNKNOWN`, `CFG RANGE`, `CFG VALUE`, `CFG LENGTH` ou `CFG SYNTAX` en cas
d’erreur. Une fréquence hors de la plage de la puce radio est refusée par
`CFG RANGE`. Un réglage de batterie qui mettrait la station en veille à la
tension mesurée est refusé par `CFG REFUSED, STATION WOULD SLEEP`. Les textes gardent leur casse et leurs espaces. Pour un texte long,
la réponse donne sa longueur et son empreinte FNV-1a au lieu de la valeur.

Restent inaccessibles par LoRa : les mots de passe et identifiants (passcode
APRS-IS, MQTT, WebUI, OTA, Wi-Fi), les réseaux Wi-Fi, l’indicatif, les
réglages de gestion à distance, `lora.txActive` (commande `TX=`) et
`lora.rxActive`, dont la coupure empêcherait toute commande par LoRa.

**Réglages de liaison radio** (fréquences, facteur d’étalement, bande, taux de
codage, puissance) : la valeur reste en attente, la station continue sur
l’ancienne. `COMMIT` l’enregistre avec une copie de la configuration
précédente (réponse `New Config Saved, radio link after RESTART`), puis
`RESTART` l’applique. Il faut alors envoyer `CFG=CONFIRM` dans les 10 minutes,
sur les nouveaux réglages radio : sans confirmation, la station reprend
d’elle-même la configuration précédente et redémarre. Si la copie échoue,
`COMMIT` n’enregistre rien et répond `CFG BACKUP FAILED, NOT SAVED`.

Validé sur le banc le 23 et le 24 décembre 2026 : réglages, texte en
plusieurs messages, clés, confirmation, et retour automatique après un
changement de fréquence qui coupait la liaison. Seule une partie des
80 réglages a été essayée par radio.

## 11. Erreurs courantes et limites

| Symptôme | Vérification |
|---|---|
| Aucun HELLO | Port du pont, clé, identités de huit caractères maximum, profil normal, rôle de route et présence des cartes |
| BUSY au début | Confirmation en attente ou manifeste d’une autre image ; ne pas effacer le point de reprise par réflexe |
| Refus du profil | Compatibilité de chaque radio et durée de groupe inférieure au bail ; SF5/SF6 non pris en charge par le pont SX1278 |
| `--require-offline` échoue | La cible a encore son Wi-Fi/AP actif ; cette option vérifie mais ne configure pas |
| ACK d’activation absent | Vérifier le nouveau démarrage : l’ACK peut être perdu au moment du reset |
| Retour à l’ancien firmware | Vérifier les journaux du démarrage, le hash et la réception de CONFIRM |

Ne pas utiliser pour une mise à jour normale les options `--fault-checks`
et `--exercise-*` : elles injectent des pertes, resets ou retours arrière.
Le client de transfert ne restaure pas les sauvegardes des cartes. Le
retour au **profil radio normal** et la restauration d’un **ancien firmware**
sont deux opérations différentes.

Pour les essais de tailles de blocs, garder les cartes sur le banc pendant
la campagne. Une perte temporaire de l’accès de gestion ne justifie pas
leur reflash. L’accès HTTP du relais sert au diagnostic/provisionnement ;
il n’est pas requis par `send_integrated.py` pour envoyer les blocs.

Références : [protocole et intégration](proposals/LORA_OTA_BENCH_fr.md),
[résultats matériels](tests/2026-11-01/OTA_BLOCK_SIZES_fr.md),
[comparaison des blocs](proposals/LORA_OTA_BLOCK_BENCH_fr.md).

### Régler la radio par la console USB

À partir de l’OTA2.6, la console USB à 115200 bit/s lit et règle le profil
radio de la carte branchée. Le panneau **Settings → TNC2 → Local radio** de
Graywolf envoie ces commandes. L’indicatif de la carte est obligatoire :

| Commande | Effet |
|---|---|
| `LOCALRADIO <indicatif> ?` | Répond `LOCALRADIO <indicatif> <SF RX> <SF TX> <SF min> <SF max> <Hz RX> <Hz TX> <CR RX> <CR TX>` |
| `LOCALRADIO <indicatif> <SF RX> <SF TX> <Hz RX> <Hz TX> <CR RX> <CR TX>` | Enregistre le profil et redémarre ; CR de 5 à 8 pour 4/5 à 4/8 |
| `LOCALSF <indicatif> ?` | Répond `LOCALSF <indicatif> <SF RX> <SF TX> <SF min> <SF max>` |
| `LOCALSF <indicatif> <SF RX> <SF TX>` | Enregistre les deux SF et redémarre |

La bande passante et la puissance ne changent pas. Réponses possibles :
`RESTARTING`, `WRONG_STATION`, `INVALID_SF`, `INVALID_PROFILE`, `SAVE_FAILED`,
et `BUSY` pendant une opération OTA ou tant qu’un changement radio attend sa
confirmation. Des fréquences RX et TX différentes doivent être écartées d’au
moins 125 kHz : sinon, le firmware remet au démarrage la fréquence d’émission
sur celle de réception. Graywolf refuse un tel écart ; la commande USB non.

### Suivre un HELLO via un relais

Utiliser sur le relais et la cible un build avec les traces HELLO
(OTA2.6 ou ultérieur). Ouvrir les deux consoles USB à
115200 bit/s et attendre la fin du démarrage. Enregistrer les lignes
`[RFROUTE]` et `[RFOTA] HELLO` pendant **Check preparation** dans Graywolf.
Relever dans le journal de transfert le champ `offset` de `rf_tx` avec
`op=6`. Les tentatives d’un même HELLO gardent ce numéro.

| Où chercher le même offset | Trace attendue | Ce qu’elle établit |
|---|---|---|
| Relais | `phase=0 request forward:down` | Le relais a réémis la demande. |
| Cible | `phase=1 request deliver` | La cible a transmis la demande au traitement OTA. |
| Cible | `status=0 reply=sent` | La cible a accepté la demande et émis la réponse. Le statut 5 indique une session occupée. |
| Relais | `phase=2 reply forward:up` | Le relais a réémis la réponse vers le contrôleur. |

Une émission réussie ne prouve pas la réception au saut suivant. La cible
peut aussi entendre et ignorer les phases 0 et 3. Vérifier la dernière
étape observée et le motif éventuel. `drop:route-auth` concerne l’enveloppe
du trajet, `drop:command-auth` la commande destinée à la cible et
`drop:counter` un compteur déjà atteint ou dépassé. Une trame illisible
peut ne laisser aucune trace. Conserver les horaires des deux captures.

## Coordination de profils de service differents

Le firmware unifie `4.0.2RXT-OTA2.2` comprend une coordination v1 commune aux
trois roles ; les binaires OTA anterieurs ne l'ont pas. Le client Python de ce
guide ne la pilote pas ; cette orchestration appartient au moteur Go de
Graywolf.

Graywolf conserve le profil de service commun au controleur et au relais,
ainsi qu'un profil de service distinct pour la cible. Le relais rejoint
temporairement la cible par un accord HMAC, puis utilise le profil rapide
pendant le transfert. Le retour du transfert rapide ramene d'abord le relais
sur le profil de la cible, pour terminer activation et confirmation. Le retour
final ramene le relais et le controleur a leur service initial, sans reecrire
la configuration permanente des cartes.

Le rendez-vous est limite a 60 secondes sans maintien authentifie et a
2 heures au total. Les maintiens du relais ne confirment pas la candidate de
la cible et ne neutralisent pas son rollback. Une fermeture dediee conserve
les pages durables, contrairement a ABORT. Un etat interroge par challenge
HMAC ne reouvre pas de session. Le controle des capacites refuse un ancien
firmware avant toute bascule distante.

Tests locaux : `make test-ota-rendezvous` et tests du paquet Go `pkg/radioota`
dans Graywolf. Une premiere installation du firmware est necessaire sur les
cartes concernees.

Essai sur cartes des 14 et 15 novembre 2026 : trois TTGO LoRa32 V2.1,
controleur et relais a 433,775 MHz, cible a 434,100 MHz, transfert a
434,500 MHz / BW500 / SF7 / 9 dBm, environ 28 dB d'ecart observe sur la
liaison du relais vers la cible. Image de 1 785 408 octets en blocs de
128 octets, reprise le lendemain au point durable, cinq pertes de liaison
reprises automatiquement, activation, confirmation radio et relecture en
nouvelle session reussies ; relais et controleur relus sur leur service
initial. Un seul passage de banc, un seul relais : pas de validation terrain
ni Heltec ou QRP Labs. Le 25 décembre 2026, une Heltec V3.2 a passé le
[cycle complet en liaison directe](tests/2026-12-25/OTA_HELTEC_fr.md).
