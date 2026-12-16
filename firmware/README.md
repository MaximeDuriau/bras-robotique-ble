# firmware/

| Dossier | Contenu | Outils |
|---|---|---|
| `common/` | Code partagé par les deux cartes : protocole (messages, COBS, CRC-16). C11 pur, sans aucune dépendance matérielle, testé sur PC. | N'importe quel compilateur C |
| `ra4e2/` | Projet de la FPB-RA4E2 : régulation, mesures, sécurité, FreeRTOS. | e² studio + FSP |
| `wb09ke/` | Projet de la NUCLEO-WB09KE : passerelle BLE ⇄ UART. | STM32CubeIDE + STM32CubeWB0 |

## Créer les projets

- Crée chaque projet **directement** dans `ra4e2/` ou `wb09ke/` : à la création, décoche « Use default location » et choisis le dossier.
- Ajoute `common/` aux deux projets comme **dossier lié** (*linked folder*), plus un chemin d'include, avec un **chemin relatif** (`PROJECT_LOC/..`). On évite ainsi toute copie, et le projet compile sur n'importe quel PC.

## Règles de code (rappel de la doc 02 § 3 et de EL-06)

- C11, types à taille fixe (`uint8_t`, `int16_t`…).
- Aucune allocation dynamique après l'initialisation, pas de récursion.
- La logique (PID, machine à états, défauts, protocole) n'appelle jamais FSP ni HAL, pour rester testable sur PC.
- Sérialisation explicite des trames, sans copier une `struct` dans un buffer.
