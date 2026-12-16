# 05 — Matériel et câblage

| Version | Date | Statut |
|---|---|---|
| 0.1 | 16/12/2026 | Brouillon — broches à définir (PO-2) |

## 1. Liste du matériel

| # | Article | Qté | Statut | Prix indicatif | Remarques |
|---|---|---|---|---|---|
| 1 | FPB-RA4E2 | 1 | Possédé | — | |
| 2 | NUCLEO-WB09KE | 1 | Possédé | — | |
| 3 | Moteur DC 12 V à réducteur avec encodeur à effet Hall (type JGA25-370) | 1 | À acheter | 12–18 € | Vitesse de sortie conseillée : 200 à 300 tr/min (PO-1). Vérifier que l'encodeur fonctionne en 3,3 V |
| 4 | Module driver DRV8871 | 1 | À acheter | 5–10 € | Pont en H 6,5–45 V, limitation de courant réglée par une résistance (ILIM) |
| 5 | Module INA219 (shunt 0,1 Ω) | 1 | À acheter | 3–5 € | Courant jusqu'à ±3,2 A, tension jusqu'à 26 V, en I²C |
| 6 | Alimentation 12 V, 2 A, jack 5,5 × 2,1 mm | 1 | À acheter | 8–12 € | |
| 7 | Adaptateur jack femelle vers bornier à vis | 1 | À acheter | 1–2 € | |
| 8 | Condensateur électrolytique 470 µF / 25 V | 1 | À acheter | < 1 € | Au plus près du driver, entre VM et GND |
| 9 | Plaque d'essai + fils Dupont | — | Sans doute dans le kit Elegoo | — | |
| 10 | Analyseur logique 8 voies 24 MHz (compatible PulseView / sigrok) | 1 | À acheter, **fortement recommandé** | 8–15 € | Mesure de la boucle 1 kHz, décodage UART et I²C |
| 11 | Support moteur + disque ou roue sur l'arbre | 1 | Optionnel | 3–5 € | Pour bien voir la rotation sur la vidéo |

**Total à acheter : environ 40 à 60 €.**

Le détail pratique (mots-clés de recherche, points à vérifier sur les annonces, où acheter, contrôles à la réception) est dans la [fiche d'achats](fiche-achats.md).

## 2. Partie puissance

- `+12 V` de l'alimentation → `VIN+` de l'INA219
- `VIN−` de l'INA219 → `VM` du DRV8871 (l'INA219 mesure donc tout le courant du moteur)
- `−12 V` de l'alimentation → `GND` du DRV8871 → **masse commune**
- Condensateur 470 µF entre `VM` et `GND`, au plus près du DRV8871 (attention à la polarité)
- `OUT1` / `OUT2` du DRV8871 → bornes du moteur

```
 +12 V ──► INA219 (VIN+ → VIN−) ──► DRV8871 VM ──► OUT1 / OUT2 ──► Moteur
                                        │
                                  470 µF entre VM et GND
                                        │
 −12 V ─────────────────────────► GND commun ◄── RA4E2, WB09KE, INA219, encodeur
```

**Commande du DRV8871** (deux entrées, pas de broche de sens séparée) :

| IN1 | IN2 | Effet |
|---|---|---|
| PWM | 0 | Rotation dans un sens |
| 0 | PWM | Rotation dans l'autre sens |
| 0 | 0 | Roue libre (utilisé en ARRET et en DEFAUT) |
| 1 | 1 | Frein |

D'après sa datasheet, le DRV8871 passe en veille quand IN1 et IN2 restent à 0. Il faut vérifier son temps de réveil et en tenir compte au démarrage.

Fréquence PWM visée : **20 kHz** (inaudible), à valider avec la datasheet du driver.

## 3. Signaux de commande

### 3.1 FPB-RA4E2

| Signal | Broche | Relié à | Fonction du MCU | Remarque |
|---|---|---|---|---|
| `PWM_IN1` | à définir | DRV8871 IN1 | Sortie GPT (GTIOCnA) | Même canal GPT que IN2 |
| `PWM_IN2` | à définir | DRV8871 IN2 | Sortie GPT (GTIOCnB) | |
| `ENC_A` | à définir | Encodeur, voie A | Entrée GPT (GTIOCmA), comptage de phase | Autre canal GPT que le PWM |
| `ENC_B` | à définir | Encodeur, voie B | Entrée GPT (GTIOCmB) | |
| `I2C_SCL` | à définir | INA219 SCL | I²C (IIC) | Résistances de tirage déjà sur le module |
| `I2C_SDA` | à définir | INA219 SDA | I²C (IIC) | |
| `LINK_TX` | à définir | WB09KE `LINK_RX` | SCI en UART (TXD) | |
| `LINK_RX` | à définir | WB09KE `LINK_TX` | SCI en UART (RXD) | |
| `DBG_LOOP` | à définir | Analyseur logique | GPIO | À 1 pendant le calcul de la boucle |
| `3V3` | 3,3 V | VCC de l'encodeur et de l'INA219 | — | |
| `GND` | GND | Masse commune | — | |

### 3.2 NUCLEO-WB09KE

| Signal | Broche | Relié à | Fonction du MCU | Remarque |
|---|---|---|---|---|
| `LINK_TX` | à définir | RA4E2 `LINK_RX` | USART ou LPUART (TX) | |
| `LINK_RX` | à définir | RA4E2 `LINK_TX` | USART ou LPUART (RX) | |
| `DBG_EVT` | à définir | Analyseur logique | GPIO | Basculée à chaque écriture BLE reçue (mesure EP-05) |
| Console | Port série virtuel du ST-LINK (USB) | PC | L'autre UART | À confirmer dans le manuel de la Nucleo |
| `GND` | GND | Masse commune | — | |

## 4. Règles de câblage

- **Ne jamais relier les sorties 3,3 V des deux cartes entre elles.** Chaque carte est alimentée par son propre USB ; seules les masses sont communes.
- **Encodeur alimenté en 3,3 V** : ses sorties restent ainsi en 3,3 V, compatibles avec la RA4E2. S'il exige 5 V, vérifier si ses sorties sont à collecteur ouvert (il suffit alors de résistances de tirage vers 3,3 V). Sinon, ajouter des ponts diviseurs.
- **Aucun fil 12 V près des broches des MCU.** Tout vérifier deux fois avant la première mise sous tension, et la faire si possible moteur débranché.
- Fils du moteur courts et torsadés. Masses ramenées en un point unique, près du driver.
- La masse de l'analyseur logique est reliée à la masse commune.

## 5. Choisir les broches (pour fermer PO-2)

1. Dans le manuel de la FPB-RA4E2, repérer les broches disponibles sur les connecteurs (format Arduino Uno et Pmod) et celles déjà utilisées par les LED, les boutons et le débogueur.
2. Dans le configurateur FSP d'e² studio (onglet *Pins*), choisir :
   - un canal GPT dont les sorties A **et** B sont accessibles, pour le PWM ;
   - un autre canal GPT dont les entrées A et B sont accessibles, pour l'encodeur ;
   - un canal SCI pour la liaison et un canal IIC pour l'INA219.

   Le configurateur signale les conflits.
3. Même démarche pour la Nucleo avec STM32CubeMX (intégré à STM32CubeIDE), en évitant les broches du ST-LINK, des LED, des boutons et de la radio.
4. Remplir les tableaux du § 3.

> Les deux cartes ont des connecteurs au format Arduino Uno. Une fois les broches fixées, on pourra dessiner un **shield sous KiCad** qui remplace les fils volants (bonus de la phase 4).

## 6. Calculs de dimensionnement

**Résolution de l'encodeur** (exemple à refaire avec le moteur réel) :
- Encodeur de 11 impulsions par tour moteur, réducteur 1:34, décodage ×4 → `CPR = 11 × 4 × 34 = 1496` impulsions par tour de sortie.
- À 200 tr/min : `1496 × 200 / 60 ≈ 5 000` impulsions par seconde, soit environ 5 par milliseconde et 50 sur la fenêtre de 10 ms.
- Une impulsion de plus ou de moins sur 10 ms représente `60 000 / (1496 × 10) ≈ 4 tr/min`, soit 2 % à 200 tr/min. Le filtrage est donc nécessaire pour tenir EP-04. Sinon, il faudra une fenêtre plus longue ou une mesure de période.

**Calibration de l'INA219** :
- Shunt de 0,1 Ω, pas de courant choisi de 100 µA.
- Registre de calibration : `0,04096 / (100 µA × 0,1 Ω) = 4096`.

**Seuil de surintensité** :
- `I_MAX` (logiciel) doit être **inférieur** à la limite matérielle du DRV8871 (réglée par la résistance ILIM, souvent environ 2 A sur les modules courants). Sinon, le driver limite le courant avant que le logiciel ne voie le défaut.
- Valeur à fixer d'après le courant nominal du moteur (PO-1), par exemple 1,5 A.

## 7. Documents de référence à télécharger

À lister (liens, pas les PDF) dans `docs/references.md` :

- **FPB-RA4E2** : manuel utilisateur de la carte (connecteurs, brochage, débogueur)
- **RA4E2** : manuel matériel (GPT, SCI, IIC, watchdogs, flash)
- **Renesas FSP** : documentation des pilotes `r_gpt`, `r_sci_uart`, `r_iic_master`, watchdog, flash
- **NUCLEO-WB09KE** : manuel utilisateur de la carte
- **STM32WB09** : datasheet et manuel de référence
- **STM32CubeWB0** : exemples BLE
- Datasheets du **DRV8871**, de l'**INA219** et du moteur
