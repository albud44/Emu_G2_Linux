#!/bin/sh
# Fait passer un paquet officiel par le programme de mise a jour HP d'origine
# (bootloader.img, celui du firmware de la NAND), dans la VM : il verifie la
# signature du paquet, puis ecrit prive/nand/NOM.journal. Il refuse un paquet
# modifie (ecran « Error in update ») sans rien ecrire : c'est ainsi que le
# refus se voit d'ici, la reponse USB etant la meme dans les deux cas.
#
#   scripts/passe.sh NOM PAQUET [-- FACADE OPTIONS...]
#
# Avec FACADE (prime-arm-front et ses options), l'ecran du programme HP se
# voit dans la fenetre ; la fermer abandonne.
# Statut : 0 ecrit, 1 refuse par HP (rien d'ecrit), 2 abandonne ou echec.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# Les donnees (NAND, firmwares, executions, reglages) : prive/, ou
# EMU_G2_LINUX_DATA (l'AppImage : ~/.local/share/emu-g2-linux).
PRIVE=${EMU_G2_LINUX_DATA:-"$HERE/prive"}
NOM=$1
PAQUET=$2
shift 2
[ "${1:-}" != "--" ] || shift
JOURNAL="$PRIVE/nand/$NOM.journal"
# Le programme HP ecrit moins de 3 s apres la fin de l'envoi.
DELAI=30

SHM=/dev/shm/Emu_G2_Linux-passe-$$
if [ "$#" -gt 0 ]; then
  EMU_G2_LINUX_QEMU_ARGS="-object memory-backend-file,id=ddr,size=256M,mem-path=$SHM,share=on \
   -machine memory-backend=ddr ${EMU_G2_LINUX_QEMU_ARGS:-}"
  export EMU_G2_LINUX_QEMU_ARGS
fi
avant=$(readlink -f "$PRIVE/runs/dernier" 2>/dev/null || true)
"$HERE/scripts/run.sh" --headless --bootloader --nand "$NOM" \
  >"$PRIVE/passe.log" 2>&1 9>&- &       # 9 : le verrou reste a maj.sh
QEMU=$!
FENETRE=
fin() {
  kill $QEMU 2>/dev/null || true
  [ -z "$FENETRE" ] || wait $FENETRE 2>/dev/null || true
  rm -f "$SHM"
}
trap fin EXIT
RUN=$avant
until [ "$RUN" != "$avant" ] && [ -S "$RUN/usb.sock" ] && [ -S "$RUN/qmp.sock" ]; do
  kill -0 $QEMU 2>/dev/null || exit 2
  sleep 0.2
  RUN=$(readlink -f "$PRIVE/runs/dernier" 2>/dev/null || true)
done
if [ "$#" -gt 0 ]; then
  until [ -e "$SHM" ]; do sleep 0.1; done
  facade=$1
  shift
  ( "$facade" --run "$RUN" --shm "$SHM" "$@" 9>&- || true
    kill $QEMU 2>/dev/null || true ) &
  FENETRE=$!
fi

debut=$(stat -c %s "$JOURNAL" 2>/dev/null || echo 0)
python3 "$HERE/scripts/paquet.py" "$RUN/usb.sock" "$PAQUET" 2>>"$PRIVE/passe.log" || exit 2

# Ecrit : le journal a grossi puis ne bouge plus. Refuse : il ne bouge pas.
taille=$debut
n=0
while [ $n -lt $DELAI ]; do
  sleep 1
  n=$((n + 1))
  kill -0 $QEMU 2>/dev/null || exit 2
  nouvelle=$(stat -c %s "$JOURNAL" 2>/dev/null || echo 0)
  if [ "$nouvelle" -gt "$debut" ] && [ "$nouvelle" -eq "$taille" ]; then
    [ -z "$FENETRE" ] || sleep 2        # le temps de voir « Update Complete »
    exit 0
  fi
  taille=$nouvelle
done
exit 1
