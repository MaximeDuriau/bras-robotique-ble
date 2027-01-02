// Interface de pilotage : relie les commandes, le transport (simulateur ou Bluetooth),
// le codage des messages et la vue 3D. Le bras reste seul juge de ce qu'il accepte ;
// les calculs faits ici servent à prévenir avant d'envoyer.

import {
  NOMS_ARTICULATIONS, BUTEES, POSITION_REPOS, ETAT, STATUT, NOMS_ETATS, NOMS_DEFAUTS, NOMS_STATUTS,
  NOMS_SOURCES, NOMS_CAUSES_RESET, COMMANDE, PRESENCE, ACTION_SEQUENCE, JOG, PARAMS_DEFAUT,
} from './config.js';
import * as P from './protocole.js';
import { cinematiqueDirecte, cinematiqueInverse, dansButees, dureeMinimale, dureeLigne } from './cinematique.js';
import { SimulateurBras } from './simulateur.js';
import { TransportBle, NonAutorise } from './ble.js';
import { Vue3D } from './vue3d.js';
import { Enregistreur } from './enregistreur.js';

const $ = (id) => document.getElementById(id);
const creer = (balise, proprietes = {}, ...enfants) => {
  const e = Object.assign(document.createElement(balise), proprietes);
  e.append(...enfants);
  return e;
};
const nombre = (v, decimales = 0) => {
  const t = v.toFixed(decimales);
  return (Number(t) === 0 ? t.replace('-', '') : t).replace('-', '−');
};
const NOMS_COURTS = ['Base', 'Shoulder', 'Elbow', 'Wrist flex', 'Wrist roll'];
const MUET_MS = 600; // la télémétrie arrive toutes les 50 ms

let transport = null;
let mesure = null; // dernière télémétrie articulaire
let recueMs = 0;
let passerelle = 0;
let params = { ...PARAMS_DEFAUT };
let programmesNonVides = 0;
let onglet = 'manuel';

// La position visée : angles et pose vont ensemble. Tant que l'utilisateur n'y touche
// pas (modifiee = false), elle suit le bras.
const cible = { q: [...POSITION_REPOS], pose: cinematiqueDirecte(POSITION_REPOS).pose, atteignable: true, modifiee: false };

// --- Petites mémoires sur le PC --------------------------------------------------

function memoire(cle, defaut) {
  try { return JSON.parse(localStorage.getItem(cle)) ?? defaut; } catch { return defaut; }
}
function memoriser(cle, valeur) {
  try { localStorage.setItem(cle, JSON.stringify(valeur)); } catch { journal('Browser storage is not available', true); }
}

// --- Journal et dialogue ----------------------------------------------------------

function journal(texte, erreur = false) {
  const ligne = creer('li', { className: erreur ? 'erreur' : '' },
    creer('time', { textContent: new Date().toLocaleTimeString('en-GB') }), creer('span', { textContent: texte }));
  $('journal').prepend(ligne);
  while ($('journal').children.length > 200) $('journal').lastChild.remove();
  return ligne;
}

function confirmer(titre, texte, oui) {
  const d = $('dialogue');
  $('dialogue-titre').textContent = titre;
  $('dialogue-texte').textContent = texte;
  $('dialogue-oui').textContent = oui;
  d.returnValue = 'non';
  d.showModal();
  return new Promise((resoudre) => {
    d.addEventListener('close', () => resoudre(d.returnValue === 'oui'), { once: true });
  });
}

// --- Envoi des commandes -----------------------------------------------------------

/**
 * Code et envoie une commande. Les octets partis sont dans l'infobulle du journal.
 * trajet : ce que le bras devrait faire, pour l'enregistrement.
 */
async function commander(nom, fabriquer, description, options, trajet) {
  if (!transport) return false;
  try {
    const octets = fabriquer();
    enregistreur?.ordre(description, trajet); // avant l'envoi : en Bluetooth, le bras part avant la réponse
    await transport.ecrire(nom, octets, options);
    journal(description).title = `Bytes sent: ${P.enHexa(octets)}`;
    return true;
  } catch (e) {
    journal(`${description}: ${e.message}`, true);
    enregistreur?.ordre(`${description}: sending failed`);
    return false;
  }
}

/** Pourquoi une action est impossible maintenant, ou null si elle est possible. */
function empechement(action) {
  if (!transport) return 'No arm connected.';
  if (fige()) return 'The arm has stopped responding.';
  const e = mesure.etat;
  if (e === ETAT.INIT) return 'The arm is starting.';
  if (e === ETAT.DEFAUT) return 'Clear the fault first.';
  if (e === ETAT.RELACHE) return 'Enable torque first.';
  if (action === 'pince' || e === ETAT.MAINTIEN) return null;
  if (action === 'jog' && e === ETAT.MANUEL) return null;
  return 'The arm is already moving.';
}

const fige = () => !mesure || passerelle === 1 || performance.now() - recueMs > MUET_MS;

// --- Connexion ----------------------------------------------------------------------

async function connecter(nouveau) {
  if (transport) return;
  $('accueil-erreur').textContent = '';
  for (const id of ['btn-bluetooth', 'btn-simulation']) $(id).disabled = true;
  nouveau.surNotification = (nom, dv) => recevoir(nouveau, nom, dv);
  nouveau.surDeconnexion = () => surDeconnexion(nouveau);
  passerelle = 0;
  mesure = null;
  transport = nouveau;
  try {
    await nouveau.connecter();
  } catch (e) {
    if (transport === nouveau) transport = null;
    nouveau.deconnecter();
    // NotFoundError : l'utilisateur a fermé la fenêtre de choix, ce n'est pas une panne.
    if (e.name !== 'NotFoundError') {
      $('accueil-erreur').textContent = e instanceof NonAutorise
        ? "This device is not allowed to control the arm yet. On the Nucleo, hold button B2 for 2 seconds, then reconnect and type the code shown by passerelle.cmd. If no window asks for the code, add ArmCtrl in the computer's Bluetooth settings."
        : `Could not connect. Check that the blue LED on the Nucleo is blinking, then try again. (${e.message})`;
      journal(`Could not connect: ${e.message}`, true);
    }
    majConnexion();
    return;
  }
  if (transport !== nouveau) return; // coupé pendant la connexion
  cible.modifiee = false;
  vue.effacerTrace();
  for (const m of mesures) m.points = [];
  signalerPresence(); // avant toute commande : la Nucleo surveille à partir du premier signal
  majConnexion();
  journal(nouveau instanceof SimulateurBras ? 'Simulation started' : `Connected to ${nouveau.nom}`);
  await lireInfos();
  await lireParams();
}

// Le minuteur est dans un worker : ceux d'une page réduite peuvent être ralentis à un par minute.
const minuteurPresence = new Worker('minuteur.js');
let presenceEnVol = false;

/**
 * « Je suis là ». Pendant un jog, les ordres eux-mêmes servent de signal : une écriture de plus
 * dans la file Bluetooth les retarderait, et l'homme mort (200 ms) ferait hésiter le bras.
 */
async function signalerPresence() {
  if (!transport || presenceEnVol || jogActif) return;
  presenceEnVol = true;
  try {
    await transport.ecrire('commande', P.encoderCommande(COMMANDE.PRESENCE));
  } catch {
    // Annulé par STOP ou refusé : le suivant part dans une demi-seconde.
  } finally {
    presenceEnVol = false;
  }
}
minuteurPresence.addEventListener('message', () => { if (document.body.dataset.connexion === 'oui') signalerPresence(); });
minuteurPresence.postMessage(PRESENCE.periodeMs);

/** La Nucleo a un programme d'avant le signal de présence. */
function sansPresence(version) {
  if (!version) return false; // inconnue : rien à affirmer
  const k = version.findIndex((v, i) => v !== PRESENCE.versionMin[i]);
  return k >= 0 && version[k] < PRESENCE.versionMin[k];
}

function surDeconnexion(ancien) {
  if (ancien !== transport) return;
  arreterJog();
  arreterEnregistrement('connection closed');
  const voulue = ancien.voulue;
  transport = null;
  mesure = null;
  majConnexion();
  journal('Disconnected', !voulue);
  if (!voulue) $('accueil-erreur').textContent = 'The connection was lost. If the arm was moving, it stops on its own.';
}

function deconnecter() {
  if (!transport) return;
  arreterJog();
  transport.voulue = true;
  transport.deconnecter();
}

function majConnexion() {
  const simulation = transport instanceof SimulateurBras;
  document.body.dataset.connexion = transport ? 'oui' : 'non';
  $('lien').textContent = !transport ? 'Not connected' : simulation ? 'Simulation' : `Bluetooth: ${transport.nom}`;
  $('accueil').hidden = transport !== null;
  $('btn-simulation').disabled = false;
  $('btn-bluetooth').disabled = !TransportBle.disponible();
  $('simulation').hidden = !simulation;
  $('btn-arret-urgence').textContent = "Press the emergency stop";
  if (!transport) {
    $('infos').replaceChildren(creer('dt', { textContent: 'No arm connected' }));
    majServos(null);
    for (const m of mesures) m.valeur.textContent = '–';
  }
  majDisponibilite();
}

async function lireInfos() {
  try {
    const i = P.decoderInfo(await transport.lire('informations'));
    programmesNonVides = i.sequencesNonVides;
    const presents = [0, 1, 2, 3, 4, 5].filter((k) => i.servosDetectes & (1 << k)).length;
    const lignes = [
      ['RA4E2', `version ${i.versionRa.join('.')}`],
      ['WB09KE', i.versionWb ? `version ${i.versionWb.join('.')}` : 'unknown version'],
      ['RA4E2 started by', NOMS_CAUSES_RESET[i.causeReset] ?? `code ${i.causeReset}`],
      ...(i.causeResetWb === null ? [] : [['WB09KE started by', NOMS_CAUSES_RESET[i.causeResetWb] ?? `code ${i.causeResetWb}`]]),
      ['Servos found', `${presents} of 6`],
      ['Voltage at start-up', `${nombre(i.tensionServosMv / 1000, 1)} V`],
    ];
    if (sansPresence(i.versionWb)) {
      journal('The Nucleo firmware is too old: if this interface crashes, the arm will finish its move. Update the Nucleo.', true);
    }
    $('infos').replaceChildren(...lignes.flatMap(([a, b]) => [creer('dt', { textContent: a }), creer('dd', { textContent: b })]));
    majProgramme();
  } catch (e) {
    journal(`Could not read the board information: ${e.message}`, true);
  }
}

// --- Réception ------------------------------------------------------------------------

function recevoir(source, nom, dv) {
  if (source !== transport) return;
  try {
    if (nom === 'telemArticulaire') recevoirArticulaire(P.decoderTelemetrieArticulaire(dv));
    else if (nom === 'telemPose') recevoirPose(P.decoderTelemetriePose(dv));
    else if (nom === 'statutPasserelle') recevoirPasserelle(dv.getUint8(0));
  } catch (e) {
    journal(`Unreadable message (${nom}): ${e.message}`, true);
  }
}

function recevoirArticulaire(t) {
  const avant = mesure;
  mesure = t;
  recueMs = performance.now();

  if (avant && avant.defauts !== t.defauts && t.defauts) journal(`Fault: ${nomsDefauts(t.defauts)}`, true);
  if (avant && avant.dernierStatut !== t.dernierStatut && t.dernierStatut !== STATUT.OK) {
    journal(`The arm refused: ${(NOMS_STATUTS[t.dernierStatut] ?? `code ${t.dernierStatut}`).toLowerCase()}`, true);
  }
  // Arrivé sur la cible : elle se remet à suivre le bras.
  if (avant?.etat === ETAT.MOUVEMENT && t.etat === ETAT.MAINTIEN && cible.modifiee
      && cible.q.every((a, i) => Math.abs(a - t.angles[i]) < 1.5)) cible.modifiee = false;
  if (!cible.modifiee) viserAngles(t.angles, false);
  if (!pinceTenue) {
    $('pince').value = t.pince;
    $('pince-valeur').textContent = `${Math.round(t.pince)}%`;
  }

  const { pose } = cinematiqueDirecte(t.angles);
  if (enregistreur) {
    const fin = enregistreur.articulaire(t, pose);
    if (fin) arreterEnregistrement(fin);
  }
  for (const cle of ['x', 'y', 'z']) $(`m-${cle}`).textContent = nombre(pose[cle]);
  for (const cle of ['tangage', 'roulis']) $(`m-${cle}`).textContent = nombre(pose[cle], 1);
  t.angles.forEach((angle, i) => {
    const { min, max } = BUTEES[i];
    const part = Math.min(1, Math.max(0, (angle - min) / (max - min)));
    lignesArticulations[i].reel.parentElement.style.setProperty('--r', part);
    lignesJog[i].valeur.textContent = `${nombre(angle, 1)}°`;
    lignesJog[i].course.style.setProperty('--p', `${part * 100}%`);
    lignesJog[i].course.classList.toggle('pres', angle - min < 3 || max - angle < 3);
  });
  if (!avant || avant.etat !== t.etat || avant.pointCourant !== t.pointCourant) majProgramme();
  if (cible.modifiee && (!avant || avant.etat !== t.etat)) majVerdict();
  majDisponibilite();
}

function recevoirPose(p) {
  enregistreur?.pose(p);
  const valeurs = [p.tensionMv / 1000, p.courantMa / 1000, p.temperatureMax, p.chargeMax];
  mesures.forEach((m, i) => ajouterMesure(m, valeurs[i]));
  mesures[3].titre.textContent = p.chargeMax ? `Load, no. ${p.servoChargeMax}` : 'Load';
  majServos(p.servosOk);
}

function recevoirPasserelle(code) {
  const messages = ['Link between the two boards restored', 'The RA4E2 has stopped responding', 'The RA4E2 has just restarted',
    'A command was left unanswered'];
  if (code === 2) arreterEnregistrement('the RA4E2 restarted');
  if (code !== passerelle) journal(messages[code] ?? `Gateway: code ${code}`, code !== 0);
  passerelle = code;
  majDisponibilite();
}

const nomsDefauts = (bits) => NOMS_DEFAUTS.filter((_, i) => bits & (1 << i)).join(', ');

// --- Enregistrement --------------------------------------------------------------------

let enregistreur = null;

function arreterEnregistrement(raison) {
  if (!enregistreur) return;
  const e = enregistreur;
  enregistreur = null;
  majDisponibilite();
  if (!e.lignes.length) {
    journal('Empty recording, nothing to save', true);
    return;
  }
  const url = URL.createObjectURL(new Blob([e.csv()], { type: 'text/csv' }));
  creer('a', { href: url, download: e.nomFichier }).click();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
  journal(`Recording saved to Downloads: ${e.nomFichier}${raison ? ` (stopped: ${raison})` : ''}`, Boolean(raison));
}

$('btn-enregistrer').addEventListener('click', () => {
  if (enregistreur) { arreterEnregistrement(); return; }
  enregistreur = new Enregistreur(transport instanceof SimulateurBras ? 'simulation' : transport.nom, NOMS_ETATS);
  journal('Recording started');
  majDisponibilite();
});

// --- État général : barre du haut, bandeau, boutons disponibles --------------------

function majDisponibilite() {
  const connecte = transport !== null;
  const sansNouvelles = connecte && fige();
  const e = mesure?.etat;
  const bloc = $('bloc-etat');
  bloc.classList.toggle('fige', sansNouvelles);
  if (connecte && !sansNouvelles) bloc.dataset.etat = e;
  else delete bloc.dataset.etat;

  let titre = 'Offline';
  let detail = '';
  if (sansNouvelles) {
    titre = mesure ? 'No response' : 'Waiting';
    detail = passerelle === 1 ? 'The RA4E2 is not responding' : 'No data received';
  } else if (connecte) {
    titre = NOMS_ETATS[e] ?? `State ${e}`;
    if (e === ETAT.DEFAUT) detail = nomsDefauts(mesure.defauts);
    else if (e === ETAT.RELACHE) detail = 'Torque off';
    else if (e === ETAT.MAINTIEN) detail = 'Ready, holding position';
    else if (mesure.pointCourant !== 255) detail = `Program, point ${mesure.pointCourant + 1}`;
    else if (mesure.source) detail = `Commanded by: ${NOMS_SOURCES[mesure.source] ?? '?'}`;
  }
  texte('etat', titre);
  texte('etat-detail', detail);

  $('btn-stop').disabled = !connecte;
  $('btn-enregistrer').disabled = !enregistreur && (!connecte || sansNouvelles);
  $('btn-enregistrer').classList.toggle('actif', enregistreur !== null);
  texte('btn-enregistrer', enregistreur ? `Stop and save (${Math.floor(enregistreur.t / 1000)} s)` : 'Record');
  const relache = e === ETAT.RELACHE;
  texte('btn-couple', relache ? 'Enable torque' : 'Release torque');
  $('btn-couple').disabled = !connecte || sansNouvelles || !(relache || e === ETAT.MAINTIEN);

  // Bandeau : une seule consigne à la fois, la plus urgente.
  const bandeau = $('bandeau');
  let message = null;
  if (sansNouvelles && mesure) message = ['The arm has stopped responding. What you see may be out of date.', null];
  else if (connecte && !sansNouvelles && e === ETAT.DEFAUT) message = [`${nomsDefauts(mesure.defauts) || 'Fault'}. The arm has stopped.`, 'Clear fault'];
  else if (connecte && !sansNouvelles && relache) message = ['Torque is off: the arm is not holding itself up.', 'Enable torque'];
  bandeau.hidden = !message;
  bandeau.classList.toggle('grave', e === ETAT.DEFAUT && !sansNouvelles);
  if (message) {
    texte('bandeau-texte', message[0]);
    texte('bandeau-action', message[1] ?? '');
    $('bandeau-action').hidden = !message[1];
  }

  const jog = empechement('jog');
  const aller = empechement('aller');
  const pince = empechement('pince');
  for (const b of boutonsJog) { b.disabled = jog !== null; b.title = jog ?? ''; }
  if (jog) arreterJog();
  for (const id of ['pince', 'btn-pince-fermer', 'btn-pince-ouvrir']) { $(id).disabled = pince !== null; $(id).title = pince ?? ''; }
  for (const id of ['btn-home', 'btn-seq-rejouer', 'btn-seq-boucler']) { $(id).disabled = aller !== null; $(id).title = aller ?? ''; }
  const muet = !connecte || sansNouvelles;
  for (const id of ['btn-seq-ajouter', 'btn-seq-vider', 'btn-seq-sauver', 'btn-appliquer', 'btn-relire', 'btn-sauver-params', 'btn-garder-mesure']) {
    $(id).disabled = muet;
  }
  $('btn-aller').disabled = aller !== null || !cible.modifiee || !trajetPossible;
  $('btn-aller').title = aller ?? '';
  $('btn-annuler-cible').disabled = !cible.modifiee;
  for (const l of $('positions').querySelectorAll('[data-viser]')) l.disabled = muet;
}

/** N'écrit que si le texte change : évite de relire l'état 20 fois par seconde. */
function texte(id, valeur) {
  if ($(id).textContent !== valeur) $(id).textContent = valeur;
}

setInterval(() => { if (transport) majDisponibilite(); }, 200);

// --- Pilotage manuel (jog) ------------------------------------------------------------

const boutonsJog = [];
let jogActif = null;
let jogEnVol = false;

function vitesseJog(repere, axe) {
  const lineaire = repere === 1 && axe <= 2;
  const nominale = lineaire ? JOG.vitesseCartesienne : repere === 0 ? JOG.vitesseArticulaire : JOG.vitesseAngle;
  const limite = lineaire ? params.vMaxCartesienne : params.vMaxArticulaire;
  return Math.min(nominale, limite) * (Number($('vitesse').value) / 100);
}

/**
 * Si la radio est lente, on saute des envois au lieu de les empiler : une file de
 * vieux ordres ferait continuer le bras après le relâchement du bouton.
 */
function envoyerJog(repere, axe, vitesse) {
  if (!transport || (jogEnVol && vitesse !== 0)) return;
  jogEnVol = true;
  transport.ecrire('jog', P.encoderJog(repere, axe, vitesse), { sansReponse: true })
    .catch((e) => journal(`Manual control: ${e.message}`, true))
    .finally(() => { jogEnVol = false; });
}

function demarrerJog(repere, axe, sens, bouton) {
  arreterJog();
  if (empechement('jog')) return;
  const envoi = () => envoyerJog(repere, axe, Math.round(sens * vitesseJog(repere, axe)));
  jogActif = { repere, axe, bouton, minuterie: setInterval(envoi, JOG.periodeMs) };
  bouton.classList.add('actif');
  envoi();
}

function arreterJog() {
  if (!jogActif) return;
  const { repere, axe, bouton, minuterie } = jogActif;
  jogActif = null;
  clearInterval(minuterie);
  bouton.classList.remove('actif');
  envoyerJog(repere, axe, 0);
}

function boutonJog(titre, detail, repere, axe, sens, nomAccessible) {
  const b = creer('button', { type: 'button', className: 'jog' });
  const mot = creer('span', { className: 'mot' }, creer('b', { textContent: titre }));
  if (detail) mot.append(creer('small', { textContent: detail }));
  b.append(mot);
  b.setAttribute('aria-label', nomAccessible);
  b.addEventListener('pointerdown', (e) => {
    if (e.button !== 0) return;
    e.preventDefault();
    b.setPointerCapture(e.pointerId);
    demarrerJog(repere, axe, sens, b);
  });
  for (const fin of ['pointerup', 'pointercancel', 'lostpointercapture']) {
    b.addEventListener(fin, () => { if (jogActif?.bouton === b) arreterJog(); });
  }
  b.addEventListener('contextmenu', (e) => e.preventDefault());
  // Au clavier : Espace ou Entrée, maintenus eux aussi.
  b.addEventListener('keydown', (e) => {
    if (e.key !== ' ' && e.key !== 'Enter') return;
    e.preventDefault();
    if (!e.repeat) demarrerJog(repere, axe, sens, b);
  });
  b.addEventListener('keyup', (e) => { if (e.key === ' ' || e.key === 'Enter') arreterJog(); });
  b.addEventListener('blur', () => { if (jogActif?.bouton === b) arreterJog(); });
  boutonsJog.push(b);
  return b;
}

const DIRECTIONS = [
  ['x+', 'Forward', 0, 1, 'ArrowUp'], ['x-', 'Back', 0, -1, 'ArrowDown'],
  ['y+', 'Left', 1, 1, 'ArrowLeft'], ['y-', 'Right', 1, -1, 'ArrowRight'],
  ['z+', 'Up', 2, 1, 'PageUp'], ['z-', 'Down', 2, -1, 'PageDown'],
];
const touches = new Map();
for (const [code, mot, axe, sens, touche] of DIRECTIONS) {
  const b = boutonJog(mot, code.replace('-', '−'), 1, axe, sens, mot);
  b.dataset.c = code;
  touches.set(touche, () => demarrerJog(1, axe, sens, b));
  $('croix').append(b);
}
$('croix').append(creer('i', { textContent: 'x, y' }), creer('i', { textContent: 'z' }));

function ligneJog(conteneur, nom, repere, axe) {
  const valeur = creer('span', { className: 'mesure' });
  const course = creer('div', { className: 'course' });
  const milieu = creer('div', {}, creer('p', {}, creer('span', { textContent: nom }), valeur));
  if (repere === 0) milieu.append(course);
  conteneur.append(creer('div', { className: 'ligne-jog' },
    boutonJog('−', '', repere, axe, -1, `${nom}, negative direction`), milieu, boutonJog('+', '', repere, axe, 1, `${nom}, positive direction`)));
  return { valeur, course };
}
ligneJog($('jog-angles'), 'Pitch (tilt)', 1, 3);
ligneJog($('jog-angles'), 'Roll (turn)', 1, 4);
const lignesJog = NOMS_ARTICULATIONS.map((nom, i) => ligneJog($('jog-articulations'), nom, 0, i + 1));

const repereJog = () => Number(document.querySelector('[name="repere"]:checked').value);
for (const r of document.querySelectorAll('[name="repere"]')) {
  r.addEventListener('change', () => {
    arreterJog();
    $('jog-outil').hidden = repereJog() !== 1;
    $('jog-articulations').hidden = repereJog() !== 0;
  });
}

let toucheJog = null;
document.addEventListener('keydown', (e) => {
  if (e.key === 'Escape') {
    if (transport) stop();
    return;
  }
  const action = touches.get(e.key);
  if (!action || onglet !== 'manuel' || repereJog() !== 1 || $('dialogue').open || e.ctrlKey || e.altKey) return;
  if (e.target.closest('input, [role="tab"], #journal')) return;
  e.preventDefault();
  if (e.repeat) return;
  toucheJog = e.key;
  action();
});
document.addEventListener('keyup', (e) => {
  if (e.key !== toucheJog) return;
  toucheJog = null;
  arreterJog();
});
window.addEventListener('blur', arreterJog);
document.addEventListener('visibilitychange', () => { if (document.hidden) arreterJog(); });

// --- Position visée --------------------------------------------------------------------

const CHAMPS_POSE = [['x', 'x', 'mm'], ['y', 'y', 'mm'], ['z', 'z', 'mm'], ['tangage', 'Pitch', '°'], ['roulis', 'Roll', '°']];
let trajetPossible = true;

for (const [cle, nom, unite] of CHAMPS_POSE) {
  const champ = creer('input', { type: 'number', id: `c-${cle}`, step: 1 });
  champ.addEventListener('input', () => {
    const v = champ.valueAsNumber;
    champ.setAttribute('aria-invalid', Number.isNaN(v));
    if (!Number.isNaN(v)) viserPose({ ...cible.pose, [cle]: v }, champ);
  });
  champ.addEventListener('keydown', (e) => { if (e.key === 'Enter' && !$('btn-aller').disabled) aller(); });
  $('champs-pose').append(creer('label', {}, nom, creer('span', {}, champ, unite)));
}

const lignesArticulations = NOMS_COURTS.map((nom, i) => {
  const { min, max } = BUTEES[i];
  const curseur = creer('input', { type: 'range', id: `q${i}`, min, max, step: 0.5 });
  const reel = creer('i', { className: 'reel', title: 'Actual position' });
  const valeur = creer('output');
  curseur.addEventListener('input', () => {
    const q = [...cible.q];
    q[i] = Number(curseur.value);
    viserAngles(q, true);
  });
  const etiquette = creer('label', { textContent: nom, title: NOMS_ARTICULATIONS[i] });
  etiquette.htmlFor = curseur.id;
  $('articulations').append(creer('div', { className: 'articulation' }, etiquette, creer('div', {}, curseur, reel), valeur));
  return { curseur, reel, valeur };
});

function viserAngles(q, modifiee) {
  Object.assign(cible, { q: [...q], pose: cinematiqueDirecte(q).pose, atteignable: dansButees(q), modifiee });
  majCible(null);
}

function viserPose(pose, champ = null) {
  const q = cinematiqueInverse(pose, mesure?.angles[0] ?? cible.q[0]);
  Object.assign(cible, { pose, atteignable: q !== null, modifiee: true });
  if (q) cible.q = q;
  majCible(champ);
}

/** champSaisi : champ en cours de frappe, à ne pas réécrire sous les doigts. */
function majCible(champSaisi) {
  for (const [cle] of CHAMPS_POSE) {
    const champ = $(`c-${cle}`);
    if (champ === champSaisi || (!cible.modifiee && champ === document.activeElement)) continue;
    champ.value = Math.round(cible.pose[cle]) || 0;
    champ.setAttribute('aria-invalid', false);
  }
  cible.q.forEach((angle, i) => {
    lignesArticulations[i].curseur.value = angle;
    lignesArticulations[i].valeur.textContent = `${nombre(angle, 1)}°`;
  });
  majVerdict();
  majDisponibilite();
}

const enLigne = () => document.querySelector('[name="trajet"]:checked').value === '1';
const poseEnvoyee = () => ({
  x: Math.round(cible.pose.x), y: Math.round(cible.pose.y), z: Math.round(cible.pose.z),
  tangage: cible.pose.tangage, roulis: cible.pose.roulis,
});

/** Durée minimale (s) du trajet demandé ; null s'il est impossible en ligne droite. */
function dureeTrajet() {
  if (!mesure) return 0;
  return enLigne() ? dureeLigne(mesure.angles, poseEnvoyee(), params) : dureeMinimale(mesure.angles, cible.q, params);
}

/** Durée à envoyer (ms). 0 : au plus vite, c'est le bras qui la calcule. */
function dureeEnvoyee(tMin) {
  const part = Number($('vitesse').value) / 100;
  return part >= 1 ? 0 : Math.min(60000, Math.ceil((tMin * 1000) / part));
}

function majVerdict() {
  const v = $('verdict');
  trajetPossible = cible.atteignable;
  let message = '';
  if (!cible.modifiee) message = 'The target is on the arm.';
  else if (!cible.atteignable) message = 'Out of reach: move the target closer to the arm or change the pitch.';
  else {
    const t = dureeTrajet();
    if (t === null) {
      trajetPossible = false;
      message = 'The straight line leaves the reachable area. Choose Shortest.';
    } else {
      const ms = dureeEnvoyee(t);
      message = `Reachable. The move takes about ${nombre(Math.max(0.1, ms ? ms / 1000 : t), 1)} s.`;
    }
  }
  texte('verdict', message);
  v.classList.toggle('non', cible.modifiee && !trajetPossible);
}

function aller() {
  const t = dureeTrajet();
  if (!trajetPossible || t === null) return;
  const duree = dureeEnvoyee(t);
  const { x, y, z } = poseEnvoyee();
  const trajet = { type: enLigne() ? 'line' : 'joint', angles: cible.q, pose: cible.pose, dureeMs: duree || t * 1000 };
  if (enLigne()) {
    commander('mvtCartesien', () => P.encoderCiblePose(poseEnvoyee(), duree, true), `Straight line to x ${x}, y ${y}, z ${z} mm`, undefined, { ...trajet, pose: poseEnvoyee() });
  } else {
    commander('mvtArticulaire', () => P.encoderCibleArticulaire(cible.q, duree), `Go to x ${x}, y ${y}, z ${z} mm`, undefined, trajet);
  }
}

$('btn-aller').addEventListener('click', aller);
$('btn-annuler-cible').addEventListener('click', () => {
  viserAngles(mesure?.angles ?? POSITION_REPOS, false);
});
for (const r of document.querySelectorAll('[name="trajet"]')) r.addEventListener('change', () => { majVerdict(); majDisponibilite(); });

// --- Vitesse et pince ---------------------------------------------------------------------

$('vitesse').value = memoire('vitesse', 50);
function majVitesse() {
  $('vitesse-valeur').textContent = `${$('vitesse').value}%`;
  majVerdict();
}
$('vitesse').addEventListener('input', majVitesse);
$('vitesse').addEventListener('change', () => memoriser('vitesse', Number($('vitesse').value)));

let pinceTenue = false; // l'utilisateur règle la pince : ne pas bouger le curseur sous sa main
let pinceMinuterie = 0;
function reglerPince(ouverture) {
  pinceTenue = true;
  clearTimeout(pinceMinuterie);
  pinceMinuterie = setTimeout(() => { pinceTenue = false; }, 1500); // le temps d'y arriver
  $('pince').value = ouverture;
  $('pince-valeur').textContent = `${ouverture}%`;
  commander('pince', () => P.encoderPince(ouverture), `Gripper to ${ouverture}%`);
}
$('pince').addEventListener('input', () => {
  pinceTenue = true;
  clearTimeout(pinceMinuterie);
  $('pince-valeur').textContent = `${$('pince').value}%`;
});
$('pince').addEventListener('change', () => reglerPince(Number($('pince').value)));
$('btn-pince-fermer').addEventListener('click', () => reglerPince(0));
$('btn-pince-ouvrir').addEventListener('click', () => reglerPince(100));

// --- Commandes générales ----------------------------------------------------------------------

function stop() {
  arreterJog();
  commander('commande', () => P.encoderCommande(COMMANDE.STOP), 'STOP', { urgent: true });
}
// Page fermée ou rechargée pendant un mouvement : ne pas laisser le bras finir seul. La Nucleo
// l'arrête aussi d'elle-même quand la page n'écoute plus ou ne signale plus sa présence.
window.addEventListener('pagehide', () => {
  if (transport && [ETAT.MOUVEMENT, ETAT.MANUEL].includes(mesure?.etat)) stop();
});
const activerCouple = () => commander('mode', () => P.encoderMode(2), 'Enable torque');
const acquitter = () => commander('commande', () => P.encoderCommande(COMMANDE.ACQUITTER), 'Clear the fault');

$('btn-stop').addEventListener('click', stop);
$('btn-home').addEventListener('click', () => {
  // Le bras calcule lui-même la durée, la plus courte possible.
  const trajet = mesure && {
    type: 'joint', angles: POSITION_REPOS, pose: cinematiqueDirecte(POSITION_REPOS).pose,
    dureeMs: dureeMinimale(mesure.angles, POSITION_REPOS, params) * 1000,
  };
  commander('commande', () => P.encoderCommande(COMMANDE.HOME), 'Return to rest position', undefined, trajet);
});
$('btn-couple').addEventListener('click', async () => {
  if (mesure?.etat === ETAT.RELACHE) { activerCouple(); return; }
  if (await confirmer('Release torque?', 'The real arm will drop. Hold it before you continue.', 'Release')) {
    commander('mode', () => P.encoderMode(1), 'Release torque');
  }
});
$('bandeau-action').addEventListener('click', () => (mesure?.etat === ETAT.DEFAUT ? acquitter() : activerCouple()));

// --- Programmes et positions --------------------------------------------------------------------

let programme = 0;
for (let i = 0; i < 4; i++) {
  const r = creer('input', { type: 'radio', name: 'programme', value: i, checked: i === 0 });
  r.addEventListener('change', () => { programme = i; majProgramme(); });
  $('programmes').append(creer('label', {}, r, String(i + 1)));
}

function majProgramme() {
  const enCours = mesure && mesure.pointCourant !== 255;
  texte('programme-etat', !transport ? 'No arm connected.'
    : enCours ? `Playing, point ${mesure.pointCourant + 1}. Press STOP to end.`
      : programmesNonVides & (1 << programme) ? `Program ${programme + 1} contains points.`
        : `Program ${programme + 1} is empty. Move the arm where you want, then add its position.`);
}

async function commanderProgramme(action, description) {
  const n = programme;
  if (!await commander('sequence', () => P.encoderSequence(action, n), `Program ${n + 1}: ${description}`)) return;
  if (action !== ACTION_SEQUENCE.VIDER && action !== ACTION_SEQUENCE.AJOUTER) return;
  // Le résultat arrive avec la télémétrie suivante ; le bras ne dit pas le nombre de points.
  setTimeout(() => {
    if (mesure?.dernierStatut !== STATUT.OK) return;
    if (action === ACTION_SEQUENCE.VIDER) programmesNonVides &= ~(1 << n);
    else programmesNonVides |= 1 << n;
    majProgramme();
  }, 300);
}
$('btn-seq-rejouer').addEventListener('click', () => commanderProgramme(ACTION_SEQUENCE.REJOUER, 'play'));
$('btn-seq-boucler').addEventListener('click', () => commanderProgramme(ACTION_SEQUENCE.BOUCLER, 'loop'));
$('btn-seq-ajouter').addEventListener('click', () => commanderProgramme(ACTION_SEQUENCE.AJOUTER, 'add position'));
$('btn-seq-sauver').addEventListener('click', () => commanderProgramme(ACTION_SEQUENCE.SAUVEGARDER, 'save'));
$('btn-seq-vider').addEventListener('click', async () => {
  if (await confirmer(`Clear program ${programme + 1}?`, 'All its points will be erased.', 'Clear')) {
    commanderProgramme(ACTION_SEQUENCE.VIDER, 'clear');
  }
});

const positions = memoire('positions', []).filter((p) => Array.isArray(p?.q) && p.q.length === 5 && p.q.every(Number.isFinite));

function majPositions() {
  if (!positions.length) {
    $('positions').replaceChildren(creer('li', { className: 'vide', textContent: 'None yet.' }));
    return;
  }
  $('positions').replaceChildren(...positions.map((p) => {
    const nom = creer('input', { type: 'text', value: p.nom, maxLength: 40 });
    nom.setAttribute('aria-label', 'Position name');
    nom.addEventListener('change', () => { p.nom = nom.value.trim() || p.nom; nom.value = p.nom; memoriser('positions', positions); });
    const viser = creer('button', { type: 'button', textContent: 'Aim' });
    viser.dataset.viser = '';
    viser.addEventListener('click', () => { viserAngles(p.q, true); ouvrir('position'); });
    const oter = creer('button', { type: 'button', textContent: 'Delete', className: 'discret' });
    oter.addEventListener('click', () => { positions.splice(positions.indexOf(p), 1); memoriser('positions', positions); majPositions(); });
    return creer('li', {}, nom, viser, oter);
  }));
}

function garder(q) {
  let n = positions.length + 1;
  while (positions.some((p) => p.nom === `Position ${n}`)) n++;
  positions.push({ nom: `Position ${n}`, q: q.map((a) => Math.round(a * 10) / 10) });
  memoriser('positions', positions);
  majPositions();
  journal(`Position ${n} kept on this PC`);
}
$('btn-garder').addEventListener('click', () => { if (cible.atteignable) garder(cible.q); });
$('btn-garder-mesure').addEventListener('click', () => { if (mesure) garder(mesure.angles); });

// --- Réglages du bras -------------------------------------------------------------------------------

// clé, nom, unité, min, max, échelle (valeur affichée = valeur envoyée / échelle). Bornes de la doc 03.
const REGLAGES = [
  ['vMaxArticulaire', 'Joint speed', '°/s', 1, 360, 10],
  ['aMaxArticulaire', 'Acceleration', '°/s²', 10, 2000, 1],
  ['vMaxCartesienne', 'Tool speed', 'mm/s', 5, 300, 1],
  ['seuilEcart', 'Error that signals a collision', '°', 2, 30, 10],
  ['seuilCharge', 'Maximum load', '%', 20, 100, 1],
  ['seuilTemperature', 'Maximum temperature', '°C', 40, 55, 1],
  ['coupleMaxPince', 'Gripper force', '%', 10, 100, 1],
];
for (const [cle, nom, unite, min, max, echelle] of REGLAGES) {
  const champ = creer('input', { type: 'number', id: `r-${cle}`, min, max, step: 1 / echelle, required: true });
  champ.addEventListener('input', () => champ.setAttribute('aria-invalid', !champ.checkValidity()));
  $('champs-reglages').append(creer('label', { className: 'reglage' },
    creer('span', {}, creer('b', { textContent: nom }), creer('small', { textContent: `${min} to ${max}` })),
    creer('span', { className: 'unite' }, champ, unite)));
}
function remplirReglages() {
  for (const [cle, , , , , echelle] of REGLAGES) {
    $(`r-${cle}`).value = params[cle] / echelle;
    $(`r-${cle}`).setAttribute('aria-invalid', false);
  }
}

async function lireParams() {
  try {
    params = P.decoderParams(await transport.lire('parametres'));
    remplirReglages();
    texte('reglages-etat', '');
    mesures[2].seuil = params.seuilTemperature;
    mesures[3].seuil = params.seuilCharge;
    majVerdict();
    return true;
  } catch (e) {
    texte('reglages-etat', 'Could not read the arm settings. Try Reload.');
    journal(`Could not read the settings: ${e.message}`, true);
    return false;
  }
}

$('reglages').addEventListener('submit', async (e) => {
  e.preventDefault();
  const faux = REGLAGES.filter(([cle]) => !$(`r-${cle}`).checkValidity());
  if (faux.length) {
    texte('reglages-etat', `Value to correct: ${faux.map(([, nom]) => nom.toLowerCase()).join(', ')}.`);
    $(`r-${faux[0][0]}`).focus();
    return;
  }
  const voulus = Object.fromEntries(REGLAGES.map(([cle, , , , , echelle]) => [cle, Math.round($(`r-${cle}`).valueAsNumber * echelle)]));
  if (!await commander('parametres', () => P.encoderParams(voulus), 'Change settings')) return;
  // La passerelle relit les réglages dans le bras : on compare à ce qui est vraiment en service.
  setTimeout(async () => {
    if (!transport || !await lireParams()) return;
    const pris = REGLAGES.every(([cle]) => params[cle] === voulus[cle]);
    texte('reglages-etat', pris ? 'Settings active in the arm.' : 'The arm kept its previous settings, shown above.');
  }, 500);
});
$('btn-relire').addEventListener('click', lireParams);
$('btn-sauver-params').addEventListener('click', () =>
  commander('commande', () => P.encoderCommande(COMMANDE.SAUVEGARDER), 'Settings save requested'));

$('btn-collision').addEventListener('click', () => transport?.injecterCollision?.());
$('btn-arret-urgence').addEventListener('click', () => {
  if (!(transport instanceof SimulateurBras)) return;
  const enfonce = transport.basculerArretUrgence();
  $('btn-arret-urgence').textContent = enfonce ? "Release the emergency stop" : "Press the emergency stop";
});

// --- Mesures du bas ------------------------------------------------------------------------------------

const DUREE_POINTS = 150; // 30 s à 5 mesures par seconde
const mesures = [
  { nom: 'Voltage', unite: 'V', decimales: 2, min: 0, max: 9, seuil: 6, dessous: true },
  { nom: 'Current', unite: 'A', decimales: 2, min: 0, max: 3 },
  { nom: 'Temperature', unite: '°C', decimales: 0, min: 20, max: 65, seuil: PARAMS_DEFAUT.seuilTemperature },
  { nom: 'Load', unite: '%', decimales: 0, min: 0, max: 100, seuil: PARAMS_DEFAUT.seuilCharge },
].map((m) => {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.setAttribute('viewBox', '0 0 100 30');
  svg.setAttribute('preserveAspectRatio', 'none');
  svg.setAttribute('aria-hidden', 'true');
  const [aire, ligne, courbe] = ['path', 'line', 'path'].map((b) => svg.appendChild(document.createElementNS(svg.namespaceURI, b)));
  aire.setAttribute('class', 'aire');
  const titre = creer('h2', { textContent: m.nom });
  const valeur = creer('span', { textContent: '–' });
  const bloc = creer('div', { title: 'Last 30 seconds' }, titre,
    creer('p', { className: 'valeur' }, valeur, ' ', creer('small', { textContent: m.unite })), svg);
  $('mesures').append(bloc);
  return { ...m, points: [], titre, valeur, bloc, aire, ligne, courbe };
});

function ajouterMesure(m, v) {
  m.points.push(v);
  if (m.points.length > DUREE_POINTS) m.points.shift();
  m.valeur.textContent = nombre(v, m.decimales);
  const y = (x) => (29 - (28 * (Math.min(m.max, Math.max(m.min, x)) - m.min)) / (m.max - m.min)).toFixed(2);
  const x = (i) => (100 - ((m.points.length - 1 - i) * 100) / (DUREE_POINTS - 1)).toFixed(2);
  const trace = m.points.map((p, i) => `${i ? 'L' : 'M'}${x(i)} ${y(p)}`).join('');
  m.courbe.setAttribute('d', trace);
  m.aire.setAttribute('d', `${trace}L100 30L${x(0)} 30Z`);
  if (m.seuil === undefined) return;
  for (const [a, b] of [['x1', 0], ['x2', 100], ['y1', y(m.seuil)], ['y2', y(m.seuil)]]) m.ligne.setAttribute(a, b);
  m.bloc.classList.toggle('haut', m.dessous ? v < m.seuil : v >= m.seuil);
}

const servos = [...NOMS_COURTS, 'Gripper'].map((nom) => $('servos').appendChild(creer('li', { textContent: nom })));
function majServos(bits) {
  servos.forEach((li, i) => {
    li.className = bits === null ? '' : bits & (1 << i) ? 'ok' : 'muet';
    li.title = bits === null ? 'Unknown' : bits & (1 << i) ? 'Responding' : 'Not responding';
  });
}

// --- Onglets et thème --------------------------------------------------------------------------------------

const ONGLETS = ['manuel', 'position', 'programmes', 'reglages'];
function ouvrir(nom) {
  arreterJog();
  onglet = nom;
  for (const o of ONGLETS) {
    $(`p-${o}`).hidden = o !== nom;
    $(`t-${o}`).setAttribute('aria-selected', o === nom);
    $(`t-${o}`).tabIndex = o === nom ? 0 : -1;
  }
  $('commun').hidden = nom === 'reglages';
  $('depart').hidden = nom !== 'position';
  $('ligne-pince').hidden = nom === 'programmes';
  $('rang-pince').hidden = nom !== 'manuel';
}
ONGLETS.forEach((o, i) => {
  $(`t-${o}`).addEventListener('click', () => ouvrir(o));
  $(`t-${o}`).addEventListener('keydown', (e) => {
    const pas = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
    if (!pas) return;
    const suivant = ONGLETS[(i + pas + ONGLETS.length) % ONGLETS.length];
    ouvrir(suivant);
    $(`t-${suivant}`).focus();
  });
});

const vue = creerVue();
function creerVue() {
  try {
    return new Vue3D($('vue3d'), $('calque'), ([x, y, z]) => {
      viserPose({ ...cible.pose, x, y, z });
    });
  } catch (e) {
    journal(`3D view unavailable: ${e.message}`, true);
    return { theme() {}, vue() {}, effacerTrace() {}, dessiner() {} };
  }
}

let sombre = memoire('sombre', matchMedia('(prefers-color-scheme: dark)').matches);
function majTheme() {
  document.documentElement.dataset.theme = sombre ? 'sombre' : 'clair';
  $('btn-theme').textContent = sombre ? 'Light theme' : 'Dark theme';
  vue.theme(sombre);
}
$('btn-theme').addEventListener('click', () => { sombre = !sombre; memoriser('sombre', sombre); majTheme(); });

for (const b of document.querySelectorAll('[data-vue]')) b.addEventListener('click', () => vue.vue(b.dataset.vue));
$('btn-effacer-trace').addEventListener('click', () => vue.effacerTrace());
$('btn-bluetooth').addEventListener('click', () => connecter(new TransportBle()));
$('btn-simulation').addEventListener('click', () => connecter(new SimulateurBras()));
$('btn-deconnecter').addEventListener('click', deconnecter);

// --- Démarrage ----------------------------------------------------------------------------------------------

/** Longueur remplie des curseurs : le style en a besoin, quelle que soit l'origine du changement. */
const curseurs = [...document.querySelectorAll('input[type="range"]')].map((c) => ({ c, v: null }));
function majCurseurs() {
  for (const s of curseurs) {
    if (s.v === s.c.value) continue;
    s.v = s.c.value;
    s.c.style.setProperty('--v', (s.v - s.c.min) / (s.c.max - s.c.min));
  }
}

function image() {
  majCurseurs();
  const viser = transport && mesure && onglet === 'position';
  vue.dessiner({
    q: mesure?.angles ?? POSITION_REPOS,
    pince: mesure?.pince ?? 30,
    fantome: transport && cible.modifiee && cible.atteignable ? cible.q : null,
    fantomePince: mesure?.pince ?? 0,
    viser: viser ? [cible.pose.x, cible.pose.y, cible.pose.z] : null,
    atteignable: cible.atteignable,
    suivre: mesure !== null,
  });
  requestAnimationFrame(image);
}

majTheme();
majVitesse();
remplirReglages();
majPositions();
majProgramme();
viserAngles(POSITION_REPOS, false);
ouvrir('manuel');
majConnexion();
if (!TransportBle.disponible()) $('accueil-erreur').textContent = 'Bluetooth is not available here. Open this page in Chrome or Edge.';
requestAnimationFrame(image);
