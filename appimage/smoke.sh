#!/bin/sh
# Starts Emu_G2_Linux's AppImage in a distribution's container, as root,
# under Xvfb (no GPU: SDL's software renderer), as smoke.sh of CK_Linux
# does. Run by test.sh in each distribution, never on the PC itself.
#
#   smoke.sh Emu_G2_Linux-*-x86_64.AppImage [FIRMWARE.zip]
#
# Without a firmware: the welcome window (no calculator yet) must still be
# up after 15 s. With HP's firmware (on this PC only, never in git nor in a
# CI): --update installs it in a new calculator through HP's update
# program, then the calculator starts and its screen is captured
# (/out/<distribution>.bmp and -ecran.bmp when /out is mounted): the
# calculator's own screen must not be black.
# The container needs --shm-size of 512 MB or more: the calculator's 256 MB
# of memory are a file of /dev/shm.
set -eu

app=$(readlink -f "$1")
zip=${2:-}
[ -f "$app" ] || { echo "smoke.sh: no $1" >&2; exit 2; }
. /etc/os-release
echo "== $PRETTY_NAME"

# a release moved to the archives (Debian 11 since 2026, Ubuntu's old ones)
apt_archive() {
    for f in /etc/apt/sources.list /etc/apt/sources.list.d/*; do
        [ -f "$f" ] && sed -i \
            -e 's|//[a-z.]*debian.org/debian-security|//archive.debian.org/debian-security|' \
            -e 's|//deb.debian.org/debian|//archive.debian.org/debian|' \
            -e 's|//[a-z.]*archive.ubuntu.com|//old-releases.ubuntu.com|' \
            -e 's|//security.ubuntu.com|//old-releases.ubuntu.com|' \
            -e '/^deb .*-updates/d' "$f"
    done
    apt-get update -qq -o Acquire::Check-Valid-Until=false
}

if command -v apt-get >/dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    pkgs="xvfb fontconfig fonts-dejavu-core python3 procps"
    # shellcheck disable=SC2086
    { apt-get update -qq &&
        apt-get install -y -qq --no-install-recommends $pkgs >/dev/null; } ||
        { apt_archive &&
          apt-get install -y -qq --no-install-recommends $pkgs >/dev/null; }
elif command -v dnf >/dev/null; then
    dnf install -y -q xorg-x11-server-Xvfb fontconfig dejavu-sans-fonts \
        python3 procps-ng >/dev/null
elif command -v zypper >/dev/null; then
    zypper -n -q install xorg-x11-server-Xvfb fontconfig dejavu-fonts \
        python3 procps >/dev/null
elif command -v pacman >/dev/null; then
    pacman -Sy --noconfirm -q xorg-server-xvfb fontconfig ttf-dejavu \
        python procps-ng >/dev/null
else
    echo "smoke.sh: no package tool known" >&2
    exit 2
fi
echo "sans-serif: $(fc-match -f '%{file}' sans-serif)"
echo "python3: $(python3 -V 2>&1)"

Xvfb :99 -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 &
xpid=$!
sleep 2

export HOME=/tmp/smoke-home DISPLAY=:99 APPIMAGE_EXTRACT_AND_RUN=1
rm -rf "$HOME"
mkdir -p "$HOME"
cd "$HOME"
log=$HOME/.local/share/emu-g2-linux/emu-g2-linux.log
fail() { echo "FAILED: $*"; kill "$xpid" 2>/dev/null || true; exit 1; }

# 1. no firmware: the welcome window
set +e
timeout 15 "$app" </dev/null >out.txt 2>&1
r=$?
set -e
echo "-- welcome: exit $r (124: still running when stopped)"
cat out.txt
[ -f "$log" ] && { echo "-- log"; cat "$log"; }
[ $r = 124 ] || fail "the welcome window ended ($r)"
if grep -E 'SDL: |cannot|menu font|usage:' out.txt "$log" 2>/dev/null; then
    fail "see the output"
fi
pkill -f prime-arm-front 2>/dev/null || true

# 2. HP's firmware: installed, then the calculator's screen
if [ -n "$zip" ]; then
    zip=$(readlink -f "$zip")
    set +e
    timeout 600 "$app" --update "$zip" </dev/null >maj.txt 2>&1
    r=$?
    set -e
    echo "-- --update: exit $r"
    tail -n 3 maj.txt
    [ $r = 0 ] || fail "the firmware was not installed"
    tail -n 1 maj.txt | grep -q installe || fail "no installation"

    # open: neither a second window nor an update touches its memory
    "$app" </dev/null >first.txt 2>&1 &
    apid=$!
    n=0
    until pgrep -x prime-arm-front >/dev/null; do
        kill -0 $apid 2>/dev/null || fail "the calculator ended"
        [ $n -lt 60 ] || fail "no window after $n s"
        sleep 1
        n=$((n + 1))
    done
    sleep 10
    if timeout 20 "$app" </dev/null >second.txt 2>&1; then
        fail "a second window on the same calculator"
    fi
    grep -q 'already open' second.txt || fail "second window: $(cat second.txt)"
    if timeout 60 "$app" --update "$zip" </dev/null >maj2.txt 2>&1; then
        fail "an update of an open calculator"
    fi
    grep -q -e 'is open' -e 'est ouverte' maj2.txt || fail "update while open: $(cat maj2.txt)"
    [ "$(pgrep -xc qemu-system-arm)" = 1 ] || fail "not one QEMU"
    echo "-- open: a second window and an update are refused"
    pkill -x prime-arm-front || fail "no window to close"
    n=0
    while kill -0 $apid 2>/dev/null && [ $n -lt 40 ]; do
        sleep 1
        n=$((n + 1))
    done
    [ $n -lt 40 ] || fail "still there 40 s after closing"
    ! pgrep -x qemu-system-arm >/dev/null || fail "QEMU is still running"
    echo "-- closed in $n s"

    shot=$HOME/shot.bmp
    screen=$HOME/screen.bmp
    set +e
    timeout 180 "$app" --shot "$shot" \
        --seconds 18 --screen "$screen" </dev/null >run.txt 2>&1
    r=$?
    set -e
    echo "-- calculator: exit $r"
    tail -n 5 run.txt
    echo "-- log"
    tail -n 25 "$log"
    [ -s "$screen" ] || fail "no screen captured (dark, or no calculator)"
    # the calculator's own screen, not all black: the firmware has drawn
    # (a new G2's welcome screen turns off after 30 s: the shot is at 18)
    python3 - "$screen" <<'PY' || fail "the screen stayed black"
import sys
b = open(sys.argv[1], "rb").read()
off = int.from_bytes(b[10:14], "little")
px = b[off:]
lit = sum(1 for i in range(0, len(px) - 3, 4 * 97) if any(px[i:i + 3]))
print("lit samples:", lit)
sys.exit(lit < 50)
PY
    if [ -d /out ]; then
        cp "$shot" "/out/$ID-${VERSION_ID:-rolling}.bmp"
        cp "$screen" "/out/$ID-${VERSION_ID:-rolling}-ecran.bmp"
        [ -z "${OWNER:-}" ] || chown "$OWNER" /out/*.bmp
    fi
fi

kill "$xpid" 2>/dev/null || true
echo "OK: $PRETTY_NAME"
