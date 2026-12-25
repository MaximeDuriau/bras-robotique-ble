# Carte V1 : alimentation et bus servos

**État : schéma en brouillon, rien n'est fabriqué ni essayé.** Une seule prise 24 V alimente les servos et les deux cartes.

- [carte-v1.pdf](carte-v1.pdf) : le schéma à lire
- `carte-v1.kicad_pro` : le projet, à ouvrir avec KiCad 9
- [composants.csv](composants.csv) : la liste des composants, avec référence fabricant et code LCSC

## Choix

| Bloc | Choix | Pourquoi |
|---|---|---|
| Entrée | Bloc secteur externe certifié, 24 V 5 A | Pas de 230 V sur la carte |
| Servos | LM5146, 7,21 V, 10 A | 7,29 V au pire (tolérances du LM5146 et du pont), sous le maximum de 7,4 V |
| Cartes | Module TSR 1-2450, 5 V 1 A | Chaque carte garde son propre régulateur 3,3 V |
| Arrêt d'urgence | Contact NF en série sur le 24 V des servos | Coupe sans logiciel ; les cartes restent allumées |
| Surtension | TL431 + thyristor, vers 8,3 V (8,1 à 8,5 V) | Protège les servos si le convertisseur tombe en panne |
| Bus | 74LVC2G241, direction par `BUS_DIR` sur D2 (P105) | Pas d'écho : la réception est coupée pendant l'émission |
| Courant | INA226 et shunt de 5 mΩ, I2C sur P100 / P101 | Mesure du courant total |
| Sorties servos | 6 connecteurs, un par servo | 1,7 A chacun à 10 A au total ; 3 A admis par contact en AWG 22 |

## Calculs du convertisseur

Base : fiche TI du LM5145 (SNVSAI4B), exemple 2 (12 V, 10 A, 400 kHz). Le LM5146 a les mêmes broches et les mêmes réglages (fiche SNVSBV0A).

| Grandeur | Calcul | Résultat |
|---|---|---|
| Tension | 0,8 × (1 + 33 k / 4,12 k) | 7,21 V |
| Ondulation dans L1 | 7,21 × (1 − 7,21 / 24) / (4,7 µH × 400 kHz) | 2,7 A |
| Limite de courant | 470 Ω × 200 µA / 8,3 mΩ + 2,7 / 2 | environ 12,7 A |
| Mise en marche, arrêt | R6 = 200 k, R7 = 12,7 k | 20,1 V, 18,1 V |
| Stabilité | Marge de phase, sortie de 100 à 200 µF céramique, avec ou sans 1000 µF (15 à 100 mΩ) | 57° au moins, coupure entre 14 et 74 kHz |

Ce sont des calculs, pas des mesures. La limite de courant dépend de la résistance de Q3 : elle varie d'une carte à l'autre.

## Achat

Prix et stocks relevés le 24 décembre 2026, hors port et taxes. Ils changent vite : à revérifier avant de commander.

| Quoi | Où | Prix |
|---|---|---|
| Composants d'une carte | LCSC, tous en stock, sauf U1 | environ 29 $, ou 54 $ avec les quantités minimales |
| U1, TSR 1-2450 (compris ci-dessus) | Farnell, Mouser ou DigiKey | environ 6 $ |
| Bloc secteur Mean Well GST120A24-P1M, 24 V 5 A | Farnell, Bürklin | de 40 à 80 € selon le vendeur |

Non compris : circuit imprimé, bouton d'arrêt d'urgence, cordon secteur, câbles.

Pièces changées faute de stock chez LCSC :

| Repère | Avant | Maintenant | Effet |
|---|---|---|---|
| U2 | LM5145 | LM5146RGYR | Aucun, mêmes broches |
| Q2, Q3 | CSD18563Q5A | CSD18534Q5A | Un peu plus de pertes ; R14 et C13 recalculés |
| L1 | XAL1060-472ME | SRP1265A-4R7M (13,5 A, saturation 28 A) | Aucun |
| R16 | WSK2512 à 4 bornes | WSL2512 à 2 bornes, sur l'empreinte à 4 plages | Mesure de courant un peu moins précise |
| D7 | PESD5V0L1UL | PESD5V0S1UL | Aucun attendu à 1 Mbit/s |

Le fusible F1 passe de 6,3 à 5 A. À pleine puissance, la carte prend environ 3,5 A sur le 24 V. La fiche conseille de ne pas dépasser 75 % du calibre en continu, soit 3,75 A : la marge est faible.

## À savoir

- **Au-delà de la limite de courant, le LM5146 se coupe un instant : les servos redémarrent sans couple et le bras tombe.** Le logiciel doit donc limiter le couple avant.
- **Logiciel à modifier** : `app/bus_sci.c` doit mettre `BUS_DIR` à 1 avant d'émettre et à 0 sur `TEND`. La mesure INA226 est à écrire (facultative). `V_SERVO` ne change pas.
- **Nucleo** : 5 V sur CN3-6, cavalier JP1 en [7-8] (UM3345, § 7.1.3). Ne pas toucher à SB22 ni à SW1.
- **FPB-RA4E2** : 5 V sur le connecteur J10 de cette carte (pas le J10 de la carte V1), protégé contre le retour de courant (manuel, § 5.1.1.2).

## À vérifier avant de fabriquer

1. Courant réel de 2 servos, à vide, en charge et bloqués.
2. Connecteur des servos : modèle et ordre des broches (1 GND, 2 V+, 3 DATA).
   Section des fils : la fiche Molex donne 3 A par contact en AWG 22, 2,5 A en AWG 24 et 2 A en AWG 26. Un servo bloqué tire 2,5 A : prendre de l'AWG 22.
3. Niveau logique du bus : les servos doivent accepter 3,3 V.
4. Tension maximale supportée par les servos, à comparer au seuil de 8,3 V.
5. Bouton d'arrêt d'urgence : pouvoir de coupure en 24 V continu.
6. Perçage de D6 : ses pattes font jusqu'à 0,9 × 0,7 mm (1,14 mm en diagonale), l'empreinte KiCad perce à 1,1 mm. Passer à 1,2 ou 1,3 mm au routage.
7. Déclenchement de D6 : la fiche limite la montée du courant à 50 A/µs. La décharge des condensateurs de sortie peut la dépasser. À mesurer sur le prototype.
8. Échauffement de Q2, Q3, L1 et D6. Q3 perd environ 1 W à 10 A : prévoir une large surface de cuivre.

## Pièces comparées à leur fiche

| Pièces | Comparé | Résultat |
|---|---|---|
| U1, U3, U4, U5, Q1, Q4, D2, D6, D7 | Broches et boîtier | Conforme, sauf le perçage de D6 (point 6) |
| U2, Q2, Q3 | Broches | Conforme |
| F1, J2, L1, J1 | Dimensions | Conforme |
| J5 à J10 | Dimensions et courant | Conforme avec des fils AWG 22 (point 2) |
| R16 | Dimensions et puissance | Chaque borne couvre bien ses deux plages ; 0,5 W à 10 A pour 1 W admis |

Les autres pièces (résistances, condensateurs, LED, D1, J3, J4) n'ont pas été comparées une par une.
