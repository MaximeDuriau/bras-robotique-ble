"""Faux servos STS3215 derrière un faux port série, pour les tests et pour « --faux ».

Comprend les trames par lui-même : une faute dans bus.py n'est pas recopiée ici.
"""
import time

DEBUT_RAM = 40


class FauxServo:
    def __init__(self, numero=1, position=2048):
        self.eeprom = bytearray(DEBUT_RAM)
        self.eeprom[0:5] = bytes([3, 10, 0, 9, 3])  # modèle 777
        self.eeprom[5] = numero
        self.eeprom[7] = 250
        self.eeprom[11:13] = bytes([0xFF, 0x0F])
        self.position = float(position)
        self.bloque = False
        self.muet = False
        self.erreur = 0
        self.tension = 74
        self.temperature = 25
        self.fige = {}  # registre : valeur que les écritures ne changent pas
        self.ack_nouveau_numero = False
        self.vitesse_max = 0.0  # pas/s, la plus grande vue
        self.allumer()

    def allumer(self):
        """Mise sous tension : l'EEPROM reste, la RAM repart de zéro."""
        self.r = bytearray(self.eeprom) + bytearray(46)
        self.r[48:50] = bytes([0xE8, 3])
        self.r[55] = 1

    @property
    def numero(self):
        return self.r[5]

    @property
    def couple(self):
        return self.r[40] == 1

    def avancer(self, dt):
        if not self.couple or self.bloque:
            return
        cible = self.r[42] | (self.r[43] << 8)
        vitesse = (self.r[46] | (self.r[47] << 8)) or 3000
        ecart = cible - self.position
        pas = min(abs(ecart), vitesse * dt)
        if pas > 0:
            self.vitesse_max = max(self.vitesse_max, pas / dt)
        self.position += pas if ecart > 0 else -pas

    def executer(self, instruction, p):
        """Rend (numéro qui répond, paramètres), ou None."""
        numero = self.numero
        if instruction == 1:
            return numero, b""
        if instruction == 2:
            pos = round(self.position)
            self.r[56:58] = bytes([pos & 0xFF, (pos >> 8) & 0xFF])
            self.r[62:64] = bytes([self.tension, self.temperature])
            return numero, bytes(self.r[p[0] : p[0] + p[1]])
        if instruction == 3:
            for i, v in enumerate(p[1:]):
                a = p[0] + i
                v = self.fige.get(a, v)
                if a < DEBUT_RAM:
                    if self.r[55] == 0:
                        self.r[a] = self.eeprom[a] = v  # sinon verrouillé : perdu en silence
                elif a < 56:
                    self.r[a] = v
            return (self.numero if self.ack_nouveau_numero else numero), b""
        return None


class FauxPort:
    def __init__(self, servos, echo=False, bauds=1_000_000, reel=False):
        self.servos = servos
        self.echo = echo
        self.bauds_servos = bauds
        self.bauds = 1_000_000
        self.reel = reel  # vrai temps pour « --faux », temps simulé pour les tests
        self.t = 0.0
        self.attente = bytearray()
        self.abimer = 0  # nombre de réponses à abîmer
        self.envois = []  # (numéro, instruction, paramètres)
        self.avant_envoi = None  # fonction(port), pour provoquer une panne
        self.ferme = False

    def _passer(self, dt):
        self.t += dt
        for s in self.servos:
            s.avancer(dt)

    def temps(self):
        return time.monotonic() if self.reel else self.t

    def dormir(self, dt):
        if self.reel:
            time.sleep(dt)
        self._passer(dt)

    def regler_vitesse(self, bauds):
        self.bauds = bauds

    def vider(self):
        self.attente.clear()

    def fermer(self):
        self.ferme = True

    def lire(self, n):
        if len(self.attente) < n:
            self._passer(0.03)
        rendu = bytes(self.attente[:n])
        del self.attente[:n]
        return rendu

    def ecrire(self, octets):
        if self.avant_envoi:
            self.avant_envoi(self)
        if self.echo:
            self.attente += octets
        if self.bauds != self.bauds_servos:
            return
        assert octets[:2] == b"\xff\xff" and len(octets) == octets[3] + 4, octets.hex()
        assert (sum(octets[2:]) & 0xFF) == 0xFF, "somme de contrôle fausse"
        numero, instruction, p = octets[2], octets[4], octets[5:-1]
        self.envois.append((numero, instruction, p))
        self._passer(0.001)
        reponses = []
        for s in [s for s in self.servos if s.numero == numero and not s.muet]:
            qui, params = s.executer(instruction, p)
            corps = bytes([qui, len(params) + 2, s.erreur]) + params
            reponses.append(b"\xff\xff" + corps + bytes([255 - (sum(corps) & 0xFF)]))
        if reponses:
            # Deux servos parlent ensemble : un 0 l'emporte sur un 1, comme sur le vrai fil.
            fil = bytearray(reponses[0])
            for autre in reponses[1:]:
                fil = bytearray(a & b for a, b in zip(fil, autre))
            if self.abimer:
                self.abimer -= 1
                fil[-1] ^= 0x10
            self.attente += fil
