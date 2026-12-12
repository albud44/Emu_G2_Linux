#!/bin/sh
# Compile le QEMU de Emu_G2_Linux : QEMU v11.1.1, les correctifs de Lefony-OS
# (appliques par son propre script, sur notre arbre), puis les notres
# (qemu/patches/*.patch, dans l'ordre des noms). Le clone de Lefony n'est que lu.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
LEFONY_ROOT=$HERE
. "$HERE/scripts/lefony.sh"
QEMU_COMMIT=c3d48b7d1e89604920e5b81b91140c2ad39a1943

WORK="$HERE/prive/qemu"
SRC="$WORK/src"
RT="$WORK/rt"            # Lefony : $RT-source (lien) et $RT-build
BUILD="$RT-build"
OUT="$WORK/qemu-system-arm"

actual=$(git -C "$LEFONY" rev-parse --short=7 HEAD)
if [ "$actual" != "$LEFONY_COMMIT" ]; then
  echo "Lefony-OS est au commit $actual, attendu $LEFONY_COMMIT" >&2
  exit 1
fi

mkdir -p "$WORK"
if [ ! -d "$SRC/.git" ]; then
  # Copie locale de l'arbre QEMU de Lefony : HEAD seulement, sans ses
  # modifications non commitees (le script de Lefony les rejoue plus bas).
  lefony_src="$LEFONY/build/qemu-prime-g2-source-v11.1.1-r88"
  if [ -d "$lefony_src/.git" ]; then
    git clone -q --no-hardlinks "$lefony_src" "$SRC"
  else
    git clone -q --depth 1 --branch v11.1.1 \
      https://gitlab.com/qemu-project/qemu.git "$SRC"
  fi
fi
if [ "$(git -C "$SRC" rev-parse HEAD)" != "$QEMU_COMMIT" ]; then
  echo "L'arbre QEMU n'est pas au commit $QEMU_COMMIT" >&2
  exit 1
fi

# Configure avant Lefony (son script saute l'etape si build.ninja existe) :
# SDL pour la fenetre, sans libnfs, dont la mise a jour casse le binaire.
ln -sfn "$SRC" "$RT-source"
mkdir -p "$BUILD"
if [ ! -f "$BUILD/build.ninja" ]; then
  (cd "$BUILD" && "$RT-source/configure" --target-list=arm-softmmu \
    --disable-werror --disable-docs --enable-sdl --disable-libnfs)
fi

if [ ! -f "$WORK/lefony.applied" ]; then
  PRIME_G2_QEMU_SOURCE_DIR="$SRC" PRIME_G2_QEMU_RUNTIME_ROOT="$RT" \
    PRIME_G2_QEMU_OUTPUT="$WORK/lefony-qemu-system-arm" \
    "$LEFONY/vm/build-prime-g2-qemu.sh"
  echo "$LEFONY_COMMIT" > "$WORK/lefony.applied"
fi

for patch in "$HERE"/qemu/patches/*.patch; do
  [ -e "$patch" ] || continue
  name=$(basename "$patch")
  if git -C "$SRC" apply --reverse --check "$patch" >/dev/null 2>&1; then
    continue
  fi
  echo "Correctif $name"
  git -C "$SRC" apply "$patch"
done

ninja -C "$BUILD" -j"${JOBS:-$(nproc)}" qemu-system-arm
cp "$BUILD/qemu-system-arm" "$OUT.new"
mv -f "$OUT.new" "$OUT"
echo "$OUT"
