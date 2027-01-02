# tools/servo-setup/

Prépare les servos STS3215 depuis le PC, un par un, avant de les monter. **Essayé avec un faux servo seulement** : les adresses des registres restent à confirmer sur un vrai.

## Avant de commencer

- Python 3 et pyserial : `py -m pip install pyserial`.
- Pour découvrir le menu sans matériel : `servo-setup.cmd --faux`.

## Branchement

1. Alimentation de laboratoire **éteinte**. Règle-la à **7,4 V**, limite de courant à 1 A pour un seul servo. Jamais 12 V : le servo serait détruit.
2. Relie l'alimentation à la carte d'adaptation, en vérifiant le + et le −.
3. Mets la carte d'adaptation en mode USB (cavalier ou interrupteur, selon sa documentation) et branche-la au PC.
4. Branche **un seul servo**. Les servos neufs ont tous le même numéro.
5. Allume l'alimentation. Le servo ne doit pas bouger.

## Pour chaque servo

Double-clic sur `servo-setup.cmd`, puis :

1. **Choix 1** : le servo répond (numéro 1 s'il est neuf).
2. **Choix 3** : vérifie la tension (environ 7,4 V), la température et le modèle.
3. **Choix 2** : donne-lui son numéro. Pour le banc : **2** puis **3**. Note-le sur le servo.
4. Coupe l'alimentation 5 s, rallume, **choix 1** : il a gardé son numéro.
5. **Choix 4** : il tourne lentement de 10° et revient. Pas de bruit anormal ni de point dur. Ctrl+C l'arrête.

Éteins l'alimentation avant de débrancher un servo.

Numéros dans le bras : 1 base, 2 épaule, 3 coude, 4 poignet, 5 rotation, 6 pince.

## Ce que fait l'outil

- **Numéro** : écrit aussi le délai de réponse à 0, referme la mémoire permanente du servo, puis relit tout.
- **Mouvement** : 30° au plus, environ 18°/s, couple limité à 30 %. Refusé hors de 6 à 8 V, au-dessus de 55 °C, ou si le servo signale une erreur. Le couple est coupé à la fin et en cas de panne. **Servo seul sur la table** : une fois dans le bras, couper le couple le ferait tomber.
- **`trames.log`** : toutes les trames échangées. À garder après le premier essai, pour vérifier la [doc 07](../../docs/07-bus-servos.md).
- **Pas encore fait** : calibrage et butées, à écrire au montage du bras.

Si l'USB se débranche pendant un mouvement, l'outil ne peut plus arrêter le servo : coupe l'alimentation.

## Tests

```
py -m unittest discover -s tools/servo-setup
```
