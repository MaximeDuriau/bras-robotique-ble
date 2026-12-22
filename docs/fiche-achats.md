# Fiche d'achats

| Version | Date |
|---|---|
| 0.2 | 18/12/2026 — bras robotique SO-ARM101 |
| 0.1 | 16/12/2026 — moteur DC (abandonné) |

Tu as déjà les deux cartes (**FPB-RA4E2** et **NUCLEO-WB09KE**). Voici tout le reste.

> Les prix sont des **ordres de grandeur non vérifiés** : regarde les prix actuels avant de commander. Le bras et ses servos représentent l'essentiel du budget.

> **Si tu as déjà acheté le matériel du moteur** (moteur à encodeur, DRV8871, INA219) : garde-le. L'analyseur logique sert encore. L'alimentation 12 V, en revanche, **ne doit pas** alimenter les servos 7,4 V choisis. Le reste pourra servir à un autre projet.

---

## 1. Achat en deux étapes

Le matériel s'achète en **deux fois**, pour limiter la dépense de départ :

| Étape | Quand | Sert à | Budget indicatif |
|---|---|---|---|
| **1 — Banc de test** | Maintenant | Phases 0 et 1 : pilote du bus, cycle de commande, trajectoires synchronisées, machine à états, arrêt d'urgence, avec **2 servos posés sur la table** | **50 à 70 €** |
| **2 — Bras complet** | Avant la phase 2 (cinématique) | Les 4 servos restants et la mécanique du SO-ARM101 | 80 à 150 € |

> **Règle d'or** : les 2 servos de l'étape 1 seront **réutilisés dans le bras**. Ils doivent donc être exactement de la même référence que les 4 suivants (même tension, même rapport de réduction, voir § 2). Note la référence exacte à l'achat, pour racheter la même à l'étape 2.

### Étape 1 — Banc de test (maintenant)

| Priorité | Article | Qté | Prix indicatif | À chercher avec |
|---|---|---|---|---|
| 🔴 Indispensable | Servo Feetech **STS3215M, 1:345, 7,4 V** | **2** | 30–40 € | `STS3215 1:345` |
| 🔴 Indispensable | Carte d'adaptation de bus servos, avec entrée UART | 1 | 5–12 € | `Waveshare Bus Servo Adapter (A)` |
| ✅ Achetée | Alimentation de laboratoire réglable, **réglée à 7,4 V**, 5 A minimum | 1 | 40–60 € | Voir § 2 |
| 🔴 Indispensable | Bouton d'arrêt d'urgence coup de poing, contact NF | 1 | 5–10 € | `bouton arrêt d'urgence NC 22mm` |
| 🔴 Indispensable | Condensateur 1000 µF (25 V ou plus) | 1 | 1–2 € | `condensateur 1000uF 25V` |
| 🔴 Indispensable | Résistances 10 kΩ et 3,3 kΩ, condensateur 100 nF | 1 lot | 1–3 € | Souvent dans le kit Elegoo |
| 🟠 Fortement conseillé | Analyseur logique 8 voies 24 MHz | 1 | 8–15 € | `logic analyzer 24MHz 8CH` |

L'alimentation, la carte d'adaptation et le bouton d'arrêt d'urgence servent aussi pour le bras complet : rien n'est perdu.

**Astuce banc de test** : visse chaque servo sur une petite planche (ou fixe-le avec un serre-joint) et ajoute un bras de servo avec une marque, pour voir les angles. Pas besoin de pièces imprimées.

### Étape 2 — Bras complet (avant la phase 2)

| Priorité | Article | Qté | Prix indicatif | À chercher avec |
|---|---|---|---|---|
| 🔴 Indispensable | Servos STS3215, **même référence** qu'à l'étape 1 | **4** | 60–80 € | Même référence |
| 🔴 Indispensable | Pièces imprimées du SO-ARM101 suiveur (si tu n'imprimes pas toi-même) | 1 | 30–60 € | `SO-ARM101 3D printed parts` |
| 🟠 Si absents | Serre-joints (fixation du bras à la table) | 2 | 5–10 € | — |
| 🟢 Optionnel | Module INA226 + shunt 10 mΩ (mesure de courant, V4) | 1 | 4–8 € | `INA226 module` |
| 🟢 Pour la démo | Feutres, gobelets en plastique, papier millimétré | — | 0–5 € | — |

**Budget total** des deux étapes : environ **150 à 230 €**, à peine plus qu'en une fois.

> **Uniquement le bras « follower »** : les kits sont souvent vendus pour la **paire** maître + suiveur (12 servos). Le maître (*leader*) ne sert qu'à la téléopération, hors du périmètre : n'achète que les servos du suiveur.

---

## 2. Points à vérifier sur les annonces

### Servos STS3215

- **Référence choisie** : **Feetech STS3215M, réduction 1:345**, la variante la plus puissante, recommandée pour les articulations porteuses et les bras suiveurs. Les 6 servos du bras doivent être **identiques**.
- **Fiche du vendeur, à 7,4 V** : couple de blocage 19,5 kg·cm, 0,192 s/60° (environ 52 tr/min à vide), plage 6 à 7,4 V, courant à vide 150 mA, courant de blocage 2,5 A, température de fonctionnement -20 à +60 °C, 55 g.
- **À éviter** : la variante 1:147, plus rapide mais trop faible (14,4 kg·cm) pour l'épaule et le coude.
- **Câbles** : un câble 3 fils par servo pour le chaînage.

### Alimentation

- **Choix retenu : alimentation de laboratoire réglable** (achetée le 18/12/2026), réglée à **7,4 V**. La limitation de courant protège pendant la mise au point : environ 3 A sur le banc de 2 servos, 5 A avec le bras complet. Liaison vers la carte d'adaptation par son bornier à vis, ou par un câble vers un jack 5,5 × 2,1 mm.
- **Avant chaque branchement du bus** : vérifier la tension affichée. Un bouton tourné par erreur vers 12 V détruit les servos. Verrouiller les boutons si l'alimentation le permet.
- **Pas de 5 V** : sous le minimum de 6 V de la fiche, même si certains kits l'utilisent. **Jamais de 12 V** : ça détruirait les servos.
- **Pourquoi 5 A** : un servo bloqué tire 2,5 A. Sur le banc, 2 servos bloqués en même temps tirent 5 A. Avec le bras complet, les 6 servos ne bloquent jamais tous à la fois.

### Carte d'adaptation

- Elle doit avoir une **entrée UART** (broches TX / RX) en plus de l'USB : c'est par là que la RA4E2 se branchera. L'USB servira au réglage initial des servos depuis le PC.
- Niveaux logiques côté UART : 3,3 V attendus (à vérifier dans sa documentation).
- Sa tension d'entrée doit correspondre à celle des servos.

### Pièces imprimées

- Vérifier que le lot correspond au **SO-ARM101** (et pas au SO-ARM100, aux pièces légèrement différentes) et qu'il contient le bras **suiveur** complet, pince comprise.
- Si tu imprimes toi-même : PLA, réglages donnés dans le dépôt officiel. Un fablab peut aider.

---

## 3. Où acheter

| Source | Pour quoi | Remarques |
|---|---|---|
| Revendeurs officiels du projet (Seeed Studio, Waveshare…) | Kits servos, pièces imprimées, carte d'adaptation | Kits cohérents, documentation à jour |
| AliExpress | Servos, carte d'adaptation, bouton d'urgence | Moins cher, livraison plus longue, vérifier la réduction 1:345 et la tension 7,4 V |
| Amazon, revendeurs d'électronique | Bouton d'urgence, condensateurs, serre-joints | Livraison rapide |
| Fablab local | Impression des pièces | Souvent peu coûteux |

---

## 4. Contrôles à la réception

1. Compter : les servos (2 à l'étape 1, 4 à l'étape 2), **tous de la même référence**, les câbles, la visserie, les pièces.
2. Lire la référence et la tension sur chaque servo, et les comparer à l'alimentation.
3. Avant de monter le bras : brancher **un servo à la fois** sur la carte d'adaptation en USB, et vérifier qu'il répond au PING (outil `tools/servo-setup/`, ou logiciel Feetech). Attribuer son ID (1 à 6) et le noter sur le servo.
4. Faire tourner chaque servo de quelques degrés à vide : pas de bruit anormal ni de point dur.
5. Seulement ensuite : monter le bras en suivant les instructions du dépôt SO-ARM101.

---

## 5. Liste de contrôle

**Étape 1**
- [ ] 2 × STS3215M 1:345, 7,4 V (vendeur et référence exacte : ________________ )
- [ ] Carte d'adaptation avec entrée UART
- [x] Alimentation de laboratoire réglable (7,4 V, 5 A minimum)
- [ ] Bouton d'arrêt d'urgence NF
- [ ] Condensateur 1000 µF, résistances 10 kΩ et 3,3 kΩ, condensateur 100 nF
- [ ] Analyseur logique

**Étape 2**
- [ ] 4 × STS3215, même référence qu'à l'étape 1
- [ ] Pièces imprimées (achetées ou imprimées)
- [ ] Serre-joints
- [ ] (Option) Module INA226
