#!/usr/bin/env bash
# Re-copy the flight software and the ground station from the private team
# repository into this public repository, without build outputs.
#
# Usage (Git Bash on Windows, or any POSIX shell):
#   tools/sync-from-private.sh [path-to-private-repo]
#
# The private repository defaults to ../dron-medico, next to this one.
# The script mirrors software/ and estacion/ exactly: files deleted in the
# private repository are deleted here too. Make changes to those two folders
# in the private repository, then run this script, check that
# "make test" still passes and commit the result.
#
# Never copied:
#   - build outputs: bin/, obj/, out/, *.o, *.obj, *.exe, *.sym, *.log
#   - QNX boot images (*.ifs), which contain proprietary QNX binaries
#   - QEMU error logs (*.errores), Python caches, editor and OS clutter
#   - .env files
#
# After copying, the script also:
#   - replaces personal home folders (/c/Users/<name>/, C:\Users\<name>\) with ~/
#   - replaces em and en dashes with plain hyphens
#   - makes sure "make prueba" creates out/ (needed on a fresh clone)
set -euo pipefail

here="$(cd "$(dirname "$0")/.." && pwd)"
src="${1:-$here/../dron-medico}"

if [ ! -d "$src/software" ] || [ ! -d "$src/estacion" ]; then
  echo "error: $src does not look like the private repository (no software/ or estacion/)" >&2
  exit 1
fi
src="$(cd "$src" && pwd)"

excludes=(
  --exclude='./software/bin'
  --exclude='./software/obj'
  --exclude='./software/out'
  --exclude='*.o'
  --exclude='*.obj'
  --exclude='*.exe'
  --exclude='*.sym'
  --exclude='*.ifs'
  --exclude='*.log'
  --exclude='*.errores'
  --exclude='__pycache__'
  --exclude='*.pyc'
  --exclude='.DS_Store'
  --exclude='Thumbs.db'
  --exclude='.env'
  --exclude='.env.*'
)

for dir in software estacion; do
  echo "sync: $dir/"
  rm -rf "${here:?}/$dir"
  (cd "$src" && tar -cf - "${excludes[@]}" "./$dir") | (cd "$here" && tar -xf -)
done

# Refuse to leave anything that looks like a binary or a secret behind.
leaks="$(find "$here/software" "$here/estacion" -type f \
  \( -name '*.exe' -o -name '*.ifs' -o -name '*.o' -o -name '*.log' -o -name '.env*' \) -print)"
if [ -n "$leaks" ]; then
  echo "error: excluded files were copied:" >&2
  echo "$leaks" >&2
  exit 1
fi

# Text files only (grep -I skips binaries), listed once.
text_files() { grep -rIl -E "$1" "$here/software" "$here/estacion" || true; }

# Personal home folders -> portable paths.
home_re='[Cc]:[\\/]+Users[\\/]|/c/Users/'
text_files "$home_re" | while IFS= read -r f; do
  sed -i -E \
    -e 's#/c/Users/[^/[:space:]]+/#~/#g' \
    -e 's#[Cc]:/Users/[^/[:space:]]+/#~/#g' \
    -e 's#[Cc]:\\+Users\\+[^\\[:space:]]+\\+#~/#g' \
    "$f"
  echo "sanitized personal path in ${f#"$here"/}"
done
left="$(text_files "$home_re")"
if [ -n "$left" ]; then
  echo "warning: personal absolute paths remain in:" >&2
  echo "$left" >&2
fi

# Em dash (U+2014) and en dash (U+2013) -> hyphen.
em=$'\xe2\x80\x94'
en=$'\xe2\x80\x93'
text_files "$em|$en" | while IFS= read -r f; do
  sed -i -e "s/$em/-/g" -e "s/$en/-/g" "$f"
  echo "replaced dashes in ${f#"$here"/}"
done

# Fresh clones have no out/ folder, and two tests write their black box there.
# Until the private Makefile creates it in the "prueba" target, patch it here.
mk="$here/software/Makefile"
if ! grep -A1 '^prueba:' "$mk" | grep -q 'MKDIR,out'; then
  awk '{ print } /^prueba:/ { printf "\t@$(call MKDIR,out)\n" }' "$mk" > "$mk.tmp" && mv "$mk.tmp" "$mk"
  echo "patched software/Makefile: 'prueba' now creates out/ (add the same line in the private repository)"
fi

echo "done. Review with: git status software estacion"
