# tests/

Tests unitaires **sur PC** du code indépendant du matériel (`firmware/common/`, puis trames des servos, trajectoires, cinématique, machine à états, détection des défauts).

- **Framework** : Unity v2.6.1, copié dans [`vendor/unity/`](vendor/unity/README.md), compilé avec CMake (pas besoin de Ruby ni de Ceedling).
- **Lancer les tests** (depuis la racine du dépôt) :
  ```
  cmake -S tests -B tests/build -G "MinGW Makefiles"
  cmake --build tests/build
  ctest --test-dir tests/build --output-on-failure
  ```
  Avec `-DENABLE_COVERAGE=ON` à la configuration, le code commun est instrumenté pour `gcov`.
- **Modules testés** :
  - `crc16` (6 tests) et `cobs` (19 tests), couverture 100 % des lignes et des branches ;
  - `trame` (15 tests, [doc 03 § 2](../docs/03-protocole-uart.md#2-format-dune-trame)) : l'exemple de la § 8 dans les deux sens, toutes les longueurs de 0 à 32, un bit faux à chaque position, `LEN` incohérent, COBS invalide, débordement puis resynchronisation, limite exacte de 38 octets ;
  - `messages` (18 tests, [doc 03 § 4 et § 5](../docs/03-protocole-uart.md#5-messages)) : disposition octet par octet de chaque structure, allers-retours aux valeurs extrêmes, `TYPE_INCONNU` et `LONGUEUR_INVALIDE`, bornes de `params`, anti-doublon par `SEQ`.
    Couverture 100 % des lignes et des branches pour les deux. 29 bugs injectés, tous détectés après le renfort de trois tests.
  - `feetech_frame` (27 tests, trames du bus des servos, [doc 07](../docs/07-bus-servos.md)), couverture 100 % des lignes et 97 % des branches ;
  - `servo_bus` (33 tests, transactions avec les servos), testé avec le **faux bus** de [`fakes/`](fakes/fake_bus.h) qui rejoue des réponses préparées (servo muet, trame fausse, écho, parasites…). Couverture 97 % des lignes : les seules lignes non couvertes sont des gardes impossibles à atteindre.
  - `servo_conv` (14 tests, conversions angle ⇄ pas et pince ⇄ pas), avec les allers-retours sur toute la course ; couverture 100 % des lignes.
  - `defauts` (17 tests, détection des défauts, [doc 02 § 6](../docs/02-architecture.md#6-défauts)) et `machine_etat` (44 tests, [doc 02 § 5](../docs/02-architecture.md#5-machine-à-états)), couverture 100 % des lignes et des branches. 18 bugs injectés volontairement, tous détectés.
  - `tension` (8 tests) : conversion, filtre et recoupement de la tension des servos ([doc 02 § 6](../docs/02-architecture.md#6-défauts)). 8 bugs injectés, tous détectés.
  - `cadence` (8 tests) : réveil de `commande` par le GPT, avec un faux FreeRTOS et un faux timer (`fakes/carte`). 9 bugs injectés, tous détectés.
  - `trajectoire` (25 tests, profil quintique, durée minimale, arrêt contrôlé, [doc 08 § 4](../docs/08-cinematique-trajectoires.md#4-trajectoires)) : à chaque cycle, vitesse ≤ `v_max` et accélération ≤ `a_max` ; à l'arrêt, le bras reste sur son chemin et freine sur v²/(2·a_max). Couverture 100 % des lignes et des branches ; 14 bugs injectés, tous détectés sauf 2 qui ne changent aucun comportement visible.
  - `butees` (8 tests) et `cinematique` (22 tests, [doc 08 § 2 et § 3](../docs/08-cinematique-trajectoires.md#2-cinématique-directe)) :
    - **cinématique directe** comparée à 4 poses calculées en 3D sur le modèle URDF officiel, par un script indépendant ;
    - **aller-retour IK(FK(q))** à moins de 0,01° sur une grille d'environ 9 000 combinaisons d'angles, avec et sans décalages ;
    - **cas particuliers** : hors d'atteinte, singularité, bras tendu, butées.

    Couverture 100 % des lignes. Tous les bugs injectés sont détectés, après trois tests ajoutés pour les cas qui passaient inaperçus.
  - `ligne` (22 tests, [doc 08 § 4.2](../docs/08-cinematique-trajectoires.md#42-mouvement-cartésien-en-ligne-droite-ef-09)) :
    - **trajet suivi** : l'outil reste à moins de 0,1 mm de la droite et arrive sur la cible ;
    - **durée minimale** : chacune des trois bornes est testée ;
    - **trajets refusés** : zone inaccessible ou hors butées au milieu, bras coude en bas, passage par l'axe de la base ;
    - **arrêts** : l'arrêt contrôlé reste sur la droite sans dépasser `a_max`, et le freinage après interruption s'arrête aux butées.

    Couverture : 100 % des lignes, 97 % des branches. 20 bugs injectés, tous détectés après l'ajout de cinq tests.
  - `jog` (21 tests, [doc 08 § 4.4](../docs/08-cinematique-trajectoires.md#44-pilotage-manuel-jog)) :
    - **articulaire** : rampe, vitesse bornée, arrêt pile sur les butées dans le temps minimal, départ sur ou au-delà d'une butée ;
    - **changements** d'axe et de repère, arrêt contrôlé, vitesse nulle sans quitter MANUEL ;
    - **cartésien** : chaque axe garde les autres coordonnées, freinage avant une butée et au bord de l'espace atteignable, base gardée sur son axe, refus d'un bras coude en bas, pas de saut par-dessus un trou de l'espace atteignable.

    Couverture 100 % des lignes, 108 branches sur 109 (la dernière est une protection que la limite de vitesse des articulations et le point d'arrêt rendent inatteignable dans les tests). 40 bugs injectés, 39 détectés. Le survivant change la distance d'arrêt de moins d'un pas (0,2 dixième de degré), sous la résolution des consignes.
  - `sequence` (16 tests, [doc 08 § 4.5](../docs/08-cinematique-trajectoires.md#45-séquences-ef-10)) :
    - **banque** : ajout, séquence pleine, point hors butées ou pince hors limites refusés sans rien changer, bits de `sequences_non_vides` ;
    - **rejeu** comparé cycle par cycle à une référence (trajets de `trajectoire` + 20 cycles de pause), une fois et en boucle, pince commandée à l'arrivée ;
    - **refus** dans l'ordre valeurs, état, faisabilité, sans toucher la machine ;
    - **arrêts** : en route, même décélération que la trajectoire seule ; en pause, fin immédiate ;
    - **limites** relues au trajet suivant, séquence vidée ou limites nulles en route.

    Couverture 100 % des lignes et des branches. 35 bugs injectés : 32 détectés, 2 ont révélé du code inutile (retiré), 1 équivalent (le trajet suivant part du point, qui est alors exactement la consigne).
  - `planification` (24 tests, [doc 02 § 4.4](../docs/02-architecture.md#44-échanges-entre-tâches)) :
    - **commandes** MOVE_JOINTS, MOVE_POSE (types 0 et 1) et HOME, de la commande jusqu'au retour en MAINTIEN ;
    - **ordre des refus** : valeurs, puis état, puis faisabilité ;
    - **refus sans effet** : la machine et le mouvement en cours ne changent pas ;
    - **arrêts** : STOP et perte de la source.

    Couverture 100 % des lignes et des branches. 18 bugs injectés, tous détectés sauf un, qui ne change rien de visible.
  - `dispatcher` (47 tests, [doc 03 § 4, § 5.4 et § 7](../docs/03-protocole-uart.md#54-validation-des-commandes-es-11)) :
    - **chaque commande** de la liaison, avec ses refus et son ACK (ou son absence pour HEARTBEAT et JOG) ;
    - **anti-doublon** : une réémission rend le même ACK sans réexécuter, même si l'état a changé entre-temps ;
    - **surveillance** : liaison muette 300 ms, client BLE parti, horloge qui reboucle, signalé une fois par perte ;
    - **jog** : démarré à l'entrée en MANUEL depuis la consigne tenue, puis seulement renouvelé ;
    - **séquences** : point mesuré en RELACHE, consigne en MAINTIEN, rejeu avec les params en cours, banque figée pendant le rejeu ;
    - **calcul hors verrou** : rien ne change pendant la photo et le calcul ; défaut, consigne ou limites changés entre-temps → refus ; événement mémorisé conservé (22 bugs injectés dans cette partie, tous détectés) ;
    - **console** : même chemin avec la source CONSOLE, sans toucher à l'état de la liaison (6 bugs injectés, tous détectés) ;
    - **un seul mouvement** : chaque démarrage annule les mouvements inachevés, un refus n'annule rien.

    Couverture 100 % des lignes et des branches. 69 bugs injectés, tous détectés après le renfort de trois tests (pose atteinte vérifiée par cinématique directe ; sauvegarde avec un numéro invalide ; rejeu limité par l'accélération).
  - `commande` (18 tests, [doc 02 § 4.4 et § 6](../docs/02-architecture.md#44-échanges-entre-tâches)) : le contrôleur est piloté comme sur la cible, par des commandes de la liaison, la supervision et un cycle toutes les 10 ms.
    - **bout à bout** : MOVE_JOINTS, STOP, jog puis homme mort, rejeu de séquence avec les params en cours, chacun jusqu'au retour en MAINTIEN ;
    - **un seul mouvement** avance, jamais bloqué en MOUVEMENT sans mouvement, plus rien d'actif hors mouvement ;
    - **défauts** : arrêt immédiat sur la position mesurée (pince gardée, couple 30 % après collision), arrêt contrôlé là où le bras s'arrête, arrêt d'urgence où la consigne suit la mesure ;
    - **écart de suivi** par rapport à la consigne précédente, sans débordement.

    Couverture 100 % des lignes et des branches. 27 bugs injectés : 23 détectés, 1 a révélé une branche inutile (fusionnée), 3 équivalents (pas d'effet visible : état de départ, écart nul, couple réduit hors DEFAUT où plus aucune collision n'est mémorisée).
  - `supervision` (17 tests, [doc 02 § 5 et § 6](../docs/02-architecture.md#6-défauts)) :
    - **chaque défaut** depuis les mesures du cycle : collision (100 ms) et surcharge (200 ms) seulement couple actif, pince exclue de la charge mais pas de la température, sous-tension en mouvement (arrêt contrôlé), arrêt d'urgence, servo muet ou en erreur, nouveaux seuils ;
    - **homme mort** et **liaison muette** 300 ms ;
    - **watchdog** : rafraîchi seulement quand toutes les tâches surveillées se sont signalées, au moins toutes les 60 ms au rythme normal ;
    - **de bout en bout** avec le cycle de commande : bras bloqué pendant un mouvement → écart → collision → arrêt sur la position mesurée, couple 30 %.

    Couverture 100 % des lignes et des branches. 20 bugs injectés, tous détectés.
  - `cause_reset` (2 tests, `firmware/ra4e2/safety/cause_reset.c`) : cause du dernier redémarrage d'après les registres, priorités, codes du protocole. 7 bugs injectés, tous détectés.
  - `console` (23 tests, `firmware/ra4e2/taches/console`) : lignes reçues caractère par caractère, chaque commande et ses erreurs de saisie, nombres et bornes, jog renouvelé puis arrêté, textes, et **du texte jusqu'au faux bras**. 48 bugs injectés, tous détectés.
  - `rtt` (7 tests, `firmware/ra4e2/app/rtt.c`) : le test joue la sonde J-Link. Forme du bloc, tours du tampon, tampon plein, indices absurdes venus du PC. 6 bugs injectés, tous détectés.
  - `demo` (9 tests, `firmware/ra4e2/demo`) : le faux bras, le scénario, et **toute la chaîne au rythme des tâches** (10, 20 et 50 ms) sur deux tours : mouvement articulaire, ligne droite, HOME, collision détectée, acquittement. Aucun refus, positions exactes, watchdog rafraîchi au moins toutes les 60 ms en moyenne. Couverture 100 % des lignes. 26 bugs injectés, tous détectés.
  - `serie` (10 tests, `firmware/common/serie`, partagé par les deux cartes) : le test joue la ligne et les interruptions. 1 000 trames de toutes les tailles, tampons pleins, trame entière ou rien, échos ignorés, trame abîmée. Couverture 100 % des lignes et des branches. 21 bugs injectés, tous détectés (1 a d'abord survécu et a renforcé un test).
  - `passerelle` (24 tests, `firmware/wb09ke/passerelle`) : heartbeat, `ACK`, réémission, abandon, file, `STOP` prioritaire, liaison perdue, redémarrages, textes pour le PC. 42 bugs injectés, tous détectés.
  - `appairage` et `appui` (22 tests, même dossier) : fenêtre de 30 s, code tiré au hasard, échec et nouvel essai, client non autorisé déconnecté, durée des appuis sur B2. 34 bugs injectés, tous détectés après le renfort d'un test ;
  - `activite` (6 tests, même dossier) : part du temps où le processeur est éveillé ;
  - `redemarrage` (4 tests, même dossier) : cause du dernier redémarrage, d'après le registre de la puce ;
  - `service` (14 tests, même dossier) : service Bluetooth sans la pile. Octets de la doc 04 § 6, toutes les longueurs, codes d'erreur, lectures, notifications, départ du client. 26 bugs injectés, 25 détectés ; le dernier ne change pas le résultat.
  - `deux_cartes` (7 tests) : les vrais programmes des deux cartes, reliés par une fausse ligne qui abîme 1 octet sur 100. Vérifie que chaque commande acquittée est exécutée une seule fois, et que `STOP` arrête le bras même si la WB09KE vient de redémarrer. Le client peut partir à tout moment d'un mouvement : le bras s'arrête et ne repart pas.
  - `telemetrie` (12 tests, [doc 03 § 5.2 et § 5.3](../docs/03-protocole-uart.md#53-structures)) :
    - **contenu** de chaque champ, y compris les défauts présents mais pas encore mémorisés ;
    - **pose** par cinématique directe, arrondie au mm (bornes ±32767, valeur non finie → 0) ;
    - **maxima** sur les seuls servos qui répondent ;
    - **point_courant** : seulement pendant un rejeu, en MOUVEMENT ou en arrêt contrôlé ;
    - **cadence** : INFO au démarrage, 20 Hz et 5 Hz, une seule télémétrie après un retard, horloge et SEQ qui rebouclent.

    Couverture 100 % des lignes et des branches. 36 bugs injectés, 35 détectés. Le survivant est la garde contre NaN : sans elle, la conversion d'un NaN donne déjà 0 sur PC et sur Cortex-M, mais par un comportement indéfini du C, d'où la garde.
- **Faux bus** : `add_unit_test(test_x fakes/fake_bus.c)` ajoute des sources à un test ; le dossier `fakes/` est dans le chemin d'include de tous les tests.
- **Premiers cas** : les vecteurs de test de la [doc 03 § 9](../docs/03-protocole-uart.md#9-vecteurs-de-test) (CRC-16, COBS, trame complète).
- **Objectif** : au moins 80 % de couverture sur ces modules (EL-04). GitHub refuse en dessous de 95 %.
- **À chaque push** (EL-05), GitHub lance [`tests.yml`](../.github/workflows/tests.yml), en cinq tâches :
  - **Firmwares** : compilation pour les deux cartes, avertissements traités en erreurs ([`firmware/CMakeLists.txt`](../firmware/CMakeLists.txt)) ;
  - **Tests unitaires** sous Linux, avec les sanitizers : un accès mémoire faux ou un comportement indéfini du C fait échouer le test ;
  - aussi les tests des outils du PC (`tools/servo-setup`, `tools/plot`) et de l'enregistrement de l'interface (`node --test tests/interface/enregistreur.test.mjs`) ;
  - **Fuzzing** : une minute de recherche par libFuzzer ([ci-dessous](#fuzzing)) ;
  - **Couverture**, avec le tableau par fichier dans le résumé de la tâche ;
  - **Analyse statique** : cppcheck sur le code sans matériel, et syntaxe de l'interface web.
- **Avant un push**, depuis la racine : les sanitizers font aussi apparaître des avertissements que la compilation normale ne donne pas. Sous Windows, cette variante les montre et lance les tests :

  ```
  cmake -S tests -B build/tests-ub -G "MinGW Makefiles" -DCMAKE_C_COMPILER=gcc -DCMAKE_C_FLAGS="-fsanitize=undefined -fsanitize-undefined-trap-on-error"
  cmake --build build/tests-ub -j4
  ctest --test-dir build/tests-ub -j4 --output-on-failure
  ```

## Fuzzing

Les tests unitaires vérifient les cas auxquels on a pensé. Le fuzzing envoie des entrées quelconques et vérifie, après chaque action, des règles qui doivent rester vraies. Quatre cibles, dans [`fuzz/`](fuzz/) ; les règles sont en tête de chaque fichier :

| Cible | Entrée | Exemples de règles |
|---|---|---|
| `fuzz_liaison` | octets, trames abîmées ou coupées | une trame intacte est toujours reçue ensuite |
| `fuzz_commandes` | commandes, pannes, coupures, sur la RA4E2 complète et le bras simulé | pas de consigne hors butées ni de saut ; `STOP` toujours accepté ; le bras finit arrêté sans client |
| `fuzz_bluetooth` | écritures et départs du client, réponses de la RA4E2 | après un départ ou `STOP`, rien d'ancien ne part |
| `fuzz_servos` | réponses fausses, coupées ou absentes | jamais de position inventée ; couple allumé seulement sur la position mesurée |

- **Avec les tests** (`ctest`) : entrées tirées au hasard, toujours les mêmes, en quelques secondes. Chercher plus longtemps, avec d'autres entrées : `fuzz_commandes -tirages=20000 -graine=2`.
- **Sur GitHub** : libFuzzer, qui apprend quelles entrées atteignent du code nouveau, avec ASan et UBSan. Il n'existe pas avec GCC sous Windows. Sous Linux, avec Clang :

  ```
  cmake -S tests -B build/fuzz -DCMAKE_C_COMPILER=clang -DFUZZ=ON
  cmake --build build/fuzz --target fuzz
  bash tests/fuzz/lancer.sh build/fuzz 60
  ```
- **En cas d'échec**, la règle fausse est affichée et l'entrée est gardée (`echec-<graine>` ; sur GitHub, fichier `echecs` en bas de la page du passage). La rejouer : `fuzz_commandes <fichier>`. Une fois l'erreur corrigée, copier l'entrée dans `fuzz/cas/<cible>/` : elle sera rejouée à chaque fois.
- **Ajouter une commande ou un message** : compléter aussi les tables de types et de longueurs des cibles, recopiées exprès de la documentation.
- **Limite** : ne rien trouver ne prouve pas l'absence d'erreur, et ni la radio ni les cartes ne sont testées.
