# Réglage des SF du contrôleur local, 25 décembre 2026

Sur le banc TTGO, F4MLV-2 commande BALEST en TNC2 TCP. Les deux cartes
utilisent 433,775 MHz, BW 125 kHz et CR 4/5. Elles exécutent le build
`4.0.2RXT-OTA2.4` du 25 décembre à 14:23:50 UTC, SHA-256
`0b3f5bf3bfc39684f682200bdaa3e1ee0d7e2bdc227ddfa5df84fb6c3bee399c`.

Le moteur Go du panneau **Local radio**, lancé sous le compte du service
Graywolf, lit le contrôleur à RX SF12 / TX SF12. Il enregistre RX SF12 /
TX SF7 puis relit la configuration après redémarrage. La WebUI du
contrôleur confirme les deux valeurs. La WebUI de BALEST confirme RX SF7
et TX SF12 après le redémarrage de la cible.

À 14:31:30 UTC, le contrôleur envoie `CFG=CONFIRM` par LoRa à BALEST.
À 14:31:34 UTC il reçoit `CFG CONFIRMED`. L'essai établit que, sur une
fréquence commune, le contrôleur peut émettre sur le SF de réception de
la cible et recevoir la réponse sur un autre SF. Une requête de lecture
avant la confirmation est restée sans réponse. L'essai mesure un
aller-retour réussi, sans mesure de taux de réussite.

Les tests Go du panneau vérifient le refus d'une autre station, la plage
de SF, la lecture et la détection d'une relecture incohérente. L'échange
radio a été lancé par le client de banc TNC2. Le test USB a utilisé le
même moteur que le panneau de Graywolf.

Le moteur Go rétablit RX SF12 / TX SF12 sur F4MLV-2. Après avoir
rétabli RX SF12 sur BALEST, la confirmation radio est reçue à 14:33:01 UTC.
Une lecture signée retourne `lora.rxSpreadingFactor=12` à 14:33:11 UTC.
