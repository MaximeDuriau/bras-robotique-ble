# tools/plot/

Courbes d'un mouvement du bras, à partir d'un enregistrement de l'interface.

Il faut Python 3 et matplotlib : `py -m pip install matplotlib`.

## Utiliser

1. Ouvre l'interface (`tools\interface.cmd`) et connecte-toi, ou choisis la simulation.
2. Clique sur **Enregistrer**, sous la vue 3D. Fais bouger le bras, puis clique sur **Arrêter et garder**. Le fichier `bras_….csv` va dans Téléchargements.
3. Double-clic sur `tools\plot\courbes.cmd` : il prend le dernier enregistrement. Pour un autre fichier, glisse-le sur `courbes.cmd`.

Deux images s'ouvrent, gardées à côté du CSV : les **angles** (mesurés et prévus) et les **mesures** (tension, courant, température, charge). Le CSV s'ouvre aussi dans Excel en français.

## Lire le bilan

| Ligne | Sens |
|---|---|
| Écart max au trajet prévu | La plus grande différence entre l'angle mesuré et l'angle prévu, toutes articulations |
| Désynchronisation max | Au même instant, la différence entre l'articulation la plus avancée et la moins avancée, en % de leur course (EF-03). Articulations qui bougent de 5° au moins |
| Écart max à la droite | Distance entre l'outil et la ligne droite demandée (EF-09), calculée depuis les angles mesurés |
| Erreur à l'arrivée | Différence avec la position demandée, à la fin du mouvement |

## Limites

- **Le bras n'envoie pas sa consigne.** La courbe « prévue » est recalculée ici depuis l'ordre envoyé, avec le profil du firmware. Elle n'existe que pour « Aller » et « Position de repos » ; une ligne droite montre seulement son arrivée, et un programme rien.
- L'instant du départ n'est connu qu'à 50 ms près et il est ajusté au mieux : **un retard de moins de 50 ms ne se voit pas**.
- 20 mesures par seconde : la gigue du cycle se mesure à l'analyseur logique, pas ici.
- Rien dans le fichier ne distingue le faux bras de la RA4E2 du vrai : note-le si tu gardes l'image.

Pour garder une preuve, copie le CSV et les images dans [`docs/mesures/`](../../docs/mesures/README.md).

## Tests

```
py -m unittest discover -s tools/plot
```
