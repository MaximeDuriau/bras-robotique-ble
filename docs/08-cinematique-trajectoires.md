# 08 — Cinématique et trajectoires

| Version | Date | Statut |
|---|---|---|
| 0.1 | 18/12/2026 | Brouillon — dimensions du bras à relever (PO-7) |
| 0.2 | 19/12/2026 | Dimensions tirées du modèle URDF (à vérifier au pied à coulisse) ; cinématique et butées implémentées |

Tout ce document est implémenté dans `firmware/ra4e2/robot/` (C pur, sans FSP) et **testé sur PC**.

## 1. Modèle du bras

Le SO-ARM101 a 5 articulations et une pince. Les noms entre parenthèses sont ceux du projet SO-ARM / LeRobot.

| N° | Articulation | Axe | Rôle |
|---|---|---|---|
| 1 | Base (*shoulder_pan*) | Vertical | Oriente tout le bras (lacet) |
| 2 | Épaule (*shoulder_lift*) | Horizontal | Lève le bras |
| 3 | Coude (*elbow_flex*) | Horizontal | Plie l'avant-bras |
| 4 | Poignet, flexion (*wrist_flex*) | Horizontal | Incline l'outil (tangage) |
| 5 | Poignet, rotation (*wrist_roll*) | Axe de l'outil | Tourne l'outil (roulis) |
| 6 | Pince (*gripper*) | — | Ouvre et ferme |

Les articulations 2, 3 et 4 tournent dans un même **plan vertical**, que la base fait pivoter. C'est ce qui rend la cinématique inverse calculable de façon exacte (analytique), sans méthode itérative.

**Dimensions** (PO-7) — à relever dans les fichiers du dépôt SO-ARM100 (modèle URDF), puis à vérifier au pied à coulisse :

| Symbole | Signification |
|---|---|
| `h0` | Hauteur de l'axe de l'épaule au-dessus de la table |
| `L1` | Distance épaule → coude |
| `L2` | Distance coude → poignet |
| `L3` | Distance poignet → pointe de l'outil (centre de la pince ou pointe du feutre) |
| `d1`, `d2`… | Éventuels décalages entre les axes (le bras du SO-ARM n'est pas parfaitement droit) : à intégrer comme angles fixes ajoutés à q2 et q3 |

**Valeurs du modèle URDF** `Simulation/SO101/so101_new_calib.urdf` du dépôt SO-ARM100. Elles sont calculées en enchaînant toutes les transformations du fichier ; la pointe de l'outil est `gripper_frame_link`. Elles sont dans `CINE_GEOMETRIE_SO101` :

| `h0` | `r0` (épaule décalée de l'axe de base) | `L1` | `L2` | `L3` |
|---|---|---|---|---|
| 116,6 mm | 30,4 mm | 116,0 mm | 135,0 mm | 159,4 mm |

- **Plan du bras** : les axes 2 à 4 sont parallèles, et l'outil reste dans le plan vertical qui contient l'axe de base (écart 0,01 mm). Le modèle plan est donc exact.
- **Segments coudés** : chaque segment est pris comme la **droite qui relie deux axes**. Les pièces sont coudées, mais cela n'a pas d'importance si le calibrage aligne ces droites. Si le gabarit fixe une autre pose, la différence va dans les décalages `d1`, `d2`, `d3`.
- **Sens de rotation dans l'URDF** : l'axe 1 pointe vers le bas, et les axes 2 à 4 tournent vers le bas quand l'angle augmente. Dans la convention de ce document, leur sens vaut donc −1. Ce point sera vérifié au calibrage (§ 5).
- **Butées de l'URDF** : elles sont données dans le repère de son zéro, différent du nôtre. Elles ne sont pas reprises : les butées sont relevées au calibrage.

**Conventions**
- Repère de base : origine au pied de l'axe 1, sur la table ; x vers l'avant, y vers la gauche, z vers le haut.
- Angles en radians dans les calculs, en 0,1° sur les liaisons.
- q2, q3, q4 sont mesurés depuis l'horizontale, positifs vers le haut. Angle 0 de toutes les articulations = bras tendu à l'horizontale vers l'avant, outil dans l'axe.

## 2. Cinématique directe

Dans le plan vertical du bras, avec `r` la distance horizontale à l'axe de base :

```
r = L1·cos(q2) + L2·cos(q2 + q3) + L3·cos(q2 + q3 + q4)
z = h0 + L1·sin(q2) + L2·sin(q2 + q3) + L3·sin(q2 + q3 + q4)

x = r·cos(q1)
y = r·sin(q1)
tangage = q2 + q3 + q4
roulis  = q5
```

Utilisée pour la télémétrie de pose (5 Hz), la vue 3D de la page web (même formule portée en JavaScript) et la vérification de la cinématique inverse.

## 3. Cinématique inverse

Entrée : pose (x, y, z, tangage φ, roulis). Sortie : q1 à q5, ou `HORS_ATTEINTE`.

```
1. q1 = atan2(y, x)                         (si x et y ≈ 0 : garder q1 actuel, singularité)
2. r  = √(x² + y²)
3. Point du poignet :
     rw = r − L3·cos(φ)
     zw = z − h0 − L3·sin(φ)
4. c3 = (rw² + zw² − L1² − L2²) / (2·L1·L2)
   si |c3| > 1 : HORS_ATTEINTE (trop loin ou trop près)
5. q3 = −acos(c3)                            (solution « coude en haut »)
6. q2 = atan2(zw, rw) − atan2(L2·sin(q3), L1 + L2·cos(q3))
7. q4 = φ − q2 − q3
8. q5 = roulis
9. Vérifier les butées de q1 à q5 : sinon HORS_ATTEINTE
```

**Mise en œuvre** (`robot/cinematique.c`, `robot/butees.c`) :
- **Décalage de l'épaule** : `r0` est retiré de r à l'étape 3 (`rw = r − r0 − L3·cos φ`).
- **Base indéterminée** : si l'outil est à moins de 1 mm de l'axe de base, q1 garde sa valeur actuelle. r est alors la projection de (x, y) sur la direction de q1.
- **Bras tendu** : un cosinus qui dépasse 1 de moins de 1e-5 (moins de 1 µm au-delà de la portée) est ramené à 1. Sans cette marge, l'arrondi du float rendrait le bras tendu inaccessible, et `acosf` donnerait NaN.
- **Angles ramenés dans [−π, π]**. Une pose non finie (NaN, infini) est refusée.
- **Butées** : `cine_inverse_butees` enchaîne la cinématique inverse, la conversion en 0,1° et le contrôle des butées. Bornes comprises, une cible hors butées est refusée (`HORS_ATTEINTE`) et rien n'est écrit.

- **5 articulations seulement** : l'outil ne peut pas prendre n'importe quelle orientation. Son lacet est imposé par la base (q1) ; seuls le tangage et le roulis sont libres.
- On garde **toujours** la solution « coude en haut » : jamais de bascule d'une solution à l'autre en cours de mouvement.
- Calcul en `float` (FPU simple précision du Cortex-M33) avec `sinf`, `cosf`, `atan2f`, `acosf`. Options de compilation `-Wdouble-promotion` et `-fsingle-precision-constant` pour éviter tout calcul en `double`, très lent sans FPU double.

## 4. Trajectoires

### 4.1 Mouvement articulaire synchronisé (EF-03)

Profil **quintique** (« minimum jerk ») : vitesse et accélération nulles au départ et à l'arrivée, donc pas d'à-coup.

```
τ = t / T                       (0 ≤ τ ≤ 1)
s(τ) = 10τ³ − 15τ⁴ + 6τ⁵
q_i(t) = q_i,départ + Δq_i · s(τ)        pour chaque articulation i
```

Toutes les articulations partagent la même durée `T` : elles arrivent **ensemble**.

| Grandeur | Valeur maximale |
|---|---|
| Vitesse de l'articulation i | 1,875 · \|Δq_i\| / T |
| Accélération de l'articulation i | 5,77 · \|Δq_i\| / T² |

**Durée minimale** (utilisée si `duree` = 0, et pour refuser une durée trop courte) :

```
T_min = max sur i de ( 1,875·|Δq_i| / v_max ,  √(5,77·|Δq_i| / a_max) )
```

### 4.2 Mouvement cartésien en ligne droite (EF-09)

```
p(t) = p_départ + (p_arrivée − p_départ) · s(τ)       (x, y, z, tangage, roulis)
q(t) = IK(p(t))                                        à chaque cycle de 10 ms
```

Avant de démarrer, la tâche `planification` vérifie **tout le trajet** : 50 points répartis sur la ligne passent par la cinématique inverse. Un seul point inaccessible ou hors butées → `HORS_ATTEINTE`. Pendant le mouvement, si l'écart entre deux cycles consécutifs dépasse la vitesse articulaire max (approche d'une singularité), le mouvement est arrêté proprement.

**Mise en œuvre** (`robot/ligne.c`) :
- **Vérification du trajet** sur 51 points : le départ, l'arrivée et 49 points entre les deux. Le trajet est aussi refusé (`HORS_ATTEINTE`) dans deux cas :
  - **Le bras n'est pas coude en haut au départ.** La solution de la cinématique inverse doit retrouver les angles actuels à 0,2° près, sinon le premier cycle ferait un saut.
  - **Une articulation tourne de plus de 30° entre deux points voisins.** C'est le signe d'un passage par l'axe de la base, où la base ferait un demi-tour d'un coup.
- **Durée minimale** : la plus grande de trois bornes, arrondie à la milliseconde supérieure.
  - Vitesse de l'outil : 1,875 · distance / `v_max_cartesienne`.
  - Trajet articulaire du départ à l'arrivée (§ 4.1, avec `a_max`).
  - Vitesse des articulations le long du trajet : 1,875 × 50 × (plus grand écart d'une articulation entre deux points voisins) / `v_max_articulaire`. Près d'une singularité, les articulations tournent beaucoup plus vite que l'outil ne se déplace : cette borne ralentit le mouvement en conséquence.
- **Pendant le mouvement**, un écart de plus de 1,25 × `v_max_articulaire` × 10 ms entre deux cycles abandonne la droite (`interrompue`). La marge couvre la courbure du trajet entre deux points vérifiés. Une pose devenue inaccessible a le même effet.
- **Freinage après interruption** : la droite n'est plus suivie. Chaque articulation garde sa direction, ralentit de `a_max` et s'arrête si elle touche une butée. C'est le mieux qu'on puisse faire sans cinématique inverse valable.
- **Arrêt contrôlé** : on ralentit le temps comme au § 4.3, donc l'outil reste sur la droite. La vitesse de chaque articulation n'est pas connue d'avance : elle est estimée sur le dernier pas. Cette estimation a un pas de retard et dépassait `a_max` de 8 %. On vise donc 90 % de `a_max`.
- **Précision** : l'outil reste à moins de 0,1 mm de la droite pour les angles calculés. L'arrondi des consignes à 0,1° ajoute jusqu'à 0,4 mm au bout du bras.

### 4.3 Arrêt contrôlé (STOP, perte de liaison)

Plutôt que de calculer une nouvelle trajectoire, on **ralentit le temps** de la trajectoire en cours : le pas de temps ajouté à `t` à chaque cycle passe progressivement de 10 ms à 0, sur une durée qui respecte `a_max`. Le bras suit donc le même chemin, de plus en plus lentement, puis s'immobilise. Méthode simple, valable pour les trajets articulaires comme cartésiens.

**Mise en œuvre** (`robot/trajectoire.c`, § 4.1 et § 4.3) :
- **Vitesse d'écoulement du temps** : le pas ajouté à `t` vaut `k × 10 ms`. À chaque cycle, `k` baisse le plus possible, à une condition : la vitesse d'aucune articulation ne doit changer de plus de `a_max × 10 ms`. On peut toujours garder `k` : la trajectoire respecte `a_max` à elle seule, donc le freinage n'est jamais plus brusque que le mouvement lui-même. Le bras s'arrête en v / a_max environ, sur une distance proche de v² / (2·a_max).
- **Temps compté en ms dans un `float`** : ajouter 10 ms reste exact sur des millions de cycles, alors qu'ajouter 0,01 s accumulerait des erreurs d'arrondi.
- **Profil calculé depuis le bout le plus proche** : la seconde moitié vient de s(τ) = 1 − s(1 − τ), et la dérivée s'écrit 30·(τ(1 − τ))². En float, la forme développée n'est pas tout à fait croissante près de τ = 1 : le test l'a montré.
- **Durée minimale** arrondie à la milliseconde supérieure ; une durée plus courte est refusée (`HORS_LIMITES`, ES-11).
- **Butées** : ce module ne vérifie pas les butées, c'est à l'appelant de le faire.
- **Compilation** avec `-Wdouble-promotion` : le moindre calcul en `double` serait une erreur.

### 4.4 Pilotage manuel (jog)

À chaque cycle, la vitesse demandée est intégrée (articulaire, ou cartésienne puis IK), avec une rampe d'accélération. À l'approche d'une butée, la vitesse est réduite pour s'y arrêter en douceur. Sans nouveau `JOG` pendant 200 ms : décélération puis MAINTIEN (ES-04).

**Mise en œuvre** (`robot/jog.c`) :
- **Un axe à la fois**. Un ordre sur un autre axe ou un autre repère fait d'abord freiner l'axe en cours jusqu'à l'arrêt.
- **Rampe** : la vitesse change d'au plus `a_max` × 10 ms par cycle. En cartésien, x, y et z ont la même durée de mise en vitesse qu'en articulaire : accélération = `a_max` × `v_max_cartesienne` / `v_max_articulaire`.
- **Freinage exact en temps discret**. Depuis la vitesse m·dv (dv : baisse permise par cycle), la distance d'arrêt, ce cycle compris, vaut dv·10 ms·((n + 1)·m − n(n + 1)/2), avec n = ⌊m⌋. Le bras roule à la plus grande vitesse dont la distance d'arrêt tient avant la butée. Il freine donc d'exactement dv par cycle et s'arrête pile sur la butée, à vitesse exactement nulle, sans approche sans fin. La formule continue √(2·a·d) freinerait plus fort que `a_max` sur le dernier cycle.
- **Départ au-delà d'une butée** (consigne prise sur une mesure) : on peut s'en éloigner, pas s'y enfoncer.
- **Cartésien**. La pose de consigne est gardée d'un cycle à l'autre, et non recalculée par cinématique directe, pour que les autres coordonnées ne dérivent pas. À chaque cycle :
  1. **Vitesse des articulations** : si l'une devait dépasser `v_max_articulaire`, la vitesse de l'outil est réduite d'autant, sans jamais freiner plus fort que la rampe. Près du bras tendu, l'outil ralentit donc progressivement.
  2. **Point d'arrêt** : la pose à la distance d'arrêt devant l'outil doit être accessible et dans les butées. Sinon, on freine.
  3. **Le pas lui-même** est refusé, et la vitesse tombe à 0, s'il est inaccessible, hors butées, ou si une articulation sauterait de plus de 1,25 × `v_max_articulaire` × 10 ms. Ce dernier cas est celui d'un bras « coude en bas », pour lequel la cinématique inverse rendrait l'autre solution.
- **Arrêt** : STOP et homme mort passent par l'arrêt contrôlé. L'homme mort est décidé par la machine à états, qui a l'horloge. Le jog freine jusqu'à vitesse nulle, puis se termine (`jog_avancer` rend `true`).
- **Dispatcher** : à l'entrée en MANUEL, le jog repart toujours de la consigne tenue, même si un ancien jog a été interrompu par un défaut. Chaque `JOG` accepté lui transmet l'ordre.

### 4.5 Séquences (EF-10)

- Une séquence = jusqu'à 32 points ; un point = 5 angles + l'ouverture de la pince (12 octets).
- 4 séquences × 32 points × 12 octets = 1 536 octets : tiennent dans la data flash de 4 Ko avec les paramètres, même en double (EF-14).
- Rejeu : mouvements articulaires successifs en durée minimale, pause de 200 ms à chaque point, la pince bouge pendant la pause.

**Mise en œuvre** (`robot/sequence.c`) :
- **Point enregistré** : en RELACHE, la position mesurée du bras guidé à la main ; en MAINTIEN, la consigne tenue (bras amené par jog ou par un mouvement), avec la consigne de la pince. Un point hors butées ou une séquence pleine sont refusés (`HORS_LIMITES`) : le rejeu ne bute donc jamais sur un point.
- **Toute la séquence se joue en MOUVEMENT**, pauses comprises. STOP, défaut ou perte de la source passent par l'arrêt contrôlé : en route, le bras décélère sur le chemin prévu, exactement comme un `MOVE_JOINTS` ; en pause, il est déjà arrêté et le rejeu se termine tout de suite.
- **Enchaînement** : chaque trajet part de la consigne tenue, jamais d'une valeur recalculée, pour qu'aucun saut ne soit possible. La pause dure exactement 20 cycles de 10 ms après le cycle d'arrivée. En boucle, le dernier point enchaîne sur le premier.
- **Limites relues à chaque trajet** : un `SET_PARAMS` pendant le rejeu s'applique au point suivant, pas au trajet en cours.
- **Pendant un rejeu**, vider ou modifier la banque est refusé (`REFUSE_ETAT`). Le lecteur se termine quand même proprement si la séquence disparaît.
- **Un seul mouvement à la fois** : démarrer un `MOVE_*`, un `HOME`, un rejeu ou un jog annule les autres. Ainsi, un mouvement laissé inachevé par un défaut qui coupe le couple ne peut pas repartir.

## 5. Calibrage

1. Fabriquer un **gabarit** simple (cale en carton ou pièce imprimée) qui fixe la pose de référence : bras tendu à l'horizontale, outil dans l'axe.
2. Bras relâché, le placer dans le gabarit.
3. Outil PC `tools/servo-setup/` : enregistrer les décalages pour que cette pose corresponde à la position 2048 de chaque servo ([doc 07 § 5](07-bus-servos.md#5-configuration-des-servos)).
4. Relever le sens (+1 / −1) de chaque articulation, et les butées mécaniques en déplaçant doucement le bras à la main ; les butées logicielles sont prises 5° à l'intérieur.
5. Vérification : placer l'outil sur 3 points mesurés à la règle sur la table, comparer à la cinématique directe. Écart attendu : quelques mm.

## 6. Tests unitaires (sur PC)

| Test | Critère |
|---|---|
| Cinématique directe, angles nuls | x = L1 + L2 + L3, y = 0, z = h0 |
| Aller-retour IK(FK(q)) sur une grille d'angles dans les butées | Écart < 0,01° sur chaque articulation |
| Pose hors de portée, trop proche, hors butées | `HORS_ATTEINTE` |
| Profil quintique | s(0) = 0, s(1) = 1, vitesse et accélération nulles aux deux bouts |
| Durée minimale | Vitesse et accélération max du profil ≤ `v_max`, `a_max` |
| Ligne droite | FK(IK(p(t))) reste à moins de 0,1 mm de la droite |
| Arrêt contrôlé | Décélération ≤ `a_max`, le bras reste sur le chemin prévu |
| Jog | Accélération ≤ `a_max`, arrêt pile sur la butée sans la dépasser, outil sur sa droite en cartésien |
| Séquences | Rejeu identique, cycle par cycle, aux trajets en durée minimale suivis de 200 ms de pause ; arrêt contrôlé identique à celui d'un mouvement seul |

Mesuré sur la cible ensuite : durée de l'IK (EP-05), affichée par la commande `stats` de la console.
