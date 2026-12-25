# Fréquence et taux de codage de la radio locale, 25 décembre 2026

Le moteur Go du panneau **Local radio** est lancé sous le compte de service
Graywolf. Le contrôleur F4MLV-2 utilise le build TTGO `4.0.2RXT-OTA2.4`
du 25 décembre à 14:40:57 UTC, SHA-256
`473404565eb027611eef79cd9933c2e3f0f90495ee4530e59b5f4cff313db48b`.
BALEST conserve le [build de l’essai sur les SF](LOCAL_RADIO_SF_fr.md).

| Direction | F4MLV-2 | BALEST |
|---|---|---|
| Réception | 433,775 MHz, SF12, CR4/5 | 434,100 MHz, SF12, CR4/6 |
| Émission | 434,100 MHz, SF12, CR4/6 | 433,775 MHz, SF12, CR4/5 |

BW 125 kHz des deux côtés. Le moteur Graywolf enregistre les six valeurs
du contrôleur, puis les relit après redémarrage par USB. Les WebUI des
deux cartes confirment les profils du tableau. Deux commandes sont
restées sans réponse lors de la première tentative. Lors de la répétition
à 14:46 UTC, la console de BALEST confirme l’authentification de la
lecture de CR4 et la réponse `lora.rxCodingRate4=6` arrive à F4MLV-2.
La réponse `CFG CONFIRMED` arrive à 14:47:08 UTC.

Le test valide un échange signé quand la fréquence et le taux de codage
diffèrent entre réception et émission. Il ne mesure pas un taux de
réussite de la liaison. La largeur de bande n’a pas changé.

F4MLV-2 revient par USB à 433,775 MHz, SF12 et CR4/5 dans les deux sens.
BALEST reprend le même profil. F4MLV-2 reçoit `CFG CONFIRMED`
du retour à 14:48:44 UTC.
