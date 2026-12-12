#!/bin/sh
# Installe ou met a jour le firmware d'une NAND, comme sur une G2 : le
# programme de mise a jour HP recoit le paquet, verifie sa signature et ecrit
# la NAND. Applications et reglages restent ; on peut revenir a une version
# plus ancienne (scripts/passe.sh pour le detail).
#
#   scripts/maj.sh [--nand NOM] SOURCE [-- FACADE OPTIONS...]
#
# SOURCE : le zip du firmware G2 de HP, son HPPrime_OS.img, ou le dossier qui
# le contient (scripts/firmware.py). Emu_G2_Linux est fourni sans firmware :
# c'est l'utilisateur qui le telecharge chez Moravia (hpcalcs.com). Seul le firmware officiel
# passe : le programme HP refuse un paquet modifie, sans rien ecrire. VM
# arretee : refuse une NAND qu'un QEMU a ouverte, et de tourner dans le
# Flatpak, d'ou il ne verrait pas les QEMU de l'hote.
#
# Sans NAND NOM : calculatrice neuve, installee comme en usine par le
# programme HP du paquet. Avec une NAND : mise a jour par le programme HP de
# la version en place.
#
# La version s'inscrit dans NOM.firmware, que run.sh suit (une NAND d'avant
# sans NOM.firmware suit l'ancienne prive/fixture). La NAND d'avant une
# mise a jour est gardee dans NOM-avant-maj-<date>.journal. Calculatrice > Reinit. remet
# NOM-installe.journal : une installation neuve de la version ecrite, gardee
# dans le dossier du firmware (installe.journal).
#
# Statut : 0 fait, 1 refuse ou source invalide (NAND inchangee), 2
# abandonne (NAND remise). La derniere ligne dit quoi, pour la fenetre, dans
# sa langue (EMU_G2_LINUX_LANGUE, fr ou en, posee par prime.sh ; sinon celle
# du bureau).
set -eu

LANGUE=${EMU_G2_LINUX_LANGUE:-}
[ -n "$LANGUE" ] || case "${LC_ALL:-${LANG:-}}" in fr*) LANGUE=fr ;; *) LANGUE=en ;; esac
# t EN FR : le message dans la langue de la fenetre
t() {
  if [ "$LANGUE" = fr ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi
}

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# Les donnees (NAND, firmwares, executions, reglages) : prive/, ou
# EMU_G2_LINUX_DATA (l'AppImage : ~/.local/share/emu-g2-linux).
PRIVE=${EMU_G2_LINUX_DATA:-"$HERE/prive"}
NAND=usine
if [ "${1:-}" = "--nand" ]; then
  NAND=$2
  shift 2
fi
if [ "$#" -lt 1 ]; then
  sed -n 7p "$0" >&2
  exit 2
fi
SOURCE=$1
shift
[ "${1:-}" != "--" ] || shift

NANDS="$PRIVE/nand"
JOURNAL="$NANDS/$NAND.journal"
mkdir -p "$NANDS"
if [ -f /.flatpak-info ]; then
  t "in the Flatpak, the host's QEMUs are not seen: run it through flatpak-spawn --host" \
    "dans le Flatpak, les QEMU de l'hôte sont invisibles : lancer par flatpak-spawn --host"
  exit 1
fi
# le verrou de prime.sh, sauf s'il nous a lances en le tenant
if [ "${EMU_G2_LINUX_VERROU:-}" != "$NAND" ]; then
  exec 9>>"$NANDS/$NAND.verrou"
  if ! python3 "$HERE/scripts/verrou.py"; then
    t "the calculator $NAND is open: close its window" \
      "la calculatrice $NAND est ouverte : fermer sa fenêtre"
    exit 1
  fi
fi
NEUVE=0
[ -f "$JOURNAL" ] || NEUVE=1
if [ $NEUVE -eq 0 ] \
   && pgrep -f "qemu-system-arm .*stock-overlay=$JOURNAL( |\$)" >/dev/null; then
  t "the NAND $NAND is open in a QEMU: close the emulator" \
    "la NAND $NAND est ouverte par un QEMU : fermer l'émulateur"
  exit 1
fi

# La version en place
if [ -s "$NANDS/$NAND.firmware" ]; then
  ANCIEN="$PRIVE/firmwares/$(cat "$NANDS/$NAND.firmware")"
else
  ANCIEN="$PRIVE/fixture"
fi
VERSION=$(python3 -I "$HERE/scripts/firmware.py" "$SOURCE" 2>&1) \
  || { echo "$VERSION" | tail -1; exit 1; }
DOSSIER="$PRIVE/firmwares/$VERSION"

# Un dossier de firmware qu'aucune NAND ne suit et jamais installe : rien a
# garder.
nettoyer() {
  [ ! -f "$DOSSIER/installe.journal" ] || return 0
  grep -qsx "$VERSION" "$NANDS"/*.firmware && return 0
  rm -rf "$DOSSIER"
}
# run.sh endort le vCPU dans la boucle de repos des versions qu'il connait.
REPOS=
sha=$(sha256sum "$DOSSIER/HPPrime.img" | cut -c1-64)
grep -q "$sha" "$HERE/scripts/run.sh" \
  || REPOS=$(t "; idle loop unknown for this version: with the USB cable plugged in, the VM takes a whole core" \
      " ; boucle de repos inconnue pour cette version : câble USB branché, la VM prend un cœur entier")
version_ecrite() {
  echo "$VERSION" > "$NANDS/$NAND.firmware"
}

if [ $NEUVE -eq 1 ]; then
  version_ecrite
  rc=0
  "$HERE/scripts/passe.sh" "$NAND" "$DOSSIER/HPPrime_OS.img" -- "$@" || rc=$?
  if [ $rc -ne 0 ]; then
    rm -f "$JOURNAL" "$NANDS/$NAND.firmware"
    nettoyer
    if [ $rc -eq 1 ]; then
      t "package refused by the update program: only the official firmware installs" \
        "paquet refusé par le programme de mise à jour : seul le firmware officiel s'installe"
    else
      t "installation abandoned" "installation abandonnée"
    fi
    exit $rc
  fi
  [ -f "$DOSSIER/installe.journal" ] || cp "$JOURNAL" "$DOSSIER/installe.journal"
  cp "$JOURNAL" "$NANDS/$NAND-installe.journal"
  t "firmware $VERSION installed in a new calculator$REPOS" \
    "firmware $VERSION installé dans une calculatrice neuve$REPOS"
  exit 0
fi

date=$(date +%Y%m%d-%H%M%S)
SAUVE="$NANDS/$NAND-avant-maj-$date"
cp "$JOURNAL" "$SAUVE.journal"
[ ! -f "$NANDS/$NAND.firmware" ] || cp "$NANDS/$NAND.firmware" "$SAUVE.firmware"

rc=0
"$HERE/scripts/passe.sh" "$NAND" "$DOSSIER/HPPrime_OS.img" -- "$@" || rc=$?
if [ $rc -ne 0 ]; then
  # refus : HP n'a rien ecrit, la copie est de trop ; abandon : la remettre
  [ $rc -eq 1 ] || cp "$SAUVE.journal" "$JOURNAL"
  rm -f "$SAUVE.journal" "$SAUVE.firmware"
  nettoyer
  if [ $rc -eq 1 ]; then
    t "package refused by the update program (only the official firmware installs): NAND unchanged" \
      "paquet refusé par le programme de mise à jour (seul le firmware officiel s'installe) : NAND inchangée"
  else
    t "update abandoned: NAND put back as before" \
      "mise à jour abandonnée : NAND remise comme avant"
  fi
  exit $rc
fi

# La version est ecrite : Reinit. n'a plus de NAND d'usine tant que la sienne
# n'est pas la.
if [ -f "$NANDS/$NAND-installe.journal" ] && [ ! -f "$ANCIEN/installe.journal" ]; then
  mv "$NANDS/$NAND-installe.journal" "$ANCIEN/installe.journal"
fi
rm -f "$NANDS/$NAND-installe.journal"
version_ecrite

if [ ! -f "$DOSSIER/installe.journal" ]; then
  NEUVE=maj-neuve-$$
  echo "$VERSION" > "$NANDS/$NEUVE.firmware"
  "$HERE/scripts/install.sh" "$NEUVE" >/dev/null
  mv "$NANDS/$NEUVE-installe.journal" "$DOSSIER/installe.journal"
  rm -f "$NANDS/$NEUVE.journal" "$NANDS/$NEUVE.firmware"
fi
cp "$DOSSIER/installe.journal" "$NANDS/$NAND-installe.journal"
t "firmware $VERSION installed; NAND from before: $(basename "$SAUVE").journal$REPOS" \
  "firmware $VERSION installé ; NAND d'avant : $(basename "$SAUVE").journal$REPOS"
