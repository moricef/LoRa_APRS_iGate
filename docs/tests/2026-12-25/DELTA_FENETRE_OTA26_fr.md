# OTA2.6 installée par correctif depuis Graywolf, 25 décembre 2026

## Objet

Installer l'OTA2.6 sur deux stations en OTA2.5 avec un correctif signé, créé
et envoyé depuis la fenêtre **Update firmware over LoRa** de Graywolf.

## Versions

- Firmware `4.0.2RXT-OTA2.6`, commit `6b12252`.
- Graywolf `d6dc21d4` pour la Heltec, `4e029a56` pour la TTGO.
- Contrôleur : TTGO F4MLV-2.

## Résultats

| | Heltec V3.2 (GENATX) | TTGO v2.1, table P2 (BALEST) |
|---|---|---|
| Route | Directe | Par un relais, GENATX |
| Image complète | 1 798 768 octets | 1 861 824 octets |
| Correctif | 82 823 octets | 79 855 octets |
| Transfert du correctif | 1 min 26 s | 2 min 44 s |
| Reconstruction | 26 s | 30 s |
| Durée totale | 6 min 48 s | 10 min 55 s |
| État final signé | OTA2.6, `pending=0` | OTA2.6-P2, `pending=0` |

La durée totale va de l'ouverture de la liaison au retour du contrôleur à son
service normal. L'empreinte de l'image active est celle du manifeste signé.

Sur la Heltec, un premier essai a été refusé avant tout envoi de bloc :
l'emplacement de dépôt choisi gardait un transfert signé avec un autre
manifeste. L'essai suivant l'a remplacé avec l'option **Discard the previous
inactive candidate**.

## Limites

- Le retour arrière automatique n'a pas été provoqué pendant ces deux essais.
- La TTGO utilisait la table P2. Avec la table d'origine, celle du flasher,
  une TTGO ne peut pas recevoir de correctif.
- La QRP Labs n'a pas été essayée.
