"""Range un firmware G2 dans prive/firmwares/VERSION/, comme prepare.sh le fait
pour prive/fixture/ (script de Lefony, lu sans etre modifie).

    python3 -I scripts/firmware.py SOURCE

SOURCE : le zip du firmware G2 de HP (quel que soit son nom), son
HPPrime_OS.img, ou le dossier qui le contient. Imprime VERSION (lue dans le
fichier version_AAAAMMJJ, sinon le debut du SHA-256 du paquet). Emu_G2_Linux
est fourni sans firmware : tout vient de SOURCE, jamais de prive/fixture/
(l'ancienne fixture de prepare.sh, que seules les NAND d'avant suivent). Ce
script ne juge pas le paquet : c'est le programme de mise a jour de HP qui
verifie sa signature, dans la VM (scripts/passe.sh), et refuse un paquet
modifie. Ses erreurs sont dans la langue de la fenetre (EMU_G2_LINUX_LANGUE,
fr ou en, posee par prime.sh ; sinon celle du bureau).
"""
import glob
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRIVE = os.environ.get("EMU_G2_LINUX_DATA") or os.path.join(HERE, "prive")
LEFONY = os.environ.get("LEFONY_DIR") or os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "prive",
    "Lefony-OS")
PAQUET = "HPPrime_OS.img"
VERSION = re.compile(r"version_(\d+)$")


def t(en, fr):
    """Le message dans la langue de la fenetre."""
    langue = os.environ.get("EMU_G2_LINUX_LANGUE")
    if not langue:
        env = os.environ.get("LC_ALL") or os.environ.get("LANG") or ""
        langue = "fr" if env.startswith("fr") else "en"
    return fr if langue == "fr" else en


def lire_zip(chemin):
    with zipfile.ZipFile(chemin) as z:
        noms = z.namelist()
        membres = [n for n in noms if os.path.basename(n) == PAQUET]
        if len(membres) != 1:
            sys.exit(t("%s: no %s in this zip", "%s : pas de %s dans ce zip")
                     % (chemin, PAQUET))
        versions = [m[1] for m in map(VERSION.search, noms) if m]
        return z.read(membres[0]), versions[0] if versions else None


def lire(source):
    """(octets du paquet, version ou None)."""
    if os.path.isfile(source) and zipfile.is_zipfile(source):
        return lire_zip(source)
    if os.path.isdir(source):
        source = os.path.join(source, PAQUET)
    if not os.path.isfile(source):
        sys.exit(t("%s: not found", "%s : introuvable") % source)
    dossier = os.path.dirname(os.path.abspath(source))
    versions = [m[1] for m in map(VERSION.search,
                                  glob.glob(os.path.join(dossier, "version_*")))
                if m]
    with open(source, "rb") as f:
        return f.read(), versions[0] if versions else None


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    paquet, version = lire(sys.argv[1])
    sha = hashlib.sha256(paquet).hexdigest()
    version = version or sha[:12]
    dossier = os.path.join(PRIVE, "firmwares", version)
    manifeste = os.path.join(dossier, "fixture.json")
    if os.path.exists(manifeste):
        with open(manifeste, encoding="utf-8") as f:
            if json.load(f)["source"]["sha256"] != sha:
                # meme nom, autre contenu : surtout pas celui qui est range
                version = "%s-%s" % (version, sha[:12])
                dossier = os.path.join(PRIVE, "firmwares", version)
                manifeste = os.path.join(dossier, "fixture.json")
    if not os.path.exists(manifeste):
        temporaire = dossier + ".tmp"
        shutil.rmtree(temporaire, ignore_errors=True)
        os.makedirs(temporaire)
        chemin = os.path.join(temporaire, PAQUET)
        with open(chemin, "wb") as f:
            f.write(paquet)
        r = subprocess.run(
            [sys.executable, "-I",
             os.path.join(LEFONY, "scripts", "prepare_hp_prime_stock_fixture.py"),
             chemin, "--output-dir", temporaire],
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        if r.returncode:
            shutil.rmtree(temporaire, ignore_errors=True)
            sys.exit(t("%s: not an official G2 firmware (%s)",
                       "%s : pas un firmware G2 officiel (%s)")
                     % (sys.argv[1], r.stderr.strip().splitlines()[-1]))
        os.rename(temporaire, dossier)
    print(version)


main()
