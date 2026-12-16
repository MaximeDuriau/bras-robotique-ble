# Contrôleur moteur connecté BLE

Régulation de vitesse d'un moteur à courant continu sur **Renesas RA4E2**, pilotée et supervisée en **Bluetooth Low Energy** via un **STM32WB09**.

> Projet portfolio — statut : **spécifications v0.1** (16/12/2026)

```mermaid
flowchart LR
    TEL["Smartphone / PC<br/>appli BLE ou page Web Bluetooth"]
    WB["NUCLEO-WB09KE<br/>passerelle BLE ⇄ UART"]
    RA["FPB-RA4E2<br/>régulation + sécurité<br/>FreeRTOS"]
    DRV["Driver DRV8871"]
    MOT["Moteur DC 12 V<br/>+ encodeur"]
    INA["INA219<br/>courant, tension"]

    TEL <-->|BLE| WB
    WB <-->|"UART 115 200"| RA
    RA -->|PWM| DRV
    DRV --> MOT
    MOT -->|"encodeur A/B"| RA
    INA -->|I²C| RA
```

## Ce que le projet démontre

- **C embarqué sans Arduino**, sur deux écosystèmes professionnels (Renesas FSP, STM32Cube)
- **Temps réel** : boucle de régulation PID à 1 kHz sous FreeRTOS, période et gigue mesurées
- **Protocole inter-microcontrôleurs** conçu de zéro : COBS, CRC-16, acquittements, heartbeat
- **Bluetooth Low Energy** : service GATT personnalisé, appairage sécurisé, basse consommation
- **Sûreté de fonctionnement** : machine à états, détection de défauts, watchdog, mise en sécurité
- **Qualité logicielle** : logique testée sur PC, intégration continue, analyse statique

## Documentation

| Document | Contenu |
|---|---|
| [01 — Cahier des charges](docs/01-cahier-des-charges.md) | Objectifs, exigences numérotées, scénario de démo, points ouverts |
| [02 — Architecture](docs/02-architecture.md) | Rôles des cartes, tâches FreeRTOS, machine à états, défauts |
| [03 — Protocole UART](docs/03-protocole-uart.md) | Format des trames, messages, codes d'erreur, vecteurs de test |
| [04 — Service BLE](docs/04-service-ble.md) | GAP, service GATT et UUID, sécurité, page Web Bluetooth |
| [05 — Matériel et câblage](docs/05-materiel-cablage.md) | Liste du matériel, puissance, signaux, calculs |
| [06 — Plan de développement](docs/06-plan-de-developpement.md) | Phases, tâches, critères de fin, livrables portfolio |
| [Fiche d'achats](docs/fiche-achats.md) | Quoi acheter, quoi vérifier, où acheter, contrôles à la réception |

## Arborescence prévue

```
controleur-moteur-ble/
├── docs/                   Spécifications, mesures, journal
├── firmware/
│   ├── common/             Code partagé (protocole, CRC, COBS) — testé sur PC
│   ├── ra4e2/              Projet e² studio + FSP + FreeRTOS
│   └── wb09ke/             Projet STM32CubeIDE + STM32CubeWB0
├── tests/                  Tests unitaires (Unity / Ceedling)
├── tools/
│   ├── web-dashboard/      Page Web Bluetooth de démonstration
│   └── plot/               Scripts Python de tracé des mesures
└── hardware/               Schéma de câblage, puis shield KiCad
```

## Avancement

- [x] Spécifications v0.1
- [ ] Phase 0 — Mise en place (outils, dépôt, blinky sur les deux cartes)
- [ ] Phase 1 — Régulation sur la RA4E2 → `v1.0`
- [ ] Phase 2 — Connexion BLE → `v2.0`
- [ ] Phase 3 — Robustesse → `v3.0`
- [ ] Phase 4 — Finitions portfolio
