# 06 — Plan de développement

| Version | Date | Statut |
|---|---|---|
| 0.1 | 16/12/2026 | Brouillon |

Les durées sont indicatives, pour un rythme d'environ **6 à 8 h par semaine**. Total : environ 3 mois.

| Phase | Contenu | Durée | Tag Git |
|---|---|---|---|
| 0 | Mise en place | 1 semaine | — |
| 1 | Régulation (RA4E2 seule) | 4 semaines | `v1.0` |
| 2 | Connexion BLE | 3 à 4 semaines | `v2.0` |
| 3 | Robustesse | 3 semaines | `v3.0` |
| 4 | Finitions portfolio | 1 à 2 semaines | `v3.x` |

---

## Phase 0 — Mise en place

**Tâches**
1. **Commander le matériel tout de suite** ([doc 05](05-materiel-cablage.md#1-liste-du-matériel)) : la livraison prend souvent 1 à 3 semaines.
2. Installer e² studio + FSP, STM32CubeIDE + STM32CubeWB0, Git, PulseView, Python 3.
3. Sur chaque carte : faire clignoter une LED, afficher un message (RTT ou UART), faire du pas à pas au débogueur.
4. Créer le dépôt GitHub avec cette arborescence, un `.gitignore` adapté aux deux IDE et une licence (MIT par exemple).
5. **En attendant le matériel** : commencer `firmware/common/` (CRC, COBS) et ses tests sur PC (tâche 2.1). Cette partie n'a besoin d'aucune carte.

**Terminé quand** : les deux cartes se programment et se déboguent depuis leur IDE, et le dépôt est en ligne.

---

## Phase 1 — Régulation (V1, RA4E2 seule)

**Tâches**
1. **Moteur en boucle ouverte** : PWM GPT à 20 kHz, deux sens, commande `pwm <valeur>` dans la console.
2. **Encodeur** : comptage de phase GPT. Vérifier le nombre d'impulsions par tour (marquer l'arbre, faire 10 tours), puis calculer la vitesse.
3. **INA219** : pilote I²C, calibration, comparaison avec un multimètre.
4. **Architecture FreeRTOS** : tâches de la [doc 02](02-architecture.md#42-tâches-freertos), interruption à 1 kHz qui réveille `control`, mesure de la période et de la gigue sur `DBG_LOOP`.
5. **Identification du moteur** : appliquer un échelon de PWM (par exemple de 0 à 50 %), enregistrer la vitesse, exporter en CSV, puis tracer avec un script Python (`tools/`). En déduire le gain statique et la constante de temps (modèle du 1er ordre).
6. **PID** :
   - gains de départ calculés à partir du modèle, puis ajustés ;
   - anti-windup, rampe ;
   - courbes de réponse avant et après réglage.
7. **Machine à états + console** : modes, consigne, affichage de l'état.

**Exigences couvertes** : EF-01 à EF-06, EP-01 à EP-04, EP-06, ES-09.

**Terminé quand** : toutes ces exigences sont vérifiées et les mesures sont rangées dans `docs/mesures/`. On pose le tag `v1.0`.

**Pour le portfolio** : la courbe de réponse (consigne, vitesse, PWM) et la capture de l'analyseur logique montrant la boucle à 1 kHz avec sa gigue.

---

## Phase 2 — Connexion BLE (V2)

**Tâches**
1. **`firmware/common/`** : CRC-16, COBS, sérialisation, encodage et décodage des messages, avec tests unitaires Unity / Ceedling sur PC (vecteurs de test de la [doc 03](03-protocole-uart.md#9-vecteurs-de-test)). Peut se faire dès la phase 0.
2. **WB09KE, BLE seul** :
   - lancer un exemple BLE de STM32CubeWB0 ;
   - créer le service de la [doc 04](04-service-ble.md) ;
   - le tester avec nRF Connect, en simulant la télémétrie.
3. **Liaison UART** des deux côtés : réception, ACK et réémission, heartbeat, compteurs de diagnostic. Vérifier à l'analyseur logique (décodage UART).
4. **Passerelle complète** : pilotage du moteur depuis le téléphone.
5. **Tests de sûreté** : débrancher la WB09KE, couper le Bluetooth, débrancher le fil RX (ES-01 à ES-03).
6. **Bonus** : page Web Bluetooth (`tools/web-dashboard/`).

**Exigences couvertes** : EF-07 à EF-10, EP-05, ES-01 à ES-03, ES-10, EL-03, EL-04.

**Terminé quand** : toutes ces exigences sont vérifiées. On pose le tag `v2.0`.

**Pour le portfolio** : une vidéo de 30 s (pilotage au téléphone, courbes en direct) et une capture de l'analyseur avec les trames UART décodées.

---

## Phase 3 — Robustesse (V3)

**Tâches**
1. **Détection des défauts** (ES-04 à ES-07), avec une campagne d'injection de défauts : freiner l'arbre, débrancher l'INA219, couper le 12 V. Chaque essai est consigné dans un tableau.
2. **Watchdogs** sur les deux cartes, et remontée de la cause du reset (ES-08).
3. **Paramètres en data flash** (EF-11) : un bloc avec un numéro de version et un CRC. S'il est invalide, on charge les valeurs par défaut.
4. **Sécurité BLE** (ESB-01, ESB-02) : choisir la méthode d'appairage (PO-4).
5. **Basse consommation de la WB09KE** (EC-01 à EC-03) : mesures avec le cavalier de courant de la Nucleo.

**Exigences couvertes** : EF-11, ES-04 à ES-08, EC-01 à EC-03, ESB-01, ESB-02.

**Terminé quand** : toutes ces exigences sont vérifiées. On pose le tag `v3.0`.

**Pour le portfolio** : le tableau « défaut injecté → réaction mesurée » et le tableau de consommation.

---

## Phase 4 — Finitions portfolio

**Tâches**
1. **Intégration continue (GitHub Actions)** : tests unitaires, couverture, analyse statique (cppcheck), et si possible compilation des deux firmwares via CMake.
2. **README final** :
   - photo du montage et GIF de démo ;
   - schéma et résultats chiffrés ;
   - section « Difficultés rencontrées et solutions ».
3. **Bonus** : shield KiCad qui remplace les fils volants, puis commande du PCB.
4. **Bonus** : version anglaise du README et des docs principales (plus de recruteurs peuvent la lire).
5. **Valorisation** : ligne de CV, post LinkedIn avec la vidéo.

---

## Conseils de méthode

- **Une chose à la fois** : chaque étape doit marcher et être commitée avant de passer à la suivante.
- **Mesurer avant de régler** : identifier le moteur avant de toucher aux gains du PID.
- **Tenir un journal** (`docs/journal.md`) : une ligne par séance, avec ce qui a été fait, les problèmes et les solutions. C'est une mine d'or pour le README final et pour les entretiens.
- **Mettre à jour les specs** quand une décision change, et noter la nouvelle version dans l'en-tête du document.
