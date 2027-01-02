# tools/plot/

Courbes d'un mouvement du bras, à partir d'un enregistrement de l'interface.

Il faut Python 3 et matplotlib : `py -m pip install matplotlib`.

## Utiliser

1. Ouvre l'interface (`tools\interface.cmd`) et connecte-toi, ou choisis la simulation (« Try the simulation »).
2. Clique sur **Record**, sous la vue 3D. Fais bouger le bras, puis clique sur **Stop and save**. Le fichier `arm_….csv` va dans Téléchargements.
3. Double-clic sur `tools\plot\courbes.cmd` : il prend le dernier enregistrement. Pour un autre fichier, glisse-le sur `courbes.cmd`.

Deux images s'ouvrent, gardées à côté du CSV : les **angles** (mesurés et prévus) et les **mesures** (tension, courant, température, charge). Textes en anglais, mais le CSV garde la virgule décimale et le point-virgule : il s'ouvre dans Excel en français. Les enregistrements d'avant ce passage à l'anglais (`bras_….csv`) ne sont plus lus.

## Lire le bilan

| Ligne | Sens |
|---|---|
| Max error to planned path | La plus grande différence entre l'angle mesuré et l'angle prévu, toutes articulations |
| Max joint desync | Au même instant, la différence entre l'articulation la plus avancée et la moins avancée, en % de leur course (EF-03). Articulations qui bougent de 5° au moins |
| Max error to the line | Distance entre l'outil et la ligne droite demandée (EF-09), calculée depuis les angles mesurés |
| Error at the end | Différence avec la position demandée, à la fin du mouvement |

## Limites

- **Le bras n'envoie pas sa consigne.** La courbe « Planned » est recalculée ici depuis l'ordre envoyé, avec le profil du firmware. Elle n'existe que pour « Go » et « Rest position » ; une ligne droite montre seulement son arrivée, et un programme rien.
- L'instant du départ n'est connu qu'à 50 ms près et il est ajusté au mieux : **un retard de moins de 50 ms ne se voit pas**.
- 20 mesures par seconde : la gigue du cycle se mesure à l'analyseur logique, pas ici.
- Rien dans le fichier ne distingue le faux bras de la RA4E2 du vrai : note-le si tu gardes l'image.

Pour garder une preuve, copie le CSV et les images dans [`docs/mesures/`](../../docs/mesures/README.md).

## Tests

```
py -m unittest discover -s tools/plot
```
