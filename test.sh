#!/bin/sh
# Rules, driving and 3D scene tests. They run on a computer, no 3DS tools needed.
set -e; cd "$(dirname "$0")"; mkdir -p build
F="-std=gnu11 -Wall -Wno-misleading-indentation -g -O1 -fsanitize=address,undefined"
gcc $F tests/test_core.c source/core.c -lm -o build/test_core & gcc $F tests/test_drive.c source/core.c source/drive.c -lm -o build/test_drive & gcc $F tests/test_scene.c source/core.c source/drive.c source/scene.c -lm -o build/test_scene & wait
for t in core drive scene; do ./build/test_$t; done
