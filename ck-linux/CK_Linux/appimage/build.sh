#!/bin/sh
# Builds CK_Linux's AppImage. Its ck-linux needs of the system only the glibc
# it was built against (SDL2, SDL2_ttf, SDL2_image, libpng and zlib are linked
# in statically; SDL loads X11, Wayland and OpenGL itself, from the system):
# built in an old distribution, it runs on that one and on all those after
# it. GitHub builds it in Ubuntu 18.04, glibc 2.27
# (.github/workflows/ck-linux-appimage.yml).
#
#   build.sh fetch    the sources and tools, into $WORK/dl, checked by SHA-256
#   build.sh deps     the libraries, static only, into $WORK/deps
#   build.sh appdir   ck-linux from a copy of the sources, its tests, then
#                     $WORK/AppDir
#   build.sh pack     $WORK/CK_Linux-$VERSION-x86_64.AppImage from the AppDir
#   build.sh all      the four
#
# WORK: CK_Linux/build/appimage by default. VERSION: CK_Linux/VERSION by
# default, followed by -dev-COMMIT when what the AppImage is built of has
# changes not committed. The AppDir carries LICENSE.txt and, in
# usr/share/ck-linux/notices, the licences of the libraries linked in and
# of the AppImage runtime.
# deps needs gcc, make, pkg-config and the headers of X11, Wayland, EGL/GL
# and D-Bus (the apt line of the workflow); pack needs no FUSE. The user's
# own build/ck-linux is never touched: ck-linux is built in $WORK/src.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
ck=$(dirname "$here")
repo=$(dirname "$ck")
WORK=${WORK:-$ck/build/appimage}
dl=$WORK/dl
deps=$WORK/deps
jobs=$(nproc 2>/dev/null || echo 2)

die() { echo "build.sh: $*" >&2; exit 1; }

# url, sha256, file name in $dl
get() {
    f=$dl/$3
    if [ ! -f "$f" ]; then
        curl -fsSL --retry 3 -o "$f.part" "$1"
        mv "$f.part" "$f"
    fi
    echo "$2  $f" | sha256sum -c --quiet - || die "$3: wrong SHA-256"
}

fetch() {
    mkdir -p "$dl"
    get https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz \
        9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23 \
        zlib-1.3.1.tar.gz
    get https://github.com/pnggroup/libpng/archive/refs/tags/v1.6.59.tar.gz \
        2540302a1844ad2b2b501977abecfa850f265f97b78f065a712ab4074a89f5b5 \
        libpng-1.6.59.tar.gz
    get https://wayland.freedesktop.org/releases/wayland-1.18.0.tar.xz \
        4675a79f091020817a98fd0484e7208c8762242266967f55a67776936c2e294d \
        wayland-1.18.0.tar.xz
    get https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz \
        5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165 \
        SDL2-2.32.10.tar.gz
    get https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.12/SDL2_image-2.8.12.tar.gz \
        393f5efb50536ec13ca4f4affb69cc9966d3c3f969e6c5e701faddf9f9785381 \
        SDL2_image-2.8.12.tar.gz
    get https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-2.24.0.tar.gz \
        0b2bf1e7b6568adbdbc9bb924643f79d9dedafe061fa1ed687d1d9ac4e453bfd \
        SDL2_ttf-2.24.0.tar.gz
    get https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
        ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 \
        appimagetool-x86_64.AppImage
    get https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
        2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
        runtime-x86_64
    get https://raw.githubusercontent.com/AppImage/type2-runtime/20251108/LICENSE \
        aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1 \
        runtime-LICENSE
}

# unpacks $dl/$1.tar.* into $WORK/tmp, runs its configure with the rest
# of the arguments, make, make install
lib() {
    name=$1
    shift
    rm -rf "$WORK/tmp/$name"
    mkdir -p "$WORK/tmp"
    tar -xf "$dl/$name".tar.* -C "$WORK/tmp"
    (
        cd "$WORK/tmp/$name"
        ./configure --prefix="$deps" "$@" >configure.out 2>&1 ||
            { tail -n 40 configure.out; exit 1; }
        make -j"$jobs" >make.out 2>&1 || { tail -n 40 make.out; exit 1; }
        make install >/dev/null
    )
    echo "deps: $name"
}

build_deps() {
    rm -rf "$deps"
    # ours first; the system's for what SDL looks for (Wayland, EGL...)
    export PKG_CONFIG_PATH="$deps/lib/pkgconfig"
    export CFLAGS="-O2 -fPIC" CPPFLAGS="-I$deps/include" LDFLAGS="-L$deps/lib"
    lib zlib-1.3.1 --static
    lib libpng-1.6.59 --disable-shared --enable-static --disable-tools
    # SDL wants Wayland 1.18 to build its Wayland video (Ubuntu 18.04 has
    # 1.16): its headers and wayland-scanner only, as SDL loads the
    # system's libwayland-client when it runs, and checks for itself what
    # that one has
    lib wayland-1.18.0 --disable-documentation --disable-dtd-validation
    # video only, X11 and Wayland loaded when it runs (their *-shared,
    # the default); no audio, joystick nor udev: the kit uses none
    lib SDL2-2.32.10 --disable-shared --enable-static \
        --disable-audio --disable-joystick --disable-haptic \
        --disable-sensor --disable-hidapi --disable-libudev \
        --disable-video-kmsdrm --disable-video-offscreen \
        --disable-video-vivante --disable-video-directfb \
        --disable-rpath
    for v in X11 WAYLAND; do
        grep -q "^#define SDL_VIDEO_DRIVER_$v " \
            "$deps/include/SDL2/SDL_config.h" ||
            die "SDL2 without $v (its configure.out in $WORK/tmp)"
    done
    # PNG by libpng (the kit's own), JPG by stb; none of the others'
    # libraries
    lib SDL2_image-2.8.12 --disable-shared --enable-static \
        --enable-png --disable-png-shared --enable-stb-image \
        --disable-jpg-shared --disable-avif --disable-jxl --disable-tif \
        --disable-webp
    # FreeType from its own sources; no HarfBuzz (no shaping is needed,
    # and it would bring C++)
    lib SDL2_ttf-2.24.0 --disable-shared --enable-static \
        --enable-freetype-builtin --disable-harfbuzz
}

# ck-linux, from a copy of what it is built of
build_ck() {
    src=$WORK/src
    rm -rf "$src"
    mkdir -p "$src/CK_Linux" "$src/common"
    cp -R "$ck/Makefile" "$ck/VERSION" "$ck/LICENSE.txt" "$ck/src" \
        "$ck/tests" "$ck/data" "$src/CK_Linux/"
    cp -R "$repo/common/src" "$src/common/"
    # ours only: none of the system's libraries is linked in
    export PKG_CONFIG_LIBDIR="$deps/lib/pkgconfig"
    libs=$(pkg-config --static --libs SDL2_image SDL2_ttf sdl2 libpng)
    make -C "$src/CK_Linux" -j"$jobs" SDL_LIBS="$libs" build/ck-linux
    make -C "$src/CK_Linux" -j"$jobs" test
    bin=$src/CK_Linux/build/ck-linux

    # nothing but the C library's: what is not on every distribution
    # would be missing on some
    need=$(LC_ALL=C readelf -d "$bin" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
    for n in $need; do
        case $n in
        libc.so.*|libm.so.*|libpthread.so.*|libdl.so.*|librt.so.*|ld-linux*) ;;
        *) die "ck-linux needs $n" ;;
        esac
    done
    glibc=$(objdump -T "$bin" | sed -n 's/.*GLIBC_\([0-9.]*\).*/\1/p' |
            sort -t. -k1,1n -k2,2n -k3,3n | tail -n 1)
    echo "ck-linux: needs $(printf "%s " $need)- glibc $glibc or later"
}

appdir() {
    build_ck
    a=$WORK/AppDir
    rm -rf "$a"
    mkdir -p "$a/usr/bin" "$a/usr/share/ck-linux" \
        "$a/usr/share/applications" \
        "$a/usr/share/icons/hicolor/scalable/apps" \
        "$a/usr/share/icons/hicolor/256x256/apps"
    cp "$WORK/src/CK_Linux/build/ck-linux" "$a/usr/bin/"
    strip "$a/usr/bin/ck-linux"
    cp "$here/AppRun" "$a/AppRun"
    chmod 755 "$a/AppRun" "$a/usr/bin/ck-linux"
    cp "$repo/udev/70-hp-prime.rules" "$a/usr/share/ck-linux/"
    cp "$here/ck-linux.desktop" "$a/"
    cp "$here/ck-linux.desktop" "$a/usr/share/applications/"
    cp "$here/ck-linux.svg" "$a/"
    cp "$here/ck-linux.svg" "$a/usr/share/icons/hicolor/scalable/apps/"
    cp "$here/ck-linux.png" "$a/usr/share/icons/hicolor/256x256/apps/"
    cp "$here/ck-linux.png" "$a/.DirIcon"
    cp "$ck/LICENSE.txt" "$a/usr/share/ck-linux/"
    notices "$a/usr/share/ck-linux/notices"
}

# the licences of what is linked in, from the very archives it is built
# of, and the runtime's
notices() {
    n=$1
    mkdir -p "$n"
    # archive, file in it, name in notices/
    while read -r lib f out; do
        tar -xOf "$dl/$lib".tar.* "$lib/$f" >"$n/$out"
    done <<EOT
SDL2-2.32.10 LICENSE.txt SDL2-LICENSE.txt
SDL2_image-2.8.12 LICENSE.txt SDL2_image-LICENSE.txt
SDL2_ttf-2.24.0 LICENSE.txt SDL2_ttf-LICENSE.txt
SDL2_ttf-2.24.0 external/freetype/LICENSE.TXT FreeType-LICENSE.txt
SDL2_ttf-2.24.0 external/freetype/docs/FTL.TXT FreeType-FTL.txt
libpng-1.6.59 LICENSE libpng-LICENSE.txt
zlib-1.3.1 LICENSE zlib-LICENSE.txt
wayland-1.18.0 COPYING wayland-COPYING.txt
EOT
    # stb_image (in SDL2_image): its licence ends the header
    tar -xOf "$dl"/SDL2_image-2.8.12.tar.* SDL2_image-2.8.12/src/stb_image.h |
        sed -n '/^This software is available under 2 licenses/,$p' \
        >"$n/stb_image-LICENSE.txt"
    [ -s "$n/stb_image-LICENSE.txt" ] || die "no licence in stb_image.h"
    cp "$dl/runtime-LICENSE" "$n/AppImage-type2-runtime-LICENSE.txt"
}

pack() {
    a=$WORK/AppDir
    [ -x "$a/usr/bin/ck-linux" ] || die "no $a: build.sh appdir first"
    if [ -z "${VERSION:-}" ]; then
        VERSION=$(cat "$ck/VERSION")
        if [ -n "$(git -C "$repo" status --porcelain -- CK_Linux/Makefile \
                CK_Linux/VERSION CK_Linux/LICENSE.txt CK_Linux/src \
                CK_Linux/data CK_Linux/appimage common/src udev \
                2>/dev/null)" ]; then
            VERSION=$VERSION-dev-$(git -C "$repo" rev-parse --short HEAD)
        fi
    fi
    out=$WORK/CK_Linux-$VERSION-x86_64.AppImage
    chmod 755 "$dl/appimagetool-x86_64.AppImage"
    rm -f "$out"
    # extracted rather than mounted: no FUSE needed where it is built
    APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 VERSION=$VERSION \
        "$dl/appimagetool-x86_64.AppImage" --no-appstream \
        --runtime-file "$dl/runtime-x86_64" "$a" "$out"
    echo "$out"
}

[ $# -gt 0 ] || set -- all
for step in "$@"; do
    case $step in
    fetch) fetch ;;
    deps) build_deps ;;
    appdir) appdir ;;
    pack) pack ;;
    all) fetch; build_deps; appdir; pack ;;
    *) die "unknown step $step (fetch, deps, appdir, pack, all)" ;;
    esac
done
