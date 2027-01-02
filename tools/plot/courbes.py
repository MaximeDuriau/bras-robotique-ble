"""Trace les courbes d'un enregistrement de l'interface (bouton « Record »).

    courbes.cmd                     double-clic : le dernier enregistrement de Téléchargements
    courbes.cmd fichier.csv         un fichier précis, ou glissé sur courbes.cmd

Crée deux images à côté du CSV : <nom>_angles.png et <nom>_readings.png.

Le bras n'envoie pas sa consigne. La courbe « prévue » est recalculée ici, avec le profil du
firmware (doc 08 § 4.1). L'instant du départ n'est connu qu'à 50 ms près : il est ajusté au mieux,
ce qui peut cacher un retard du bras plus court que cela.
"""
import csv
import datetime
import math
import pathlib
import sys

ARTICULATIONS = ("base", "shoulder", "elbow", "wrist_flex", "wrist_roll")
NOMS = ("Base", "Shoulder", "Elbow", "Wrist flex", "Wrist roll")
DELAI_ORDRE = 2.0  # s : au-delà, le mouvement ne vient pas de cet ordre
COURSE_MIN = 5.0  # degrés : en dessous, l'arrondi à 0,1° fausse l'avancement


class ErreurFichier(Exception):
    pass


def lire(chemin):
    """Rend (source, date, lignes). Chaque ligne est un dictionnaire ; une case vide vaut None."""
    try:
        with open(chemin, encoding="utf-8-sig", newline="") as f:
            lignes = list(csv.reader(f, delimiter=";"))
    except (OSError, UnicodeDecodeError) as e:
        raise ErreurFichier(f"Cannot read the file: {e}") from e
    if lignes and lignes[0][:1] == ["# Bras robotique"]:
        raise ErreurFichier("This recording comes from the old French version. Please record again.")
    if len(lignes) < 3 or lignes[0][:1] != ["# Robot arm"]:
        raise ErreurFichier("This is not a recording from the interface, or it is empty.")
    _, source, date = (lignes[0] + ["", ""])[:3]
    colonnes = lignes[1]
    textes = ("state", "command", "path")
    points = []
    try:
        for valeurs in lignes[2:]:
            p = dict(zip(colonnes, valeurs, strict=True))
            points.append({
                c: (v or None) if c in textes else (float(v.replace(",", ".")) if v else None) for c, v in p.items()
            })
        for p in points:
            if p["time_s"] is None or p["state"] is None or None in angles(p):
                raise ValueError("empty cell")
    except (ValueError, KeyError) as e:
        raise ErreurFichier(f"Damaged content, around line {min(len(points) + 3, len(lignes))}: {e}") from e
    return source, date, points


def angles(p):
    return [p[f"{a}_deg"] for a in ARTICULATIONS]


def profil(tau):
    t = min(max(tau, 0.0), 1.0)
    return t * t * t * (10 - 15 * t + 6 * t * t)


def prevu(depart, arrivee, duree, t):
    s = profil(t / duree)
    return [d + (a - d) * s for d, a in zip(depart, arrivee)]


def mouvements(points):
    """Découpe les passages dans l'état « Moving », et y rattache l'ordre qui les a lancés."""
    resultat = []
    ordre = None
    i = 0
    while i < len(points):
        p = points[i]
        if p["path"]:
            ordre = p
        if p["state"] != "Moving" or i == 0:
            i += 1
            continue
        fin = i
        while fin + 1 < len(points) and points[fin + 1]["state"] == "Moving":
            fin += 1
        m = {"debut": i, "fin": fin, "ordre": None, "t0": points[i - 1]["time_s"]}
        if ordre and p["time_s"] - ordre["time_s"] <= DELAI_ORDRE and ordre["duration_ms"] and points[i - 1]["state"] != "Moving":
            m["ordre"] = ordre
            m["depart"] = angles(points[i - 1])
            m["arrivee"] = [ordre[f"target_{a}_deg"] for a in ARTICULATIONS]
            m["duree"] = ordre["duration_ms"] / 1000
            if ordre["path"] == "joint":
                _caler(points, m)
        ordre = None  # un ordre ne lance qu'un mouvement
        resultat.append(m)
        i = fin + 1
    return resultat


def _caler(points, m):
    """Cherche l'instant de départ, entre la dernière mesure à l'arrêt et la première en mouvement."""
    pts = points[m["debut"] : m["fin"] + 1]
    a, b = points[m["debut"] - 1]["time_s"], pts[0]["time_s"]

    def erreur(t0):
        return sum(
            (v - w) ** 2
            for p in pts
            for v, w in zip(angles(p), prevu(m["depart"], m["arrivee"], m["duree"], p["time_s"] - t0))
        )

    n = max(1, round((b - a) * 1000))
    m["t0"] = min((a + (b - a) * k / n for k in range(n + 1)), key=erreur)


def bilan(points, m):
    """Chiffres d'un mouvement. Les écarts sont en degrés, ou en mm pour la ligne droite."""
    pts = points[m["debut"] : m["fin"] + 1]
    b = {"debut_s": m["t0"], "duree_s": pts[-1]["time_s"] - m["t0"]}
    suite = points[m["fin"] + 1 :]
    b["fin"] = suite[0]["state"] if suite else None
    o = m["ordre"]
    if not o:
        return b
    b["ordre"], b["prevue_s"] = o["command"], m["duree"]
    if o["path"] == "joint":
        b["ecart_max"] = max(
            abs(v - w)
            for p in pts
            for v, w in zip(angles(p), prevu(m["depart"], m["arrivee"], m["duree"], p["time_s"] - m["t0"]))
        )
        courses = [(i, x - d) for i, (d, x) in enumerate(zip(m["depart"], m["arrivee"])) if abs(x - d) >= COURSE_MIN]
        if len(courses) >= 2:
            # Au même instant, toutes les articulations doivent avoir fait la même part de leur course (EF-03).
            b["desynchro"] = max(
                max(parts) - min(parts)
                for p in pts
                for parts in [[(angles(p)[i] - m["depart"][i]) / c for i, c in courses]]
            ) * 100
    elif None not in (o["target_x_mm"], o["target_y_mm"], o["target_z_mm"]):
        avant = points[m["debut"] - 1]
        d = [avant[c] for c in ("x_mm", "y_mm", "z_mm")]
        v = [o[f"target_{c}"] - x for c, x in zip(("x_mm", "y_mm", "z_mm"), d)]
        longueur = math.hypot(*v)
        if longueur > 1:
            b["ecart_ligne"] = max(
                math.dist(q, [x + y * min(1, max(0, sum((w - z) * u for w, z, u in zip(q, d, v)) / longueur**2)) for x, y in zip(d, v)])
                for p in pts
                for q in [[p["x_mm"], p["y_mm"], p["z_mm"]]]
            )
    if b["fin"] == "Holding":
        b["erreur_arrivee"] = max(abs(v - w) for v, w in zip(angles(suite[0]), m["arrivee"]))
    return b


def resume(points, liste):
    textes = []
    for k, m in enumerate(liste, 1):
        b = bilan(points, m)
        textes.append(f"Move {k}, at {b['debut_s']:.1f} s: {b.get('ordre') or 'unknown command (program, console…)'}")
        duree = f"  Duration                  {b['duree_s']:.2f} s"
        textes.append(duree + (f" for {b['prevue_s']:.2f} s planned" if "prevue_s" in b else ""))
        for cle, nom, unite in (
            ("ecart_max", "Max error to planned path", "°"),
            ("desynchro", "Max joint desync         ", "% of travel"),
            ("ecart_ligne", "Max error to the line    ", " mm"),
            ("erreur_arrivee", "Error at the end         ", "°"),
        ):
            if cle in b:
                textes.append(f"  {nom} {b[cle]:.1f}{unite}")
        if b["fin"] not in ("Holding", None):
            textes.append(f"  Interrupted: {b['fin']}")
    return textes or ["No movement in this recording."]


# --- Dessin ------------------------------------------------------------------------------

ENCRE, DOUX, GRILLE, BANDE, MESURE, ROUGE = "#191919", "#666666", "#e4e4e4", "#f3f3f3", "#257de0", "#dc3c3d"


def _preparer(titre, source, date, lignes, colonnes, hauteur):
    import matplotlib

    matplotlib.use("Agg")
    from matplotlib import pyplot

    pyplot.rcParams.update({
        "font.family": ["Segoe UI", "DejaVu Sans"], "font.size": 10, "text.color": ENCRE, "axes.edgecolor": GRILLE,
        "axes.labelcolor": DOUX, "xtick.color": DOUX, "ytick.color": DOUX, "axes.titlesize": 11, "axes.titleweight": "bold",
        "axes.spines.top": False, "axes.spines.right": False, "axes.grid": True, "grid.color": GRILLE, "grid.linewidth": 0.8,
        "axes.axisbelow": True, "xtick.major.size": 0, "ytick.major.size": 0, "lines.solid_capstyle": "round",
    })
    figure, axes = pyplot.subplots(lignes, colonnes, sharex=True, figsize=(12.5, hauteur), layout="constrained")
    figure.get_layout_engine().set(rect=(0, 0, 1, 1 - 0.95 / hauteur), h_pad=0.1, w_pad=0.1)
    figure.text(0.012, 1 - 0.18 / hauteur, titre, fontsize=16, weight="bold", va="top")
    try:
        jour = f"{datetime.datetime.fromisoformat(date.replace('Z', '+00:00')).astimezone():%d %b %Y, %H:%M}"
    except ValueError:
        jour = ""
    figure.text(0.012, 1 - 0.52 / hauteur, "  ·  ".join(x for x in (source.capitalize(), jour) if x), color=DOUX, va="top")
    return figure, list(axes.flat)


def _habiller(axe, titre, unite, points, liste, valeurs, portee):
    """Zones de mouvement, défauts, et une échelle jamais assez serrée pour grossir du bruit."""
    for m in liste:
        axe.axvspan(m["t0"], points[m["fin"]]["time_s"], color=BANDE, lw=0, zorder=0)
    for avant, p in zip(points, points[1:]):
        if p["state"] == "Fault" and avant["state"] != "Fault":
            axe.axvline(p["time_s"], color=ROUGE, lw=1.5, zorder=3)
            axe.annotate(" Fault", (p["time_s"], 1), xycoords=("data", "axes fraction"), va="top", fontsize=9)
    bas, haut = min(valeurs), max(valeurs)
    marge = max((haut - bas) * 0.08, (portee - (haut - bas)) / 2)
    axe.set_ylim(bas - marge, haut + marge)
    axe.set_xlim(points[0]["time_s"], max(points[-1]["time_s"], points[0]["time_s"] + 1))
    axe.set_title(f"{titre} ({unite})", loc="left")


def dessiner_angles(source, date, points, liste, chemin):
    figure, axes = _preparer("Arm angles", source, date, 3, 2, 8.4)
    t = [p["time_s"] for p in points]
    legende = {}
    for i, axe in enumerate(axes):
        cle = f"{ARTICULATIONS[i]}_deg" if i < 5 else "gripper_pct"
        mesures = [p[cle] for p in points]
        valeurs = list(mesures)
        (legende["Measured by the arm"],) = axe.plot(t, mesures, color=MESURE, lw=2, zorder=2)
        for m in liste:
            if i == 5 or not m["ordre"]:
                continue
            if m["ordre"]["path"] == "joint":
                n = 200
                x = [m["t0"] + m["duree"] * k / n for k in range(n + 1)]
                y = [prevu(m["depart"], m["arrivee"], m["duree"], v - m["t0"])[i] for v in x]
                (legende["Planned, recomputed on the PC"],) = axe.plot(x, y, color=ENCRE, lw=1.3, ls=(0, (5, 4)), zorder=2.5)
            else:
                y = [m["arrivee"][i]]
                (legende["Requested end point (straight line)"],) = axe.plot(
                    [m["t0"] + m["duree"]], y, "o", color=ENCRE, mfc="white", ms=8, mew=1.5, zorder=2.5)
            valeurs += y
        nom = NOMS[i] if i < 5 else "Gripper opening"
        _habiller(axe, nom, "°" if i < 5 else "%", points, liste, valeurs, 10)
    for axe in axes[-2:]:
        axe.set_xlabel("Time (s)")
    if liste:
        from matplotlib.patches import Patch

        legende["Arm moving"] = Patch(color=BANDE, ec=GRILLE)
    figure.legend(legende.values(), legende.keys(), loc="upper right", ncols=len(legende), frameon=False)
    figure.savefig(chemin, dpi=130)


def dessiner_mesures(source, date, points, liste, chemin):
    """Rend False s'il n'y a pas assez de mesures pour une courbe."""
    electriques = [p for p in points if p["voltage_V"] is not None]
    if len(electriques) < 2:
        return False
    figure, axes = _preparer("Servo readings", source, date, 2, 2, 6)
    t = [p["time_s"] for p in electriques]
    for axe, (cle, nom, unite, portee) in zip(axes, (
        ("voltage_V", "Voltage", "V", 1), ("current_A", "Current", "A", 0.5),
        ("temperature_C", "Highest temperature", "°C", 10), ("load_pct", "Highest load", "%", 20),
    )):
        valeurs = [p[cle] for p in electriques]
        axe.plot(t, valeurs, color=MESURE, lw=2, zorder=2)
        _habiller(axe, nom, unite, points, liste, valeurs, portee)
    for axe in axes[-2:]:
        axe.set_xlabel("Time (s)")
    if liste:
        from matplotlib.patches import Patch

        figure.legend([Patch(color=BANDE, ec=GRILLE)], ["Arm moving"], loc="upper right", frameon=False)
    figure.savefig(chemin, dpi=130)
    return True


def dernier_enregistrement(dossier=None):
    dossier = dossier or pathlib.Path.home() / "Downloads"
    fichiers = sorted(dossier.glob("arm_*.csv"), key=lambda f: f.stat().st_mtime)
    if not fichiers:
        raise ErreurFichier(f"No recording (arm_….csv) in {dossier}. Drag the file onto courbes.cmd.")
    return fichiers[-1]


def main(arguments):
    for flux in (sys.stdout, sys.stderr):
        flux.reconfigure(errors="replace")
    ouvrir = "--ouvrir" in arguments
    fichiers = [a for a in arguments if a != "--ouvrir"]
    try:
        chemin = pathlib.Path(fichiers[0]) if fichiers else dernier_enregistrement()
        source, date, points = lire(chemin)
        liste = mouvements(points)
        print(f"{chemin.name}: {len(points)} samples, {points[-1]['time_s']:.1f} s\n")
        print("\n".join(resume(points, liste)))
        images = [chemin.with_name(f"{chemin.stem}_angles.png"), chemin.with_name(f"{chemin.stem}_readings.png")]
        dessiner_angles(source, date, points, liste, images[0])
        if not dessiner_mesures(source, date, points, liste, images[1]):
            images.pop()
    except ErreurFichier as e:
        print(f"ERROR: {e}")
        return 1
    except OSError as e:
        print(f"ERROR: cannot write the image ({e}).")
        return 1
    except ImportError:
        print("\nThe images need matplotlib. In a terminal: py -m pip install matplotlib")
        return 1
    print("\nImages:")
    for image in images:
        print(f"  {image}")
        if ouvrir:
            import os

            os.startfile(image)  # Windows seulement, comme courbes.cmd
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
