"""Ce que l'outil sait faire à un servo. Aucun affichage ni clavier ici : voir servo_setup.py."""
from bus import (
    ID_MAX, R_BUTEES, R_COUPLE, R_DELAI, R_ID, R_MODE, R_POSITION, R_VERROU, R_VERSION, VITESSES,
    Abimee, ErreurServo, Muet, deux, mot,
)

PAS_MAX = 4095
TENSION_MIN, TENSION_MAX = 60, 80  # 0,1 V. Servos 6 à 7,4 V : 12 V les détruit.
TEMPERATURE_MAX = 55  # °C
ANGLE_MAX = 30  # degrés, pour l'essai de mouvement
VITESSE = 200  # pas/s, environ 18 °/s
ACCELERATION = 10  # × 100 pas/s²
LIMITE_COUPLE = 300  # 30 %
TOLERANCE = 20  # pas, environ 2°

ERREURS = ("tension", "capteur d'angle", "température", "courant", "bit 4", "surcharge", "bit 6", "bit 7")


def degres(pas):
    return pas * 360 / 4096


def nom_erreurs(octet):
    return ", ".join(nom for i, nom in enumerate(ERREURS) if octet & (1 << i)) or "aucune"


def chercher(bus, numeros=range(ID_MAX + 1), suivi=lambda n: None):
    """Rend (numéros qui répondent, numéros dont la réponse est abîmée)."""
    trouves, abimes = [], []
    for n in numeros:
        suivi(n)
        try:
            bus.ping(n)
            trouves.append(n)
        except Muet:
            pass
        except Abimee:
            try:
                bus.ping(n, essais=3)
                trouves.append(n)
            except ErreurServo:
                abimes.append(n)
    return trouves, abimes


def chercher_vitesse(bus):
    """Aucun servo à 1 Mbit/s : essaie les autres vitesses. Rend (vitesse, numéros) ou None."""
    try:
        for bauds in VITESSES[1:]:
            bus.port.regler_vitesse(bauds)
            trouves, _ = chercher(bus, range(7))
            if trouves:
                return bauds, trouves
        return None
    finally:
        bus.port.regler_vitesse(VITESSES[0])


def etat(bus, n):
    erreur = bus.ping(n, essais=3)
    v = bus.lire(n, R_VERSION, 5)
    eeprom = bus.lire(n, R_ID, 8)  # 5 à 12
    d = bus.lire(n, R_POSITION, 15)
    return {
        "numero": n,
        "version": f"{v[0]}.{v[1]}",
        "modele": mot(v, 3),
        "vitesse_bus": eeprom[1],
        "delai": eeprom[2],
        "butees": (mot(eeprom, R_BUTEES - R_ID), mot(eeprom, R_BUTEES - R_ID + 2)),
        "mode": bus.lire(n, R_MODE, 1)[0],
        "couple": bus.lire(n, R_COUPLE, 1)[0],
        "position": mot(d),
        "charge": mot(d, 4),
        "tension": d[6],
        "temperature": d[7],
        "courant": mot(d, 13),
        "erreur": erreur,
    }


def verifier_seul(bus, n):
    """Deux servos de même numéro parlent ensemble : leurs positions diffèrent, la réponse est abîmée.
    Ne voit rien s'ils sont exactement dans la même position : l'outil pose aussi la question."""
    try:
        for _ in range(10):
            bus.lire(n, R_POSITION, 8, essais=1)
    except ErreurServo as e:
        raise ErreurServo(
            f"Le servo {n} répond mal. Deux servos ont peut-être le même numéro : "
            f"n'en laisse qu'un seul branché. Sinon, vérifie les câbles. ({e})"
        ) from e


def donner_numero(bus, ancien, nouveau):
    """Écrit le numéro et le délai de réponse 0 en mémoire permanente, puis relit tout."""
    if not 1 <= nouveau <= ID_MAX:
        raise ErreurServo("Le numéro doit être entre 1 et 253.")
    verifier_seul(bus, ancien)
    if nouveau != ancien:
        try:
            bus.ping(nouveau)
        except Muet:
            pass
        else:
            raise ErreurServo(f"Un servo {nouveau} est déjà branché.")
    bus.ecrire(ancien, R_COUPLE, [0])
    actuel = ancien
    try:
        bus.ecrire(ancien, R_VERROU, [0])
        bus.ecrire(ancien, R_DELAI, [0])
        bus.port.dormir(0.02)
        if nouveau != ancien:
            bus.ecrire_numero(ancien, nouveau)
            bus.port.dormir(0.02)
            try:
                bus.ping(nouveau, essais=3)
                actuel = nouveau
            except ErreurServo:
                pass  # « actuel » reste l'ancien : dit plus bas
    finally:
        bus.ecrire(actuel, R_VERROU, [1])
    numero, _, delai = bus.lire(actuel, R_ID, 3)
    if actuel != nouveau or numero != nouveau:
        raise ErreurServo(f"Le servo a gardé le numéro {ancien}.")
    if delai != 0 or bus.lire(actuel, R_VERROU, 1)[0] != 1:
        raise ErreurServo(f"Le servo {nouveau} a son numéro, mais pas tous ses réglages. Recommence.")


def couper(bus, n):
    """Coupe le couple et vérifie. À appeler même après une panne. Un Ctrl+C ici ne doit pas laisser le couple."""
    for _ in range(5):
        try:
            bus.ecrire(n, R_COUPLE, [0])
            if bus.lire(n, R_COUPLE, 1)[0] == 0:
                return
        except (ErreurServo, KeyboardInterrupt):
            pass
    raise ErreurServo(f"Le servo {n} n'a pas confirmé l'arrêt du couple : COUPE SON ALIMENTATION.")


def _verifier_mesures(erreur, d):
    if erreur:
        raise ErreurServo(f"Le servo signale une erreur : {nom_erreurs(erreur)}.")
    if not TENSION_MIN <= d[6] <= TENSION_MAX:
        raise ErreurServo(f"Tension de {d[6] / 10:.1f} V : il faut entre 6 et 8 V (règle l'alimentation à 7,4 V).")
    if d[7] > TEMPERATURE_MAX:
        raise ErreurServo(f"Servo trop chaud : {d[7]} °C.")


def _mesurer(bus, n):
    erreur, d = bus.echanger(n, 0x02, bytes([R_POSITION, 8]), 8)
    _verifier_mesures(erreur, d)
    return mot(d)


def _aller(bus, n, cible, suivi):
    depart = _mesurer(bus, n)
    bus.ecrire(n, R_COUPLE + 2, deux(cible))
    limite = bus.port.temps() + 2 * abs(cible - depart) / VITESSE + 1.5
    while True:
        bus.port.dormir(0.05)
        position = _mesurer(bus, n)
        suivi(position)
        if abs(position - cible) <= TOLERANCE:
            return position
        if bus.port.temps() > limite:
            raise ErreurServo(
                f"Le servo n'arrive pas : position {position}, attendue {cible}. Est-il bloqué ?"
            )


def bouger(bus, n, angle, suivi=lambda p: None):
    """Aller-retour lent et à couple réduit depuis la position mesurée. Couple coupé à la fin, quoi qu'il arrive."""
    if angle == 0 or abs(angle) > ANGLE_MAX:
        raise ErreurServo(f"L'angle doit être entre -{ANGLE_MAX} et {ANGLE_MAX}°, et pas 0.")
    verifier_seul(bus, n)
    if bus.lire(n, R_MODE, 1)[0] != 0:
        raise ErreurServo("Le servo n'est pas en mode position (registre 33 différent de 0).")
    depart = _mesurer(bus, n)
    cible = depart + round(angle * 4096 / 360)
    butees = bus.lire(n, R_BUTEES, 4)
    mini, maxi = mot(butees), min(mot(butees, 2), PAS_MAX)
    if not (mini <= depart <= maxi and mini <= cible <= maxi):
        raise ErreurServo(f"Mouvement de {depart} à {cible} hors de la course ({mini} à {maxi}). Essaie l'autre sens.")
    avant = bus.lire(n, R_COUPLE, 10)
    try:
        # Une seule trame : le couple ne s'allume que sur la position mesurée, déjà lent et limité.
        bus.ecrire(n, R_COUPLE, bytes([1, ACCELERATION]) + deux(depart) + deux(0) + deux(VITESSE) + deux(LIMITE_COUPLE))
        aller = _aller(bus, n, cible, suivi)
        retour = _aller(bus, n, depart, suivi)
    finally:
        couper(bus, n)
    bus.ecrire(n, R_COUPLE + 1, avant[1:2])
    bus.ecrire(n, R_COUPLE + 6, avant[6:10])
    return depart, cible, aller, retour
