# 04 — Service BLE (WB09KE)

| Version | Date | Statut |
|---|---|---|
| 0.1 | 16/12/2026 | Brouillon |

## 1. GAP : visibilité et connexion

| Paramètre | Valeur |
|---|---|
| Rôle | Périphérique (peripheral), **une seule connexion** à la fois |
| Nom | `MotorCtrl` |
| Type d'advertising | Connectable |
| Données d'advertising | Flags (3 octets) + UUID 128 bits du service (18 octets) = 21 octets, sous la limite de 31 |
| Réponse au scan | Nom complet `MotorCtrl` (11 octets) |
| Intervalle d'advertising | 100 ms pendant 30 s après le démarrage ou une déconnexion, puis 1 s (EC-01, V3) |
| Paramètres de connexion demandés | Intervalle 30 à 50 ms, latence 0, *supervision timeout* 1 s |

> Le nom est placé dans la réponse au scan, car flags + UUID 128 bits + nom (32 octets) dépasseraient la limite de 31 octets du paquet d'advertising.
>
> C'est le téléphone (le central) qui fixe les paramètres de connexion définitifs. On mesurera ceux réellement obtenus.

### Détection d'une perte de connexion (ES-03)

| Étape | Durée maximale |
|---|---|
| La pile BLE détecte la perte (*supervision timeout*) | 1 s |
| Prochain heartbeat vers la RA4E2 (bit « client connecté » à 0) | 100 ms |
| Réaction de la tâche `supervision` | 10 ms |
| **Total avant le début de la rampe d'arrêt** | **≈ 1,1 s** |

## 2. Service GATT « Motor Control »

Les UUID dérivent d'une base unique, générée aléatoirement pour ce projet : seuls les 4 premiers chiffres hexadécimaux changent.

```
Base : b485xxxx-9364-481c-8e1a-136089e05923
```

| Élément | UUID | Propriétés | Format | Message UART associé |
|---|---|---|---|---|
| **Service** | `b4850001-9364-481c-8e1a-136089e05923` | — | — | — |
| Mode | `b4850002-…` | Write | `u8` : 1 = ARRET, 2 = MANUEL, 3 = REGULATION | `SET_MODE` |
| Consigne | `b4850003-…` | Read, Write | `i16` (tr/min) | `SET_SPEED` |
| PWM | `b4850004-…` | Write | `i16` (0,1 %) | `SET_PWM` |
| Télémétrie | `b4850005-…` | Notify | 20 octets, structure `telemetry` | `TELEMETRY` |
| Paramètres | `b4850006-…` | Read, Write | 14 octets, structure `params` | `SET_PARAMS` / `PARAMS` |
| Commande système | `b4850007-…` | Write | `u8` : 1 = acquitter le défaut, 2 = sauvegarder les paramètres | `ACK_FAULT` / `SAVE_PARAMS` |
| Statut passerelle | `b4850008-…` | Read, Notify | `u8` (voir § 3) | — (géré par la WB09KE) |
| Informations | `b4850009-…` | Read | 11 octets : structure `info` (8) + version WB09KE (3) | `INFO` |

Les structures et les conventions (little-endian, `f32` IEEE 754) sont celles de la [doc 03](03-protocole-uart.md#53-structures).

Chaque caractéristique porte un descripteur de description (*Characteristic User Description*, `0x2901`) avec un nom lisible. Ainsi, nRF Connect affiche « Consigne » plutôt qu'un UUID.

### 2.1 Règles de traitement

- **Longueur** : la WB09KE vérifie seulement la longueur des écritures. Une mauvaise longueur renvoie l'erreur ATT *Invalid Attribute Value Length* (`0x0D`).
- **Valeurs** : les bornes sont vérifiées par la **RA4E2** (seule autorité, ES-01). Un refus apparaît dans `dernier_statut` de la télémétrie.
- **Lectures** : « Consigne », « Paramètres » et « Informations » renvoient la dernière valeur connue, mémorisée par la WB09KE.
- **Télémétrie** : chaque trame `TELEMETRY` reçue est notifiée telle quelle, si le client s'est abonné (descripteur CCCD activé).

## 3. Statut passerelle

| Valeur | Signification |
|---|---|
| 0 | OK : la RA4E2 répond |
| 1 | Contrôleur injoignable : aucune télémétrie depuis 300 ms |
| 2 | Contrôleur redémarré : `INFO` spontané reçu (repasse à 0 après la relecture des paramètres) |
| 3 | Dernière commande non acquittée après 3 essais |

## 4. Séquences

**À la connexion d'un client**
1. La WB09KE passe le bit « client BLE connecté » à 1 dans le heartbeat.
2. Elle envoie `GET_INFO` puis `GET_PARAMS` pour rafraîchir ses valeurs mémorisées.
3. Le client s'abonne à « Télémétrie » et « Statut passerelle ».

**À la déconnexion**
1. Le bit « client BLE connecté » repasse à 0 : la RA4E2 arrête le moteur en rampe (ES-03).
2. La WB09KE relance l'advertising rapide.

## 5. Sécurité

| Version | Règle |
|---|---|
| V2 | Pas de sécurité : n'importe quel appareil proche peut se connecter. Acceptable sur un banc de test, **risque documenté**. |
| V3 | Les écritures exigent une liaison chiffrée et authentifiée : LE Secure Connections + bonding (ESB-01). |
| V3 | L'appairage n'est accepté que pendant 30 s après un appui long sur un bouton de la Nucleo (ESB-02). |
| V3 (option) | Après appairage, seuls les appareils connus peuvent se connecter (liste de filtrage). |

Méthode d'appairage à choisir (PO-4) : la Nucleo n'a ni écran ni clavier, donc les options réalistes sont un **passkey fixe** (protège contre l'interception si le code reste secret) ou **« Just Works »** (chiffré mais sans protection contre l'interception).

## 6. Tests avec nRF Connect ou ST BLE Toolbox

Les valeurs s'écrivent en hexadécimal little-endian :

| Action | Caractéristique | Valeur à écrire |
|---|---|---|
| Passer en REGULATION | Mode | `03` |
| Consigne +150 tr/min | Consigne | `96 00` |
| Consigne −150 tr/min | Consigne | `6A FF` |
| PWM +25 % (en MANUEL) | PWM | `FA 00` (250 = 25,0 %) |
| Acquitter un défaut | Commande système | `01` |
| Arrêter | Mode | `01` |

## 7. Page Web Bluetooth (EF-10, bonus V2)

- Emplacement : `tools/web-dashboard/`.
- Fonctionne dans Chrome sur PC et Android, **pas** dans Safari sur iPhone.
- Doit être servie en HTTPS ou depuis `localhost` (contexte sécurisé exigé par Web Bluetooth). GitHub Pages convient pour la démo du portfolio.
- Contenu : bouton de connexion (filtre sur l'UUID du service), choix du mode, curseur de consigne, courbes en temps réel (consigne, vitesse, courant), affichage des défauts avec un bouton d'acquittement.
