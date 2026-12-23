# Bras robotique connecté BLE

[![Tests](https://github.com/MaximeDuriau/bras-robotique-ble/actions/workflows/tests.yml/badge.svg?branch=main)](https://github.com/MaximeDuriau/bras-robotique-ble/actions/workflows/tests.yml)

Contrôleur d'un bras robotique **SO-ARM101** à 6 servos série **Feetech STS3215**, écrit en C sur **Renesas RA4E2** (FreeRTOS), piloté et supervisé en **Bluetooth Low Energy** via un **STM32WB09**.

> Projet portfolio — statut : **spécifications v0.2** (18/12/2026)

```mermaid
flowchart LR
    TEL["Smartphone / PC<br/>appli BLE ou page Web Bluetooth 3D"]
    WB["NUCLEO-WB09KE<br/>passerelle BLE ⇄ UART"]
    RA["FPB-RA4E2<br/>trajectoires, cinématique, sécurité<br/>FreeRTOS"]
    ADP["Carte d'adaptation<br/>half-duplex"]
    ARM["Bras SO-ARM101<br/>6 × STS3215"]
    AU["Arrêt d'urgence"]

    TEL <-->|BLE| WB
    WB <-->|"UART 115 200"| RA
    RA <-->|"UART 1 Mbit/s"| ADP
    ADP <-->|"bus série"| ARM
    AU -.->|"coupe l'alim"| ARM
```

## Ce que le projet démontre

- **C embarqué sans Arduino**, sur deux écosystèmes professionnels (Renesas FSP, STM32Cube)
- **Pilote de bus série half-duplex** écrit de zéro (protocole Feetech à 1 Mbit/s), vérifié à l'analyseur logique
- **Temps réel** : cycle de commande à 100 Hz sous FreeRTOS, période, gigue et occupation du bus mesurées
- **Robotique** : cinématique directe et inverse analytique, trajectoires synchronisées sans à-coup, ligne droite cartésienne, apprentissage et rejeu
- **Protocole inter-microcontrôleurs** conçu de zéro : COBS, CRC-16, acquittements, heartbeat
- **Bluetooth Low Energy** : service GATT personnalisé, pilotage à homme mort, appairage sécurisé, page web 3D
- **Sûreté de fonctionnement** : machine à états, détection de collision, arrêt contrôlé qui tient la position, arrêt d'urgence matériel, watchdog
- **Qualité logicielle** : logique testée sur PC (Unity), intégration continue, analyse statique

## Documentation

| Document | Contenu |
|---|---|
| [01 — Cahier des charges](docs/01-cahier-des-charges.md) | Objectifs, exigences numérotées, scénario de démo, points ouverts |
| [02 — Architecture](docs/02-architecture.md) | Rôles des cartes, tâches FreeRTOS, cycle de commande, machine à états, défauts |
| [03 — Protocole UART](docs/03-protocole-uart.md) | Liaison WB09KE ⇄ RA4E2 : trames, messages, codes d'erreur, vecteurs de test |
| [04 — Service BLE](docs/04-service-ble.md) | GAP, service GATT et UUID, sécurité, page Web Bluetooth |
| [05 — Matériel et câblage](docs/05-materiel-cablage.md) | Liste du matériel, alimentation, arrêt d'urgence, signaux, calculs |
| [06 — Plan de développement](docs/06-plan-de-developpement.md) | Phases, tâches, critères de fin, livrables portfolio |
| [07 — Bus des servos](docs/07-bus-servos.md) | Protocole Feetech, half-duplex, registres, budget temporel |
| [08 — Cinématique et trajectoires](docs/08-cinematique-trajectoires.md) | Modèle du bras, cinématique directe et inverse, profils, calibrage |
| [Fiche d'achats](docs/fiche-achats.md) | Quoi acheter, quoi vérifier, où acheter, contrôles à la réception |

## Arborescence

```
bras-robotique-ble/
├── .github/workflows/      Tests, couverture et analyse statique à chaque push
├── docs/                   Spécifications, mesures, journal
├── firmware/
│   ├── common/             Code partagé (CRC-16, COBS, messages) — testé sur PC
│   ├── ra4e2/              Projet e² studio + FSP + FreeRTOS
│   └── wb09ke/             Projet STM32CubeIDE + STM32CubeWB0
├── tests/                  Tests unitaires sur PC (Unity + CMake)
├── tools/
│   ├── servo-setup/        Script Python : ID et calibrage des servos
│   ├── web-dashboard/      Interface de pilotage (interface.cmd)
│   └── plot/               Scripts Python de tracé des mesures
└── hardware/               Schéma de câblage, puis shield KiCad
```

## Tests

```
cmake -S tests -B tests/build -G "MinGW Makefiles"
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
```

## Avancement

- [x] Spécifications v0.2 (bras robotique)
- [x] CRC-16 et COBS, 25 tests unitaires, couverture 100 %
- [ ] Phase 0 — Mise en place (outils, blinky sur les deux cartes, montage du bras)
- [ ] Phase 1 — Bus servos et mouvements articulaires → `v1.0`
- [ ] Phase 2 — Cinématique et séquences → `v2.0`
- [ ] Phase 3 — Connexion BLE → `v3.0`
- [ ] Phase 4 — Robustesse et finitions → `v4.0`

## Licence

[MIT](LICENSE). Unity (tests) est distribué sous sa propre licence MIT, dans [`tests/vendor/unity/`](tests/vendor/unity/). La pile Bluetooth de ST garde la licence de ST, pas MIT : [`firmware/wb09ke/st/`](firmware/wb09ke/st/README.md).
