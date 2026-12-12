#!/bin/sh
# Builds Emu_G2_Linux's AppImage, as CK_Linux's is built
# (its copy in ck-linux/CK_Linux/appimage/build.sh, whose fetch and deps
# steps it runs: SDL2, SDL2_image, SDL2_ttf, libpng and zlib, static). Its
# four programs need of the system only the C library: QEMU is linked
# statically (GLib, pixman, libfdt and glibc in it), prime-arm-front against
# the static SDL, prime-arm-envoi and prime-arm-recoit (ck-linux's code:
# the USB link's sending, the Envoi key's relay) against the static zlib,
# all with the glibc of Debian 11 (2.31), where they are built: they run
# there and on the distributions after it. Python 3
# (3.7 or later) must be on the system: the scripts that install the
# firmware, and the USB bridge, are Python. The USB link's root part
# (systeme/, udev/ and CK_Linux's 70-hp-prime.rules) is installed by the
# AppRun, when the user says so.
#
#   build.sh prepare  on the host: the patched QEMU tree (qemu/build.sh),
#                     the skins (scripts/clavier.py), Lefony's three
#                     Python files, the sources of SDL & co (CK's fetch)
#   build.sh docker   in Debian 11 (docker): the libraries, QEMU, the front
#                     and the AppDir (STEPS, by default deps qemu front
#                     appdir; deps is skipped when they are built)
#   build.sh pack     on the host: the AppImage and its source archive
#   build.sh all      the three
#
# WORK: prive/appimage by default (out of Nextcloud). The version is the
# VERSION file's; with changes not committed, the date, the commit and
# "modifie" are added. Nothing of HP goes in: no firmware, no skin, font or
# text of HP's emulator.
#
# From the source archive that pack writes, the same commands: its qemu-src,
# lefony and ck-linux folders stand for the clones (WORK: build/).
set -eu

here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
# the source archive has what the clones give
archive=0
[ -f "$repo/qemu-src/.upstream-commit" ] && archive=1
if [ $archive = 1 ]; then
    ckapp=${CK_APPIMAGE:-"$repo/ck-linux/CK_Linux/appimage"}
    WORK=${WORK:-$repo/build}
else
    ckapp=${CK_APPIMAGE:-"$repo/ck-linux/CK_Linux/appimage"}
fi
WORK=${WORK:-$(readlink -f "$repo/prive")/appimage}
IMAGE=${IMAGE:-debian:11}
CK_FILES="usbprot msg hid store prog util labels log zip"
jobs=$(nproc 2>/dev/null || echo 2)
export WORK

die() { echo "build.sh: $*" >&2; exit 1; }

# ---- on the host -----------------------------------------------------------

prepare() {
    mkdir -p "$WORK"
    [ -x "$ckapp/build.sh" ] || die "no $ckapp/build.sh (CK_APPIMAGE=...)"
    "$ckapp/build.sh" fetch

    if [ $archive = 1 ]; then
        rm -rf "$WORK/qemu-src" "$WORK/lefony" "$WORK/apparence"
        cp -R "$repo/qemu-src" "$repo/lefony" "$WORK/"
        python3 "$repo/scripts/clavier.py" "$WORK/apparence" >/dev/null
        rm -f "$WORK/apparence/docs"
        echo "prepare: from the source archive"
        return
    fi

    # QEMU as qemu/build.sh leaves it: v11.1.1, Lefony's patches, ours
    "$repo/qemu/build.sh" >/dev/null
    src=$(readlink -f "$repo/prive/qemu/src")
    rm -rf "$WORK/qemu-src"
    mkdir -p "$WORK/qemu-src"
    tar -C "$src" --exclude=.git --exclude=__pycache__ -cf - . | tar -C "$WORK/qemu-src" -xf -
    git -C "$src" rev-parse HEAD >"$WORK/qemu-src/.upstream-commit"
    echo "prepare: QEMU tree"

    # the skins drawn as the Android app draws them, without the link to
    # HP's help
    rm -rf "$WORK/apparence"
    python3 "$repo/scripts/clavier.py" "$WORK/apparence" >/dev/null
    rm -f "$WORK/apparence/docs"
    echo "prepare: skins"

    # Lefony's host files the scripts import (GPL-3.0-or-later)
    LEFONY_ROOT=$repo
    . "$repo/scripts/lefony.sh"
    l=$WORK/lefony
    rm -rf "$l"
    mkdir -p "$l/vm" "$l/scripts" "$l/LICENSES"
    cp "$LEFONY/vm/hp_prime_stock_update.py" "$LEFONY/vm/prime_usb_host.py" "$l/vm/"
    cp "$LEFONY/scripts/prepare_hp_prime_stock_fixture.py" "$l/scripts/"
    cp "$LEFONY/LICENSE.md" "$l/"
    cp "$LEFONY/LICENSES/GPL-3.0-or-later.txt" "$l/LICENSES/"
    git -C "$LEFONY" rev-parse HEAD >"$l/COMMIT"
    echo "prepare: Lefony's files"
}

docker_build() {
    [ -d "$WORK/qemu-src" ] || die "no $WORK/qemu-src: build.sh prepare first"
    docker run --rm \
        -v "$repo:/src:ro" -v "$(readlink -f "$ckapp/../..")":/ck:ro \
        -v "$WORK:/work" -e WORK=/work -e OWNER="$(id -u):$(id -g)" \
        -e CK_APPIMAGE=/ck/CK_Linux/appimage \
        -e STEPS="${STEPS:-deps qemu front appdir}" \
        "$IMAGE" sh -euc '
        export DEBIAN_FRONTEND=noninteractive
        # Debian 11 is in the archives since 2026 (as smoke.sh of CK_Linux)
        for f in /etc/apt/sources.list /etc/apt/sources.list.d/*; do
            [ -f "$f" ] || continue
            sed -i \
                -e "s|//[a-z.]*debian.org/debian-security|//archive.debian.org/debian-security|" \
                -e "s|//deb.debian.org/debian|//archive.debian.org/debian|" \
                -e "/^deb .*-updates/d" "$f"
        done
        apt-get update -qq -o Acquire::Check-Valid-Until=false
        apt-get install -y -qq --no-install-recommends \
            build-essential pkg-config binutils file ca-certificates git \
            python3 python3-venv python3-pip ninja-build clang \
            libglib2.0-dev libpixman-1-dev libfdt-dev zlib1g-dev \
            libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
            libxi-dev libxinerama-dev libxxf86vm-dev libxss-dev \
            libxfixes-dev libxkbcommon-dev libegl1-mesa-dev libgl1-mesa-dev \
            libgles2-mesa-dev libdbus-1-dev libffi-dev libexpat1-dev \
            xz-utils >/dev/null
        # QEMU reads its build options with tomli below Python 3.11
        python3 -c "import tomli" 2>/dev/null ||
            pip3 install -q "tomli<2.1"
        trap "chown -R \$OWNER /work" EXIT
        # the sources and notices of what Debian gives linked in QEMU
        # (GLib and glibc are LGPL)
        for f in /etc/apt/sources.list /etc/apt/sources.list.d/*.list; do
            if [ -f "$f" ]; then sed -n "s/^deb /deb-src /p" "$f"; fi
        done >/tmp/src.list
        mv /tmp/src.list /etc/apt/sources.list.d/zz-src.list
        apt-get update -qq -o Acquire::Check-Valid-Until=false
        rm -rf /work/debian-src /work/notices-debian
        mkdir -p /work/debian-src /work/notices-debian
        for p in libglib2.0-dev libc6-dev libpixman-1-dev libfdt-dev \
                 libpcre3-dev zlib1g-dev; do
            s=$(dpkg-query -W -f "\${source:Package}=\${source:Version}" $p)
            (cd /work/debian-src &&
                apt-get source -qq --download-only "$s" >/dev/null)
            cp /usr/share/doc/$p/copyright /work/notices-debian/$p.txt
            echo "debian-src: $s"
        done
        /src/appimage/build.sh $STEPS'
}

pack() {
    a=$WORK/AppDir
    [ -x "$a/usr/bin/qemu-system-arm" ] || die "no $a: build.sh docker first"
    VERSION=$(cat "$repo/VERSION")
    if [ $archive = 1 ]; then
        commit=$(cat "$repo/COMMIT")
    else
        commit=$(git -C "$repo" rev-parse --short HEAD)
        if [ -n "$(git -C "$repo" status --porcelain)" ]; then
            commit=$commit-modifie
            VERSION=$VERSION-$(date -u +%Y%m%d)-$commit
        fi
    fi
    echo "$commit" >"$a/usr/share/emu-g2-linux/COMMIT"
    out=$WORK/Emu_G2_Linux-$VERSION-x86_64.AppImage
    dl=$WORK/dl
    chmod 755 "$dl/appimagetool-x86_64.AppImage"
    rm -f "$out"
    APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 VERSION=$VERSION \
        "$dl/appimagetool-x86_64.AppImage" --no-appstream \
        --runtime-file "$dl/runtime-x86_64" "$a" "$out" >/dev/null
    echo "$out"

    [ $archive = 0 ] || return 0
    # The corresponding source (GPL): this repository at its commit, with
    # what is not committed yet, QEMU's tree as it was built, the Debian
    # sources linked in it. Not the notes and tools of the firmware's study,
    # which build nothing
    s=Emu_G2_Linux-$VERSION-source
    (
        # relative names only, in WORK: a removal never leaves it
        cd "$WORK"
        rm -rf "./Emu_G2_Linux-$VERSION-source" "./$s.tar.xz"
        mkdir -p "$s/qemu-src"
        git -C "$repo" ls-files -z --cached --others --exclude-standard -- \
            . $(sed 's/^/:!/' "$repo/scripts/hors_public.txt") |
            (cd "$repo" && xargs -0 tar -cf -) | tar -C "$s" -xf -
        tar -C qemu-src --exclude=__pycache__ -cf - . | tar -C "$s/qemu-src" -xf -
        cp -R lefony "$s/lefony"
        cp -R debian-src "$s/debian-src"
        echo "$commit" >"$s/COMMIT"
        tar --owner=0 --group=0 --numeric-owner -cJf "$s.tar.xz" "$s"
        rm -rf "./Emu_G2_Linux-$VERSION-source"
    )
    echo "$WORK/$s.tar.xz"
}

# ---- in the container ------------------------------------------------------

deps() {
    # already built (remove $WORK/deps to build them again)
    if [ -f "$WORK/deps/lib/libSDL2.a" ] && [ -f "$WORK/deps/lib/libSDL2_ttf.a" ] &&
        [ -f "$WORK/deps/lib/libSDL2_image.a" ]; then
        echo "deps: already built"
        return
    fi
    "$CK_APPIMAGE/build.sh" deps
}

qemu() {
    b=$WORK/qemu-build
    rm -rf "$b"
    mkdir -p "$b"
    # system emulation of ARM only, static, nothing but what the G2's
    # machine needs: no display of its own (prime-arm-front draws), no
    # network, no tools. Clang: QEMU 11 wants GCC 10.4, Debian 11 has 10.2
    (cd "$b" && "$WORK/qemu-src/configure" --cc=clang --target-list=arm-softmmu \
        --static --without-default-features --disable-werror --disable-docs \
        --disable-tools --enable-fdt=system --enable-pixman \
        >configure.out 2>&1) || { tail -n 40 "$b/configure.out"; exit 1; }
    ninja -C "$b" -j"$jobs" qemu-system-arm >"$b/ninja.out" 2>&1 ||
        { tail -n 40 "$b/ninja.out"; exit 1; }
    need=$(LC_ALL=C readelf -d "$b/qemu-system-arm" |
        sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
    [ -z "$need" ] || die "qemu-system-arm needs $need"
    echo "qemu: static"
}

front() {
    o=$WORK/out
    mkdir -p "$o"
    export PKG_CONFIG_LIBDIR="$WORK/deps/lib/pkgconfig"
    make -C /src/front -B OUT="$o" \
        CFLAGS="-O2 -std=gnu11 -D_GNU_SOURCE -Wall -Wextra $(pkg-config --cflags sdl2 SDL2_image SDL2_ttf)" \
        LDLIBS="$(pkg-config --static --libs SDL2_image SDL2_ttf sdl2 libpng)" \
        "$o/prime-arm-front"
    # the sending of dropped files: ck-linux's code, the static zlib
    make -C /src/front -B OUT="$o" CK=/ck/CK_Linux/src \
        LDFLAGS="-L$WORK/deps/lib" "$o/prime-arm-envoi" "$o/prime-arm-recoit"
    for bin in "$o/prime-arm-front" "$o/prime-arm-envoi" "$o/prime-arm-recoit"; do
        need=$(LC_ALL=C readelf -d "$bin" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
        for n in $need; do
            case $n in
            libc.so.*|libm.so.*|libpthread.so.*|libdl.so.*|librt.so.*|ld-linux*) ;;
            *) die "$bin needs $n" ;;
            esac
        done
        glibc=$(objdump -T "$bin" | sed -n 's/.*GLIBC_\([0-9.]*\).*/\1/p' |
                sort -t. -k1,1n -k2,2n -k3,3n | tail -n 1)
        echo "front: $(basename "$bin") needs $(printf "%s " $need)- glibc $glibc or later"
    done
}

appdir() {
    a=$WORK/AppDir
    d=$a/usr/share/emu-g2-linux
    rm -rf "$a"
    mkdir -p "$a/usr/bin" "$d/scripts" "$a/usr/share/applications" \
        "$a/usr/share/icons/hicolor/scalable/apps" \
        "$a/usr/share/icons/hicolor/256x256/apps"
    cp "$WORK/qemu-build/qemu-system-arm" "$WORK/out/prime-arm-front" \
        "$WORK/out/prime-arm-envoi" "$WORK/out/prime-arm-recoit" "$a/usr/bin/"
    strip "$a/usr/bin/qemu-system-arm" "$a/usr/bin/prime-arm-front" \
        "$a/usr/bin/prime-arm-envoi" "$a/usr/bin/prime-arm-recoit"
    for f in prime.sh run.sh maj.sh passe.sh install.sh firmware.py \
             paquet.py qmp.py pont-usb.py verrou.py; do
        cp "/src/scripts/$f" "$d/scripts/"
    done
    # the USB link's root part, installed by the AppRun when asked
    mkdir -p "$d/systeme" "$d/udev"
    cp /src/systeme/gadget.sh /src/systeme/prime-emu-arm-gadget@.service "$d/systeme/"
    cp /src/udev/71-prime-emu-arm.rules /ck/udev/70-hp-prime.rules "$d/udev/"
    cp -R "$WORK/apparence" "$WORK/lefony" "$d/"
    cp /src/LICENSE /src/VERSION "$d/"
    # the notices of the libraries linked in
    mkdir -p "$d/notices"
    cp "$WORK"/notices-debian/*.txt "$d/notices/"
    for f in SDL2-2.32.10/LICENSE.txt SDL2_image-2.8.12/LICENSE.txt \
             SDL2_ttf-2.24.0/LICENSE.txt libpng-1.6.59/LICENSE \
             SDL2_ttf-2.24.0/external/freetype/LICENSE.TXT \
             SDL2_ttf-2.24.0/external/freetype/docs/FTL.TXT; do
        tar -xOf "$WORK/dl/${f%%/*}.tar.gz" "$f" \
            >"$d/notices/$(echo "${f%.[Tt][Xx][Tt]}" | tr / -).txt"
    done
    cp /src/appimage/LISEZMOI.txt "$d/"
    cp "$WORK/qemu-src/COPYING" "$d/QEMU-COPYING"
    cp "$WORK/qemu-src/.upstream-commit" "$d/QEMU-COMMIT"
    cp /src/appimage/AppRun "$a/AppRun"
    chmod 755 "$a/AppRun" "$a/usr/bin/"* "$d/scripts/"*
    cp /src/appimage/emu-g2-linux.desktop "$a/"
    cp /src/appimage/emu-g2-linux.desktop "$a/usr/share/applications/"
    cp /src/appimage/emu-g2-linux.svg "$a/"
    cp /src/appimage/emu-g2-linux.svg "$a/usr/share/icons/hicolor/scalable/apps/"
    cp /src/appimage/emu-g2-linux.png "$a/usr/share/icons/hicolor/256x256/apps/"
    cp /src/appimage/emu-g2-linux.png "$a/.DirIcon"
    echo "appdir: $a"
}

[ $# -gt 0 ] || set -- all
for step in "$@"; do
    case $step in
    prepare) prepare ;;
    docker) docker_build ;;
    pack) pack ;;
    deps) deps ;;
    qemu) qemu ;;
    front) front ;;
    appdir) appdir ;;
    all) prepare; docker_build; pack ;;
    *) die "unknown step $step (prepare, docker, pack, all)" ;;
    esac
done
