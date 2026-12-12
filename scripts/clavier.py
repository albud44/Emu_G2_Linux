#!/usr/bin/env python3
"""La skin de l'app Android (prime_emu_apk) pour la facade du PC.

    python3 scripts/clavier.py [DOSSIER]        (defaut : prive/apparence)

Portage de Clavier.java (prime_emu_apk/android/emulateur/java/.../), meme
dessin : touches, couleurs, libelles, disposition portrait et paysage, au
rapport 1,6 (le plus compact que l'app accepte). Ecrit, comme une skin
ordinaire que front/skin.c lit :

    DOSSIER/skins/Clavier_portrait.primeskin, Clavier_paysage.primeskin
    DOSSIER/images/Clavier_portrait.png, _appui.png, Clavier_paysage...

avec les touches du PC de la table pc_keys de front_android.c (F1-F9,
fleches, Debut = Home, Tab = Alpha, lettres par Alpha...), et, si
l'emulateur HP est installe chez l'utilisateur, le lien DOSSIER/docs vers
son aide (menu Aide de la facade ; rien n'est fourni).

Aucun octet HP dans le dessin : polices du systeme, Noto Sans (celle
d'Android) et DejaVu Sans pour les signes qu'elle n'a pas. Tourne sur
l'hote (Pillow, fontTools).
"""
import os
import sys

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HP = "/opt/HP/HP Prime Virtual Calculator"

POLICES = {
    False: ["/usr/share/fonts/noto/NotoSans-Regular.ttf",
            "/usr/share/fonts/TTF/DejaVuSans.ttf"],
    True: ["/usr/share/fonts/noto/NotoSans-Bold.ttf",
           "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"],
}

# code, touche, Shift (bleu), Alpha (orange) : ceux de Clavier.java
TOUCHES = {
    0: ("Apps", "Info", ""), 1: ("Symb", "Setup", ""),
    3: ("Help", "User", ""), 4: ("Esc", "Clear", ""),
    5: ("⌂", "Settings", ""), 6: ("Plot", "Setup", ""),
    9: ("View", "Copy", ""), 10: ("CAS", "Settings", ""),
    11: ("Num", "Setup", ""), 13: ("Menu", "Paste", ""),
    14: ("Vars", "Chars", "A"), 15: ("Toolbox", "Mem", "B"),
    16: ("Templ.", "Units", "C"), 17: ("x t θ n", "Define", "D"),
    18: ("a b/c", "° ′ ″", "E"), 19: ("Del", "Clear", ""),
    20: ("xʸ", "ʸ√x", "F"), 21: ("SIN", "ASIN", "G"),
    22: ("COS", "ACOS", "H"), 23: ("TAN", "ATAN", "I"),
    24: ("LN", "eˣ", "J"), 25: ("LOG", "10ˣ", "K"),
    26: ("x²", "√", "L"), 27: ("+/−", "|x|", "M"),
    28: ("( )", "", "N"), 29: (",", "Eval", "O"),
    30: ("Enter", "≈", ""),
    31: ("EEX", "Sto ▶", "P"), 32: ("7", "List", "Q"),
    33: ("8", "{ }", "R"), 34: ("9", "!,∞,→", "S"),
    35: ("÷", "x⁻¹", "T"),
    36: ("ALPHA", "alpha", ""), 37: ("4", "Matrix", "U"),
    38: ("5", "[ ]", "V"), 39: ("6", "≤≥≠", "W"),
    40: ("×", "∠", "X"),
    41: ("Shift", "", ""), 42: ("1", "Program", "Y"),
    43: ("2", "i", "Z"), 44: ("3", "π", "#"),
    45: ("−", "Base", ":"),
    46: ("On", "Off", ""), 47: ("0", "Notes", "\""),
    48: (".", "=", ""), 49: ("␣", "", ""),
    50: ("+", "Ans", ";"),
}

# les rangees du bas : codes, de gauche a droite ; 30 (Enter) double
RANGEES = [
    [14, 15, 16, 17, 18, 19], [20, 21, 22, 23, 24, 25],
    [26, 27, 28, 29, 30], [31, 32, 33, 34, 35], [36, 37, 38, 39, 40],
    [41, 42, 43, 44, 45], [46, 47, 48, 49, 50],
]

# Les touches du PC (pc_keys de front_android.c) : code, liste, nom
# QKeySequence lu par front/skin.c (un signe s'ecrit 0x.. en hexa).
MAIN, SHIFT, ALPHA = "main", "shift", "alpha"
PC = [
    (0, MAIN, "F1"), (1, MAIN, "F2"), (2, MAIN, "Up"), (2, ALPHA, "PgUp"),
    (3, MAIN, "F3"), (3, MAIN, "Help"), (4, MAIN, "Esc"), (4, SHIFT, "Clear"),
    (5, MAIN, "Home"), (5, MAIN, "F4"), (6, MAIN, "F5"), (7, MAIN, "Left"),
    (8, MAIN, "Right"), (8, MAIN, ")"), (9, MAIN, "F6"), (10, MAIN, "F7"),
    (11, MAIN, "F8"), (12, MAIN, "Down"), (12, ALPHA, "PgDown"),
    (13, MAIN, "F9"), (19, MAIN, "Backspace"), (19, SHIFT, "Del"),
    (20, MAIN, "^"), (26, MAIN, "²"), (27, MAIN, "±"), (28, MAIN, "("),
    (29, MAIN, ","), (30, MAIN, "Return"), (30, MAIN, "Enter"),
    (32, MAIN, "7"), (33, MAIN, "8"), (34, MAIN, "9"), (35, MAIN, "/"),
    (35, MAIN, "÷"), (36, MAIN, "Tab"), (37, MAIN, "4"), (38, MAIN, "5"),
    (39, MAIN, "6"), (40, MAIN, "*"), (40, MAIN, "×"), (42, MAIN, "1"),
    (43, MAIN, "2"), (44, MAIN, "3"), (45, MAIN, "-"), (46, SHIFT, "Cancel"),
    (47, MAIN, "0"), (48, MAIN, "."), (48, SHIFT, "="), (49, MAIN, "Space"),
    (49, SHIFT, "_"), (50, MAIN, "+"),
    # les lettres et les signes d'Alpha
    (14, ALPHA, "A"), (15, ALPHA, "B"), (16, ALPHA, "C"), (17, ALPHA, "D"),
    (18, ALPHA, "E"), (20, ALPHA, "F"), (21, ALPHA, "G"), (22, ALPHA, "H"),
    (23, ALPHA, "I"), (24, ALPHA, "J"), (25, ALPHA, "K"), (26, ALPHA, "L"),
    (27, ALPHA, "M"), (28, ALPHA, "N"), (29, ALPHA, "O"), (31, ALPHA, "P"),
    (32, ALPHA, "Q"), (33, ALPHA, "R"), (34, ALPHA, "S"), (35, ALPHA, "T"),
    (37, ALPHA, "U"), (38, ALPHA, "V"), (39, ALPHA, "W"), (40, ALPHA, "X"),
    (42, ALPHA, "Y"), (43, ALPHA, "Z"), (44, ALPHA, "#"), (45, ALPHA, ":"),
    (47, ALPHA, "\""), (50, ALPHA, ";"),
]


def argb(c):
    return ((c >> 16) & 255, (c >> 8) & 255, c & 255, (c >> 24) & 255)


FOND, TOUCHE, CHIFFRE = argb(0xff15181d), argb(0xff2c313a), argb(0xff434a56)
BLEU, ORANGE = argb(0xff1f6fd1), argb(0xffe0791e)
TEXTE, TEXTE_SHIFT = argb(0xfff2f4f7), argb(0xff6fb3ff)
TEXTE_ALPHA, ECLAIRCI = argb(0xffffa04a), argb(0x55ffffff)
NOIR = (0, 0, 0, 255)

LARGEUR = 1000      # le cote court de l'image, comme sur Android
RAPPORT = 1.6       # le plus compact que Clavier.java accepte
SS = 3              # dessin a 3 fois la taille, puis reduit : l'anticrenelage d'Android

_cmaps = {}
_polices = {}


def police(chemin, taille):
    cle = (chemin, taille)
    if cle not in _polices:
        _polices[cle] = ImageFont.truetype(chemin, taille)
    return _polices[cle]


def cmap(chemin):
    if chemin not in _cmaps:
        _cmaps[chemin] = TTFont(chemin).getBestCmap()
    return _cmaps[chemin]


def morceaux(texte, gras):
    """Le texte en morceaux d'une meme police : Noto Sans, sinon DejaVu Sans."""
    principale, secours = POLICES[gras]
    out = []
    for ch in texte:
        p = principale if ord(ch) in cmap(principale) else secours
        if out and out[-1][0] == p:
            out[-1][1] += ch
        else:
            out.append([p, ch])
    return out


def longueur(texte, gras, taille):
    return sum(police(p, taille).getlength(t) for p, t in morceaux(texte, gras))


def texte(d, t, x, y, largeur, hauteur, couleur, gras):
    """t centre en (x, y), reduit pour tenir dans largeur x hauteur
    (texte() de Clavier.java ; Paint.measureText, getFontMetrics)."""
    if not t:
        return
    taille = hauteur
    m = longueur(t, gras, max(1, round(taille)))
    if m > largeur:
        taille = hauteur * largeur / m
    taille = max(1, round(taille))
    asc, desc = police(POLICES[gras][0], taille).getmetrics()
    base = y + (asc - desc) / 2          # y - (ascent + descent) / 2 d'Android
    x0 = x - longueur(t, gras, taille) / 2
    for p, morceau in morceaux(t, gras):
        f = police(p, taille)
        d.text((x0, base), morceau, font=f, fill=couleur, anchor="ls")
        x0 += f.getlength(morceau)


def division(d, x, y, em, couleur):
    """Le signe de la touche ÷, trace et non ecrit : reduits a la taille de la
    fenetre, les points de celui de Noto Sans Bold touchaient la barre, et la
    touche se lisait « + » (2026-12-10 ; Clavier.java l'ecrit encore)."""
    y += 0.03 * em                       # l'axe du « + » de texte()
    b, e, o, r = 0.30 * em, 0.055 * em, 0.33 * em, 0.10 * em
    d.rectangle([x - b, y - e, x + b, y + e], fill=couleur)
    for c in (y - o, y + o):
        d.ellipse([x - r, c - r, x + r, c + r], fill=couleur)


class Touche:
    def __init__(self, code, r, rond=False):
        self.code, self.r, self.rond = code, r, rond


def ajouter(l, code, x, y, w, h, e):
    l.append(Touche(code, (x + e / 2, y + e / 2, x + w - e / 2, y + h - e / 2)))


def placer(z, l):
    """Trois rangees de touches de fonction autour du pave rond, puis sept
    rangees, comme sur la calculatrice (placer() de Clavier.java)."""
    zl, zt, zr, zb = z
    zw, zh = zr - zl, zb - zt
    rangee = zh / 10.4
    espace = min(rangee, zw / 6) * 0.12
    col = zw / 6
    gauche = [[0, 1], [5, 6], [-1, 11]]
    droite = [[3, 4], [9, 10], [13, -1]]
    for i in range(3):
        y = zt + i * rangee
        for j in range(2):
            if gauche[i][j] >= 0:
                ajouter(l, gauche[i][j], zl + j * col, y, col, rangee, espace)
            if droite[i][j] >= 0:
                ajouter(l, droite[i][j], zl + (4 + j) * col, y, col, rangee, espace)
    # le pave : un rond, quatre secteurs (2 haut, 12 bas, 7 gauche, 8 droite)
    cx, cy = zl + 3 * col, zt + 1.5 * rangee
    rayon = min(col, 1.5 * rangee) - espace
    t = rayon * 0.62
    l.append(Touche(2, (cx - t, cy - rayon, cx + t, cy - rayon + t * 1.1), True))
    l.append(Touche(12, (cx - t, cy + rayon - t * 1.1, cx + t, cy + rayon), True))
    l.append(Touche(7, (cx - rayon, cy - t, cx - rayon + t * 1.1, cy + t), True))
    l.append(Touche(8, (cx + rayon - t * 1.1, cy - t, cx + rayon, cy + t), True))
    y0 = zt + 3.4 * rangee
    for i, r in enumerate(RANGEES):
        c = zw / (6 if len(r) == 6 or i == 2 else 5)
        x = zl
        for code in r:
            lw = 2 * c if code == 30 else c
            ajouter(l, code, x, y0 + i * rangee, lw, rangee, espace)
            x += lw


def triangle(d, t, s_):
    """Une fleche du pave, pointee vers l'exterieur."""
    x0, y0, x1, y1 = t.r
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    s = min(x1 - x0, y1 - y0) * 0.22
    if t.code == 2:
        pts = [(cx, cy - s), (cx - s, cy + s * 0.6), (cx + s, cy + s * 0.6)]
    elif t.code == 12:
        pts = [(cx, cy + s), (cx - s, cy - s * 0.6), (cx + s, cy - s * 0.6)]
    elif t.code == 7:
        pts = [(cx - s, cy), (cx + s * 0.6, cy - s), (cx + s * 0.6, cy + s)]
    else:
        pts = [(cx + s, cy), (cx - s * 0.6, cy - s), (cx - s * 0.6, cy + s)]
    d.polygon([(x * s_, y * s_) for x, y in pts], fill=TEXTE)


def fond_de(code):
    if code == 41:
        return BLEU
    if code == 36:
        return ORANGE
    if code >= 31 and code not in (35, 40, 45, 50, 46):
        return CHIFFRE
    return TOUCHE


def peindre(w, h, ecran, touches, appui):
    """peindre() de Clavier.java, a SS fois la taille puis reduit. Les
    fonds d'abord, l'eclairci d'un appui par-dessus, puis libelles et
    fleches : l'ordre d'Android, les touches ne se recouvrant pas."""
    S = SS
    img = Image.new("RGBA", (w * S, h * S), FOND)
    d = ImageDraw.Draw(img)

    def R(r, marge=0):
        return [(r[0] - marge) * S, (r[1] - marge) * S,
                (r[2] + marge) * S, (r[3] + marge) * S]

    d.rectangle(R(ecran, 6), fill=NOIR)
    ronds = [t.r for t in touches if t.rond]
    if ronds:
        pave = (min(r[0] for r in ronds), min(r[1] for r in ronds),
                max(r[2] for r in ronds), max(r[3] for r in ronds))
        d.ellipse(R(pave), fill=TOUCHE)
        cx, cy = (pave[0] + pave[2]) / 2, (pave[1] + pave[3]) / 2
        r = (pave[2] - pave[0]) * 0.16
        d.ellipse(R((cx - r, cy - r, cx + r, cy + r)), fill=FOND)
    for t in touches:
        if not t.rond:
            d.rounded_rectangle(R(t.r), radius=(t.r[3] - t.r[1]) * 0.18 * S,
                                fill=fond_de(t.code))
    if appui:
        voile = Image.new("RGBA", img.size, (0, 0, 0, 0))
        dv = ImageDraw.Draw(voile)
        for t in touches:
            dv.rounded_rectangle(R(t.r), radius=(t.r[3] - t.r[1]) * 0.18 * S,
                                 fill=ECLAIRCI)
        img = Image.alpha_composite(img, voile)
        d = ImageDraw.Draw(img)
    for t in touches:
        if t.rond:
            triangle(d, t, S)
            continue
        touche, shift, alpha = TOUCHES.get(t.code, ("", "", ""))
        fond = fond_de(t.code)
        x0, y0, x1, y1 = t.r
        tw, th = x1 - x0, y1 - y0
        cx = (x0 + x1) / 2
        petits = bool(shift or alpha)
        haut = y0 + th * 0.42 if petits else (y0 + y1) / 2
        if touche == "÷":
            division(d, cx * S, haut * S, th * 0.40 * S, TEXTE)
        else:
            texte(d, touche, cx * S, haut * S, tw * 0.84 * S,
                  th * (0.40 if petits else 0.46) * S, TEXTE, True)
        bas = y1 - th * 0.2
        # sur les touches de couleur (Shift, ALPHA), le petit libelle en clair
        if shift:
            texte(d, shift, (cx if not alpha else x0 + tw * 0.38) * S, bas * S,
                  tw * (0.86 if not alpha else 0.66) * S, th * 0.24 * S,
                  TEXTE if fond in (BLEU, ORANGE) else TEXTE_SHIFT, False)
        if alpha:
            texte(d, alpha, (x1 - tw * 0.14) * S, bas * S, tw * 0.2 * S,
                  th * 0.24 * S, TEXTE_ALPHA, True)
    return img.resize((w, h), Image.LANCZOS).convert("RGB")


def nom_pc(nom):
    """Un signe en hexa (0x..), que front/skin.c lit sans echappement XML."""
    if len(nom) == 1 and not nom.isalnum():
        return "0x%x" % ord(nom)
    return nom


def dessiner(dossier, nom, w, h, paysage):
    touches = []
    marge, bandeau = 24, (24 if paysage else 110)
    if paysage:
        eh = h - 2 * marge
        ew = eh * 4 / 3
        if ew > w * 0.52:
            ew = w * 0.52
            eh = ew * 3 / 4
        ecran = (marge, (h - eh) / 2, marge + ew, (h + eh) / 2)
        zone = (ecran[2] + 2 * marge, 90, w - marge, h - marge)
    else:
        ew = w - 2 * marge
        eh = ew * 3 / 4
        ecran = (marge, bandeau, marge + ew, bandeau + eh)
        zone = (marge, ecran[3] + 2 * marge, w - marge, h - marge)
    placer(zone, touches)

    peindre(w, h, ecran, touches, False).save(
        os.path.join(dossier, "images", nom + ".png"))
    peindre(w, h, ecran, touches, True).save(
        os.path.join(dossier, "images", nom + "_appui.png"))

    def rd(v):      # Math.round de Java
        return int(v + 0.5) if v >= 0 else -int(-v + 0.5)

    lignes = ['<?xml version="1.0" encoding="UTF-8"?>', "<skin>",
              ' <picture file="%s.png"/>' % nom,
              ' <picture_pressed file="%s_appui.png"/>' % nom,
              ' <screen x="%d" y="%d" width="%d" height="%d"/>'
              % (rd(ecran[0]), rd(ecran[1]), rd(ecran[2] - ecran[0]),
                 rd(ecran[3] - ecran[1])),
              ' <keys xoffset="0" yoffset="0" xscale="1" yscale="1">']
    for t in touches:
        lignes.append('  <key code="%d" x="%d" y="%d" x2="%d" y2="%d">'
                      % (t.code, rd(t.r[0]), rd(t.r[1]), rd(t.r[2]), rd(t.r[3])))
        for code, liste, pc in PC:
            if code == t.code:
                lignes.append('   <%s code="%s"/>' % (liste, nom_pc(pc)))
        lignes.append("  </key>")
    lignes += [" </keys>", "</skin>", ""]
    with open(os.path.join(dossier, "skins", nom + ".primeskin"), "w",
              encoding="utf-8") as f:
        f.write("\n".join(lignes))


def main():
    dossier = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "prive", "apparence")
    for sous in ("skins", "images"):
        os.makedirs(os.path.join(dossier, sous), exist_ok=True)
    lien = os.path.join(dossier, "docs")
    if not os.path.lexists(lien) and os.path.isdir(os.path.join(HP, "docs")):
        os.symlink(os.path.join(HP, "docs"), lien)
    long_ = int(LARGEUR * RAPPORT + 0.5)
    dessiner(dossier, "Clavier_portrait", LARGEUR, long_, False)
    dessiner(dossier, "Clavier_paysage", long_, LARGEUR, True)
    print(dossier)


if __name__ == "__main__":
    main()
