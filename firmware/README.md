# firmware/

| Dossier | Contenu | Outils |
|---|---|---|
| `common/` | Code partagé par les deux cartes : protocole (couche trame, messages, COBS, CRC-16, tampons série). C11 pur, sans aucune dépendance matérielle, testé sur PC. | N'importe quel compilateur C |
| `ra4e2/` | Projet de la FPB-RA4E2 : bus servos, trajectoires, cinématique, sécurité, FreeRTOS. `ra4e2/servo/` contient déjà les trames Feetech (`feetech_frame`), les transactions avec les servos (`servo_bus`), les conversions angle ⇄ pas (`servo_conv`) et la table des registres du STS3215 ; `ra4e2/safety/` la détection des défauts (`defauts`) et la machine à états (`machine_etat`) ; `ra4e2/robot/` les trajectoires articulaires synchronisées et l'arrêt contrôlé (`trajectoire`), les butées logicielles (`butees`), la cinématique directe et inverse (`cinematique`) la ligne droite cartésienne (`ligne`), le pilotage manuel (`jog`), l'enregistrement et le rejeu des séquences (`sequence`) et l'acceptation et l'exécution des commandes de mouvement (`planification`) ; `ra4e2/taches/` la logique du cycle de commande de 10 ms (`commande`), qui fait avancer mouvement, jog ou rejeu et décide consignes et couple, et celle du cycle de supervision de 20 ms (`supervision`) : défauts, machine à états, liaison muette, watchdog ; `ra4e2/liaison/` le traitement des commandes reçues de la WB09KE (`dispatcher`) et la télémétrie qui lui est envoyée (`telemetrie`). Tout est testé sur PC. | e² studio + FSP |
| `wb09ke/` | Projet de la NUCLEO-WB09KE : passerelle BLE ⇄ UART. Liaison série et Bluetooth essayés sur la carte ([README](wb09ke/README.md)). | STM32CubeIDE + STM32CubeWB0 |

## Créer les projets

- **RA4E2 : c'est fait.** Le projet e² studio est dans `ra4e2/` : voir [comment l'importer et le lancer](ra4e2/README.md). 
- **WB09KE : c'est fait aussi**, dans `wb09ke/`. Les règles ci-dessous ont été suivies.

- Crée chaque projet **directement** dans `ra4e2/` ou `wb09ke/` : à la création, décoche « Use default location » et choisis le dossier.
- Ajoute `common/` aux deux projets comme **dossier lié** (*linked folder*), plus un chemin d'include, avec un **chemin relatif** (`PROJECT_LOC/..`). On évite ainsi toute copie, et le projet compile sur n'importe quel PC.

## Compiler sans les IDE

GitHub compile les deux firmwares à chaque push, avec [`CMakeLists.txt`](CMakeLists.txt). Sur PC, depuis la racine du dépôt :

```
cmake -S firmware -B build/firmware -G "MinGW Makefiles" -DARM_GCC_BIN="C:/Program Files/Arm GNU Toolchain arm-none-eabi/15.3 rel1/bin"
cmake --build build/firmware -j4
```

- C'est une vérification : pour programmer les cartes, garder e² studio et STM32CubeIDE.
- Un nouveau fichier `.c` dans un dossier existant est pris tout seul. Un nouveau dossier ou une option changée dans un IDE est à reporter dans `CMakeLists.txt`.

## Règles de code (rappel de la doc 02 § 3 et de EL-06)

- C11, types à taille fixe (`uint8_t`, `int16_t`…).
- Aucune allocation dynamique après l'initialisation, pas de récursion.
- La logique (trames servos, trajectoires, cinématique, machine à états, défauts, protocole) n'appelle jamais FSP ni HAL, pour rester testable sur PC.
- Sérialisation explicite des trames, sans copier une `struct` dans un buffer.
