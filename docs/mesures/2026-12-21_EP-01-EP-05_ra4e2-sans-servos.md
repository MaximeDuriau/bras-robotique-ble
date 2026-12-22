# 21/12/2026 — Premières mesures sur la RA4E2, sans servos (EP-01, EP-02, EP-05)

**Conditions** : FPB-RA4E2, build Debug (`-O2`), FreeRTOS, faux bras et scénario de `demo/`. Valeurs lues dans `g_app_stats` au débogueur après 9 628 cycles (96 s, 13 tours). Temps mesurés au compteur de cycles DWT.

| Mesure | Champ | Valeur | Limite |
|---|---|---|---|
| Cinématique inverse, pire cas de 27 poses (EP-05) | `ik_max_us` | **49 µs** | 200 µs |
| Poses en échec | `ik_echecs` | 0 | 0 |
| Période du cycle de commande (EP-01) | `periode_min_us` / `periode_max_us` | **9 996 / 10 003 µs** | 10 000 µs |
| Écart maximal à 10 ms (EP-02) | — | **4 µs** | 100 µs |
| Durée du cycle de commande, sans bus | `commande_max_us` | 66 µs | — |
| Attente du verrou par `commande` | `verrou_max_us` | 3 µs | — |
| Durée du cycle de supervision | `supervision_max_us` | 17 µs | — |
| Durée du cycle de liaison | `liaison_max_us` | **2 524 µs** | — |
| Écart entre rafraîchissements du watchdog | `watchdog_ecart_max_ms` | 60 ms | 60 ms |
| Commandes refusées | `refus` | 0 | 0 |
| Collisions détectées / tours | `collisions` / `tours` | 13 / 13 | égaux à un près |
| Pile libre (mots sur 384) : commande, supervision, mesures, liaison | `pile_libre` | 285, 339, 358, 138 | > 50 |

## Ce que ces mesures ne prouvent pas encore

- **EP-01 et EP-02** : mesurés par le programme lui-même, sans bus servos. La vérification prévue par le cahier des charges reste l'analyseur logique, avec le bus et le réveil par GPT.
- **Attente du verrou** : 3 µs seulement, parce que dans la démonstration la tâche liaison démarre toujours juste après un cycle de commande et finit avant le suivant. Avec la vraie liaison, une commande arrivera à n'importe quel moment. `commande` pourrait alors attendre jusqu'à 2,5 ms, bien plus que les 100 µs d'EP-02. *Corrigé depuis : le calcul se fait hors du verrou ([doc 02 § 4.4](../02-architecture.md#44-échanges-entre-tâches)). Mesuré ci-dessous.*

## Après la correction du verrou

Mêmes conditions, 12 911 cycles (129 s, 18 tours). La tâche liaison est décalée de 9 ms : le calcul d'une ligne droite tombe sur le réveil de `commande`.

| Mesure | Champ | Valeur | Limite |
|---|---|---|---|
| Attente du verrou par `commande` | `verrou_max_us` | **3 µs** | 100 µs |
| Plus longue durée où la liaison garde le verrou | `liaison_verrou_max_us` | **34 µs** (2,5 ms avant) | 100 µs |
| Durée du cycle de liaison, calcul compris | `liaison_max_us` | 2 615 µs | — |
| Période du cycle de commande | `periode_min_us` / `periode_max_us` | 9 996 / 10 003 µs | 10 000 ± 100 µs |
| Cinématique inverse | `ik_max_us` | 49 µs | 200 µs |
| Refus, collisions / tours | `refus`, `collisions` / `tours` | 0, 18 / 18 | 0, égaux à un près |
| Pile libre (mots) : commande, supervision, mesures, liaison | `pile_libre` | 285, 339, 358, 132 | > 50 |

- Le cycle de liaison dure 91 µs de plus qu'avant : c'est à peu près la durée d'un cycle de commande (65 µs) et d'un cycle de supervision (17 µs). Ils interrompent donc bien le calcul au lieu de l'attendre.
- Même si une commande arrive au pire moment, `commande` n'attend la liaison que 34 µs environ.

## Avec la console (5 tâches)

Lu avec la commande `stats`, sans arrêter la carte : 24 905 cycles (249 s), démonstration lancée par `demo on`. Durées mesurées avec SysTick, et non plus avec le compteur DWT.

| Mesure | Valeur | Limite |
|---|---|---|
| Période du cycle de commande | 9 995 à 10 004 µs | 10 000 ± 100 µs |
| Durée du cycle de commande | 177 µs (65 avant) | — |
| Attente du verrou par `commande` | 4 µs | 100 µs |
| Plus longue durée où la liaison garde le verrou | 37 µs | 100 µs |
| Cycle de liaison, calcul d'une ligne droite compris | 2 674 µs | — |
| Cinématique inverse | 51 µs | 200 µs |
| Écart entre rafraîchissements du watchdog | 60 ms | 60 ms |
| Tours, refus, collisions | 23, 0, 23 | autant de collisions que de tours, 0 refus |
| Pile libre (mots) : commande, supervision, mesures, liaison, console | 271, 337, 358, 148, 237 | > 50 |

- Le cycle de commande est plus long qu'avant. Cause probable, non vérifiée : un jog cartésien (`jog z`), qui calcule la cinématique inverse à chaque cycle. Cela reste moins de 2 % des 10 ms.

## Watchdog matériel (ES-09), 2026-12-22

Chaque tâche est bloquée exprès avec la commande `geler` de la console. Délai réglé : 168 ms (valeur calculée, durée réelle non mesurée).

| Tâche bloquée | La carte redémarre | Cause affichée | État après | Défaut après `acquitter` |
|---|---|---|---|---|
| `commande` | Oui | watchdog | RELACHE, `reset watchdog` | Effacé |
| `supervision` | Oui | watchdog | RELACHE, `reset watchdog` | Effacé |
| `mesures` | Oui | watchdog | RELACHE, `reset watchdog` | Effacé |
| `liaison` | Oui | watchdog | RELACHE, `reset watchdog` | Effacé |

Au lancement par le débogueur, la cause affichée est « logiciel ou débogueur », comme prévu. Non essayé : le bouton reset, qui doit afficher « bouton reset » et prouver que la cause précédente est bien effacée.
