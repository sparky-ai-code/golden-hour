#!/bin/sh
# Incremental parallel build. Usage: ./build.sh  -> GoldenHour.exe
# After changing the shape of the town: ./build.sh sight  (works out again what can be seen from where, a few minutes)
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
RES=""; [ -f assets/game.rc ] && { [ -f obj/res.o ] && [ -z "$(find assets -newer obj/res.o)" ] || windres -I assets assets/game.rc obj/res.o; RES=obj/res.o; }
g++ obj/[!r]*.o obj/render.o $RES -o GoldenHour.exe -static -mwindows -lopengl32 -lgdi32 -lwinmm -lws2_32 -lole32 -loleaut32 -lshell32 && echo built
if [ "$1" = sight ]; then ./GoldenHour.exe --bake-sight assets/sight.bin && exec "$0"; fi
