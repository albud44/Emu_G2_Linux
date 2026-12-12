#!/bin/sh
# Recopie le commit courant de ce depot dans DOSSIER, le clone de son depot
# public sur GitHub (github.com/albud44/<nom du depot>) : tout ce que git
# suit, sauf ce que scripts/hors_public.txt nomme (les notes et outils
# d'etude du firmware, CLAUDE.md). Les fichiers de DOSSIER sont remplaces ;
# rien n'est commite ni pousse : relire git -C DOSSIER status et diff.
#
#   scripts/depot_public.sh DOSSIER
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
nom=$(basename "$HERE")
d=${1:?usage : scripts/depot_public.sh DOSSIER}
[ -d "$d/.git" ] || { echo "depot_public.sh : $d n'est pas un depot git" >&2; exit 2; }
[ "$(basename "$(readlink -f "$d")")" = "$nom" ] ||
  { echo "depot_public.sh : $d ne s'appelle pas $nom" >&2; exit 2; }
[ -z "$(git -C "$HERE" status --porcelain)" ] ||
  echo "attention : des modifications non commitees ne sont pas recopiees" >&2

# le contenu de DOSSIER, hors .git, est remplace par celui du commit
git -C "$d" ls-files -z | (cd "$d" && xargs -0 rm -f)
set --
while read -r p; do
  [ -n "$p" ] && set -- "$@" ":!$p"
done <"$HERE/scripts/hors_public.txt"
git -C "$HERE" archive --format=tar HEAD -- . "$@" | tar -C "$d" -xf -
git -C "$d" add -A
git -C "$d" status --short
echo "commit $(git -C "$HERE" rev-parse --short HEAD) recopie dans $d"
