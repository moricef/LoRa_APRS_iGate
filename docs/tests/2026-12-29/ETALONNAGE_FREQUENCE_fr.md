# Erreur de fréquence des stations et sens du FO

29 décembre 2026. But : connaître l'erreur de fréquence propre à chaque station, alors que le FO du
RXT ne donne que l'écart entre deux stations.

## Étalonnage du T-Beam 1W

L'oscillateur du SX1262 fixe à la fois la fréquence émise et la durée des symboles. Un firmware de mesure
a chronométré des trames de 240 et 24 octets (SF12, BW125, CR4/5) sur 434,500 MHz, Power 0. Leur
différence, 215 symboles, élimine les délais fixes. Le quartz de l'ESP32 est lui-même corrigé par le PPS.

| Série | Paires de trames | Quartz ESP32 | SX1262 | À 433,775 MHz |
|---|---|---|---|---|
| 1 | 4 | −8,3 ppm | −0,28 ppm | −120 Hz |
| 2 | 5 | −8,9 ppm | −0,51 ppm | −220 Hz |

Valeur retenue : −170 Hz, à 150 Hz près environ. Les durées d'une même série se répètent à 4 µs près ;
l'incertitude vient surtout du quartz, qui varie de 0,6 ppm d'une série à l'autre.

Le PPS s'interrompt pendant les émissions : le quartz n'est mesuré qu'avant et après.

## Sens du FO

Le T-Beam a reçu les trames émises par F4MLV-10 en écoutant tour à tour sur deux fréquences :

| Écoute | Trames | FO |
|---|---|---|
| 433,775 MHz | 6 | +573 à +606 Hz |
| 433,774 MHz | 6 | −425 à −451 Hz |

Baisser le récepteur de 1 000 Hz baisse le FO d'environ 1 030 Hz : **FO = récepteur − émetteur**. Un FO
positif signifie que l'émetteur est plus bas que le récepteur.

Le sens est le même sur SX1278 : le T-Beam a reçu F4MLV-10 à +565 Hz, F4MLV-10 a reçu le T-Beam à
−597 Hz.

## Erreur de chaque station

F4MLV-10 est reçue par les quatre autres stations. Avec l'erreur du T-Beam, leurs FO donnent :

| Station | FO de F4MLV-10 | Erreur à 433,775 MHz | ppm |
|---|---|---|---|
| T-Beam 1W | +565 à +606 Hz | −170 Hz | −0,4 |
| GENATX | +839 à +859 Hz | +100 Hz | +0,2 |
| F4MLV-10 | | −750 Hz | −1,7 |
| BALEST | −73 à −52 Hz | −810 Hz | −1,9 |
| F4MLV-2 | +1 949 à +2 079 Hz | +1 250 Hz | +2,9 |

Une seule station étalonnée suffit donc pour estimer l'erreur de celles qu'elle entend, sans changer leur
firmware.

## Limites

- Aucune comparaison avec une référence de fréquence indépendante.
- Mesures en intérieur, sur une soirée : ni la température ni le vieillissement n'ont été étudiés.

## Étalonnage intégré au firmware (en cours)

La mesure est ajoutée au firmware du T-Beam 1W, après l'OTA2.12 : encart GNSS de la page Station, bouton
« Measure frequency error ». La station émet dix trames à Power 0 sur la fréquence choisie, environ
50 secondes sans relayer, puis garde le résultat. La page RXT affiche alors, sous le FO, l'erreur de la
station entendue directement.

**Première version, dates prises par interruption : non fiable.** Quatre essais complets ont donné +0,78,
−1,25, −0,64 et −0,48 ppm. Sur les trois derniers, suivis en détail, le quartz restait stable (−9,1 à
−9,2 ppm), mais les durées de trames de même longueur différaient de 1 à 17 µs, 1 ppm valant 7 µs.

**Version actuelle, dates prises par l'unité de capture de l'ESP32 (80 MHz).** Sur les dix trames d'un
essai, l'écart entre trames de même longueur est de 0,3 µs au plus :

| Trames | Durées, en µs de l'ESP32 |
|---|---|
| 240 octets | 8 528 048,75 à 8 528 049,04 |
| 24 octets | 1 482 993,44 à 1 482 993,49 |

L'essai a été arrêté avant la fin : le GPS n'avait plus de satellites pour mesurer le quartz après les trames.
**Il n'y a donc pas encore de résultat complet avec cette version.**

Le firmware ne donne pas de résultat si le PPS s'écarte de plus de 2 µs d'une seconde régulière, si le quartz
varie de plus de 0,5 ppm, ou si des trames de même longueur diffèrent de plus de 5 µs.

Reste à faire : quatre étalonnages concordants avec un bon GPS, puis la comparaison avec les −0,3 à −0,5 ppm
du firmware de mesure. L'incertitude de 150 Hz affichée dans la page web sera revue à ce moment-là. Une valeur
fausse (−0,48 ppm) de la première version reste en mémoire dans la carte d'essai jusqu'au prochain étalonnage.
