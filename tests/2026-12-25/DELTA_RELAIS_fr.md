# Correctif signé installé à travers un relais, 25 décembre 2026

Étape 5 de la mise à jour différentielle : une TTGO avec la table P2 reçoit
un correctif par un relais, le garde dans sa zone `delta0` et l’installe.

- **Contrôleur :** F4MLV-2, TTGO. **Relais :** GENATX (F4MLV-15), Heltec
  V3.2, firmware d’essai du commit `9b9a5ff`.
- **Station :** BALEST (F4MLV-16), TTGO v2.1, table P2, `app0`, build P2 du
  commit `9b9a5ff`, SHA-256
  `5aba490599f202f95359f54baf44d012333a8d85c7d7b773f3a2db271ed877cd`.
- **Image finale :** build P2 du commit `4ee443a`, 1 846 496 octets, SHA-256
  `51796d2e67cad4841eb0bc5709daa29e1b35834df2de61584dbd92c458db6b8c`.
- **Correctif :** 125 772 octets, pour une zone de 229 376 octets.
- **Essai :** `TestBenchDeltaRelay` du moteur Graywolf.

| Essai | Résultat |
|---|---|
| Redémarrage du relais après 40 960 octets | Perte de liaison détectée, reprise à la page enregistrée sans intervention |
| Redémarrage de la station pendant la reconstruction | Redémarrage sur l’image en cours, `pending=0` |
| Nouvelle session avec le même correctif | Aucun bloc renvoyé, image reconstruite et vérifiée en 30 secondes |
| Confirmation retenue | Retour automatique à l’image initiale |
| Réactivation puis confirmation par radio | Image finale active, empreinte signée relue |

Le transfert a pris 401 secondes, perte de liaison et attente de reprise
comprises, sans bloc réparé.

L’essai porte sur un seul relais. Le relais exécute le firmware de la
branche ; un relais resté en OTA2.4 publiée n’est pas essayé. La QRP Labs
n’est pas essayée.
