# Fiche d'achats

| Version | Date |
|---|---|
| 0.1 | 16/12/2026 |

Tu as déjà les deux cartes (**FPB-RA4E2** et **NUCLEO-WB09KE**). Voici tout le reste.

> Les prix sont des **ordres de grandeur** : ils varient beaucoup selon le vendeur et le délai de livraison.

---

## 1. Le panier en un coup d'œil

| Priorité | Article | Qté | Prix indicatif | À chercher avec |
|---|---|---|---|---|
| 🔴 Indispensable | Moteur 12 V à réducteur avec encodeur | 1 | 12–18 € | `JGA25-370 12V encoder` |
| 🔴 Indispensable | Module driver de moteur DRV8871 | 1 | 5–12 € | `DRV8871 module` |
| 🔴 Indispensable | Module capteur de courant INA219 | 1 (2 conseillé) | 3–5 € | `INA219 module I2C` |
| 🔴 Indispensable | Alimentation 12 V, 2 A minimum, jack 5,5 × 2,1 mm | 1 | 8–12 € | `alimentation 12V 2A jack 5.5x2.1` |
| 🔴 Indispensable | Adaptateur jack femelle vers bornier à vis | 1 | 1–2 € | `DC jack femelle bornier 5.5x2.1` |
| 🔴 Indispensable | Condensateurs électrolytiques 470 µF, 25 V ou plus | 1 (lot) | 1–3 € | `condensateur 470uF 25V` |
| 🟠 Fortement conseillé | Analyseur logique 8 voies 24 MHz | 1 | 8–15 € | `logic analyzer 24MHz 8CH` |
| 🟠 Si tu n'en as pas | Fer à souder + étain | 1 | 20–40 € | — |
| 🟠 Si tu n'en as pas | Multimètre | 1 | 15–25 € | — |
| 🟢 Optionnel | Support de moteur + moyeu + roue ou disque | 1 | 3–8 € | `JGA25 bracket`, `moyeu 4mm` |
| 🟢 Optionnel | Connecteurs à levier (type Wago 221) | 5–10 | 3–6 € | `connecteur levier 221` |
| 🟢 Optionnel | Planche de montage (bois ou plexi) | 1 | 0–5 € | — |

**Budget** :
- **Indispensable** : environ 30 à 50 €
- **Avec l'analyseur logique** : environ 40 à 60 €
- **Ajouter** le fer à souder et le multimètre si tu n'en as pas.

---

## 2. Détail article par article

### 🔴 Moteur JGA25-370 avec encodeur

C'est la pièce la plus importante : elle fixe la vitesse maximale, le courant et la précision de la mesure.

**Ce qu'il faut choisir**
- Tension : **12 V**
- **Avec encodeur** à effet Hall, 2 voies (A et B). L'annonce parle souvent de « Hall encoder » ou « AB phase ».
- **Vitesse de sortie entre 150 et 300 tr/min** à 12 V (les vendeurs proposent plusieurs vitesses : prends celle qui s'en rapproche le plus).
  - Trop lent (< 100 tr/min) : la régulation est peu visible sur la vidéo.
  - Trop rapide (> 600 tr/min) : peu de couple, et l'arbre tourne trop vite pour le freiner proprement en test.

**À vérifier sur l'annonce**
- L'encodeur fonctionne en **3,3 V** (souvent indiqué « 3,3–5 V »). C'est important : en 3,3 V, ses sorties sont directement compatibles avec la RA4E2.
- Le **câble** est fourni (6 fils : 2 pour le moteur, 4 pour l'encodeur).
- **Note le rapport de réduction et le nombre d'impulsions par tour de l'encodeur** (souvent 11). Ces deux valeurs servent à calculer la vitesse (point ouvert PO-1).

### 🔴 Module driver DRV8871

Il commande le moteur dans les deux sens à partir de deux signaux PWM de la RA4E2.

**Ce qu'il faut choisir**
- Un module (*breakout*) DRV8871, avec bornier à vis pour le moteur et l'alimentation.
- Le module Adafruit est une valeur sûre. Les clones génériques fonctionnent aussi.

**À vérifier**
- Tension moteur acceptée : 6,5 à 45 V (le 12 V est donc bien dans la plage).
- La **valeur de la résistance de limitation de courant** (ILIM) montée sur le module : c'est elle qui fixe la protection matérielle (voir la doc 05 § 6).

**Alternative** : un module Pololu à base de DRV8876 (plus cher, très bien documenté). Évite les vieux modules L298N : ils chauffent beaucoup et perdent environ 2 V.

### 🔴 Module INA219

Il mesure le courant et la tension du moteur, en I²C.

**À vérifier** : la résistance de mesure (*shunt*) est de **0,1 Ω**, souvent marquée `R100` sur le module. Elle permet de mesurer jusqu'à environ 3,2 A.

**Conseil** : prends-en 2. C'est très peu cher, et ça permet de continuer si tu en abîmes un.

### 🔴 Alimentation 12 V

- **12 V continu, 2 A minimum** (3 A si l'écart de prix est faible).
- Jack 5,5 × 2,1 mm, **centre positif** (le cas le plus courant, mais vérifie le petit symbole sur l'étiquette).
- Avec l'adaptateur jack femelle vers bornier à vis, tu branches proprement le `+` et le `−` sans couper le câble.

### 🔴 Condensateur 470 µF

- Électrolytique, **25 V minimum** (35 V c'est encore mieux) pour un circuit en 12 V.
- Il se place au plus près du driver, entre `VM` et `GND`, pour absorber les pics de courant du moteur.
- **Attention à la polarité** : la patte la plus courte et la bande blanche sur le boîtier marquent le `−`.
- Il est vendu par lots : prends un petit lot ou un assortiment.

### 🟠 Analyseur logique

C'est l'outil qui fera passer le projet de « ça a l'air de marcher » à « j'ai mesuré que ça marche ». Il sert à :
- vérifier que la boucle de régulation tourne bien toutes les 1 ms (EP-01, EP-02) ;
- décoder les trames UART entre les deux cartes et les échanges I²C avec l'INA219 ;
- obtenir des captures d'écran pour le portfolio.

**À choisir** : un modèle « 8 voies 24 MHz » compatible **PulseView / sigrok** (logiciel gratuit).

### 🟠 Fer à souder et multimètre

- **Les modules INA219 et DRV8871 sont souvent livrés avec les barrettes de broches non soudées.** Sans fer à souder, tu ne pourras pas les brancher sur la plaque d'essai. Un fer de base avec un peu d'étain suffit.
- **Le multimètre** sert à vérifier les tensions avant chaque mise sous tension, à mesurer le courant du moteur et à valider les mesures de l'INA219 (EF-03).

### 🟢 Optionnel

- **Support de moteur + moyeu + roue ou disque** : le moteur est fixé et la rotation se voit bien sur la vidéo. Vérifie le diamètre de l'arbre (souvent 4 mm avec un méplat).
- **Connecteurs à levier** : plus fiables que la plaque d'essai pour les fils de puissance 12 V.
- **Planche de montage** : tout fixer dessus (cartes, driver, moteur) donne un banc propre et beaucoup plus présentable en photo.

---

## 3. Ce que tu as sans doute déjà (kit Elegoo)

À vérifier dans ta boîte avant de commander :

- Plaque d'essai (*breadboard*)
- Fils Dupont mâle-mâle, mâle-femelle et femelle-femelle
- Assortiment de résistances
- Câbles USB : il faut un câble **de données** (pas seulement de charge) adapté au connecteur de **chaque** carte.

---

## 4. Où acheter

| Type de boutique | Avantages | Inconvénients | Idéal pour |
|---|---|---|---|
| AliExpress et équivalents | Le moins cher | 1 à 3 semaines de livraison, qualité variable | Moteur, INA219, analyseur logique, condensateurs |
| Amazon | Livraison rapide | Plus cher, annonces parfois floues | Alimentation, fer à souder, multimètre |
| Boutique française d'électronique | Rapide, fiable, bon conseil | Choix plus limité | Modules de marque (Adafruit, Pololu) |
| Distributeur professionnel (Mouser, Farnell, DigiKey) | Pièces d'origine garanties | Port payant pour les petites commandes | Si tu regroupes une commande plus grosse |

**Stratégie conseillée** :
- **Commande tout de suite les articles qui viennent de loin** (moteur, INA219, analyseur), puisque ce sont les plus longs à arriver.
- Pendant l'attente, tu peux avancer sur le code `firmware/common/` et ses tests, qui n'ont besoin d'aucune carte (plan de développement, phase 0).

---

## 5. À la réception : premiers contrôles

1. **Noter les références exactes** du moteur (rapport de réduction, impulsions par tour de l'encodeur, courant nominal), puis fermer le point ouvert **PO-1** dans le cahier des charges.
2. **Moteur seul** : le brancher directement sur le 12 V quelques secondes. Il doit tourner, puis tourner dans l'autre sens si tu inverses les deux fils.
3. **Courant à vide** : le mesurer au multimètre (en série) et le noter.
4. **Encodeur** : l'alimenter en 3,3 V, tourner l'arbre à la main et vérifier (multimètre ou analyseur) que les voies A et B passent bien entre 0 et 3,3 V.
5. **Souder** les barrettes de broches des modules.
6. **INA219** : faire un scan du bus I²C depuis la RA4E2. Le module doit répondre à l'adresse `0x40` (adresse par défaut).
7. **Analyseur logique** : installer PulseView et le tester sur un signal connu, par exemple la LED qui clignote.

---

## 6. Liste à cocher

- [ ] Moteur JGA25-370 12 V avec encodeur (150–300 tr/min)
- [ ] Module DRV8871
- [ ] Module INA219 (×2)
- [ ] Alimentation 12 V 2 A, jack 5,5 × 2,1 mm
- [ ] Adaptateur jack femelle vers bornier
- [ ] Condensateurs 470 µF, 25 V ou plus
- [ ] Analyseur logique 8 voies 24 MHz
- [ ] Fer à souder + étain (si besoin)
- [ ] Multimètre (si besoin)
- [ ] Support + moyeu + roue (optionnel)
- [ ] Connecteurs à levier (optionnel)
