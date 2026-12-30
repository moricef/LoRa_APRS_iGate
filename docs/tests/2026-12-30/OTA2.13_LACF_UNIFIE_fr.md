# OTA2.13 : une seule version avec LACF

30 décembre 2026. Depuis l'OTA2.9, LACF et le reste du firmware suivaient deux branches séparées. L'OTA2.13
les réunit : LACF, T-Beam 1W, GPS, étalonnage de fréquence, essais radio et mise à jour par radio.
Le format d'émission reste le texte par défaut ; la réception LACF est toujours active.

## Conditions

GENATX (Heltec V3.2), BALEST (TTGO, table P2) et T-Beam 1W, flashés par USB sans changement de réglages.
Trafic sur 433,775 MHz, SF12, BW125, CR 4/5, cartes proches les unes des autres.

## Résultats

GENATX a émis cinq paquets en texte, puis cinq en LACF : position, position longue, message, statut, météo.

| Format | Reçus par BALEST | Reçus par le T-Beam 1W |
|---|---|---|
| Texte | 4 sur 5 | 5 sur 5 |
| LACF | 5 sur 5 | 5 sur 5 |

Le paquet manquant est le tout premier, émis juste après le redémarrage des cartes ; la cause n'est pas établie.

| Paquet | Texte | LACF | Temps d'antenne |
|---|---|---|---|
| Position compressée | 67 octets | 56 octets | −11 % |
| Position longue | 92 octets | 63 octets | −26 % |
| Message | 87 octets | 81 octets | −5 % |
| Statut | 70 octets | 64 octets | −6 % |
| Météo | 91 octets | 55 octets | −35 % |

Le T-Beam 1W a ensuite émis sa balise en LACF : reçue par GENATX et BALEST. F4MLV-2, en OTA2.11 sans LACF,
ne l'a pas reçue, alors que F4MLV-2 recevait la même balise en texte.

Les tests hôte passent, dont les vecteurs de référence de LACF 3.0.0-dev.2 (559, aucun échec) et 14 495 lignes
de trafic réel. Occupation de la flash : TTGO 92,9 %, TTGO P2 96,1 %, T-Beam 1W 91,7 %, Heltec V3.2 90,0 %,
QRP Labs 90,3 %.

## Mise à jour par radio

Image complète signée (1 832 768 octets) envoyée directement par F4MLV-2 à BALEST, sur 434,500 MHz en SF7 BW500 :
36 min 52 s, 448 pages, aucune perte de liaison. BALEST a redémarré sur la nouvelle image, reconnue à sa date de
compilation, avec les mêmes réglages.

## Version finale

Les images recompilées avec la correction du format météo tournent sur GENATX, BALEST, le T-Beam 1W et F4MLV-2.
Le T-Beam a émis une balise avec le champ météo activé, sans capteur : `g...t...` suit directement la position
compressée. Les trois autres cartes l'ont reçue en texte et en LACF.

## Limites

- Aucune mesure météo réelle : le banc n'a pas de capteur.
- Mise à jour par radio essayée sur une seule carte, à courte distance.
- QRP Labs : compilation seulement.
- Peu de paquets, à courte distance : ces chiffres ne disent rien de la portée.
