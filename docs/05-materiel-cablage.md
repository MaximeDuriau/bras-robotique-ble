# 05 — Matériel et câblage

| Version | Date | Statut |
|---|---|---|
| 0.2 | 18/12/2026 | Brouillon — bras robotique, broches à définir (PO-2) |
| 0.1 | 16/12/2026 | Moteur DC (abandonné) |

## 1. Liste du matériel

| Élément | Qté | Rôle | Remarques |
|---|---|---|---|
| FPB-RA4E2 | 1 | Contrôleur | Déjà en ta possession |
| NUCLEO-WB09KE | 1 | Passerelle BLE | Déjà en ta possession |
| Bras SO-ARM101 « follower » : pièces imprimées + visserie | 1 | Mécanique | Kit imprimé ou impression maison (PLA) |
| Servos Feetech STS3215 | 6 | Actionneurs | **STS3215M, réduction 1:345, 6 à 7,4 V** : toutes identiques (2 à l'étape 1, 4 à l'étape 2) |
| Carte d'adaptation de bus servos (half-duplex) | 1 | Relie un UART au bus | Souvent fournie dans le kit ; sinon Waveshare *Bus Servo Adapter (A)* (PO-6) |
| Alimentation des servos | 1 | Puissance | Alimentation de laboratoire réglable, **réglée à 7,4 V**, limitation de courant à 3 A (banc) puis 5 A (bras) (voir § 2) |
| Bouton d'arrêt d'urgence « coup de poing », contact normalement fermé | 1 | ES-10 | Calibre en courant continu supérieur au courant de l'alimentation |
| Condensateur électrolytique 1000 µF, tension ≥ 1,5 × alimentation | 1 | Absorbe les appels de courant des servos | Au plus près de la carte d'adaptation |
| Résistances 10 kΩ et 3,3 kΩ + condensateur 100 nF | 1 de chaque | Diviseur pour mesurer la tension servos | § 5 |
| Serre-joints | 2 | Fixer le bras à la table | Souvent fournis dans le kit |
| Analyseur logique 8 voies 24 MHz | 1 | Mesures, décodage des trames | Prévu dès le départ |
| Module INA226 avec shunt de 10 mΩ | 1 | Mesure indépendante du courant total (option V4) | Facultatif : les servos rapportent déjà leur courant |

Le détail pratique (quoi chercher, quoi vérifier, où acheter) est dans la [fiche d'achats](fiche-achats.md).

## 2. Alimentation

```mermaid
flowchart LR
    PSU["Alimentation servos<br/>7,4 V, 5 A min"]
    AU["Arrêt d'urgence<br/>contact NF"]
    C["1000 µF"]
    ADP["Carte d'adaptation<br/>V+ / GND / DATA"]
    SRV["Servos 1 → 6<br/>(chaînés)"]
    DIV["Diviseur 10 k / 3,3 k"]
    RA["FPB-RA4E2<br/>(USB)"]
    WB["NUCLEO-WB09KE<br/>(USB)"]

    PSU --> AU --> ADP --> SRV
    ADP --- C
    AU --> DIV -->|"ADC"| RA
    RA <-->|"TX / RX 1 Mbit/s"| ADP
    RA <-->|"UART 115 200"| WB
```

| Point | Règle |
|---|---|
| Tension | **7,4 V**. La plage des servos est de 6 à 7,4 V : **jamais 12 V** (destruction) ni 5 V (sous le minimum) |
| Courant | **5 A minimum**. Un servo bloqué tire 2,5 A, à vide 150 mA. Sur le banc, 5 A couvre les 2 servos bloqués en même temps ; avec 6 servos, 5 A suffit en usage normal, car ils ne bloquent pas tous à la fois |
| Arrêt d'urgence | En série sur le **+** de l'alimentation des servos, **avant** la carte d'adaptation. Il coupe la puissance sans passer par le logiciel |
| Masses | Masse de l'alimentation servos, de la RA4E2 et de la WB09KE reliées |
| Cartes | Alimentées par leur USB. Le bus servos n'alimente **jamais** les cartes |

> En coupant l'alimentation des servos, l'arrêt d'urgence fait **retomber le bras**. C'est le comportement voulu pour un arrêt d'urgence : mieux vaut un bras posé qu'un bras qui continue. Travailler avec le bras au-dessus de la table, sans rien de fragile dessous.

## 3. Signaux

### 3.1 FPB-RA4E2

| Signal | Périphérique | Direction | Broche | Remarques |
|---|---|---|---|---|
| `BUS_TX` | SCI9 TXD | Sortie | P109 = D11 | Vers la carte d'adaptation, 1 Mbit/s |
| `BUS_RX` | SCI9 RXD | Entrée | P110 = D12 | Depuis la carte d'adaptation. Tirage interne activé |
| `BUS_DIR` | GPIO | Sortie | À définir | **Seulement** avec un tampon 3 états fait maison (doc 07 § 1.1) |
| `LINK_TX` | SCI0 TXD | Sortie | P411 = D1 | Vers RX de la WB09KE |
| `LINK_RX` | SCI0 RXD | Entrée | P410 = D0 | Depuis TX de la WB09KE. Tirage interne activé : pas d'erreur quand rien n'est branché |
| `V_SERVO` | ADC0, AN000 | Entrée analogique | P000 = A0 | Diviseur 10 k / 3,3 k (§ 5). **Jamais plus de 3,3 V** |
| `DBG_CYCLE` | GPIO | Sortie | À définir | À 1 pendant le cycle de commande (EP-01 à EP-03) |
| `DBG_BUS` | GPIO | Sortie | À définir | À 1 pendant chaque échange sur le bus |
| Console | SEGGER RTT, par l'USB de débogage : aucune broche ni UART | — | — | PO-3, réglé |

### 3.2 NUCLEO-WB09KE

| Signal | Périphérique | Direction | Broche | Remarques |
|---|---|---|---|---|
| `LINK_TX` | LPUART1 TX | Sortie | PB6 = D15 (CN6, trou marqué 10) | Vers `LINK_RX` (D0) de la RA4E2 |
| `LINK_RX` | LPUART1 RX | Entrée | PB7 = D14 (CN6, trou marqué 9) | Depuis `LINK_TX` (D1) de la RA4E2. Tirage interne activé |
| Affichage PC | USART1 | — | PA1 et PB0 | Port série USB du ST-LINK, 115 200 bauds |
| Bouton d'appairage | Bouton B2 de la Nucleo | Entrée | Déjà sur la carte | ESB-02 : appui de 2 s |
| LED d'état | LED utilisateur | Sortie | Selon la carte | Advertising / connecté |

Sur la Nucleo, **D0 et D1 ne sont pas reliées** au microcontrôleur d'origine (ponts SB29 et SB31 ouverts, UM3345 tableau 8). D14 et D15 le sont. GND : CN6, trou marqué 7.

## 4. Règles de câblage

- Fils d'alimentation des servos **courts et de bonne section** ; fils de signal à part.
- Le câble entre la RA4E2 et la carte d'adaptation reste court (quelques dizaines de cm) : à 1 Mbit/s, les fronts doivent rester propres. Vérifier à l'analyseur logique.
- Câbles du bras attachés le long des segments, avec assez de mou aux articulations pour **toute** leur course (vérifier à la main, bras relâché).
- L'arrêt d'urgence est à portée de main, du côté où tu te tiens.
- Vérifier les **niveaux logiques** de la carte d'adaptation avant de la brancher sur la RA4E2 (3,3 V attendus côté UART).

## 5. Choix des broches et calculs

**Méthode de choix des broches (PO-2)**
1. Lister dans le manuel de la FPB-RA4E2 les SCI disponibles sur les connecteurs (Arduino, Pmod).
2. En choisir deux : un pour le bus servos, un pour la liaison WB09KE. La console n'en utilise aucun (SEGGER RTT).
3. Une entrée ADC libre pour `V_SERVO`, deux GPIO pour les signaux de debug.
4. Reporter le choix dans le tableau du § 3 et dans la configuration FSP.

La RA4E2 n'a que **deux SCI** : SCI0 et SCI9, chacun avec 16 octets de tampon matériel. SCI0 sert à la liaison, SCI9 au bus servos. SCI0 sort aussi sur le Pmod 2 et SCI9 sur le Pmod 1 : ne rien brancher d'autre sur ces deux connecteurs. Broches confirmées par le manuel de la carte (R20UT5148, tableau 8 et figure 13) ; SCI0 essayé sur la carte.

**Pont E33** : P109 (D11) est aussi reliée à la sonde de débogage par le pont E33, fermé d'origine (TDO, manuel § 4). La sonde ne gêne pas : l'essai `bus boucle` ([mode d'emploi](../firmware/ra4e2/README.md)) a réussi le 23/12/2026 avec E33 fermé et le débogueur branché. Ne pas couper E33.

**Diviseur de tension `V_SERVO`**

```
V_adc = V_servo × 3,3 k / (10 k + 3,3 k) = V_servo × 0,248
```

| V_servo | V_adc |
|---|---|
| 2,2 V (seuil d'arrêt d'urgence) | 0,55 V |
| 6,0 V (seuil de sous-tension) | 1,49 V |
| 7,4 V (nominal) | 1,84 V |
| 13,3 V (limite) | 3,30 V |

L'entrée ADC garde une large marge, même en cas d'erreur d'alimentation. Le condensateur de 100 nF filtre les parasites des servos. Seuil d'arrêt d'urgence : V_servo < 30 % de la tension nominale, soit environ 2,2 V.

**Montage** : 10 kΩ entre la sortie de l'arrêt d'urgence et A0 ; 3,3 kΩ entre A0 et GND ; 100 nF entre A0 et GND, près de la carte. Alimenter la RA4E2 avant les servos.

**Référence de l'ADC** : VREFH0, reliée au 3,3 V de la carte par le pont E16, fermé d'origine (manuel de la carte). Conversion sur 12 bits, moyenne matérielle de 4 : un pas vaut 3,2 mV côté servos. L'erreur vient surtout des résistances : avec des 5 %, jusqu'à environ 8 % sur la tension, soit 0,6 V à 7,4 V. Prendre des résistances à 1 %, ou comparer à l'affichage de l'alimentation.

**Budget du bus** : voir la [doc 07 § 6](07-bus-servos.md#6-budget-temporel) (≈ 1,6 ms par cycle de 10 ms).

## 6. Documents de référence

- Manuel utilisateur de la FPB-RA4E2 et manuel matériel du RA4E2 (SCI : modes, calcul du débit, interruption `TEND`)
- Manuel utilisateur de la NUCLEO-WB09KE (connecteurs, port série du ST-LINK)
- Documentation Feetech STS3215 : table mémoire, protocole, courant de blocage
- Dépôt SO-ARM100 / SO-ARM101 (TheRobotStudio) : nomenclature, modèle URDF, instructions de montage
- Documentation de la carte d'adaptation (Waveshare *Bus Servo Adapter (A)* ou celle du kit)
