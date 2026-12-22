#!/bin/sh
# Draws the opening street on Mesa's software driver and checks that the town is there.
set -e
exe=$1; here=$(dirname "$0"); mkdir -p shots run bare
cp "$exe" bare/g.exe; cp "$exe" run/g.exe; cp /ucrt64/bin/opengl32.dll run/; export GALLIUM_DRIVER=llvmpipe
echo "--- no graphics driver at all: a clear message instead of a broken picture"
timeout 15 bare/g.exe --hidden --shot x.ppm || true
grep -q "no graphics driver\|cannot run Golden Hour" bare/GoldenHour-log.txt
for c in "full 0" "lowmem 2" "light 0 --light"; do set -- $c
  echo "--- $1"; timeout 400 run/g.exe --shot "shots/$1.ppm" --w 960 --h 448 --fail-checks "$2" $3; cp run/GoldenHour-log.txt "shots/$1.txt"; grep -q llvmpipe "shots/$1.txt"; grep "town check passed" "shots/$1.txt"
done
python "$here/town.py" shots/full.ppm shots/lowmem.ppm shots/light.ppm
echo "--- skipping hidden parts of town must not change the picture"
timeout 400 run/g.exe --sightcheck 12 --w 480 --h 270 --scale 1 --allow 60; ! grep "sight map" run/GoldenHour-log.txt
