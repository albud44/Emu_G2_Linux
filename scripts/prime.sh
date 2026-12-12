#!/bin/sh
# La G2 virtuelle dans la skin de l'app Android (scripts/clavier.py) :
# QEMU sans fenetre (run.sh), sa DDR dans
# un fichier partage de /dev/shm, et la facade prime-arm-front (front/) qui
# montre l'ecran dans la skin, avec les menus de l'emulateur HP, et envoie
# touches et toucher. Une extinction met la VM en pause ; ON de la skin la
# redemarre. Fermer la fenetre arrete tout.
#
#   scripts/prime.sh [--nand NOM] [--skin FICHIER.primeskin] [--zoom N]
#
# Emu_G2_Linux est fourni sans firmware. Sans NAND NOM, la fenetre s'ouvre
# sans QEMU (--welcome) et demande le firmware de HP (zip ou HPPrime_OS.img) ;
# scripts/maj.sh l'installe dans une NAND neuve, par le programme de mise a
# jour HP, sous les yeux de l'utilisateur ; seul le firmware officiel passe.
#
# Defaut : NAND usine (prive/nand/usine.journal), skin du dernier choix
# (prive/front.conf), sinon Clavier_portrait : le clavier dessine de l'app
# Android, fait par scripts/clavier.py dans prive/apparence (a la premiere
# fois). Menus en anglais ou en francais, textes a nous (front/conf.c), dans
# une police libre du systeme ; rien ne vient de l'emulateur HP, sauf l'aide
# s'il est installe. Calculatrice > Reinit. remet la
# NAND comme a l'installation (NOM-installe.journal ; l'ancienne est gardee
# dans NOM-avant-reinit.journal) et relance. Calculatrice > Verifier la
# disponibilite d'une mise a jour, ou un firmware depose sur la fenetre : la
# VM s'arrete, scripts/maj.sh fait passer le paquet dans la meme fenetre, et la
# calculatrice repart. Si le peripherique USB virtuel
# est en place (sudo systeme/installer.sh), le pont USB (pont-usb.py)
# branche la G2 virtuelle au PC, ou ck-linux la voit comme une vraie ;
# journal dans prive/pont-usb.log. prime-arm-recoit relie alors les touches
# Envoi d'une vraie G2 branchee au PC et de la G2 virtuelle, un processus par
# sens ; journal dans prive/recoit.log.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# Les donnees (NAND, firmwares, executions, reglages) : prive/, ou
# EMU_G2_LINUX_DATA (l'AppImage : ~/.local/share/emu-g2-linux).
PRIVE=${EMU_G2_LINUX_DATA:-"$HERE/prive"}
# L'AppImage donne sa facade et ses skins deja faites ; sans USB, pas de pont.
FRONT=${EMU_G2_LINUX_FRONT:-"$HERE/prive/build/prime-arm-front"}
APPARENCE=${EMU_G2_LINUX_APPARENCE:-"$HERE/prive/apparence"}
NAND=usine
if [ "${1:-}" = "--nand" ]; then
  NAND=$2
  shift 2
fi
JOURNAL="$PRIVE/nand/$NAND.journal"
DEMANDE="$PRIVE/maj-demande"
mkdir -p "$PRIVE/nand"
# Une calculatrice, une fenetre : deux VM qui ecrivent le meme journal le
# detruiraient. Verrou tenu par ce script (descripteur 9) jusqu'a sa fin,
# accueil, mise a jour et Reinit. compris ; maj.sh le prend s'il est seul.
exec 9>>"$PRIVE/nand/$NAND.verrou"
if ! python3 "$HERE/scripts/verrou.py"; then
  echo "la calculatrice $NAND est deja ouverte dans une autre fenetre" >&2
  exit 5
fi
export EMU_G2_LINUX_VERROU="$NAND"
[ -n "${EMU_G2_LINUX_FRONT:-}" ] || make -s -C "$HERE/front"
[ -f "$APPARENCE/skins/Clavier_portrait.primeskin" ] \
  || python3 "$HERE/scripts/clavier.py" "$APPARENCE" >/dev/null

# la langue de la fenetre (menu Langue, sinon le bureau), pour les messages
# de maj.sh qu'elle montre
langue() {
  l=$(sed -n 's/^Language=//p' "$PRIVE/front.conf" 2>/dev/null | tail -1)
  case "$l" in
    3) echo fr ;;
    "") case "${LC_ALL:-${LANG:-}}" in fr*) echo fr ;; *) echo en ;; esac ;;
    *) echo en ;;
  esac
}

ANNONCE=
# Pas encore de calculatrice : la fenetre d'accueil demande le firmware.
while [ ! -f "$JOURNAL" ]; do
  rc=0
  "$FRONT" --welcome --hp "$APPARENCE" --conf "$PRIVE/front.conf" \
    --update "$DEMANDE" \
    --message "$ANNONCE" "$@" 9>&- || rc=$?
  [ $rc -eq 4 ] || exit $rc
  EMU_G2_LINUX_LANGUE=$(langue); export EMU_G2_LINUX_LANGUE
  ANNONCE=$("$HERE/scripts/maj.sh" --nand "$NAND" "$(cat "$DEMANDE")" -- \
    "$FRONT" --hp "$APPARENCE" --conf "$PRIVE/front.conf" \
    "$@" 2>&1 | tail -1)
  rm -f "$DEMANDE"
done

SHM=/dev/shm/Emu_G2_Linux-$$
QEMU=
RUN=
PONT=
RECOIT=
arreter() {
  # un envoi deja commence vers une vraie G2 (prime-arm-envoi) va a son terme
  if [ -n "$RECOIT" ]; then
    kill $RECOIT 2>/dev/null || true
    wait $RECOIT 2>/dev/null || true
  fi
  RECOIT=
  if [ -n "$PONT" ]; then
    kill $PONT 2>/dev/null || true
    wait $PONT 2>/dev/null || true
  fi
  PONT=
  if [ -n "$QEMU" ]; then
    EMU_G2_LINUX_RUN=$RUN timeout 5 python3 "$HERE/scripts/qmp.py" quit >/dev/null 2>&1 \
      || kill $QEMU 2>/dev/null || true
    wait $QEMU 2>/dev/null || true
  fi
  QEMU=
  rm -f "$SHM"
}
trap arreter EXIT

while :; do
  avant=$(readlink -f "$PRIVE/runs/dernier" 2>/dev/null || true)
  EMU_G2_LINUX_QEMU_ARGS="-no-shutdown \
   -object memory-backend-file,id=ddr,size=256M,mem-path=$SHM,share=on \
   -machine memory-backend=ddr ${EMU_G2_LINUX_QEMU_ARGS:-}" \
    "$HERE/scripts/run.sh" --headless --allow-reset --nand "$NAND" \
    > "$PRIVE/prime.log" 2>&1 &
  QEMU=$!

  RUN=$avant
  until [ "$RUN" != "$avant" ] && [ -S "$RUN/qtest.sock" ] && [ -S "$RUN/qmp.sock" ] \
        && [ -e "$SHM" ]; do
    kill -0 $QEMU 2>/dev/null || { cat "$PRIVE/prime.log" >&2; exit 1; }
    sleep 0.2
    RUN=$(readlink -f "$PRIVE/runs/dernier" 2>/dev/null || true)
  done

  if [ "${EMU_G2_LINUX_USB:-on}" != off ] \
     && [ -w /sys/kernel/config/usb_gadget/prime_emu_arm/UDC ]; then
    python3 "$HERE/scripts/pont-usb.py" "$RUN" >> "$PRIVE/pont-usb.log" 2>&1 9>&- &
    PONT=$!
    RELAIS=$(dirname -- "$FRONT")/prime-arm-recoit
    "$RELAIS" "$PRIVE/recu" >> "$PRIVE/recoit.log" 2>&1 9>&- &
    RECOIT=$!
    "$RELAIS" --vers-g2 "$PRIVE/recu" >> "$PRIVE/recoit.log" 2>&1 9>&- &
    RECOIT="$RECOIT $!"
  fi
  reinit=
  [ -f "$PRIVE/nand/$NAND-installe.journal" ] && reinit=--reset
  firmware=
  [ ! -s "$PRIVE/nand/$NAND.firmware" ] \
    || firmware=$(cat "$PRIVE/nand/$NAND.firmware")
  rc=0
  "$FRONT" --hp "$APPARENCE" --run "$RUN" --shm "$SHM" --conf "$PRIVE/front.conf" \
    --update "$DEMANDE" --firmware "$firmware" \
    --message "$ANNONCE" $reinit "$@" 9>&- || rc=$?
  arreter
  ANNONCE=
  case $rc in
    3)  # Calculatrice > Reinit. : la NAND comme a l'installation
      cp "$JOURNAL" "$PRIVE/nand/$NAND-avant-reinit.journal"
      cp "$PRIVE/nand/$NAND-installe.journal" "$JOURNAL"
      ;;
    4)  # Mise a jour : le dernier mot de maj.sh s'affiche au redemarrage
      EMU_G2_LINUX_LANGUE=$(langue); export EMU_G2_LINUX_LANGUE
      ANNONCE=$("$HERE/scripts/maj.sh" --nand "$NAND" "$(cat "$DEMANDE")" -- \
        "$FRONT" --hp "$APPARENCE" --conf "$PRIVE/front.conf" \
        "$@" 2>&1 | tail -1)
      rm -f "$DEMANDE"
      ;;
    *) exit $rc ;;
  esac
done
