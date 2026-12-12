#!/bin/sh
# Prepare la fixture privee : extrait HPPrime.img et bootloader.img du zip
# officiel du firmware G2 (script de Lefony, lu sans etre modifie), avec la
# copie de recherche fast (sans la boucle de temporisation calibree), dans
# prive/fixture/. --exploratory-shims (copie research) ne trouve pas sa
# signature dans le firmware 2026-09-09 : non demande.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
LEFONY_ROOT=$HERE
. "$HERE/scripts/lefony.sh"
ZIP=${1:-"$HOME/Téléchargements/HP_Prime_Calculator_G2_Firmware_20260909.zip"}

if [ ! -s "$ZIP" ]; then
  echo "Zip du firmware introuvable : $ZIP" >&2
  exit 1
fi
python3 -I "$LEFONY/scripts/prepare_hp_prime_stock_fixture.py" "$ZIP" \
  --output-dir "$HERE/prive/fixture" --fast-boot \
  > "$HERE/prive/fixture.log"
sha256sum "$HERE"/prive/fixture/*.img
