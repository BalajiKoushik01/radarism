#!/usr/bin/env bash
# SigAn 0.3.0: complete package. Run from ~/radarsim after extracting the tarball there.
set -u
cd "$(dirname "$(readlink -f "$0")")"
OUT=~/sigan_d_summary.txt; : > "$OUT"
log() { echo "$*" | tee -a "$OUT"; }
git rev-parse --git-dir >/dev/null 2>&1 || { log "not a git repo: run this inside ~/radarsim"; exit 1; }
git add -A && git commit -q -m "checkpoint before SigAn 0.3.0" 2>/dev/null
log "== files that must not overwrite yours (copied only if absent)"
cp -rn sigan_extra/. . 2>/dev/null; rm -rf sigan_extra
log "== patch plots"
if ! grep -q "setMarkers" gui/SeriesPlot.h; then python3 patch_seriesplot.py 2>&1 | tee -a "$OUT"; fi
python3 patch_keepview.py . 2>&1 | tee -a "$OUT"
grep -q "setMarkers" gui/SeriesPlot.h && grep -q "setKeepView" gui/SeriesPlot.h && grep -q "setKeepView" gui/RdPlot.h || { log "PATCH FAILED: send me this file"; exit 1; }
grep -q "analyzer/sigan.cmake" CMakeLists.txt || printf '\ninclude(analyzer/sigan.cmake)\n' >> CMakeLists.txt
log "== README and .gitignore"
touch README.md .gitignore
if ! grep -q "<!-- sigan:begin -->" README.md; then
cat >> README.md <<'EOT'

<!-- sigan:begin -->
## SigAn: radar signal analyser

SigAn is the companion analyser to RadarSim. It loads RadarSim output (HDF5, bin + JSON) and other captures (SigMF, CSV, raw I/Q),
estimates what the file does not say, detects and tracks targets, and writes an HTML report. It also runs **live** from Keysight,
Rohde & Schwarz, Tektronix or Rigol oscilloscopes over LAN or USB, from an RTL-SDR, from a raw I/Q stream, or from a built-in simulator,
with a network scan that identifies the instrument and picks the driver.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRADARSIM_BUILD_GUI=ON && cmake --build build -j"$(nproc)"
./build/sigan_gui          # connect window first; Cancel to open files
./build/sigan_cli capture.bin --out report.html
```

Documentation: [docs/sigan/](docs/sigan/README.md). Licence: proprietary, see [LICENSE](LICENSE) and [third-party notes](docs/sigan/THIRD_PARTY.md).
<!-- sigan:end -->
EOT
fi
for p in "build*/" "*.sigan" "*.report.html"; do grep -qxF "$p" .gitignore || echo "$p" >> .gitignore; done
log "== configure"
cmake -S . -B build_sigan_gui -DCMAKE_BUILD_TYPE=Release -DRADARSIM_BUILD_GUI=ON > build_sigan_gui.log 2>&1 || { log "CMAKE FAILED"; tail -20 build_sigan_gui.log | tee -a "$OUT"; exit 1; }
log "== build (a few minutes)"
cmake --build build_sigan_gui -j"$(nproc)" >> build_sigan_gui.log 2>&1 || { log "BUILD FAILED"; grep -E "error" build_sigan_gui.log | head -20 | tee -a "$OUT"; exit 1; }
log "== tests"
( cd build_sigan_gui && ctest --output-on-failure 2>&1 | tail -25 ) | tee -a "$OUT"
( cd build_sigan_gui && ctest 2>&1 | grep -q "100% tests passed" ) || { log "TESTS FAILED: nothing was pushed. Send me ~/sigan_d_summary.txt"; exit 1; }
log "== live smoke test"
./build_sigan_gui/sigan_live_cli --sim 0 --frames 6 2>&1 | tail -2 | tee -a "$OUT"
git add -A && git commit -q -m "SigAn 0.3.0: multi-vendor hardware layer, scan and auto-detect, licence, documentation" && log "committed"
log "== publish: integrate remote work, then push"
git fetch origin || { log "fetch failed"; exit 1; }
git pull --rebase origin main || { log "CONFLICT while rebasing: run  git status  and paste it to me (undo with: git rebase --abort)"; exit 1; }
git push origin main || { log "push failed: paste this file to me"; exit 1; }
if git ls-remote --tags origin sigan-v0.3.0 | grep -q sigan-v0.3.0; then log "tag sigan-v0.3.0 already on GitHub: left alone"
else git tag -d sigan-v0.3.0 >/dev/null 2>&1; git tag -a sigan-v0.3.0 -m "SigAn 0.3.0" && git push origin sigan-v0.3.0 && log "tagged sigan-v0.3.0"; fi
log "DONE. Start the GUI:  ./build_sigan_gui/sigan_gui"
