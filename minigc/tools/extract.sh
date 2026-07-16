#!/bin/sh
# minigc Phase B step 2: run unifdef over minigc/src and minigc/include
# with the fixed macro assignment in extract.def (design doc section 5).
# Usage: tools/extract.sh   (run from the minigc directory)
set -e

UNIFDEF=${UNIFDEF:-unifdef}
TOOLS=$(dirname "$0")
DEF=$TOOLS/extract.def

for f in src/*.c include/gc/*.h include/private/*.h; do
  # unifdef cannot evaluate multi-line directives; join continuations first.
  python3 "$TOOLS/join_directives.py" "$f" >/dev/null
  # unifdef exit status: 0 = unchanged, 1 = changed, 2 = error
  "$UNIFDEF" -m -f "$DEF" "$f" || [ $? -eq 1 ] || { echo "ERROR in $f"; exit 2; }
done
echo "extraction pass complete"
