// Simulateur du contrôleur RA4E2 vu depuis le Bluetooth.
//
// Il expose la même interface que TransportBle (connecter, ecrire, lire,
// surNotification, surDeconnexion) et produit les mêmes trames binaires que
// le vrai contrôleur : la page ne fait aucune différence entre les deux.
// Il reprend les règles de validation de la doc 03 § 5.4 et la machine à
// états de la doc 02, de façon simplifiée (pas de dynamique des servos).

import {
  POSITION_REPOS, BUTEES, PARAMS_DEFAUT, ETAT, DEFAUT, STATUT, COMMANDE, ACTION_SEQUENCE,
} from './config.js';
import * as P from './protocole.js';
import {
  cinematiqueDirecte, cinematiqueInverse, dansButees, profilQuintique, dureeMinimale,
  interpolerPose, ligneAtteignable,
} from './cinematique.js';

const PERIODE_MS = 10; // cycle de commande de la RA4E2 (100 Hz)
const DUREE_ARRET_S = 0.4; // ralentissement du temps de trajectoire sur STOP
const HOMME_MORT_MS = 200; // ES-04
const RAMPE_JOG_S = 0.25; // temps pour atteindre la vitesse de jog demandée
const MAX_POINTS_SEQUENCE = 32;

const LONGUEURS = { mode: 1, pince: 2, mvtArticulaire: 12, mvtCartesien: 13, jog: 4, commande: 1, sequence: 2, parametres: 12 };
const CLES_POSE = ['x', 'y', 'z', 'tangage', 'roulis'];

const BORNES_PARAMS = {
  vMaxArticulaire: [10, 3600], aMaxArticulaire: [10, 2000], vMaxCartesienne: [5, 300], seuilEcart: [20, 300],
  seuilCharge: [20, 100], seuilTemperature: [40, 55], coupleMaxPince: [10, 100],
};

export class SimulateurBras {
  constructor() {
    this.surNotification = null;
    this.surDeconnexion = null;
    this.minuterie = null;
    this.reinitialiser();
  }

  get nom() {
    return 'simulateur';
  }

  reinitialiser() {
    this.q = [...POSITION_REPOS];
    this.pince = 0;
    this.pinceCible = 0;
    this.etat = ETAT.RELACHE;
    this.defauts = 0;
    this.dernierStatut = STATUT.OK;
    this.source = 0;
    this.params = { ...PARAMS_DEFAUT };
    this.trajet = null;
    this.jog = null;
    this.sequences = [[], [], [], []];
    this.lecture = null;
    this.horlogeMs = 0;
    this.arretUrgence = false;
    this.temperature = 31;
  }

  // --- Interface commune avec TransportBle ---------------------------------

  async connecter() {
    this.minuterie = setInterval(() => this.pas(), PERIODE_MS);
    setTimeout(() => this.notifier('statutPasserelle', Uint8Array.of(0)), 0);
  }

  deconnecter() {
    clearInterval(this.minuterie);
    this.minuterie = null;
    this.surDeconnexion?.();
  }

  async lire(nom) {
    switch (nom) {
      case 'informations':
        return P.vue(P.encoderInfo({
          versionRa: [0, 1, 0],
          causeReset: 0,
          servosDetectes: 0x3f,
          sequencesNonVides: this.sequences.reduce((bits, s, i) => (s.length ? bits | (1 << i) : bits), 0),
          tensionServosMv: 7400,
          versionWb: [0, 6, 1],
          causeResetWb: 0,
        }));
      case 'parametres':
        return P.vue(P.encoderParams(this.params));
      case 'pince':
        return P.vue(P.encoderPince(this.pinceCible));
      default:
        throw new Error(`Caractéristique non lisible : ${nom}`);
    }
  }

  async ecrire(nom, octets) {
    const dv = P.vue(octets);
    if (!(nom in LONGUEURS)) throw new Error(`Caractéristique non inscriptible : ${nom}`);
    // Comme la WB09KE : une mauvaise longueur est refusée au niveau ATT (doc 04 § 2.1).
    if (dv.byteLength !== LONGUEURS[nom]) throw new Error('Longueur invalide (erreur ATT 0x0D)');
    if (nom === 'commande' && dv.getUint8(0) === COMMANDE.PRESENCE) return; // reste sur la WB09KE
    this.dernierStatut = this.traiter(nom, dv);
    if (nom !== 'jog') this.source = 2;
  }

  // --- Défauts injectés depuis la page (démonstration) ---------------------

  injecterCollision() {
    this.declencherDefaut(DEFAUT.COLLISION);
  }

  basculerArretUrgence() {
    this.arretUrgence = !this.arretUrgence;
    if (this.arretUrgence) this.declencherDefaut(DEFAUT.ARRET_URGENCE);
    return this.arretUrgence;
  }

  declencherDefaut(bit) {
    this.defauts |= 1 << bit;
    this.trajet = null;
    this.jog = null;
    this.lecture = null;
    this.etat = ETAT.DEFAUT;
  }

  // --- Commandes ------------------------------------------------------------

  get coupleActif() {
    return [ETAT.MAINTIEN, ETAT.MOUVEMENT, ETAT.MANUEL, ETAT.ARRET_CONTROLE].includes(this.etat);
  }

  traiter(nom, dv) {
    switch (nom) {
      case 'mode':
        return this.cmdMode(dv.getUint8(0));
      case 'pince':
        return this.cmdPince(P.decoderPince(dv));
      case 'mvtArticulaire': {
        const c = P.decoderCibleArticulaire(dv);
        return this.cmdArticulaire(c.angles, c.dureeMs);
      }
      case 'mvtCartesien': {
        const c = P.decoderCiblePose(dv);
        return this.cmdPose(c.pose, c.dureeMs, c.type);
      }
      case 'jog':
        return this.cmdJog(P.decoderJog(dv));
      case 'commande':
        return this.cmdSysteme(dv.getUint8(0));
      case 'sequence':
        return this.cmdSequence(dv.getUint8(0), dv.getUint8(1));
      case 'parametres':
        return this.cmdParams(P.decoderParams(dv));
      default:
        return STATUT.TYPE_INCONNU;
    }
  }

  cmdMode(mode) {
    if (mode !== 1 && mode !== 2) return STATUT.HORS_LIMITES;
    if (this.etat !== ETAT.RELACHE && this.etat !== ETAT.MAINTIEN) return STATUT.REFUSE_ETAT;
    if (mode === 2 && this.arretUrgence) return STATUT.REFUSE_ETAT;
    this.etat = mode === 1 ? ETAT.RELACHE : ETAT.MAINTIEN;
    return STATUT.OK;
  }

  cmdPince(pourcent) {
    if (pourcent < 0 || pourcent > 100) return STATUT.HORS_LIMITES;
    if (!this.coupleActif) return STATUT.REFUSE_ETAT;
    this.pinceCible = pourcent;
    return STATUT.OK;
  }

  cmdArticulaire(angles, dureeMs) {
    if (!dansButees(angles)) return STATUT.HORS_LIMITES;
    if (this.etat !== ETAT.MAINTIEN) return STATUT.REFUSE_ETAT;
    const tMin = dureeMinimale(this.q, angles, this.params);
    const duree = dureeMs ? dureeMs / 1000 : tMin;
    if (duree < tMin - 1e-3) return STATUT.HORS_LIMITES;
    this.demarrerArticulaire(angles, duree);
    return STATUT.OK;
  }

  cmdPose(pose, dureeMs, type) {
    if (type > 1) return STATUT.HORS_LIMITES;
    if (this.etat !== ETAT.MAINTIEN) return STATUT.REFUSE_ETAT;
    const qCible = cinematiqueInverse(pose, this.q[0]);
    if (!qCible) return STATUT.HORS_ATTEINTE;

    let tMin = dureeMinimale(this.q, qCible, this.params);
    if (type === 0) {
      const duree = dureeMs ? dureeMs / 1000 : tMin;
      if (duree < tMin - 1e-3) return STATUT.HORS_LIMITES;
      this.demarrerArticulaire(qCible, duree);
      return STATUT.OK;
    }

    const depart = cinematiqueDirecte(this.q).pose;
    if (!ligneAtteignable(depart, pose, this.q[0])) return STATUT.HORS_ATTEINTE;
    const distance = Math.hypot(pose.x - depart.x, pose.y - depart.y, pose.z - depart.z);
    tMin = Math.max(tMin, (1.875 * distance) / this.params.vMaxCartesienne);
    const duree = dureeMs ? dureeMs / 1000 : tMin;
    if (duree < tMin - 1e-3) return STATUT.HORS_LIMITES;
    this.trajet = { type: 'cartesien', depart, arrivee: { ...pose }, T: Math.max(duree, 0.01), t: 0, echelle: 1 };
    this.etat = ETAT.MOUVEMENT;
    return STATUT.OK;
  }

  cmdJog({ repere, axe, vitesse }) {
    const axeValide = (repere === 0 && axe >= 1 && axe <= 5) || (repere === 1 && axe <= 4);
    if (!axeValide) return STATUT.HORS_LIMITES;
    const lineaire = repere === 1 && axe <= 2;
    const vMax = lineaire ? this.params.vMaxCartesienne : this.params.vMaxArticulaire;
    if (Math.abs(vitesse) > vMax) return STATUT.HORS_LIMITES;
    if (this.etat !== ETAT.MAINTIEN && this.etat !== ETAT.MANUEL) return STATUT.REFUSE_ETAT;

    const cible = lineaire ? vitesse : vitesse / 10; // mm/s ou °/s
    const memeAxe = this.jog && this.jog.repere === repere && this.jog.axe === axe;
    this.jog = {
      repere,
      axe,
      cible,
      courante: memeAxe ? this.jog.courante : 0,
      rampe: Math.max(Math.abs(cible), memeAxe ? this.jog.rampe * RAMPE_JOG_S : 1) / RAMPE_JOG_S,
      dernierMs: this.horlogeMs,
    };
    this.etat = ETAT.MANUEL;
    this.source = 2;
    return STATUT.OK;
  }

  cmdSysteme(code) {
    switch (code) {
      case COMMANDE.ACQUITTER:
        if (this.etat !== ETAT.DEFAUT) return STATUT.OK;
        if (this.arretUrgence) return STATUT.REFUSE_ETAT; // la cause n'a pas disparu (ES-07)
        this.defauts = 0;
        this.etat = ETAT.MAINTIEN;
        return STATUT.OK;
      case COMMANDE.SAUVEGARDER:
        return STATUT.OK;
      case COMMANDE.STOP:
        this.lecture = null;
        if (this.etat === ETAT.MOUVEMENT || this.etat === ETAT.MANUEL) this.etat = ETAT.ARRET_CONTROLE;
        return STATUT.OK;
      case COMMANDE.HOME:
        if (this.etat !== ETAT.MAINTIEN) return STATUT.REFUSE_ETAT;
        this.demarrerArticulaire(POSITION_REPOS, dureeMinimale(this.q, POSITION_REPOS, this.params));
        return STATUT.OK;
      default:
        return STATUT.HORS_LIMITES;
    }
  }

  cmdSequence(action, numero) {
    if (numero > 3) return STATUT.HORS_LIMITES;
    const sequence = this.sequences[numero];
    switch (action) {
      case ACTION_SEQUENCE.VIDER:
        this.sequences[numero] = [];
        return STATUT.OK;
      case ACTION_SEQUENCE.AJOUTER:
        if (sequence.length >= MAX_POINTS_SEQUENCE) return STATUT.HORS_LIMITES;
        sequence.push({ q: [...this.q], pince: this.pinceCible });
        return STATUT.OK;
      case ACTION_SEQUENCE.REJOUER:
      case ACTION_SEQUENCE.BOUCLER:
        if (this.etat !== ETAT.MAINTIEN) return STATUT.REFUSE_ETAT;
        if (sequence.length === 0) return STATUT.HORS_LIMITES;
        this.lecture = { numero, index: 0, boucle: action === ACTION_SEQUENCE.BOUCLER };
        this.allerAuPoint();
        return STATUT.OK;
      case ACTION_SEQUENCE.SAUVEGARDER:
        return STATUT.OK;
      default:
        return STATUT.HORS_LIMITES;
    }
  }

  cmdParams(p) {
    for (const [cle, [min, max]] of Object.entries(BORNES_PARAMS)) {
      if (p[cle] < min || p[cle] > max) return STATUT.HORS_LIMITES;
    }
    this.params = p;
    return STATUT.OK;
  }

  demarrerArticulaire(arrivee, duree) {
    this.trajet = { type: 'articulaire', depart: [...this.q], arrivee: [...arrivee], T: Math.max(duree, 0.01), t: 0, echelle: 1 };
    this.etat = ETAT.MOUVEMENT;
  }

  allerAuPoint() {
    const point = this.sequences[this.lecture.numero][this.lecture.index];
    this.demarrerArticulaire(point.q, Math.max(dureeMinimale(this.q, point.q, this.params), 0.3));
    this.pinceCible = point.pince;
  }

  // --- Cycle de 10 ms -------------------------------------------------------

  pas() {
    const dt = PERIODE_MS / 1000;
    this.horlogeMs += PERIODE_MS;

    if (this.trajet) this.avancerTrajet(dt);
    if (this.jog) this.avancerJog(dt);

    if (this.coupleActif) {
      const pasMax = 100 * dt; // la pince parcourt sa course en 1 s
      this.pince += Math.max(-pasMax, Math.min(pasMax, this.pinceCible - this.pince));
    }

    if (this.horlogeMs % 50 === 0) this.envoyerTelemetrieArticulaire();
    if (this.horlogeMs % 200 === 0) this.envoyerTelemetriePose();
  }

  avancerTrajet(dt) {
    const tr = this.trajet;
    if (this.etat === ETAT.ARRET_CONTROLE) tr.echelle = Math.max(0, tr.echelle - dt / DUREE_ARRET_S);
    tr.t = Math.min(tr.T, tr.t + dt * tr.echelle);
    const s = profilQuintique(tr.t / tr.T);

    if (tr.type === 'articulaire') {
      this.q = tr.depart.map((d, i) => d + (tr.arrivee[i] - d) * s);
    } else {
      const q = cinematiqueInverse(interpolerPose(tr.depart, tr.arrivee, s), this.q[0]);
      if (q) this.q = q;
      else tr.t = tr.T; // ne devrait pas arriver : le trajet a été vérifié au départ
    }

    const fini = tr.t >= tr.T;
    if (!fini && tr.echelle > 0) return;

    this.trajet = null;
    if (fini && this.etat === ETAT.MOUVEMENT && this.lecture) {
      this.lecture.index += 1;
      const longueur = this.sequences[this.lecture.numero].length;
      if (this.lecture.index >= longueur) {
        if (this.lecture.boucle) this.lecture.index = 0;
        else this.lecture = null;
      }
      if (this.lecture) {
        this.allerAuPoint();
        return;
      }
    }
    this.lecture = null;
    this.etat = ETAT.MAINTIEN;
  }

  avancerJog(dt) {
    const j = this.jog;
    const arret = this.horlogeMs - j.dernierMs > HOMME_MORT_MS || this.etat === ETAT.ARRET_CONTROLE;
    const cible = arret ? 0 : j.cible;
    const pasV = j.rampe * dt;
    j.courante += Math.max(-pasV, Math.min(pasV, cible - j.courante));

    if (j.repere === 0) {
      const i = j.axe - 1;
      const { min, max } = BUTEES[i];
      let angle = this.q[i] + j.courante * dt;
      if (angle > max || angle < min) {
        angle = Math.min(max, Math.max(min, angle));
        j.courante = 0;
      }
      this.q[i] = angle;
    } else {
      const pose = cinematiqueDirecte(this.q).pose;
      pose[CLES_POSE[j.axe]] += j.courante * dt;
      const q = cinematiqueInverse(pose, this.q[0]);
      if (q) this.q = q;
      else j.courante = 0; // bord de l'espace atteignable : on s'arrête
    }

    if (arret && j.courante === 0) {
      this.jog = null;
      this.etat = ETAT.MAINTIEN;
    }
  }

  // --- Télémétrie ------------------------------------------------------------

  notifier(nom, octets) {
    this.surNotification?.(nom, P.vue(octets));
  }

  envoyerTelemetrieArticulaire() {
    this.notifier('telemArticulaire', P.encoderTelemetrieArticulaire({
      horodatage: this.horlogeMs,
      angles: this.q,
      pince: this.pince,
      etat: this.etat,
      defauts: this.defauts,
      dernierStatut: this.dernierStatut,
      pointCourant: this.lecture ? this.lecture.index : 255,
      source: this.source,
    }));
  }

  envoyerTelemetriePose() {
    const { pose } = cinematiqueDirecte(this.q);
    const enMouvement = this.etat === ETAT.MOUVEMENT || this.etat === ETAT.MANUEL;
    const cibleTemperature = enMouvement ? 45 : this.coupleActif ? 36 : 31;
    this.temperature += (cibleTemperature - this.temperature) * 0.01;
    // L'épaule porte tout le bras : sa charge suit le cosinus de son angle.
    const charge = this.coupleActif ? Math.abs(Math.cos(this.q[1] * Math.PI / 180)) * 45 + (enMouvement ? 10 : 0) : 0;
    const bruit = () => Math.random() * 20 - 10;
    this.notifier('telemPose', P.encoderTelemetriePose({
      horodatage: this.horlogeMs,
      ...pose,
      tensionMv: this.arretUrgence ? 0 : 7400 + bruit(),
      courantMa: this.arretUrgence ? 0 : this.coupleActif ? (enMouvement ? 900 : 350) + bruit() * 5 : 40,
      temperatureMax: this.temperature,
      chargeMax: charge,
      servoChargeMax: 2,
      servosOk: this.arretUrgence ? 0 : 0x3f,
    }));
  }
}
