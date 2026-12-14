# Rapports de progression pendant un transfert servi — 14 décembre 2026

Sur ce banc, le contrôleur a repris le service APRS pendant le transfert
et retrouvé le profil normal après chacune des trois interruptions du suivi.
La cible a confirmé l’installation sur les deux essais.

## Montage et méthode

Un contrôleur TTGO et un serveur Heltec V3.2 utilisent les builds locaux
`4.0.2RXT-OTA2.3` de 09:56:04 et 09:55:40 UTC. Le serveur lit dans son dépôt
une application TTGO de 1 806 144 octets et la transmet directement à une
TTGO LoRa32 V2.1. Profil normal 433,775 MHz, BW125, SF12. Profil temporaire
434,500 MHz, BW500, SF7. Les deux utilisent CR 4/5.

Le moteur OTA de Graywolf a été lancé localement hors interface Web.
Le premier essai utilise le développement sur base `46d10401`, le second
la correction de `17f641e1`. Un filtre réservé au deuxième essai devait
ignorer les rapports 1 et 2. Aucun des deux n’est arrivé au filtre.
La cause des rapports manquants reste inconnue.

## Mesures

| Observation | Premier essai | Après correction |
|---|---:|---:|
| Départ à l’octet zéro, jusqu’à la vérification de l’image | 24 min 47 s | 26 min 27 s |
| Rapports signés acceptés | 7 | 17 |
| Dernier rapport reçu | nº 8 | nº 26, terminé |
| Blocs retransmis sur l’ensemble de l’envoi | total inconnu | 121 |
| Partition active et de démarrage après confirmation | app1 | app0 |

Au premier essai, après 150 s sans rapport valide, le contrôleur a retrouvé
la progression sur le profil temporaire et y est resté. Après correction,
il est revenu au profil normal dès la confirmation d’une page supplémentaire
par la cible. Les temps entre la demande de repli et la confirmation USB du
retour ont été de 0,171 s, 1,126 s et 1,194 s. Ces durées excluent les 150 s
d’attente sur le profil normal. La médiane des dix intervalles entre rapports
de progression consécutifs reçus a été de 60,42 s.

Des paquets APRS ordinaires sont apparus dans l’historique de réception du
contrôleur pendant le suivi. Le compteur d’octets reçus sur sa connexion
TNC2 a augmenté. Ces observations établissent la réception en parallèle.
Elles ne mesurent ni le taux de perte APRS ni le fonctionnement en émission.

Pour les deux essais, Graywolf a obtenu la vérification par la cible avant
activation, puis a relu après redémarrage la version attendue, les partitions
concordantes, `pending=false` et le SHA-256 du fichier
`872304badcf16621935aaf473f227b73ade427f1fc0199d8402ff05cae713839`.

Le 13 décembre, la même image sur les mêmes profils avait demandé 22 min 52 s
jusqu’à la vérification. Le deuxième essai du 14 a pris 3 min 35 s de plus
(+15,6 %). Les retransmissions et les conditions radio ont pu varier.
Cet écart ne mesure donc pas le seul coût des rapports.
