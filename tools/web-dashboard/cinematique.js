// Cinématique du bras, portée en JavaScript depuis la doc 08 (§ 2 à 4).
// Mêmes formules que le firmware de la RA4E2 : la vue 3D montre donc ce que
// le contrôleur calcule. Angles en degrés à l'extérieur, en radians à l'intérieur.

import { DIMENSIONS, BUTEES } from './config.js';

const RAD = Math.PI / 180;

/** Ramène un angle en degrés dans ]-180, 180]. */
export function normaliser(deg) {
  let a = deg % 360;
  if (a <= -180) a += 360;
  if (a > 180) a -= 360;
  return a;
}

export function dansButees(q) {
  return q.every((angle, i) => angle >= BUTEES[i].min - 1e-6 && angle <= BUTEES[i].max + 1e-6);
}

/**
 * Cinématique directe (doc 08 § 2).
 * Renvoie la pose de l'outil et la position 3D de chaque articulation (mm).
 */
export function cinematiqueDirecte(q, dim = DIMENSIONS) {
  const q1 = q[0] * RAD;
  const a2 = q[1] * RAD;
  const a3 = a2 + q[2] * RAD;
  const a4 = a3 + q[3] * RAD;

  const r1 = dim.r0 + dim.L1 * Math.cos(a2);
  const z1 = dim.h0 + dim.L1 * Math.sin(a2);
  const r2 = r1 + dim.L2 * Math.cos(a3);
  const z2 = z1 + dim.L2 * Math.sin(a3);
  const r3 = r2 + dim.L3 * Math.cos(a4);
  const z3 = z2 + dim.L3 * Math.sin(a4);

  const plan = (r, z) => [r * Math.cos(q1), r * Math.sin(q1), z];
  const outil = plan(r3, z3);
  return {
    points: {
      base: [0, 0, 0],
      colonne: plan(0, dim.h0),
      epaule: plan(dim.r0, dim.h0),
      coude: plan(r1, z1),
      poignet: plan(r2, z2),
      outil,
    },
    pose: { x: outil[0], y: outil[1], z: outil[2], tangage: normaliser(a4 / RAD), roulis: q[4] },
  };
}

/**
 * Cinématique inverse (doc 08 § 3), solution « coude en haut ».
 * Renvoie les 5 angles en degrés, ou null si la pose est hors d'atteinte ou hors butées.
 */
export function cinematiqueInverse(pose, q1Actuel = 0, dim = DIMENSIONS) {
  const phi = pose.tangage * RAD;
  // Sur l'axe de la base (< 1 mm), q1 est indéterminé : on garde l'actuel, comme le firmware.
  const q1 = Math.hypot(pose.x, pose.y) < 1 ? q1Actuel * RAD : Math.atan2(pose.y, pose.x);
  const r = pose.x * Math.cos(q1) + pose.y * Math.sin(q1);

  const rw = r - dim.r0 - dim.L3 * Math.cos(phi);
  const zw = pose.z - dim.h0 - dim.L3 * Math.sin(phi);
  const c3 = (rw * rw + zw * zw - dim.L1 * dim.L1 - dim.L2 * dim.L2) / (2 * dim.L1 * dim.L2);
  if (Math.abs(c3) > 1) return null;

  const q3 = -Math.acos(c3);
  const q2 = Math.atan2(zw, rw) - Math.atan2(dim.L2 * Math.sin(q3), dim.L1 + dim.L2 * Math.cos(q3));
  const q4 = phi - q2 - q3;

  const q = [q1, q2, q3, q4].map((a) => normaliser(a / RAD));
  q.push(pose.roulis);
  return dansButees(q) ? q : null;
}

/** Profil quintique « minimum jerk » (doc 08 § 4.1) : s(0) = 0, s(1) = 1. */
export function profilQuintique(tau) {
  const t = Math.min(Math.max(tau, 0), 1);
  return t * t * t * (10 - 15 * t + 6 * t * t);
}

/**
 * Durée minimale (s) d'un mouvement articulaire synchronisé.
 * vMax en 0,1°/s et aMax en °/s², comme dans la structure params.
 */
export function dureeMinimale(depart, arrivee, params) {
  const vMax = params.vMaxArticulaire / 10;
  const aMax = params.aMaxArticulaire;
  let t = 0;
  depart.forEach((d, i) => {
    const delta = Math.abs(arrivee[i] - d);
    t = Math.max(t, (1.875 * delta) / vMax, Math.sqrt((5.77 * delta) / aMax));
  });
  return t;
}

const CLES_POSE = ['x', 'y', 'z', 'tangage', 'roulis'];

export function interpolerPose(depart, arrivee, s) {
  const pose = {};
  for (const cle of CLES_POSE) pose[cle] = depart[cle] + (arrivee[cle] - depart[cle]) * s;
  return pose;
}

/** Vérifie une ligne droite sur 50 points avant de la lancer (doc 08 § 4.2). */
export function ligneAtteignable(depart, arrivee, q1Actuel, points = 50) {
  for (let k = 0; k <= points; k++) {
    if (!cinematiqueInverse(interpolerPose(depart, arrivee, k / points), q1Actuel)) return false;
  }
  return true;
}

/**
 * Durée minimale (s) d'une ligne droite : mêmes trois bornes que ligne.c dans le firmware.
 * Renvoie null si un point du trajet est hors d'atteinte.
 */
export function dureeLigne(qDepart, arrivee, params, points = 50) {
  const depart = cinematiqueDirecte(qDepart).pose;
  let precedent = qDepart;
  let ecartMax = 0;
  for (let k = 0; k <= points; k++) {
    const q = cinematiqueInverse(interpolerPose(depart, arrivee, k / points), qDepart[0]);
    if (!q) return null;
    if (k > 0) q.forEach((angle, i) => { ecartMax = Math.max(ecartMax, Math.abs(angle - precedent[i])); });
    precedent = q;
  }
  const distance = Math.hypot(arrivee.x - depart.x, arrivee.y - depart.y, arrivee.z - depart.z);
  return Math.max(
    dureeMinimale(qDepart, precedent, params),
    (1.875 * distance) / params.vMaxCartesienne,
    (1.875 * ecartMax * points) / (params.vMaxArticulaire / 10),
  );
}
