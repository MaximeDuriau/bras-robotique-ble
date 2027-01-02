"""Prépare les servos STS3215 depuis le PC, par la carte d'adaptation en USB.

    servo-setup.cmd              double-clic : menu
    servo-setup.cmd --faux       le même menu, avec un faux servo (aucun matériel)
    servo-setup.cmd --port COM7  choisit le port
"""
import argparse
import datetime
import pathlib
import sys

import actions
from bus import ID_MAX, Bus, ErreurServo, PortSerie

JOURNAL = pathlib.Path(__file__).resolve().parent / "trames.log"
CONNUS = {0x0483: "carte ST (Nucleo)", 0x1366: "J-Link (FPB-RA4E2)", 0x2341: "Arduino"}
MENU = """
  1  Chercher les servos
  2  Donner un numéro à un servo (un seul branché)
  3  Afficher l'état d'un servo
  4  Petit mouvement d'essai
  5  Couper le couple
  6  Quitter
"""


class Abandon(Exception):
    """L'utilisateur a renoncé."""


def demander_entier(question, mini, maxi, defaut=None):
    while True:
        texte = input(f"{question} ({mini} à {maxi}" + (f", Entrée = {defaut}" if defaut is not None else "") + ") : ")
        if not texte.strip():
            if defaut is None:
                raise Abandon
            return defaut
        try:
            valeur = int(texte)
        except ValueError:
            valeur = None
        if valeur is not None and mini <= valeur <= maxi:
            return valeur
        print("  Ce nombre ne convient pas.")


def confirmer(question):
    if input(f"{question} (o/n) : ").strip().lower() not in ("o", "oui"):
        raise Abandon


def choisir_port():
    from serial.tools import list_ports

    ports = [p for p in list_ports.comports() if p.vid is not None]
    candidats = [p for p in ports if p.vid not in CONNUS]
    for p in ports:
        if p.vid in CONNUS:
            print(f"  {p.device} : {CONNUS[p.vid]}, ignoré")
    if not candidats:
        raise ErreurServo(
            "Aucune carte d'adaptation trouvée. Branche-la en USB. "
            "Si elle est déjà branchée, regarde son port COM dans le Gestionnaire de périphériques."
        )
    for i, p in enumerate(candidats, 1):
        print(f"  {i}  {p.description}")
    if len(candidats) == 1:
        confirmer("Est-ce la carte d'adaptation des servos ?")
        return candidats[0].device
    return candidats[demander_entier("Lequel est la carte d'adaptation ?", 1, len(candidats)) - 1].device


def faire_chercher(bus):
    def suivi(n):
        if n % 10 == 0:
            print(f"\r  Recherche… {n}/{ID_MAX}", end="", flush=True)

    trouves, abimes = actions.chercher(bus, suivi=suivi)
    print("\r" + " " * 30 + "\r", end="")
    for n in trouves:
        print(f"  Servo {n} : répond")
    for n in abimes:
        print(f"  Servo {n} : réponse abîmée. Deux servos avec ce numéro, ou un mauvais contact.")
    if trouves or abimes:
        return trouves, abimes
    print("  Aucun servo à 1 Mbit/s. J'essaie les autres vitesses…")
    autre = actions.chercher_vitesse(bus)
    if autre:
        print(f"  Servo {autre[1]} trouvé à {autre[0]} bit/s : il n'est pas réglé comme un servo neuf.")
        print("  Cet outil ne change pas la vitesse : utilise le logiciel Feetech pour le remettre à 1 Mbit/s.")
    else:
        print("  Aucun servo. Vérifie, dans l'ordre : l'alimentation à 7,4 V, le câble du servo,")
        print("  puis le réglage USB de la carte d'adaptation.")
    return [], []


def choisir_servo(bus):
    trouves, _ = faire_chercher(bus)
    if not trouves:
        raise Abandon
    if len(trouves) == 1:
        return trouves[0]
    n = demander_entier("Quel servo ?", min(trouves), max(trouves))
    if n not in trouves:
        raise ErreurServo(f"Le servo {n} ne répond pas.")
    return n


def faire_numero(bus):
    print("  Il faut UN SEUL servo branché : deux servos neufs ont le même numéro.")
    confirmer("  Un seul servo est branché ?")
    trouves, abimes = faire_chercher(bus)
    if not trouves and not abimes:
        return
    if len(trouves) != 1 or abimes:
        raise ErreurServo("Il faut un seul servo branché, qui répond bien.")
    ancien = trouves[0]
    print("  Bras : 1 base, 2 épaule, 3 coude, 4 poignet, 5 rotation, 6 pince. Banc d'essai : 2 et 3.")
    nouveau = demander_entier(f"Nouveau numéro du servo {ancien}", 1, 6)
    confirmer(f"Écrire le numéro {nouveau} dans le servo ?")
    actions.donner_numero(bus, ancien, nouveau)
    print(f"  C'est fait : ce servo porte le numéro {nouveau}. Note-le dessus.")
    print("  Pour vérifier qu'il l'a gardé : coupe son alimentation 5 s, rallume, puis choix 1.")


def faire_etat(bus):
    e = actions.etat(bus, choisir_servo(bus))
    modele = f"{e['modele']}" + (" (STS3215)" if e["modele"] == 777 else " (777 attendu pour un STS3215)")
    alerte = "" if actions.TENSION_MIN <= e["tension"] <= actions.TENSION_MAX else "   <-- ATTENTION : 7,4 V attendus"
    print(f"  Modèle        {modele}, programme {e['version']}")
    print(f"  Tension       {e['tension'] / 10:.1f} V{alerte}")
    print(f"  Température   {e['temperature']} °C")
    print(f"  Position      {e['position']} pas, soit {actions.degres(e['position']):.1f}°")
    print(f"  Couple        {'actif' if e['couple'] else 'coupé'}")
    print(f"  Erreur        {actions.nom_erreurs(e['erreur'])}")
    print(f"  Course        {e['butees'][0]} à {e['butees'][1]} pas")
    print(f"  Réglages      délai de réponse {e['delai']}, vitesse du bus {e['vitesse_bus']}, mode {e['mode']}")
    print(f"  Valeurs brutes  charge {e['charge']}, courant {e['courant']}")


def faire_mouvement(bus):
    n = choisir_servo(bus)
    print("  Le servo doit être seul sur la table, tenu, sans rien accroché. Ctrl+C l'arrête.")
    angle = demander_entier("Angle en degrés", -actions.ANGLE_MAX, actions.ANGLE_MAX, 10)
    confirmer(f"Le servo {n} va tourner lentement de {angle}° puis revenir. On y va ?")
    suivi = lambda p: print(f"\r  Position {p}   ", end="", flush=True)
    try:
        depart, cible, aller, retour = actions.bouger(bus, n, angle, suivi)
    finally:
        print()
    print(f"  Aller : {aller} pour {cible} demandé. Retour : {retour} pour {depart}. Couple coupé.")


def faire_couper(bus):
    n = choisir_servo(bus)
    actions.couper(bus, n)
    print(f"  Couple du servo {n} coupé.")


def menu(bus):
    choix = {"1": faire_chercher, "2": faire_numero, "3": faire_etat, "4": faire_mouvement, "5": faire_couper}
    while True:
        print(MENU)
        texte = input("Ton choix : ").strip()
        if texte == "6":
            return
        if texte not in choix:
            continue
        try:
            choix[texte](bus)
        except Abandon:
            print("  Abandonné, rien de plus n'a été fait.")
        except KeyboardInterrupt:
            print("\n  Arrêté.")
        except ErreurServo as e:
            print(f"  ERREUR : {e}")


def main():
    for flux in (sys.stdout, sys.stderr):
        flux.reconfigure(errors="replace")
    options = argparse.ArgumentParser(description="Prépare les servos STS3215.")
    options.add_argument("--port", help="port de la carte d'adaptation, par exemple COM7")
    options.add_argument("--faux", action="store_true", help="faux servo, sans matériel")
    o = options.parse_args()
    print("Préparation des servos STS3215")
    try:
        if o.faux:
            from faux_servo import FauxPort, FauxServo

            print("  FAUX SERVO : rien n'est envoyé à une vraie carte.")
            port = FauxPort([FauxServo()], reel=True)
        else:
            port = PortSerie(o.port or choisir_port())
    except ImportError:
        print("  Il manque pyserial. Dans un terminal : py -m pip install pyserial")
        return 1
    except (Abandon, KeyboardInterrupt, EOFError):
        return 0
    except (ErreurServo, OSError) as e:  # SerialException est un OSError
        print(f"  ERREUR : {e}")
        return 1
    try:
        with open(JOURNAL, "a", encoding="utf-8") as journal:
            journal.write(f"--- {datetime.datetime.now():%Y-%m-%d %H:%M:%S}{' FAUX SERVO' if o.faux else ''}\n")
            bus = Bus(port)
            bus.trace = lambda sens, octets: journal.write(
                f"{port.temps():.3f} {sens} {octets.hex(' ').upper()}\n"
            )
            bus.detecter_echo()
            menu(bus)
    except (KeyboardInterrupt, EOFError):
        pass
    except OSError as e:
        print(f"\n  ERREUR : liaison perdue avec la carte ({e}).")
        print("  Si un servo tourne ou force, COUPE SON ALIMENTATION.")
        return 1
    finally:
        port.fermer()
    return 0


if __name__ == "__main__":
    sys.exit(main())
