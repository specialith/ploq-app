#!/usr/bin/env bash
# Build Ploq's web editor (the app for WebAssembly, MuseScore's app-web configuration) on Linux or WSL.
#   bash tools/collab/web/build_wasm.sh [--collab ON|OFF]      (the web editor needs --collab ON)
# See README.md here for the toolchain and for putting the build on your own ploq-server.
# Toolchain (once): Qt 6.10.2 wasm_singlethread in /root/Qt (aqt, + qt5compat qtshadertools qtwebsockets),
# emsdk 4.0.7 in /root/wasm_tools/emsdk. Output: /root/ploq-web/build.artifacts (serve with serve.mjs).
# -sDYNAMIC_EXECUTION=0: no eval/new Function, so the editor page's CSP needs only 'wasm-unsafe-eval'.
# PLOQ_WASM_LDFLAGS=--profiling-funcs keeps function names in crash stacks (+18 MB).
set -euo pipefail
SRC=${SRC:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)}
WORK=${WORK:-/root/ploq-web}
COLLAB=OFF
JOBS=${JOBS:-10}
while [[ $# -gt 0 ]]; do case $1 in --collab) COLLAB=$2; shift;; *) echo "unknown $1"; exit 1;; esac; shift; done

source /root/wasm_tools/emsdk/emsdk_env.sh >/dev/null
export PATH=/root/node/bin:$PATH
QT_WASM=/root/Qt/6.10.2/wasm_singlethread
QT_HOST=/root/Qt/6.10.2/gcc_64

echo "== sync $SRC -> $WORK"
mkdir -p "$WORK"
rsync -a --delete --exclude .git --exclude '/build.*/' --exclude '/build-*/' --exclude '/builds/' --exclude build.artifacts "$SRC/" "$WORK/"
(cd "$SRC" && git rev-parse --short=7 HEAD) > "$WORK/local_build_revision.env" 2>/dev/null || true

# Compiled for size by default (PLOQ_WASM_OPT=Os): ~10% less code, ~40 MB less per tab, and not slower
# (the 6 MB test score opened in 5.5 s vs 6.1 s). PLOQ_WASM_OPT= (empty) keeps the -O2/-O3 speed flags;
# keep each setting in its own BUILD_DIR.
PLOQ_WASM_OPT=${PLOQ_WASM_OPT-Os}
BUILD=${BUILD_DIR:-$WORK/build.web-collab-$COLLAB-${PLOQ_WASM_OPT:-O2}}
mkdir -p "$BUILD"; cd "$BUILD"
OPT_ARGS=()
if [ -n "$PLOQ_WASM_OPT" ]; then
    OPT_ARGS=("-DCMAKE_CXX_FLAGS_RELEASE=-$PLOQ_WASM_OPT -DNDEBUG" "-DCMAKE_C_FLAGS_RELEASE=-$PLOQ_WASM_OPT -DNDEBUG")
fi
echo "== configure (collab $COLLAB${PLOQ_WASM_OPT:+, -$PLOQ_WASM_OPT})"
nice -n 19 cmake .. -GNinja \
    -DCMAKE_TOOLCHAIN_FILE=$QT_WASM/lib/cmake/Qt6/qt.toolchain.cmake \
    -DQT_HOST_PATH=$QT_HOST \
    -DCMAKE_BUILD_TYPE=Release \
    -DMUSESCORE_BUILD_CONFIGURATION=app-web \
    -DMUSE_APP_BUILD_MODE=dev \
    -DCMAKE_BUILD_NUMBER=0 \
    -DMUSESCORE_REVISION=$(cat "$WORK/local_build_revision.env" 2>/dev/null || echo web) \
    -DMUE_RUN_LRELEASE=OFF \
    -DMUE_DOWNLOAD_SOUNDFONT=OFF \
    -DMUSE_ENABLE_UNIT_TESTS=OFF \
    -DPLOQ_BUILD_COLLAB=$COLLAB "${OPT_ARGS[@]}" "-DCMAKE_EXE_LINKER_FLAGS=-sDYNAMIC_EXECUTION=0 ${PLOQ_WASM_LDFLAGS:-}" ${CMAKE_EXTRA:-} 2>&1 | tail -40
echo "== build"
nice -n 19 ninja -j $JOBS ${NINJA_ARGS:-} 2>&1 | tail -${TAIL:-60}
# No sound font in the page until playback works (it's 51 MB). install.js would copy one, but looks in
# src/share (upstream path bug) and fails; remove any left from earlier builds.
rm -rf "$WORK/build.artifacts/sound"
# Ploq's page glue for the web editor (/compose/p_<id> loads /web/<version>/editor.js)
cp "$WORK/tools/collab/web/page/editor.js" "$WORK/tools/collab/web/page/editor.css" "$WORK/build.artifacts/"
echo "== audio engine (not used while MUSE_MODULE_AUDIO_WORKER is OFF; failure is not fatal)"
mkdir -p "$WORK/build.audio.release"; cd "$WORK/build.audio.release"
( nice -n 19 emcmake cmake ../src/web/audioengine -GNinja -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -3 && nice -n 19 ninja -j $JOBS 2>&1 | tail -5 ) || echo "audio engine skipped"
echo "== done"; ls -la "$WORK/build.artifacts"
