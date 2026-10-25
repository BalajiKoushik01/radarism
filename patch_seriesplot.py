#!/usr/bin/env python3
"""Adds setMarkers() to gui/SeriesPlot (additive, all-or-nothing, idempotent)."""
import sys
h, c = 'gui/SeriesPlot.h', 'gui/SeriesPlot.cpp'
H, C = open(h).read(), open(c).read()
if 'setMarkers' in H:
    print('SeriesPlot already patched'); sys.exit(0)
a1 = '    void clearSeries();\n'
a2 = '    std::vector<float> grid_, line_;\n};'
a3 = '    // Legend\n'
for name, txt, a in (('h/clearSeries', H, a1), ('h/grid_', H, a2), ('cpp/Legend', C, a3)):
    if txt.count(a) != 1:
        print('ANCHOR NOT FOUND (%s) - nothing changed' % name); sys.exit(1)
H = H.replace(a1, a1 + '    // Vertical dashed markers at display-unit x positions, each with an optional label (peak detections etc.)\n'
                       '    void setMarkers(std::vector<std::pair<double, QString>> m) { markers_ = std::move(m); update(); }\n', 1)
H = H.replace(a2, '    std::vector<float> grid_, line_;\n    std::vector<std::pair<double, QString>> markers_;\n};', 1)
if '#include <utility>' not in H:
    H = H.replace('#include <vector>', '#include <utility>\n#include <vector>', 1)
block = '''    // Vertical markers (peak detections, pulse starts)
    if (!markers_.empty()) {
        p.save();
        p.setClipRect(pr);
        int level = 0;
        for (const auto& mk : markers_) {
            if (mk.first < viewXMin_ || mk.first > viewXMax_) continue;
            const double x = px(mk.first);
            p.setPen(QPen(QColor(255, 209, 102, 200), 1.2, Qt::DashLine));
            p.drawLine(QPointF(x, pr.top()), QPointF(x, pr.bottom()));
            if (!mk.second.isEmpty()) {
                p.setPen(QColor(255, 209, 102));
                p.drawText(QPointF(x + 4, pr.top() + 32 + 14 * (level++ % 4)), mk.second);
            }
        }
        p.restore();
    }

'''
C = C.replace(a3, block + a3, 1)
open(h, 'w').write(H); open(c, 'w').write(C)
print('SeriesPlot patched')
