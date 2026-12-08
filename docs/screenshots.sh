#!/bin/bash
# Renders the README pictures (docs/*.gif) from the sample display files,
# using the ticker's own drawing code (docs/sim.cpp). No Pi or panel needed.
#
#   bash docs/screenshots.sh [RGB_DIR]
#
# Needs g++, ImageMagick (magick) and the LED library's source, by default
# ../matrix-pwm-test. Only its fonts and lib/graphics.cc + lib/bdf-font.cc are
# used, so a plain clone of hzeller/rpi-rgb-led-matrix works too.
set -euo pipefail
HUB=$(cd "$(dirname "$0")/.." && pwd)
RGB=$(cd "${1:-$HUB/../matrix-pwm-test}" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
export TZ=America/New_York  # the panel clock is local time on the Pi

# fonts.conf with absolute paths, so it works from the temp folder.
sed -e "s|\.\./matrix-pwm-test|$RGB|" -e "s| fonts/| $HUB/fonts/|" "$HUB/fonts.conf" > "$TMP/fonts.conf"
g++ -O2 -std=c++17 -I"$RGB/include" -I"$HUB" -I"$HUB/ticker/src" \
    -DFONT_DIR="\"$RGB/fonts/\"" -DFONTS_CONF="\"$TMP/fonts.conf\"" \
    -o "$TMP/sim" "$HUB/docs/sim.cpp" "$RGB/lib/graphics.cc" "$RGB/lib/bdf-font.cc"

at() { date -d "$1" +%s; }
S=$HUB/ticker/samples

# Market hours: four turns of the rotation.
for i in 0 1 2 3; do
  "$TMP/sim" "$S/market.txt" "$TMP/market$i" "$(at '2026-12-07 15:18')" 0 1 1 "$i"
done
magick -delay 200 +dither -loop 0 "$TMP"/market?-0000.ppm -layers OptimizeFrame "$HUB/docs/market.gif"

# After hours: account on top ("CLOSES" until the 20:00 pause), the strip
# scrolling (every 2nd frame = 30 fps).
sed "s/^event .*/event close $(at '2026-12-07 20:00')/" "$S/after.txt" > "$TMP/after.txt"
"$TMP/sim" "$TMP/after.txt" "$TMP/after" "$(at '2026-12-07 17:05')" 150 240 2
magick -delay 1x30 +dither -loop 0 "$TMP"/after-*.ppm -layers OptimizeFrame "$HUB/docs/after.gif"

# Sleep: the night scene up at 00:25 (Night Coast; they change every 15 min),
# one full turn of the lighthouse beam, at 15 fps.
"$TMP/sim" "$S/sleep.txt" "$TMP/sleep" "$(at '2026-12-08 00:25')" 60 120 4
magick -delay 1x15 +dither -loop 0 "$TMP"/sleep-*.ppm -fuzz 3% -layers Optimize "$HUB/docs/sleep.gif"  # fuzz: 10 MB -> 0.6 MB

# Cards: every card in samples/cards.txt, 2 s each (Life and the departures board a few seconds in).
for card in $(sed -n 's/^cards [0-9]* [0-9]* //p' "$S/cards.txt"); do
  sed "s/^cards .*/cards 60 60 $card/" "$S/cards.txt" > "$TMP/card.txt"  # long, so the board doesn't swap rows yet
  case $card in life) first=200 ;; departures) first=200 ;; *) first=60 ;; esac  # once the flaps settle
  "$TMP/sim" "$TMP/card.txt" "$TMP/card-$card" "$(at '2026-12-06 15:18')" $first 1 1
  frames+=("$TMP/card-$card-0000.ppm")
done
magick -delay 200 +dither -loop 0 "${frames[@]}" -layers OptimizeFrame "$HUB/docs/cards.gif"

ls -lh "$HUB"/docs/*.gif
