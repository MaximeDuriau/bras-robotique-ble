"""Tests des courbes : py -m unittest discover -s tools/plot"""
import io
import pathlib
import sys
import tempfile
import unittest
from contextlib import redirect_stdout

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import courbes as c  # noqa: E402

COLONNES = (
    ["t_s", "etat"] + [f"{a}_deg" for a in c.ARTICULATIONS] + ["pince_pct", "defauts", "point", "x_mm", "y_mm", "z_mm"]
    + ["tension_V", "courant_A", "temperature_C", "charge_pct", "ordre", "trajet"]
    + [f"arrivee_{a}_deg" for a in c.ARTICULATIONS] + ["arrivee_x_mm", "arrivee_y_mm", "arrivee_z_mm", "duree_ms"]
)
DEPART = [0, 70, -130, 60, 0]
ARRIVEE = [40, 30, -70, 20, 0]


def enregistrement(duree=2.0, retard=0.0, decalage=0.02, retard_base=0.0, etat_final="Maintien", trajet="articulaire",
                   ecart_y=0.0, ordre=True, coupe=None):
    """Repos, un mouvement, repos ; une mesure toutes les 50 ms. Départ entre deux mesures, à 1 s + decalage."""
    points = []
    depart = 1 + decalage
    fin = depart + (coupe or duree)
    for k in range(81):
        t = k * 0.05
        p = dict.fromkeys(COLONNES)
        bouge = depart <= t < fin
        instant = min(t, fin) - depart - retard
        q = c.prevu(DEPART, ARRIVEE, duree, instant)
        q[0] = c.prevu(DEPART, ARRIVEE, duree, instant - retard_base)[0]
        p.update(t_s=t, etat="Mouvement" if bouge else "Maintien" if t < 1.5 else etat_final, pince_pct=0.0, defauts=0.0)
        p.update({f"{a}_deg": round(v, 1) for a, v in zip(c.ARTICULATIONS, q)})
        s = c.profil(instant / duree)
        p.update(x_mm=200 + 100 * s, y_mm=(ecart_y if 0.4 < s < 0.6 else 0.0), z_mm=100.0)
        if k % 4 == 0:
            p.update(tension_V=7.4, courant_A=0.5, temperature_C=30.0, charge_pct=10.0)
        points.append(p)
    if ordre:
        points[20].update({f"arrivee_{a}_deg": float(v) for a, v in zip(c.ARTICULATIONS, ARRIVEE)})
        points[20].update(ordre="Aller", trajet=trajet, duree_ms=duree * 1000, arrivee_x_mm=300.0, arrivee_y_mm=0.0,
                          arrivee_z_mm=100.0)
    return points


def ecrire(points, dossier, nom="bras_essai.csv"):
    def case(v):
        return "" if v is None else str(v).replace(".", ",")

    chemin = pathlib.Path(dossier, nom)
    lignes = ["# Bras robotique;essai;2027-01-02T10:00:00.000Z", ";".join(COLONNES)]
    lignes += [";".join(case(p[k]) for k in COLONNES) for p in points]
    chemin.write_text("\ufeff" + "\r\n".join(lignes) + "\r\n", encoding="utf-8", newline="")
    return chemin


def seul(points):
    (m,) = c.mouvements(points)
    return m, c.bilan(points, m)


class Calculs(unittest.TestCase):
    def test_profil(self):
        self.assertEqual([0, 0, 0.5, 1, 1], [c.profil(x) for x in (-1, 0, 0.5, 1, 2)])
        self.assertAlmostEqual(0.103515625, c.profil(0.25))

    def test_bras_parfait(self):
        for decalage in (0.001, 0.02, 0.05):
            m, b = seul(enregistrement(decalage=decalage))
            self.assertAlmostEqual(1 + decalage, m["t0"], delta=0.004)
            self.assertLess(b["ecart_max"], 0.15)
            self.assertLess(b["desynchro"], 0.6)
            self.assertEqual(0, b["erreur_arrivee"])
            self.assertAlmostEqual(2, b["duree_s"], delta=0.06)
            self.assertEqual((2.0, "Maintien"), (b["prevue_s"], b["fin"]))

    def test_retard_vu(self):
        """150 ms de retard : 50 au plus peuvent être cachés par l'ajustement du départ."""
        _, b = seul(enregistrement(retard=0.15))
        self.assertGreater(b["ecart_max"], 1.875 * 60 / 2 * 0.1 * 0.9)

    def test_base_en_retard(self):
        _, b = seul(enregistrement(retard_base=0.1))
        self.assertAlmostEqual(1.875 * 0.1 / 2 * 100, b["desynchro"], delta=1)

    def test_arret_avant_la_fin(self):
        for etat in ("Arrêt contrôlé", "Défaut"):
            points = enregistrement(etat_final=etat, coupe=1.0)
            m, b = seul(points)
            self.assertEqual(etat, b["fin"])
            self.assertNotIn("erreur_arrivee", b)
            self.assertLess(b["ecart_max"], 0.15)
            self.assertIn(f"  Interrompu : {etat}", c.resume(points, [m]))

    def test_erreur_d_arrivee(self):
        _, b = seul(enregistrement(coupe=1.0))
        self.assertAlmostEqual(30, b["erreur_arrivee"], delta=0.1)

    def test_ligne_droite(self):
        _, b = seul(enregistrement(trajet="ligne", ecart_y=3.0))
        self.assertAlmostEqual(3, b["ecart_ligne"])
        self.assertNotIn("ecart_max", b)
        self.assertEqual(0, seul(enregistrement(trajet="ligne"))[1]["ecart_ligne"])

    def test_mouvement_sans_ordre(self):
        points = enregistrement(ordre=False)
        m, b = seul(points)
        self.assertIsNone(m["ordre"])
        self.assertIn("ordre inconnu", c.resume(points, [m])[0])

    def test_ordre_trop_ancien(self):
        points = enregistrement()
        for p in points:
            p["t_s"] += 5
        points[20]["t_s"] = 1.0
        self.assertIsNone(seul(points)[0]["ordre"])

    def test_un_ordre_ne_sert_qu_une_fois(self):
        """Deux mouvements courts, à moins de 2 s de l'unique ordre."""
        suite = enregistrement(duree=0.4, ordre=False)[15:]
        for p in suite:
            p["t_s"] += 1
        a, b = c.mouvements(enregistrement(duree=0.4)[:35] + suite)
        self.assertIsNotNone(a["ordre"])
        self.assertIsNone(b["ordre"])

    def test_enregistrement_commence_en_mouvement(self):
        points = enregistrement()[20:]
        points[1].update({k: points[0][k] for k in COLONNES if k.startswith(("ordre", "trajet", "arrivee", "duree"))})
        del points[0]
        liste = c.mouvements(points)
        self.assertTrue(all(m["ordre"] is None for m in liste))
        c.resume(points, liste)

    def test_sans_mouvement(self):
        points = enregistrement()[:15]
        self.assertEqual([], c.mouvements(points))
        self.assertIn("Aucun mouvement", c.resume(points, [])[0])


class Fichiers(unittest.TestCase):
    def setUp(self):
        dossier = tempfile.TemporaryDirectory()
        self.addCleanup(dossier.cleanup)
        self.dossier = pathlib.Path(dossier.name)

    def lancer(self, chemin):
        sortie = io.TextIOWrapper(io.BytesIO(), encoding="utf-8")
        with redirect_stdout(sortie):
            code = c.main([str(chemin)])
        sortie.seek(0)
        return code, sortie.read()

    def test_relecture(self):
        points = enregistrement()
        source, date, lus = c.lire(ecrire(points, self.dossier))
        self.assertEqual(("essai", "2027-01-02T10:00:00.000Z"), (source, date))
        self.assertEqual(points, lus)

    def test_mauvais_fichiers(self):
        bon = ecrire(enregistrement(), self.dossier).read_text(encoding="utf-8")
        for contenu in ("", "a;b\n1;2\n", bon[:200], bon[:-30], bon.replace("0,5;", "abc;"), bon.replace("base_deg", "x", 1)):
            chemin = self.dossier / "faux.csv"
            chemin.write_text(contenu, encoding="utf-8", newline="")
            code, texte = self.lancer(chemin)
            self.assertEqual(1, code)
            self.assertIn("ERREUR", texte)
        self.assertEqual(1, self.lancer(self.dossier / "absent.csv")[0])

    def test_dernier_enregistrement(self):
        import os

        with self.assertRaises(c.ErreurFichier):
            c.dernier_enregistrement(self.dossier)
        for i, nom in enumerate(("bras_b.csv", "bras_c.csv", "bras_a.csv", "autre.csv")):
            chemin = ecrire(enregistrement(), self.dossier, nom)
            os.utime(chemin, (1000 + i, 1000 + i))
        self.assertEqual("bras_a.csv", c.dernier_enregistrement(self.dossier).name)

    def test_images(self):
        try:
            import matplotlib  # noqa: F401
        except ImportError:
            self.skipTest("matplotlib absent")
        for i, points in enumerate((enregistrement(), enregistrement(trajet="ligne"), enregistrement(etat_final="Défaut", coupe=1.0),
                                    enregistrement()[:3])):
            chemin = ecrire(points, self.dossier, f"bras_{i}.csv")
            code, texte = self.lancer(chemin)
            self.assertEqual(0, code, texte)
            images = sorted(f.name for f in self.dossier.glob(f"bras_{i}_*.png"))
            self.assertEqual([f"bras_{i}_angles.png"] + ([f"bras_{i}_mesures.png"] if i < 3 else []), images)


if __name__ == "__main__":
    unittest.main()
