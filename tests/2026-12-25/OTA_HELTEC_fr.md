# Mise à jour LoRa d’une Heltec V3.2, 25 décembre 2026

L’essai vérifie le cycle complet sur une cible Heltec V3.2 : transfert,
activation, retour arrière automatique, réactivation et confirmation par radio.

## Montage

Graywolf pilote le contrôleur F4MLV-2 (TTGO LoRa32 V2.1, pont USB), firmware
`4.0.2RXT-OTA2.3` du 15 décembre. La cible GENATX (F4MLV-15, Heltec V3.2)
est en liaison directe et exige une image signée par l’opérateur.

| Profil | Fréquence | SF | BW | CR | Puissance |
|---|---|---|---|---|---|
| Normal | 433,775 MHz | 12 | 125 kHz | 4/5 | 20 dBm |
| Transfert | 434,500 MHz | 7 | 500 kHz | 4/5 | 20 dBm |

Image : build Heltec publié `4.0.2RXT-OTA2.4` du 24 décembre à 11:48:04 UTC,
1 781 616 octets, blocs de 128 octets, non compressée, SHA-256
`02a6b79c97a19854b97ea0be9cf0c81064bd5c545a01ad5189602797bc112fd5`.
Avant l’essai, GENATX exécute `4.0.2RXT-OTA2.3` depuis `0x1f0000`, SHA-256
`4989dae3e91b0aabc222941352738f5e9cb0d9f89e89785dab33f8f723e41d08`.

## Résultats

| Heure UTC | Observation |
|---|---|
| 11:33:42 | Manifeste signé accepté (clé 1), début du transfert à l’octet zéro |
| 12:05:08 | Image vérifiée par la cible après 31 min 26 s ; aucun bloc retransmis, deux demandes d’état répétées |
| 12:06:20 | OTA2.4 démarrée à `0x10000`, `pending=true`, confirmation retenue volontairement |
| 12:09:39 | OTA2.3 de nouveau active à `0x1f0000`, `pending=false` |
| 12:10:43 | OTA2.4 réactivée, `pending=true` |
| 12:11:01 | Confirmation par radio, `pending=false` |
| 12:11:56 | Nouvelle session : version OTA2.4, adresse active et adresse de démarrage `0x10000`, SHA-256 de l’image envoyée |

Graywolf a classé la tâche en échec à 12:12:24 : le contrôleur n’a pas
acquitté la commande USB de sortie du mode pont (`OTABRIDGE 115200`). La
console de F4MLV-2 montrait alors l’émission de ses trames APRS habituelles.
Cet échec est postérieur à la vérification finale de la cible.

Après `BRIDGE OFF OK`, le contrôleur a émis ses trois trames de description
de télémétrie (`EQNS`, `UNIT`, `PARM`), puis préparé sa balise 18,1 s après
la sortie du pont. Dans le firmware, ces envois bloquent la boucle qui lit
le port USB, avec 3 s d’attente après chaque trame. Graywolf a cessé
d’attendre au bout de 20 s. Un transfert antérieur (`e0ef5476`) montre la
même séquence et le même échec.

Graywolf `6e95d322` (`feature/dec406`) rétablit la vitesse USB avant de
quitter le mode pont. Sur F4MLV-2, trois ouvertures et fermetures du pont
sans trame radio ont été acquittées, chacune en 0,13 s au plus. La fermeture
après un transfert réel n’a pas été refaite avec cette version.

## Portée

Un seul passage, en liaison directe. L’essai ne porte pas sur une Heltec
derrière un relais, la reprise d’un transfert interrompu, une image
compressée ou la QRP Labs.
