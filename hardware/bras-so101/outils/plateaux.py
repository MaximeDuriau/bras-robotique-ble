"""Oriente les STL officiels du SO-ARM101 et compose les plateaux d'impression 3MF.

Usage : python plateaux.py            (depuis n'importe où ; demande numpy)
Le plateau visé fait 256 x 256 mm (Bambu Lab A1, P1, X1).
"""
import zipfile
from itertools import permutations
from pathlib import Path

import numpy as np

RACINE = Path(__file__).resolve().parent.parent
PLATEAU = 256
BORD = 8            # marge au bord du plateau, bordure (brim) comprise
ECART = 10          # écart minimal entre deux pièces, pour loger deux bordures
COIN = (18, 28)     # coin avant gauche interdit sur P1 et X1
PAS = 2             # maille de la grille de placement, en mm

# Face posée sur le plateau : direction du modèle qui pointe vers le bas
PLATEAUX = {
    "calibres": {
        "calibres/Gauge_0.STL": (0, 0, -1),
        "calibres/Gauge_tight_1.STL": (0, 0, -1),
    },
    "plateau-1-base-et-bras": {
        "stl/Upper_arm_SO101.stl": (0, -1, 0),
        "stl/Under_arm_SO101.stl": (0, 1, 0),
        "stl/Base_SO101.stl": (0, 0, -1),
        "stl/Base_motor_holder_SO101.stl": (0, -1, 0),
        "stl/Motor_holder_SO101_Base.stl": (1, 0, 0),
    },
    "plateau-2-poignet-et-pince": {
        "stl/Wrist_Roll_Follower_SO101.stl": (-1, 0, 0),
        "stl/Rotation_Pitch_SO101.stl": (-1, 0, 0),
        "stl/Wrist_Roll_Pitch_SO101.stl": (-1, 0, 0),
        "stl/Moving_Jaw_SO101.stl": (-1, 0, 0),
        "stl/Motor_holder_SO101_Wrist.stl": (1, 0, 0),
        "stl/WaveShare_Mounting_Plate_SO101.stl": (0, 0, -1),
    },
}


def lire_stl(chemin):
    """Triangles (n, 3, 3) d'un STL binaire, en mm."""
    brut = chemin.read_bytes()
    n = int.from_bytes(brut[80:84], "little")
    if len(brut) != 84 + 50 * n:
        raise ValueError(f"{chemin.name} : STL binaire incomplet")
    forme = np.dtype([("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
    return np.frombuffer(brut, forme, n, 84)["v"].astype(float)


def vers_le_bas(direction):
    """Rotation (sans miroir) qui amène un axe du modèle vers -Z."""
    bas = np.array(direction, float)
    x = np.roll(np.abs(bas), 1)
    return np.array([x, np.cross(-bas, x), -bas])


def tourner(tri, quarts):
    c, s = [(1, 0), (0, 1), (-1, 0), (0, -1)][quarts]
    return tri @ np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], float).T


def a_l_origine(tri):
    return tri - tri.reshape(-1, 3).min(0)


def empreinte(tri):
    """Ombre de la pièce sur la grille du plateau."""
    pts = [tri]
    # Échantillonne chaque triangle assez finement pour ne laisser aucun trou de grille
    cote = np.linalg.norm(tri - np.roll(tri, 1, axis=1), axis=2).max(1)
    n = 1 + int(cote.max() / PAS)
    for i in range(n + 1):
        for j in range(n + 1 - i):
            a, b = i / n, j / n
            utile = tri[cote > PAS]
            pts.append((utile[:, 0] * a + utile[:, 1] * b + utile[:, 2] * (1 - a - b))[:, None])
    xy = np.concatenate([p.reshape(-1, 3) for p in pts])[:, :2]
    ij = np.floor(xy / PAS).astype(int)
    grille = np.zeros(ij.max(0) + 1, bool)
    grille[ij[:, 0], ij[:, 1]] = True
    return grille


def elargir(grille, rayon):
    r = int(np.ceil(rayon / PAS))
    sortie = np.zeros((grille.shape[0] + 2 * r, grille.shape[1] + 2 * r), bool)
    for i in range(-r, r + 1):
        for j in range(-r, r + 1):
            if i * i + j * j <= r * r:
                sortie[r + i:r + i + grille.shape[0], r + j:r + j + grille.shape[1]] |= grille
    return sortie, r


def placer(pieces):
    """Place les pièces une à une, au plus près de l'avant gauche ; None si ça ne tient pas."""
    taille = PLATEAU // PAS
    occupe = np.zeros((taille, taille), bool)
    occupe[:COIN[0] // PAS + 2, :COIN[1] // PAS + 2] = True
    m = BORD // PAS
    poses = []
    for variantes in pieces:
        mieux = None
        for tri, ombre, (large, r) in variantes:
            a, b = ombre.shape
            for x in range(m, taille - m - a + 1):
                for y in range(m, taille - m - b + 1):
                    if mieux and max(x + a, y + b) >= mieux[0]:
                        continue
                    if not (occupe[x:x + a, y:y + b] & ombre).any():
                        mieux = (max(x + a, y + b), x, y, tri, large, r)
        if mieux is None:
            return None
        _, x, y, tri, large, r = mieux
        for i, j in np.argwhere(large):
            i, j = i + x - r, j + y - r
            if 0 <= i < taille and 0 <= j < taille:
                occupe[i, j] = True
        poses.append(tri + [x * PAS, y * PAS, 0])
    return poses


def composer(contenu):
    pieces = []
    for nom, bas in contenu.items():
        tri = lire_stl(RACINE / nom) @ vers_le_bas(bas).T
        variantes = []
        for q in range(4):
            t = a_l_origine(tourner(tri, q))
            ombre = empreinte(t)
            variantes.append((t, ombre, elargir(ombre, ECART)))
        pieces.append((nom, variantes))
    for ordre in permutations(pieces):
        poses = placer([v for _, v in ordre])
        if poses:
            pts = np.concatenate([p.reshape(-1, 3) for p in poses])
            centre = (PLATEAU / 2 - (pts.min(0) + pts.max(0)) / 2) * [1, 1, 0]
            # Recentrer seulement vers l'arrière droit : le coin interdit reste libre
            return [(Path(n).stem, p + np.maximum(centre, 0)) for (n, _), p in zip(ordre, poses)]
    raise RuntimeError("Les pièces ne tiennent pas sur le plateau")


def ecrire_3mf(chemin, poses):
    objets, items = [], []
    for i, (nom, tri) in enumerate(poses, 1):
        sommets, idx = np.unique(np.round(tri.reshape(-1, 3), 4), axis=0, return_inverse=True)
        faces = idx.reshape(-1, 3)
        faces = faces[(faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 0] != faces[:, 2])]
        v = "".join(f'<vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}"/>' for x, y, z in sommets)
        t = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in faces)
        objets.append(f'<object id="{i}" type="model" name="{nom}"><mesh><vertices>{v}</vertices>'
                      f"<triangles>{t}</triangles></mesh></object>")
        items.append(f'<item objectid="{i}"/>')
    modele = ('<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="fr" '
              'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"><resources>'
              + "".join(objets) + "</resources><build>" + "".join(items) + "</build></model>")
    types = ('<?xml version="1.0" encoding="UTF-8"?>\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/'
             'content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.'
             'relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.'
             '3dmanufacturing-3dmodel+xml"/></Types>')
    liens = ('<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/'
             '2006/relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/'
             '3dmanufacturing/2013/01/3dmodel"/></Relationships>')
    with zipfile.ZipFile(chemin, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", types)
        z.writestr("_rels/.rels", liens)
        z.writestr("3D/3dmodel.model", modele)


if __name__ == "__main__":
    sortie = RACINE / "plateaux"
    sortie.mkdir(exist_ok=True)
    for nom, contenu in PLATEAUX.items():
        poses = composer(contenu)
        ecrire_3mf(sortie / f"{nom}.3mf", poses)
        pts = np.concatenate([p.reshape(-1, 3) for _, p in poses])
        print(nom, "de", pts.min(0).round(1), "à", pts.max(0).round(1))
