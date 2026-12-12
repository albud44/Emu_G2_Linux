"""Envoie un paquet officiel HPPrime_OS.img au programme de mise a jour HP de
la VM, par son socket USB (run.sh --bootloader). Jamais a une vraie G2 : ce
script ne parle qu'a un socket Unix.

    python3 scripts/paquet.py USB.SOCK HPPrime_OS.img

Les rapports viennent de l'outil de Lefony (vm/hp_prime_stock_update.py, lu
sans etre modifie), mais de 1 024 octets : en haute vitesse, le programme de
HP n'en accepte pas de 64, et un paquet passe en quelques secondes.
"""
import os
import sys

LEFONY = os.environ.get("LEFONY_DIR") or os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "prive",
    "Lefony-OS")
sys.path.insert(0, os.path.join(LEFONY, "vm"))

from hp_prime_stock_update import (REPORT_HEADER_BYTES,  # noqa: E402
                                   stock_update_report)
from prime_usb_host import PrimeUSBHost  # noqa: E402

RAPPORT = 1024
UTILE = RAPPORT - REPORT_HEADER_BYTES


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    paquet = open(sys.argv[2], "rb").read()
    with PrimeUSBHost(sys.argv[1]) as hote:
        hote.connect_and_enumerate(controller_timeout=30.0)
        hote.control_in(0x81, 6, 0x2200, 0, 35)
        hote.control_out(0x21, 10, 0, 0)    # HID SET_IDLE
        # commandes passees directement : endpoint_out de Lefony s'arrete a
        # 512 octets, pas le modele
        for debut in range(0, len(paquet), UTILE):
            rapport = stock_update_report(debut, paquet[debut:debut + UTILE],
                                          RAPPORT)
            r = hote.command("EPOUT 2 " + rapport.hex(), retry_nak=True,
                             timeout=30.0, retry_interval=0.0001)
            if r != "OK":
                sys.exit("rapport %d refuse : %s" % (debut // UTILE, r))
        hote.command("EPIN 1 %d" % RAPPORT, retry_nak=True, timeout=30.0)


main()
