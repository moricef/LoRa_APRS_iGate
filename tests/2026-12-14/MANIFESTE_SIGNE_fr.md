# Manifeste signé par l’opérateur — 14 décembre 2026

Sur ce banc, deux stations en signature obligatoire ont refusé chaque image
non autorisée par la clé de l’opérateur, y compris lorsque Graywolf était
contourné, et ont accepté puis installé l’image signée servie depuis un dépôt.
Le retrait d’une clé a bloqué la reprise, l’activation et la réactivation.

## Versions

- Firmware `experiment/lora-ota`, base `39a83af` et commit de ce compte
  rendu, version `4.0.2RXT-OTA2.3`. Vérification Ed25519 (RFC 8032) par
  Monocypher 4.0.3, copiée sans modification dans `lib/Monocypher`.
  Builds TTGO SHA-256 `4e64f447…` (1 832 256 octets) et Heltec V3.2
  `354859c4…` (1 768 640 octets).
- Graywolf `feature/rxt-telemetry`, base `17f641e1` et commit du même jour.
- Format du manifeste v1, 168 octets, décrit dans
  `tools/lora_ota/include/signed_manifest.h`. Clé de l’opérateur : id 1,
  empreinte `9f67a0`, créée dans Graywolf et sauvegardée par son export.

## Montage

Contrôleur F4MLV-2 (TTGO LoRa32 V2.1, pont USB). Cible BALEST (F4MLV-16,
TTGO). Station servante GENATX (F4MLV-15, Heltec V3.2, dépôt de 8 Mo).
Liaisons directes. Profil normal 433,775 MHz BW125 SF12 CR4/5, profil de
transfert 434,500 MHz BW500 SF7 CR4/5, 20 dBm. Clé publique installée par
USB sur BALEST et GENATX, politique `required` sur les deux.

Les refus sont lus dans le journal USB de la station (`[RFOTA] op=… status=…`).
Pour vérifier la station et non Graywolf, un banc (`pkg/radioota`,
étiquette `otabench`) modifie certaines commandes entre Graywolf et le pont
USB puis recalcule leur HMAC, comme pourrait le faire un contrôleur détenant
la clé de commande. Les petites images de 12 388 octets de ces essais ne
sont pas des firmwares.

## Refus vérifiés par BALEST

| Essai | Réponse de la station |
|---|---|
| Image non signée | `WINDOW_START` refusé, `REQUIRED` (8) |
| Octet de signature altéré | `MANIFEST` refusé, `SIGNATURE` (6) |
| Clé d’identifiant inconnu | `MANIFEST` refusé, `KEY` (7) |
| Type différentiel | `MANIFEST` refusé, `UNSUPPORTED` (10) |
| `WINDOW_START` ne décrivant pas l’image signée | manifeste accepté, `WINDOW_START` refusé, `MISMATCH` (9) |
| Image signée pour la Heltec envoyée à la TTGO | manifeste accepté, `WINDOW_START` refusé, `WRONG_BOARD` (11) |
| Ancienne commande `START` | refusée, `REQUIRED` (8) |
| Reprise avec la même image signée de nouveau | `WINDOW_START` refusé, `MISMATCH` (9) |
| Reprise après retrait de la clé | `MANIFEST` refusé, `KEY` (7) |
| Reprise avec le manifeste d’origine | acceptée, page durable conservée |

Graywolf affiche la cause de ces refus dans la fenêtre OTA.

## Transferts de firmware

1. **Dépôt sur GENATX.** Image TTGO signée vers l’emplacement 2 du dépôt.
   Après une pause à 1 073 152 octets, Graywolf a renvoyé le manifeste
   d’origine octet pour octet ; GENATX l’a accepté et a repris à cet
   offset. Vérification 753 s après la reprise, sans réparation.
2. **Révocation à l’activation.** GENATX a servi l’image à BALEST. La clé a
   été retirée de BALEST pendant l’envoi. Image vérifiée par BALEST, puis
   `WINDOW_ACTIVATE` refusé (`KEY`). BALEST est restée sur `0x10000`.
3. **Révocation à la réactivation.** Clé réinstallée. Reprise à la fin de
   l’image, activation acceptée, démarrage sur `0x1f0000` en attente de
   confirmation. Clé retirée pendant la rétention de 190 s : rollback vers
   `0x10000`, puis `REACTIVATE` refusé (`KEY`).
4. **Mise à jour complète depuis le dépôt.** Clé réinstallée. Candidate
   précédente effacée, image servie par GENATX depuis l’offset zéro
   (1 542 s jusqu’à la vérification, 25 rapports signés), activation,
   rollback observé, réactivation signée, confirmation radio. Relecture
   finale : `0x1f0000`, `pending=false`, SHA-256 `4e64f447…`.

## Paramètres de signature illisibles — 15 décembre 2026

BALEST porte le build de banc `ttgo-lora32-v21-ota-a` (`RFOTA_DIAGNOSTICS`),
dont la commande série `OTASIGNCORRUPT` rend illisible la politique
(`required` écrit à 2) ou l’emplacement de clé 1 (enregistrement de 5 octets).
Mises à jour lancées depuis la fenêtre OTA de Graywolf, sans relais.

| Essai | Réponse de la station | Graywolf |
|---|---|---|
| Politique illisible, image signée | `MANIFEST` refusé, `STORAGE` (3) | « cannot read its signing settings » |
| Politique illisible, envoi non signé | aucun manifeste ; `WINDOW_START` refusé, `STORAGE` (3) | message générique |
| Politique rétablie, clé 1 illisible, image signée | `MANIFEST` refusé, `STORAGE` (3) | « cannot read its signing settings » |

Pendant ces essais, la console répondait `OTASIGN policy=unreadable` et la
WebUI signalait la politique illisible. L’essai a montré qu’un emplacement de
clé illisible apparaissait vide et ne pouvait être réécrit qu’après effacement.
Après correction, la console affiche `key1=unreadable`, la WebUI marque
l’emplacement illisible, une écriture le répare directement et l’écriture
dans l’autre emplacement est refusée tant que l’unicité de l’identifiant ne
peut être vérifiée. BALEST porte ensuite le build normal corrigé
(SHA-256 `8c1cc05f…`), clé 1 réinstallée, politique `required`.

## Par un relais — 15 décembre 2026

F4MLV-2 contrôleur, GENATX (F4MLV-15) relais, BALEST cible en signature
obligatoire, clé de route commune `ad6579`. Graywolf a configuré la route
par commandes signées (`OTA ROUTE RELAY F4MLV-2>F4MLV-16`,
`OTA ROUTE TARGET VIA F4MLV-15`). Le manifeste a traversé le relais dans
une trame de 248 octets ; BALEST l’a vérifié (`op=43 status=0`), puis a
accepté `WINDOW_START`. Image TTGO de 1 832 768 octets (SHA-256
`8c1cc05f…`) transférée par le relais en 3 690 s jusqu’à la vérification,
soit environ 500 octets par seconde, sans réparation ni perte de liaison ;
activation, confirmation radio et relecture finale réussies (`0x10000`,
`pending=false`). GENATX a repris son service APRS ordinaire.

## Coût en flash

Le module ajoute environ 20 Ko par carte : TTGO 1 808 976 → 1 829 312
octets, Heltec 1 745 328 → 1 765 776, QRP Labs 1 760 912 → 1 781 248
(builds de comparaison sans l’interface Web des clés). L’image TTGO
complète laisse 133 824 octets libres dans un emplacement de 1 966 080.

## Limites

- Les paramètres illisibles ont été provoqués par des valeurs invalides
  écrites dans NVS, non par une corruption physique de la flash.
- GENATX et F4MLV-2 gardent le build du 14 décembre, sans l’affichage
  corrigé d’un emplacement de clé illisible.
- La carte QRP Labs a été compilée, non flashée. Le relais n’a été essayé
  qu’avec un seul relais, en portée directe de la source.
- Pendant une session OTA, la WebUI de la station refuse toute modification,
  y compris celle des clés : le retrait d’une clé pendant ces essais s’est
  fait par la console USB.
- La date d’émission est signée mais aucun refus de version antérieure
  n’est appliqué. Le type différentiel est réservé et refusé.
- Les mises à jour par USB, Web Flasher ou ElegantOTA ne passent pas par
  le manifeste.
- Résultats limités à ce banc et à ces deux profils radio.
