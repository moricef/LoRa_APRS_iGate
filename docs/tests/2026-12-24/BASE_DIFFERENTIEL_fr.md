# Base signée d’un différentiel, 24 décembre 2026

L’essai vérifie que Graywolf compare la base inscrite dans un manifeste
signé de différentiel avec l’image que la station cible exécute.

## Montage

Graywolf `67a1e588` (`feature/rxt-telemetry`), service OTA appelé
directement, sans passer par l’interface web. F4MLV-2 est le contrôleur,
GENATX relaie vers BALEST (TTGO v2.1). Profil 433,775 MHz, SF12,
BW 125 kHz, CR 4/5. Préparation seule : aucun bloc de firmware envoyé.

Image candidate : `4.0.2RXT-OTA2.4`, SHA-256
`44d3d5b2ccefb3e800a8c537ba7e8fac8ab21f40abf9d30b00b3dea368ea1ee6`.
BALEST exécute `4.0.2RXT-OTA2.3`, SHA-256
`8c1cc05f907f044f5228343a0e4124a13d2fe2dc1635a31345c78295f2501b76`.

## Résultats

| Base signée | Résultat |
|---|---|
| `44d3d5b2…`, différente de l’image en cours | Préparation refusée : `delta base mismatch` |
| `8c1cc05f…`, identique à l’image en cours | `delta_base_verified` 84 s après l’ouverture du port |

Lors du second essai, GENATX et BALEST ont annoncé
`OTA NORMAL ARMED=0 PROFILE=0` après la libération des sessions, puis
le contrôleur a quitté le mode pont. Durée totale : 232 s, avec une
commande répétée vers GENATX.

## Portée

Le premier essai a été fait avec un programme provisoire, le second avec
[`delta_base_bench`](../../../tools/lora_ota/delta_base_bench/main.go).
Le code OTA essayé est identique à celui du commit `70f687d7` de
`feature/dec406`, la version de Graywolf utilisée.
Ils ne portent ni sur le transfert ni sur l’application d’un différentiel.
