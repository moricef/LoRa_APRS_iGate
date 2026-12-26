# Correctif installé à travers deux relais, 26 décembre 2026

## Objet

Installer un correctif signé sur une TTGO en table P2 à travers une chaîne de
deux relais, sans intervention par USB.

## Matériel et versions

- Route : F4MLV-2 (contrôleur) → GENATX → F4MLV-10 → BALEST.
- GENATX : Heltec V3.2. F4MLV-2, F4MLV-10 et BALEST : TTGO LoRa32 v2.1.
- Contrôleur et relais en `4.0.2RXT-OTA2.6` ; BALEST alterne entre
  `4.0.2RXT-OTA2.5-P2` et `4.0.2RXT-OTA2.6-P2`.
- Profil normal : 433,775 MHz, 125 kHz, SF12. Transfert : 434,500 MHz,
  500 kHz, SF7.
- Moteur OTA de Graywolf lancé par un test de banc, et non depuis la fenêtre.

## Résultats

| Passage | Graywolf | Transfert du correctif | Reconstruction | Résultat |
|---|---|---|---|---|
| 1. OTA2.6 → OTA2.5 | `ba66a474` | 79 706 octets, 4 min 10 s | 30 s | Image confirmée par radio, tâche en échec à la clôture |
| 2. OTA2.5 → OTA2.6 | `d1bfb96c` | 79 855 octets, 6 min 48 s | 29 s | Pas de confirmation, retour automatique à l’OTA2.5 |
| 3. OTA2.5 → OTA2.6 | `c0c89a6e` | 79 855 octets, 3 min 49 s | 29 s | Pas de confirmation, retour automatique à l’OTA2.5 |
| 4. OTA2.5 → OTA2.6 | `217ed145` | 79 855 octets, 3 min 49 s | 30 s | Installé, confirmé et relu, 14 min 15 s au total |

Le transfert va de la confirmation du profil rapide au stockage complet du
correctif. L’image finale active a l’empreinte du manifeste signé,
`pending=0`.

## Défauts trouvés et corrigés dans Graywolf

- **Clôture de session.** Quand la réponse à la clôture se perd, la station a
  déjà fermé la session et ignore les répétitions. Graywolf attend maintenant
  l’expiration de la session, puis poursuit. Ce cas s’est reproduit au passage
  4, qui a réussi.
- **Acquittement USB.** Au passage 2, le contrôleur n’a pas confirmé
  l’émission d’un bloc, et la reprise complète a pris 2 min 05 s. Graywolf
  continue maintenant la page et ne renvoie que les blocs manquants ; deux
  acquittements manquants de suite provoquent toujours une reprise.
- **Première réponse après redémarrage.** Quand elle se perd, Graywolf ouvre
  maintenant une session neuve. Aux passages 2 et 3, la session ouverte par
  la première demande avait expiré avant la confirmation, et la station est
  revenue à l’ancienne image après 180 secondes.

Chaque correction est couverte par un test sur simulateur. Au passage 4, la
première réponse après redémarrage est arrivée du premier coup, et aucun
acquittement USB n’a manqué : ces deux corrections ne sont donc vérifiées
qu’en simulation.

## Limites

- Voir le complément ci-dessous pour les réponses que F4MLV-10 n’a pas
  relayées.
- Le test sur simulateur passe avec une ou deux réponses perdues après le
  redémarrage, pas davantage.
- Toutes les stations étaient proches : l’essai ne mesure pas la portée.
- Un relais en mode éco ignore les commandes OTA. F4MLV-10 en a été sortie
  avant l’essai.

## Complément : réponses non relayées et passages 5 et 6

Les journaux des cinq premiers transferts montrent deux cas distincts.

- **Clôture.** BALEST émettait sa balise en retard environ 10 ms après sa
  réponse, pendant que F4MLV-10 la relayait. Depuis l’OTA2.7, une station
  retient ses propres trames pendant que les relais répètent sa réponse.
- **Réponse tardive.** F4MLV-10 a perdu 5 des 14 réponses que BALEST envoyait
  après 2 à 4 secondes de calcul, et aucune des 37 réponses immédiates, hors
  clôtures. Une autre trame a pu occuper son récepteur entre-temps ; ce point
  n’est pas démontré. Depuis l’OTA2.8, la station calcule l’empreinte de son
  image au démarrage et répond sans attendre.

| Passage | Firmware de F4MLV-10 | Graywolf | Correctif | Résultat |
|---|---|---|---|---|
| 5. OTA2.6 → OTA2.7 | OTA2.7 | antérieur à `4af51535` | 89 293 octets | Pas de confirmation, retour automatique à l’OTA2.6 |
| 6. OTA2.6 → OTA2.8 | OTA2.7 | `4af51535` | 118 197 octets | Installé et confirmé 123 secondes après l’ordre d’activation, puis vérifié |

Au passage 5, la réponse à l’activation s’est perdue et Graywolf l’a redemandée
trois fois, pendant 135 des 180 secondes disponibles. Il appelle maintenant la
station redémarrée dès la première absence de réponse.
