// Codage et décodage des valeurs des caractéristiques BLE (docs 03 § 5.3 et 04 § 2).
// Tous les champs multi-octets sont en little-endian. Les angles circulent en
// dixièmes de degré, l'ouverture de la pince en dixièmes de pour cent.
// Une valeur qui ne tient pas dans son champ lève une RangeError : on ne
// tronque jamais une consigne en silence.

const LE = true;

function verifierEntier(valeur, min, max, nom) {
  if (!Number.isInteger(valeur) || valeur < min || valeur > max) {
    throw new RangeError(`${nom} hors limites : ${valeur} (attendu de ${min} à ${max})`);
  }
  return valeur;
}
const i16 = (v, nom) => verifierEntier(v, -32768, 32767, nom);
const u16 = (v, nom) => verifierEntier(v, 0, 65535, nom);
const u8 = (v, nom) => verifierEntier(v, 0, 255, nom);
const dixiemes = (valeur) => Math.round(valeur * 10);

function nouveau(taille) {
  const octets = new Uint8Array(taille);
  return [octets, new DataView(octets.buffer)];
}

/** Convertit un Uint8Array, un ArrayBuffer ou un DataView en DataView. */
export function vue(donnees) {
  if (donnees instanceof DataView) return donnees;
  if (donnees instanceof Uint8Array) return new DataView(donnees.buffer, donnees.byteOffset, donnees.byteLength);
  if (donnees instanceof ArrayBuffer) return new DataView(donnees);
  throw new TypeError('Données binaires attendues');
}

function verifierLongueur(dv, attendue, nom) {
  if (dv.byteLength < attendue) {
    throw new RangeError(`${nom} : ${dv.byteLength} octet(s) reçu(s), ${attendue} attendu(s)`);
  }
}

/** Affiche des octets en hexadécimal, comme dans les docs : « 84 03 3E FE ». */
export function enHexa(donnees) {
  const dv = vue(donnees);
  const octets = [];
  for (let i = 0; i < dv.byteLength; i++) octets.push(dv.getUint8(i).toString(16).toUpperCase().padStart(2, '0'));
  return octets.join(' ');
}

// --- Commandes (page → bras) -------------------------------------------------

export const encoderMode = (mode) => Uint8Array.of(u8(mode, 'mode'));
export const encoderCommande = (code) => Uint8Array.of(u8(code, 'commande'));
export const encoderSequence = (action, numero) => Uint8Array.of(u8(action, 'action'), u8(numero, 'numéro'));

/** Pince : ouverture en %, de 0 (fermée) à 100 (ouverte). */
export function encoderPince(pourcent) {
  const [octets, dv] = nouveau(2);
  dv.setInt16(0, i16(dixiemes(pourcent), 'pince'), LE);
  return octets;
}
export function decoderPince(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 2, 'pince');
  return dv.getInt16(0, LE) / 10;
}

/** cible_articulaire (12 octets) : 5 angles en degrés, durée en ms (0 = la plus courte). */
export function encoderCibleArticulaire(angles, dureeMs) {
  if (angles.length !== 5) throw new RangeError('5 angles attendus');
  const [octets, dv] = nouveau(12);
  angles.forEach((angle, i) => dv.setInt16(2 * i, i16(dixiemes(angle), `angle ${i + 1}`), LE));
  dv.setUint16(10, u16(Math.round(dureeMs), 'durée'), LE);
  return octets;
}
export function decoderCibleArticulaire(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 12, 'cible_articulaire');
  const angles = [0, 1, 2, 3, 4].map((i) => dv.getInt16(2 * i, LE) / 10);
  return { angles, dureeMs: dv.getUint16(10, LE) };
}

/** cible_pose (13 octets) : position en mm, angles en degrés, ligne droite ou non. */
export function encoderCiblePose(pose, dureeMs, ligneDroite) {
  const [octets, dv] = nouveau(13);
  dv.setInt16(0, i16(Math.round(pose.x), 'x'), LE);
  dv.setInt16(2, i16(Math.round(pose.y), 'y'), LE);
  dv.setInt16(4, i16(Math.round(pose.z), 'z'), LE);
  dv.setInt16(6, i16(dixiemes(pose.tangage), 'tangage'), LE);
  dv.setInt16(8, i16(dixiemes(pose.roulis), 'roulis'), LE);
  dv.setUint16(10, u16(Math.round(dureeMs), 'durée'), LE);
  dv.setUint8(12, ligneDroite ? 1 : 0);
  return octets;
}
export function decoderCiblePose(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 13, 'cible_pose');
  return {
    pose: {
      x: dv.getInt16(0, LE),
      y: dv.getInt16(2, LE),
      z: dv.getInt16(4, LE),
      tangage: dv.getInt16(6, LE) / 10,
      roulis: dv.getInt16(8, LE) / 10,
    },
    dureeMs: dv.getUint16(10, LE),
    type: dv.getUint8(12),
  };
}

/** JOG (4 octets) : repère 0 = articulaire / 1 = cartésien, axe, vitesse brute (0,1°/s ou mm/s). */
export function encoderJog(repere, axe, vitesse) {
  const [octets, dv] = nouveau(4);
  dv.setUint8(0, u8(repere, 'repère'));
  dv.setUint8(1, u8(axe, 'axe'));
  dv.setInt16(2, i16(Math.round(vitesse), 'vitesse'), LE);
  return octets;
}
export function decoderJog(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 4, 'jog');
  return { repere: dv.getUint8(0), axe: dv.getUint8(1), vitesse: dv.getInt16(2, LE) };
}

/** params (12 octets), dans les unités brutes de la doc 03. */
export function encoderParams(p) {
  const [octets, dv] = nouveau(12);
  dv.setUint16(0, u16(p.vMaxArticulaire, 'v_max_articulaire'), LE);
  dv.setUint16(2, u16(p.aMaxArticulaire, 'a_max_articulaire'), LE);
  dv.setUint16(4, u16(p.vMaxCartesienne, 'v_max_cartesienne'), LE);
  dv.setUint16(6, u16(p.seuilEcart, 'seuil_ecart'), LE);
  dv.setUint8(8, u8(p.seuilCharge, 'seuil_charge'));
  dv.setUint8(9, u8(p.seuilTemperature, 'seuil_temperature'));
  dv.setUint8(10, u8(p.coupleMaxPince, 'couple_max_pince'));
  dv.setUint8(11, 0);
  return octets;
}
export function decoderParams(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 12, 'params');
  return {
    vMaxArticulaire: dv.getUint16(0, LE),
    aMaxArticulaire: dv.getUint16(2, LE),
    vMaxCartesienne: dv.getUint16(4, LE),
    seuilEcart: dv.getUint16(6, LE),
    seuilCharge: dv.getUint8(8),
    seuilTemperature: dv.getUint8(9),
    coupleMaxPince: dv.getUint8(10),
  };
}

// --- Télémétrie (bras → page) ------------------------------------------------

/** telemetrie_articulaire (20 octets). Angles en degrés, pince en %. */
export function encoderTelemetrieArticulaire(t) {
  const [octets, dv] = nouveau(20);
  dv.setUint16(0, t.horodatage & 0xffff, LE);
  t.angles.forEach((angle, i) => dv.setInt16(2 + 2 * i, i16(dixiemes(angle), `angle ${i + 1}`), LE));
  dv.setInt16(12, i16(dixiemes(t.pince), 'pince'), LE);
  dv.setUint8(14, u8(t.etat, 'état'));
  dv.setUint16(15, u16(t.defauts, 'défauts'), LE);
  dv.setUint8(17, u8(t.dernierStatut, 'dernier_statut'));
  dv.setUint8(18, u8(t.pointCourant, 'point_courant'));
  dv.setUint8(19, u8(t.source, 'source'));
  return octets;
}
export function decoderTelemetrieArticulaire(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 20, 'telemetrie_articulaire');
  return {
    horodatage: dv.getUint16(0, LE),
    angles: [0, 1, 2, 3, 4].map((i) => dv.getInt16(2 + 2 * i, LE) / 10),
    pince: dv.getInt16(12, LE) / 10,
    etat: dv.getUint8(14),
    defauts: dv.getUint16(15, LE),
    dernierStatut: dv.getUint8(17),
    pointCourant: dv.getUint8(18),
    source: dv.getUint8(19),
  };
}

/** telemetrie_pose (20 octets). */
export function encoderTelemetriePose(t) {
  const [octets, dv] = nouveau(20);
  dv.setUint16(0, t.horodatage & 0xffff, LE);
  dv.setInt16(2, i16(Math.round(t.x), 'x'), LE);
  dv.setInt16(4, i16(Math.round(t.y), 'y'), LE);
  dv.setInt16(6, i16(Math.round(t.z), 'z'), LE);
  dv.setInt16(8, i16(dixiemes(t.tangage), 'tangage'), LE);
  dv.setInt16(10, i16(dixiemes(t.roulis), 'roulis'), LE);
  dv.setUint16(12, u16(Math.round(t.tensionMv), 'tension'), LE);
  dv.setUint16(14, u16(Math.round(t.courantMa), 'courant'), LE);
  dv.setUint8(16, u8(Math.round(t.temperatureMax), 'temperature_max'));
  dv.setUint8(17, u8(Math.round(t.chargeMax), 'charge_max'));
  dv.setUint8(18, u8(t.servoChargeMax, 'servo_charge_max'));
  dv.setUint8(19, u8(t.servosOk, 'servos_ok'));
  return octets;
}
export function decoderTelemetriePose(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 20, 'telemetrie_pose');
  return {
    horodatage: dv.getUint16(0, LE),
    x: dv.getInt16(2, LE),
    y: dv.getInt16(4, LE),
    z: dv.getInt16(6, LE),
    tangage: dv.getInt16(8, LE) / 10,
    roulis: dv.getInt16(10, LE) / 10,
    tensionMv: dv.getUint16(12, LE),
    courantMa: dv.getUint16(14, LE),
    temperatureMax: dv.getUint8(16),
    chargeMax: dv.getUint8(17),
    servoChargeMax: dv.getUint8(18),
    servosOk: dv.getUint8(19),
  };
}

/** Caractéristique « Informations » : info (8 octets) + version de la WB09KE (3 octets) + cause de son dernier démarrage (depuis 0.6.0). */
export function encoderInfo(i) {
  const [octets, dv] = nouveau(12);
  i.versionRa.forEach((v, k) => dv.setUint8(k, u8(v, 'version RA4E2')));
  dv.setUint8(3, u8(i.causeReset, 'cause_reset'));
  dv.setUint8(4, u8(i.servosDetectes, 'servos_detectes'));
  dv.setUint8(5, u8(i.sequencesNonVides, 'sequences_non_vides'));
  dv.setUint16(6, u16(i.tensionServosMv, 'tension_servos'), LE);
  i.versionWb.forEach((v, k) => dv.setUint8(8 + k, u8(v, 'version WB09KE')));
  dv.setUint8(11, u8(i.causeResetWb, 'cause_reset WB09KE'));
  return octets;
}
export function decoderInfo(donnees) {
  const dv = vue(donnees);
  verifierLongueur(dv, 8, 'info');
  return {
    versionRa: [dv.getUint8(0), dv.getUint8(1), dv.getUint8(2)],
    causeReset: dv.getUint8(3),
    servosDetectes: dv.getUint8(4),
    sequencesNonVides: dv.getUint8(5),
    tensionServosMv: dv.getUint16(6, LE),
    versionWb: dv.byteLength >= 11 ? [dv.getUint8(8), dv.getUint8(9), dv.getUint8(10)] : null,
    causeResetWb: dv.byteLength >= 12 ? dv.getUint8(11) : null,
  };
}
