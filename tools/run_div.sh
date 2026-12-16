#!/bin/sh
# run_div.sh DIR [decode_wav] — every stereo NN_name.wav in DIR through
# each STEREO RX mode (IONOTTY_DIV), copy to NN_name.<mode>.txt, then the
# score table (score.py). IONOTTY_DEC=C for decoder C. GPL-3.0-or-later.
d=${1:-.}
dec=${2:-./decode_wav}
modes=${MODES:-"L R SUM MRC AUTO"}
here=$(dirname "$0")
for w in "$d"/[0-9][0-9]_*.wav; do
  b=${w%.wav}
  for m in $modes; do
    lm=$(echo "$m" | tr 'A-Z:' 'a-z_')
    IONOTTY_DIV=$m IONOTTY_DIV_STATS=1 "$dec" "$w" 2125 2295 45.45 1 > "$b.$lm.txt" 2> "$b.$lm.log"
  done
done
python3 "$here/score.py" "$d"
