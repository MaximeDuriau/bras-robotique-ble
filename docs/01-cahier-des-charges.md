# 01 — Cahier des charges

| Version | Date | Statut |
|---|---|---|
| 0.1 | 16/12/2026 | Brouillon |

## 1. Contexte et objectif

Concevoir un **contrôleur de vitesse pour moteur à courant continu**, piloté et supervisé à distance en **Bluetooth Low Energy** depuis un smartphone ou un PC.

Le projet sert de vitrine (portfolio) et doit démontrer des compétences d'ingénieur embarqué :
C sans Arduino, temps réel, régulation, protocole de communication, BLE, sûreté de fonctionnement et qualité logicielle.

Deux cartes sont imposées :

| Carte | Rôle |
|---|---|
| **FPB-RA4E2** (Renesas, Cortex-M33 100 MHz) | Contrôleur : régulation, mesures, sécurité |
| **NUCLEO-WB09KE** (ST, Cortex-M0+ 64 MHz, BLE 5.4) | Passerelle BLE ⇄ UART vers la RA4E2 |

## 2. Périmètre

**Inclus**
- Régulation de vitesse d'un moteur DC 12 V avec encodeur
- Mesure du courant et de la tension moteur
- Pilotage et télémétrie en BLE (appli générique et page Web Bluetooth)
- Détection de défauts et mise en sécurité
- Tests unitaires, intégration continue, documentation

**Exclus (pour l'instant)**
- Régulation de position (asservissement d'angle) — évolution possible
- Application mobile native (on utilise ST BLE Toolbox / nRF Connect / Web Bluetooth)
- Connexion Internet / cloud
- Plusieurs moteurs

## 3. Vocabulaire

| Terme | Signification |
|---|---|
| Consigne | Vitesse demandée, en tr/min, signée (le signe donne le sens) |
| `V_MAX` | Vitesse maximale autorisée en sortie de réducteur (dépend du moteur choisi) |
| `I_MAX` | Courant maximal autorisé avant défaut de surintensité |
| PWM | Rapport cyclique appliqué au driver, en 0,1 % (−1000 à +1000) |
| Liaison | Lien UART entre la WB09KE et la RA4E2 |

Les états du système (ARRÊT, MANUEL, RÉGULATION, ARRÊT_RAMPE, DÉFAUT) sont définis dans [02 — Architecture](02-architecture.md#5-machine-à-états).

## 4. Exigences

Chaque exigence a un identifiant, la version du projet où elle doit être faite et la méthode de vérification.
La colonne « Version » renvoie aux phases du [plan de développement](06-plan-de-developpement.md).

### 4.1 Exigences fonctionnelles (EF)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EF-01 | Le système régule la vitesse du moteur en boucle fermée (PID) sur une consigne signée en tr/min, dans les deux sens. | V1 | Test : consignes ±25 %, ±50 %, ±100 % de `V_MAX` |
| EF-02 | Le système mesure la vitesse et le sens de rotation de l'arbre de sortie à partir de l'encodeur en quadrature. | V1 | Comptage de tours sur 1 min comparé à la mesure |
| EF-03 | Le système mesure le courant et la tension d'alimentation du moteur. | V1 | Comparaison avec un multimètre |
| EF-04 | En mode MANUEL, le rapport cyclique PWM est imposé directement (boucle ouverte). | V1 | Test |
| EF-05 | La consigne appliquée suit une rampe d'accélération configurable (tr/min/s). | V1 | Courbe consigne / vitesse |
| EF-06 | Une console de debug (SEGGER RTT ou UART) affiche l'état et accepte des commandes de test. | V1 | Démo |
| EF-07 | Depuis un client BLE, l'utilisateur peut changer de mode, envoyer une consigne ou un PWM, et acquitter un défaut. | V2 | Test avec nRF Connect / ST BLE Toolbox |
| EF-08 | Le système envoie une télémétrie BLE à 10 Hz : consigne, vitesse, PWM, courant, tension, état, défauts. | V2 | Test |
| EF-09 | Les gains PID (Kp, Ki, Kd) et la rampe sont réglables en BLE, sans recompiler. | V2 | Test |
| EF-10 | Une page web (Web Bluetooth) permet de piloter le moteur et d'afficher des courbes en temps réel. | V2 (bonus) | Démo |
| EF-11 | Les paramètres sont sauvegardés en mémoire non volatile (data flash de la RA4E2) et rechargés au démarrage. | V3 | Coupure puis redémarrage |

### 4.2 Exigences de performance (EP)

> Les valeurs EP-03 et EP-04 sont **provisoires** : elles seront confirmées après l'identification du moteur (phase 1).

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EP-01 | La boucle de régulation s'exécute toutes les 1 ms (1 kHz). | V1 | Broche de test + analyseur logique |
| EP-02 | La gigue (variation de période) de la boucle reste inférieure à 50 µs. | V1 | Analyseur logique |
| EP-03 | Sur un échelon de consigne : temps de réponse à 5 % < 300 ms, dépassement < 10 %. | V1 | Courbe de réponse |
| EP-04 | En régime établi, l'erreur de vitesse reste inférieure à 2 % de la consigne. | V1 | Mesure sur 10 s |
| EP-05 | Entre l'écriture BLE d'une consigne et sa prise en compte par la RA4E2 : < 100 ms (intervalle de connexion BLE ≤ 50 ms). | V2 | Horodatage + analyseur logique |
| EP-06 | La charge CPU de la RA4E2 reste inférieure à 50 %. | V1 | Statistiques d'exécution FreeRTOS |

### 4.3 Exigences de sûreté (ES)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| ES-01 | La RA4E2 est la **seule autorité** sur le moteur. Elle reste dans un état sûr même si la WB09KE plante ou est débranchée. | V2 | Débrancher la WB09KE en fonctionnement |
| ES-02 | Perte de liaison UART (aucune trame valide pendant 300 ms) en MANUEL ou RÉGULATION → rampe d'arrêt puis ARRÊT. | V2 | Débrancher le fil RX |
| ES-03 | Déconnexion du client BLE pendant que le moteur tourne → rampe d'arrêt puis ARRÊT. | V2 | Couper le Bluetooth du téléphone |
| ES-04 | Surintensité (courant > `I_MAX` sur 3 mesures consécutives) → PWM coupé immédiatement, état DÉFAUT. La limitation de courant matérielle du driver reste la première protection. | V3 | Freinage de l'arbre / seuil abaissé pour le test |
| ES-05 | Blocage (PWM > 30 % et vitesse < 5 % de `V_MAX` pendant 500 ms) → état DÉFAUT. | V3 | Freiner l'arbre |
| ES-06 | Capteur de courant en erreur (3 échecs I²C consécutifs) → état DÉFAUT. | V3 | Débrancher l'INA219 |
| ES-07 | On ne sort de DÉFAUT que par un acquittement explicite, si la cause a disparu, et on revient en ARRÊT. Le moteur ne redémarre **jamais** tout seul. | V3 | Test |
| ES-08 | Un watchdog matériel est actif sur les deux MCU. La cause du dernier reset est lue au démarrage et remontée. | V3 | Bloquer volontairement une tâche |
| ES-09 | Au démarrage et après tout reset, le PWM est forcé à 0 avant toute autre initialisation. | V1 | Revue de code + analyseur logique |
| ES-10 | Une commande hors limites est **refusée** avec un code d'erreur (pas de saturation silencieuse). | V2 | Tests unitaires + test |

### 4.4 Exigences de consommation (EC) — WB09KE

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EC-01 | Sans client connecté : advertising rapide (100 ms) pendant 30 s, puis lent (1 s). | V3 | Sniffer BLE ou nRF Connect |
| EC-02 | Le MCU passe en mode basse consommation entre deux événements. | V3 | Mesure de courant |
| EC-03 | La consommation du MCU seul est mesurée dans chaque situation (advertising, connecté, inactif) et documentée. | V3 | Cavalier de mesure de courant de la Nucleo |

### 4.5 Exigences de sécurité BLE (ESB)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| ESB-01 | Les écritures (mode, consigne, PWM, paramètres) ne sont acceptées que sur une liaison chiffrée et appairée (LE Secure Connections + bonding). | V3 | Écriture refusée sans appairage |
| ESB-02 | L'appairage n'est possible que pendant une fenêtre ouverte par un appui long sur un bouton de la Nucleo. | V3 | Test |

### 4.6 Exigences logicielles et qualité (EL)

| ID | Exigence | Version | Vérification |
|---|---|---|---|
| EL-01 | Code en C (C11), sans framework Arduino. | Toutes | Revue |
| EL-02 | RA4E2 : e² studio + FSP + FreeRTOS. WB09KE : STM32CubeIDE + STM32CubeWB0 (pile BLE ST). | Toutes | Revue |
| EL-03 | La logique indépendante du matériel (protocole, CRC, COBS, PID, machine à états, détection de défauts) est séparée des pilotes et compile sur PC. | V2 | Build PC |
| EL-04 | Ces modules ont des tests unitaires (Unity / Ceedling), avec une couverture ≥ 80 %. | V2 | Rapport de couverture |
| EL-05 | Intégration continue (GitHub Actions) : tests unitaires à chaque push, puis compilation des firmwares (objectif). | V3 | Badge CI |
| EL-06 | Règles de codage inspirées de MISRA C : types à taille fixe, pas d'allocation dynamique après l'initialisation, pas de récursion. | Toutes | Revue + analyse statique (cppcheck) |
| EL-07 | Dépôt Git propre : commits lisibles, une version taguée par jalon (v1.0, v2.0, v3.0). | Toutes | Historique Git |

## 5. Contraintes

- **Matériel** : FPB-RA4E2 et NUCLEO-WB09KE imposées. Voir [05 — Matériel et câblage](05-materiel-cablage.md).
- **Alimentation** : moteur sur une alimentation 12 V séparée. Toutes les masses sont reliées. Les cartes sont alimentées par leur USB pendant le développement.
- **Niveaux logiques** : tout en 3,3 V (pas de 5 V sur les broches des MCU).
- **Budget achats** : environ 50 € (ordre de grandeur).

## 6. Scénario de démonstration (recette finale)

1. Mise sous tension → état ARRÊT, la WB09KE fait de l'advertising BLE.
2. Connexion depuis le téléphone, passage en RÉGULATION, consigne 50 % de `V_MAX` → atteinte en moins de 300 ms, télémétrie visible.
3. Changement de consigne puis inversion du sens.
4. Freinage de l'arbre (à la main avec un chiffon, ou avec une pince) → DÉFAUT, moteur coupé, défaut affiché.
5. Acquittement → retour en ARRÊT.
6. Relance puis coupure du Bluetooth du téléphone → arrêt en rampe.
7. Relance puis débranchement du fil UART → arrêt en rampe.
8. Coupure de l'alimentation puis redémarrage → les gains PID sauvegardés sont conservés.

## 7. Points ouverts

| # | Question | Impact |
|---|---|---|
| PO-1 | Modèle exact du moteur (rapport de réduction, vitesse nominale) | Fixe `V_MAX`, `I_MAX` et la résolution de l'encodeur |
| PO-2 | Affectation des broches sur les deux cartes | [Doc 05](05-materiel-cablage.md) |
| PO-3 | Débogueur de la FPB-RA4E2 : port série virtuel disponible ? | Console en UART ou en SEGGER RTT |
| PO-4 | Méthode d'appairage BLE (la Nucleo n'a pas d'écran) : passkey fixe ou « Just Works » | ESB-01 |
| PO-5 | Débit UART : 115 200 bauds suffit, 921 600 possible si besoin | [Doc 03](03-protocole-uart.md) |
