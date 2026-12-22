# Fichiers de STMicroelectronics

Copiés de STM32CubeWB0 1.1.0. Ils ne sont **pas** sous la licence MIT du projet :

- `STM32_BLE/` : `STM32_BLE/LICENSE.txt` ;
- le reste : voir l'en-tête de chaque fichier et `Package_license.md`.

| Dossier | Origine |
|---|---|
| `STM32_BLE/` | `Middlewares/ST/STM32_BLE` |
| `commun/` | `Projects/Common/BLE` |
| `cible/` | exemple `BLE_Peripheral_Lite` pour NUCLEO-WB09KE |

## Ce qui a été modifié

| Fichier | Modification | Raison |
|---|---|---|
| `cible/app_conf.h` | 40 attributs GATT ; veille, traces, LED et boutons de l'exemple coupés | Notre service, et pas de veille pour l'instant |
| `commun/Modules/asm.h` | `.thumb_func` sur chaque fonction | GCC 14.3 refuse l'édition de liens sinon |
| `cible/bleplat_cntr.c` | `Init_Delay` initialisée à 0 | Éviter un avertissement |

Le projet se compile avec `-fno-strict-aliasing` : sans cette option, GCC peut supprimer l'en-tête que `nvm_db.c` écrit en flash.
