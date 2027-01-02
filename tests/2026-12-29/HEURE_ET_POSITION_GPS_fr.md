# Heure GPS et position émise par un iGate

29 décembre 2026, LilyGO T-Beam 1W, récepteur L76K à 9600 bauds, 6 à 7 satellites, HDOP 2,1 à 2,4.

## Position émise

Le récepteur n'était lu qu'au moment de la balise. Le tampon série se remplit en une seconde environ :
la balise pouvait alors reprendre une position ancienne. Mesure avec une balise par minute, émission
coupée : sur six balises après la première, deux portaient une position vieille de 58 et 59 secondes.

Le récepteur est maintenant lu en continu. La position est retenue avec au moins 6 satellites, un HDOP
de 5 au plus et moins de 10 secondes d'âge. Si le signal se perd, la dernière position correcte est
gardée. Deux balises mesurées après correction : positions de 1 et 802 ms.

## Heure

L'heure GPS règle l'horloge dès qu'une position correcte est connue, avec ou sans Internet, et passe
avant l'heure Internet. Quand la carte reçoit le signal PPS, l'heure est calée sur son début.

La fin de l'impulsion PPS, 104 ms après son début, déclenche des dizaines d'interruptions. Prises en
compte, elles retardaient l'horloge de 103 ms ; elles sont ignorées.

Sans heure Internet, 36 impulsions comparées à l'horloge du PC (USB) : écart médian de 2,5 ms. Le PC
avait lui-même 11 à 12 ms de retard sur deux serveurs NTP.

## Page web

La page « Station » affiche l'état du récepteur : satellites, HDOP, position et son âge, source de
l'heure. Les cartes sans récepteur n'affichent pas cet encart. Vérifié sur la carte avec 5 satellites,
donc sans position retenue, et par test pour les autres cas.

## Limites

- L'heure n'a été mesurée que sur cette carte. Sans signal PPS, elle retarde du temps d'envoi de la
  trame NMEA, non mesuré.
- La carte n'a pas été essayée en mouvement, ni avec une perte du signal GPS.
