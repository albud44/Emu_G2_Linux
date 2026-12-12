"""Pilote de la G2 virtuelle (Emu_G2_Linux) sans toucher a la QMP de la facade.

    python3 pilote.py shot [SORTIE.png]          ecran 320x240 lu dans la DDR partagee
    python3 pilote.py key NOM|CODE...            touches par nom (apps, enter, esc, up, alpha, 7...) ou code GETKEY
    python3 pilote.py text CHAINE                caracteres par les liaisons de la skin
    python3 pilote.py tap X Y                    toucher bref (ecran 320x240)
    python3 pilote.py hold X Y [MS]
    python3 pilote.py swipe X1 Y1 X2 Y2 [MS]
    python3 pilote.py hmp 'commande'             une commande du moniteur QEMU

Touches et toucher : prise ctl.sock de la facade (front.c). Ecran : xp du moniteur texte
(monitor.sock, libre) pour l'adresse, DDR partagee de l'hote (dd par flatpak-spawn) pour les pixels.
"""
import glob, os, re, socket, struct, sys, time, zlib

EMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUN = os.path.realpath(os.path.join(EMU, 'prive', 'runs', 'dernier'))
DDR = 256 << 20
W, H = 320, 240

_s = None
def hmp(cmd):
    global _s
    if _s is None:
        _s = socket.socket(socket.AF_UNIX); _s.settimeout(5)
        _s.connect(os.path.join(RUN, 'monitor.sock')); _read()
    _s.send((cmd + '\n').encode())
    out = _read()
    out = re.sub(r'\x1b\[[0-9;]*[A-Za-z]', '', out)
    lines = out.split('\r\n')[1:]          # premiere ligne = echo de la commande
    return '\n'.join(l for l in lines if l != '(qemu) ').strip()

def _read():
    b = b''
    while not b.endswith(b'(qemu) '):
        b += _s.recv(65536)
    return b.decode(errors='replace')

def readl(adr):
    m = re.search(r':\s*0x([0-9a-f]+)', hmp('xp /1wx 0x%x' % adr))
    return int(m.group(1), 16)

def shm():
    m = re.search(r'mem-path=([^, ]+)', open(os.path.join(RUN, 'commande.txt')).read())
    return m.group(1)

def shot(out):
    ctrl = readl(0x021c8000)
    if not ctrl & 1:
        sys.exit('ecran eteint (LCDIF arrete)')
    off = (readl(0x021c8040) - 0x80000000) & (DDR - 1)
    import subprocess   # /dev/shm de l'hote : le shell de VS Code est un Flatpak
    px = subprocess.run(['flatpak-spawn', '--host', '--directory=' + EMU, 'dd', 'if=' + shm(), 'iflag=skip_bytes,count_bytes',
                         'skip=%d' % off, 'count=%d' % (W * H * 4), 'status=none'],
                        capture_output=True, check=True).stdout
    raw = bytearray()
    for y in range(H):
        raw.append(0)
        row = px[y * W * 4:(y + 1) * W * 4]
        for x in range(W):
            b, g, r = row[4 * x], row[4 * x + 1], row[4 * x + 2]   # ARGB8888 petit-boutiste
            raw += bytes((r, g, b))
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) \
        + chunk(b'IDAT', zlib.compress(bytes(raw), 6)) + chunk(b'IEND', b'')
    open(out, 'wb').write(png)
    print(out)

NOMS = ('apps symb up help esc home plot left right view cas num down menu vars toolbox '
        'template xttn abc del pow sin cos tan ln log sq neg paren comma enter eex 7 8 9 div '
        'alpha 4 5 6 mul shift 1 2 3 sub on 0 dot space add').split()

_c = None
def ctl(line):
    """Une commande de la prise de la facade (ctl.sock) ; sa reponse."""
    global _c, _cf
    if _c is None:
        _c = socket.socket(socket.AF_UNIX); _c.settimeout(5)
        _c.connect(os.path.join(RUN, 'ctl.sock')); _cf = _c.makefile('rw')
    _cf.write(line + '\n'); _cf.flush()
    r = _cf.readline().strip()
    if not r.startswith('OK'):
        sys.exit('%s -> %s' % (line, r))
    return r

def attendre():
    while ctl('busy') != 'OK 0':
        time.sleep(0.05)

def main(a):
    if a[0] == 'shot':
        shot(a[1] if len(a) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ecran.png'))
    elif a[0] == 'key':           # noms (NOMS) ou codes GETKEY
        ctl('key ' + ' '.join(str(NOMS.index(k)) if k in NOMS else k for k in a[1:])); attendre()
    elif a[0] == 'text':
        ctl('text ' + ' '.join(a[1:])); attendre()
    elif a[0] in ('tap', 'hold'):
        ms = int(a[3]) if len(a) > 3 else (120 if a[0] == 'tap' else 1000)
        ctl('down %d %d' % (int(a[1]), int(a[2]))); time.sleep(ms / 1000); ctl('up')
    elif a[0] == 'swipe':
        x1, y1, x2, y2 = map(int, a[1:5]); ms = int(a[5]) if len(a) > 5 else 300
        ctl('down %d %d' % (x1, y1))
        for i in range(1, 11):
            time.sleep(ms / 10000); ctl('move %d %d' % (x1 + (x2 - x1) * i // 10, y1 + (y2 - y1) * i // 10))
        time.sleep(0.05); ctl('up')
    elif a[0] == 'hmp':
        print(hmp(a[1]))
    else:
        sys.exit(__doc__)
    time.sleep(0.4)               # laisser l'ecran se redessiner

if __name__ == '__main__':
    main(sys.argv[1:])
