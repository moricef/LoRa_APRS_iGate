# Une image envoyée une seule fois à deux stations, 26 décembre 2026

## Objet

Envoyer une image complète une seule fois à deux stations, avec réparation des
pertes par parité, puis terminer chaque station séparément dans une campagne.

## Matériel et versions

- Contrôleur : F4MLV-2, TTGO LoRa32 v2.1, `4.0.2RXT-OTA2.6`.
- BALEST : TTGO LoRa32 v2.1 en table P2, `4.0.2RXT-OTA2.8-P2`
  (firmware `c99503d`). Elle installe l'image.
- GENATX : Heltec V3.2, `4.0.2RXT-OTA2.8`. Elle garde la même image TTGO dans
  l'emplacement 2 de son dépôt, sans l'installer.
- Graywolf `a30dc44a`, campagne lancée par un test de banc.
- Image : `4.0.2RXT-OTA2.7-P2`, 1 862 080 octets, manifeste signé.
- Profil normal : 433,775 MHz, 125 kHz, SF12. Transfert : 434,500 MHz,
  500 kHz, SF7. Liaisons directes, sans relais.

## Résultats

| Mesure | Valeur |
|---|---|
| Transfert aux deux stations | 33 min 01 s, 940 octets/s |
| Pages envoyées | 455, une seule fois chacune |
| Pages à réparer | 33 |
| Trames de parité | 42, en un seul tour par page |
| Blocs manquants au pire sur une page | 3 |
| Station sortie du groupe | aucune |

BALEST a ensuite activé l'image sans la recevoir de nouveau. Elle a été
confirmée par radio 88 secondes après l'ordre d'activation, puis vérifiée.
GENATX a vérifié la copie gardée dans son dépôt. La campagne entière a pris
43 min 31 s.

## Limites

- Deux stations proches du contrôleur : ni la portée, ni un groupe de trois ou
  quatre stations ne sont mesurés par radio.
- L'abandon d'une station pendant l'envoi et le repli sur les mises à jour
  individuelles sont vérifiés sur simulateur seulement.
- L'envoi groupé ne passe pas par un relais.
