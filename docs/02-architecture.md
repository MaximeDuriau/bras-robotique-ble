# 02 — Architecture système

| Version | Date | Statut |
|---|---|---|
| 0.2 | 18/12/2026 | Brouillon — bras robotique |

## 1. Vue d'ensemble

```mermaid
flowchart LR
    TEL["Smartphone / PC<br/>nRF Connect<br/>ou page Web Bluetooth 3D"]

    subgraph WB["NUCLEO-WB09KE"]
        GATT["Pile BLE ST<br/>service GATT"]
        BR["Pont GATT ⇄ trames"]
        L1["Liaison UART<br/>COBS + CRC-16"]
    end

    subgraph RA["FPB-RA4E2 — FreeRTOS"]
        L2["Liaison UART<br/>COBS + CRC-16"]
        SUP["Supervision<br/>machine à états, défauts"]
        PLAN["Planification<br/>cinématique, séquences"]
        CMD["Cycle de commande 100 Hz<br/>trajectoire + bus servos"]
        SENS["Mesures<br/>tension bus, arrêt d'urgence"]
    end

    ADP["Carte d'adaptation<br/>half-duplex"]
    SRV["6 × STS3215<br/>bras SO-ARM101"]
    AU["Arrêt d'urgence<br/>(coupe l'alim servos)"]

    TEL <-->|BLE| GATT
    GATT <--> BR
    BR <--> L1
    L1 <-->|"UART 115 200 bauds"| L2
    L2 <--> SUP
    SUP <--> PLAN
    PLAN --> CMD
    SUP <--> CMD
    SENS --> SUP
    CMD <-->|"UART 1 Mbit/s"| ADP
    ADP <-->|"bus série half-duplex"| SRV
    AU -.->|"alimentation"| SRV
    AU -.->|"détection"| SENS
```

## 2. Répartition des responsabilités

| Élément | Fait | Ne fait pas |
|---|---|---|
| **RA4E2** | Pilote du bus servos, trajectoires, cinématique, séquences, machine à états, détection de défauts, décision d'arrêt, stockage des paramètres | Aucune gestion radio |
| **WB09KE** | BLE (advertising, connexion, GATT, appairage), traduction GATT ⇄ trames UART, surveillance de la présence de la RA4E2 | **Aucune décision sur le bras** : elle transmet, la RA4E2 décide |
| **Servos STS3215** | Asservissement de position interne (leur propre PID), mesures (position, charge, tension, température), protections internes | Aucune coordination entre eux : c'est la RA4E2 qui synchronise |
| **Client BLE** | Envoi des commandes, affichage | Aucune logique de sécurité (on ne fait pas confiance au client) |

## 3. Principes de conception

1. **Une seule autorité** : seule la RA4E2 commande les servos (ES-01).
2. **Sûr par défaut, mais sans faire tomber le bras** : l'absence d'information mène à l'arrêt **en tenant la position**. Le couple n'est jamais coupé automatiquement, sauf par l'arrêt d'urgence matériel (ES-10).
3. **La RA4E2 calcule la trajectoire, les servos la suivent** : toutes les 10 ms, la RA4E2 envoie à chaque servo la position du point suivant de la trajectoire. Les rampes internes des servos sont désactivées (accélération = 0) pour que le mouvement soit entièrement maîtrisé par la RA4E2 ([doc 07 § 5](07-bus-servos.md#5-configuration-des-servos)).
4. **Logique séparée du matériel** : trames servos, trajectoires, cinématique, machine à états, défauts et protocole n'appellent jamais FSP. Ils sont compilables et testables sur PC (EL-03). Le pilote du bus est une fine couche (`bus_transfer(tx, rx)`) que les tests remplacent par un faux bus.
5. **Pas d'allocation dynamique** après l'initialisation. Les objets FreeRTOS sont créés statiquement (EL-06).
6. **Un seul propriétaire par donnée** : chaque donnée est écrite par une seule tâche. Les autres la lisent par copie ou reçoivent des messages par file.

## 4. Logiciel de la RA4E2

### 4.1 Couches

```
app/        Tâches FreeRTOS, console, configuration
robot/      Trajectoires, cinématique, séquences, butées           (testé sur PC)
safety/     Machine à états, détection des défauts                  (testé sur PC)
servo/      Trames Feetech, table des registres, conversions        (testé sur PC)
common/     CRC-16, COBS, messages de la liaison WB09KE             (testé sur PC)
demo/       Faux bras et scénario, à la place des servos et du téléphone  (testé sur PC)
app/        Tâches FreeRTOS et pilotes : bus servos (SCI 1 Mbit/s), liaison UART, watchdog, RTT
```

### 4.2 Tâches FreeRTOS

| Tâche | Priorité | Déclenchement | Rôle |
|---|---|---|---|
| `commande` | 6 (la plus haute) | Toutes les 10 ms, réveillée par une interruption GPT | Lit les 6 positions, contrôle l'écart de suivi, calcule le point suivant de la trajectoire, écrit les 6 consignes, lit le diagnostic d'un servo (à tour de rôle) |
| `supervision` | 5 | Toutes les 20 ms | Machine à états, défauts, rafraîchissement du watchdog |
| `liaison` | 4 | Octets UART reçus, et toutes les 50 ms | Trames de la WB09KE, ACK, télémétrie |
| `planification` | 3 | Nouvelle commande de mouvement | Validation (butées, atteignabilité), cinématique inverse de la cible, préparation de la trajectoire |
| `mesures` | 3 | Toutes les 20 ms | Tension de l'alimentation servos (ADC), donc détection de l'arrêt d'urgence |
| ~~`stockage`~~ | – | Demande de sauvegarde | Pas de tâche : la tâche qui a reçu la commande écrit en data flash, hors du verrou (« Sauvegarde » plus bas) |
| `console` | 1 | Caractères reçus | Commandes de test, affichage |

### 4.3 Cycle de commande (10 ms)

```
t = 0       interruption GPT → réveil de `commande`, broche DBG_CYCLE à 1
            SYNC_READ des positions (6 servos)                    ≈ 0,7 ms
            contrôle de l'écart de suivi et des réponses manquantes
            point suivant de la trajectoire (+ cinématique inverse si mouvement cartésien)
            SYNC_WRITE des 6 consignes                            ≈ 0,3 ms
            READ du diagnostic d'un servo (charge, tension, température)  ≈ 0,2 ms
            broche DBG_CYCLE à 0
t ≈ 1,5 ms  fin ; le reste du cycle est libre pour les autres tâches
```

Chaque servo voit donc son diagnostic relu toutes les 60 ms (EF-02). Les durées sont estimées ([doc 07 § 6](07-bus-servos.md#6-budget-temporel)) et seront mesurées (EP-03).

### 4.4 Échanges entre tâches

| De | Vers | Contenu | Mécanisme |
|---|---|---|---|
| `liaison`, `console` | `supervision` | Commandes (mode, mouvement, jog, séquence…) | File de messages |
| `supervision` | `planification` | Commande de mouvement à valider | File |
| `planification` | `commande` | Trajectoire prête (paramètres, pas de tableau de points) | Double tampon + notification |

**Acceptation d'un mouvement** (`robot/planification.c`). Une commande de mouvement (MOVE_JOINTS, MOVE_POSE, HOME) est vérifiée dans cet ordre :
1. ses valeurs seules : butées, `type` → `HORS_LIMITES` ;
2. l'état : la règle de la machine à états est appliquée sur une **copie** → `REFUSE_ETAT` ;
3. la faisabilité depuis la position actuelle : durée, atteinte, trajet complet → `HORS_LIMITES` ou `HORS_ATTEINTE`.

La machine passe en MOUVEMENT seulement quand les trois étapes réussissent, et en même temps que la trajectoire est installée.

Une version antérieure de ce tableau faisait accepter le mouvement par la supervision **avant** de vérifier l'atteinte. Un refus aurait alors laissé la machine en MOUVEMENT sans trajectoire. Par conséquent :
- **Données partagées** : les deux tâches partagent la machine à états et le mouvement. La mise en œuvre sur cible devra protéger ces données ensemble, par exemple en faisant valider la commande par une seule tâche, sous un même verrou.
- **Exécution** : à chaque cycle, `commande` fait avancer le mouvement. Il ralentit tant que l'état est ARRET_CONTROLE. Quand il est fini, l'appelant signale `me_arret_atteint`.

**Cycle de commande** (`taches/commande.c`, logique testée sur PC ; la tâche FreeRTOS fera la lecture et l'écriture sur le bus autour) :
- **MOUVEMENT, MANUEL, ARRET_CONTROLE** : un seul mouvement avance, dans cet ordre de priorité : rejeu de séquence, puis `MOVE_*` ou `HOME`, puis jog. Quand il est fini, `me_arret_atteint` ramène en MAINTIEN, ou en DEFAUT si un défaut attendait l'arrêt. Sans mouvement actif, le bras est déjà arrêté : la machine n'est jamais bloquée en MOUVEMENT.
- **Autres états** : plus aucun mouvement ne reste actif. Un mouvement interrompu par un défaut ne peut donc pas repartir.
- **Couple coupé** (INIT, RELACHE, arrêt d'urgence) : la consigne suit la mesure, pour que rien ne saute quand le couple revient.
- **Entrée en DEFAUT à arrêt immédiat** (§ 6) : consigne = position mesurée. La pince garde sa consigne, pour ne pas lâcher un objet tenu. Un défaut à arrêt contrôlé garde la position où le bras s'est arrêté.
- **Couple** : 30 % en DEFAUT après une collision ou une surcharge, sinon 100 % ; la pince est limitée à `couple_max_pince`.
- **Écart de suivi** : la mesure est comparée à la consigne écrite au cycle précédent, celle que les servos essayaient d'atteindre.

**Cycle de supervision** (`taches/supervision.c`, 20 ms, logique testée sur PC) :
1. **Détection des défauts** (§ 6) à partir des écarts de la tâche commande, du dernier diagnostic de chaque servo et de la tension lue par l'ADC. La température est la plus haute des 6 servos, pince comprise ; la charge ne compte que pour les articulations 1 à 5.
2. **Machine à états** : défauts présents, homme mort.
3. **Liaison muette depuis 300 ms** : ce contrôle est fait ici, et non dans la tâche liaison, pour marcher même si cette tâche est bloquée.
4. **Watchdog** (ES-09) : rafraîchi seulement quand `commande`, `liaison` et `mesures` ont toutes signalé « je suis vivante » depuis le dernier rafraîchissement. Au rythme normal (10, 50 et 20 ms), c'est au moins toutes les 60 ms. Une tâche bloquée empêche le rafraîchissement, et le watchdog matériel redémarre la carte. Son délai est de 168 ms (16 384 × 512 périodes de PCLKB à 50 MHz), nettement plus que 60 ms. Il compte aussi quand la sonde de débogage est branchée (`app/watchdog`). Au démarrage, la cause du reset est lue, effacée, puis placée dans `INFO` (`safety/cause_reset`).

**Mise en œuvre FreeRTOS** (`app/app.c`, provisoire, sans servos ni WB09KE) :
- **Tâches** : `commande` (priorité 4), `supervision` (3), `liaison` (2), `mesures` (1). FSP propose 5 niveaux par défaut, l'ordre du tableau § 4.2 est gardé. `planification` n'est pas une tâche : la commande est validée par le dispatcher, sous le verrou.
- **Un seul mutex** protège tout l'état partagé, avec héritage de priorité. L'attente du verrou par `commande` est mesurée (`verrou_max_us`) : 3 µs dans la démonstration, mais la tâche liaison garde le verrou jusqu'à 2,5 ms ([mesures](mesures/2026-12-21_EP-01-EP-05_ra4e2-sans-servos.md)). D'où la règle suivante.
- **Calcul hors verrou** : `MOVE_JOINTS`, `MOVE_POSE` et `HOME` sont traités en trois temps par la tâche `liaison`. `disp_photographier` copie l'état, la consigne et les limites (sous verrou) ; `disp_calculer` prépare le mouvement sur cette copie (sans verrou) ; `disp_installer` le démarre (sous verrou). À l'installation, l'état **réel** est revérifié, et un trajet périmé (consigne ou limites changées entre-temps) est refusé : `REFUSE_ETAT`. Un défaut survenu pendant le calcul empêche donc toujours le départ. La durée où la liaison garde le verrou est mesurée (`liaison_verrou_max_us` : 34 µs au plus), et la démonstration est calée sur le pire cas : le calcul tombe sur le réveil de `commande`.
- **Faux bras et scénario** (`demo/`) : ils tiennent la place du bus servos et du téléphone, et passent par les vraies fonctions (`disp_traiter`, `cmd_cycle`, `sup_cycle`).
- **Liaison série** (`common/serie`, `app/liaison_uart`) : SCI0 avec le pilote `r_sci_uart` de FSP. Deux tampons de 256 octets séparent la tâche des interruptions. `liaison` se réveille à chaque fin de trame, et au moins toutes les 50 ms pour la télémétrie.
  - Tant que la WB09KE n'a rien envoyé, un battement simulé remplace le sien. Dès sa première trame valide, il s'arrête : une vraie perte de liaison est alors détectée.
  - Pendant `demo on`, les commandes de la WB09KE sont ignorées, sans ACK. La télémétrie continue.
  - Les messages de type ≥ `0x80` reçus (nos propres messages, revenus par la ligne) sont comptés et ignorés. Y répondre créerait des ACK sans fin.
- **Réveil de `commande`** (`app/cadence`) : interruption du timer GPT0 toutes les 10 ms, de priorité 4, au-dessus des UART (5). Les autres tâches gardent le tick de FreeRTOS.
  - Le GPT est décalé d'un demi-tick : les autres tâches, réveillées par le tick, ont en général rendu le verrou quand `commande` part. Les deux viennent de la même horloge, le décalage ne bouge donc pas.
  - Un cycle en retard est **sauté**, pas rattrapé, et compté (`cycles_sautes`). Le bras n'accélère jamais pour compenser.
  - L'interruption du bus des servos réveille la même tâche. Un cycle ne commence donc que si le compteur de l'interruption du GPT a avancé, jamais sur une simple notification.
  - Si le GPT s'arrête, `commande` ne se signale plus et le watchdog redémarre la carte.
  - `stats` donne le retard entre l'interruption et la tâche, lu sur le compteur du GPT.
- **Sauvegarde** (EF-14 : `taches/stockage`, testé sur PC ; `app/flash_donnees`, pilote `r_flash_hp` de FSP) :
  - Cinq fiches indépendantes : les paramètres et chacune des 4 séquences. En sauvegarder une ne touche pas aux autres.
  - Chaque fiche a **deux copies**, avec un numéro d'écriture, une version de format et un CRC-16. On écrit toujours sur la plus ancienne, puis on relit pour vérifier. Une coupure pendant l'écriture laisse donc la sauvegarde précédente intacte.
  - Les 4 Ko sont découpés en 64 blocs de 64 octets : 2 pour les paramètres, 7 par copie de séquence, soit 58 utilisés.
  - Mêmes trois temps qu'un mouvement : `disp_photographier` copie ce qu'il faut écrire, `sto_executer` écrit **hors du verrou**, `disp_installer` répond. L'`ACK` donne donc le vrai résultat de l'écriture.
  - L'écriture se fait bloc par bloc, avec une pause d'un tick au plus entre deux opérations. `commande` et `supervision`, plus prioritaires, ne sont pas retardées. La tâche `liaison` donne un signe de vie à chaque pause, sinon le watchdog redémarrerait la carte.
  - Au démarrage, chaque valeur est revérifiée : bornes des paramètres, butées de chaque point. Une fiche hors limites est ignorée en entier.
- **Console** (`taches/console`, `app/rtt`) : du texte par la sonde J-Link (SEGGER RTT). Les commandes passent par `disp_preparer`, `disp_calculer` et `disp_executer` avec la source CONSOLE : mêmes contrôles que pour le téléphone, mais elles ne touchent ni la surveillance de la liaison ni l'anti-doublon. Un jog est renouvelé par la carte pendant 5 s au plus. Si le terminal se ferme, un mouvement déjà lancé se termine, et un rejeu en boucle continue : c'est un outil de mise au point, l'arrêt d'urgence reste la vraie sécurité. La tâche n'est pas surveillée par le watchdog.

- **Ligne droite abandonnée** : `mvt_interrompu` signale une ligne droite abandonnée en route (singularité). Le bras revient en MAINTIEN, sans défaut.
| `commande` | `supervision` | Positions, écarts, diagnostics, défauts détectés | Copie protégée + groupe d'événements |
| `supervision` | `liaison` | État, défauts, télémétrie | Copie protégée |
| Toutes | `supervision` | « Je suis vivante » pour le watchdog | Groupe d'événements |

## 5. Machine à états

```mermaid
stateDiagram-v2
    [*] --> INIT
    INIT --> RELACHE : 6 servos détectés
    INIT --> DEFAUT : servo manquant ou alim absente
    RELACHE --> MAINTIEN : SET_MODE maintien (consigne = position mesurée, puis couple activé)
    MAINTIEN --> RELACHE : SET_MODE relâché
    MAINTIEN --> MOUVEMENT : MOVE_*, HOME, rejeu de séquence
    MOUVEMENT --> MAINTIEN : trajectoire terminée
    MAINTIEN --> MANUEL : JOG
    MOUVEMENT --> ARRET_CONTROLE : STOP, perte liaison ou client BLE, surchauffe ou sous-tension
    MANUEL --> ARRET_CONTROLE : STOP, perte liaison ou client BLE, 200 ms sans JOG
    ARRET_CONTROLE --> MAINTIEN : vitesse nulle
    RELACHE --> DEFAUT : défaut
    MAINTIEN --> DEFAUT : défaut
    MOUVEMENT --> DEFAUT : défaut
    MANUEL --> DEFAUT : défaut
    ARRET_CONTROLE --> DEFAUT : défaut
    DEFAUT --> MAINTIEN : ACK_FAULT, cause disparue, couple présent
    DEFAUT --> RELACHE : ACK_FAULT, cause disparue, couple absent (après arrêt d'urgence)
```

| Code | État | Couple | Description |
|---|---|---|---|
| 0 | `INIT` | Coupé | Démarrage : détection des servos, lecture des paramètres |
| 1 | `RELACHE` | **Coupé** | Le bras se manipule à la main. Les positions restent lues (apprentissage possible) |
| 2 | `MAINTIEN` | Actif | Immobile, tient sa position |
| 3 | `MOUVEMENT` | Actif | Exécute une trajectoire (articulaire, cartésienne, HOME, séquence) |
| 4 | `MANUEL` | Actif | Pilotage manuel (jog) à homme mort |
| 5 | `ARRET_CONTROLE` | Actif | Décélération jusqu'à l'arrêt, puis MAINTIEN |
| 6 | `DEFAUT` | Actif si possible | Immobile, position tenue avec couple limité ; attend un acquittement |

> **Attention, RELÂCHÉ** : passer de MAINTIEN à RELÂCHÉ fait tomber le bras s'il n'est pas tenu. La page web demande une confirmation, et il est conseillé de faire HOME (position de repos, bras replié) avant.

**Source de commande** : la machine à états retient qui a lancé le mouvement en cours (CONSOLE ou LIAISON). Seule une perte de la source active déclenche un arrêt (ES-02, ES-03).

Mise en œuvre : `safety/machine_etat.c`. Elle décide de l'état et des commandes permises ; l'appelant compare l'état avant et après pour agir sur les servos. Règles précisées en l'écrivant :
- **Homme mort** : sans JOG pendant 200 ms, le bras décélère (ARRET_CONTROLE), puis passe en MAINTIEN. Il ne s'arrête jamais net.
- **Jog d'une autre source** : en MANUEL, un JOG venant de l'autre source est refusé (`REFUSE_ETAT`) et ne prolonge pas l'homme mort.
- **Défaut à arrêt contrôlé** (surchauffe, sous-tension) pendant un mouvement : décélération d'abord, puis DEFAUT à l'arrêt, même si la cause a disparu entre-temps. À l'arrêt, ou si un défaut à arrêt immédiat survient, on passe en DEFAUT tout de suite.
- **Couple en DEFAUT** : il reste tel qu'il était. Un défaut en RELACHE n'active pas le couple : le bras n'est jamais mis sous couple automatiquement. Seul l'arrêt d'urgence le coupe, puisque les servos redémarrent sans couple.
- **ACK_FAULT hors de DEFAUT** : il efface les événements mémorisés (pertes de liaison, reset watchdog), mais pas les causes d'un arrêt contrôlé en cours.

## 6. Défauts

Les défauts sont un champ de bits `u16`, transmis dans la télémétrie.

| Bit | Nom | Détection | Réaction |
|---|---|---|---|
| 0 | `COLLISION` | Écart de suivi > `seuil_ecart` pendant 100 ms sur une articulation | Arrêt immédiat : consigne = position mesurée, couple limité à 30 % → DEFAUT |
| 1 | `SURCHARGE` | Charge > `seuil_charge` pendant 200 ms | Idem |
| 2 | `SURCHAUFFE` | Température > `seuil_temperature` | Arrêt contrôlé → DEFAUT |
| 3 | `SOUS_TENSION` | Tension servo < 6,0 V (minimum de la fiche des servos) | Arrêt contrôlé → DEFAUT |
| 4 | `SERVO_MUET` | 3 absences de réponse consécutives d'un même servo | Arrêt immédiat → DEFAUT |
| 5 | `ERREUR_SERVO` | Octet d'erreur non nul dans une réponse ([doc 07 § 3](07-bus-servos.md#3-format-des-trames)) | Arrêt immédiat → DEFAUT |
| 6 | `ARRET_URGENCE` | Tension de l'alimentation servos absente (ADC) | DEFAUT (le couple est déjà coupé matériellement) |
| 7 | `LIAISON_PERDUE` | Aucune trame valide de la WB09KE pendant 300 ms | **Événement** : arrêt contrôlé si la source est LIAISON (pas de DEFAUT) |
| 8 | `CLIENT_BLE_PERDU` | Bit « client connecté » à 0 dans le heartbeat | **Événement** : idem |
| 9 | `RESET_WATCHDOG` | Cause du dernier reset = watchdog | Signalé au démarrage, effacé par ACK_FAULT |
| 10 | `SURINTENSITE` | Courant total > `I_MAX` (option INA226, V4) | Arrêt immédiat → DEFAUT |

Les seuils sont dans la structure `params` ([doc 03 § 5.3](03-protocole-uart.md#53-structures)).

Mise en œuvre : `safety/defauts.c`. La détection renvoie les causes **présentes** ; la machine à états les mémorise jusqu'à l'acquittement. Précisions :
- **La pince est exclue** de COLLISION et SURCHARGE : serrer un objet crée un écart et une charge, c'est voulu (EF-05). Elle compte pour la température, SERVO_MUET et ERREUR_SERVO.
- **Écart et charge** ne sont surveillés que couple actif : bras relâché, on le guide à la main. Le chronomètre repart de zéro quand le couple revient.
- **Hystérésis** : la surchauffe retombe 5 °C sous le seuil, la sous-tension 200 mV au-dessus de 6,0 V. Sans elle, une valeur qui oscille autour du seuil ferait clignoter le défaut.
- **Tension sous 2,2 V** : c'est ARRET_URGENCE, et non SOUS_TENSION.
- **Mesure de la tension** (`safety/tension.c`) : médiane des 3 dernières lectures, une toutes les 20 ms. Une valeur aberrante isolée est ignorée ; une vraie coupure est vue à la 2e lecture. Trois échecs de suite de l'ADC valent une tension absente.
- **Recoupement avec les servos** : ARRET_URGENCE coupe le couple, donc un simple fil débranché sur A0 ferait tomber le bras. Un servo qui répond est forcément alimenté : tant qu'il y en a un, une tension « absente » devient SOUS_TENSION, c'est-à-dire un arrêt contrôlé qui tient la position. La tension retenue est la plus basse entre l'ADC et les servos qui répondent.
- **À l'appui sur l'arrêt d'urgence**, le condensateur de 1000 µF se vide en un certain temps. SOUS_TENSION et SERVO_MUET peuvent donc apparaître avant ARRET_URGENCE. Durée à mesurer sur le banc.
- **Sans seuils configurés**, ils valent tous 0 : tout est en défaut (sûr par défaut).
- SURINTENSITE (V4, INA226) a sa réaction prévue, mais n'est pas encore détectée.

## 7. Logiciel de la WB09KE

| Module | Rôle |
|---|---|
| `ble_app` | Advertising, connexion, service GATT ([doc 04](04-service-ble.md)) |
| `bridge` | Écriture GATT → commande UART ; trame UART → notification ou valeur mémorisée |
| `link_uart` | Trames COBS + CRC, ACK et réémission, file de 4 commandes, heartbeat |
| `app/sommeil` | Arrêt du processeur entre deux événements (EC-02), part du temps éveillée |
| `app/watchdog` | Watchdog d'environ 1 s, rafraîchi à chaque tour de boucle, et cause du dernier redémarrage (ES-09) |

**Basse consommation** : mode « Sleep », où seul le processeur s'arrête. La radio, les ports série et l'horloge de 1 ms continuent, donc un réveil au moins toutes les 1 ms. Le mode DEEPSTOP consommerait bien moins, mais il coupe le port série : la RA4E2 envoie sa télémétrie sans arrêt et arrête le bras après 300 ms sans signe de vie (ES-02). À revoir seulement si la WB09KE passe sur batterie.

## 8. Exemple de séquence : mouvement cartésien depuis le téléphone

```mermaid
sequenceDiagram
    participant T as Téléphone
    participant W as WB09KE
    participant R as RA4E2
    participant S as Servos
    T->>W: Write « Mouvement cartésien » (14 octets)
    W->>R: MOVE_POSE (SEQ = n)
    R->>R: validation + cinématique inverse de la cible
    R-->>W: ACK (SEQ = n, OK ou HORS_ATTEINTE)
    loop toutes les 10 ms
        R->>S: SYNC_READ positions
        S-->>R: 6 réponses
        R->>R: point suivant (interpolation linéaire + IK)
        R->>S: SYNC_WRITE consignes
    end
    R-->>W: TELEMETRY_JOINTS (20 Hz)
    W-->>T: Notify
```

## 9. Budget de latence (commande BLE → début du mouvement)

| Étape | Pire cas |
|---|---|
| Intervalle de connexion BLE | 50 ms |
| Traitement WB09KE + trame UART (≈ 3 ms à 115 200 bauds) | 5 ms |
| Réception, validation, cinématique inverse (RA4E2) | 2 ms |
| Attente du prochain cycle de commande | 10 ms |
| **Total** | **≈ 67 ms** (objectif EP-06 : 150 ms) |
