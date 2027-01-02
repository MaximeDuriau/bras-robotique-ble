"""Trames et échanges avec les servos Feetech STS3215 (docs/07-bus-servos.md § 3).

Même protocole que firmware/ra4e2/servo, réécrit à part : les deux se contrôlent l'un l'autre.
"""
import time

PING, READ, WRITE = 0x01, 0x02, 0x03
ID_MAX = 253
VITESSES = (1_000_000, 500_000, 250_000, 128_000, 115_200, 76_800, 57_600, 38_400)  # rang = registre Baud_Rate

# Registres (doc 07 § 4), à confirmer sur un vrai servo
R_VERSION = 0  # 5 octets : version du programme (2), -, modèle (2)
R_ID = 5
R_DELAI = 7
R_BUTEES = 9  # minimum puis maximum, 2 octets chacun
R_MODE = 33
R_COUPLE = 40  # 10 octets : couple, accélération, consigne, durée, vitesse, limite de couple
R_VERROU = 55
R_POSITION = 56  # 15 octets : position, vitesse, charge, tension, température, …, courant


class ErreurServo(Exception):
    """Message destiné à la personne qui utilise l'outil."""


class Muet(ErreurServo):
    """Aucun octet reçu."""


class Abimee(ErreurServo):
    """Des octets reçus, mais pas la réponse attendue."""


def somme(octets):
    return ~sum(octets) & 0xFF


def trame(numero, instruction, parametres=b""):
    corps = bytes([numero, len(parametres) + 2, instruction]) + bytes(parametres)
    return b"\xff\xff" + corps + bytes([somme(corps)])


def mot(octets, i=0):
    return octets[i] | (octets[i + 1] << 8)


def deux(valeur):
    return bytes([valeur & 0xFF, valeur >> 8])


class PortSerie:
    """Vrai port série. FauxPort (faux_servo.py) a les mêmes méthodes."""

    def __init__(self, nom):
        import serial  # seulement ici : les tests et la simulation s'en passent

        self._serie = serial.Serial(nom, VITESSES[0], timeout=0.03, write_timeout=1)

    def regler_vitesse(self, bauds):
        self._serie.baudrate = bauds

    def vider(self):
        self._serie.reset_input_buffer()

    def ecrire(self, octets):
        self._serie.write(octets)
        self._serie.flush()

    def lire(self, n):
        return self._serie.read(n)

    def fermer(self):
        self._serie.close()

    temps = staticmethod(time.monotonic)
    dormir = staticmethod(time.sleep)


class Bus:
    def __init__(self, port):
        self.port = port
        self.trace = None  # fonction(sens, octets), pour montrer les trames
        self.echo = False

    def detecter_echo(self):
        """La carte renvoie-t-elle nos propres octets ? La question s'adresse au numéro 253, sûrement absent :
        une réponse (7 octets) ne peut pas être confondue avec l'écho (8 octets)."""
        question = trame(ID_MAX, READ, bytes([R_ID, 1]))
        self.port.vider()
        self.port.ecrire(question)
        self.echo = self.port.lire(len(question)) == question

    def _noter(self, sens, octets):
        if self.trace and octets:
            self.trace(sens, octets)

    def _echanger(self, numero, instruction, parametres, n_attendus):
        envoi = trame(numero, instruction, parametres)
        self.port.vider()
        self._noter("->", envoi)
        self.port.ecrire(envoi)
        if self.echo:
            relu = self.port.lire(len(envoi))
            if relu != envoi:
                self._noter("<-", relu)
                raise Abimee("la carte ne renvoie pas ce qui a été envoyé")
        recu = self.port.lire(4)
        if len(recu) == 4 and recu[:2] == b"\xff\xff":
            recu += self.port.lire(recu[3])
        self._noter("<-", recu)
        if not recu:
            raise Muet(f"le servo {numero} ne répond pas")
        if (
            len(recu) != 6 + n_attendus
            or recu[:2] != b"\xff\xff"
            or recu[2] != numero
            or recu[3] != n_attendus + 2
            or recu[-1] != somme(recu[2:-1])
        ):
            raise Abimee(f"réponse abîmée du servo {numero} : {recu.hex(' ').upper()}")
        return recu[4], recu[5:-1]

    def echanger(self, numero, instruction, parametres=b"", n_attendus=0, essais=3):
        """Rend (octet d'erreur du servo, paramètres). Recommencer est sans danger : lire, ou réécrire la même valeur."""
        while True:
            essais -= 1
            try:
                return self._echanger(numero, instruction, parametres, n_attendus)
            except (Muet, Abimee):
                if essais <= 0:
                    raise

    def ping(self, numero, essais=1):
        return self.echanger(numero, PING, essais=essais)[0]

    def lire(self, numero, registre, n, essais=3):
        return self.echanger(numero, READ, bytes([registre, n]), n, essais)[1]

    def ecrire(self, numero, registre, octets):
        self.echanger(numero, WRITE, bytes([registre]) + bytes(octets))

    def ecrire_numero(self, ancien, nouveau):
        """Selon le servo, l'acquittement porte l'ancien ou le nouveau numéro, ou se perd :
        l'appelant vérifie ensuite qui répond."""
        try:
            self._echanger(ancien, WRITE, bytes([R_ID, nouveau]), 0)
        except (Muet, Abimee):
            pass
