# Installation d’un correctif signé par LoRa, 25 décembre 2026

Étape 4 de la mise à jour différentielle : la station reconstruit l’image
dans son emplacement inactif, puis l’active comme une image complète.

- **Contrôleur :** F4MLV-2, TTGO, liaison directe.
- **Station :** GENATX (F4MLV-15), Heltec V3.2, firmware d’essai SHA-256
  `e0e86a3a6993460c860cd932a7d1abbee3f5c5ba71e4babf9f9993c126e23468`.
- **Correctif :** 144 353 octets, de cette image vers l’OTA2.4 publiée
  (1 781 616 octets, SHA-256
  `02a6b79c97a19854b97ea0be9cf0c81064bd5c545a01ad5189602797bc112fd5`).
- **Essai :** `TestBenchDeltaApply` du moteur Graywolf.

| Essai | Résultat |
|---|---|
| Un octet du correctif modifié | Reconstruction refusée, statut 4, aucune activation |
| Redémarrage forcé pendant la reconstruction | Redémarrage sur l’image en cours, `pending=0` |
| Nouvelle session avec le même correctif | Aucun bloc renvoyé, image reconstruite et vérifiée |
| Confirmation retenue | Retour automatique à l’image initiale |
| Réactivation puis confirmation par radio | Image finale active, empreinte signée relue |

La réception du correctif prend 150 secondes, la reconstruction et sa
vérification 25 secondes. La station répond aux demandes d’avancement
pendant la reconstruction.

L’essai ne couvre ni un relais, ni une TTGO, ni une carte QRP Labs.
