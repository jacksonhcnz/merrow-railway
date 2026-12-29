#!/bin/sh
# Builds the browser version into build/web with the official Emscripten image.
set -e; cd "$(dirname "$0")"; mkdir -p build/web
docker run --rm -u "$(id -u):$(id -g)" -e EM_CACHE=/tmp/emcache -v "$PWD":/src -w /src emscripten/emsdk emcc -O2 -Wall -Wno-misleading-indentation -Wno-pointer-to-int-cast \
  source/core.c source/drive.c source/scene.c source/ui.c source/synth.c source/main.c web/platform_web.c $DEV \
  -sSINGLE_FILE=1 -sMODULARIZE=1 -sEXPORT_NAME=createGame -sENVIRONMENT=web -sFORCE_FILESYSTEM=1 -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=33554432 -o build/web/game.js
cp web/index.html web/runtime.js gfx/*.png fonts/*.ttf fonts/*OFL.txt build/web/
mkdir -p build/web/surface; cp gfx/surface/*.png build/web/surface/
python3 - <<'PY'
import wave
w = wave.open("build/web/tune.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
w.writeframes(open("romfs/tune.raw", "rb").read()); w.close()
PY
