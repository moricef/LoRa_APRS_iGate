# Première mise à jour par LoRa, en une page

[English](LORA_OTA_OPERATOR.md) · [PDF français](LORA_OTA_OPERATOR_fr.pdf) · Manuel complet : [guide OTA radio de Graywolf](https://github.com/moricef/graywolf/blob/feature/rf-test/docs/handbook/Graywolf_radio_OTA_fr.pdf)

Cette page concerne une station reçue directement par la carte USB, sans relais.

## Avant de commencer

1. La carte USB et la station ont déjà un firmware OTA (4.0.2RXT-OTA2.2 ou plus récent).
2. Une commande signée vers la station fonctionne dans Graywolf. Sinon, voir [Commander un iGate](https://github.com/moricef/graywolf/blob/feature/rf-test/docs/handbook/Graywolf_commandes_authentifiees_fr.pdf).
3. Le mode éco est désactivé. Sinon, envoyer `EM=OFF` et attendre le redémarrage.
4. Télécharger le fichier de la carte de la station dans les [versions publiées](https://github.com/moricef/LoRa_APRS_iGate/releases) : celui qui finit par `-app.bin`, jamais `-full.bin`.

## Réglages, une fois par station

Ouvrir la conversation de la station dans **Messages**, puis ⚡, **Update firmware over LoRa**, **View / edit radio settings**.

| Réglage | Valeur |
|---|---|
| Target board | Le modèle exact de la carte de la station |
| Controller USB port | La carte branchée à cet ordinateur |
| Relay | Vide |
| Service profile | La fréquence et les réglages APRS habituels de la station |
| Temporary transfer profile | Une fréquence libre à l'écart du canal APRS, autorisée par votre licence ; BW500, SF7, CR4/5 pour commencer |

Le SF5 est plus rapide, mais il demande une liaison forte et des radios SX126x des deux côtés ; une carte TTGO ne l'accepte pas. Cliquer sur **Save OTA settings**.

## Mise à jour

1. Choisir le fichier `-app.bin` et saisir la version qu'il annoncera, par exemple `4.0.2RXT-OTA2.11`.
2. Si Graywolf affiche **Send unsigned**, cocher cette case tant que la station n'a pas votre clé de signature.
3. Cliquer sur **Check preparation** et attendre *Route checked; no firmware transferred*.
4. Cliquer sur **Update firmware**. Laisser Graywolf et la carte USB allumés. La mise à jour est finie quand la fenêtre indique que la nouvelle version est confirmée et vérifiée, pas à 100 %.

## Si l'envoi s'arrête

Rien n'est perdu : la station garde ce qu'elle a reçu et fonctionne toujours avec son ancien firmware. Attendre 65 secondes, choisir **le même fichier**, laisser **Discard** décoché et relancer. Si la liaison se coupe souvent, augmenter le SF du profil de transfert ou changer sa fréquence.

En cas de nouvel échec, transmettre le fichier `transfer.jsonl` de la tentative, et lui seul.

## Ensuite : la clé de signature (facultative)

Elle permet à une station de refuser toute image que vous n'avez pas signée. La créer une seule fois dans Graywolf (**Operator signing key**) et exporter sa sauvegarde. Puis, pour chaque station en OTA2.4 ou plus récent : ⚡, **Remote settings**, **Install signing key**. L'empreinte doit être la même des deux côtés. Il n'y a jamais besoin de saisir la clé.
