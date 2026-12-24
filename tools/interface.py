"""Lance l'interface de pilotage dans sa propre fenêtre, comme une application.

Sert tools/web-dashboard sur localhost (exigé par Web Bluetooth), ouvre Edge ou Chrome
sans barre d'adresse, et s'arrête quand la fenêtre est fermée. Rien ne sort du PC.
"""
import ctypes
import functools
import http.server
import os
import pathlib
import subprocess
import sys
import threading
import urllib.request

PORT = 8790  # fixe : les positions gardées dans le navigateur sont liées à l'adresse
PAGE = pathlib.Path(__file__).resolve().parent / "web-dashboard"
ADRESSE = f"http://localhost:{PORT}/"


class Fichiers(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")  # toujours la dernière version des fichiers
        super().end_headers()

    def log_message(self, *_):
        pass  # lancé sans console : nulle part où écrire


class Serveur(http.server.ThreadingHTTPServer):
    allow_reuse_address = False  # sous Windows, sinon deux programmes partagent le port


def erreur(texte):
    ctypes.windll.user32.MessageBoxW(None, texte, "Pilotage du bras", 0x10)
    sys.exit(1)


def navigateur():
    dossiers = [os.environ.get(v, "") for v in ("ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA")]
    for fin in (r"Microsoft\Edge\Application\msedge.exe", r"Google\Chrome\Application\chrome.exe"):
        for dossier in dossiers:
            chemin = pathlib.Path(dossier, fin)
            if dossier and chemin.is_file():
                return chemin
    return None


def deja_servie():
    try:
        with urllib.request.urlopen(ADRESSE, timeout=2) as reponse:
            return b"Pilotage du bras" in reponse.read(4096)
    except OSError:
        return False


def main():
    exe = navigateur()
    if exe is None:
        erreur("Edge ou Chrome est nécessaire pour le Bluetooth.")
    serveur = None
    try:
        serveur = Serveur(("127.0.0.1", PORT), functools.partial(Fichiers, directory=str(PAGE)))
        threading.Thread(target=serveur.serve_forever, daemon=True).start()
    except OSError:
        if not deja_servie():
            erreur(f"Le port {PORT} est déjà pris par un autre programme.")
    # Profil à part : la fenêtre a son propre processus, dont on attend la fin.
    profil = pathlib.Path(os.environ["LOCALAPPDATA"], "BrasRobotique", "navigateur")
    subprocess.run([str(exe), f"--app={ADRESSE}", f"--user-data-dir={profil}", "--window-size=1440,900",
                    "--no-first-run", "--no-default-browser-check"], check=False)
    if serveur:
        serveur.shutdown()


if __name__ == "__main__":
    main()
