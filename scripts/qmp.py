"""Envoie des commandes du moniteur QEMU a l'execution en cours, par QMP.

    python3 scripts/qmp.py 'info registers' 'xp /4wx 0x021c8000' [quit]

L'execution visee est prive/runs/dernier (EMU_G2_LINUX_RUN pour une autre).
'quit' arrete QEMU.
"""
import json
import os
import socket
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRIVE = os.environ.get("EMU_G2_LINUX_DATA") or os.path.join(HERE, "prive")
run = os.path.realpath(os.environ.get("EMU_G2_LINUX_RUN")
                       or os.path.join(PRIVE, "runs", "dernier"))
s = socket.socket(socket.AF_UNIX)
s.connect(os.path.join(run, "qmp.sock"))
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
for line in sys.argv[1:]:
    if line == "quit":
        cmd("quit")
        break
    r = cmd("human-monitor-command", **{"command-line": line})
    print(r.get("return", r.get("error")))
