# LACF 3.0.0-dev.2 — intégration expérimentale iGate

Le 14 décembre 2026, sur la branche `experiment/lacf-3-dev2` issue de
`34017a5`, le firmware `4.0.2RXT-LACF3-dev.2` emploie la référence C du
commit `c6f91d6` de la proposition locale `proposal-3.0.0-dev.2`. Le modèle
expérimental 0 reste inchangé. La liste d’essai code directement APLRG1
et APLRT1. Les autres destinations sont transmises par échappement.

## Comportement à vérifier sur carte

Le choix **Tx frame format** → **LACF 3.0.0-dev.2 (RF test only)** active
le type `3C FF 03`. Le type `3C FF 02` garde son décodeur natif draft 0.
Une station qui relaie conserve le format reçu. Ses propres balises
peuvent annoncer le modèle exact et le profil de réception sur quatre
octets à la première émission puis au plus une fois par heure. Une annonce
qui ne tient pas dans la trame est reportée.

Le relais conserve les octets protégés par le CRC, dont les capacités,
et les tuples RXT des sauts précédents. Un tuple incomplet reste sur la
liaison binaire et disparaît de l’export texte. En l’absence du modèle
ou du code de destination, le relais contrôle l’en-tête, la structure, le
CRC et le contenu vérifiable localement. Seul l’en-tête sert au calcul du
chemin. Aucun contenu APRS ne doit être présenté aux autres services.

## Contrôles sur ordinateur

La commande `sh test/lacf_host/run.sh /chemin/absolu/corpus.txt` utilise
les trois fichiers TNC2 d’Ariège et d’Arizona de la revue du 2 novembre,
concaténés. Elle remplace le chemin de chaque paquet par
`WIDE1-1,WIDE2-2` pour comparer deux sauts successifs à la référence C.
Les deux chemins de code partagent le même codec de bas niveau.

| Contrôle | Résultat |
|---|---:|
| Restitution avec chemin imposé | 14 495 / 14 495 |
| Contenu PPM | 11 181 |
| Contenu brut | 3 314 |
| Sauts simulés identiques à la référence | 28 990 / 28 990 |
| Suppression du dernier octet RXT détectée | 28 990 / 28 990 |

Des cas distincts exercent le déplacement de l’astérisque entre éléments
du chemin, les tuples absents et incomplets, les capacités et le relais
sans modèle ou sans destination connue. Dans ces deux derniers cas, une
altération du contenu empêche le relais. Les suites `native_aprs_host`
(149 contrôles), `digi-host` (67 contrôles), `rxt_host` et
`packet_dedup_host` réussissent.

## Compilation

PlatformIO Espressif32 6.12.0, Arduino ESP32 2.0.17, sans option
`LACF_RF_TEST`. La marge est calculée à partir de la longueur du fichier
d’application complet et des emplacements de 1 966 080 octets lus dans
chaque table de partitions produite.

| Environnement | Binaire (octets) | Marge (octets) |
|---|---:|---:|
| ttgo-lora32-v21_SD | 1 953 712 | 12 368 |
| heltec_wifi_lora_32_V3_2 | 1 854 112 | 111 968 |
| QRPLabs_LightGateway_Plus_1_0 | 1 870 080 | 96 000 |

Ces résultats ne couvrent ni l’exécution sur ESP32, ni le temps d’antenne,
ni la réception radio. Le premier essai devra suivre les mêmes octets sur
trois cartes, de l’émetteur au récepteur via le relais, puis vérifier le
refus d’une trame corrompue et la coexistence des types 01, 02 et 03.
