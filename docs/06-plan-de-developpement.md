# 06 — Plan de développement

| Version | Date | Statut |
|---|---|---|
| 0.2 | 18/12/2026 | Brouillon — bras robotique |
| 0.1 | 16/12/2026 | Moteur DC (abandonné) |

Les durées sont indicatives, pour un rythme d'environ **6 à 8 h par semaine**. Total : environ 4 mois, plus les livraisons.

Le matériel est acheté **en deux étapes** ([fiche d'achats § 1](fiche-achats.md#1-achat-en-deux-étapes)) : un banc de test à 2 servos pour les phases 0 et 1, puis le bras complet avant la phase 2.

| Phase | Contenu | Matériel | Durée | Tag Git |
|---|---|---|---|---|
| 0 | Mise en place | Cartes + achat étape 1 | 1 à 2 semaines | — |
| 1 | Bus servos et mouvements articulaires | **Banc de 2 servos** | 4 semaines | `v1.0` |
| 2 | Montage du bras, cinématique et séquences | **Bras complet** (achat étape 2) | 4 semaines | `v2.0` |
| 3 | Connexion BLE | 3 à 4 semaines | `v3.0` |
| 4 | Robustesse et finitions portfolio | 3 semaines | `v4.0` |

---

## Phase 0 — Mise en place

**Tâches**
1. **Commander l'étape 1 tout de suite** ([fiche d'achats](fiche-achats.md#étape-1--banc-de-test-maintenant)) : 2 servos, carte d'adaptation, alimentation, arrêt d'urgence. La livraison prend souvent 1 à 3 semaines.
2. Outils : e² studio + FSP, STM32CubeIDE + STM32CubeWB0, Git, Python 3 *(déjà installés)* ; PulseView *(à installer)*.
3. Sur chaque carte : faire clignoter une LED, afficher un message (RTT ou UART), faire du pas à pas au débogueur.
4. Dépôt GitHub, `.gitignore`, licence *(fait)*.
5. `firmware/common/` : CRC-16 et COBS avec tests sur PC *(fait : 25 tests, couverture 100 %)*.
6. **À la réception des 2 servos** :
   - contrôles de la [fiche d'achats § 4](fiche-achats.md#4-contrôles-à-la-réception) ;
   - outil Python `tools/servo-setup/` (pyserial) : PING, attribution des ID, lecture de position. C'est aussi le premier contact avec le protocole Feetech, **depuis le PC**, avant de l'écrire en C ;
   - donner aux 2 servos les ID **2 et 3** (épaule et coude) : ce sont ceux qui portent le plus de charge, et ils garderont ces ID dans le bras ;
   - les fixer sur une planche avec un bras de servo marqué : c'est le **banc de test**.

**Terminé quand** : les deux cartes se programment et se déboguent, et les 2 servos du banc répondent aux PING depuis le PC.

---

## Phase 1 — Bus servos et mouvements articulaires (V1, RA4E2 seule, banc de 2 servos)

Tout le logiciel est écrit pour **6 servos**, mais la liste des servos présents est un paramètre : sur le banc, seuls les ID 2 et 3 sont déclarés. Les servos absents ne sont ni interrogés ni comptés en défaut. On passe à 6 en phase 2 sans toucher au code, en changeant seulement la configuration.

**Tâches**
1. **`servo/feetech_frame`** : construction et analyse des trames, avec tests sur PC (vecteurs de la [doc 07 § 8](07-bus-servos.md#8-vecteurs-de-test)).
2. **Pilote du bus** sur la RA4E2 : SCI à 1 Mbit/s (vérifier PO-5), gestion de la direction et de l'écho, délai maximal. Vérifier les trames à l'analyseur logique (décodage UART dans PulseView).
3. **Console** : `ping`, `lire <id>`, `couple <id> on|off`, `aller <id> <angle>`. *La console existe ([mode d'emploi](../firmware/ra4e2/README.md#piloter-le-bras-depuis-le-pc)) et pilote le bras entier ; restent les commandes par servo, avec le vrai bus.*
4. **Architecture FreeRTOS** : cycle de commande à 100 Hz réveillé par un GPT, `SYNC_READ` + `SYNC_WRITE`, diagnostic tournant. Mesurer période, gigue et durée du bus sur `DBG_CYCLE` / `DBG_BUS`. *Le réveil par GPT est essayé sur la carte avec le faux bras ; restent les vrais servos et les mesures à l'analyseur logique.*
5. **Trajectoire articulaire synchronisée** (profil quintique), durée minimale, butées logicielles, avec tests sur PC.
6. **Machine à états** RELACHE / MAINTIEN / MOUVEMENT, activation du couple sans saut (ES-08), pince avec limite de couple.
7. **Arrêt d'urgence** câblé et détecté par l'ADC (ES-10). *La mesure et la détection sont écrites, testées sur PC et essayées sur la carte avec un fil ; restent le diviseur et le câblage du bouton.*

**Exigences couvertes** : EF-01 à EF-06, EP-01 à EP-03, EP-07, ES-08, ES-10, ES-11, EL-03.

**Terminé quand** : toutes ces exigences sont vérifiées et les mesures sont rangées dans `docs/mesures/`. On pose le tag `v1.0`.

**Vérification sur le banc** : les exigences qui parlent de 6 servos (EF-01 à EF-03, EP-03) sont vérifiées avec 2 servos ; la durée du bus pour 6 servos est extrapolée (doc 07 § 6), puis mesurée pour de bon en phase 2.

**Pour le portfolio** : la capture de l'analyseur logique montrant un cycle complet (requête, réponses, écriture synchronisée) et les courbes angle / temps de 2 servos qui arrivent ensemble malgré des courses différentes.

---

## Phase 2 — Montage du bras, cinématique et séquences (V2)

**Tâches**
0. **Commander l'étape 2** dès que la phase 1 avance bien ([fiche d'achats](fiche-achats.md#étape-2--bras-complet-avant-la-phase-2)) : 4 servos de la même référence et les pièces imprimées. À la réception : ID 1, 4, 5, 6, montage, calibrage ([doc 08 § 5](08-cinematique-trajectoires.md#5-calibrage)), puis passage de la configuration à 6 servos. Vérifier à nouveau EF-01 à EF-03 et EP-03 avec le bras complet.
1. **Dimensions** du bras (PO-7) : modèle URDF du dépôt officiel, puis mesure.
2. **Cinématique directe et inverse** en C, avec tests sur PC (aller-retour, poses inaccessibles), puis mesure de la durée sur la cible (EP-05). *Fait : [49 µs au pire](mesures/2026-12-21_EP-01-EP-05_ra4e2-sans-servos.md).*
3. **Mouvement cartésien en ligne droite**, avec vérification préalable de tout le trajet.
4. **Jog** depuis la console (articulaire et cartésien), avec l'homme mort. *La logique est écrite et testée sur PC (`robot/jog`), et la commande `jog` de la console l'utilise. À essayer sur le vrai bras.*
5. **Apprentissage et rejeu** de séquences. *La logique est écrite et testée sur PC (`robot/sequence`, commande `SEQUENCE` de la liaison) ; commande `seq` de la console.*
6. **Répétabilité** : 10 retours sur un point, feutre sur papier millimétré (EP-04).

**Exigences couvertes** : EF-07 à EF-10, EP-04, EP-05, EL-04.

**Terminé quand** : le bras trace un carré au feutre depuis la console et rejoue une séquence « prendre et poser ». On pose le tag `v2.0`.

**Pour le portfolio** : vidéo du carré au feutre et de la séquence, avec le schéma de la cinématique inverse.

---

## Phase 3 — Connexion BLE (V3)

**Tâches**
1. ~~**Messages de la liaison** dans `firmware/common/` (sérialisation, couche trame), avec tests sur PC.~~ Fait le 19/12/2026 (`trame`, `messages`).
2. **WB09KE, BLE seul** (service écrit et essayé sur la carte le 22/12/2026, depuis un PC) :
   - lancer un exemple BLE de STM32CubeWB0 ;
   - créer le service de la [doc 04](04-service-ble.md) ;
   - le tester avec nRF Connect, en simulant la télémétrie.
3. **Liaison UART** des deux côtés : réception, ACK et réémission, heartbeat, compteurs. Vérifier à l'analyseur logique. Côté RA4E2, la logique est écrite et testée sur PC (`liaison/dispatcher` et `liaison/telemetrie`) ; le pilote SCI et la tâche FreeRTOS sont écrits (`common/serie`, `app/liaison_uart`) et essayés sur la carte, D0 relié à D1 (1 116 trames, 0 erreur). Côté WB09KE, écrit (`wb09ke/passerelle`) et essayé avec la RA4E2 le 22/12/2026 : boutons, coupure et retour du câble.
4. **Passerelle complète** : pilotage du bras depuis le téléphone.
5. **Tests de sûreté** : débrancher la WB09KE, couper le Bluetooth, débrancher le fil RX, arrêter les `JOG` (ES-01 à ES-04).
6. **Bonus** : page Web Bluetooth avec vue 3D (`tools/web-dashboard/`).

**Exigences couvertes** : EF-11 à EF-13, EP-06, ES-01 à ES-04.

**Terminé quand** : toutes ces exigences sont vérifiées. On pose le tag `v3.0`.

**Pour le portfolio** : vidéo de 30 s (pilotage au téléphone avec la vue 3D qui suit le vrai bras).

---

## Phase 4 — Robustesse et finitions (V4)

**Tâches**
1. **Détection des défauts** (ES-05 à ES-07) et campagne d'injection : carton sur la trajectoire, servo débranché, seuil de température abaissé, alimentation coupée. Chaque essai est consigné dans un tableau.
2. **Watchdogs** sur les deux cartes, et remontée de la cause du reset (ES-09). *Côté RA4E2, tout est écrit (`taches/supervision`, `app/watchdog`, `safety/cause_reset`) ; essayé sur la carte avec la commande `geler` de la console (4 tâches sur 4) ; reste à vérifier la cause « bouton reset ». Côté WB09KE, écrit (`app/watchdog`, `passerelle/redemarrage`) et essayé sur la carte avec B3 enfoncé 10 s.*
3. **Data flash** (EF-14) : paramètres et séquences, chacun en deux copies avec un numéro de version et un CRC. Si aucune n'est valide, on charge les valeurs par défaut. *Écrit et testé sur PC (`taches/stockage`), essayé sur la carte avec le faux bras (`app/flash_donnees`) : réglages et programme retrouvés après une coupure.*
4. **Sécurité BLE** (ESB-01, ESB-02) : code tiré au hasard et affiché par le port série USB (PO-4). *Écrit, règles testées sur PC (`passerelle/appairage`), essayé sur la carte : refus, bon et mauvais code, reconnexion sans code après une coupure, oubli des appareils. Reste à essayer : déconnexion à 10 s d'un client non autorisé.*
5. **Basse consommation de la WB09KE** (EC-01 à EC-03). *EC-01 et EC-02 écrits : le processeur dort entre deux événements (`app/sommeil`). Essayé sur la carte : éveillé moins de 19 % du temps. Reste à mesurer le courant (EC-03).*
6. **Intégration continue (GitHub Actions)** : tests unitaires, couverture, cppcheck, et si possible compilation des deux firmwares. *Les quatre sont écrits (`.github/workflows/tests.yml`). La compilation des firmwares marche sur PC ; premier passage sur GitHub à vérifier.*
7. **README final** : photo, GIF de démo, schéma, résultats chiffrés, « Difficultés rencontrées et solutions ».
8. **Bonus** : version anglaise des docs principales, shield KiCad.

**Exigences couvertes** : EF-14, ES-05 à ES-09, EC-01 à EC-03, ESB-01, ESB-02, EL-05.

**Terminé quand** : toutes les exigences sont vérifiées et le scénario de démonstration de la [doc 01 § 6](01-cahier-des-charges.md#6-scénario-de-démonstration-recette-finale) passe en entier. On pose le tag `v4.0`.

**Pour le portfolio** : le tableau « défaut injecté → réaction mesurée », la vidéo de démo complète, une ligne de CV et un post LinkedIn.

---

## Conseils de méthode

- **Une chose à la fois** : chaque étape doit marcher et être commitée avant de passer à la suivante.
- **Prudence avec le bras** : premiers essais à vitesse réduite (`v_max_articulaire` bas), bras au-dessus de la table, main sur l'arrêt d'urgence.
- **Valider sur PC d'abord** : le protocole Feetech avec le script Python, la cinématique avec les tests unitaires, avant de les faire tourner sur la cible.
- **Tenir un journal** (`docs/journal.md`) : une ligne par séance, avec ce qui a été fait, les problèmes et les solutions. C'est une mine d'or pour le README final et pour les entretiens.
- **Mettre à jour les specs** quand une décision change, et noter la nouvelle version dans l'en-tête du document.
