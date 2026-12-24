# 01 — Cahier des charges

| Version | Date | Statut |
|---|---|---|
| 0.2 | 18/12/2026 | Brouillon — passage du moteur DC au bras robotique |
| 0.1 | 16/12/2026 | Contrôleur de vitesse de moteur DC (abandonné) |

## 1. Contexte et objectif

Concevoir le **contrôleur d'un bras robotique à 6 servomoteurs série**, piloté et supervisé à distance en **Bluetooth Low Energy** depuis un smartphone ou un PC.

Le projet sert de vitrine (portfolio) et doit démontrer des compétences d'ingénieur embarqué :
C sans Arduino, temps réel, pilote de bus série, cinématique, protocole de communication, BLE, sûreté de fonctionnement et qualité logicielle.

| Élément | Rôle |
|---|---|
| **FPB-RA4E2** (Renesas, Cortex-M33 100 MHz avec FPU) | Contrôleur : bus servos, trajectoires, cinématique, sécurité |
| **NUCLEO-WB09KE** (ST, Cortex-M0+ 64 MHz, BLE 5.4) | Passerelle BLE ⇄ UART vers la RA4E2 |
| **Bras SO-ARM101** (open source, pièces imprimées en 3D) | Mécanique : 5 articulations + pince |
| **6 servos Feetech STS3215** | Actionneurs « intelligents » sur un bus série half-duplex, avec retour de position, charge, tension et température |

## 2. Périmètre

**Inclus**
- Pilote du bus des servos STS3215 écrit de zéro (pas de bibliothèque Arduino ni SDK Feetech)
- Mouvements articulaires synchronisés (toutes les articulations arrivent ensemble), profils de vitesse lissés
- Cinématique directe et inverse, mouvements en coordonnées cartésiennes
- Pilotage manuel (« jog ») et enregistrement / rejeu de séquences de points (*teach & replay*)
- Surveillance : charge, température, tension, écart de suivi, détection de collision
- Pilotage et télémétrie en BLE (appli générique et page Web Bluetooth avec vue 3D)
- Tests unitaires, intégration continue, documentation

**Exclus (pour l'instant)**
- Bras « maître » de téléopération (le *leader arm* du projet SO-ARM) — évolution possible
- Vision, apprentissage automatique (le cadre LeRobot n'est pas utilisé)
- Évitement d'obstacles, planification de trajectoire avec collisions
- Application mobile native (on utilise nRF Connect / ST BLE Toolbox / Web Bluetooth)

## 3. Vocabulaire

| Terme | Signification |
|---|---|
| Articulation | Un des 6 servos. Numérotés 1 à 6 de la base vers la pince (§ 1 de la [doc 08](08-cinematique-trajectoires.md)) |
| Angle articulaire | Position d'une articulation, en 0,1° (`i16`), 0 = position de référence |
| Pose | Position de l'outil dans l'espace : x, y, z en mm et orientation (tangage, roulis) en 0,1° |
| Butées logicielles | Angles min et max autorisés pour chaque articulation, plus stricts que la mécanique |
| Écart de suivi | Différence entre l'angle commandé et l'angle mesuré par le servo |
| Bus servos | Ligne série half-duplex à 1 Mbit/s qui relie la RA4E2 aux 6 servos ([doc 07](07-bus-servos.md)) |
| Liaison | Lien UART entre la WB09KE et la RA4E2 ([doc 03](03-protocole-uart.md)) |

Les états du système (RELÂCHÉ, MAINTIEN, MOUVEMENT, MANUEL, ARRÊT_CONTRÔLÉ, DÉFAUT) sont définis dans [02 — Architecture](02-architecture.md#5-machine-à-états).

## 4. Exigences

Chaque exigence a un identifiant, la version du projet où elle doit être faite et la méthode de vérification.
La colonne « Version » renvoie aux phases du [plan de développement](06-plan-de-developpement.md).

### 4.1 Exigences fonctionnelles (EF)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EF-01 | La RA4E2 détecte les 6 servos au démarrage (ping des ID 1 à 6) et signale ceux qui manquent. | V1 | Débrancher un servo |
| EF-02 | La RA4E2 lit la position des 6 servos à chaque cycle de commande, et leur charge, tension et température au moins toutes les 100 ms. | V1 | Console + analyseur logique |
| EF-03 | Un mouvement articulaire amène les 6 articulations vers des angles cibles en une durée donnée, **toutes en même temps**, avec un profil de vitesse lissé (sans à-coup au départ ni à l'arrivée). | V1 | Courbes angle / temps |
| EF-04 | Chaque articulation a des butées logicielles. Une cible hors butées est **refusée**, jamais tronquée. | V1 | Tests unitaires + test |
| EF-05 | La pince s'ouvre et se ferme avec une limite de couple réglable, pour saisir un objet sans l'écraser. | V1 | Saisie d'un gobelet en plastique |
| EF-06 | Une console de debug (SEGGER RTT ou UART) affiche l'état et accepte des commandes de test (`ping`, `move`, `relache`…). | V1 | Démo |
| EF-07 | La cinématique directe calcule la pose de l'outil à partir des angles mesurés. | V2 | Mesure avec une règle, comparaison au calcul |
| EF-08 | La cinématique inverse calcule les angles qui amènent l'outil à une pose donnée. Une pose inaccessible est refusée. | V2 | Tests unitaires (aller-retour) + test |
| EF-09 | Un mouvement cartésien déplace l'outil **en ligne droite** jusqu'à une pose cible. | V2 | Tracé d'un trait avec un feutre |
| EF-10 | Mode « apprentissage » : couple coupé, l'utilisateur guide le bras à la main et enregistre des points ; le bras rejoue ensuite la séquence, une fois ou en boucle. | V2 | Démo |
| EF-11 | Depuis un client BLE, l'utilisateur peut changer de mode, envoyer un mouvement articulaire ou cartésien, piloter en manuel (jog), commander la pince, gérer les séquences et acquitter un défaut. | V3 | Test avec nRF Connect |
| EF-12 | Le système envoie en BLE les angles des 6 articulations à 20 Hz, et la pose, le courant et la tension à 5 Hz. | V3 | Test |
| EF-13 | Une page web (Web Bluetooth) affiche le bras en 3D en temps réel et permet de le piloter. | V3 (bonus) | Démo |
| EF-14 | Les paramètres et jusqu'à 4 séquences de 32 points sont sauvegardés en data flash, à la demande, et rechargés au démarrage. | V4 | Coupure puis redémarrage |

### 4.2 Exigences de performance (EP)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EP-01 | Le cycle de commande (lecture des positions, calcul de la trajectoire, envoi des consignes) s'exécute toutes les 10 ms (100 Hz). | V1 | Broche de test + analyseur logique |
| EP-02 | La gigue du cycle de commande reste inférieure à 100 µs. | V1 | Analyseur logique |
| EP-03 | Les échanges sur le bus servos d'un cycle (écriture des 6 consignes + lecture des 6 positions) durent moins de 3 ms. | V1 | Analyseur logique |
| EP-04 | Répétabilité : en revenant 10 fois sur le même point, l'outil reste dans un cercle de 3 mm. | V2 | Feutre sur papier millimétré |
| EP-05 | Le calcul de la cinématique inverse prend moins de 200 µs sur la RA4E2. | V2 | Mesure sur la cible (SysTick) |
| EP-06 | Entre l'écriture BLE d'une commande et le début du mouvement : < 150 ms. | V3 | Horodatage + analyseur logique |
| EP-07 | La charge CPU de la RA4E2 reste inférieure à 50 %. | V1 | Statistiques d'exécution FreeRTOS |

### 4.3 Exigences de sûreté (ES)

> **Particularité d'un bras** : couper le couple fait **tomber** le bras sous son propre poids. L'état sûr par défaut n'est donc pas « tout couper » mais **s'arrêter et tenir la position**. Le couple n'est coupé que sur demande explicite, ou par l'arrêt d'urgence matériel.

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| ES-01 | La RA4E2 est la **seule autorité** sur le bras. Elle reste dans un état sûr même si la WB09KE plante ou est débranchée. | V3 | Débrancher la WB09KE pendant un mouvement |
| ES-02 | Perte de liaison UART (aucune trame valide pendant 300 ms) pendant un mouvement commandé par la liaison → arrêt contrôlé (décélération) puis MAINTIEN. | V3 | Débrancher le fil RX |
| ES-03 | Déconnexion du client BLE pendant un mouvement → arrêt contrôlé puis MAINTIEN. | V3 | Couper le Bluetooth du téléphone |
| ES-04 | Pilotage manuel (jog) à « homme mort » : sans nouvelle commande de jog pendant 200 ms, le mouvement s'arrête. | V3 | Arrêter l'envoi |
| ES-05 | Collision : écart de suivi > seuil pendant 100 ms, ou charge > seuil, sur une articulation → arrêt immédiat, maintien en position avec couple réduit, état DÉFAUT. | V4 | Bloquer le bras avec un carton |
| ES-06 | Surchauffe (température > seuil), sous-tension du bus, servo muet (3 absences de réponse consécutives) ou erreur signalée par un servo → état DÉFAUT. | V4 | Seuil abaissé pour le test, débrancher un servo |
| ES-07 | On ne sort de DÉFAUT que par un acquittement explicite, si la cause a disparu, et on revient en MAINTIEN. Le bras ne repart **jamais** tout seul. | V4 | Test |
| ES-08 | Avant d'activer le couple, la consigne de chaque servo est mise égale à sa position mesurée : **aucun saut** à l'activation. | V1 | Activer le couple, bras tenu dans une position quelconque |
| ES-09 | Un watchdog matériel est actif sur les deux MCU. La cause du dernier reset est lue au démarrage et remontée. | V4 | Bloquer volontairement une tâche |
| ES-10 | Un bouton d'arrêt d'urgence coupe l'alimentation des servos **matériellement**, sans passer par le logiciel. La RA4E2 détecte la coupure et passe en DÉFAUT. | V1 | Appui pendant un mouvement |
| ES-11 | Une commande hors limites (cible hors butées, pose inaccessible, durée trop courte pour les vitesses max) est **refusée** avec un code d'erreur. | V1 | Tests unitaires + test |

### 4.4 Exigences de consommation (EC) — WB09KE

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EC-01 | Sans client connecté : advertising rapide (100 ms) pendant 30 s, puis lent (1 s). | V4 | nRF Connect |
| EC-02 | Le MCU passe en mode basse consommation entre deux événements. | V4 | Mesure de courant |
| EC-03 | La consommation du MCU seul est mesurée dans chaque situation (advertising, connecté, inactif) et documentée. | V4 | Cavalier de mesure de courant de la Nucleo |

### 4.5 Exigences de sécurité BLE (ESB)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| ESB-01 | Les écritures ne sont acceptées que sur une liaison chiffrée et appairée (LE Secure Connections + bonding). | V4 | Écriture refusée sans appairage |
| ESB-02 | L'appairage n'est possible que pendant une fenêtre ouverte par un appui long sur un bouton de la Nucleo. | V4 | Test |

### 4.6 Exigences logicielles et qualité (EL)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EL-01 | Code en C (C11), sans framework Arduino. | Toutes | Revue |
| EL-02 | RA4E2 : e² studio + FSP + FreeRTOS. WB09KE : STM32CubeIDE + STM32CubeWB0 (pile BLE ST). | Toutes | Revue |
| EL-03 | La logique indépendante du matériel (protocoles, CRC, COBS, trames servos, trajectoires, cinématique, machine à états, défauts) est séparée des pilotes et compile sur PC. | V1 | Build PC |
| EL-04 | Ces modules ont des tests unitaires (Unity), avec une couverture ≥ 80 %. | V2 | Rapport de couverture |
| EL-05 | Intégration continue (GitHub Actions) : tests unitaires à chaque push, puis compilation des firmwares (objectif). | V4 | Badge CI |
| EL-06 | Règles de codage inspirées de MISRA C : types à taille fixe, pas d'allocation dynamique après l'initialisation, pas de récursion. | Toutes | Revue + analyse statique (cppcheck) |
| EL-07 | Dépôt Git propre : commits lisibles, une version taguée par jalon (v1.0 à v4.0). | Toutes | Historique Git |

## 5. Contraintes

- **Matériel** : FPB-RA4E2, NUCLEO-WB09KE, bras SO-ARM101 avec 6 STS3215. Voir [05 — Matériel et câblage](05-materiel-cablage.md).
- **Alimentation** : servos sur une alimentation séparée de **7,4 V, 5 A minimum** (servos STS3215M 1:345, plage 6 à 7,4 V). Toutes les masses sont reliées. Les cartes sont alimentées par leur USB pendant le développement.
- **Niveaux logiques** : tout en 3,3 V côté MCU. Le bus servos passe par une carte d'adaptation half-duplex.
- **Poste de travail** : le bras est fixé à la table (serre-joints), dans une zone dégagée. Personne ne met la main dans la zone de travail pendant un mouvement automatique.
- **Budget achats** : en deux étapes ([fiche d'achats § 1](fiche-achats.md#1-achat-en-deux-étapes)) — environ 50 à 70 € pour un banc de test à 2 servos (phases 0 et 1), puis 80 à 150 € pour compléter le bras (phase 2). Ordres de grandeur à vérifier.

## 6. Scénario de démonstration (recette finale)

1. Mise sous tension → les 6 servos sont détectés, état RELÂCHÉ, la WB09KE fait de l'advertising BLE.
2. Connexion depuis le téléphone, passage en MAINTIEN (le bras ne bouge pas), puis HOME → position de repos.
3. Mouvement cartésien : l'outil trace un carré de 10 cm avec un feutre.
4. Apprentissage : on guide le bras à la main sur 4 points, puis il rejoue la séquence « prendre un gobelet, le déposer ailleurs » en boucle.
5. Un carton posé sur la trajectoire → collision détectée, arrêt, défaut affiché. Acquittement → MAINTIEN.
6. Relance puis coupure du Bluetooth du téléphone → arrêt contrôlé, le bras tient sa position.
7. Appui sur l'arrêt d'urgence → alimentation des servos coupée, DÉFAUT affiché.
8. Coupure de l'alimentation puis redémarrage → les séquences enregistrées sont conservées.

## 7. Points ouverts

| # | Question | Impact |
|---|---|---|
| PO-1 | ~~Version des servos~~ **Tranché le 18/12/2026** : Feetech STS3215M, réduction 1:345, 6 à 7,4 V, 19,5 kg·cm et 2,5 A bloqué à 7,4 V, 60 °C max (fiche du vendeur). Reste à confirmer à la réception que le suffixe « M » ne change ni le protocole ni les registres | Alimentation 7,4 V / 5 A, seuils de tension et de température |
| PO-2 | Affectation des broches sur les deux cartes | [Doc 05](05-materiel-cablage.md) |
| PO-3 | Débogueur de la FPB-RA4E2 : port série virtuel disponible ? | **SEGGER RTT.** Windows voit bien un port série de la sonde, mais la configuration FSP de la carte n'y relie aucune broche du microcontrôleur |
| ~~PO-4~~ | Méthode d'appairage BLE : **tranché le 23/12/2026**, code tiré au hasard et affiché par le port série USB ([doc 04 § 5](04-service-ble.md#5-sécurité)) | ESB-01 |
| PO-5 | Le SCI de la RA4E2 atteint-il 1 Mbit/s avec une erreur < 2 % ? Sinon, passer les servos à 500 kbit/s. *Oui par le calcul : 996 908 bit/s, soit 0,31 % d'erreur. À mesurer sur la carte* | [Doc 07](07-bus-servos.md) |
| PO-6 | Carte d'adaptation half-duplex : celle du kit, une Waveshare *Bus Servo Adapter (A)*, ou un tampon 3 états fait maison ; niveaux logiques à vérifier | [Doc 05](05-materiel-cablage.md) |
| PO-7 | Dimensions exactes des segments du SO-ARM101 (à relever dans les fichiers du dépôt officiel, puis à mesurer) | [Doc 08](08-cinematique-trajectoires.md) |
