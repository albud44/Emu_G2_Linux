#!/bin/sh
# Installe le firmware dans une NAND neuve, comme en usine : le programme de
# mise a jour HP d'origine (bootloader.img) tourne dans la VM, recoit le paquet
# officiel HPPrime_OS.img par l'USB de la VM (scripts/passe.sh) et l'ecrit dans
# prive/nand/NOM.journal. Une copie de la NAND installee est gardee dans
# NOM-installe.journal. Le firmware est celui de NOM.firmware, s'il existe.
#
#   scripts/install.sh [NOM]          (defaut : usine)
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# Les donnees (NAND, firmwares, executions, reglages) : prive/, ou
# EMU_G2_LINUX_DATA (l'AppImage : ~/.local/share/emu-g2-linux).
PRIVE=${EMU_G2_LINUX_DATA:-"$HERE/prive"}
NOM=${1:-usine}
FIXTURE="$PRIVE/fixture"
if [ -s "$PRIVE/nand/$NOM.firmware" ]; then
  FIXTURE="$PRIVE/firmwares/$(cat "$PRIVE/nand/$NOM.firmware")"
fi
PAQUET="$FIXTURE/HPPrime_OS.img"
JOURNAL="$PRIVE/nand/$NOM.journal"

if [ ! -s "$PAQUET" ]; then
  echo "Pas de paquet HPPrime_OS.img : scripts/prime.sh demande le firmware et l'installe" >&2
  exit 1
fi
rm -f "$JOURNAL"
"$HERE/scripts/passe.sh" "$NOM" "$PAQUET"
cp "$JOURNAL" "$PRIVE/nand/$NOM-installe.journal"
echo "NAND installee : $JOURNAL ($(stat -c %s "$JOURNAL") octets)"
