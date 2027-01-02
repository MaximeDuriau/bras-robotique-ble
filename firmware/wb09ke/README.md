# Projet STM32CubeIDE de la NUCLEO-WB09KE (`bras_wb09ke`)

STM32CubeIDE 1.17, STM32CubeWB0 1.1.0. La carte relie le Bluetooth ([doc 04](../../docs/04-service-ble.md)) à la RA4E2, par un port série. Trois boutons permettent aussi de la commander.

## Câblage

Les deux cartes gardent leur propre câble USB. **Trois fils**, à poser câbles USB débranchés :

| FPB-RA4E2 | | NUCLEO-WB09KE |
|---|---|---|
| D1 (envoi) | → | D14 (réception), CN6 trou marqué **9** |
| D0 (réception) | ← | D15 (envoi), CN6 trou marqué **10** |
| GND | — | GND, CN6 trou marqué **7** |

Ne relie **ni 5 V ni 3,3 V**. D0 et D1 de la Nucleo ne sont pas reliées au microcontrôleur : ne pas s'en servir.

## Importer, compiler, lancer

1. **File → Import… → General → Existing Projects into Workspace → Next**.
2. **Select root directory** : `firmware/wb09ke`. **Ne coche pas** « Copy projects into workspace ».
3. Compile avec le marteau : `0 errors, 0 warnings`.
4. Clic droit sur le projet → **Run As → STM32 C/C++ Application**, puis **OK**.

## Ce qu'on doit voir

- LED **bleue** : clignote, visible en Bluetooth ; clignote vite, appairage ouvert ; fixe, un client est connecté. LED **verte** : la RA4E2 répond. LED **rouge** : bras en défaut.
- Port série USB, 115 200 bauds : une ligne d'état par seconde. Pour la lire, double-clique sur `tools/console/passerelle.cmd`.

| Bouton | Commande |
|---|---|
| B1 | Couple actif ou relâché ; en défaut, acquitte le défaut |
| B2, appui court | Ouvre ou ferme la pince, au relâchement |
| B2, 2 s | Autorise un nouvel appareil Bluetooth pendant 30 s |
| B2, 10 s | Oublie tous les appareils autorisés |
| B3 | `STOP`, dès l'appui |
| B3, 10 s | Bloque le programme exprès, pour essayer le watchdog : la carte redémarre environ 1 s après |

Pendant `demo on`, la RA4E2 ignore ces commandes : « aucune réponse » est normal.

## Essayer le Bluetooth

Seul un appareil autorisé peut commander le bras. La première fois :

1. Ouvre `tools\console\passerelle.cmd` : c'est là que le code s'affichera.
2. Garde **B2** enfoncé 2 secondes. La LED bleue clignote vite, pendant 30 s.
3. Double-clique sur `tools\interface.cmd`, clique sur « Connect over Bluetooth » et choisis `ArmCtrl`.
4. Tape le code à 6 chiffres dans la fenêtre qui s'ouvre. Si aucune ne s'ouvre, ajoute `ArmCtrl` dans les réglages Bluetooth de Windows, puis reconnecte-toi depuis l'interface.

Les fois suivantes, l'étape 3 suffit, même après une coupure de courant. « N'est plus autorisé ici » : supprime `ArmCtrl` des réglages Bluetooth de l'appareil et recommence.

Avec un téléphone : l'application nRF Connect, et les valeurs de la [doc 04 § 6](../../docs/04-service-ble.md#6-tests-avec-nrf-connect-ou-st-ble-toolbox). Un seul client à la fois : connecté, `ArmCtrl` disparaît des recherches.

## Watchdog

Si le programme se bloque, la carte redémarre toute seule. La ligne « Dernier redémarrage » donne la cause au démarrage. ⚠ Avec **Debug**, une pause sur un point d'arrêt peut aussi faire redémarrer la carte : utilise **Run**.

## Mesurer la consommation

La ligne d'état finit par « éveillée x % » : la part du temps où le processeur ne dort pas.

Pour le courant (EC-03), il faut un multimètre en mA continu :

1. Débranche l'USB de la Nucleo **et** l'alimentation de la RA4E2 : on ne touche à rien sous tension.
2. Retire le cavalier **JP2** et mets le multimètre à sa place, en série.
3. Rebranche, puis note le courant dans chaque situation : visible en Bluetooth, connecté, connecté avec le bras en mouvement.
4. Recommence avec `SOMMEIL_ACTIF` à 0 dans `app/sommeil.h` pour voir le gain.
5. Débranche tout avant de remettre JP2.

Avec les réglages d'usine, le courant des LED ne passe pas par JP2 (UM3345, figure 8 et pont SB18).

Mesuré le 27/12/2026 (version 0.6.1, multimètre sur le calibre 20 mA, sa précision n'est pas connue) :

| Situation | Avec sommeil | Sans sommeil |
|---|---|---|
| Sans client, 30 premières secondes | 2,5 mA | 3,2 mA |
| Sans client, après 1 minute | 2,5 mA | 3,2 mA |
| Client connecté, bras arrêté | 2,63 mA | 3,3 mA |
| Client connecté, bras simulé en mouvement | 2,64 mA | 3,3 mA |

Le sommeil fait gagner environ 0,7 mA, soit à peu près 20 %. Le reste vient de ce qui ne s'arrête pas en mode « Sleep » (radio, horloges, ports série).

## Contenu

- `passerelle/` : logique de la liaison, service Bluetooth, appairage, cause du redémarrage et textes. C pur, testé sur PC.
- `app/` : boucle principale, boutons, LED, port série, mise en sommeil, watchdog.
- `ble/` : radio et pile Bluetooth, table du service, connexion.
- `st/` : pile Bluetooth de ST, **sous la licence de ST, pas sous licence MIT** (voir `st/README.md`).
- `common/` : dossier lié vers `firmware/common`.
- `Core/`, `Drivers/` : générés par STM32CubeMX depuis `bras_wb09ke.ioc`. Écrire seulement dans les zones `USER CODE`. ⚠ L'horloge du Bluetooth a été ajoutée à la main dans le `.ioc` et dans `main.c`, sans vérification avec CubeMX : après une régénération, `SystemClock_Config` doit toujours contenir `RCC_SYSCLKSOURCE_RC64MPLL`, `RCC_RC64MPLL_DIV2`, HSE et LSE.
