# 02 — Architecture système

| Version | Date | Statut |
|---|---|---|
| 0.1 | 16/12/2026 | Brouillon |

## 1. Vue d'ensemble

```mermaid
flowchart LR
    TEL["Smartphone / PC<br/>nRF Connect, ST BLE Toolbox<br/>ou page Web Bluetooth"]

    subgraph WB["NUCLEO-WB09KE"]
        GATT["Pile BLE ST<br/>service GATT"]
        BR["Pont GATT ⇄ trames"]
        L1["Liaison UART<br/>COBS + CRC-16"]
    end

    subgraph RA["FPB-RA4E2 — FreeRTOS"]
        L2["Liaison UART<br/>COBS + CRC-16"]
        SUP["Supervision<br/>machine à états, défauts"]
        CTL["Régulation 1 kHz<br/>rampe + PID"]
        SENS["Mesures<br/>courant, tension"]
    end

    DRV["Driver DRV8871"]
    MOT["Moteur DC 12 V"]
    ENC["Encodeur A/B"]
    INA["INA219"]

    TEL <-->|BLE| GATT
    GATT <--> BR
    BR <--> L1
    L1 <-->|"UART 115 200 bauds"| L2
    L2 <--> SUP
    SUP <--> CTL
    SENS --> SUP
    CTL -->|"PWM IN1 / IN2"| DRV
    DRV --> MOT
    MOT --- ENC
    ENC -->|"comptage de phase (GPT)"| CTL
    INA -->|I²C| SENS
```

## 2. Répartition des responsabilités

| Élément | Fait | Ne fait pas |
|---|---|---|
| **RA4E2** | Régulation, mesures, machine à états, détection de défauts, décision d'arrêt, stockage des paramètres | Aucune gestion radio |
| **WB09KE** | BLE (advertising, connexion, GATT, appairage), traduction GATT ⇄ trames UART, surveillance de la présence de la RA4E2 | **Aucune décision sur le moteur** : elle transmet, la RA4E2 décide |
| **Client BLE** | Envoi des commandes, affichage de la télémétrie | Aucune logique de sécurité (on ne fait pas confiance au client) |

## 3. Principes de conception

1. **Une seule autorité** : seule la RA4E2 commande le moteur (ES-01). Si la WB09KE plante, le moteur s'arrête proprement.
2. **Sûr par défaut** : l'absence d'information mène à l'arrêt. La WB09KE envoie un heartbeat toutes les 100 ms ; sans trame valide pendant 300 ms, la RA4E2 arrête le moteur en rampe.
3. **Logique séparée du matériel** : les modules de logique (PID, rampe, machine à états, défauts, protocole) n'appellent jamais FSP ni HAL. Ils sont donc compilables et testables sur PC (EL-03). Les pilotes sont de fines couches derrière des fonctions simples (`motor_set_pwm()`, `encoder_get_count()`…).
4. **Pas d'allocation dynamique** après l'initialisation. Les objets FreeRTOS sont créés statiquement (EL-06).
5. **Un seul propriétaire par donnée** : chaque donnée est écrite par une seule tâche. Les autres la lisent par copie ou reçoivent des messages par file.

## 4. Firmware RA4E2

### 4.1 Couches logicielles

```
┌──────────────────────────────────────────────────────────────┐
│ app/      supervision (machine à états), traitement des       │
│           commandes, télémétrie, console                      │
├──────────────────────────────────────────────────────────────┤
│ Logique pure — compilée et testée sur PC                      │
│   control/  rampe, PID avec anti-windup, estimation vitesse   │
│   safety/   détection des défauts                             │
│   common/   protocole : messages, COBS, CRC-16 (partagé WB)   │
├──────────────────────────────────────────────────────────────┤
│ bsp/      motor (GPT PWM), encoder (GPT comptage de phase),   │
│           ina219 (I²C), link_uart (SCI), wdt, nvm (data       │
│           flash), debug_pin                                   │
├──────────────────────────────────────────────────────────────┤
│ FSP (pilotes Renesas)              FreeRTOS                   │
└──────────────────────────────────────────────────────────────┘
```

### 4.2 Tâches FreeRTOS

| Tâche | Priorité | Déclenchement | Rôle |
|---|---|---|---|
| `control` | 5 (la plus haute) | Notification envoyée par l'interruption du timer GPT, toutes les 1 ms | Lire l'encodeur, estimer la vitesse, appliquer la rampe et le PID, écrire le PWM |
| `supervision` | 4 | Toutes les 10 ms | Machine à états, détection des défauts, surveillance de la liaison, watchdog |
| `sensors` | 3 | Toutes les 5 ms (200 Hz) | Lire l'INA219 (courant, tension) |
| `comm` | 2 | Octets reçus (stream buffer rempli par l'interruption UART) ou toutes les 100 ms | Décoder les trames, exécuter les commandes, envoyer les ACK et la télémétrie |
| `console` | 1 | Entrée sur la console | Commandes de debug, affichage |

Les tailles de pile seront mesurées avec `uxTaskGetStackHighWaterMark()` puis fixées avec une marge.

**Watchdog (ES-08)** : chaque tâche signale qu'elle est vivante (bit dans un event group). La tâche `supervision` ne rafraîchit le watchdog matériel que si **toutes** les tâches se sont signalées. Une tâche bloquée provoque donc un reset.

### 4.3 Échanges entre tâches

| Donnée | Producteur | Consommateurs | Mécanisme |
|---|---|---|---|
| Commandes (mode, consigne, PWM, paramètres) | `comm`, `console`, `supervision` | `control` | File (queue) de 4 éléments, lue sans attente au début de chaque cycle |
| État de la régulation (consigne appliquée, vitesse, PWM) | `control` | `supervision`, `comm`, `console` | Copie dans une section critique courte (< 5 µs) |
| Mesures (courant, tension, erreurs I²C) | `sensors` | `supervision`, `comm` | Copie dans une section critique courte |
| État système + défauts | `supervision` | toutes | Copie dans une section critique courte |

**Coupure d'urgence** : en cas de surintensité, `supervision` appelle directement `motor_emergency_off()`, sans passer par la file. Cette fonction est idempotente et utilisable depuis n'importe quelle tâche. Au cycle suivant, `control` voit l'état DÉFAUT et maintient le PWM à 0.

### 4.4 Cycle de régulation (toutes les 1 ms)

1. Mettre la broche de test à 1 (mesure de la période et du temps de calcul, EP-01 et EP-02).
2. Lire le compteur de l'encodeur et calculer l'écart avec le cycle précédent.
3. **Estimer la vitesse** sur une fenêtre glissante de 10 ms, puis appliquer un filtre passe-bas du 1er ordre.
   - À basse vitesse, il y a très peu d'impulsions par milliseconde : une mesure sur 1 ms serait trop grossière.
   - Formule : `vitesse (tr/min) = impulsions_sur_fenêtre × 60 000 / (CPR × fenêtre_ms)`, avec `CPR` = impulsions par tour de sortie après décodage ×4.
   - Si la résolution reste insuffisante à basse vitesse, on passera à une mesure de période (capture d'entrée).
4. Appliquer la rampe à la consigne demandée.
5. Calculer le PID : anti-windup par limitation de l'intégrale, sortie saturée à ±100 %.
6. Écrire le rapport cyclique et le sens sur le driver.
7. Publier l'état, puis remettre la broche de test à 0.

Objectif de temps de calcul : **moins de 100 µs par cycle**, mesuré à l'analyseur logique.

## 5. Machine à états

```mermaid
stateDiagram-v2
    [*] --> INIT
    INIT --> ARRET : initialisation OK
    INIT --> DEFAUT : échec d'initialisation
    ARRET --> MANUEL : SET_MODE(MANUEL)
    ARRET --> REGULATION : SET_MODE(REGULATION)
    MANUEL --> REGULATION : SET_MODE(REGULATION)
    REGULATION --> MANUEL : SET_MODE(MANUEL)
    MANUEL --> ARRET_RAMPE : arrêt demandé, liaison perdue ou client BLE déconnecté
    REGULATION --> ARRET_RAMPE : arrêt demandé, liaison perdue ou client BLE déconnecté
    ARRET_RAMPE --> ARRET : vitesse ≈ 0 ou délai de 3 s écoulé
    MANUEL --> DEFAUT : défaut
    REGULATION --> DEFAUT : défaut
    ARRET_RAMPE --> DEFAUT : défaut
    ARRET --> DEFAUT : défaut capteur
    DEFAUT --> ARRET : ACK_FAULT et cause disparue
```

| Code | État | Moteur |
|---|---|---|
| 0 | INIT | PWM à 0, driver en roue libre (IN1 = IN2 = 0) |
| 1 | ARRET | PWM à 0, roue libre |
| 2 | MANUEL | PWM imposé (boucle ouverte) |
| 3 | REGULATION | PID actif |
| 4 | ARRET_RAMPE | Consigne ramenée à 0 en boucle fermée, avec la rampe configurée |
| 5 | DEFAUT | PWM à 0, roue libre, défaut verrouillé |

**Règles**
- **Source de commande** : la source qui démarre le moteur est mémorisée (CONSOLE ou LIAISON). La surveillance de la liaison et du client BLE (ES-02, ES-03) ne s'applique que si la source est LIAISON. Ainsi, la console reste utilisable seule en V1.
- **MANUEL ⇄ REGULATION** : transfert sans à-coup (l'intégrale du PID est initialisée avec le PWM courant).
- **ARRET_RAMPE** : on sort quand |vitesse| < 2 % de `V_MAX`, ou au bout de 3 s (PWM alors forcé à 0).
- Une commande refusée dans l'état courant reçoit le code `REFUSE_ETAT` (voir [doc 03](03-protocole-uart.md#6-codes-de-statut)).

## 6. Défauts et événements

Champ `defauts` (8 bits) de la télémétrie :

| Bit | Nom | Détection | Réaction |
|---|---|---|---|
| 0 | `SURINTENSITE` | ES-04 | Coupure immédiate du PWM → DEFAUT |
| 1 | `BLOCAGE` | ES-05 | → DEFAUT |
| 2 | `CAPTEUR_COURANT` | ES-06 | → DEFAUT |
| 3 | `SOUS_TENSION` | Tension moteur < 9 V alors que le moteur doit tourner | → DEFAUT |
| 4 | `LIAISON_PERDUE` | ES-02 | → ARRET_RAMPE (événement, pas un défaut) |
| 5 | `CLIENT_BLE_PERDU` | ES-03 | → ARRET_RAMPE (événement) |
| 6 | `RESET_WATCHDOG` | ES-08, lu au démarrage | Information |
| 7 | — | Réservé | — |

- Les bits 0 à 3 sont des **défauts** : verrouillés jusqu'à `ACK_FAULT` (ES-07).
- Les bits 4 à 6 sont des **événements** : effacés au prochain démarrage du moteur ou par `ACK_FAULT`.

## 7. Firmware WB09KE

Pas de RTOS : une boucle principale événementielle, sur le modèle des exemples STM32CubeWB0.

| Module | Rôle |
|---|---|
| `ble_app` | GAP (advertising, connexion, appairage) et service GATT ([doc 04](04-service-ble.md)) |
| `bridge` | Écriture GATT → commande UART ; télémétrie UART → notification BLE ; mémorise les valeurs lisibles (paramètres, infos) |
| `link_uart` | Réception UART (interruption ou DMA), COBS/CRC (code `common/` partagé), ACK et réémission, heartbeat toutes les 100 ms, détection de l'absence de la RA4E2 |
| `power` | Mise en basse consommation entre deux événements |
| `wdt` | Watchdog matériel |

À chaque tour de boucle : traiter les événements de la pile BLE, puis ceux de la liaison, puis passer en basse consommation.

## 8. Exemple de flux : changer la consigne

```mermaid
sequenceDiagram
    participant T as Téléphone
    participant W as WB09KE
    participant R as RA4E2
    T->>W: Écriture « Consigne » = 150 tr/min
    W->>R: SET_SPEED(150), SEQ = 7
    R->>R: Vérifie les bornes et l'état
    R-->>W: ACK(SEQ = 7, OK)
    Note over R: Consigne prise en compte au cycle suivant (≤ 1 ms)
    loop Toutes les 100 ms
        R-->>W: TELEMETRY
        W-->>T: Notification « Télémétrie »
    end
```

- **V2** : la WB09KE répond tout de suite à l'écriture BLE. Un refus de la RA4E2 apparaît dans le champ `dernier_statut` de la télémétrie.
- **Option V3** : retarder la réponse BLE jusqu'à l'ACK de la RA4E2, pour renvoyer directement une erreur ATT au téléphone.

### Budget de latence (EP-05)

| Étape | Pire cas |
|---|---|
| Attente du prochain événement de connexion BLE | 50 ms (intervalle de connexion ≤ 50 ms) |
| Traitement WB09KE | < 1 ms |
| Envoi UART (≈ 10 octets à 115 200 bauds) | ≈ 1 ms |
| Traitement RA4E2 (tâche `comm`) | < 1 ms |
| Prise en compte par `control` | ≤ 1 ms |
| **Total** | **≈ 54 ms**, sous l'objectif de 100 ms |
