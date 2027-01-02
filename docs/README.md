# Documentation du fork LoRa APRS iGate

Les références techniques sont conservées à la racine pour maintenir leurs
adresses publiques. Les essais datés, propositions en cours, présentations
et archives sont classés séparément. Les anciens chemins publics des
documents déplacés contiennent un lien vers leur nouvel emplacement.

## Essais expérimentaux LACF

- 26 décembre 2026 — [Tables LACF réduites et réunion avec l’OTA2.9, contrôles sur ordinateur et essai radio](tests/2026-12-26/LACF_TABLES_REDUITES_fr.md).

- 15 décembre 2026 — [LACF 3.0.0-dev.2, deux relais, durées en SF12, interfaces de l’iGate et T-Deck physique](tests/2026-12-15/LACF_3_RF_fr.md) · [English](tests/2026-12-15/LACF_3_RF.md).

- 14 décembre 2026 — [LACF 3.0.0-dev.2, contrôles sur ordinateur et compilation](tests/2026-12-14/LACF_3_DEV2_fr.md).

- 3 novembre 2026 — LACF 2.0.0 :
  [Français](tests/2026-11-03/LACF_V2_RF_20261103_fr.md)
  · [PDF](tests/2026-11-03/LACF_V2_RF_20261103_fr.pdf)
  · [English](tests/2026-11-03/LACF_V2_RF_20261103_en.md)
  · [PDF](tests/2026-11-03/LACF_V2_RF_20261103_en.pdf).

Ces comptes rendus décrivent des builds de laboratoire ; ils ne remplacent
pas la spécification du format et ne correspondent pas aux firmwares
publiés par le flasher.

## Références techniques

| Sujet | Document | Statut |
|---|---|---|
| RXT | [RXT.md](RXT.md) | Transport et comportement du firmware ; point d’entrée pour RXT |
| Format natif : objectifs | [Français](LORA_APRS_NATIVE_FORMAT_fr.md) · [English](LORA_APRS_NATIVE_FORMAT.md) | Architecture proposée, distincte du périmètre déjà implémenté |
| Format natif : octets | [Français](LORA_APRS_NATIVE_FRAME_DRAFT0_fr.md) · [English](LORA_APRS_NATIVE_FRAME_DRAFT0.md) | Brouillon 0 implémenté et testé ; format expérimental |
| Routage retour des messages | [Français](REVERSE_MESSAGE_ROUTING_fr.md) · [English](REVERSE_MESSAGE_ROUTING.md) | Chemin retour appris et observation passive expérimentale de deux chemins |
| Doublons APRS-IS et aprs.fi | [Note de référence](APRS_IS_DUPLICATE_HANDLING_fr.md) | Règles à relire avant toute analyse de doublons |
| Référence APRS-IS | [Markdown](APRS_IS_REFERENCE.md) · [PDF](APRS_IS_REFERENCE.pdf) | Référence complémentaire |
| Authentification distante | [Français](REMOTE_CONTROL_AUTH_DRAFT_FR.md) · [English](REMOTE_CONTROL_AUTH_DRAFT.md) | Protocole, commandes RXT signées, sauvegarde ; correction OTA du 8 décembre : commandes sans digi et date de build par radio ; guide opérateur Graywolf distinct |
| Première mise à jour par LoRa | [PDF français](LORA_OTA_OPERATOR_fr.pdf) · [English PDF](LORA_OTA_OPERATOR.pdf) · Sources : [FR](LORA_OTA_OPERATOR_fr.md) / [EN](LORA_OTA_OPERATOR.md) | Une page pour débuter dans Graywolf : réglages, envoi, reprise, clé de signature |
| Flasher une cible par LoRa | [PDF français](LORA_OTA_GUIDE_fr.pdf) · [English PDF](LORA_OTA_GUIDE.pdf) · Sources : [FR](LORA_OTA_GUIDE_fr.md) / [EN](LORA_OTA_GUIDE.md) | Firmware iGate OTA unifié configurable comme contrôleur, relais ou cible ; transfert complet direct ou relayé, vérification et reprise |

## Propositions en discussion

La section de coordination des [profils de service differents](LORA_OTA_GUIDE_fr.md#coordination-de-profils-de-service-differents)
decrit le rendez-vous du relais, pilote par Graywolf, du firmware unifie
`4.0.2RXT-OTA2.2` : un passage de banc reussi les 14 et 15 novembre 2026, sans
validation terrain.

[Format commun natif et PPM : variantes chiffrées](proposals/FORMAT_COMMUN_VARIANTES_fr.md)
· [English](proposals/COMMON_FORMAT_VARIANTS.md).

Ce travail compare les formats et le coût des codecs. Il ne constitue pas
une décision de format ni une validation de la chaîne complète de relayage.
Les tailles avec RXT sont des estimations distinctes des essais de codec.

[Mises à jour par LoRa : approche combinée](proposals/LORA_OTA_COMBINED_fr.md) · [PDF français](proposals/LORA_OTA_COMBINED_fr.pdf) ·
[English](proposals/LORA_OTA_COMBINED.md) · [English PDF](proposals/LORA_OTA_COMBINED.pdf)
: état au 24 décembre 2026 et suite prévue. Couvre le transport par pages, les
mises à jour servies entre voisins directs, le dépôt d’images, les tables P2, la
vérification de la base signée d’un différentiel et le travail restant.
Le suivi sur le profil normal est implémenté dans les versions locales.
Le banc a validé le retour au profil normal après perte de rapports.

[Transfert servi entre voisins et rapports de progression](proposals/LORA_OTA_SERVE.md)
(en anglais). Décrit la négociation du suivi avec Graywolf, la reprise du
service APRS par le contrôleur et le retour au profil de transfert.

[OTA LoRa expérimental](proposals/LORA_OTA_BENCH_fr.md) : banc autonome,
puis intégration iGate avec armement radio, confirmation du démarrage
et retour automatique après changement de profil. Le transfert complet
par un relais est validé en laboratoire. L'envoi groupé, le cache du relais
et la reprise persistante ont aussi été validés lors d'un transfert complet
par un relais, avec reset de la cible pendant le transfert. Aucun de ces prototypes ne constitue
une garantie de déploiement distant.
Un essai court sur cartes vérifie aussi la reprise après redémarrage du
relais, avec conservation des pages durables et refus d'activer l'image incomplète.
Le profil temporaire peut être choisi et activé par commande RF authentifiée ;
un essai court vérifie ce changement et le retour au profil habituel.

[Évaluation de la taille des blocs OTA](proposals/LORA_OTA_BLOCK_BENCH_fr.md)
· [English](proposals/LORA_OTA_BLOCK_BENCH.md) :
protocole comparatif, tailles négociées, mesures CSV/JSON et limites ; cinq
tailles vérifiées en direct, puis six tailles répétées par un relais sur la
liaison atténuée. La décision du 14 novembre fixe la taille utile par défaut
à 128 octets ; les autres tailles restent disponibles pour les essais.

## Comptes rendus d’essais

Chaque compte rendu est daté. Ses conclusions restent limitées aux versions,
configurations et observations qu’il décrit ; il ne fait pas office de
spécification actuelle.

| Date | Essais |
|---|---|
| 28 septembre 2026 | [Correctifs RF](tests/2026-09-28/VALIDATION_CORRECTIFS_RF_20260928_fr.md) · [English](tests/2026-09-28/RF_FIX_VALIDATION_20260928_en.md) |
| 29 septembre 2026 | [RXT v2](tests/2026-09-29/VALIDATION_RXT_V2_20260929_fr.md) · [English](tests/2026-09-29/RXT_V2_VALIDATION_20260929_en.md) |
| 30 septembre 2026 | [Natif et frontière APRS-IS](tests/2026-09-30/ESSAI_NATIF_ET_RXT_APRSIS_20260930_fr.md) · [English](tests/2026-09-30/NATIVE_TRIAL_AND_RXT_APRSIS_20260930_en.md) |
| 13 octobre 2026 | [RXT natif sur l’air](tests/2026-10-13/VALIDATION_RXT_NATIVE_RF_20261013_fr.md) · [English](tests/2026-10-13/VALIDATION_RXT_NATIVE_RF_20261013.md) |
| 26 octobre 2026 | [Filtre des types de trame et Bluetooth](tests/2026-10-26/VALIDATION_LORA_FRAME_BT_20261026_fr.md) : comparaison à la compilation, antérieure aux mesures de tas sur carte |
| 27 octobre 2026 | [Collisions entre relais](tests/2026-10-27/RELAY_COLLISIONS_20261027_fr.md) : expérimentation mise de côté ; branche d’archive indiquée dans le rapport |
| 29 octobre 2026 | [OTA LoRa direct entre deux ESP32](tests/2026-10-29/OTA_LORA_DIRECT_fr.md) : banc autonome puis intégration dans le firmware iGate complet ; armement radio, partition inactive, retour arrière et récupération du profil radio initial |
| 30 octobre 2026 | [OTA LoRa avec la cible sans Wi-Fi](tests/2026-10-30/OTA_LORA_fr.md) : image complète, confirmation radio et retours arrière en direct puis par F4MLV-10 |
| 31 octobre 2026 | [Reprises OTA sur quatre pages](tests/2026-10-31/OTA_RELAY_RESTART_fr.md) : cache perdu, groupe interrompu, acquittement perdu et coupure physique de la cible avec une page partielle |
| 31 octobre 2026 | [Profils OTA configurés par RF](tests/2026-10-31/OTA_RF_PROFILES_fr.md) : profil choisi, refus d'un paramètre incompatible, transfert court et retours après silence, commande et reset ; complément APRS signé et bail de 30 secondes |
| 1 novembre 2026 | [Commandes RXT et profils OTA par radio](tests/2026-11-01/APRS_RXT_OTA_RF_fr.md) : tuples RXT ON/OFF, sauvegarde après reset, échanges sur profil temporaire et retours explicite, après silence et reset |
| 1 novembre 2026 | [Blocs OTA variables](tests/2026-11-01/OTA_BLOCK_SIZES_fr.md) · [English](tests/2026-11-01/OTA_BLOCK_SIZES.md) : cinq tailles en direct, 128/175 par un relais avec et sans atténuateur (820 Ω puis 8,2 kΩ), 8 Ko vérifiés en flash ; comparaison RSSI jusqu’à 82 kΩ, sans choix d’une taille optimale |
| 8 novembre 2026 | [Blocs OTA sur une liaison relayée et atténuée](tests/2026-11-08/OTA_BLOCK_SIZES_RELAY_ATTENUATED_fr.md) · [English](tests/2026-11-08/OTA_BLOCK_SIZES_RELAY_ATTENUATED.md) : échantillons de 64 Ko, trois répétitions complètes à 9 dBm, blocs de 128 à 175 octets les plus rapides dans ce montage ; reprise rouverte par un nouveau `HELLO`, puis perte des réponses en profil rapide, cause non déterminée |
| 11 novembre 2026 | [Reprise OTA sur la liaison relayée et atténuée](tests/2026-11-11/OTA_PROFILE_RECOVERY_ATTENUATED_fr.md) · [English](tests/2026-11-11/OTA_PROFILE_RECOVERY_ATTENUATED.md) : cinq passages ciblés avec la console de MLV-15 ; deux échantillons de 64 Ko vérifiés après reprise durable, trois échecs sur le trajet retour rapide ; retour au profil normal corrigé et vérifié |
| 13 novembre 2026 | [Transfert OTA d'une image complète par un relais](tests/2026-11-13/VALIDATION_OTA_IMAGE_COMPLETE_20261113_fr.md) · [English](tests/2026-11-13/FULL_IMAGE_RELAYED_OTA_VALIDATION_20261113_en.md) : image de 1 782 064 octets vérifiée sans activation, avec reprise après une perte de liaison |
| 14 novembre 2026 | [Cycle OTA complet par un relais](tests/2026-11-14/VALIDATION_CYCLE_OTA_COMPLET_20261114_fr.md) · [English](tests/2026-11-14/FULL_RELAYED_OTA_CYCLE_VALIDATION_20261114_en.md) : montage, préparation, commande du client Python, résultats et preuves horodatées ; image complète vérifiée et activée, rollback automatique, seconde activation et confirmation finale |
| 14 décembre 2026 | [Rapports OTA sur le profil normal](tests/2026-12-14/RAPPORTS_OTA_fr.md) · Transfert depuis un dépôt, reprise du suivi, réception APRS et contrôle final |
| 14 décembre 2026 | [Manifeste signé par l’opérateur](tests/2026-12-14/MANIFESTE_SIGNE_fr.md) · Refus vérifiés par la station, révocation de clé, mise à jour signée servie depuis un dépôt |
| 23 décembre 2026 | [Configuration signée par LoRa](tests/2026-12-23/CONFIGURATION_LORA_fr.md) · Texte en quatre messages, clé opérateur, confirmation et retour automatique après dix minutes |
| 24 décembre 2026 | [Diagnostic HELLO par relais](tests/2026-12-24/HELLO_RELAIS_fr.md) · Réponse authentifiée et refus d’un compteur périmé observés sur deux consoles |
| 24 décembre 2026 | [Tables de partitions P2](tests/2026-12-24/PARTITIONS_P2_fr.md) · Démarrage du TTGO sur les deux emplacements et contrôle par LoRa via la Heltec |
| 24 décembre 2026 | [Base signée d’un différentiel](tests/2026-12-24/BASE_DIFFERENTIEL_fr.md) · Base différente refusée et base identique vérifiée par LoRa via un relais |
| 25 décembre 2026 | [SF du contrôleur local via Graywolf](tests/2026-12-25/LOCAL_RADIO_SF_fr.md) · Confirmation LoRa avec TX SF7 et RX SF12, puis retour des deux stations à SF12 |
| 25 décembre 2026 | [Fréquence et taux de codage via Graywolf](tests/2026-12-25/LOCAL_RADIO_PROFILE_fr.md) · Confirmation LoRa entre deux profils RX/TX distincts |
| 25 décembre 2026 | [Réception d’un correctif signé](tests/2026-12-25/DELTA_RECEPTION_fr.md) · Mauvaise base refusée, interruption et reprise sur Heltec en liaison directe |
| 25 décembre 2026 | [Installation d’un correctif signé](tests/2026-12-25/DELTA_APPLICATION_fr.md) · Correctif modifié refusé, redémarrage pendant la reconstruction, retour arrière et confirmation sur Heltec |
| 25 décembre 2026 | [Correctif installé à travers un relais](tests/2026-12-25/DELTA_RELAIS_fr.md) · TTGO en table P2, redémarrage du relais puis de la station, retour arrière et confirmation |
| 25 décembre 2026 | [OTA2.6 installée par correctif depuis Graywolf](tests/2026-12-25/DELTA_FENETRE_OTA26_fr.md) · Heltec en liaison directe et TTGO en table P2 par un relais |
| 25 décembre 2026 | [Mise à jour LoRa d’une Heltec V3.2](tests/2026-12-25/OTA_HELTEC_fr.md) · Image signée en liaison directe, retour arrière automatique, réactivation et confirmation par radio |
| 26 décembre 2026 | [Essai radio par rafales commandé à distance](tests/2026-12-26/ESSAI_RF_RAFALES_fr.md) · arrêt automatique et sur ordre, service suspendu, redémarrage |
| 26 décembre 2026 | [Une image envoyée une seule fois à deux stations](tests/2026-12-26/DIFFUSION_GROUPE_fr.md) · réparation par parité, puis fin de mise à jour station par station |
| 26 décembre 2026 | [Correctif installé à travers deux relais](tests/2026-12-26/DELTA_CHAINE_fr.md) · TTGO en table P2, réponses perdues, retours automatiques, puis installation confirmée |
| 28 décembre 2026 | [Essai radio par rafales : durées, silences courts et autre réglage radio](tests/2026-12-28/ESSAI_RF_REGLAGES_fr.md) · fréquence, largeur et SF au choix, retour au réglage habituel |
| 29 décembre 2026 | [Heure GPS et position émise par un iGate](tests/2026-12-29/HEURE_ET_POSITION_GPS_fr.md) · horloge calée sur le PPS, lecture continue du récepteur |
| 29 décembre 2026 | [Erreur de fréquence des stations et sens du FO](tests/2026-12-29/ETALONNAGE_FREQUENCE_fr.md) · T-Beam 1W étalonné par le PPS, puis quatre stations par leur FO |
| 29 décembre 2026 | [Réponses de page perdues en liaison directe](tests/2026-12-29/REPONSES_PERDUES_DIRECT_fr.md) · 11 % des réponses masquées, aucune perte de liaison, installation confirmée |
| 30 décembre 2026 | [OTA2.13 : une seule version avec LACF](tests/2026-12-30/OTA2.13_LACF_UNIFIE_fr.md) · réception et émission LACF, T-Beam 1W compris |
| 30 décembre 2026 | [OTA2.14 : service à travers un puis deux relais](tests/2026-12-30/SERVICE_PAR_RELAIS_OTA2.14_fr.md) · campagne de proche en proche, pages compressées, version plus ancienne refusée |
| 31 décembre 2026 | [Retrait des relais d’une ancienne route](tests/2026-12-31/RETRAIT_ANCIENS_RELAIS_fr.md) · F4MLV-17 perd son rôle quand la route de BALEST change |
| 31 décembre 2026 | [OTA2.16 : image compressée à travers deux relais](tests/2026-12-31/SERVICE_COMPRESSE_DEUX_RELAIS_OTA2.16_fr.md) · demande d’inventaire du dépôt transmise par les relais |
| 2 janvier 2027 | [OTA2.14 publiée : mise à jour directe, puis à travers deux relais](tests/2027-01-02/OTA2.14_DEUX_RELAIS_fr.md) · coupure d’alimentation de la cible, retour arrière et reprise sans renvoi |

Les captures, bancs, binaires et sauvegardes restent dans `logs/`, ignoré
par Git. Les journaux de l’essai Bluetooth sur carte du 26 octobre sont dans
`logs/bt-20261026/` ; les sauvegardes de configuration peuvent contenir des
secrets et ne doivent pas être publiées.

Les commandes APRS signées du profil OTA sont décrites dans la
[proposition OTA](proposals/LORA_OTA_BENCH_fr.md#commandes-aprs-authentifiées--premier-essai-radio).
Les essais du 1 novembre vérifient les échanges sur le profil temporaire
et les retours explicite, après silence et après reset en liaison directe.

## Présentations et archives

- OTA LoRa — mise à jour du 31 octobre 2026 :
  [Français](presentations/2026-10-30/LoRa_APRS_Multihop_OTA_for_Jon_fr.md)
  · [PDF français](presentations/2026-10-30/LoRa_APRS_Multihop_OTA_for_Jon_fr.pdf)
  · [English](presentations/2026-10-30/LoRa_APRS_Multihop_OTA_for_Jon.md)
  · [English PDF](presentations/2026-10-30/LoRa_APRS_Multihop_OTA_for_Jon.pdf).
  Résultats du transfert par un relais, envoi groupé, reprises après panne,
  coupure réelle sur page partielle et choix du profil par RF ;
  commandes RF signées, limites et développements restant à réaliser. Sources, PDF et générateur
  sont conservés ensemble.
- [Présentations du 15 octobre 2026](presentations/2026-10-15/) : sources
  Markdown, documents ODT, PDF et diapositives conservés ensemble. Ils
  décrivent l’état et les explications de cette date, pas le firmware courant.
- [Correspondances préparées pour Jon](archives/correspondence/2026-10-15/) :
  brouillons et exports conservés pour historique ; leur présence ne prouve
  pas qu’ils ont été envoyés.
- Proposition historique des tuples RXT v2 :
  [français](archives/proposals/RXT_V2_fr.md) ·
  [English](archives/proposals/RXT_V2.md). Le transport actuel est décrit
  dans [RXT.md](RXT.md).

## Notes locales et inventaire

`docs/local/`, ignoré par Git, contient les reprises historiques, les
investigations d’authentification et le diagnostic AnyDesk. La note BURNTX
du 24 octobre est signalée comme une piste abandonnée : le correctif
firmware qu’elle décrivait a été retiré.

L’inventaire de gestion reste à son chemin prescrit :
`docs/DEPLOYMENTS_fr.md`. Les consignes de reprise restent dans `AGENTS.md`.
Ces fichiers locaux et les secrets ne sont pas des documents à publier.

## Web Flasher

[Procédure de compilation et publication](flasher/README.md).

Le flasher conserve ses chemins : `index.html`, `manifest-*.json`,
`favicon.png` et `firmware/`. La réorganisation documentaire ne remplace
aucun binaire et ne modifie aucun manifeste.
