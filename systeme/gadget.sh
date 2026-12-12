#!/bin/sh
# prime_emu_arm : le peripherique USB virtuel de la G2 (gadget configfs sur
# dummy_hcd). Root le prepare au demarrage, vide, et le confie a
# l'utilisateur : le pont (scripts/pont-usb.py) le decrit avec ce que la G2
# de la VM annonce, puis le branche et le debranche. Le PC le voit alors
# comme une G2 sur un vrai bus USB (usbhid, udev/70-hp-prime.rules de
# Driver_usb_hp_prime). Installe dans /usr/local/lib/prime-emu-arm par
# systeme/installer.sh, lance par prime-emu-arm-gadget@UTILISATEUR.service.
#
#   gadget.sh start UTILISATEUR | stop
set -eu

G=/sys/kernel/config/usb_gadget/prime_emu_arm
case "${1:-}" in
start)
  u=${2:?utilisateur}
  modprobe dummy_hcd
  modprobe libcomposite
  modprobe usb_f_hid
  mountpoint -q /sys/kernel/config || mount -t configfs none /sys/kernel/config
  mkdir -p "$G/strings/0x409" "$G/configs/c.1/strings/0x409" "$G/functions/hid.g2"
  chown -R -h "$u" "$G"
  ;;
stop)
  [ -d "$G" ] || exit 0
  echo > "$G/UDC" 2>/dev/null || true
  rm -f "$G/configs/c.1/hid.g2"
  rmdir "$G/configs/c.1/strings/0x409" "$G/configs/c.1" "$G/functions/hid.g2" \
        "$G/strings/0x409" "$G" 2>/dev/null || true
  ;;
*)
  echo "usage : $0 start UTILISATEUR | stop" >&2
  exit 2
  ;;
esac
