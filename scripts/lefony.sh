# Lu par les scripts de construction (. scripts/lefony.sh, LEFONY_ROOT pose
# a la racine du depot) : LEFONY, l'arbre de Lefony-OS au commit pour lequel
# notre QEMU et nos scripts sont faits. Il est lu, jamais modifie.
# LEFONY_DIR s'il est pose ; sinon prive/Lefony-OS, clone depuis GitHub la
# premiere fois.
LEFONY_COMMIT=1b05d9a
LEFONY_URL=https://github.com/maikopruett/Lefony-OS.git
LEFONY=${LEFONY_DIR:-"$LEFONY_ROOT/prive/Lefony-OS"}
if [ -z "${LEFONY_DIR:-}" ] && [ ! -e "$LEFONY/.git" ]; then
  mkdir -p "$LEFONY_ROOT/prive"
  git clone -q "$LEFONY_URL" "$LEFONY"
  git -C "$LEFONY" checkout -q "$LEFONY_COMMIT"
fi
LEFONY_DIR=$LEFONY
export LEFONY_DIR
