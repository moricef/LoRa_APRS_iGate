# Diagnostic d’un HELLO par relais sur le banc, 24 décembre 2026

L’objectif est de retrouver sur les deux consoles la dernière étape
atteinte par un même HELLO, y compris quand le contrôleur ne reçoit rien.

## Montage

Le client Python `send_integrated.Client` utilise le pont USB du contrôleur
TTGO F4MLV-2 et `RouteTransport` sur le profil 433,775 MHz, SF12,
BW 125 kHz, CR 4/5. GENATX (Heltec V3.2) relaie vers BALEST (TTGO v2.1).
Le relais et la cible exécutent la base `dc376b3` avec les traces HELLO.
Les deux images conservent le libellé `4.0.2RXT-OTA2.4`.

| Rôle | Build UTC du 24 décembre | SHA-256 de l’application |
|---|---|---|
| Relais | 15:49:56 | `011c5027e3ff1971322b0ca6e7c17facc9682a7d1276db2532bab4d10677b26e` |
| Cible | 15:50:08 | `119acbc7a870836fcaffdad9bca881cee4331011d09c24afd0a12ccbd3503eff` |

## Observations

| Étape | HELLO accepté, offset 1798127746 | Compteur périmé, offset 1798127745 |
|---|---|---|
| Relais, phase 0 | `forward:down` | `forward:down` |
| Cible, phase 1 | `deliver` | `deliver` |
| Traitement OTA sur la cible | `status=0 reply=sent` | `drop:counter` |
| Relais, phase 2 | `forward:up` | Aucune trace de retour |
| Contrôleur | Réponse authentifiée en 20,55 s au premier essai | Aucune réponse en 35 s |

Le délai va de l’événement `rf_tx` au retour du client. Le SHA-256 reçu
correspond exactement à celui de la cible. La console de la cible indique
l’expiration de la première session avant réception du second HELLO.
Elle indique aussi `ignore:phase-or-address` pour la phase 0 entendue
directement lors des deux essais, puis accepte la phase 1.

## Portée

Ces deux essais distinguent une réponse relayée d’un refus de compteur
sur la cible. Ils couvrent uniquement HELLO sur ce profil, avec des
indicatifs distincts. Ils ne valident ni la préparation complète depuis
Graywolf, ni un transfert, ni le cas de deux stations partageant un
indicatif. La cause d’une absence de réponse sur le terrain reste à
établir avec les deux [captures série](../../LORA_OTA_GUIDE_fr.md#suivre-un-hello-via-un-relais).
