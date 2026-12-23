# Journal de bord

Une entrée par séance : ce qui a été fait, les problèmes rencontrés et leurs solutions, la suite.

## 16/12/2026

- Choix du projet : contrôleur moteur connecté BLE (FPB-RA4E2 + NUCLEO-WB09KE).
- Rédaction des spécifications v0.1 (docs 01 à 06) et de la fiche d'achats.
- Création du dépôt Git et de l'arborescence.
- **Suite** : commander le matériel, installer les outils, faire clignoter une LED sur les deux cartes.

## 18/12/2026

- Phase 0 : `firmware/common/` avec CRC-16 et COBS, tests Unity + CMake (25 tests, couverture 100 %), licence MIT.
- **Changement de projet** : bras robotique SO-ARM101 à 6 servos série Feetech STS3215, à la place du moteur DC.
  - Raison : projet plus démonstratif, et les servos série apportent un vrai travail de pilote de bus, de cinématique et de trajectoires.
  - Conservé : les deux cartes, la passerelle BLE, le protocole UART (COBS + CRC), FreeRTOS, la machine à états et la logique de sûreté.
  - Perdu : la boucle PID écrite à la main (les servos font leur propre asservissement).
  - Spécifications v0.2 : docs 01 à 06 et fiche d'achats réécrites, docs 07 (bus servos) et 08 (cinématique) ajoutées.
- Achat en deux étapes pour limiter la dépense de départ : banc de test à 2 servos (ID 2 et 3) pour les phases 0 et 1, puis 4 servos et pièces imprimées avant la phase 2.
- Servo choisi (PO-1 tranché) : Feetech STS3215M 1:345, 6 à 7,4 V, 19,5 kg·cm, 2,5 A bloqué, 60 °C max. D'où : alimentation 7,4 V / 5 A, sous-tension à 6,0 V, seuil de surchauffe 55 °C maximum. La variante 1:147 a été écartée (trop faible pour l'épaule et le coude).
- Achat : alimentation de laboratoire réglable (réglée à 7,4 V, limitation de courant pour la mise au point). Carte d'adaptation retenue : Waveshare Bus Servo Adapter (A), qui accepte 5 à 8,4 V malgré son marquage 9 à 12,6 V.
- Phase 0 : blinky sur la FPB-RA4E2 (e² studio, FSP 6.7.0, modèle « Bare Metal - Blinky », projet jetable hors du dépôt), flashé et lancé par le J-Link intégré. La LED clignote. Débogueur pris en main : point d'arrêt, pas à pas, modification du délai.
- Phase 0 : blinky sur la NUCLEO-WB09KE (STM32CubeIDE, projet jetable hors du dépôt). Les LED passent par le BSP de la Nucleo (`BSP_LED_Toggle(LED_BLUE)`), pas par des `#define` dans `main.h`. La LED bleue clignote.
- Interface utilisateur commencée : `tools/web-dashboard/` (Web Bluetooth, vue 3D sans dépendance, simulateur du contrôleur qui produit les mêmes trames que la RA4E2). Les octets des exemples de la doc 04 § 6 sont retrouvés à l'identique.
- Phase 1 commencée sans matériel : `firmware/ra4e2/servo/feetech_frame` construit les trames PING, READ, WRITE, SYNC_READ et SYNC_WRITE et analyse les réponses (en-tête, longueur, somme de contrôle, réponses à la suite du SYNC_READ). 27 tests Unity, dont les vecteurs de la doc 07 § 8 ; couverture 100 % des lignes. Les trames restent à confirmer à l'analyseur logique sur un vrai servo.
- `servo_bus` : PING, READ, WRITE, SYNC_WRITE, SYNC_READ et détection au démarrage, avec délai maximal, écho du half-duplex, compteurs par servo, défauts `SERVO_MUET` et `ERREUR_SERVO`, servos présents configurables (banc : 2 et 3). Le matériel passe par trois fonctions (émettre, recevoir, vider), remplacées dans les tests par un faux bus qui rejoue des réponses. 33 tests ; six erreurs introduites exprès dans le code sont toutes détectées. Choix notés dans la doc 07 § 7.1.
- `servo_conv` : conversions angle (0,1°) ⇄ pas et ouverture de la pince ⇄ pas, en entiers, avec refus de toute valeur hors course. 14 tests, dont les allers-retours sur toute la course. Erreur trouvée par les tests… dans le test : j'avais compté 0,1° = 0,114 pas au lieu de 1,14.
- `safety/` : détection des défauts (`defauts`) et machine à états (`machine_etat`), avec les règles d'état des commandes (doc 03 § 5.4). 61 tests, couverture 100 % des lignes et des branches. Pour vérifier les tests, 18 bugs ont été injectés un à un : tous sont détectés. Ce contrôle a révélé un test trop faible (chronomètre démarré à 0), renforcé depuis. Points précisés dans la doc 02 § 5 et § 6 : homme mort par décélération, surchauffe et sous-tension qui décélèrent avant DEFAUT, pince hors collision, hystérésis.

## 19/12/2026

- `robot/trajectoire` : mouvement articulaire synchronisé (profil quintique, doc 08 § 4.1), durée minimale selon `v_max` et `a_max`, et arrêt contrôlé par ralentissement du temps (§ 4.3). 25 tests, couverture 100 % des lignes et des branches. Les tests ont trouvé un problème de précision en float : le profil reculait d'un cheveu près de l'arrivée. Il est corrigé en calculant la seconde moitié depuis l'autre bout. L'injection de bugs a révélé un trou, l'arrêt en sens négatif non vérifié, que j'ai comblé par un test.
- **Dimensions du bras** tirées du modèle URDF officiel du SO-ARM101 (PO-7, à vérifier au pied à coulisse) : h0 116,6 mm, épaule décalée de 30,4 mm, L1 116,0, L2 135,0, L3 159,4 mm.
- `robot/butees` et `robot/cinematique` : cinématique directe et inverse (coude en haut, singularité, bras tendu), avec contrôle des butées. 30 tests.
  - La cinématique directe retrouve, à 0,05 mm près, 4 poses calculées en 3D dans l'URDF par un script indépendant.
  - L'aller-retour reste sous 0,01° sur environ 9 000 combinaisons d'angles.
  - L'injection de bugs a révélé trois cas non vérifiés, désormais testés : le bras tendu un cheveu au-delà de la portée (NaN sans la marge), des butées hors course, et un roulis NaN.
- Page web : simulateur passé aux mêmes dimensions que le firmware, décalage de l'épaule compris. Écart de moins de 0,01 mm sur les 4 poses de référence ; une ligne droite simulée atteint la cible.
- `robot/ligne` : ligne droite cartésienne (doc 08 § 4.2). 22 tests.
  - L'outil reste à moins de 0,1 mm de la droite. L'arrêt contrôlé reste sur la droite.
  - Sont refusés : un bras coude en bas au départ, et un passage par l'axe de la base.
  - Une durée minimale tient compte de la vitesse des articulations le long du trajet.
  - En cas d'incident en route, le bras freine articulation par articulation.
  - Le test a montré que l'arrêt contrôlé dépassait `a_max` de 8 % (vitesses estimées avec un pas de retard) : il vise maintenant 90 % de `a_max`.
- `robot/planification` : acceptation et exécution de MOVE_JOINTS, MOVE_POSE (types 0 et 1) et HOME. 24 tests, couverture 100 %.
  - **Ordre des refus** : valeurs, état, puis faisabilité.
  - **Refus sans effet** : la machine à états et le mouvement ne changent que si tout est accepté.
  - **Doc 02 § 4.4 corrigée** : elle faisait passer la machine en MOUVEMENT avant de vérifier l'atteinte.
- `common/trame` et `common/messages` : couche trame (COBS, CRC, réception octet par octet avec compteurs) et sérialisation de tous les messages de la doc 03 dans les deux sens. 33 tests, couverture 100 %, 29 bugs injectés tous détectés.
  - Anti-doublon : la première commande après le démarrage est toujours exécutée, même avec `SEQ` = 0 (précisé dans la doc 03 § 9).
  - Phase 2, tâche 1 du plan : faite.
- `liaison/dispatcher` : traitement de chaque commande reçue de la WB09KE. 26 tests, couverture 100 %, 42 bugs injectés tous détectés.
  - **Chaîne** : anti-doublon, décodage, validation de la doc 03 § 5.4, machine à états ou planification, puis réponses (ACK, PARAMS ou INFO).
  - **Surveillance** : liaison muette et client BLE parti (doc 03 § 7).
  - **Provisoire** : SEQUENCE et SAVE_PARAMS rendent `ERREUR_INTERNE` en attendant les séquences et la data flash.
- `liaison/telemetrie` : INFO au démarrage, TELEMETRY_JOINTS à 20 Hz et TELEMETRY_POSE à 5 Hz (cinématique directe des angles mesurés). 11 tests, couverture 100 %, 32 bugs injectés sur 33 détectés (le survivant ne change rien sur PC ni sur Cortex-M).
  - La logique de la RA4E2 côté liaison est complète dans les deux sens ; il reste le pilote SCI et les tâches FreeRTOS.
- `robot/jog` : pilotage manuel articulaire et cartésien, démarré par le dispatcher à l'entrée en MANUEL. 21 tests, 100 % des lignes, 39 bugs injectés sur 40 détectés (le survivant est sous la résolution des consignes).
  - Freinage calculé en temps discret : arrêt pile sur la butée à vitesse exactement nulle. Les tests ont montré qu'une vitesse « un peu trop prudente » ne se voyait qu'au temps d'arrivée : le bras rampait vers la butée sans jamais s'arrêter.
  - En cartésien, l'outil ralentit tout seul près du bras tendu (vitesse des articulations limitée) et freine si le point d'arrêt sort des butées ou de l'espace atteignable.
- `robot/sequence` : 4 séquences de 32 points, apprentissage couple coupé (position mesurée) ou en MAINTIEN (consigne), rejeu une fois ou en boucle avec pause de 200 ms et pince. Branché au dispatcher (`SEQUENCE`, `sequences_non_vides`) et à la télémétrie (`point_courant`). 16 tests, couverture 100 %, 35 bugs injectés : 32 détectés, 2 ont révélé du code inutile, 1 équivalent.
  - Règle ajoutée au dispatcher : démarrer un mouvement (MOVE_*, HOME, rejeu, jog) annule les autres, pour qu'un mouvement laissé inachevé par un défaut ne reparte jamais.
  - Vider une séquence est refusé pendant un rejeu, comme l'ajout (doc 03 § 5.4 précisée).
- `taches/commande` : logique du cycle de 10 ms. Elle fait avancer le seul mouvement actif (rejeu, MOVE_*/HOME ou jog), signale la fin à la machine à états, et décide consignes, couple et écart de suivi selon l'état et les défauts. 18 tests de bout en bout (commandes de la liaison, supervision, cycles), couverture 100 %, 27 bugs injectés : 23 détectés, 1 branche inutile fusionnée, 3 équivalents.
  - Toutes les briques sans matériel sont maintenant reliées : une commande reçue de la WB09KE fait bouger les consignes jusqu'au retour en MAINTIEN.
- `taches/supervision` : cycle de 20 ms. Il rassemble les mesures pour la détection des défauts, fait tourner la machine à états, surveille la liaison et décide du rafraîchissement du watchdog (toutes les tâches surveillées doivent s'être signalées). 17 tests, couverture 100 %, 20 bugs injectés, tous détectés. Un test de bout en bout montre la chaîne complète : bras bloqué → écart de suivi → collision → arrêt sur la position mesurée avec couple réduit.
- **Projet e² studio de la RA4E2** (`firmware/ra4e2`, FSP 6.7.0, FreeRTOS) : 4 tâches autour de `cmd_cycle`, `sup_cycle` et `disp_traiter`, un seul mutex. Un faux bras et un scénario (`demo/`) remplacent les servos et le téléphone. Compilé par e² studio en ligne de commande : 0 erreur, 0 avertissement, 34,9 Ko de flash sur 128 et 13,9 Ko de RAM sur 40.
  - **Essayé sur la carte** ([mesures](mesures/2026-12-21_EP-01-EP-05_ra4e2-sans-servos.md)) : période de 9 996 à 10 003 µs, cinématique inverse en 49 µs au pire (limite 200), 13 collisions détectées en 13 tours, aucun refus. La liaison gardait le verrou 2,5 ms pendant la vérification d'une ligne droite.
  - **Verrou corrigé** : le mouvement est calculé sur une copie, hors du verrou, puis installé si l'état le permet toujours et si rien n'a changé. 9 tests de plus dans `dispatcher` (42), 22 bugs injectés dans la nouvelle partie, tous détectés après l'ajout d'un test. Mesuré sur la carte dans le pire cas : la liaison garde le verrou 34 µs au plus, au lieu de 2,5 ms, et `commande` attend 3 µs.
  - `demo` : 7 tests, dont deux tours complets de la chaîne ; 26 bugs injectés, tous détectés (3 ont d'abord survécu et ont ajouté des vérifications).
- **Console de test** (`taches/console`, `app/rtt`, `tools/console`) : piloter le faux bras en tapant `maintien`, `aller 30 50 -90 20 45`, `ligne`, `jog`, `seq`, `stop`… depuis le PC, par le câble de débogage (SEGGER RTT, écrit à la main). Essayée sur la carte : 249 s, 23 tours de démonstration lancés depuis la console, aucun refus, période de 9 995 à 10 004 µs.
  - Au premier essai, la console était introuvable : la bibliothèque J-Link ne cherchait qu'à partir de `0x20007000`, et le bloc est à `0x200048F0`. Le terminal cherche maintenant lui-même dans toute la RAM et donne l'adresse exacte.
  - Le compteur de cycles DWT reste figé après la déconnexion du débogueur : `stats` affichait une période de 0 µs. Les durées viennent maintenant de l'horloge de FreeRTOS (SysTick).
  - Le dispatcher accepte maintenant une source : la console subit les mêmes contrôles que le téléphone, et perdre le téléphone n'arrête pas un mouvement de la console.
  - Le scénario comptait HEARTBEAT et commandes avec le même `SEQ`, contrairement à la doc 03 § 4 : une commande avait une chance sur 256 de passer pour un doublon après une pause. Corrigé, avec un test.
  - 34 tests de plus ; 57 bugs injectés, tous détectés (3 ont d'abord survécu et ont renforcé des tests).
- **Watchdog matériel activé** (`app/watchdog`, `safety/cause_reset`, ES-09) : la carte redémarre si une tâche surveillée se bloque plus de 168 ms. La cause du redémarrage est lue, affichée par la console et placée dans `INFO`. La commande `geler` bloque une tâche exprès pour l'essai. **Essayé sur la carte** le 2026-12-22 : `commande`, `supervision`, `mesures` et `liaison` bloquées tour à tour, quatre redémarrages, cause « watchdog » à chaque fois ([mesures](mesures/2026-12-21_EP-01-EP-05_ra4e2-sans-servos.md)). Reste à vérifier : le bouton reset.
  - Le WDT est piloté par ses registres : le pilote FSP n'est pas dans le projet. Les codes viennent de `r_wdt.c` (FSP 6.7.0).
  - 4 tests de plus ; 12 bugs injectés, tous détectés.
- **Liaison série de la RA4E2** (`common/serie`, `app/liaison_uart`) : SCI0 sur D0 et D1, 115 200 bauds (réel : 115 741, soit 0,47 % d'écart). La carte envoie la télémétrie et exécute les commandes reçues. Commande `liaison` de la console pour les compteurs. **Essayée sur la carte** avec un fil entre D0 et D1 : 1 116 trames envoyées, 1 116 reçues, 0 erreur.
  - Avec `demo on` (6 tours, 0 refus) : 1 640 trames envoyées et reçues, 0 erreur ; période 9 986 à 10 014 µs, attente du verrou 4 µs, verrou pris par la liaison 37 µs, ligne droite 2 640 µs, plus petite pile libre 132 mots.
  - Pilote `r_sci_uart` ajouté dans `configuration.xml`, puis généré par e² studio en ligne de commande.
  - La RA4E2 n'a que deux SCI : la liaison prend SCI0, le bus servos prendra SCI9.
  - 10 tests de plus ; 23 bugs injectés, tous détectés (1 a d'abord survécu et a renforcé un test).
- **Liaison série de la WB09KE** (`wb09ke/passerelle`, `wb09ke/app`) : LPUART1 sur D15 et D14, car D0 et D1 ne sont pas reliées sur la Nucleo. Les trois boutons remplacent le téléphone. **Essayée sur les deux cartes** : plus de 5 000 messages, 0 erreur ; boutons, coupure et retour du câble fonctionnent.
  - **Défaut de conception trouvé et corrigé** : après un redémarrage de la WB09KE seule, `STOP` pouvait passer pour une réémission et être ignoré. La première commande après une connexion est maintenant un `GET_INFO`.
- **Service Bluetooth « Robot Arm »** (`wb09ke/passerelle/service`, `wb09ke/ble`) : 12 caractéristiques, nom `ArmCtrl`, pile Bluetooth de ST. La logique est testée sur PC : 14 tests, couverture 100 %. 31 bugs injectés, 30 détectés ; le dernier (longueur maximale) ne change pas le résultat, car `messages` refuse déjà ces longueurs. Compilé, **pas encore essayé sur la carte.**
  - **Client qui part pendant un mouvement** : la commande en cours aurait pu être réémise, et relancer le bras sans personne aux commandes. Tout est maintenant annulé au départ du client. Vérifié avec 150 départs à des moments différents, sur une ligne simulée qui abîme des octets.
  - **Deux problèmes dans le code de ST**, avec GCC 14.3 : un fichier assembleur refusé à l'édition de liens, et un en-tête que l'optimisation pouvait supprimer avant l'écriture en flash. Voir `firmware/wb09ke/st/README.md`.
  - Trouvé par un test : un redémarrage de la RA4E2 juste après la connexion passait inaperçu. Les commandes n'utilisent plus le `SEQ` 0.
  - 31 tests de plus, 39 bugs injectés, tous détectés.
- **Interface de pilotage refaite** (`tools/web-dashboard`), lancée par `tools/interface.cmd` : vue 3D en WebGL, bras visé montré avant de partir, poignée à tirer, clavier, réglages, mesures. Vérifiée en simulation et avec un faux Bluetooth lent, **pas encore avec la carte**.
  - Trouvé en relisant la file Bluetooth : un ordre encore en attente partait avant le STOP. STOP annule maintenant ce qui attend.
- Interface : apparence retravaillée. Le bras occupe toute la fenêtre sous des panneaux flottants, manette ronde, ombre douce, rapporteur au sol. Mêmes commandes qu'avant, revérifiées en simulation.
- **Premier essai du Bluetooth sur les cartes**, depuis l'interface PC et avec le faux bras : **réussi**. Couple, jog, pince, mouvement et STOP en plein trajet fonctionnent.
  - 1 751 notifications en 70 s environ, 0 sautée ; liaison série : 0 trame perdue, 0 erreur CRC, 0 réémission.
  - Réglages obtenus avec Windows : échange toutes les 40 ms, coupure vue en 1 s, donc ceux demandés (doc 04 § 1).
  - Reste à essayer : couper la connexion pendant un mouvement (le client est parti bras immobile), les réglages, les programmes et la ligne droite.

## 23/12/2026

- **Essai de coupure pendant un mouvement** (vitesse à 10 %) : le bras s'arrête bien au départ du client, à −22,7° pour une cible à −32°.
  - **Défaut trouvé** : après la fermeture de l'interface, Windows garde la connexion. Les notifications se sont arrêtées environ 12 s avant la déconnexion (450 au lieu de 800, 0 sautée), et le bras continuait seul pendant ce temps.
  - **Corrigé** : se désabonner de la télémétrie articulaire compte maintenant comme un départ. L'interface envoie aussi `STOP` si on la ferme pendant un mouvement. 1 test de plus, 9 bugs injectés, tous détectés.
  - **Réessayé sur la carte avec la 0.3.1 : réussi.** À la fermeture de l'interface, `STOP` arrive, puis la WB09KE voit que le client n'écoute plus. Le bras s'arrête en moins de 2 s, alors que Windows garde encore la connexion plus de 10 s.
  - Reste à essayer : la protection de la WB09KE seule, sans le `STOP` de l'interface (navigateur tué par le Gestionnaire des tâches).
- « Nos réglages refusés » ne s'affiche plus une fois les bons réglages en service. Version WB09KE : 0.3.1.
- **Pilote du bus des servos écrit** (`app/bus_sci`, `taches/bras_servos`), sur SCI9 à 1 Mbit/s. Le faux bras reste le choix par défaut (`app/choix_bras.h`).
  - Console : `bus` cherche les servos, `bus boucle` essaie le port avec un fil entre D11 et D12.
  - Trouvé par un test : la consigne et le couple partaient dans deux trames, et la première n'est pas acquittée. Perdue, elle aurait fait sauter le servo. Ils partent maintenant ensemble.
  - 21 tests de plus, 17 bugs injectés, tous détectés. Compilé avec le faux bras et avec les vrais servos.
  - **Port essayé sur la carte : réussi.** Fil entre D11 et D12 : 50 trames intactes sur 50, 699 µs par trame dont 640 sur la ligne. Sans le fil : 0 sur 50, comme attendu. Le cycle de commande n'est pas dérangé (9 977 à 10 023 µs).
  - Cet essai ne prouve pas le débit exact : l'émission et la réception ont la même horloge. À vérifier avec un vrai servo ou l'analyseur logique.
- **Mesure de la tension des servos écrite** (`app/tension_adc`, `safety/tension`), sur A0, pour reconnaître l'arrêt d'urgence (ES-10).
  - Un fil débranché sur A0 ressemble à un arrêt d'urgence, et aurait fait tomber le bras. Tant qu'un servo répond, la carte fait donc un arrêt contrôlé qui tient la position (doc 02 § 6).
  - Console : `tension` affiche la mesure, `tension on` la surveille aussi avec le faux bras. L'essai se fait avec un simple fil ([mode d'emploi](../firmware/ra4e2/README.md)).
  - 10 tests de plus, 12 bugs injectés : 11 détectés, le dernier après l'ajout d'une vérification. Compilé avec le faux bras et avec les vrais servos.
  - **Essayée sur la carte avec un fil : réussi.** A0 sur 3V3 : 13 300 mV. Fil déplacé vers GND en MAINTIEN : DEFAUT, sous-tension puis arrêt d'urgence. Acquittement refusé tant que la cause est là, accepté ensuite. 0 échec de l'ADC, période de 9 983 à 10 017 µs.
  - La sous-tension vient en premier : pendant le déplacement du fil, A0 n'est relié à rien et sa tension baisse peu à peu.
  - Reste à vérifier : la précision avec les résistances, le délai de détection, et l'essai avec le vrai bouton et les servos.
- **Réveil de `commande` par le timer GPT0 écrit** (`app/cadence`), à la place du tick de FreeRTOS.
  - Trouvé en relisant : le bus des servos réveille la même tâche par la même notification. Un réveil tardif du bus aurait lancé un cycle en trop, seulement avec les vrais servos. Le GPT a maintenant son propre compteur.
  - Un cycle en retard est sauté et compté. Avant, il était rattrapé par des cycles collés les uns aux autres.
  - `stats` affiche le retard du réveil et les cycles sautés.
  - 8 tests avec un faux timer et un faux FreeRTOS, 9 bugs injectés, tous détectés.
  - **Essayé sur la carte avec le faux bras : réussi.** 7 374 cycles (74 s, 8 tours de démonstration), aucun sauté. Période de 9 980 à 10 020 µs, réveil en 36 µs au pire, attente du verrou de 10 µs au pire. `geler commande` : la carte redémarre seule par le watchdog.
  - La période varie autant qu'avant (9 983 à 10 017 µs à l'essai précédent) : le tick de FreeRTOS était déjà régulier.
  - Reste à vérifier : le cycle avec les vrais servos, et la gigue à l'analyseur logique.
- **Essais Bluetooth de l'interface**, avec les deux cartes et le faux bras :
  - **Ligne droite : réussi.** x reste à 297 mm et z entre 108,7 et 109 mm, arrivée à y = 120 mm en 5 à 6 s à 50 %.
  - **Réglages : réussi.** Base de 0 à 90° en 5 à 6 s à 30 °/s, puis plus vite une fois 60 °/s remis.
  - **Programmes : essai partiel.** Ajout, lecture, boucle et STOP répondent, mais chaque programme n'avait qu'un point. L'enchaînement est essayé plus bas.
  - Liaison série : 0 trame perdue, 0 erreur CRC ; 7 920 notifications, 0 sautée ; 70 034 cycles, aucun sauté.
  - **Navigateur tué pendant un mouvement : défaut trouvé.** Le bras a fini son trajet (90,5°). Windows a gardé la connexion et les abonnements : la WB09KE n'a vu le départ qu'au moins 15 s plus tard (heure de la coupure déduite des fichiers du navigateur).
  - **Corrigé** : l'interface envoie « je suis là » toutes les 500 ms, et la WB09KE arrête le bras après 2 s de silence (doc 04 § 1). Version WB09KE : 0.4.0. 3 tests de plus, 17 bugs injectés : 15 détectés, un de plus après l'ajout d'une vérification ; le dernier ne change pas le comportement. 
  - **Réessayé sur la carte avec la 0.4.0 : réussi.** Navigateur tué à 10 % : la WB09KE annonce que le client ne donne plus signe de vie, et la base s'arrête à 23,3° pour une cible à 90°. Le délai exact depuis la coupure n'a pas été mesuré (2 s prévues).
  - **Programme de 3 points lu en boucle : réussi.** Deux tours complets dans le bon ordre, puis STOP : le bras tient sa position.
- **Sauvegarde en data flash** (EF-14) : réglages et programmes gardés après extinction. `SAVE_PARAMS` et `SEQUENCE` sauvegarder ne rendent plus `ERREUR_INTERNE` d'office.
  - Chaque fiche existe en deux copies : une coupure pendant l'écriture ne perd jamais la sauvegarde précédente. Testé sur PC en coupant à chacune des opérations.
  - L'écriture se fait hors du verrou, et l'ACK attend le vrai résultat.
  - Problème évité : `memoire effacer` dure plus longtemps que le délai du watchdog. Une sauvegarde venue du Bluetooth au même moment aurait attendu sans donner signe de vie, et la carte aurait redémarré.
  - Console : `sauver`, `seq sauver n`, `memoire`, `memoire effacer` ; durée dans `stats`.
  - 20 tests de plus, 51 bugs injectés, tous détectés (5 seulement après l'ajout de vérifications). Compilé avec le faux bras et avec les vrais servos.
  - **Écriture essayée sur la carte avec le faux bras : réussie.** Réglages et programme de 2 points écrits deux fois, en 3,9 ms au pire (un bloc chacun). 20 374 cycles, aucun sauté ; période de 9 978 à 10 022 µs ; watchdog rafraîchi toutes les 60 ms au plus.
  - **Relecture après une coupure de l'alimentation : réussie.** Le programme et les réglages sont revenus (constaté à l'essai, sans relevé de console).
  - Reste à mesurer : la durée d'écriture d'un programme de 32 points (7 blocs).
- **Suite** : commander le reste de l'étape 1 (2 × STS3215M 1:345 7,4 V, carte d'adaptation, arrêt d'urgence, analyseur logique).
