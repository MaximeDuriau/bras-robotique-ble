# Projet e² studio de la FPB-RA4E2 (`bras_ra4e2`)

FSP 6.7.0, GCC ARM 15.3, FreeRTOS. Le projet est complet : on l'importe, on compile, on flashe.

Les servos ne sont pas nécessaires. Un **faux bras** ([demo/bras_simule.h](demo/bras_simule.h)) prend leur place. Tu le pilotes depuis le PC avec la **console**, ou un **scénario** ([demo/scenario.h](demo/scenario.h)) joue le rôle du téléphone.

## Importer, compiler, flasher

1. Dans e² studio : **File → Import… → General → Existing Projects into Workspace → Next**.
2. **Select root directory** : choisis `firmware/ra4e2`. Le projet `bras_ra4e2` apparaît coché.
3. **Ne coche pas** « Copy projects into workspace » : le projet doit rester dans le dépôt, sinon le dossier lié `common` est perdu. Clique sur **Finish**.
4. Sélectionne `bras_ra4e2`, puis **Project → Build Project**. Attendu : `0 errors, 0 warnings`.
5. Branche la carte, puis **Run → Debug Configurations… → Renesas GDB Hardware Debugging → bras_ra4e2 Debug_Flat → Debug**.
6. Le programme s'arrête au démarrage, puis dans `main` : clique sur **Resume** (F8) à chaque arrêt.

Le fichier `.launch` n'est pas versionné. S'il manque, crée la configuration en double-cliquant sur « Renesas GDB Hardware Debugging » (débogueur J-Link ARM, cible R7FA4E2B9).

## Ce qu'on doit voir

- **LED1** clignote à 1 Hz : la supervision tourne.
- **LED2** reste éteinte, sauf en cas de défaut. Avec `demo on`, elle s'allume environ une demi-seconde à chaque tour : le scénario bloque le faux bras, la supervision détecte la collision, puis le défaut est acquitté.

## Piloter le bras depuis le PC

Programme lancé (F8), double-clique sur `tools/console/console.cmd`. Rien à installer : il utilise la bibliothèque J-Link d'e² studio et le câble USB de débogage.

Premier essai :

```
maintien
aller 30 50 -90 20 45
etat
ligne 310 179 24 -20 45
jog z 20 2
repos
```

Provoquer un défaut, puis en sortir :

```
bloquer on
aller 30 50 -90 20 45
bloquer off
acquitter
```

Essayer le watchdog (ES-09) : `geler` bloque une tâche pour de bon, comme un vrai bug. La carte doit redémarrer seule en 0,2 s environ, puis afficher « Dernier démarrage : watchdog ».

```
geler commande
etat
acquitter
```

Fais aussi l'essai avec `geler supervision`, `geler mesures` et `geler liaison`.

Essayer la liaison série sans la WB09KE : relie **D0 et D1** par un fil. La carte reçoit alors ses propres messages. Commande `liaison`, deux fois à quelques secondes d'écart :

- « trames envoyées » augmente d'environ 25 par seconde ;
- « trames reçues » et « échos » suivent, à une ou deux trames près ;
- toutes les erreurs restent à 0.

Sans le fil, « trames reçues » n'augmente plus.

Essayer le port du bus des servos, **sans aucun servo** : relie **D11 et D12** par un fil, puis tape `bus boucle`. Attendu : 50 trames intactes sur 50, et un peu plus de 640 us par trame. Retire le fil : l'essai doit échouer. `bus` cherche les servos ; sans rien de branché, il répond « aucun ».

Essayer la mesure de tension et l'arrêt d'urgence, **sans servo ni résistance**, avec un fil sur **A0**. Uniquement 3,3 V ou GND, **jamais 5 V** (le trou voisin du 3,3 V) : l'entrée serait détruite.

1. Fil entre **A0** et **3V3**, puis `tension`. Attendu : environ 13 300 mV et « TROP HAUTE », car la carte croit voir 13,3 V derrière le diviseur.
2. `tension on`, puis `maintien`.
3. Déplace le fil de 3V3 vers **GND**. Attendu : le bras passe en DEFAUT, avec « arrêt d'urgence ». « sous-tension » peut s'afficher juste avant, pendant que le fil est en l'air.
4. `acquitter` : refusé tant que le fil est sur GND. Remets-le sur 3V3 et recommence : accepté, le bras est RELACHE.
5. `tension off` pour finir. Sans fil, A0 donne une valeur au hasard : c'est pour cela que la surveillance est coupée par défaut avec le faux bras.

Avec les résistances ([doc 05 § 5](../../docs/05-materiel-cablage.md)), `tension` doit donner la valeur affichée par l'alimentation. Avec les vrais servos, la surveillance est toujours active.

Essayer la sauvegarde (EF-14), avec le faux bras :

1. `memoire` : ce qui est gardé en ce moment. La première fois, tout est « jamais sauvegardé ».
2. `seq vider 0`, `seq ajouter 0`, puis `maintien`, `aller 30 50 -90 20 45`, et `seq ajouter 0` une fois le bras arrivé.
3. `seq sauver 0`, puis `sauver` pour les réglages. Attendu : « ok » deux fois.
4. Coupe l'alimentation de la carte, rebranche-la et relance le programme.
5. `memoire` : la séquence 0 a 2 points. `maintien`, puis `seq jouer 0` : le bras refait le trajet.

`seq vider 0` seul n'efface pas la sauvegarde : fais ensuite `seq sauver 0`. `memoire effacer` efface tout, et les valeurs par défaut reviennent au redémarrage suivant.

Pour passer aux vrais servos plus tard : [app/choix_bras.h](app/choix_bras.h).

`aide` donne toutes les commandes, `stats` les mesures ci-dessous, `demo on` relance le scénario automatique et `quitter` ferme le terminal. Une seule ligne depuis un script : `console.cmd -Commande "etat"`.

Avec le vrai bras, garde la main sur l'arrêt d'urgence : fermer le terminal n'arrête pas un mouvement déjà lancé.

## Lire les mesures

Dans la console : `demo on`, attends une minute, puis `stats`. Sinon, au débogueur : clique sur **Suspend**, puis ajoute `g_app_stats` dans la vue **Expressions** (Window → Show View → Expressions).

| Champ | Attendu |
|---|---|
| `ik_max_us` | < 200 (EP-05) |
| `ik_echecs`, `refus` | 0 |
| `periode_min_us`, `periode_max_us` | 10 000 ± 100 (EP-01, EP-02) |
| `reveil_max_us` | De l'interruption du timer GPT au départ de `commande` : < 100 (EP-02) |
| `cycles_sautes` | 0 |
| `verrou_max_us` | Attente du verrou par `commande` : < 100 (EP-02) |
| `liaison_verrou_max_us` | Durée où la liaison garde le verrou : < 100 |
| `liaison_max_us` | Environ 2 500 : calcul d'une ligne droite, hors du verrou |
| `memoire_max_us` | Sauvegarde la plus longue : < 100 000, à mesurer. 0 : aucune depuis le démarrage |
| `watchdog_ecart_max_ms` | ≤ 60 (la carte redémarre à 167) |
| `cause_reset` | 0 mise sous tension, 1 watchdog, 2 logiciel ou débogueur, 3 bouton reset, 255 inconnue |
| `tours`, `collisions` | Augmentent ensemble, à un près |
| `pile_libre` | Mots jamais utilisés (commande, supervision, mesures, liaison, console) : garder plus de 50 |

Une pause au débogueur fausse `periode_max_us` et `verrou_max_us` ensuite : relis les valeurs au **premier** arrêt, ou relance le programme.

## Contenu

- `app/` : tâches FreeRTOS, port série, watchdog. `src/` : point d'entrée appelé par FSP.
- `demo/`, `taches/`, `liaison/`, `robot/`, `safety/`, `servo/` et `../common/` : C pur, testé sur PC.
- `ra/`, `ra_gen/`, `ra_cfg/`, `script/` : générés par FSP depuis `configuration.xml`. Ne pas les modifier à la main. `script/genere/` : copie de 3 fichiers que e² studio fabrique dans `Debug/`, pour [compiler sans lui](../README.md#compiler-sans-les-ide). Si l'un change, la compilation sans IDE le dit : refaire la copie.

Un nouveau dossier de sources doit être ajouté au projet : clic droit → Properties → C/C++ General → Paths and Symbols, onglets **Includes** et **Source Location**.
