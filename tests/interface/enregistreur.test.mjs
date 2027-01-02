// Enregistrement des mesures par l'interface : node --test tests/interface/enregistreur.test.mjs
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';

// La page sert des modules en .js ; lu ainsi, le fichier en est un pour toutes les versions de node.
const code = readFileSync(new URL('../../tools/web-dashboard/enregistreur.js', import.meta.url), 'utf8');
const { Enregistreur, COLONNES } = await import(`data:text/javascript,${encodeURIComponent(code)}`);

const ETATS = ['Initialisation', 'Relâché', 'Maintien', 'Mouvement'];
const POSE = { x: 297.004, y: -0.5, z: 108.69 };
const TRAJET = { type: 'articulaire', angles: [1, 2, 3, 4, 5], pose: { x: 10, y: 20, z: 30 }, dureeMs: 1234.6 };
const telemetrie = (horodatage, plus = {}) => ({
  horodatage, angles: [-0.1, 70, -130, 60, 0], pince: 12.5, etat: 2, defauts: 0, pointCourant: 255, ...plus,
});
const nouveau = () => new Enregistreur('simulation', ETATS, new Date(2027, 0, 2, 9, 5, 7));

/** Relit le CSV : une ligne = un objet. */
function relire(e) {
  const [titre, colonnes, ...lignes] = e.csv().replace('\ufeff', '').trimEnd().split('\r\n').map((l) => l.split(';'));
  assert.deepEqual(colonnes, COLONNES);
  for (const l of lignes) assert.equal(l.length, COLONNES.length);
  return { titre, lignes: lignes.map((l) => Object.fromEntries(l.map((v, i) => [COLONNES[i], v]))) };
}

test('une ligne par mesure, à la virgule décimale', () => {
  const e = nouveau();
  e.articulaire(telemetrie(1000), POSE);
  e.articulaire(telemetrie(1050, { etat: 3, pointCourant: 0 }), POSE);
  const { titre, lignes: [a, b] } = relire(e);
  assert.deepEqual(titre.slice(0, 2), ['# Bras robotique', 'simulation']);
  assert.equal(a.t_s, '0,000');
  assert.equal(b.t_s, '0,050');
  assert.equal(a.base_deg, '-0,1');
  assert.equal(a.rotation_deg, '0,0');
  assert.equal(a.pince_pct, '12,5');
  assert.equal(a.x_mm, '297,00');
  assert.deepEqual([a.etat, a.point, b.etat, b.point], ['Maintien', '', 'Mouvement', '1']);
  assert.equal(e.csv()[0], '\ufeff');
  assert.equal(e.nomFichier, 'bras_2027-01-02_09h05m07.csv');
});

test("l'horodatage 16 bits repasse par zéro", () => {
  const e = nouveau();
  e.articulaire(telemetrie(65500), POSE);
  assert.equal(e.articulaire(telemetrie(14), POSE), null);
  assert.equal(relire(e).lignes[1].t_s, '0,050');
});

test('un trou trop long arrête, sans ajouter la mesure', () => {
  for (const [suivant, arret] of [[11000, false], [11001, true], [999, true]]) {
    const e = nouveau();
    e.articulaire(telemetrie(1000), POSE);
    assert.equal(e.articulaire(telemetrie(suivant), POSE) !== null, arret, `vers ${suivant}`);
    assert.equal(e.lignes.length, arret ? 1 : 2);
  }
});

test('arrêt à 10 minutes', () => {
  const e = nouveau();
  let n = 0;
  while (e.articulaire(telemetrie((n * 5000) & 0xffff), POSE) === null) n++;
  assert.equal(n * 5000, 600000);
});

test('ordres et mesures électriques : une seule fois, sur la ligne qui suit', () => {
  const e = nouveau();
  e.ordre('Aller ; "là"\n', TRAJET);
  e.ordre('Pince à 80 %');
  e.pose({ tensionMv: 7412, courantMa: 350, temperatureMax: 31, chargeMax: 0 });
  e.articulaire(telemetrie(0), POSE);
  e.articulaire(telemetrie(50), POSE);
  const [a, b] = relire(e).lignes;
  assert.match(a.ordre, /^Aller\s+là\s+\+ Pince à 80 %$/);
  assert.deepEqual([a.trajet, a.arrivee_base_deg, a.arrivee_rotation_deg, a.arrivee_z_mm, a.duree_ms],
    ['articulaire', '1,0', '5,0', '30,00', '1235']);
  assert.deepEqual([a.tension_V, a.courant_A, a.temperature_C, a.charge_pct], ['7,412', '0,350', '31', '0']);
  for (const c of ['ordre', 'trajet', 'arrivee_base_deg', 'duree_ms', 'tension_V', 'charge_pct']) assert.equal(b[c], '', c);
});
