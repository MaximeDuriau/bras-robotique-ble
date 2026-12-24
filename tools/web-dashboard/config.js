// Constantes partagées par la page : UUID BLE (doc 04), codes (docs 02 et 03),
// modèle du bras (doc 08). Les valeurs marquées PROVISOIRE seront remplacées
// par les mesures du vrai bras (point ouvert PO-7).

const uuid = (n) => `b485${n}-9364-481c-8e1a-136089e05923`;

export const UUID = {
  service: uuid('0001'),
  mode: uuid('0002'),
  pince: uuid('0003'),
  mvtArticulaire: uuid('0004'),
  mvtCartesien: uuid('0005'),
  jog: uuid('0006'),
  commande: uuid('0007'),
  sequence: uuid('0008'),
  telemArticulaire: uuid('0009'),
  telemPose: uuid('000a'),
  parametres: uuid('000b'),
  statutPasserelle: uuid('000c'),
  informations: uuid('000d'),
};

// Dimensions du SO-ARM101 en mm, tirées du modèle URDF so101_new_calib (doc 08 § 1),
// identiques à CINE_GEOMETRIE_SO101 du firmware. À vérifier au pied à coulisse (PO-7).
// r0 : décalage horizontal de l'axe de l'épaule par rapport à l'axe de la base.
export const DIMENSIONS = { h0: 116.6, r0: 30.3992, L1: 116.0, L2: 135.0002, L3: 159.4232 };

// PROVISOIRE : butées logicielles en degrés, articulations 1 à 5 (doc 08 § 5). Les mêmes que la
// RA4E2 (demo/bras_simule.c), sinon l'interface propose des positions que le bras refuse.
export const BUTEES = [
  { min: -110, max: 110 },
  { min: -90, max: 150 },
  { min: -160, max: 10 },
  { min: -95, max: 95 },
  { min: -150, max: 150 },
];

export const NOMS_ARTICULATIONS = ['Base', 'Épaule', 'Coude', 'Poignet (flexion)', 'Poignet (rotation)'];

// Position de repos : bras replié, outil horizontal (q2 + q3 + q4 = 0).
export const POSITION_REPOS = [0, 70, -130, 60, 0];

export const ETAT = { INIT: 0, RELACHE: 1, MAINTIEN: 2, MOUVEMENT: 3, MANUEL: 4, ARRET_CONTROLE: 5, DEFAUT: 6 };
export const NOMS_ETATS = ['Initialisation', 'Relâché', 'Maintien', 'Mouvement', 'Manuel', 'Arrêt contrôlé', 'Défaut'];

// Numéros de bit du champ « defauts » (doc 02 § 6).
export const DEFAUT = {
  COLLISION: 0, SURCHARGE: 1, SURCHAUFFE: 2, SOUS_TENSION: 3, SERVO_MUET: 4, ERREUR_SERVO: 5,
  ARRET_URGENCE: 6, LIAISON_PERDUE: 7, CLIENT_BLE_PERDU: 8, RESET_WATCHDOG: 9, SURINTENSITE: 10,
};
export const NOMS_DEFAUTS = [
  'Collision', 'Surcharge', 'Surchauffe', 'Sous-tension', 'Servo muet', 'Erreur servo',
  "Arrêt d'urgence", 'Liaison perdue', 'Client BLE perdu', 'Reset watchdog', 'Surintensité',
];

// Codes de statut d'une commande (doc 03 § 6).
export const STATUT = {
  OK: 0, TYPE_INCONNU: 1, LONGUEUR_INVALIDE: 2, HORS_LIMITES: 3, REFUSE_ETAT: 4, ERREUR_INTERNE: 5, HORS_ATTEINTE: 6,
};
export const NOMS_STATUTS = [
  'OK', 'Type inconnu', 'Longueur invalide', 'Hors limites', "Refusée dans l'état actuel", 'Erreur interne', "Hors d'atteinte",
];

export const NOMS_PASSERELLE = ['OK', 'Contrôleur injoignable', 'Contrôleur redémarré', 'Commande non acquittée'];
export const NOMS_SOURCES = ['Aucune', 'Console', 'Liaison BLE'];
export const NOMS_CAUSES_RESET = { 0: 'mise sous tension', 1: 'watchdog', 2: 'logiciel', 3: 'broche reset', 4: 'plantage du processeur', 255: 'inconnue' };

// Valeurs de la caractéristique « Commande système » (doc 04 § 2).
export const COMMANDE = { ACQUITTER: 1, SAUVEGARDER: 2, STOP: 3, HOME: 4, PRESENCE: 5 };

// Première version de la Nucleo qui exige un appairage.
export const VERSION_APPAIRAGE = [0, 5, 0];

// « Je suis là » : la Nucleo arrête le bras après 2 s sans rien recevoir (doc 04 § 1), même si
// Windows garde la connexion d'un navigateur tué. Comprise à partir de cette version de la WB09KE.
export const PRESENCE = { periodeMs: 500, versionMin: [0, 4, 0] };

// Actions de la caractéristique « Séquence » (doc 03 § 5.3).
export const ACTION_SEQUENCE = { VIDER: 1, AJOUTER: 2, REJOUER: 3, BOUCLER: 4, SAUVEGARDER: 5 };

export const PARAMS_DEFAUT = {
  vMaxArticulaire: 600, // 0,1°/s → 60 °/s
  aMaxArticulaire: 200, // °/s²
  vMaxCartesienne: 80, // mm/s
  seuilEcart: 100, // 0,1°
  seuilCharge: 80, // %
  seuilTemperature: 55, // °C
  coupleMaxPince: 50, // %
};

// Pilotage manuel : la page renvoie la commande toutes les 50 ms tant que le
// bouton est enfoncé ; le contrôleur s'arrête 200 ms après la dernière (ES-04).
export const JOG = {
  periodeMs: 50,
  vitesseArticulaire: 300, // 0,1°/s → 30 °/s à 100 %
  vitesseCartesienne: 40, // mm/s à 100 %
  vitesseAngle: 300, // 0,1°/s pour le tangage et le roulis
};
