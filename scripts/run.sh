#!/bin/sh
# Lance le firmware HP de la G2 dans notre QEMU (machine hp-prime-g2 de
# Lefony). Repris de Lefony-OS/vm/run-hp-prime-stock-vm.sh : chargement direct
# de l'image a 0x80000000 et saut a l'entree de son IVT. Sans la ROM, le DCD
# de l'image n'est pas execute : le controleur DDR (MMDC) part deja regle
# (preinitialized), sinon la DDR reste fermee et la premiere instruction
# echoue.
#
#   scripts/run.sh [--headless] [--paused] [--allow-reset] [--nand NOM]
#                  [--os|--fast|--research|--bootloader|--bootloader-research]
#
# La NAND est en pages physiques (mots de code BCH entrelaces) : les lectures
# partielles du demarrage i.MX (FCB, DBBT) y sont possibles. Sans --nand, elle
# part effacee et se perd a la sortie ; avec --nand NOM, ses ecritures sont
# gardees dans prive/nand/NOM.journal et rejouees au lancement suivant.
#
# Chaque execution a son dossier prive/runs/<date>/ : journaux QEMU et UART,
# sockets QMP, qtest, gdb et USB. EMU_G2_LINUX_D remplace les journaux de
# -d (defaut guest_errors,unimp,cpu_reset), EMU_G2_LINUX_TRACE ajoute -trace,
# EMU_G2_LINUX_QEMU_ARGS d'autres options QEMU (ex. -no-shutdown : une
# extinction met la VM en pause au lieu de fermer QEMU).
# EMU_G2_LINUX_PANEL=on remet le modele d'ecran ILI9322 de Lefony, qui reste
# blanc avec le firmware HP (reset de l'ecran fait avant le chargement direct,
# LCDIF en 24 bits sur 320 au lieu du serie 8 bits sur 960 qu'il attend) ; par
# defaut, le LCDIF generique de QEMU montre le tampon tel quel.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# Les donnees (NAND, firmwares, executions, reglages) : prive/, ou
# EMU_G2_LINUX_DATA (l'AppImage : ~/.local/share/emu-g2-linux).
PRIVE=${EMU_G2_LINUX_DATA:-"$HERE/prive"}
FIXTURE="$PRIVE/fixture"
QEMU=${EMU_G2_LINUX_QEMU:-"$HERE/prive/qemu/qemu-system-arm"}
KIND=os
DISPLAY_MODE=sdl
PAUSED=0
ALLOW_RESET=0
NAND=

while [ "$#" -gt 0 ]; do
  case "$1" in
    --headless) DISPLAY_MODE=none ;;
    --nand) NAND=$2; shift ;;
    --paused) PAUSED=1 ;;
    --allow-reset) ALLOW_RESET=1 ;;
    --os) KIND=os ;;
    --fast) KIND=os_fast ;;
    --research) KIND=os_research ;;
    --bootloader) KIND=bootloader ;;
    --bootloader-research) KIND=bootloader_research ;;
    *)
      sed -n 9,10p "$0" >&2
      exit 2
      ;;
  esac
  shift
done

# L'OS est charge depuis la fixture, jamais depuis la NAND : une NAND mise a
# jour (scripts/maj.sh) dit dans NOM.firmware la version qu'elle contient.
if [ -n "$NAND" ] && [ -s "$PRIVE/nand/$NAND.firmware" ]; then
  FIXTURE="$PRIVE/firmwares/$(cat "$PRIVE/nand/$NAND.firmware")"
fi
if [ ! -x "$QEMU" ]; then
  echo "QEMU absent : lancer qemu/build.sh" >&2
  exit 1
fi
if [ ! -s "$FIXTURE/fixture.json" ]; then
  echo "Pas de firmware : scripts/prime.sh le demande (zip de HP ou HPPrime_OS.img) et l'installe" >&2
  exit 1
fi
set -- $(python3 -I - "$FIXTURE/fixture.json" "$KIND" <<'PY'
import json, shlex, sys
image = json.load(open(sys.argv[1], encoding="utf-8"))["images"].get(sys.argv[2])
if image is None:
    raise SystemExit("la fixture n'a pas l'image " + sys.argv[2])
print(shlex.quote(image["path"]), "%#x" % image["ivt"]["entry"])
PY
)
IMAGE="$FIXTURE/$1"
ENTRY=$2

# Le chemin reel de prive/ : un chemin de socket UNIX tient en 108 octets,
# et celui passant par le depot les depasse (monitor.sock : 109 depuis que le
# depot est sous fork_hw_harness, 2026-11-30 ; QEMU refusait de demarrer).
RUNS="$(readlink -f "$PRIVE")/runs"
RUN="$RUNS/$(date +%Y%m%d-%H%M%S)-$$"
mkdir -p "$RUN"
ln -sfn "$RUN" "$RUNS/dernier"
echo "Image : $KIND ($IMAGE), entree $ENTRY"
echo "Dossier : $RUN"

set -- \
  -name "Emu_G2_Linux" \
  -machine hp-prime-g2 \
  -global "imx6ul-lcdif.prime-g2-panel=${EMU_G2_LINUX_PANEL:-off}" \
  -global prime-g2-pf1550.external-power=on \
  -global prime-g2-goodix-gt5688.drive-irq=off \
  -global prime-g2-mmdc.preinitialized=on \
  -global prime-g2-gpmi-bch.physical-pages=on \
  -cpu cortex-a7 \
  -m 256M \
  -device "loader,file=$IMAGE,addr=0x80000000,force-raw=on" \
  -device "loader,addr=$ENTRY,cpu-num=0" \
  -serial "file:$RUN/uart.log" \
  -serial null \
  -serial null \
  -chardev "socket,id=primeusb,path=$RUN/usb.sock,server=on,wait=off" \
  -global prime-g2-usbotg-device.chardev=primeusb \
  -qtest "unix:$RUN/qtest.sock,server=on,wait=off" \
  -qmp "unix:$RUN/qmp.sock,server=on,wait=off" \
  -gdb "unix:$RUN/gdb.sock,server=on,wait=off" \
  -monitor "unix:$RUN/monitor.sock,server=on,wait=off" \
  -display "$DISPLAY_MODE" \
  -d "${EMU_G2_LINUX_D:-guest_errors,unimp,cpu_reset}" \
  -D "$RUN/qemu.log"
if [ "$ALLOW_RESET" -eq 0 ]; then
  set -- "$@" -no-reboot
fi
# La tache de repos du firmware tourne sans WFI tant que sa tache USB n'est pas
# au repos (cable USB branche) : le fil du vCPU prenait un coeur entier.
# idle-pc (correctif 06) endort le vCPU a chaque tour de cette boucle jusqu'a
# l'interruption suivante. Adresse propre a chaque image, d'ou le SHA-256 ;
# EMU_G2_LINUX_IDLE=off l'enleve (etude de temps).
IDLE_PC=
case $(sha256sum "$IMAGE" | cut -c1-64) in
  25d3d2d27e45fc3ce7dc8c4a111b31f8aefc14c4b21e8d8ee4b32251e31c1b82|\
  f3ffb3a75ead35c818e455dbaa1f6fb3df5c47660e8764aa1bd7344e70ceff44)
    IDLE_PC=0x8028b0aa ;;   # 2026-09-09 (os, os_fast)
esac
if [ -n "$IDLE_PC" ] && [ "${EMU_G2_LINUX_IDLE:-on}" != off ]; then
  set -- "$@" -global "cortex-a7-arm-cpu.idle-pc=$IDLE_PC"
fi
if [ -n "$NAND" ]; then
  mkdir -p "$PRIVE/nand"
  set -- "$@" -global "prime-g2-gpmi-bch.stock-overlay=$PRIVE/nand/$NAND.journal"
  echo "NAND : prive/nand/$NAND.journal"
fi
if [ "$PAUSED" -eq 1 ]; then
  set -- "$@" -S
  echo "Processeur arrete au depart : gdb sur $RUN/gdb.sock, puis continue"
fi
if [ -n "${EMU_G2_LINUX_TRACE:-}" ]; then
  set -- "$@" -trace "events=$EMU_G2_LINUX_TRACE,file=$RUN/trace.log"
fi
if [ -n "${EMU_G2_LINUX_QEMU_ARGS:-}" ]; then
  set -- "$@" $EMU_G2_LINUX_QEMU_ARGS
fi
echo "$QEMU $*" > "$RUN/commande.txt"
exec "$QEMU" "$@"
