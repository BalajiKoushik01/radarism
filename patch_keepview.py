#!/usr/bin/env python3
"""Additive patch: SeriesPlot / RdPlot keep the zoom between live updates (setKeepView). Idempotent, all-or-nothing."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
edits = [
 ("gui/SeriesPlot.h", "    void clearSeries();\n",
  "    void clearSeries();\n    void setKeepView(bool k) { keepView_ = k; }   // live mode: keep zoom/pan when new data arrives\n"),
 ("gui/SeriesPlot.h", "    void resetView();\n",
  "    void resetView();\n    bool keepView_ = false;\n"),
 ("gui/SeriesPlot.cpp", "    keep_ = std::move(keepAlive);\n    traces_ = std::move(traces);",
  "    const bool hadData_ = n_ > 0;\n    keep_ = std::move(keepAlive);\n    traces_ = std::move(traces);"),
 ("gui/SeriesPlot.cpp", "    if (n_ < 2 || !(dx_ > 0.0) || !(xScale_ > 0.0)) n_ = 0;\n    resetView();\n    update();",
  "    if (n_ < 2 || !(dx_ > 0.0) || !(xScale_ > 0.0)) n_ = 0;\n    if (keepView_ && hadData_ && n_ > 0) clampView(); else resetView();\n    update();"),
 ("gui/RdPlot.h", "    void resetView();\n",
  "    void resetView();\n    void setKeepView(bool k) { keepView_ = k; }   // live mode: keep zoom/pan when new data arrives\n"),
 ("gui/RdPlot.h", "    radar::CpiResultPtr r_;\n",
  "    radar::CpiResultPtr r_;\n    bool keepView_ = false;\n"),
 ("gui/RdPlot.cpp", "    r_ = r;\n    rangeDb_ = rangeDb;\n    selRow_ = -1;\n    selCol_ = -1;\n    resetView();",
  "    const bool had_ = r_ != nullptr;\n    r_ = r;\n    rangeDb_ = rangeDb;\n    selRow_ = -1;\n    selCol_ = -1;\n    if (keepView_ && had_) clampView(); else resetView();"),
]
txt = {}
for f, old, new in edits:
    p = root / f
    txt.setdefault(f, p.read_text())
done = all(new in txt[f] for f, old, new in edits)
if done:
    print("keep-view patch already applied"); sys.exit(0)
for f, old, new in edits:
    if new in txt[f]: continue
    if txt[f].count(old) != 1:
        print(f"ANCHOR NOT FOUND (or ambiguous) in {f}: {old!r}"); sys.exit(1)
    txt[f] = txt[f].replace(old, new)
for f, t in txt.items():
    (root / f).write_text(t)
print("keep-view patch applied")
