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

- LED **bleue** : clignote, visible en Bluetooth ; fixe, un client est connecté. LED **verte** : la RA4E2 répond. LED **rouge** : bras en défaut.
- Port série USB, 115 200 bauds : une ligne d'état par seconde. Pour la lire, double-clique sur `tools/console/passerelle.cmd`.

| Bouton | Commande |
|---|---|
| B1 | Couple actif ou relâché ; en défaut, acquitte le défaut |
| B2 | Ouvre ou ferme la pince |
| B3 | `STOP` |

Pendant `demo on`, la RA4E2 ignore ces commandes : « aucune réponse » est normal.

## Essayer le Bluetooth

⚠ **Pas de sécurité pour l'instant** : tout appareil proche peut se connecter et commander le bras.

1. Sur un PC qui a le Bluetooth, double-clique sur `tools\interface.cmd`.
2. Clique sur « Connecter en Bluetooth » et choisis `ArmCtrl`. La LED bleue devient fixe.

Avec un téléphone : l'application nRF Connect, et les valeurs de la [doc 04 § 6](../../docs/04-service-ble.md#6-tests-avec-nrf-connect-ou-st-ble-toolbox). Un seul client à la fois : connecté, `ArmCtrl` disparaît des recherches.

## Contenu

- `passerelle/` : logique de la liaison, service Bluetooth et textes. C pur, testé sur PC.
- `app/` : boucle principale, boutons, LED, port série.
- `ble/` : radio et pile Bluetooth, table du service, connexion.
- `st/` : pile Bluetooth de ST, **sous la licence de ST, pas sous licence MIT** (voir `st/README.md`).
- `common/` : dossier lié vers `firmware/common`.
- `Core/`, `Drivers/` : générés par STM32CubeMX depuis `bras_wb09ke.ioc`. Écrire seulement dans les zones `USER CODE`. ⚠ L'horloge du Bluetooth a été ajoutée à la main dans le `.ioc` et dans `main.c`, sans vérification avec CubeMX : après une régénération, `SystemClock_Config` doit toujours contenir `RCC_SYSCLKSOURCE_RC64MPLL`, `RCC_RC64MPLL_DIV2`, HSE et LSE.
