// Vue 3D du bras : modèle, caméra, trajectoire parcourue et poignée de visée.
// Le volume est dessiné par rendu.js ; la trace, les repères et la poignée sont
// tracés par-dessus, sur un second canvas en 2D.
//
// Glisser : tourner. Clic droit ou Maj : déplacer. Molette : zoomer.

import { cinematiqueDirecte } from './cinematique.js';
import { DIMENSIONS } from './config.js';
import { Rendu, boite, cylindre, repere, sous, plus, fois, scalaire, vectoriel, unitaire } from './rendu.js';

const borner = (v, min, max) => Math.min(max, Math.max(min, v));
const hexa = (h) => [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16) / 255);

const PALETTES = {
  clair: {
    fond: hexa('#d5dadb'), sol: hexa('#eceff0'), trait: hexa('#98a3a5'), ombre: [0.07, 0.11, 0.13, 0.34],
    fantome: [...hexa('#1766c2'), 0.34], ambiance: 0.56, encre: '#182022', doux: '#5c6464', cible: '#1766c2', halo: '#f8f9f9',
    axes: { x: '#c22f26', y: '#23763a', z: '#2a5bc8' },
  },
  sombre: {
    fond: hexa('#15191b'), sol: hexa('#2b3235'), trait: hexa('#69767a'), ombre: [0, 0, 0, 0.6],
    fantome: [...hexa('#6cb0ff'), 0.36], ambiance: 0.46, encre: '#eef2f2', doux: '#9aa3a3', cible: '#7cb8ff', halo: '#15191b',
    axes: { x: '#ff7b70', y: '#5cc977', z: '#82a9ff' },
  },
};

const ORANGE = hexa('#f0641e');
const ORANGE_FONCE = hexa('#c94c10');
const NOIR = hexa('#2a2d2f');
const METAL = hexa('#a9aeb0');
const AXES = [
  { cle: 'x', dir: [1, 0, 0] },
  { cle: 'y', dir: [0, 1, 0] },
  { cle: 'z', dir: [0, 0, 1] },
];
const LONGUEUR_POIGNEE = 85; // mm

export const VUES = {
  libre: { azimut: -0.95, elevation: 0.36 },
  face: { azimut: 0, elevation: 0.06 },
  cote: { azimut: -Math.PI / 2, elevation: 0.06 },
  dessus: { azimut: -Math.PI / 2, elevation: 1.5 },
};

export class Vue3D {
  /** surViser(position [x, y, z]) est appelé quand l'utilisateur déplace la poignée. */
  constructor(canvas, calque, surViser) {
    this.canvas = canvas;
    this.calque = calque;
    this.ctx = calque.getContext('2d');
    this.surViser = surViser;
    this.rendu = new Rendu(canvas);
    this.palette = PALETTES.clair;
    this.cam = { ...VUES.libre, distance: 860, centre: [115, 0, 140] };
    this.but = null;
    this.trace = [];
    this.geste = null;
    this.survol = null;
    this.poignee = null;
    this.fabriquer();
    this.brancherSouris();
    const observateur = new ResizeObserver(() => this.redimensionner());
    observateur.observe(canvas);
    observateur.observe(canvas.parentElement);
    this.redimensionner();
  }

  theme(sombre) {
    this.palette = sombre ? PALETTES.sombre : PALETTES.clair;
  }

  vue(nom) {
    this.but = { ...VUES[nom] };
  }

  effacerTrace() {
    this.trace = [];
  }

  // --- Modèle ---------------------------------------------------------------

  fabriquer() {
    const m = (donnees) => this.rendu.maillage(donnees);
    const { h0, L1, L2, L3 } = DIMENSIONS;
    this.formes = {
      embase: m(boite([128, 104, 14], 5)),
      corps: m(boite([76, 66, h0 - 46], 8)),
      tourelle: m(cylindre(36, 14, 3)),
      epaule: m(boite([62, 52, 40], 9)),
      servo: m(cylindre(18, 58, 2.5)),
      bouchon: m(cylindre(10, 63, 2)),
      bras: m(boite([L1 - 22, 34, 30], 9)),
      avantBras: m(boite([L2 - 22, 28, 26], 8)),
      nervure: m(boite([L2 - 60, 31, 8], 3)),
      poignet: m(boite([58, 34, 34], 8)),
      collier: m(cylindre(19, 16, 3)),
      paume: m(boite([22, 30, 78], 6)),
      doigt: m(boite([L3 - 88, 20, 9], 3.5)),
      patin: m(boite([34, 16, 4], 1.5)),
    };
  }

  /** Pièces du bras pour des angles et une ouverture de pince donnés. */
  pieces(q, pince, avecSocle = true) {
    const f = this.formes;
    const { points } = cinematiqueDirecte(q);
    const a = (q[0] * Math.PI) / 180;
    const cote = [-Math.sin(a), Math.cos(a), 0]; // axe commun de l'épaule, du coude et du poignet
    const avant = [Math.cos(a), Math.sin(a), 0];
    const haut = [0, 0, 1];
    const liste = [];
    const poser = (maillage, x, y, z, o, couleur) => liste.push({ maillage, m: repere(x, y, z, o), couleur });
    const entre = (p, r, t) => plus(p, fois(sous(r, p), t));
    const X = [1, 0, 0];
    const Y = [0, 1, 0];

    if (avecSocle) { // il ne bouge pas : inutile dans l'aperçu
      poser(f.embase, X, Y, haut, [-8, 0, 7], NOIR);
      poser(f.corps, X, Y, haut, [0, 0, 14 + (DIMENSIONS.h0 - 46) / 2], ORANGE);
      poser(f.tourelle, avant, cote, haut, [0, 0, DIMENSIONS.h0 - 26], METAL);
    }
    poser(f.epaule, avant, cote, haut, plus(fois(avant, DIMENSIONS.r0 - 12), [0, 0, DIMENSIONS.h0 - 2]), ORANGE);

    const segment = (p, r, forme, couleur) => {
      const x = unitaire(sous(r, p));
      poser(forme, x, cote, vectoriel(x, cote), entre(p, r, 0.5), couleur);
      return x;
    };
    segment(points.epaule, points.coude, f.bras, ORANGE);
    segment(points.coude, points.poignet, f.avantBras, ORANGE);
    segment(points.coude, points.poignet, f.nervure, ORANGE_FONCE);

    // Axe des servos : le long de « cote ».
    for (const p of [points.epaule, points.coude, points.poignet]) {
      poser(f.servo, avant, fois(haut, -1), cote, p, NOIR);
      poser(f.bouchon, avant, fois(haut, -1), cote, p, METAL);
    }

    const x = unitaire(sous(points.outil, points.poignet));
    const normal = vectoriel(x, cote);
    const r = (q[4] * Math.PI) / 180;
    const ouvre = plus(fois(normal, Math.cos(r)), fois(cote, Math.sin(r)));
    const plat = vectoriel(ouvre, x);
    const le = (d) => plus(points.poignet, fois(x, d));
    poser(f.poignet, x, cote, normal, le(34), ORANGE);
    poser(f.collier, plat, ouvre, x, le(66), METAL);
    poser(f.paume, x, plat, ouvre, le(80), NOIR);
    const ecart = 6 + 0.27 * borner(pince, 0, 100);
    for (const sens of [1, -1]) {
      const o = fois(ouvre, sens * ecart);
      poser(f.doigt, x, plat, ouvre, plus(le(DIMENSIONS.L3 - (DIMENSIONS.L3 - 88) / 2 + 8), o), ORANGE);
      poser(f.patin, x, plat, ouvre, plus(le(DIMENSIONS.L3 - 10), fois(ouvre, sens * (ecart - 5))), NOIR);
    }
    return liste;
  }

  // --- Caméra ---------------------------------------------------------------

  /** Le canvas passe sous les panneaux : le bras est centré dans la zone libre, l'élément parent. */
  redimensionner() {
    const r = this.canvas.getBoundingClientRect();
    const z = this.canvas.parentElement.getBoundingClientRect();
    this.zone = { x: z.left - r.left + z.width / 2, y: z.top - r.top + z.height / 2, largeur: Math.max(1, z.width), hauteur: Math.max(1, z.height) };
    this.dpr = window.devicePixelRatio || 1;
    this.largeur = Math.max(1, r.width);
    this.hauteur = Math.max(1, r.height);
    for (const c of [this.canvas, this.calque]) {
      c.width = Math.round(this.largeur * this.dpr);
      c.height = Math.round(this.hauteur * this.dpr);
    }
  }

  camera() {
    const c = this.cam;
    if (this.but) {
      let ecart = (this.but.azimut - c.azimut) % (2 * Math.PI);
      if (ecart > Math.PI) ecart -= 2 * Math.PI;
      if (ecart < -Math.PI) ecart += 2 * Math.PI;
      const de = this.but.elevation - c.elevation;
      c.azimut += ecart * 0.2;
      c.elevation += de * 0.2;
      if (Math.abs(ecart) + Math.abs(de) < 0.002) this.but = null;
    }
    const ce = Math.cos(c.elevation);
    const pos = plus(c.centre, fois([ce * Math.cos(c.azimut), ce * Math.sin(c.azimut), Math.sin(c.elevation)], c.distance));
    const avant = unitaire(sous(c.centre, pos));
    const droite = [-Math.sin(c.azimut), Math.cos(c.azimut), 0];
    const haut = vectoriel(droite, avant);
    return {
      pos, avant, droite, haut, largeur: this.largeur, hauteur: this.hauteur, cx: this.zone.x, cy: this.zone.y,
      focale: 1.55 * Math.min(this.zone.largeur * 0.8, this.zone.hauteur),
    };
  }

  projeter(p, cam) {
    const v = sous(p, cam.pos);
    const profondeur = scalaire(v, cam.avant);
    if (profondeur < 1) return null;
    const s = cam.focale / profondeur;
    return { x: cam.cx + scalaire(v, cam.droite) * s, y: cam.cy - scalaire(v, cam.haut) * s, s };
  }

  // --- Souris ---------------------------------------------------------------

  /** Partie de la poignée sous la souris : 'x', 'y', 'z', 'centre' ou null. */
  toucher(mx, my) {
    if (!this.poignee) return null;
    const { centre, bouts } = this.poignee;
    if (Math.hypot(mx - centre.x, my - centre.y) < 13) return 'centre';
    let meilleur = null;
    let dMin = 11;
    for (const { cle, p } of bouts) {
      const [dx, dy] = [p.x - centre.x, p.y - centre.y];
      const l2 = dx * dx + dy * dy;
      if (l2 < 150) continue; // axe vu de bout : impossible à tirer
      const t = borner(((mx - centre.x) * dx + (my - centre.y) * dy) / l2, 0, 1.12);
      const d = Math.hypot(mx - centre.x - t * dx, my - centre.y - t * dy);
      if (d < dMin) { dMin = d; meilleur = cle; }
    }
    return meilleur;
  }

  brancherSouris() {
    const c = this.calque;
    const position = (e) => {
      const r = c.getBoundingClientRect();
      return [e.clientX - r.left, e.clientY - r.top];
    };
    c.addEventListener('contextmenu', (e) => e.preventDefault());
    c.addEventListener('pointerdown', (e) => {
      const [x, y] = position(e);
      const prise = e.button === 0 ? this.toucher(x, y) : null;
      this.but = null;
      this.geste = {
        x, y, prise, deplacer: e.button !== 0 || e.shiftKey,
        depart: prise ? [...this.poignee.position] : null, x0: x, y0: y, poignee: this.poignee,
      };
      c.setPointerCapture(e.pointerId);
    });
    c.addEventListener('pointermove', (e) => {
      const [x, y] = position(e);
      const g = this.geste;
      if (!g) {
        this.survol = this.toucher(x, y);
        c.style.cursor = this.survol ? 'move' : 'grab';
        return;
      }
      if (g.prise) this.tirer(g, x, y);
      else if (g.deplacer) {
        const cam = this.camera();
        const k = this.cam.distance / cam.focale;
        this.cam.centre = plus(this.cam.centre, plus(fois(cam.droite, (g.x - x) * k), fois(cam.haut, (y - g.y) * k)));
      } else {
        this.cam.azimut -= (x - g.x) * 0.007;
        this.cam.elevation = borner(this.cam.elevation + (y - g.y) * 0.007, 0.03, 1.5);
      }
      g.x = x;
      g.y = y;
    });
    const fin = () => { this.geste = null; };
    c.addEventListener('pointerup', fin);
    c.addEventListener('pointercancel', fin);
    c.addEventListener('lostpointercapture', fin);
    c.addEventListener('wheel', (e) => {
      e.preventDefault();
      this.cam.distance = borner(this.cam.distance * Math.exp(e.deltaY * 0.001), 350, 2600);
    }, { passive: false });
  }

  tirer(g, x, y) {
    const [dx, dy] = [x - g.x0, y - g.y0];
    const { centre, bouts, cam } = g.poignee;
    let delta;
    if (g.prise === 'centre') {
      delta = plus(fois(cam.droite, dx / centre.s), fois(cam.haut, -dy / centre.s));
    } else {
      const bout = bouts.find((b) => b.cle === g.prise);
      const [ax, ay] = [bout.p.x - centre.x, bout.p.y - centre.y];
      delta = fois(bout.dir, ((dx * ax + dy * ay) / (ax * ax + ay * ay)) * LONGUEUR_POIGNEE);
    }
    this.surViser(plus(g.depart, delta));
  }

  // --- Image ----------------------------------------------------------------

  /**
   * q : angles mesurés. fantome : angles visés ou null. viser : position [x, y, z] de la poignée,
   * ou null. atteignable : couleur de la poignée. suivre : mémoriser la trace.
   */
  dessiner({ q, pince = 0, fantome = null, fantomePince = 0, viser = null, atteignable = true, suivre = false }) {
    const cam = this.camera();
    this.rendu.dessiner(cam, this.palette, this.pieces(q, pince), fantome ? this.pieces(fantome, fantomePince, false) : []);

    const { ctx } = this;
    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    ctx.clearRect(0, 0, this.largeur, this.hauteur);
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    if (suivre) this.memoriser(cinematiqueDirecte(q).points.outil);
    this.dessinerTrace(cam);
    this.poignee = null;
    if (viser) this.dessinerPoignee(cam, viser, atteignable);
  }

  memoriser(point) {
    const dernier = this.trace.at(-1);
    if (dernier && Math.hypot(...sous(point, dernier)) <= 2) return;
    this.trace.push(point);
    if (this.trace.length > 600) this.trace.shift();
  }

  dessinerTrace(cam) {
    const { ctx } = this;
    ctx.strokeStyle = this.palette.encre;
    ctx.lineWidth = 2;
    let avant = null;
    this.trace.forEach((point, i) => {
      const p = this.projeter(point, cam);
      if (p && avant) {
        ctx.globalAlpha = 0.08 + (0.5 * i) / this.trace.length; // la trace ancienne s'efface
        ctx.beginPath();
        ctx.moveTo(avant.x, avant.y);
        ctx.lineTo(p.x, p.y);
        ctx.stroke();
      }
      avant = p;
    });
    ctx.globalAlpha = 1;
  }

  ecrire(texte, p, couleur, taille = 12) {
    const { ctx } = this;
    ctx.font = `600 ${taille}px Bahnschrift, "Segoe UI", sans-serif`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.strokeStyle = this.palette.halo;
    ctx.lineWidth = 3;
    ctx.strokeText(texte, p.x, p.y);
    ctx.fillStyle = couleur;
    ctx.fillText(texte, p.x, p.y);
  }

  dessinerPoignee(cam, position, atteignable) {
    const centre = this.projeter(position, cam);
    if (!centre) return;
    const { ctx } = this;
    const bouts = AXES.map((a) => ({ ...a, couleur: this.palette.axes[a.cle], p: this.projeter(plus(position, fois(a.dir, LONGUEUR_POIGNEE)), cam) })).filter((b) => b.p);
    this.poignee = { position, centre, bouts, cam };
    const active = this.geste?.prise ?? this.survol;

    const pied = this.projeter([position[0], position[1], 0], cam);
    if (pied) {
      ctx.setLineDash([3, 5]);
      ctx.strokeStyle = this.palette.doux;
      ctx.lineWidth = 1.2;
      ctx.beginPath();
      ctx.moveTo(centre.x, centre.y);
      ctx.lineTo(pied.x, pied.y);
      ctx.stroke();
      ctx.setLineDash([]);
    }
    for (const b of bouts) {
      const [dx, dy] = [b.p.x - centre.x, b.p.y - centre.y];
      const l = Math.hypot(dx, dy);
      if (l < 12) continue;
      const [ux, uy] = [dx / l, dy / l];
      for (const [couleur, epaisseur] of [[this.palette.halo, 7], [b.couleur, active === b.cle ? 5 : 3]]) {
        ctx.strokeStyle = couleur;
        ctx.fillStyle = couleur;
        ctx.lineWidth = epaisseur;
        ctx.beginPath();
        ctx.moveTo(centre.x + ux * 12, centre.y + uy * 12);
        ctx.lineTo(b.p.x - ux * 6, b.p.y - uy * 6);
        ctx.stroke();
      }
      ctx.beginPath();
      ctx.moveTo(b.p.x + ux * 7, b.p.y + uy * 7);
      ctx.lineTo(b.p.x - ux * 8 - uy * 7, b.p.y - uy * 8 + ux * 7);
      ctx.lineTo(b.p.x - ux * 8 + uy * 7, b.p.y - uy * 8 - ux * 7);
      ctx.fill();
      this.ecrire(b.cle, { x: b.p.x + ux * 20, y: b.p.y + uy * 20 }, b.couleur, 14);
    }
    ctx.beginPath();
    ctx.arc(centre.x, centre.y, active === 'centre' ? 11 : 9, 0, 2 * Math.PI);
    ctx.fillStyle = this.palette.halo;
    ctx.fill();
    ctx.lineWidth = 3.5;
    ctx.strokeStyle = atteignable ? this.palette.cible : '#d3261c';
    ctx.stroke();
  }
}
