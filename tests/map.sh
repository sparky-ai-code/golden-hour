#!/bin/sh
# One map, on Mesa's software driver: pictures, a survival run, a two-player match, and the list of what can be seen from where.
# Usage: tests/map.sh GoldenHour.exe map
exe=$1; m=$2; here=$(dirname "$0"); bad=0; mkdir -p shots run host join; cp "$exe" run/g.exe; cp "$exe" host/g.exe; cp "$exe" join/g.exe; cp /ucrt64/bin/opengl32.dll run/; export GALLIUM_DRIVER=llvmpipe
fail() { echo "FAIL $1"; bad=1; }
views="--at 1 3 0 3 --at 0 -30 0 3 --at -14 -56 90 3 --at 14 -60 -60 3 --at 0 -84 30 5 --at -22 -84 120 5"

echo "--- pictures, after travelling here from another map"
timeout 400 run/g.exe --map $(((m + 1) % 3)) --then "$m" --tour "shots/map$m" $views --w 960 --h 540 || fail "pictures"
cp run/GoldenHour-log.txt "shots/map$m.txt"; cat "shots/map$m.txt"; [ "$(grep -c 'town check passed' "shots/map$m.txt")" = 2 ] || fail "both maps should draw"
python "$here/pictures.py" shots/map"$m"_*.ppm || fail "a picture is empty"

echo "--- survival, played by the bot"
timeout 300 run/g.exe --map "$m" --bot 100 --part 8 --god 2>&1 | tee bot.txt; wave=$(sed -n 's/^bot:.* wave \([0-9]*\),.*/\1/p' bot.txt); kills=$(sed -n 's/^bot:.* kills \([0-9]*\),.*/\1/p' bot.txt)
[ "${wave:-0}" -ge 2 ] && [ "${kills:-0}" -ge 3 ] || fail "the bot did not get past the first wave (wave ${wave:-none}, kills ${kills:-none})"

echo "--- two players, everyone loads the host's map and agrees on the result"
rm -f code.txt; (cd host && timeout 240 ./g.exe --headless --net-host --name Ann --players 2 --gmode 2 --map "$m" --quick 540 --speed 4 --secs 700 --code-file ../code.txt 2> ../host.txt) & a=$!
sleep 3; (cd join && timeout 240 ./g.exe --headless --net-join --name Ben --speed 4 --secs 700 --code-file ../code.txt 2> ../join.txt) || fail "guest exit code"; wait $a || fail "host exit code"
tail -n 6 host.txt join.txt; x=$(grep ^RESULT host.txt); y=$(grep ^RESULT join.txt); [ -n "$x" ] && [ "$x" = "$y" ] || fail "results differ"

echo "--- skipping hidden parts must not change the picture"
timeout 400 run/g.exe --map "$m" --sightcheck 12 --w 480 --h 270 --scale 1 --allow 60 || fail "sight check"; ! grep "no sight list" run/GoldenHour-log.txt || fail "sight list missing"
exit $bad
