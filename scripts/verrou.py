"""Prend le verrou d'une calculatrice sur le descripteur 9, deja ouvert par le
shell qui nous lance (prime.sh, maj.sh, AppRun) : il dure tant que ce shell le
garde ouvert.

    exec 9>>NOM.verrou; python3 verrou.py

Statut 1 : un autre le tient. Un systeme de fichiers sans verrous n'empeche
pas d'ouvrir la calculatrice.
"""
import fcntl
import sys

try:
    fcntl.flock(9, fcntl.LOCK_EX | fcntl.LOCK_NB)
except BlockingIOError:
    sys.exit(1)
except OSError:
    pass
