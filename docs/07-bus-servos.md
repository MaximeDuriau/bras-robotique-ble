# 07 — Bus des servos Feetech STS3215

| Version | Date | Statut |
|---|---|---|
| 0.1 | 18/12/2026 | Brouillon — adresses et formats **à confirmer** sur la documentation Feetech et sur un vrai servo |

> **Sources** : les adresses de registres et le format des trames viennent de la table mémoire publiée par Waveshare, de la table utilisée par LeRobot et de pilotes communautaires (crate Rust `sts3215`). La documentation officielle Feetech n'a pas encore été consultée. **Chaque valeur sera vérifiée sur un servo réel** (phase 1) avant d'être figée dans le code.

## 1. Couche physique

| Paramètre | Valeur |
|---|---|
| Type | Bus série TTL **half-duplex** : une seule ligne de données partagée, en plus de V+ et de la masse |
| Câblage | Les servos sont chaînés (*daisy chain*) par des câbles 3 fils |
| Débit | **1 Mbit/s** par défaut (8N1). Réglable dans le registre `Baud_Rate` |
| Adressage | ID de 0 à 253 ; `0xFE` = diffusion (*broadcast*, aucun servo ne répond) |
| Côté RA4E2 | Un canal SCI en UART (TX et RX), relié à la carte d'adaptation |

### 1.1 Half-duplex : qui parle sur la ligne ?

La RA4E2 et les servos parlent **sur le même fil**, à tour de rôle. Il faut donc :

1. Émettre la trame (le TX de la RA4E2 pilote la ligne).
2. **Libérer la ligne** dès que le **dernier bit** est parti : interruption *transmit end* (`TEND`) du SCI, et **pas** *buffer vide* (`TXI`), qui arrive un octet trop tôt.
3. Écouter la réponse sur RX, avec un délai maximal.

Deux solutions matérielles (PO-6) :

| Solution | Principe | Remarques |
|---|---|---|
| Carte d'adaptation (Waveshare *Bus Servo Adapter (A)* ou celle du kit) | La carte gère la direction ; la RA4E2 voit un UART classique | Le plus simple. Vérifier les niveaux logiques (3,3 V) et si la RA4E2 reçoit l'**écho** de ses propres octets |
| Tampon 3 états fait maison (ex. 74LVC1G125) + une broche de direction | La RA4E2 commande la direction : émission, puis libération sur `TEND` | Plus formateur (gestion fine du timing), mais un composant de plus à câbler |

Dans les deux cas, le pilote doit savoir **ignorer l'écho** éventuel : s'il le reçoit, il relit d'abord les octets qu'il vient d'émettre, puis la réponse.

### 1.2 Débit du SCI (PO-5)

1 Mbit/s doit être obtenu avec une erreur inférieure à 2 % à partir de l'horloge du SCI. Le calculateur de débit de la configuration FSP donne l'erreur réelle. Si elle est trop grande : passer les servos à 500 kbit/s (registre `Baud_Rate`) et refaire le budget du § 6.

**Réglage retenu** : SCI9 avec modulation du débit, 996 908 bit/s calculés par FSP, soit 0,31 % d'erreur.

## 2. Instructions

| Code | Nom | Usage dans le projet |
|---|---|---|
| `0x01` | `PING` | Détection des servos au démarrage (EF-01) |
| `0x02` | `READ` | Lecture du diagnostic d'un servo |
| `0x03` | `WRITE` | Couple on/off, limite de couple, configuration |
| `0x04` | `REG_WRITE` | Écriture différée (non utilisée : remplacée par `SYNC_WRITE`) |
| `0x05` | `ACTION` | Déclenche les `REG_WRITE` (non utilisé) |
| `0x82` | `SYNC_READ` | Lecture des positions des 6 servos en une requête (support à confirmer sur STS3215) |
| `0x83` | `SYNC_WRITE` | Écriture des 6 consignes en une seule trame, sans réponse |

## 3. Format des trames

**Instruction** (RA4E2 → servo) :

```
FF FF  ID  LEN  INSTR  PARAM_1 … PARAM_N  CHK
LEN = N + 2
CHK = ~(ID + LEN + INSTR + PARAM_1 + … + PARAM_N) & 0xFF
```

**Réponse** (servo → RA4E2) :

```
FF FF  ID  LEN  ERREUR  PARAM_1 … PARAM_N  CHK
```

- Les valeurs sur 2 octets sont en **little-endian** (octet de poids faible à l'adresse la plus basse).
- Certaines grandeurs signées (vitesse, charge, décalage) utilisent un **bit de signe** (bit 15) et non le complément à deux : à confirmer registre par registre.
- L'octet `ERREUR` est un champ de bits (tension, capteur d'angle, température, courant, surcharge…) : signification exacte à relever dans la doc Feetech. Toute valeur non nulle lève le défaut `ERREUR_SERVO`.

**`SYNC_WRITE`** (une trame, aucune réponse) :

```
FF FF  FE  LEN  83  ADRESSE  L  ID_1 D_1[L]  ID_2 D_2[L] …  CHK
LEN = (L + 1) × nombre_de_servos + 4
```

**`SYNC_READ`** : la requête donne l'adresse, la longueur et la liste des ID ; chaque servo répond à son tour, dans l'ordre de la liste, avec une trame de réponse normale.

## 4. Registres utilisés

| Adresse | Nom | Taille | Zone | Usage |
|---|---|---|---|---|
| 5 | `ID` | 1 | EEPROM | Configuration initiale |
| 6 | `Baud_Rate` | 1 | EEPROM | Laissé à 1 Mbit/s si PO-5 le permet |
| 7 | `Return_Delay_Time` | 1 | EEPROM | Mis à 0 pour des réponses immédiates |
| 9 | `Min_Position_Limit` | 2 | EEPROM | Butée matérielle (2ᵉ barrière derrière les butées logicielles) |
| 11 | `Max_Position_Limit` | 2 | EEPROM | Idem |
| 13 | `Max_Temperature_Limit` | 1 | EEPROM | Protection interne du servo |
| 31 | `Homing_Offset` | 2 | EEPROM | Décalage du zéro (calibrage) |
| 33 | `Operating_Mode` | 1 | EEPROM | 0 = position |
| 40 | `Torque_Enable` | 1 | RAM | 1 = couple actif, 0 = relâché |
| 41 | `Acceleration` | 1 | RAM | **0** : pas de rampe interne, c'est la RA4E2 qui fait la trajectoire |
| 42 | `Goal_Position` | 2 | RAM | Consigne, écrite à chaque cycle par `SYNC_WRITE` |
| 44 | `Goal_Time` | 2 | RAM | 0 : non utilisé (adresse et rôle à confirmer) |
| 46 | `Goal_Velocity` | 2 | RAM | 0 = vitesse max (la trajectoire est imposée par la RA4E2) |
| 48 | `Torque_Limit` | 2 | RAM | Réduit en DÉFAUT (30 %) et pour la pince |
| 55 | `Lock` | 1 | RAM | 0 pour autoriser l'écriture en EEPROM, puis 1 |
| 56 | `Present_Position` | 2 | RAM | Lue à chaque cycle (0 à 4095 = 360°, soit 0,088° par pas) |
| 58 | `Present_Velocity` | 2 | RAM | Diagnostic |
| 60 | `Present_Load` | 2 | RAM | Charge, pour la détection de surcharge |
| 62 | `Present_Voltage` | 1 | RAM | En 0,1 V |
| 63 | `Present_Temperature` | 1 | RAM | En °C |
| 66 | `Moving` | 1 | RAM | Diagnostic |
| 69 | `Present_Current` | 2 | RAM | Courant (unité à confirmer) |

Le diagnostic tournant lit d'un coup les adresses 60 à 70 (11 octets) d'un servo.

## 5. Configuration des servos

### 5.1 Une seule fois, sur PC (outil `tools/servo-setup/`)

*Étapes 1 et 2 écrites, essayées avec un faux servo ([mode d'emploi](../tools/servo-setup/README.md)). Étapes 3 et 4 à écrire au montage du bras.*

Script Python (pyserial) utilisé avec la carte d'adaptation branchée en USB, **un servo à la fois** :

1. Attribuer l'ID (1 à 6, de la base vers la pince). Tous les servos neufs ont le même ID : il ne faut en brancher qu'un.
2. Régler `Return_Delay_Time` à 0.
3. Après montage : placer le bras dans la **pose de référence** (gabarit, [doc 08 § 5](08-cinematique-trajectoires.md#5-calibrage)), puis enregistrer les décalages pour que cette pose corresponde à la position 2048 de chaque servo.
4. Écrire les butées matérielles `Min/Max_Position_Limit`, un peu plus larges que les butées logicielles.

Chaque écriture en EEPROM se fait entre `Lock = 0` et `Lock = 1`. L'EEPROM s'use : elle n'est **jamais** écrite par le firmware en fonctionnement normal.

### 5.2 À chaque démarrage (firmware RA4E2)

1. `Torque_Enable` = 0 et `Acceleration` = 0 partout : on démarre **relâché**, même si les servos ont gardé leur couple pendant un redémarrage de la carte.
2. Recherche de l'écho (§ 1.1), puis de nouveau l'étape 1.
3. `PING` des ID 1 à 6 → `servos_detectes`. Un servo attendu qui ne répond pas donne `SERVO_MUET`.
4. Lecture des positions.

Au passage en MAINTIEN (ES-08), chaque servo reçoit **une seule trame acquittée** avec `Torque_Enable` = 1, `Acceleration` = 0 et `Goal_Position` = position mesurée. Une consigne envoyée à part par `SYNC_WRITE`, sans acquittement, pourrait se perdre : le servo sauterait vers une vieille consigne.

### 5.3 Conversions

| Grandeur | Formule |
|---|---|
| Angle articulaire (0,1°) → pas | `pas = 2048 + sens × angle × 4096 / 3600` |
| Pas → angle (0,1°) | `angle = sens × (pas − 2048) × 3600 / 4096` |
| Pince (0,1 %) → pas | Interpolation entre `pas_fermee` et `pas_ouverte`, relevés au calibrage |

`sens` vaut +1 ou −1 selon le montage du servo, pour que tous les angles suivent la convention de la doc 08.

Mise en œuvre : `servo/servo_conv.c`.
- 4096 / 3600 se simplifie en 256 / 225 : calcul en entiers 32 bits, sans flottant, arrondi au plus proche et symétrique autour de 0.
- **Résolution** : 0,1° vaut 1,14 pas. Un angle donné en 0,1° est donc toujours retrouvé exactement après un aller-retour. Dans l'autre sens, une position lue peut revenir à 1 pas près.
- **Course** : de −180,0° (0 pas) à +179,9° (4095 pas) en sens direct. Un angle qui donnerait une position hors de 0..4095 est **refusé**, jamais tronqué (+180,0° donnerait 4096).
- **Pince** : l'ouverture mesurée est bornée à 0..1000, pour qu'un servo un peu au-delà d'une extrémité ne donne pas une valeur absurde. Les deux extrémités peuvent être dans n'importe quel ordre (pince montée dans un sens ou dans l'autre).

## 6. Budget temporel

À 1 Mbit/s en 8N1, un octet dure **10 µs**.

| Échange | Octets | Durée estimée |
|---|---|---|
| `SYNC_WRITE` des 6 servos : position, durée, vitesse et limite de couple | 62 | 0,62 ms |
| `SYNC_READ` des 6 positions : requête | 14 | 0,14 ms |
| `SYNC_READ` : 6 réponses de 8 octets | 48 | 0,48 ms |
| Retournements de la ligne et délais de réponse (6 × ~20 µs, à mesurer) | — | ~0,12 ms |
| `READ` du diagnostic d'un servo (11 octets) | 8 + 17 | 0,25 ms |
| **Total par cycle** | | **≈ 1,6 ms** (objectif EP-03 : < 3 ms, à mesurer) |

## 7. Pilote logiciel

| Module | Rôle | Testé sur PC |
|---|---|---|
| `servo/feetech_frame.c` | Construction des trames d'instruction, analyse et vérification des réponses (en-tête, ID, longueur, checksum) | Oui |
| `servo/servo_bus.c` | Transactions : `ping`, `read`, `write`, `sync_read`, `sync_write`, avec délai maximal et compteurs d'erreurs | Oui, avec un **faux bus** qui rejoue des réponses enregistrées |
| `taches/bras_servos.c` | Un cycle du bras : positions, consignes, couple, diagnostic tournant | Oui, avec **six faux servos** qui comprennent les trames (`tests/fakes/fake_servos.c`) |
| `app/bus_sci.c` | SCI9 par interruptions, fin d'émission sur `TEND`, réception avec délai maximal, réveil de la tâche | Non (matériel) : essai `bus boucle` sur la carte |

**Gestion des erreurs** : checksum faux, ID inattendu ou délai dépassé → compteur par servo. Trois échecs consécutifs sur un même servo → défaut `SERVO_MUET`.

### 7.1 Choix faits dans `servo_bus`

- **Accès au matériel par trois fonctions** (`servo_bus_io_t`) : émettre (rend la main après `TEND`), recevoir N octets avec un délai maximal, vider la réception. `app/bus_sci.c` les fournit ; les tests utilisent un faux bus (`tests/fakes/fake_bus.c`) qui rejoue des réponses écrites à l'avance.
- **Avant chaque émission**, la réception est vidée : un octet parasite ne peut pas être pris pour le début d'une réponse.
- **Écho** (option `echo`) : les octets émis sont relus et comparés. Un écho absent ou différent (collision) donne `SERVO_BUS_ERR_ECHO`.
- **Lecture d'une réponse en deux temps** : l'en-tête `FF FF ID LEN` (4 octets), puis exactement `LEN` octets. Si la somme de contrôle est fausse, la trame a quand même été lue en entier : on reste calé sur la suivante. Si l'en-tête ou la longueur sont faux, on ne sait plus où commence la trame suivante : tout est jeté.
- **Classement des échecs** : rien reçu → délai dépassé ; réponse commencée mais fausse → trame invalide. Les deux comptent pour `SERVO_MUET`. Une réponse valide remet le compteur à zéro, **même avec un octet d'erreur non nul** : le servo répond, c'est un `ERREUR_SERVO`, pas un `SERVO_MUET`.
- **`SYNC_READ`** : si un servo se tait, la réponse du suivant est quand même acceptée et le servo sauté est compté en échec.
- **Servos absents** (pas dans `present_mask`) : jamais visés par les instructions `SYNC`, jamais déclarés muets.
- Le compteur d'échecs consécutifs sature à 255 ; l'acquittement le remet à zéro, l'historique (`timeouts`, `frame_errors`) est gardé.

### 7.2 Choix faits dans `bras_servos` et `bus_sci`

- **Faux bras ou vrais servos** : un seul fichier, `app/choix_bras.h`. Tant que `BRAS_CALIBRE` vaut 0, les servos sont lus mais « maintien » est refusé.
- **Le bus hors du verrou** : la tâche `commande` lit les positions, prend le verrou pour calculer, le rend, puis écrit. Les autres tâches n'attendent donc jamais le bus.
- **Couple coupé réécrit à chaque cycle**, car `SYNC_WRITE` n'est pas acquitté. Les consignes et les limites le sont aussi.
- **Servo muet** : son couple est considéré comme perdu et sa consigne devient sa propre position. S'il revient, il ne saute pas ; il faut repasser par RELACHE puis MAINTIEN. Limite connue : un servo qui redémarre en moins de 3 échecs n'est pas vu.
- **Délai d'une réponse : 1 ms**. Six servos muets coûtent environ 7 ms par cycle, donc la période de 10 ms tient encore.
- **Attente** : la tâche dort et l'interruption la réveille. Seule la fin d'un délai, plus courte qu'un tick, est attendue sur place.
- **Interruptions plutôt que DTC** : 16 octets de tampon matériel, soit une interruption tous les 8 octets environ en réception. À revoir si la charge du processeur gêne.
- **Tension** : la plus basse des servos qui répondent, recoupée avec celle de l'ADC ([doc 02 § 6](02-architecture.md#6-défauts)).

## 8. Vecteurs de test

Calculés à la main avec la formule du § 3, **à vérifier sur un servo réel** (analyseur logique) :

| Commande | Trame |
|---|---|
| `PING` ID 1 | `FF FF 01 02 01 FB` |
| `READ` ID 1, position (adresse `0x38`, 2 octets) | `FF FF 01 04 02 38 02 BE` |
| `WRITE` ID 1, couple actif (adresse `0x28` = 1) | `FF FF 01 04 03 28 01 CE` |
| `WRITE` ID 1, consigne 2048 (adresse `0x2A`) | `FF FF 01 05 03 2A 00 08 C4` |
| `SYNC_WRITE` consignes : ID 1 → 2048, ID 2 → 1024 | `FF FF FE 0A 83 2A 02 01 00 08 02 00 04 39` |

Les deux premières trames apparaissent telles quelles dans la documentation Waveshare, ce qui valide la formule du checksum.
