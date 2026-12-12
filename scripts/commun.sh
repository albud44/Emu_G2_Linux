#!/bin/sh
# Le code commun d'Emu_G2_Linux et d'Emu_G1_Linux. Chaque depot est complet
# et se construit seul ; les fichiers de COMMUN et le dossier ck-linux/ sont
# les memes dans les deux, a l'octet pres. ck-linux/ est la copie des
# fichiers de CK_Linux dont l'envoi est fait (meme auteur ; ils sont fournis
# ici sous GPL), de sa recette des bibliotheques et de sa regle udev.
#
#   scripts/commun.sh             compare (statut 1 si un fichier differe)
#   scripts/commun.sh --copier    recopie les fichiers communs de ce depot
#                                 vers l'autre
#   scripts/commun.sh --depuis-ck recopie dans ck-linux/ les fichiers de
#                                 CK_Linux (depot Driver_usb_hp_prime)
#
# L'autre emulateur : EMU_AUTRE, sinon ../Emu_G1_Linux ou ../Emu_G2_Linux.
# CK_Linux : CK_DEPOT, sinon ../Driver_usb_hp_prime ; s'il manque, ck-linux/
# n'est compare qu'entre les deux emulateurs.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
case $(basename "$HERE") in
  Emu_G2_Linux) autre=Emu_G1_Linux ;;
  Emu_G1_Linux) autre=Emu_G2_Linux ;;
  *) echo "commun.sh : depot inconnu ($HERE)" >&2; exit 2 ;;
esac
AUTRE=${EMU_AUTRE:-"$HERE/../$autre"}
CK=${CK_DEPOT:-"$HERE/../Driver_usb_hp_prime"}
CK_FILES="usbprot msg hid store prog util labels log zip"

COMMUN="LICENSE front/capture.c front/capture.h front/depli.h
front/desktop.c front/desktop.h front/menu.c front/menu.h front/skin.h
scripts/clavier.py scripts/commun.sh scripts/depot_public.sh
systeme/gadget.sh systeme/installer.sh systeme/prime-emu-arm-gadget@.service
udev/71-prime-emu-arm.rules"
for f in $CK_FILES; do
  COMMUN="$COMMUN ck-linux/CK_Linux/src/$f.c ck-linux/CK_Linux/src/$f.h"
done
COMMUN="$COMMUN ck-linux/CK_Linux/appimage/build.sh ck-linux/udev/70-hp-prime.rules"

# ck-linux/CHEMIN -> le meme fichier dans CK_Linux
ck_source() {
  case $1 in
    ck-linux/udev/*) echo "$CK/udev/${1#ck-linux/udev/}" ;;
    ck-linux/*) echo "$CK/${1#ck-linux/}" ;;
  esac
}

case ${1:-} in
  --copier)
    [ -d "$AUTRE/.git" ] || { echo "commun.sh : pas de depot $AUTRE" >&2; exit 2; }
    for f in $COMMUN; do
      mkdir -p "$AUTRE/$(dirname "$f")"
      cp -p "$HERE/$f" "$AUTRE/$f"
    done
    echo "copie vers $AUTRE : git -C $AUTRE status"
    exit 0 ;;
  --depuis-ck)
    [ -d "$CK/CK_Linux" ] || { echo "commun.sh : pas de CK_Linux dans $CK" >&2; exit 2; }
    for f in $COMMUN; do
      case $f in ck-linux/*)
        mkdir -p "$HERE/$(dirname "$f")"
        cp -p "$(ck_source "$f")" "$HERE/$f" ;;
      esac
    done
    echo "ck-linux/ recopie depuis $CK : git status, puis --copier"
    exit 0 ;;
  "") ;;
  *) sed -n '2,18p' "$0" >&2; exit 2 ;;
esac

ecart=0
for f in $COMMUN; do
  if [ -d "$AUTRE/.git" ] && ! cmp -s "$HERE/$f" "$AUTRE/$f"; then
    echo "different de $autre : $f"; ecart=1
  fi
  case $f in ck-linux/*)
    if [ -d "$CK/CK_Linux" ] && ! cmp -s "$HERE/$f" "$(ck_source "$f")"; then
      echo "different de CK_Linux : $f"; ecart=1
    fi ;;
  esac
done
[ -d "$AUTRE/.git" ] || echo "(pas de $AUTRE : seul CK_Linux est compare)"
[ $ecart = 0 ] && echo "code commun : identique"
exit $ecart
