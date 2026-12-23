#!/bin/sh
# Incremental parallel build. Usage: ./build.sh  -> GoldenHour.exe
# After changing the shape of a map: ./build.sh sight  (works out again what can be seen from where, a few minutes)
cd "$(dirname "$0")" || exit 1
mkdir -p obj
F="-std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation"
rm -f obj/fail
for f in src/*.cpp; do
  o=obj/$(basename "$f" .cpp).o
  if [ ! -f "$o" ] || [ -n "$(find "$f" $(g++ -std=c++20 -MM "$f" | tr -d '\\' | sed 's/^[^:]*://') -newer "$o" 2>/dev/null)" ]; then
    { g++ $F -c "$f" -o "$o" || { rm -f "$o"; touch obj/fail; }; } &
  fi
done
wait
[ -f obj/fail ] && exit 1
for m in 0 1 2; do [ -f assets/sight$m.bin ] || printf 0 > assets/sight$m.bin; done # a missing list only means everything gets drawn
RES=""; [ -f assets/game.rc ] && { [ -f obj/res.o ] && [ -z "$(find assets -newer obj/res.o)" ] || windres -I assets assets/game.rc obj/res.o; RES=obj/res.o; }
g++ obj/[!r]*.o obj/render.o $RES -o GoldenHour.exe -static -mwindows -lopengl32 -lgdi32 -lwinmm -lws2_32 -lole32 -loleaut32 -lshell32 && echo built
if [ "$1" = sight ]; then for m in 0 1 2; do ./GoldenHour.exe --map $m --bake-sight assets/sight$m.bin --eyes 24 || exit 1; done; exec "$0"; fi
