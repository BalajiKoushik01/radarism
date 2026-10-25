#!/usr/bin/env bash
# SigAn stage B (GUI): run from ~/radarsim after extracting the tarball there.
set -u
cd "$(dirname "$(readlink -f "$0")")"
OUT=~/sigan_b_summary.txt
: > "$OUT"
log() { echo "$*" | tee -a "$OUT"; }
git rev-parse --git-dir >/dev/null 2>&1 || { log "not a git repo: run this inside ~/radarsim"; exit 1; }
git add -A && git commit -q -m "checkpoint before SigAn stage B" 2>/dev/null
log "== patch SeriesPlot (adds setMarkers, nothing else)"
python3 patch_seriesplot.py 2>&1 | tee -a "$OUT"
grep -q "setMarkers" gui/SeriesPlot.h || { log "PATCH FAILED: stop here and send me this file"; exit 1; }
grep -q "analyzer/sigan.cmake" CMakeLists.txt || printf '\ninclude(analyzer/sigan.cmake)\n' >> CMakeLists.txt
log "== configure (GUI on)"
cmake -S . -B build_sigan_gui -DCMAKE_BUILD_TYPE=Release -DRADARSIM_BUILD_GUI=ON > build_sigan_gui.log 2>&1 || { log "CMAKE FAILED"; tail -20 build_sigan_gui.log | tee -a "$OUT"; exit 1; }
log "== build (a few minutes)"
cmake --build build_sigan_gui -j"$(nproc)" >> build_sigan_gui.log 2>&1 || { log "BUILD FAILED"; grep -E "error" build_sigan_gui.log | head -20 | tee -a "$OUT"; exit 1; }
log "== tests"
( cd build_sigan_gui && ctest 2>&1 | tail -5 ) | tee -a "$OUT"
[ -d ~/sigan_demo ] || ./build_sigan_gui/sigan_demo ~/sigan_demo >/dev/null
git add -A && git commit -q -m "SigAn stage B: Qt GUI (sigan_gui), SeriesPlot markers" && log "committed locally (not pushed)"
log "BUILD OK. Start the GUI with:   ./build_sigan_gui/sigan_gui ~/sigan_demo/burst_lfm.bin"
log "Summary file: $OUT"
