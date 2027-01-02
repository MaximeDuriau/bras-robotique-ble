// Petit moteur WebGL2 : des volumes éclairés, une ombre portée et un sol quadrillé.
// Écrit pour cette page, sans dépendance. Repère du bras : z vers le haut, en mm.

const VS_VOLUME = `#version 300 es
in vec3 aPos; in vec3 aNormale;
uniform mat4 uVP, uM; uniform bool uOmbre; uniform vec3 uLumiere;
out vec3 vN, vP;
void main() {
  vec4 p = uM * vec4(aPos, 1.0);
  if (uOmbre) p.xyz -= uLumiere * (p.z / uLumiere.z) - vec3(0.0, 0.0, 0.4);
  vP = p.xyz; vN = mat3(uM) * aNormale;
  gl_Position = uVP * p;
}`;

const FS_VOLUME = `#version 300 es
precision highp float;
in vec3 vN, vP; out vec4 couleur;
uniform vec4 uCouleur; uniform vec3 uLumiere, uOeil; uniform bool uOmbre; uniform float uAmbiance;
void main() {
  if (uOmbre) { couleur = uCouleur; return; }
  vec3 n = normalize(vN), v = normalize(uOeil - vP), h = normalize(uLumiere + v);
  float cle = max(dot(n, uLumiere), 0.0);
  float ciel = 0.5 + 0.5 * n.z;
  float appoint = max(dot(n, normalize(vec3(-0.7, -0.6, 0.35))), 0.0);
  float reflet = pow(max(dot(n, h), 0.0), 70.0) * 0.3 + pow(max(dot(n, h), 0.0), 12.0) * 0.07;
  float bord = pow(1.0 - max(dot(n, v), 0.0), 3.0) * 0.2;
  float sol = mix(0.72, 1.0, smoothstep(0.0, 110.0, vP.z)); // moins de lumière près du sol
  vec3 c = uCouleur.rgb * (uAmbiance * mix(0.6, 1.0, ciel) * sol + 0.56 * cle + 0.2 * appoint) + reflet + bord * ciel;
  couleur = vec4(c, uCouleur.a);
}`;

const VS_SOL = `#version 300 es
in vec3 aPos; uniform mat4 uVP; out vec2 vP;
void main() { vP = aPos.xy; gl_Position = uVP * vec4(aPos, 1.0); }`;

const FS_SOL = `#version 300 es
precision highp float;
in vec2 vP; out vec4 couleur; uniform vec3 uFond, uSol, uTrait;
float trait(float pas, float l) {
  vec2 g = abs(fract(vP / pas - 0.5) - 0.5) * pas / fwidth(vP);
  return 1.0 - clamp(min(g.x, g.y) - l, 0.0, 1.0);
}
void main() {
  float d = length(vP);
  float grille = max(trait(50.0, 0.0) * 0.16, trait(100.0, 0.0) * 0.4) * smoothstep(128.0, 150.0, d);
  // Rapporteur autour de l'embase : un trait tous les 15°, plus long tous les 45°.
  float px = fwidth(d);
  float angle = degrees(atan(vP.y, vP.x));
  float ecart15 = abs(fract(angle / 15.0 - 0.5) - 0.5) * 15.0;
  float ecart45 = abs(fract(angle / 45.0 - 0.5) - 0.5) * 45.0;
  float cercle = 1.0 - smoothstep(0.6, 1.6, abs(d - 128.0) / px);
  float cran = (1.0 - smoothstep(0.5, 1.5, radians(ecart15) * d / px)) * step(ecart45 < 1.0 ? 112.0 : 120.0, d) * step(d, 128.0);
  vec3 c = mix(uSol, uTrait, max(grille, max(cercle, cran) * 0.8));
  couleur = vec4(mix(c, uFond, smoothstep(80.0, 820.0, d)), 1.0);
}`;

export const sous = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const plus = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
export const fois = (a, k) => [a[0] * k, a[1] * k, a[2] * k];
export const scalaire = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const vectoriel = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
export const unitaire = (a) => fois(a, 1 / (Math.hypot(...a) || 1));

/** Matrice (par colonnes) d'un repère : trois axes et une origine. */
export const repere = (x, y, z, o) => new Float32Array([...x, 0, ...y, 0, ...z, 0, ...o, 1]);

function produit(a, b) {
  const r = new Float32Array(16);
  for (let c = 0; c < 4; c++) {
    for (let l = 0; l < 4; l++) {
      for (let k = 0; k < 4; k++) r[c * 4 + l] += a[k * 4 + l] * b[c * 4 + k];
    }
  }
  return r;
}

/** Boîte aux arêtes arrondies, centrée sur l'origine. */
export function boite([sx, sy, sz], rayon, pas = 4) {
  const demi = [sx / 2, sy / 2, sz / 2];
  const points = [];
  const coords = (h) => {
    const t = [];
    for (let i = 0; i <= pas; i++) t.push(-h + (rayon * i) / pas);
    for (let i = 0; i <= pas; i++) t.push(h - rayon + (rayon * i) / pas);
    return t;
  };
  const sommet = (p) => {
    const coeur = p.map((v, i) => Math.min(demi[i] - rayon, Math.max(rayon - demi[i], v)));
    const n = unitaire(sous(p, coeur));
    return [...plus(coeur, fois(n, rayon)), ...n];
  };
  for (let axe = 0; axe < 3; axe++) {
    const [u, v] = [(axe + 1) % 3, (axe + 2) % 3];
    const [cu, cv] = [coords(demi[u]), coords(demi[v])];
    for (const sens of [-1, 1]) {
      const point = (i, j) => {
        const p = [0, 0, 0];
        p[axe] = sens * demi[axe]; p[u] = cu[i]; p[v] = cv[j];
        return sommet(p);
      };
      for (let i = 0; i < cu.length - 1; i++) {
        for (let j = 0; j < cv.length - 1; j++) {
          const [a, b, c, d] = [point(i, j), point(i + 1, j), point(i + 1, j + 1), point(i, j + 1)];
          points.push(...(sens > 0 ? [a, b, c, a, c, d] : [a, c, b, a, d, c]));
        }
      }
    }
  }
  return new Float32Array(points.flat());
}

/** Cylindre d'axe z, centré sur l'origine, avec un petit chanfrein. */
export function cylindre(rayon, longueur, chanfrein = 2, cotes = 40) {
  const h = longueur / 2;
  const profil = [[0, -h], [rayon - chanfrein, -h], [rayon, chanfrein - h], [rayon, h - chanfrein], [rayon - chanfrein, h], [0, h]];
  const points = [];
  for (let s = 0; s < profil.length - 1; s++) {
    const [[r0, z0], [r1, z1]] = [profil[s], profil[s + 1]];
    const l = Math.hypot(r1 - r0, z1 - z0);
    const [nr, nz] = [(z1 - z0) / l, (r0 - r1) / l];
    for (let k = 0; k < cotes; k++) {
      const [a0, a1] = [k, k + 1].map((i) => (i / cotes) * 2 * Math.PI);
      const p = (r, z, a) => [r * Math.cos(a), r * Math.sin(a), z, nr * Math.cos(a), nr * Math.sin(a), nz];
      points.push(p(r0, z0, a0), p(r0, z0, a1), p(r1, z1, a1), p(r0, z0, a0), p(r1, z1, a1), p(r1, z1, a0));
    }
  }
  return new Float32Array(points.flat());
}

const OMBRES = 24;

export class Rendu {
  constructor(canvas) {
    const gl = canvas.getContext('webgl2', { antialias: true, stencil: true, alpha: false });
    if (!gl) throw new Error('WebGL2 is not available on this PC');
    this.gl = gl;
    this.volume = this.programme(VS_VOLUME, FS_VOLUME);
    this.sol = this.programme(VS_SOL, FS_SOL);
    const s = 1400;
    this.quad = this.maillage(new Float32Array([
      -s, -s, 0, 0, 0, 1, s, -s, 0, 0, 0, 1, s, s, 0, 0, 0, 1,
      -s, -s, 0, 0, 0, 1, s, s, 0, 0, 0, 1, -s, s, 0, 0, 0, 1]));
    this.lumiere = unitaire([0.35, -0.5, 1.0]);
    gl.enable(gl.DEPTH_TEST);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
  }

  programme(vs, fs) {
    const { gl } = this;
    const p = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
      const s = gl.createShader(type);
      gl.shaderSource(s, source);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
      gl.attachShader(p, s);
    }
    gl.bindAttribLocation(p, 0, 'aPos');
    gl.bindAttribLocation(p, 1, 'aNormale');
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
    const u = {};
    for (let i = 0; i < gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i++) {
      const { name } = gl.getActiveUniform(p, i);
      u[name] = gl.getUniformLocation(p, name);
    }
    return { p, u };
  }

  maillage(donnees) {
    const { gl } = this;
    const vao = gl.createVertexArray();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, donnees, gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 24, 12);
    return { vao, n: donnees.length / 6 };
  }

  /** cam : { pos, avant, droite, haut, focale (px), largeur, hauteur, cx, cy (point visé, px) }. */
  matriceVP(cam) {
    const [pres, loin] = [20, 6000];
    const { droite: d, haut: h, avant: a, pos } = cam;
    const vueCam = new Float32Array([
      d[0], h[0], -a[0], 0, d[1], h[1], -a[1], 0, d[2], h[2], -a[2], 0,
      -scalaire(d, pos), -scalaire(h, pos), scalaire(a, pos), 1]);
    const proj = new Float32Array([
      (2 * cam.focale) / cam.largeur, 0, 0, 0, 0, (2 * cam.focale) / cam.hauteur, 0, 0,
      1 - (2 * cam.cx) / cam.largeur, (2 * cam.cy) / cam.hauteur - 1, (loin + pres) / (pres - loin), -1, 0, 0, (2 * loin * pres) / (pres - loin), 0]);
    return produit(proj, vueCam);
  }

  /** pieces et fantome : listes de { maillage, m, couleur }. */
  dessiner(cam, palette, pieces, fantome) {
    const { gl } = this;
    const vp = this.matriceVP(cam);
    gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
    gl.clearColor(...palette.fond, 1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);

    gl.useProgram(this.sol.p);
    gl.uniformMatrix4fv(this.sol.u.uVP, false, vp);
    gl.uniform3fv(this.sol.u.uFond, palette.fond);
    gl.uniform3fv(this.sol.u.uSol, palette.sol);
    gl.uniform3fv(this.sol.u.uTrait, palette.trait);
    gl.bindVertexArray(this.quad.vao);
    gl.drawArrays(gl.TRIANGLES, 0, this.quad.n);

    const { p, u } = this.volume;
    gl.useProgram(p);
    gl.uniformMatrix4fv(u.uVP, false, vp);
    gl.uniform3fv(u.uLumiere, this.lumiere);
    gl.uniform3fv(u.uOeil, cam.pos);
    gl.uniform1f(u.uAmbiance, palette.ambiance);

    // Ombre douce : plusieurs ombres légères, la lumière un peu décalée à chaque fois.
    // Le pochoir évite de foncer deux fois là où deux pièces se superposent.
    gl.uniform1i(u.uOmbre, 1);
    gl.enable(gl.BLEND);
    gl.enable(gl.STENCIL_TEST);
    gl.stencilFunc(gl.EQUAL, 0, 0xff);
    gl.stencilOp(gl.KEEP, gl.KEEP, gl.INCR);
    gl.depthMask(false);
    const [r, v, b, force] = palette.ombre;
    const legere = [r, v, b, 1 - (1 - force) ** (1 / OMBRES)];
    for (let i = 0; i < OMBRES; i++) {
      const [rayon, a] = [0.13 * Math.sqrt((i + 0.5) / OMBRES), i * 2.4];
      gl.uniform3fv(u.uLumiere, plus(this.lumiere, [rayon * Math.cos(a), rayon * Math.sin(a), 0]));
      gl.clear(gl.STENCIL_BUFFER_BIT);
      this.lister(pieces, () => legere);
    }
    gl.uniform3fv(u.uLumiere, this.lumiere);
    gl.disable(gl.STENCIL_TEST);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    gl.uniform1i(u.uOmbre, 0);

    this.lister(pieces, (piece) => [...piece.couleur, 1]);

    if (fantome.length) {
      // D'abord la profondeur seule, pour ne pas voir l'intérieur en transparence.
      gl.colorMask(false, false, false, false);
      this.lister(fantome, () => [0, 0, 0, 1]);
      gl.colorMask(true, true, true, true);
      gl.enable(gl.BLEND);
      gl.depthFunc(gl.LEQUAL);
      this.lister(fantome, () => palette.fantome);
      gl.depthFunc(gl.LESS);
      gl.disable(gl.BLEND);
    }
  }

  lister(pieces, couleur) {
    const { gl } = this;
    const { u } = this.volume;
    for (const piece of pieces) {
      gl.uniformMatrix4fv(u.uM, false, piece.m);
      gl.uniform4fv(u.uCouleur, couleur(piece));
      gl.bindVertexArray(piece.maillage.vao);
      gl.drawArrays(gl.TRIANGLES, 0, piece.maillage.n);
    }
  }
}
