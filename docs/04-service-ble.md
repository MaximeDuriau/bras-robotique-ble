# 04 — Service BLE (WB09KE)

| Version | Date | Statut |
|---|---|---|
| 0.6 | 24/12/2026 | « Informations » : cause du dernier redémarrage de la WB09KE |
| 0.5 | 23/12/2026 | Appairage par code affiché, écritures réservées aux appareils autorisés |
| 0.4 | 23/12/2026 | Signal de présence du client (commande système 5) |
| 0.3 | 22/12/2026 | Service écrit : codes d'erreur, comportement à la déconnexion |
| 0.2 | 18/12/2026 | Brouillon — service du bras robotique |
| 0.1 | 16/12/2026 | Service du moteur DC |

## 1. GAP : visibilité et connexion

| Paramètre | Valeur |
|---|---|
| Rôle | Périphérique (peripheral), **une seule connexion** à la fois |
| Nom | `ArmCtrl` |
| Type d'advertising | Connectable |
| Données d'advertising | Flags (3 octets) + UUID 128 bits du service (18 octets) = 21 octets, sous la limite de 31 |
| Réponse au scan | Nom complet `ArmCtrl` (9 octets) |
| Intervalle d'advertising | 100 ms pendant 30 s après le démarrage ou une déconnexion, puis 1 s (EC-01, V4) |
| Paramètres de connexion demandés | Intervalle 30 à 50 ms, latence 0, *supervision timeout* 1 s |

> Le nom est placé dans la réponse au scan pour laisser la place à l'UUID 128 bits dans le paquet d'advertising.
>
> C'est le téléphone (le central) qui fixe les paramètres de connexion définitifs. On mesurera ceux réellement obtenus.

### Détection d'une perte de connexion (ES-03)

| Étape | Durée maximale |
|---|---|
| La pile BLE détecte la perte (*supervision timeout*) | 1 s |
| Prochain heartbeat vers la RA4E2 (bit « client connecté » à 0) | 100 ms |
| Réaction de la tâche `supervision` | 20 ms |
| **Total avant le début de l'arrêt contrôlé** | **≈ 1,1 s** |

Fermer la page web ne coupe pas tout de suite la connexion : Windows l'a gardée environ 12 s de plus (mesuré le 23/12/2026). Il coupe par contre les abonnements. La WB09KE traite donc **l'arrêt de l'abonnement à la télémétrie articulaire comme un départ du client**. Un réabonnement ou une commande valide compte comme un retour.

**Navigateur tué** (plantage, Gestionnaire des tâches) : Windows peut garder la connexion **et** les abonnements plus de 15 s (essai du 23/12/2026). Le client envoie donc « je suis là » (commande système 5) toutes les 500 ms :

- Après **2 s sans aucune écriture valide**, la WB09KE considère le client comme parti. Toutes les commandes comptent, pas seulement la 5 : pendant un jog, l'interface n'envoie que les `JOG`.
- La surveillance commence au premier « je suis là » de la connexion. Un client qui n'en envoie jamais, comme nRF Connect, n'est **pas** protégé contre ce cas.
- Début de l'arrêt contrôlé : environ 2,1 s après la dernière écriture reçue.

En pilotage manuel, l'homme mort (ES-04) arrête le bras bien avant : 200 ms après le dernier `JOG` reçu.

## 2. Service GATT « Robot Arm »

Les UUID dérivent d'une base unique, générée aléatoirement pour ce projet : seuls les 4 premiers chiffres hexadécimaux changent.

```
Base : b485xxxx-9364-481c-8e1a-136089e05923
```

| Élément | UUID | Propriétés | Format | Message UART associé |
|---|---|---|---|---|
| **Service** | `b4850001-9364-481c-8e1a-136089e05923` | — | — | — |
| Mode | `b4850002-…` | Write | `u8` : 1 = RELACHE, 2 = MAINTIEN | `SET_MODE` |
| Pince | `b4850003-…` | Read, Write | `i16` (0,1 % d'ouverture) | `SET_GRIPPER` |
| Mouvement articulaire | `b4850004-…` | Write | 12 octets, structure `cible_articulaire` | `MOVE_JOINTS` |
| Mouvement cartésien | `b4850005-…` | Write | 13 octets, structure `cible_pose` | `MOVE_POSE` |
| Jog | `b4850006-…` | **Write Without Response** | 4 octets | `JOG` (non acquitté) |
| Commande système | `b4850007-…` | Write | `u8` : 1 = acquitter le défaut, 2 = sauvegarder les paramètres, 3 = STOP, 4 = HOME, 5 = « je suis là » (§ 1) | `ACK_FAULT` / `SAVE_PARAMS` / `STOP` / `HOME` ; 5 reste sur la WB09KE |
| Séquence | `b4850008-…` | Write | 2 octets : `action`, `numero` | `SEQUENCE` |
| Télémétrie articulaire | `b4850009-…` | Notify | 20 octets, structure `telemetrie_articulaire` | `TELEMETRY_JOINTS` |
| Télémétrie pose | `b485000a-…` | Notify | 20 octets, structure `telemetrie_pose` | `TELEMETRY_POSE` |
| Paramètres | `b485000b-…` | Read, Write | 12 octets, structure `params` | `SET_PARAMS` / `PARAMS` |
| Statut passerelle | `b485000c-…` | Read, Notify | `u8` (voir § 3) | — (géré par la WB09KE) |
| Informations | `b485000d-…` | Read | 12 octets : structure `info` (8) + version WB09KE (3) + cause de son dernier redémarrage (1, depuis 0.6.0, codes de `cause_reset`) | `INFO` |

Les structures et les conventions (little-endian) sont celles de la [doc 03](03-protocole-uart.md#53-structures).

Chaque caractéristique porte un descripteur de description (*Characteristic User Description*, `0x2901`) avec un nom lisible. Ainsi, nRF Connect affiche « Pince » plutôt qu'un UUID.

### 2.1 Règles de traitement

- **Longueur** : la WB09KE vérifie seulement la longueur des écritures. Une mauvaise longueur renvoie l'erreur ATT *Invalid Attribute Value Length* (`0x0D`).
- **Valeurs** : les bornes, les butées et l'atteignabilité sont vérifiées par la **RA4E2** (seule autorité, ES-01). Un refus apparaît dans `dernier_statut` de la télémétrie articulaire.
- **Jog** : chaque écriture est transmise **immédiatement** en `JOG`, sans passer par la file des commandes acquittées. Le client doit réécrire au moins toutes les 100 ms tant que l'utilisateur appuie.
- **Lectures** : « Pince », « Paramètres » et « Informations » renvoient la dernière valeur connue, mémorisée par la WB09KE.
- **Télémétrie** : chaque trame reçue est notifiée telle quelle, si le client s'est abonné (descripteur CCCD activé). Débit : 20 + 5 notifications par seconde, compatible avec un intervalle de connexion de 50 ms. Si la radio prend du retard, seule la valeur la plus récente part.
- **Écriture acceptée** : elle est transmise à la RA4E2, qui peut encore la refuser. Sinon, la réponse porte un de ces codes :

| Code ATT | Signification |
|---|---|
| `0x0D` | Mauvaise longueur |
| `0x13` | « Commande système » : numéro inconnu |
| `0x80` | La RA4E2 ne répond pas : rien n'a été envoyé |
| `0x81` | Trop de commandes en attente : recommencer |
| `0x05` | Écriture : appareil non autorisé (§ 5). Code standard, rendu par la pile |
| `0x82` | Lecture : valeur pas encore reçue de la RA4E2 |

« Jog » n'a pas de réponse : ses erreurs ne remontent pas.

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
3. Le client s'abonne aux deux télémétries et au « Statut passerelle ».

**À la déconnexion**, quand le client se désabonne de la télémétrie articulaire, ou quand il ne donne plus signe de vie (étapes 1 et 2)
1. Le bit « client BLE connecté » repasse à 0 : si le bras bouge sur ordre de la liaison, la RA4E2 fait un arrêt contrôlé puis tient la position (ES-03).
2. Les commandes en attente sont annulées, **y compris celle en cours** : réémise après le départ du client, elle ferait bouger le bras sans personne aux commandes.
3. La WB09KE relance l'advertising rapide.

## 5. Sécurité

| Version | Règle |
|---|---|
| V3 (jusqu'à 0.4.0) | Pas de sécurité : n'importe quel appareil proche pouvait se connecter **et faire bouger le bras**. |
| V4 (0.5.0) | Les écritures exigent une liaison chiffrée et authentifiée : LE Secure Connections obligatoire, clé de 128 bits, bonding (ESB-01). Sinon, erreur ATT 0x05. |
| V4 (0.5.0) | L'appairage n'est accepté que pendant 30 s après un appui de 2 s sur **B2** (ESB-02). Un appui long autorise un seul nouvel appareil. |
| V4 (0.5.0) | Un client dont la liaison n'est pas sécurisée au bout de 10 s est déconnecté : il occuperait la seule place. |
| V4 (option) | Après appairage, seuls les appareils connus peuvent se connecter (liste de filtrage). |

**Méthode d'appairage (PO-4)** : un **code à 6 chiffres tiré au hasard** à chaque appairage, affiché sur le port série USB de la Nucleo (`passerelle.cmd`) et tapé sur le nouvel appareil. La carte se déclare « affichage seul ». Un code fixe serait visible dans le dépôt ; « Just Works » ne protège pas contre un attaquant qui s'intercale. Contrepartie : il faut un PC relié à la Nucleo pour ajouter un appareil, pas pour s'en servir ensuite.

- **Oublier tous les appareils** : B2 enfoncé 10 s. Il faut aussi supprimer `ArmCtrl` des réglages Bluetooth de chaque appareil, sinon il tente de se reconnecter avec l'ancienne clé.
- Deux barrières refusent une écriture : la permission de l'attribut dans la pile de ST, puis `ecriture()` dans `ble/pile_ble.c`.

**Limites connues**
- Les **lectures et la télémétrie restent ouvertes** (ESB-01 ne protège que les écritures) : un appareil proche peut voir la position du bras pendant 10 s.
- Un appareil malveillant peut se reconnecter sans cesse et occuper la place. Il ne peut pas commander le bras.
- Quelqu'un qui a accès à la carte peut ouvrir la fenêtre et lire le code.

## 6. Tests avec nRF Connect ou ST BLE Toolbox

L'appareil doit être autorisé (§ 5), sinon chaque écriture est refusée et la connexion coupée au bout de 10 s.

Les valeurs s'écrivent en hexadécimal little-endian :

| Action | Caractéristique | Valeur à écrire |
|---|---|---|
| Activer le couple (MAINTIEN) | Mode | `02` |
| Aller en position de repos | Commande système | `04` |
| Ouvrir la pince à 50 % | Pince | `F4 01` (500 = 50,0 %) |
| Articulations à (0°, 0°, 90°, −45°, 0°) en 2 s | Mouvement articulaire | `00 00 00 00 84 03 3E FE 00 00 D0 07` |
| Outil en (200, 0, 150) mm, horizontal, en ligne droite, durée auto | Mouvement cartésien | `C8 00 00 00 96 00 00 00 00 00 00 00 01` |
| Arrêter | Commande système | `03` |
| Acquitter un défaut | Commande système | `01` |
| Relâcher (⚠ tenir le bras) | Mode | `01` |

## 7. Page Web Bluetooth (EF-13, bonus V3)

- Emplacement : `tools/web-dashboard/`. Sur PC, `tools/interface.cmd` l'ouvre dans sa propre fenêtre.
- Fonctionne dans Chrome sur PC et Android, **pas** dans Safari sur iPhone.
- Doit être servie en HTTPS ou depuis `localhost` (contexte sécurisé exigé par Web Bluetooth). GitHub Pages convient pour la démo du portfolio.
- Contenu :
  - bouton de connexion (filtre sur l'UUID du service) ;
  - **vue 3D du bras** en temps réel (WebGL2, sans dépendance), calculée par la même cinématique directe que la RA4E2, portée en JavaScript ;
  - position visée par curseurs, champs x / y / z ou poignée 3D, montrée avant de partir ; boutons de jog (envoi toutes les 50 ms tant que le bouton est enfoncé) ;
  - **mode simulation** : un simulateur du contrôleur produit les mêmes trames que la RA4E2, pour développer et démontrer la page sans matériel ;
  - pince, HOME, STOP bien visible ;
  - séquences : enregistrer un point, rejouer, boucler ;
  - affichage de l'état, des défauts (avec acquittement), de la tension, du courant, de la température et de la charge maximales, et des servos qui répondent ;
  - réglages du bras (caractéristique « Paramètres »).
