"""Le pont USB : la G2 de la VM, branchee au PC comme une vraie calculatrice.

    python3 scripts/pont-usb.py [DOSSIER_RUN] [--essai]

Cote VM, la socket usb.sock du modele USB de Lefony (prime-g2-usbotg, un
hote USB en lignes de texte : CONNECT, RESET, SETUP, IN, OUT, EPIN, EPOUT,
STATUS). Le pont y branche le cable et enumere la G2 comme le ferait Linux.

Cote PC, le peripherique USB virtuel que systeme/gadget.sh prepare au
demarrage (gadget configfs sur dummy_hcd) : le pont le decrit avec ce que
la G2 de la VM annonce (identifiants, textes, descripteur HID), le branche,
et le PC y voit une G2 sur un vrai bus USB (usbhid, hidraw 03f0:2441, que
ck-linux trouve comme une vraie). Les rapports, de la taille du point
d'acces de la G2 (1024 octets en haute vitesse, comme la vraie), passent par
/dev/hidgN : sortie du PC -> point d'acces 2 de la G2, point d'acces 1 ->
entree du PC.

Le controle de flux est celui de l'USB : le pont ne lit le rapport suivant
du PC qu'une fois le precedent accepte par la G2 (elle refuse par NAK tant
qu'elle n'est pas prete), et ne prend une reponse de la G2 qu'une fois la
precedente prise par le PC, qui ne lit que pendant qu'un programme tient le
hidraw ouvert. La voie uhid essayee d'abord perdait des rapports : un
hidraw uhid ecrit sans attendre, le noyau n'en garde que 32 (2026-10-30).

Si la VM redemarre (son controleur USB s'arrete), le pont debranche et
enumere de nouveau. Il s'arrete avec QEMU, sur Ctrl+C ou SIGTERM
(prime.sh), en debranchant.

--essai : enumere et affiche les descripteurs, sans toucher au gadget.
Par defaut : prive/runs/dernier.
"""
import errno
import glob
import os
import select
import signal
import socket
import struct
import sys
import time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRIVE = os.environ.get("EMU_G2_LINUX_DATA") or os.path.join(HERE, "prive")
GADGET = "/sys/kernel/config/usb_gadget/prime_emu_arm"
FONCTION = GADGET + "/functions/hid.g2"
LIEN = GADGET + "/configs/c.1/hid.g2"
# ce que rend /dev/hidgN quand le PC n'a pas (encore) configure le
# peripherique : une demande en cours finit ainsi a chaque reinitialisation
# USB, juste apres le branchement (vu le 2026-10-30)
PAS_PRET = (errno.EAGAIN, errno.ESHUTDOWN, errno.ECONNRESET)


class Fini(Exception):
    """QEMU est parti."""


class Vm:
    """L'hote USB du modele de Lefony, une commande par ligne."""

    def __init__(self, chemin):
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(chemin)
        self.f = self.s.makefile("rb")
        if self.cmd("HELLO") != "USBHOST 1":
            raise SystemExit("socket USB : protocole inconnu")

    def cmd(self, ligne):
        try:
            self.s.sendall((ligne + "\n").encode())
            r = self.f.readline()
        except OSError:
            raise Fini()
        if not r:
            raise Fini()
        return r.decode(errors="replace").strip()

    def attendre(self, ligne, delai=5.0):
        """Repete ligne tant que la reponse est NAK."""
        fin = time.monotonic() + delai
        while True:
            r = self.cmd(ligne)
            if r != "NAK":
                return r
            if time.monotonic() > fin:
                raise TimeoutError(ligne)
            time.sleep(0.001)

    def statut(self):
        r = self.cmd("STATUS").split()
        return dict(x.split("=", 1) for x in r[1:] if "=" in x)

    def control_in(self, rtype, req, valeur=0, index=0, n=0):
        setup = struct.pack("<BBHHH", rtype, req, valeur, index, n).hex()
        if self.cmd("SETUP " + setup) != "OK":
            raise IOError("SETUP " + setup)
        r = self.attendre("IN %d" % n)
        if not r.startswith("DATA"):
            raise IOError("IN : " + r)
        donnees = bytes.fromhex(r[4:].strip())
        self.attendre("OUT -")
        return donnees

    def control_out(self, rtype, req, valeur=0, index=0):
        setup = struct.pack("<BBHHH", rtype, req, valeur, index, 0).hex()
        if self.cmd("SETUP " + setup) != "OK":
            raise IOError("SETUP " + setup)
        self.attendre("IN 0")

    def epin(self, ep, taille):
        """Un rapport du point d'acces ep, ou None."""
        r = self.cmd("EPIN %d %d" % (ep, taille))
        if r.startswith("DATA"):
            return bytes.fromhex(r[4:].strip())
        return None

    def chaine(self, index):
        """Un texte USB (anglais), "" sans."""
        if not index:
            return ""
        try:
            d = self.control_in(0x80, 6, 0x300 | index, 0x409, 255)
        except IOError:
            return ""
        return d[2:d[0]].decode("utf-16-le", errors="replace")


def enumerer(vm):
    """Brancher, attendre le controleur de l'OS HP, enumerer comme Linux.
    Les descripteurs de peripherique, de configuration et de rapport, et
    les textes du fabricant et du produit."""
    vm.cmd("CONNECT")
    while vm.statut().get("run") != "1":
        time.sleep(0.1)
    if vm.cmd("RESET") != "OK":
        raise IOError("RESET")
    fin = time.monotonic() + 2
    while vm.statut().get("sts") != "00000000":
        if time.monotonic() > fin:
            raise IOError("reprise apres RESET")
        time.sleep(0.005)
    time.sleep(0.02)
    dev = vm.control_in(0x80, 6, 0x100, 0, 18)
    vm.control_out(0x00, 5, 5)                          # SET_ADDRESS 5
    conf = vm.control_in(0x80, 6, 0x200, 0, 9)
    conf = vm.control_in(0x80, 6, 0x200, 0, struct.unpack_from("<H", conf, 2)[0])
    textes = vm.chaine(dev[14]), vm.chaine(dev[15])
    vm.control_out(0x00, 9, conf[5])                    # SET_CONFIGURATION
    # descripteur HID (type 0x21) : longueur du descripteur de rapport
    i, longueur = 0, 0
    while i < len(conf):
        if conf[i + 1] == 0x21:
            longueur = struct.unpack_from("<H", conf, i + 7)[0]
        i += conf[i]
    rapport = vm.control_in(0x81, 6, 0x2200, 0, longueur)
    vm.control_out(0x21, 10)                            # SET_IDLE
    return dev, conf, rapport, textes


def taille_rapport(conf):
    """La taille des rapports : celle du point d'acces 0x81 annonce, un
    rapport tenant dans un paquet sur les deux vitesses de la G2."""
    i = 0
    while i < len(conf):
        if conf[i + 1] == 0x05 and conf[i + 2] == 0x81:
            return struct.unpack_from("<H", conf, i + 4)[0] & 0x7ff
        i += conf[i]
    raise IOError("point d'acces 0x81 absent")


# ---- le gadget -------------------------------------------------------------

def poser(chemin, valeur):
    with open(chemin, "wb" if isinstance(valeur, bytes) else "w") as f:
        f.write(valeur)


def decrire(dev, conf, rapport, textes):
    """Le gadget decrit comme la G2 (il doit etre debranche ; la fonction
    HID ne change plus une fois liee a la configuration)."""
    if os.path.lexists(LIEN):
        with open(FONCTION + "/report_desc", "rb") as f:
            if f.read() == rapport:
                return
        os.unlink(LIEN)
    usb, = struct.unpack_from("<H", dev, 2)
    vid, pid, version = struct.unpack_from("<HHH", dev, 8)
    poser(GADGET + "/bcdUSB", "0x%04x" % usb)
    poser(GADGET + "/bDeviceClass", "0x%02x" % dev[4])
    poser(GADGET + "/bDeviceSubClass", "0x%02x" % dev[5])
    poser(GADGET + "/bDeviceProtocol", "0x%02x" % dev[6])
    poser(GADGET + "/idVendor", "0x%04x" % vid)
    poser(GADGET + "/idProduct", "0x%04x" % pid)
    poser(GADGET + "/bcdDevice", "0x%04x" % version)
    poser(GADGET + "/strings/0x409/manufacturer", textes[0])
    poser(GADGET + "/strings/0x409/product", textes[1])
    poser(GADGET + "/configs/c.1/bmAttributes", "0x%02x" % conf[7])
    poser(GADGET + "/configs/c.1/MaxPower", str(conf[8] * 2))
    i = 0
    while i < len(conf):
        if conf[i + 1] == 0x04:                         # interface
            poser(FONCTION + "/subclass", str(conf[i + 6]))
            poser(FONCTION + "/protocol", str(conf[i + 7]))
        i += conf[i]
    poser(FONCTION + "/report_length", str(taille_rapport(conf)))
    poser(FONCTION + "/report_desc", rapport)
    os.symlink(FONCTION, LIEN)


def brancher():
    udc = sorted(os.listdir("/sys/class/udc"))
    if not udc:
        raise SystemExit("aucun controleur USB virtuel (dummy_hcd) : systeme/installer.sh")
    poser(GADGET + "/UDC", udc[0])
    # /dev/hidgN de la fonction, une fois que udev en a donne l'acces
    with open(FONCTION + "/dev") as f:
        majeur, mineur = map(int, f.read().split(":"))
    fin = time.monotonic() + 5
    while True:
        for n in glob.glob("/dev/hidg*"):
            if os.stat(n).st_rdev == os.makedev(majeur, mineur):
                try:
                    return os.open(n, os.O_RDWR | os.O_NONBLOCK | os.O_CLOEXEC)
                except PermissionError:
                    pass
        if time.monotonic() > fin:
            raise SystemExit("/dev/hidg* inaccessible (udev/71-prime-emu-arm.rules)")
        time.sleep(0.05)


def debrancher():
    try:
        poser(GADGET + "/UDC", "\n")
    except OSError:
        pass


def servir(vm, hid, taille):
    """Relayer jusqu'a ce que la VM arrete son controleur USB."""
    sortie = None       # rapport du PC que la G2 n'a pas encore accepte
    entree = None       # rapport de la G2 que le PC n'a pas encore pris
    passe = False       # un rapport vient de passer : le suivant est la
    p = select.poll()
    prochain_statut = 0
    while True:
        # Un rapport refuse se represente au prochain intervalle du point
        # d'acces (1 ms) : chaque commande prend QEMU a la VM.
        p.register(hid, (0 if sortie else select.POLLIN)
                   | (select.POLLOUT if entree else 0))
        p.poll(0 if passe else 1 if sortie else 2)
        passe = False
        if sortie is None:
            try:
                sortie = os.read(hid, taille) or None
            except OSError as e:
                if e.errno not in PAS_PRET:
                    raise
        if sortie is not None:
            r = vm.cmd("EPOUT 2 " + sortie.hex())
            if r == "OK":
                sortie = None
                passe = True
            elif r != "NAK":
                print("rapport refuse par la VM : " + r, flush=True)
                sortie = None
        if entree is None:
            entree = vm.epin(1, taille)
        if entree is not None:
            try:
                os.write(hid, entree)
                entree = None
                passe = True
            except OSError as e:
                if e.errno not in PAS_PRET:
                    raise
        if time.monotonic() >= prochain_statut:
            st = vm.statut()
            if st.get("run") != "1" or st.get("address") == "0":
                return
            prochain_statut = time.monotonic() + 1


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    run = os.path.realpath(args[0] if args else
                           os.path.join(PRIVE, "runs", "dernier"))
    vm = Vm(os.path.join(run, "usb.sock"))
    if "--essai" in sys.argv:
        dev, conf, rapport, textes = enumerer(vm)
        print("peripherique %04x:%04x version %04x" % struct.unpack_from("<HHH", dev, 8))
        print("textes", textes)
        print("configuration", conf.hex())
        print("rapport", rapport.hex(), "(%d octets)" % taille_rapport(conf))
        print("statut", vm.cmd("STATUS"))
        vm.cmd("DISCONNECT")
        return
    if not os.access(GADGET + "/UDC", os.W_OK):
        raise SystemExit("peripherique USB virtuel absent : sudo systeme/installer.sh")
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    hid = None
    try:
        while True:
            dev, conf, rapport, textes = enumerer(vm)
            debrancher()
            decrire(dev, conf, rapport, textes)
            hid = brancher()
            print("G2 virtuelle branchee (%04x:%04x)"
                  % struct.unpack_from("<HH", dev, 8), flush=True)
            servir(vm, hid, taille_rapport(conf))
            os.close(hid)
            hid = None
            debrancher()
            print("controleur USB de la VM arrete : nouvelle enumeration", flush=True)
    except (Fini, KeyboardInterrupt):
        pass
    finally:
        if hid is not None:
            os.close(hid)
        debrancher()
        try:
            vm.cmd("DISCONNECT")
        except Fini:
            pass


if __name__ == "__main__":
    main()
