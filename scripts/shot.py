"""Capture l'ecran d'une execution de scripts/run.sh par QMP.

    python3 scripts/shot.py [DOSSIER_RUN] [SORTIE.png]

Par defaut : prive/runs/dernier, et prive/runs/dernier/ecran.png. Imprime
aussi l'etat du processeur. Ne quitte pas QEMU.
"""
import json
import os
import socket
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def qmp(path):
    s = socket.socket(socket.AF_UNIX)
    s.connect(path)
    f = s.makefile("rw")
    f.readline()

    def cmd(name, **args):
        f.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        f.flush()
        while True:
            r = json.loads(f.readline())
            if "return" in r or "error" in r:
                return r
    cmd("qmp_capabilities")
    return cmd


def main():
    run = os.path.realpath(sys.argv[1] if len(sys.argv) > 1
                           else os.path.join(HERE, "prive", "runs", "dernier"))
    out = os.path.abspath(sys.argv[2] if len(sys.argv) > 2
                          else os.path.join(run, "ecran.png"))
    cmd = qmp(os.path.join(run, "qmp.sock"))
    ppm = os.path.splitext(out)[0] + ".ppm"
    r = cmd("screendump", filename=ppm)
    if "error" in r:
        sys.exit(r["error"]["desc"])
    print(cmd("query-status")["return"])
    if out.endswith(".png"):
        subprocess.run([sys.executable, "-c",
                        "import sys\nfrom PIL import Image\n"
                        "Image.open(sys.argv[1]).save(sys.argv[2])",
                        ppm, out], check=True)
        os.remove(ppm)
    print(out)


main()
