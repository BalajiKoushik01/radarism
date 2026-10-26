#!/usr/bin/env bash
# SigAn stage C (live mode): run from ~/radarsim after extracting the tarball there.
set -u
cd "$(dirname "$(readlink -f "$0")")"
OUT=~/sigan_c_summary.txt
: > "$OUT"
log() { echo "$*" | tee -a "$OUT"; }
git rev-parse --git-dir >/dev/null 2>&1 || { log "not a git repo: run this inside ~/radarsim"; exit 1; }
git add -A && git commit -q -m "checkpoint before SigAn stage C" 2>/dev/null
log "== patch plots (adds setKeepView, nothing else)"
python3 patch_keepview.py 2>&1 | tee -a "$OUT"
grep -q "setKeepView" gui/SeriesPlot.h && grep -q "setKeepView" gui/RdPlot.h || { log "PATCH FAILED: stop here and send me this file"; exit 1; }
log "== configure"
cmake -S . -B build_sigan_gui -DCMAKE_BUILD_TYPE=Release -DRADARSIM_BUILD_GUI=ON > build_sigan_gui.log 2>&1 || { log "CMAKE FAILED"; tail -20 build_sigan_gui.log | tee -a "$OUT"; exit 1; }
log "== build (a few minutes)"
cmake --build build_sigan_gui -j"$(nproc)" >> build_sigan_gui.log 2>&1 || { log "BUILD FAILED"; grep -E "error" build_sigan_gui.log | head -20 | tee -a "$OUT"; exit 1; }
log "== tests"
( cd build_sigan_gui && ctest 2>&1 | tail -6 ) | tee -a "$OUT"
log "== live smoke test (built-in simulator, 6 frames)"
./build_sigan_gui/sigan_live_cli --sim 0 --frames 6 2>&1 | tail -3 | tee -a "$OUT"
git add -A && git commit -q -m "SigAn stage C: live mode (scope SCPI, I/Q streams, simulator), tracker, live GUI" && log "committed locally (not pushed)"
log "BUILD OK. GUI with simulator:   SIGAN_LIVE=sim ./build_sigan_gui/sigan_gui     (or open the GUI and press Ctrl+L)"
log "Summary file: $OUT"
