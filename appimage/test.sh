#!/bin/sh
# Starts the AppImage in several distributions (docker), old and new, as
# CK_Linux's workflow does in GitHub: smoke.sh in each one.
#
#   test.sh Emu_G2_Linux-*-x86_64.AppImage [FIRMWARE.zip] [IMAGE...]
#
# With HP's firmware zip (on this PC only: it goes into the containers by a
# read-only volume, never into git nor a CI), each distribution installs it
# and starts the calculator; the screens are kept in $WORK/test/ (OUT=...).
# The images: those below by default (Python 3.7 or later, as the AppImage
# needs). A summary at the end; exit 1 if one failed.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
[ $# -ge 1 ] || { sed -n 5p "$0" >&2; exit 2; }
app=$(readlink -f "$1")
shift
zip=
case ${1:-} in
*.zip|*.img) zip=$(readlink -f "$1"); shift ;;
esac
[ $# -gt 0 ] || set -- ubuntu:20.04 debian:11 ubuntu:22.04 rockylinux:9 \
    ubuntu:24.04 debian:13 fedora:latest archlinux:latest \
    opensuse/tumbleweed
OUT=${OUT:-$(readlink -f "$repo/prive")/appimage/test}
mkdir -p "$OUT"

ok="" ko=""
for image in "$@"; do
    log=$OUT/$(echo "$image" | tr '/:' '__').log
    set -- --rm --shm-size=1g -v "$here/smoke.sh:/smoke.sh:ro" \
        -v "$app:/app/$(basename "$app"):ro" -v "$OUT:/out" \
        -e OWNER="$(id -u):$(id -g)"
    zarg=
    if [ -n "$zip" ]; then
        set -- "$@" -v "$zip:/firmware/$(basename "$zip"):ro"
        zarg=/firmware/$(basename "$zip")
    fi
    if docker run "$@" "$image" sh /smoke.sh "/app/$(basename "$app")" \
        $zarg >"$log" 2>&1; then
        ok="$ok $image"
        echo "OK      $image"
    else
        ko="$ko $image"
        echo "FAILED  $image ($log)"
        tail -n 15 "$log" | sed 's/^/        /'
    fi
done
echo
echo "OK:${ok:- none}"
echo "FAILED:${ko:- none}"
[ -z "$ko" ]
