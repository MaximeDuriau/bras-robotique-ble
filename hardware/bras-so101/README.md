# Bras SO-ARM101 : pièces à imprimer

**État : fichiers vérifiés sur PC, rien n'est encore imprimé.** Bras suiveur complet, pince comprise, pour 6 servos STS3215.

![Aperçu des plateaux](plateaux/apercu.png)

## À imprimer, dans cet ordre

À ouvrir dans Bambu Studio, avec un plateau de 256 × 256 mm (A1, P1, X1).

| Fichier | Contenu | Quand |
|---|---|---|
| [calibres.3mf](plateaux/calibres.3mf) | 2 calibres à essayer sur un servo | **Avant tout le reste**, avec un STS3215 en main |
| [plateau-1-base-et-bras.3mf](plateaux/plateau-1-base-et-bras.3mf) | Base, bras, avant-bras, 2 supports de moteur | Une fois le calibre validé |
| [plateau-2-poignet-et-pince.3mf](plateaux/plateau-2-poignet-et-pince.3mf) | Rotation de la base, poignet, pince, 1 support de moteur, plaque de la carte | Ensuite |

**Le calibre d'abord** : `Gauge_0` doit s'ajuster sur le servo sans forcer ni flotter. S'il ne va pas, corriger les réglages (débit, compensation XY) et le réimprimer, avant de lancer les grands plateaux.

## Réglages

| Réglage | Valeur | Source |
|---|---|---|
| Matière | PLA+ | Dépôt officiel |
| Buse et couche | 0,4 mm, couches de 0,2 mm | Dépôt officiel |
| Remplissage | 15 % | Dépôt officiel |
| Supports | Partout, sauf pentes à plus de 45° de l'horizontale | Dépôt officiel |
| Trous de vis horizontaux | Pas de supports dedans (les bloquer à la main) | Dépôt officiel |
| Bordure (*brim*) | 5 mm, au moins sur `Moving_Jaw` : seulement 66 mm² touchent le plateau | Choix du projet |

Les 3MF contiennent les formes et leur position, **pas** les réglages : les choisir dans Bambu Studio. Le logiciel donne aussi le temps et la masse de filament.

## Pièces

Une seule de chaque. Cotes dans la position d'impression.

| Pièce | Encombrement (mm) |
|---|---|
| `Base_SO101` | 111 × 72 × 87 |
| `Base_motor_holder_SO101` | 80 × 48 × 31 |
| `Motor_holder_SO101_Base` | 55 × 38 × 28 |
| `Rotation_Pitch_SO101` | 84 × 46 × 60 |
| `Upper_arm_SO101` | 142 × 67 × 25 |
| `Under_arm_SO101` | 131 × 64 × 24 |
| `Motor_holder_SO101_Wrist` | 56 × 37 × 28 |
| `Wrist_Roll_Pitch_SO101` | 78 × 36 × 62 |
| `Wrist_Roll_Follower_SO101` | 105 × 52 × 65 |
| `Moving_Jaw_SO101` | 92 × 48 × 22 |
| `WaveShare_Mounting_Plate_SO101` | 51 × 42 × 8 |

La dernière est prévue pour la carte Waveshare *Bus Servo Adapter (A)*. Inutile avec une autre carte d'adaptation.

## Contrôles faits

- Les 13 maillages sont fermés, avant et après conversion en 3MF. Volumes inchangés.
- Les 11 pièces totalisent autant de triangles que le plateau complet officiel (96 584) : aucune ne manque, aucune n'est en double.
- Tout tient sur le plateau, à au moins 20 mm du bord et hors du coin interdit des P1 et X1.

**Pas contrôlé** : l'ouverture dans Bambu Studio, l'ajustement réel sur les servos, la solidité. L'orientation des pièces est calculée ici (grande face à plat, peu de supports), pas reprise du plateau officiel.

## Origine

- Dépôt [TheRobotStudio/SO-ARM100](https://github.com/TheRobotStudio/SO-ARM100), commit `141aea7bcac2744d92998e30268c413202a56f96`, licence Apache 2.0 ([LICENSE](LICENSE)).
- `stl/` et `calibres/` : fichiers d'origine, non modifiés.
- `plateaux/` : fichiers dérivés (pièces tournées et disposées), produits par `python outils/plateaux.py` (demande `numpy`).
- Montage : instructions du dépôt officiel. Donner leur ID aux servos **avant** de monter le bras ([fiche d'achats](../../docs/fiche-achats.md)).
