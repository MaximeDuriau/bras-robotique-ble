# Interface de pilotage

Application pour bouger le bras depuis un PC (exigence EF-13, [doc 04 § 7](../../docs/04-service-ble.md#7-page-web-bluetooth-ef-13-bonus-v3)), par Bluetooth ou **en simulation**, sans matériel. Le simulateur produit les mêmes trames binaires que la RA4E2.

## Lancer

Double-clic sur `tools\interface.cmd`. L'interface s'ouvre dans sa propre fenêtre ; la fermer arrête tout. Il faut Windows, Python 3, et Edge ou Chrome.

Sans le lanceur (autre système, Android) : `python -m http.server 8790 --bind 127.0.0.1 --directory tools/web-dashboard`, puis <http://localhost:8790> dans Chrome ou Edge. Web Bluetooth exige `localhost` ou HTTPS : ouvrir `index.html` directement ne marche pas.

## Utiliser

L'interface est en anglais.

| Onglet | Pour |
|---|---|
| **Manual** | Déplacer l'outil ou une articulation tant qu'un bouton est appuyé. Clavier : flèches (x, y), Page préc. et Page suiv. (z) |
| **Position** | Viser avec la poignée 3D, les coordonnées ou les curseurs. Le bras visé apparaît en bleu ; sur chaque curseur, le repère orange est l'angle réel et le trait bleu le chemin à faire ; rien ne bouge avant « Go » |
| **Programs** | Enregistrer et relire les 4 séquences du bras ; garder des positions sur le PC |
| **Settings** | Vitesses et seuils du bras, versions des cartes, incidents simulés |

**Record**, sous la vue 3D, garde les angles et les mesures dans un fichier CSV (Téléchargements), 10 minutes au plus. Il s'arrête et se garde tout seul si la connexion est coupée, mais **fermer la fenêtre le perd**.

`STOP`, ou la touche **Échap** (Esc), ralentit le bras puis le tient en position. ⚠ Ce n'est pas un arrêt d'urgence : seul le bouton qui coupe l'alimentation l'est.

## Organisation

| Fichier | Rôle |
|---|---|
| `index.html`, `style.css` | Interface |
| `app.js` | Relie l'interface, le transport et la vue 3D |
| `config.js` | UUID BLE, codes d'état, de défaut et de statut, dimensions et butées du bras |
| `protocole.js` | Codage et décodage des valeurs des caractéristiques (structures de la doc 03 § 5.3) |
| `cinematique.js` | Cinématique directe et inverse, durées minimales des trajets (doc 08), mêmes formules que le firmware |
| `simulateur.js` | Simulateur du contrôleur : machine à états, validation des commandes, trajectoires, homme mort, télémétrie |
| `ble.js` | Connexion Web Bluetooth au vrai bras, avec une file pour ne jamais lancer deux opérations GATT à la fois ; STOP annule ce qui y attend |
| `enregistreur.js` | Enregistrement des mesures en CSV, tracées par [`tools/plot`](../plot/README.md) |
| `minuteur.js` | Minuteur du signal « je suis là », dans un worker pour ne pas ralentir quand la fenêtre est réduite |
| `vue3d.js` | Le bras, le bras visé, la trace, la poignée et la caméra |
| `rendu.js` | Dessin 3D en WebGL2, sans dépendance |
| `../interface.py`, `../interface.cmd` | Lanceur : serveur local et fenêtre |

`SimulateurBras` et `TransportBle` ont la même interface (`connecter`, `ecrire`, `lire`, `deconnecter`, `surNotification`, `surDeconnexion`) : `app.js` ne sait pas lequel il utilise.

## Ce qui est vérifié

- Les trois exemples d'octets de la [doc 04 § 6](../../docs/04-service-ble.md#6-tests-avec-nrf-connect-ou-st-ble-toolbox) sortent à l'identique de `protocole.js`.
- Aller-retour cinématique inverse ∘ cinématique directe : écart inférieur à 10⁻¹² degré.
- En simulation : refus dans l'état RELACHE, refus « hors d'atteinte », ligne droite, jog et homme mort, séquence en boucle, STOP avec ralentissement, collision et acquittement, arrêt d'urgence (acquittement refusé tant qu'il est enfoncé).

- Interface, dans un navigateur : poignée 3D, mouvement, STOP en plein trajet, jog à la souris et au clavier, réglages refusés hors bornes, perte des mesures, déconnexion.
- `ble.js`, avec un faux Bluetooth lent : jamais deux opérations à la fois, ordres en attente annulés par STOP.
- Signal « je suis là », avec le même faux Bluetooth : toutes les 500 ms, aucun pendant un jog (ordres espacés de 67 ms au plus), continue malgré des STOP répétés, s'arrête à la déconnexion. Pas encore vérifié : fenêtre réduite longtemps.

Avec les deux cartes et le faux bras de la RA4E2, en Bluetooth depuis un PC (22/12/2026) : connexion, couple, jog, pince, mouvement, STOP en plein trajet, fermeture de l'interface pendant un mouvement (23/12/2026). Ligne droite, réglages, programme de 3 points en boucle, et navigateur tué pendant un mouvement avec la WB09KE 0.4.0 (23/12/2026).

## Valeurs provisoires

Les dimensions du bras dans `config.js` viennent du modèle URDF officiel du SO-ARM101. Ce sont les mêmes que dans le firmware, y compris le décalage de 30,4 mm entre l'épaule et l'axe de la base. Elles restent à vérifier au pied à coulisse (point ouvert PO-7).

Les butées sont des ordres de grandeur : les vraies seront relevées au calibrage.

## Suite possible

- Publication sur GitHub Pages pour la démo du portfolio.
