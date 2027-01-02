"""Tests de l'outil, sans matériel : py -m unittest discover -s tools/servo-setup"""
import io
import pathlib
import sys
import unittest
from contextlib import redirect_stdout
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import actions  # noqa: E402
import servo_setup  # noqa: E402
from bus import Abimee, Bus, ErreurServo, Muet, trame  # noqa: E402
from faux_servo import FauxPort, FauxServo  # noqa: E402

COUPLE = 40


def banc(*servos, **options):
    port = FauxPort(list(servos), **options)
    bus = Bus(port)
    bus.detecter_echo()
    return bus, port


class Trames(unittest.TestCase):
    def test_vecteurs_de_la_doc(self):
        """docs/07-bus-servos.md § 8, les mêmes que pour le code C."""
        for attendu, obtenu in (
            ("FF FF 01 02 01 FB", trame(1, 1)),
            ("FF FF 01 04 02 38 02 BE", trame(1, 2, [0x38, 2])),
            ("FF FF 01 04 03 28 01 CE", trame(1, 3, [0x28, 1])),
            ("FF FF 01 05 03 2A 00 08 C4", trame(1, 3, [0x2A, 0, 8])),
        ):
            self.assertEqual(bytes.fromhex(attendu), obtenu)

    def test_reponses_refusees(self):
        """Chaque octet faux, chaque longueur coupée : jamais de valeur inventée."""
        bonne = bytes.fromhex("FF FF 01 04 00 00 08 F2")
        port = mock.Mock()
        bus = Bus(port)

        def repondre(octets):
            reste = bytearray(octets)

            def lire(n):
                rendu = bytes(reste[:n])
                del reste[:n]
                return rendu

            port.lire = lire
            return bus.lire(1, 56, 2, essais=1)

        self.assertEqual(b"\x00\x08", repondre(bonne))
        with self.assertRaises(Muet):
            repondre(b"")
        for n in range(1, len(bonne)):
            with self.assertRaises(Abimee):
                repondre(bonne[:n])
        for i in range(len(bonne)):
            for bit in range(8):
                fausse = bytearray(bonne)
                fausse[i] ^= 1 << bit
                with self.assertRaises(Abimee, msg=fausse.hex()):
                    repondre(fausse)
        for autre in ("FF FF 02 04 00 00 08 F1", "FF FF 01 02 00 FC", "FF FF 01 05 00 00 08 00 F1", "FF FF 01 05 00 00 08 F1"):
            with self.assertRaises(Abimee):
                repondre(bytes.fromhex(autre))


class Recherche(unittest.TestCase):
    def test_trouve_tous_les_numeros(self):
        bus, _ = banc(FauxServo(0), FauxServo(2), FauxServo(253))
        self.assertEqual(([0, 2, 253], []), actions.chercher(bus))

    def test_echo(self):
        """Avec écho, un servo absent ne doit pas sembler répondre."""
        bus, _ = banc(FauxServo(2), echo=True)
        self.assertTrue(bus.echo)
        self.assertEqual(([2], []), actions.chercher(bus))
        self.assertFalse(banc(FauxServo(253))[0].echo)

    def test_reponse_abimee_une_fois(self):
        bus, port = banc(FauxServo(3))
        port.abimer = 1
        self.assertEqual(([3], []), actions.chercher(bus))

    def test_reponse_toujours_abimee(self):
        bus, port = banc(FauxServo(3))
        port.abimer = 99
        self.assertEqual(([], [3]), actions.chercher(bus))

    def test_autre_vitesse(self):
        bus, port = banc(FauxServo(1), bauds=115_200)
        self.assertEqual(([], []), actions.chercher(bus, range(7)))
        self.assertEqual((115_200, [1]), actions.chercher_vitesse(bus))
        self.assertEqual(1_000_000, port.bauds)
        bus, port = banc()
        self.assertIsNone(actions.chercher_vitesse(bus))
        self.assertEqual(1_000_000, port.bauds)


class Numero(unittest.TestCase):
    def verifier_neuf(self, servo, numero):
        self.assertEqual(1, servo.r[55], "verrou")
        servo.allumer()
        self.assertEqual(numero, servo.numero, "gardé après une coupure")
        self.assertEqual(0, servo.r[7], "délai de réponse")

    def test_numero_garde_apres_coupure(self):
        for ack_nouveau in (False, True):
            s = FauxServo(1)
            s.ack_nouveau_numero = ack_nouveau
            bus, _ = banc(s)
            actions.donner_numero(bus, 1, 2)
            self.verifier_neuf(s, 2)

    def test_meme_numero_regle_seulement_le_delai(self):
        s = FauxServo(2)
        bus, port = banc(s)
        actions.donner_numero(bus, 2, 2)
        self.verifier_neuf(s, 2)
        self.assertFalse([e for e in port.envois if e[1] == 3 and e[2][0] == 5])

    def test_deux_servos_de_meme_numero(self):
        a, b = FauxServo(1, 1000), FauxServo(1, 3000)
        bus, _ = banc(a, b)
        with self.assertRaisesRegex(ErreurServo, "même numéro"):
            actions.donner_numero(bus, 1, 2)
        self.assertEqual((1, 1), (a.numero, b.numero))

    def test_numero_deja_pris(self):
        a, b = FauxServo(1), FauxServo(2)
        bus, _ = banc(a, b)
        with self.assertRaisesRegex(ErreurServo, "déjà"):
            actions.donner_numero(bus, 1, 2)
        self.assertEqual(1, a.numero)

    def test_numero_interdit(self):
        bus, port = banc(FauxServo(1))
        for n in (-1, 0, 254, 255):
            with self.assertRaises(ErreurServo):
                actions.donner_numero(bus, 1, n)
        self.assertFalse([e for e in port.envois if e[1] == 3])

    def test_numero_refuse_par_le_servo(self):
        """L'ancien numéro répond toujours : c'est dit, et la mémoire est reverrouillée."""
        s = FauxServo(1)
        bus, _ = banc(s)
        bus.ecrire_numero = lambda a, n: None
        with self.assertRaisesRegex(ErreurServo, "gardé le numéro 1"):
            actions.donner_numero(bus, 1, 2)
        self.assertEqual(1, s.r[55])


    def test_couple_coupe_avant(self):
        s = FauxServo(1)
        s.r[COUPLE] = 1
        actions.donner_numero(banc(s)[0], 1, 2)
        self.assertFalse(s.couple)

    def test_reglages_relus(self):
        for registre, valeur in ((7, 250), (55, 0)):
            s = FauxServo(1)
            s.fige[registre] = valeur
            with self.assertRaisesRegex(ErreurServo, "pas tous ses réglages"):
                actions.donner_numero(banc(s)[0], 1, 2)


class Mouvement(unittest.TestCase):
    def test_aller_retour_lent(self):
        for depart, angle in ((2048, 10), (2048, -30), (400, 30)):
            s = FauxServo(2, depart)
            bus, port = banc(s)
            vues = []
            actions.bouger(bus, 2, angle, vues.append)
            self.assertFalse(s.couple)
            self.assertAlmostEqual(depart, s.position, delta=actions.TOLERANCE)
            loin = max(vues, key=lambda p: abs(p - depart))
            self.assertAlmostEqual(depart + angle * 4096 / 360, loin, delta=actions.TOLERANCE)
            self.assertLessEqual(s.vitesse_max, actions.VITESSE + 1e-6)
            allumage = next(p for _, i, p in port.envois if i == 3 and p[0] == COUPLE and p[1] == 1)
            self.assertEqual((depart, actions.VITESSE, actions.LIMITE_COUPLE),
                             tuple(allumage[k] | allumage[k + 1] << 8 for k in (3, 7, 9)))
            self.assertEqual(1000, s.r[48] | s.r[49] << 8, "limite de couple remise")

    def refuse(self, servo, angle, motif):
        bus, port = banc(servo)
        with self.assertRaisesRegex(ErreurServo, motif):
            actions.bouger(bus, servo.numero, angle)
        self.assertFalse([e for e in port.envois if e[1] == 3 and e[2][0] == COUPLE and e[2][1] == 1], motif)
        self.assertFalse(servo.couple)

    def test_refus_sans_allumer(self):
        for angle in (0, 31, -31):
            self.refuse(FauxServo(2), angle, "angle")
        self.refuse(FauxServo(2, 4000), 20, "course")
        self.refuse(FauxServo(2, 50), -20, "course")
        self.refuse(FauxServo(2, 65000), 10, "course")
        for tension in (50, 59, 81, 120):
            s = FauxServo(2)
            s.tension = tension
            self.refuse(s, 10, "Tension")
        self.refuse(FauxServo(2, 4200), -20, "course")
        s = FauxServo(2)
        s.temperature = 56
        self.refuse(s, 10, "chaud")
        s = FauxServo(2)
        s.erreur = 0x20
        self.refuse(s, 10, "surcharge")
        s = FauxServo(2)
        s.r[33] = 1
        self.refuse(s, 10, "mode position")

    def panne(self, provoquer, attendu, motif=""):
        s = FauxServo(2)
        bus, port = banc(s)

        def suivi(_):
            provoquer(s, port)

        with self.assertRaisesRegex(attendu, motif):
            actions.bouger(bus, 2, 20, suivi)
        return s

    def test_panne_coupe_le_couple(self):
        def regler(nom, valeur):
            return lambda s, _: setattr(s, nom, valeur)

        def ctrl_c(*_):
            raise KeyboardInterrupt

        self.assertFalse(self.panne(regler("bloque", True), ErreurServo, "bloqué").couple)
        self.assertFalse(self.panne(regler("erreur", 0x20), ErreurServo, "surcharge").couple)
        self.assertFalse(self.panne(regler("tension", 120), ErreurServo, "Tension").couple)
        self.assertFalse(self.panne(ctrl_c, KeyboardInterrupt).couple)

    def test_servo_muet_demande_de_couper_l_alimentation(self):
        self.panne(lambda s, _: setattr(s, "muet", True), ErreurServo, "COUPE SON ALIMENTATION")

    def test_coupure_relue(self):
        """Le servo acquitte, mais garde son couple."""
        s = FauxServo(2)
        s.r[COUPLE] = s.fige[COUPLE] = 1
        with self.assertRaisesRegex(ErreurServo, "COUPE SON ALIMENTATION"):
            actions.couper(banc(s)[0], 2)

    def test_ctrl_c_pendant_la_coupure(self):
        s = FauxServo(2)
        bus, port = banc(s)
        s.r[COUPLE] = 1
        coups = iter([True])

        def frapper(_):
            if next(coups, False):
                raise KeyboardInterrupt

        port.avant_envoi = frapper
        actions.couper(bus, 2)
        self.assertFalse(s.couple)


class Menu(unittest.TestCase):
    def jouer(self, port, *reponses):
        bus = Bus(port)
        bus.detecter_echo()
        sortie = io.StringIO()
        with redirect_stdout(sortie), mock.patch("builtins.input", side_effect=reponses):
            servo_setup.menu(bus)
        return sortie.getvalue()

    def test_preparation_complete(self):
        s = FauxServo(1)
        texte = self.jouer(FauxPort([s]), "1", "2", "o", "2", "o", "3", "4", "", "o", "5", "6")
        self.assertIn("Servo 1 : répond", texte)
        self.assertIn("porte le numéro 2", texte)
        self.assertIn("777 (STS3215)", texte)
        self.assertIn("Couple coupé", texte)
        self.assertNotIn("ERREUR", texte)
        self.assertEqual(2, s.numero)

    def test_refus_de_confirmer(self):
        s = FauxServo(1)
        port = FauxPort([s])
        self.jouer(port, "2", "n", "2", "o", "2", "n", "4", "10", "n", "6")
        self.assertFalse([e for e in port.envois if e[1] == 3])

    def test_deux_servos_differents(self):
        a, b = FauxServo(1), FauxServo(3)
        texte = self.jouer(FauxPort([a, b]), "2", "o", "5", "2", "5", "3", "6")
        self.assertIn("un seul servo", texte)
        self.assertIn("Le servo 2 ne répond pas", texte)
        self.assertIn("Couple du servo 3 coupé", texte)

    def test_mauvaises_saisies(self):
        s = FauxServo(1)
        self.jouer(FauxPort([s]), "", "9", "2", "o", "7", "abc", "0", "3", "o", "6")
        self.assertEqual(3, s.numero)

    def test_rien_de_branche(self):
        texte = self.jouer(FauxPort([]), "1", "3", "4", "2", "o", "6")
        self.assertIn("alimentation à 7,4 V", texte)

    def test_tension_anormale_signalee(self):
        s = FauxServo(1)
        s.tension = 122
        self.assertIn("ATTENTION", self.jouer(FauxPort([s]), "3", "6"))


if __name__ == "__main__":
    unittest.main()
