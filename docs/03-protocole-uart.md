# 03 — Protocole UART entre la WB09KE et la RA4E2

| Version | Date | Statut |
|---|---|---|
| 0.2 | 18/12/2026 | Brouillon — messages du bras robotique (couches 1 à 4 inchangées) |
| 0.1 | 16/12/2026 | Messages du moteur DC |

Ce protocole est implémenté **une seule fois**, dans `firmware/common/`, et utilisé par les deux firmwares. Il est testé sur PC (EL-03, EL-04).

> À ne pas confondre avec le **bus des servos** (RA4E2 ⇄ STS3215), qui suit le protocole Feetech : voir la [doc 07](07-bus-servos.md).

## 1. Couche physique

| Paramètre | Valeur |
|---|---|
| Liaison | UART, 3,3 V, masse commune |
| Débit | 115 200 bauds (921 600 possible si besoin) |
| Format | 8 bits, sans parité, 1 bit de stop (8N1) |
| Contrôle de flux | Aucun |
| Côté RA4E2 | SCI0, broches D0 et D1 |
| Côté WB09KE | LPUART1, broches D15 (TX) et D14 (RX). USART1 sert à l'affichage sur PC, par le ST-LINK |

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

Implémentation : [`firmware/common/crc16.c`](../firmware/common/crc16.c). COBS : [`firmware/common/cobs.c`](../firmware/common/cobs.c).

### 2.4 Conventions

- Tous les entiers sur plusieurs octets sont en **little-endian**.
- Types utilisés : `u8`, `u16` (non signés), `i16` (signé). Pas de flottants sur la liaison : les grandeurs sont en unités entières (0,1°, mm, mV…).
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
- Chaque **nouvelle** commande prend le `SEQ` suivant (1 à 255, puis retour à 1). Le `SEQ` 0 n'est jamais utilisé : un `INFO` de `SEQ` 0 est donc toujours celui du démarrage de la RA4E2.
- **Synchronisation** : la première commande après chaque (re)connexion est un `GET_INFO`. Sans cela, après un redémarrage de la WB09KE seule, un `STOP` pourrait porter le `SEQ` de la dernière commande exécutée. La RA4E2 répondrait `OK` sans s'arrêter.
- La RA4E2 répond par un `ACK` qui reprend le même `SEQ`.
- Sans `ACK` après **50 ms**, la WB09KE réémet la commande avec le **même** `SEQ`, au maximum 2 fois. Après 3 essais : abandon, compteur `timeouts` incrémenté.
- **Pas de double exécution** : si la RA4E2 reçoit une commande avec le même `SEQ` que la dernière exécutée, elle renvoie le même `ACK` sans la réexécuter. C'est le cas quand l'`ACK` d'origine a été perdu.
- Les messages non acquittés (`HEARTBEAT`, `JOG`, télémétrie, `INFO` spontané) utilisent un compteur `SEQ` séparé, qui sert seulement à compter les trames perdues.

> **Pourquoi `JOG` n'est pas acquitté** : il est envoyé en continu (toutes les 50 à 100 ms) tant que l'utilisateur appuie. Une trame perdue est remplacée par la suivante, et l'homme mort de 200 ms (ES-04) arrête le bras si plus rien n'arrive. L'acquitter encombrerait la file pour rien.

## 5. Messages

### 5.1 WB09KE → RA4E2

| Type | Nom | Payload | Acquitté | Remarques |
|---|---|---|---|---|
| `0x01` | `HEARTBEAT` | `u8 flags` — bit 0 : client BLE connecté ; bit 1 : client appairé (V4) | Non | Toutes les 100 ms |
| `0x10` | `SET_MODE` | `u8 mode` — 1 = RELACHE, 2 = MAINTIEN | Oui | Codes d'état de la [doc 02](02-architecture.md#5-machine-à-états) |
| `0x11` | `SET_GRIPPER` | `i16 ouverture` (0,1 %, 0 = fermée, 1000 = ouverte) | Oui | Couple limité par `couple_max_pince` |
| `0x12` | `MOVE_JOINTS` | Structure `cible_articulaire` (§ 5.3) | Oui | Mouvement articulaire synchronisé |
| `0x13` | `MOVE_POSE` | Structure `cible_pose` (§ 5.3) | Oui | Mouvement vers une pose |
| `0x14` | `JOG` | `u8 repere`, `u8 axe`, `i16 vitesse` (§ 5.3) | **Non** | Homme mort : à renvoyer toutes les ≤ 100 ms |
| `0x15` | `STOP` | — | Oui | Arrêt contrôlé |
| `0x16` | `HOME` | — | Oui | Retour à la position de repos |
| `0x17` | `ACK_FAULT` | — | Oui | |
| `0x18` | `SEQUENCE` | `u8 action`, `u8 numero` (0 à 3) | Oui | Voir § 5.3 |
| `0x19` | `SET_PARAMS` | Structure `params` | Oui | |
| `0x1A` | `SAVE_PARAMS` | — | Oui | V4 |
| `0x1B` | `GET_PARAMS` | — | Oui | Suivi d'un message `PARAMS` |
| `0x1C` | `GET_INFO` | — | Oui | Suivi d'un message `INFO` |

### 5.2 RA4E2 → WB09KE

| Type | Nom | Payload | Quand |
|---|---|---|---|
| `0x80` | `ACK` | `u8 statut` (§ 6) ; `SEQ` = celui de la commande | Après chaque commande acquittée |
| `0x81` | `TELEMETRY_JOINTS` | Structure `telemetrie_articulaire` | Toutes les 50 ms (20 Hz) |
| `0x82` | `TELEMETRY_POSE` | Structure `telemetrie_pose` | Toutes les 200 ms (5 Hz) |
| `0x83` | `PARAMS` | Structure `params` | Après `GET_PARAMS` (même `SEQ`) |
| `0x84` | `INFO` | Structure `info` | Au démarrage de la RA4E2, et après `GET_INFO` (même `SEQ`) |

### 5.3 Structures

Les articulations sont numérotées de 1 (base) à 5 (rotation du poignet) ; la pince est le servo 6 ([doc 08 § 1](08-cinematique-trajectoires.md#1-modèle-du-bras)).

**`cible_articulaire`** — 12 octets

| Offset | Type | Champ | Unité |
|---|---|---|---|
| 0 | `i16[5]` | `angles` (articulations 1 à 5) | 0,1° |
| 10 | `u16` | `duree` | ms ; 0 = la plus courte possible avec `v_max_articulaire` et `a_max_articulaire` |

**`cible_pose`** — 13 octets

| Offset | Type | Champ | Unité |
|---|---|---|---|
| 0 | `i16` | `x` | mm |
| 2 | `i16` | `y` | mm |
| 4 | `i16` | `z` | mm |
| 6 | `i16` | `tangage` | 0,1° (inclinaison de l'outil par rapport à l'horizontale) |
| 8 | `i16` | `roulis` | 0,1° (rotation de l'outil sur son axe) |
| 10 | `u16` | `duree` | ms ; 0 = la plus courte possible |
| 12 | `u8` | `type` | 0 = trajet articulaire jusqu'à la pose, 1 = **ligne droite** |

**`JOG`** — 4 octets

| Offset | Type | Champ | Valeurs |
|---|---|---|---|
| 0 | `u8` | `repere` | 0 = articulaire, 1 = cartésien |
| 1 | `u8` | `axe` | Articulaire : 1 à 5 ; cartésien : 0 = x, 1 = y, 2 = z, 3 = tangage, 4 = roulis |
| 2 | `i16` | `vitesse` | Articulaire : 0,1°/s ; cartésien : mm/s pour x, y, z et 0,1°/s pour les angles |

**`SEQUENCE`** — actions

| `action` | Effet |
|---|---|
| 1 | Vider la séquence `numero` |
| 2 | Ajouter la position actuelle (5 angles + pince) comme point suivant |
| 3 | Rejouer la séquence une fois |
| 4 | Rejouer en boucle (jusqu'à `STOP`) |
| 5 | Sauvegarder la séquence `numero` en data flash. Vide, elle se sauvegarde aussi : elle le restera au démarrage |

**`telemetrie_articulaire`** — 20 octets (une seule notification BLE avec la taille de paquet par défaut)

| Offset | Type | Champ | Unité |
|---|---|---|---|
| 0 | `u16` | `horodatage` | ms depuis le démarrage, modulo 65 536 |
| 2 | `i16[5]` | `angles` mesurés (articulations 1 à 5) | 0,1° |
| 12 | `i16` | `pince` mesurée | 0,1 % d'ouverture |
| 14 | `u8` | `etat` | Code d'état (doc 02 § 5) |
| 15 | `u16` | `defauts` | Champ de bits (doc 02 § 6) |
| 17 | `u8` | `dernier_statut` | Statut de la dernière commande (§ 6) |
| 18 | `u8` | `point_courant` | Point de séquence en cours d'exécution, 255 = aucun |
| 19 | `u8` | `source` | 0 = aucune, 1 = console, 2 = liaison |

**`telemetrie_pose`** — 20 octets

| Offset | Type | Champ | Unité |
|---|---|---|---|
| 0 | `u16` | `horodatage` | ms, modulo 65 536 |
| 2 | `i16` | `x` | mm (cinématique directe des angles mesurés) |
| 4 | `i16` | `y` | mm |
| 6 | `i16` | `z` | mm |
| 8 | `i16` | `tangage` | 0,1° |
| 10 | `i16` | `roulis` | 0,1° |
| 12 | `u16` | `tension` | mV, alimentation des servos |
| 14 | `u16` | `courant` | mA, somme des courants rapportés par les servos |
| 16 | `u8` | `temperature_max` | °C, servo le plus chaud |
| 17 | `u8` | `charge_max` | %, servo le plus chargé |
| 18 | `u8` | `servo_charge_max` | Numéro (1 à 6) du servo le plus chargé |
| 19 | `u8` | `servos_ok` | Bits 0 à 5 : le servo 1 à 6 répond |

**`params`** — 12 octets

| Offset | Type | Champ | Unité | Bornes |
|---|---|---|---|---|
| 0 | `u16` | `v_max_articulaire` | 0,1°/s | 10 à 3600 |
| 2 | `u16` | `a_max_articulaire` | °/s² | 10 à 2000 |
| 4 | `u16` | `v_max_cartesienne` | mm/s | 5 à 300 |
| 6 | `u16` | `seuil_ecart` | 0,1° | 20 à 300 |
| 8 | `u8` | `seuil_charge` | % | 20 à 100 |
| 9 | `u8` | `seuil_temperature` | °C | 40 à 55 (défaut 55) |
| 10 | `u8` | `couple_max_pince` | % | 10 à 100 |
| 11 | `u8` | réservé | — | 0 |

Le seuil de température est borné à 55 °C : la fiche des servos donne 60 °C maximum, et on garde 5 °C de marge.

**`info`** — 8 octets

| Offset | Type | Champ | Remarques |
|---|---|---|---|
| 0 | `u8` | `version_majeure` | Firmware RA4E2 |
| 1 | `u8` | `version_mineure` | |
| 2 | `u8` | `version_correctif` | |
| 3 | `u8` | `cause_reset` | 0 = mise sous tension, 1 = watchdog, 2 = logiciel, 3 = broche reset, 255 = inconnue (4 = plantage du processeur, WB09KE seulement, [doc 04 § 2](04-service-ble.md)) |
| 4 | `u8` | `servos_detectes` | Bits 0 à 5 |
| 5 | `u8` | `sequences_non_vides` | Bits 0 à 3 |
| 6 | `u16` | `tension_servos` | mV, mesurée au démarrage |

### 5.4 Validation des commandes (ES-11)

| Commande | Accepte si | Sinon |
|---|---|---|
| `SET_MODE` | `mode` vaut 1 ou 2 | `HORS_LIMITES` |
| | État = RELACHE ou MAINTIEN (pendant un mouvement : `STOP` d'abord) | `REFUSE_ETAT` |
| | Pour 2 : alimentation des servos présente | `REFUSE_ETAT` |
| `SET_GRIPPER` | 0 ≤ `ouverture` ≤ 1000 | `HORS_LIMITES` |
| | Couple actif (MAINTIEN, MOUVEMENT, MANUEL) | `REFUSE_ETAT` |
| `MOVE_JOINTS` | Chaque angle dans ses butées ; `duree` nulle ou suffisante pour respecter les vitesses et accélérations max | `HORS_LIMITES` |
| | État = MAINTIEN | `REFUSE_ETAT` |
| `MOVE_POSE` | `type` vaut 0 ou 1 | `HORS_LIMITES` |
| | Pose atteignable, angles dans les butées (et, en ligne droite, **sur tout le trajet**) | `HORS_ATTEINTE` |
| | État = MAINTIEN | `REFUSE_ETAT` |
| `JOG` | `repere`, `axe` valides ; \|`vitesse`\| ≤ vitesse max | Ignoré, `dernier_statut` = `HORS_LIMITES` |
| | État = MAINTIEN ou MANUEL | Ignoré, `dernier_statut` = `REFUSE_ETAT` |
| `STOP` | Toujours (sans effet à l'arrêt) | — |
| `HOME` | État = MAINTIEN | `REFUSE_ETAT` |
| `SEQUENCE` | `numero` ≤ 3, `action` de 1 à 5 | `HORS_LIMITES` |
| | Vider, ajouter, sauvegarder : état RELACHE ou MAINTIEN | `REFUSE_ETAT` |
| | Ajouter : moins de 32 points, position dans les butées | `HORS_LIMITES` |
| | Rejouer : état MAINTIEN, séquence non vide | `REFUSE_ETAT` |
| `SET_PARAMS` | Chaque champ dans ses bornes (§ 5.3) | `HORS_LIMITES` |
| `SAVE_PARAMS` | État = RELACHE ou MAINTIEN | `REFUSE_ETAT` |
| `ACK_FAULT` | Plus aucune cause de défaut présente (sans effet hors de DEFAUT) | `REFUSE_ETAT` |
| Toutes | `LEN` correspond au type | `LONGUEUR_INVALIDE` |

**Mise en œuvre** ([`dispatcher.c`](../firmware/ra4e2/liaison/dispatcher.c)) :
- **Ordre** : réémission (même `SEQ` qu'une commande déjà exécutée → même `ACK`), puis décodage, puis validation et exécution. Pour les mouvements, l'ordre des refus est celui de la [doc 02 § 4.4](02-architecture.md#44-échanges-entre-tâches) : valeurs, état, faisabilité.
- **Pas d'`ACK`** pour `HEARTBEAT` et `JOG`, même mal formés. Le résultat d'un `JOG` va seulement dans `dernier_statut`. Un type inconnu reçoit un `ACK` `TYPE_INCONNU`.
- **Point de départ** : un mouvement part de la consigne tenue, pas de la position mesurée, pour ne pas créer de saut. `SET_MODE` MAINTIEN fixe cette consigne à la position mesurée (ES-08).
- **`GET_PARAMS` et `GET_INFO` réémis** : l'`ACK` et la réponse de données sont renvoyés tous les deux.
- **Pertes de liaison et de client BLE** : signalées une seule fois par perte. Après une liaison perdue, le client est considéré comme déconnecté.
- **`SEQUENCE`** (doc 08 § 4.5) : le point ajouté est la position mesurée en RELACHE et la consigne tenue en MAINTIEN. Le rejeu passe en MOUVEMENT avec la source LIAISON. `sequences_non_vides` de `INFO` est tenu à jour.
- **Un seul mouvement à la fois** : un `MOVE_*`, un `HOME`, un rejeu ou l'entrée en jog accepté annule les autres, même inachevés.
- **`SAVE_PARAMS` et `SEQUENCE` sauvegarder** : l'`ACK` part après l'écriture et sa vérification, en quelques dizaines de ms. Si l'écriture dépasse les 50 ms d'attente de l'`ACK`, la WB09KE réémet ; la réémission reçoit le même `ACK`, sans deuxième écriture. `ERREUR_INTERNE` : l'écriture a échoué, la sauvegarde précédente reste.

## 6. Codes de statut

| Code | Nom | Signification |
|---|---|---|
| `0x00` | `OK` | Commande exécutée (ou mouvement démarré) |
| `0x01` | `TYPE_INCONNU` | Type de message non reconnu |
| `0x02` | `LONGUEUR_INVALIDE` | `LEN` ne correspond pas au type |
| `0x03` | `HORS_LIMITES` | Valeur hors des bornes autorisées |
| `0x04` | `REFUSE_ETAT` | Commande interdite dans l'état courant |
| `0x05` | `ERREUR_INTERNE` | Échec interne (ex. écriture en data flash) |
| `0x06` | `HORS_ATTEINTE` | Pose impossible à atteindre (trop loin, ou angles hors butées) |

## 7. Surveillance de la liaison

| Côté | Règle | Conséquence |
|---|---|---|
| RA4E2 | Aucune trame valide pendant **300 ms** (le heartbeat arrive toutes les 100 ms) | Événement `LIAISON_PERDUE` ; si la source est LIAISON et que le bras bouge → ARRET_CONTROLE (ES-02) |
| RA4E2 | Bit « client BLE connecté » à 0 alors que la source est LIAISON et que le bras bouge | Événement `CLIENT_BLE_PERDU` → ARRET_CONTROLE (ES-03) |
| RA4E2 | Aucun `JOG` depuis 200 ms en MANUEL | Arrêt contrôlé, puis MAINTIEN (ES-04) |
| WB09KE | Aucune `TELEMETRY_JOINTS` pendant **300 ms** | Caractéristique BLE « Statut passerelle » = contrôleur injoignable |
| WB09KE | Réception d'un `INFO` spontané | La RA4E2 a redémarré : « Statut passerelle » = contrôleur redémarré, puis relecture des paramètres |

**Compteurs de diagnostic** (des deux côtés, affichés sur la console) : `trames_ok`, `erreurs_crc`, `erreurs_cobs`, `debordements`, `reemissions`, `timeouts`, `trames_perdues`.

**Mise en œuvre côté WB09KE** ([`passerelle.c`](../firmware/wb09ke/passerelle/passerelle.c)) :
- **RA4E2 injoignable ou redémarrée** : les commandes en attente sont annulées, et les nouvelles refusées tant qu'elle ne répond pas. Un vieux mouvement ne part jamais au retour de la liaison.
- **`STOP`** passe devant : il annule la file et la commande en cours, sans attendre son `ACK`.
- **`JOG`** part tout de suite, sans file.
- Les paramètres sont relus après chaque (re)connexion, une fois la file vide.

**Échos, des deux côtés** ([`serie.c`](../firmware/common/serie.c)) : un message de notre propre sens, revenu par la ligne, est compté et ignoré.

**Mise en œuvre de la télémétrie** ([`telemetrie.c`](../firmware/ra4e2/liaison/telemetrie.c)) :
- **Premier cycle** : `INFO`, puis les deux télémétries. Ensuite, chaque télémétrie part dès que sa période est écoulée depuis la précédente : une seule après un retard, sans rattrapage.
- **`SEQ` des messages spontanés** : un compteur commun à `INFO` et aux deux télémétries, séparé de celui des commandes.
- **`defauts`** : défauts mémorisés plus causes présentes, pour qu'une alarme se voie avant d'être mémorisée par la supervision.
- **`temperature_max`, `charge_max`, `servo_charge_max`** : calculés seulement sur les servos qui répondent (`servos_ok`), car les valeurs d'un servo muet sont périmées. Aucun servo ne répond → 0. Égalité de charge → le servo de plus petit numéro.
- **`point_courant`** : numéro (à partir de 0) du point visé ou de la pause en cours, en MOUVEMENT et en ARRET_CONTROLE seulement ; 255 sinon. Au dernier cycle d'une pause, il annonce déjà le point suivant.

**Charge de la ligne** : une trame de télémétrie fait 27 octets sur la ligne (20 + 5 + 1 + 1). À 20 Hz + 5 Hz, cela fait 675 octets/s, soit environ 6 % des 11 520 octets/s d'une ligne à 115 200 bauds.

## 8. Exemple complet

Commande `SET_GRIPPER` à 15,0 % d'ouverture (valeur 150), avec `SEQ` = 7 :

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

Ces valeurs sont des cas de test unitaires dans `tests/` :

| Fonction | Entrée | Sortie attendue |
|---|---|---|
| CRC-16/CCITT-FALSE | ASCII `"123456789"` | `0x29B1` |
| CRC-16/CCITT-FALSE | `11 07 02 96 00` | `0x3207` |
| Encodage COBS | `11 22 00 33` | `03 11 22 02 33` |
| Encodage COBS | `11 07 02 96 00 07 32` | `05 11 07 02 96 03 07 32` |
| Trame complète | `SET_GRIPPER(150)`, `SEQ` = 7 | `05 11 07 02 96 03 07 32 00` |

Déjà testés en plus : bloc vide, blocs de 254 et 255 octets non nuls, aller-retour sur toutes les longueurs de 0 à 600 octets, entrées COBS invalides, tampons trop petits.

Couche trame ([`trame.c`](../firmware/common/trame.c)) et messages ([`messages.c`](../firmware/common/messages.c)) : testés aussi, avec trame vide (`LEN` = 0), payload de 32 octets, CRC faux, `LEN` incohérent, débordement du buffer de réception et disposition de chaque structure de la § 5.3.

**Précision sur l'anti-doublon (§ 4)** : au démarrage, la RA4E2 ne connaît aucune « dernière commande exécutée ». La première commande reçue est donc toujours exécutée, même si son `SEQ` vaut 0. Seules les commandes acquittées sont retenues : `HEARTBEAT` et `JOG` ont leur propre compteur.
