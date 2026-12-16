# 03 — Protocole UART entre la WB09KE et la RA4E2

| Version | Date | Statut |
|---|---|---|
| 0.1 | 16/12/2026 | Brouillon |

Ce protocole est implémenté **une seule fois**, dans `firmware/common/`, et utilisé par les deux firmwares. Il est testé sur PC (EL-03, EL-04).

## 1. Couche physique

| Paramètre | Valeur |
|---|---|
| Liaison | UART, 3,3 V, masse commune |
| Débit | 115 200 bauds (921 600 possible, voir PO-5) |
| Format | 8 bits, sans parité, 1 bit de stop (8N1) |
| Contrôle de flux | Aucun |
| Côté RA4E2 | Un canal SCI en mode UART |
| Côté WB09KE | Un USART ou LPUART (l'autre sert de console via le ST-LINK, à confirmer dans le manuel de la Nucleo) |

## 2. Format d'une trame

### 2.1 Paquet brut (avant encodage)

| Champ | Taille | Description |
|---|---|---|
| `TYPE` | 1 octet | Type de message (§ 5) |
| `SEQ` | 1 octet | Numéro de séquence (§ 4) |
| `LEN` | 1 octet | Longueur du `PAYLOAD`, de 0 à 32 |
| `PAYLOAD` | `LEN` octets | Données du message |
| `CRC` | 2 octets | CRC-16 sur `TYPE`, `SEQ`, `LEN` et `PAYLOAD`, octet de poids faible en premier |

Taille du paquet brut : de 5 à 37 octets.

### 2.2 Encodage sur la ligne

```
trame = COBS(paquet brut) + 0x00
```

- **COBS** (*Consistent Overhead Byte Stuffing*) supprime tous les octets `0x00` du paquet, pour un surcoût d'un seul octet.
- L'octet `0x00` sert donc uniquement de **délimiteur de fin de trame**.
- Avantage : après une erreur ou un octet perdu, le récepteur se resynchronise dès le `0x00` suivant, sans ambiguïté.
- Taille maximale sur la ligne : 37 + 1 (COBS) + 1 (délimiteur) = **39 octets**.

### 2.3 CRC

| Paramètre | Valeur |
|---|---|
| Algorithme | CRC-16/CCITT-FALSE (aussi appelé CRC-16/IBM-3740) |
| Polynôme | `0x1021` |
| Valeur initiale | `0xFFFF` |
| Réflexion entrée / sortie | Non / Non |
| XOR final | `0x0000` |
| Valeur de contrôle (`"123456789"`) | `0x29B1` |

### 2.4 Conventions

- Tous les entiers sur plusieurs octets sont en **little-endian**.
- Les flottants `f32` sont au format IEEE 754 simple précision, little-endian.
- Types utilisés : `u8`, `u16`, `u32` (non signés), `i16` (signé), `f32`.
- En C, on **ne copie pas** une `struct` directement dans le buffer (alignement et padding non garantis). On utilise des fonctions de sérialisation explicites (`put_u16_le()`, `get_i16_le()`…).

### 2.5 Réception

1. Accumuler les octets jusqu'au `0x00`. Si le buffer dépasse 38 octets : tout jeter jusqu'au prochain `0x00` (compteur `debordements`).
2. Décoder le COBS. En cas d'échec : jeter (compteur `erreurs_cobs`).
3. Vérifier que la longueur décodée vaut `LEN + 5`, puis vérifier le CRC. En cas d'échec : jeter (compteur `erreurs_crc`).
4. Traiter le message.

Une trame invalide n'est **jamais** acquittée, car on ne peut pas faire confiance à son `SEQ`. L'émetteur la réémettra (§ 4).

## 3. Sens des échanges

| Sens | Types | Contenu |
|---|---|---|
| WB09KE → RA4E2 | `0x01` à `0x7F` | Heartbeat et commandes |
| RA4E2 → WB09KE | `0x80` à `0xFF` | Acquittements, télémétrie, réponses |

## 4. Séquence, acquittement, réémission

- **Une seule commande en cours à la fois** (stop-and-wait). Les commandes suivantes attendent dans une file de 4 éléments côté WB09KE.
- Chaque **nouvelle** commande prend le `SEQ` suivant (0 à 255, puis retour à 0).
- La RA4E2 répond par un `ACK` qui reprend le même `SEQ`.
- Sans `ACK` après **50 ms**, la WB09KE réémet la commande avec le **même** `SEQ`, au maximum 2 fois. Après 3 essais : abandon, compteur `timeouts` incrémenté.
- **Pas de double exécution** : si la RA4E2 reçoit une commande avec le même `SEQ` que la dernière exécutée, elle renvoie le même `ACK` sans la réexécuter. C'est le cas quand l'`ACK` d'origine a été perdu.
- Les messages non acquittés (`HEARTBEAT`, `TELEMETRY`, `INFO` spontané) utilisent un compteur `SEQ` séparé, qui sert seulement à compter les trames perdues.

## 5. Messages

### 5.1 WB09KE → RA4E2

| Type | Nom | Payload | Acquitté | Remarques |
|---|---|---|---|---|
| `0x01` | `HEARTBEAT` | `u8 flags` — bit 0 : client BLE connecté ; bit 1 : client appairé (V3) | Non | Toutes les 100 ms |
| `0x10` | `SET_MODE` | `u8 etat` — 1 = ARRET, 2 = MANUEL, 3 = REGULATION | Oui | Codes d'état de la [doc 02](02-architecture.md#5-machine-à-états) |
| `0x11` | `SET_SPEED` | `i16 consigne` (tr/min) | Oui | |
| `0x12` | `SET_PWM` | `i16 pwm` (0,1 %, de −1000 à +1000) | Oui | En MANUEL uniquement |
| `0x13` | `SET_PARAMS` | Structure `params` (§ 5.3) | Oui | |
| `0x14` | `ACK_FAULT` | — | Oui | |
| `0x15` | `SAVE_PARAMS` | — | Oui | V3, en ARRET uniquement |
| `0x16` | `GET_PARAMS` | — | Oui | Suivi d'un message `PARAMS` |
| `0x17` | `GET_INFO` | — | Oui | Suivi d'un message `INFO` |

### 5.2 RA4E2 → WB09KE

| Type | Nom | Payload | Quand |
|---|---|---|---|
| `0x80` | `ACK` | `u8 statut` (§ 6) ; `SEQ` = celui de la commande | Après chaque commande |
| `0x81` | `TELEMETRY` | Structure `telemetry` (§ 5.3) | Toutes les 100 ms |
| `0x82` | `PARAMS` | Structure `params` | Après `GET_PARAMS` (même `SEQ`) |
| `0x83` | `INFO` | Structure `info` | Au démarrage de la RA4E2, et après `GET_INFO` (même `SEQ`) |

### 5.3 Structures

**`telemetry`** — 20 octets (tient dans une seule notification BLE avec la taille de paquet par défaut)

| Offset | Type | Champ | Unité |
|---|---|---|---|
| 0 | `u32` | `horodatage` | ms depuis le démarrage de la RA4E2 |
| 4 | `i16` | `consigne_demandee` | tr/min |
| 6 | `i16` | `consigne_appliquee` | tr/min (après la rampe) |
| 8 | `i16` | `vitesse` | tr/min |
| 10 | `i16` | `pwm` | 0,1 % |
| 12 | `i16` | `courant` | mA (signé) |
| 14 | `u16` | `tension` | mV |
| 16 | `u8` | `etat` | Code d'état (doc 02 § 5) |
| 17 | `u8` | `defauts` | Champ de bits (doc 02 § 6) |
| 18 | `u8` | `dernier_statut` | Statut de la dernière commande (§ 6) |
| 19 | `u8` | `source` | 0 = aucune, 1 = console, 2 = liaison |

**`params`** — 14 octets

| Offset | Type | Champ | Unité |
|---|---|---|---|
| 0 | `f32` | `kp` | % de PWM par tr/min |
| 4 | `f32` | `ki` | % de PWM par (tr/min · s) |
| 8 | `f32` | `kd` | % de PWM · s par tr/min |
| 12 | `u16` | `rampe` | tr/min par seconde |

**`info`** — 8 octets

| Offset | Type | Champ | Remarques |
|---|---|---|---|
| 0 | `u8` | `version_majeure` | Firmware RA4E2 |
| 1 | `u8` | `version_mineure` | |
| 2 | `u8` | `version_correctif` | |
| 3 | `u8` | `cause_reset` | 0 = mise sous tension, 1 = watchdog, 2 = logiciel, 3 = broche reset, 255 = inconnue |
| 4 | `i16` | `v_max` | tr/min |
| 6 | `u16` | `cpr` | Impulsions par tour de sortie, après décodage ×4 |

### 5.4 Validation des commandes (ES-10)

| Commande | Accepte si | Sinon |
|---|---|---|
| `SET_MODE` | `etat` vaut 1, 2 ou 3 | `HORS_LIMITES` |
| | État courant ≠ INIT et ≠ DEFAUT | `REFUSE_ETAT` |
| | Pour 2 ou 3 : bit « client BLE connecté » du dernier `HEARTBEAT` à 1 | `REFUSE_ETAT` |
| `SET_SPEED` | \|consigne\| ≤ `V_MAX` | `HORS_LIMITES` |
| | État ≠ INIT (la valeur est mémorisée, et utilisée en REGULATION) | `REFUSE_ETAT` |
| `SET_PWM` | \|pwm\| ≤ 1000 | `HORS_LIMITES` |
| | État = MANUEL | `REFUSE_ETAT` |
| `SET_PARAMS` | `kp`, `ki`, `kd` finis (ni NaN ni infini), entre 0 et 1000 ; `rampe` ≥ 1 | `HORS_LIMITES` |
| `SAVE_PARAMS` | État = ARRET | `REFUSE_ETAT` |
| `ACK_FAULT` | Plus aucune cause de défaut présente (sans effet hors de DEFAUT) | `REFUSE_ETAT` |
| Toutes | `LEN` correspond au type | `LONGUEUR_INVALIDE` |

## 6. Codes de statut

| Code | Nom | Signification |
|---|---|---|
| `0x00` | `OK` | Commande exécutée |
| `0x01` | `TYPE_INCONNU` | Type de message non reconnu |
| `0x02` | `LONGUEUR_INVALIDE` | `LEN` ne correspond pas au type |
| `0x03` | `HORS_LIMITES` | Valeur hors des bornes autorisées |
| `0x04` | `REFUSE_ETAT` | Commande interdite dans l'état courant |
| `0x05` | `ERREUR_INTERNE` | Échec interne (ex. écriture en data flash) |

## 7. Surveillance de la liaison

| Côté | Règle | Conséquence |
|---|---|---|
| RA4E2 | Aucune trame valide pendant **300 ms** (le heartbeat arrive toutes les 100 ms) | Événement `LIAISON_PERDUE` ; si la source est LIAISON → ARRET_RAMPE (ES-02) |
| RA4E2 | Bit « client BLE connecté » à 0 alors que la source est LIAISON et que le moteur tourne | Événement `CLIENT_BLE_PERDU` → ARRET_RAMPE (ES-03) |
| WB09KE | Aucune `TELEMETRY` pendant **300 ms** | Caractéristique BLE « Statut passerelle » = contrôleur injoignable |
| WB09KE | Réception d'un `INFO` spontané | La RA4E2 a redémarré : « Statut passerelle » = contrôleur redémarré, puis relecture des paramètres |

**Compteurs de diagnostic** (des deux côtés, affichés sur la console) : `trames_ok`, `erreurs_crc`, `erreurs_cobs`, `debordements`, `reemissions`, `timeouts`, `trames_perdues`.

**Charge de la ligne** : une trame `TELEMETRY` fait 27 octets sur la ligne, soit environ 2,3 ms à 115 200 bauds. Envoyée toutes les 100 ms, elle occupe environ 2,3 % de la ligne.

## 8. Exemple complet

Commande `SET_SPEED` à 150 tr/min, avec `SEQ` = 7 :

| Étape | Octets (hexadécimal) |
|---|---|
| 150 en `i16` little-endian | `96 00` |
| Paquet sans CRC (`TYPE SEQ LEN PAYLOAD`) | `11 07 02 96 00` |
| CRC-16/CCITT-FALSE de ces 5 octets | `0x3207` → ajouté en `07 32` |
| Paquet brut | `11 07 02 96 00 07 32` |
| **Trame sur la ligne** (COBS + délimiteur) | `05 11 07 02 96 03 07 32 00` |

Le `0x00` du payload a été remplacé par le COBS : la seule valeur `0x00` de la trame est le délimiteur final.

Réponse attendue de la RA4E2 : `ACK` avec `SEQ` = 7 et `statut` = `0x00`.

## 9. Vecteurs de test

Ces valeurs serviront de cas de test unitaires dans `tests/` :

| Fonction | Entrée | Sortie attendue |
|---|---|---|
| CRC-16/CCITT-FALSE | ASCII `"123456789"` | `0x29B1` |
| CRC-16/CCITT-FALSE | `11 07 02 96 00` | `0x3207` |
| Encodage COBS | `11 22 00 33` | `03 11 22 02 33` |
| Encodage COBS | `11 07 02 96 00 07 32` | `05 11 07 02 96 03 07 32` |
| Trame complète | `SET_SPEED(150)`, `SEQ` = 7 | `05 11 07 02 96 03 07 32 00` |

À compléter pendant le développement : trame vide (`LEN` = 0), payload de 32 octets, payload contenant plus de 254 octets non nuls à la suite (cas limite du COBS, impossible ici mais à tester sur l'encodeur générique), CRC faux, `LEN` incohérent.
