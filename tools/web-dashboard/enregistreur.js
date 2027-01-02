// Enregistre ce que le bras envoie, pour en tracer les courbes (tools/plot/courbes.py).
// Une ligne par télémétrie articulaire, 20 par seconde. Aucune dépendance : testé seul par node.
//
// Le bras envoie l'angle mesuré, pas sa consigne : l'ordre (arrivée, durée) est noté sur la
// première ligne qui le suit, et courbes.py en recalcule le trajet prévu.

export const TROU_MAX_MS = 10000; // au-delà, l'horodatage (16 bits, 65 s) devient douteux
export const DUREE_MAX_MS = 600000;

const ARTICULATIONS = ['base', 'shoulder', 'elbow', 'wrist_flex', 'wrist_roll'];
export const COLONNES = [
  'time_s', 'state', ...ARTICULATIONS.map((a) => `${a}_deg`), 'gripper_pct', 'faults', 'point',
  'x_mm', 'y_mm', 'z_mm',
  'voltage_V', 'current_A', 'temperature_C', 'load_pct',
  'command', 'path', ...ARTICULATIONS.map((a) => `target_${a}_deg`), 'target_x_mm', 'target_y_mm', 'target_z_mm', 'duration_ms',
];

// Textes en anglais, mais virgule décimale et point-virgule : le fichier s'ouvre tel quel dans un Excel en français.
const nombre = (v, decimales) => (v === null || v === undefined ? '' : v.toFixed(decimales).replace('.', ','));
const mot = (t) => t.replace(/[;"\r\n]/g, ' ');

export class Enregistreur {
  /** source : « simulation » ou le nom du bras. nomsEtats : libellé de chaque état. */
  constructor(source, nomsEtats, date = new Date()) {
    this.source = source;
    this.nomsEtats = nomsEtats;
    this.date = date;
    this.lignes = [];
    this.t = 0;
    this.horodatage = null;
    this.mesures = null;
    this.ordres = [];
    this.trajet = null;
  }

  /** Note un ordre qui part. trajet : { type, angles, pose, dureeMs } s'il est connu. */
  ordre(texte, trajet = null) {
    this.ordres.push(mot(texte));
    this.trajet = trajet ?? this.trajet;
  }

  /** Mesures électriques (5 par seconde) : écrites une fois, sur la ligne qui suit. */
  pose(p) {
    this.mesures = p;
  }

  /** Ajoute une télémétrie. Rend la raison d'arrêter, ou null. */
  articulaire(t, pose) {
    if (this.horodatage !== null) {
      const dt = (t.horodatage - this.horodatage) & 0xffff;
      if (dt > TROU_MAX_MS) return 'the arm went silent or restarted';
      this.t += dt;
    }
    this.horodatage = t.horodatage;
    const m = this.mesures;
    const tr = this.trajet;
    this.lignes.push([
      nombre(this.t / 1000, 3), this.nomsEtats[t.etat] ?? `State ${t.etat}`, ...t.angles.map((a) => nombre(a, 1)), nombre(t.pince, 1),
      t.defauts, t.pointCourant === 255 ? '' : t.pointCourant + 1,
      nombre(pose.x, 2), nombre(pose.y, 2), nombre(pose.z, 2),
      nombre(m && m.tensionMv / 1000, 3), nombre(m && m.courantMa / 1000, 3), nombre(m && m.temperatureMax, 0), nombre(m && m.chargeMax, 0),
      this.ordres.join(' + '), tr ? tr.type : '', ...ARTICULATIONS.map((_, i) => nombre(tr && tr.angles[i], 1)),
      nombre(tr && tr.pose.x, 2), nombre(tr && tr.pose.y, 2), nombre(tr && tr.pose.z, 2), tr ? Math.round(tr.dureeMs) : '',
    ].join(';'));
    this.mesures = null;
    this.ordres = [];
    this.trajet = null;
    return this.t >= DUREE_MAX_MS ? '10-minute limit reached' : null;
  }

  get nomFichier() {
    const d = this.date;
    const n = (v) => String(v).padStart(2, '0');
    return `arm_${d.getFullYear()}-${n(d.getMonth() + 1)}-${n(d.getDate())}_${n(d.getHours())}-${n(d.getMinutes())}-${n(d.getSeconds())}.csv`;
  }

  /** Le fichier complet. Le premier caractère annonce l'UTF-8 à Excel. */
  csv() {
    const titre = `# Robot arm;${mot(this.source)};${this.date.toISOString()}`;
    return `\ufeff${[titre, COLONNES.join(';'), ...this.lignes].join('\r\n')}\r\n`;
  }
}
