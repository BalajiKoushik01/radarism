#!/usr/bin/env bash
# SigAn documentation: run from ~/radarsim after extracting the tarball there.
set -u
cd "$(dirname "$(readlink -f "$0")")"
OUT=~/sigan_docs_summary.txt
: > "$OUT"
log() { echo "$*" | tee -a "$OUT"; }
git rev-parse --git-dir >/dev/null 2>&1 || { log "not a git repo: run this inside ~/radarsim"; exit 1; }
log "== top-level README: add SigAn section (once)"
touch README.md
if ! grep -q "<!-- sigan:begin -->" README.md; then
cat >> README.md <<'EOT'

<!-- sigan:begin -->
## SigAn: radar signal analyser

SigAn is the companion analyser to RadarSim: it loads RadarSim output (HDF5, bin + JSON) and other captures (SigMF, CSV, raw I/Q),
estimates what the file does not say, detects and tracks targets, and writes an HTML report. It also runs **live** from a
Keysight or Rohde & Schwarz oscilloscope over LAN, from a raw I/Q stream, or from a built-in simulator.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRADARSIM_BUILD_GUI=ON && cmake --build build -j"$(nproc)"
./build/sigan_gui          # connect window first; Cancel to open files
./build/sigan_cli capture.bin --out report.html
```

Documentation: [docs/sigan/](docs/sigan/README.md) (user guide, live hardware, architecture, roadmap).
<!-- sigan:end -->
EOT
fi
log "== .gitignore"
touch .gitignore
for p in "build*/" "*.sigan" "*.report.html"; do grep -qxF "$p" .gitignore || echo "$p" >> .gitignore; done
log "== check links"
for f in docs/sigan/*.md; do grep -o '](\([A-Z_]*\.md\))' "$f" | tr -d ']()' | while read -r l; do [ -f "docs/sigan/$l" ] || log "BROKEN LINK in $f: $l"; done; done
git add -A && git commit -q -m "SigAn: documentation (user guide, live hardware, architecture, roadmap)" && log "committed locally"
log "DONE. Review with:  git log --stat -1"
log "Push with:          git push origin main"
log "Optional tag:       git tag -a sigan-v0.2.0 -m 'SigAn 0.2.0: file analysis + live mode' && git push origin sigan-v0.2.0"
