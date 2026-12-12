#!/bin/sh
# Le lien USB de prime_emu_arm, une fois, avec sudo :
#   sudo systeme/installer.sh
# - le service qui prepare au demarrage le peripherique USB virtuel de la G2
#   et le confie a l'utilisateur qui lance la commande (systeme/gadget.sh,
#   copie dans /usr/local/lib/prime-emu-arm : root n'execute rien de
#   Nextcloud) ;
# - udev/71-prime-emu-arm.rules : /dev/hidg* pour la session ;
# - retire la voie uhid essayee le 2026-10-30 (chargement du module uhid).
# Decision de l'utilisateur du 2026-10-30. Desinstaller :
#   sudo systeme/installer.sh --retirer
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
U=${SUDO_USER:?lancer avec sudo depuis la session de l utilisateur}
SERVICE="prime-emu-arm-gadget@$U.service"

if [ "${1:-}" = "--retirer" ]; then
  systemctl disable --now "$SERVICE" || true
  rm -f /etc/systemd/system/prime-emu-arm-gadget@.service \
        /etc/udev/rules.d/71-prime-emu-arm.rules
  rm -rf /usr/local/lib/prime-emu-arm
  systemctl daemon-reload
  udevadm control --reload
  exit 0
fi

install -D -m 755 "$HERE/systeme/gadget.sh" /usr/local/lib/prime-emu-arm/gadget.sh
install -m 644 "$HERE/systeme/prime-emu-arm-gadget@.service" /etc/systemd/system/
install -m 644 "$HERE/udev/71-prime-emu-arm.rules" /etc/udev/rules.d/
rm -f /etc/modules-load.d/uhid.conf
udevadm control --reload
systemctl daemon-reload
systemctl enable --now "$SERVICE"
echo "gadget pret : $(ls -ld /sys/kernel/config/usb_gadget/prime_emu_arm)"
