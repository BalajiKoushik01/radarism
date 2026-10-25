#pragma once
// SigAn HTML report: one self-contained file (inline SVG plots, embedded PNG heat-map, no external resources).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include "radar/channel.hpp"
#include "sigan/capture.hpp"
#include "sigan/estimate.hpp"
#include "sigan/process.hpp"

namespace sigan {

inline std::string html_escape(const std::string& s) {
    std::string o;
    for (char ch : s) {
        switch (ch) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            default: o += ch;
        }
    }
    return o;
}

inline std::string num(double v, int prec = 5) {
    if (std::isnan(v)) return "n/a";
    char b[64];
    std::snprintf(b, sizeof b, "%.*g", prec, v);
    return b;
}

// ---------- PNG (stored deflate) + base64 ----------
inline std::uint32_t crc32_bytes(const std::uint8_t* d, std::size_t n, std::uint32_t crc = 0) {
    static std::uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    crc = ~crc;
    for (std::size_t i = 0; i < n; ++i) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

inline void put_be32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 24)); v.push_back(static_cast<std::uint8_t>(x >> 16));
    v.push_back(static_cast<std::uint8_t>(x >> 8)); v.push_back(static_cast<std::uint8_t>(x));
}

inline void png_chunk(std::vector<std::uint8_t>& out, const char* type, const std::vector<std::uint8_t>& data) {
    put_be32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    put_be32(out, crc32_bytes(td.data(), td.size()));
}

inline std::vector<std::uint8_t> png_rgb(const std::vector<std::uint8_t>& rgb, std::uint32_t w, std::uint32_t h) {
    std::vector<std::uint8_t> raw;
    raw.reserve((static_cast<std::size_t>(w) * 3 + 1) * h);
    for (std::uint32_t y = 0; y < h; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * w * 3),
                   rgb.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y + 1) * w * 3));
    }
    std::vector<std::uint8_t> z{0x78, 0x01};
    std::size_t pos = 0;
    while (pos < raw.size()) {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - pos);
        z.push_back(pos + n >= raw.size() ? 1 : 0);
        z.push_back(static_cast<std::uint8_t>(n & 0xFF)); z.push_back(static_cast<std::uint8_t>(n >> 8));
        z.push_back(static_cast<std::uint8_t>(~n & 0xFF)); z.push_back(static_cast<std::uint8_t>((~n >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos), raw.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
    }
    std::uint32_t a = 1, b = 0;
    for (std::uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    put_be32(z, (b << 16) | a);
    std::vector<std::uint8_t> out{0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<std::uint8_t> ihdr;
    put_be32(ihdr, w); put_be32(ihdr, h);
    ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    png_chunk(out, "IHDR", ihdr);
    png_chunk(out, "IDAT", z);
    png_chunk(out, "IEND", {});
    return out;
}

inline std::string base64(const std::vector<std::uint8_t>& d) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (std::size_t i = 0; i < d.size(); i += 3) {
        const std::uint32_t v = (static_cast<std::uint32_t>(d[i]) << 16) | (i + 1 < d.size() ? static_cast<std::uint32_t>(d[i + 1]) << 8 : 0) |
                                (i + 2 < d.size() ? d[i + 2] : 0);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63];
        o += (i + 1 < d.size()) ? t[(v >> 6) & 63] : '=';
        o += (i + 2 < d.size()) ? t[v & 63] : '=';
    }
    return o;
}

// ---------- axes helpers ----------
struct Unit { double scale; const char* name; };
inline Unit pick_unit(double max_abs, const char* base, bool is_range = false) {
    static thread_local std::string keep;
    if (is_range) return max_abs >= 2000.0 ? Unit{1e-3, "km"} : Unit{1.0, "m"};
    if (max_abs >= 1e9) { keep = std::string("G") + base; return {1e-9, keep.c_str()}; }
    if (max_abs >= 1e6) { keep = std::string("M") + base; return {1e-6, keep.c_str()}; }
    if (max_abs >= 1e3) { keep = std::string("k") + base; return {1e-3, keep.c_str()}; }
    if (max_abs >= 1.0 || max_abs == 0.0) { keep = base; return {1.0, keep.c_str()}; }
    if (max_abs >= 1e-3) { keep = std::string("m") + base; return {1e3, keep.c_str()}; }
    if (max_abs >= 1e-6) { keep = std::string("u") + base; return {1e6, keep.c_str()}; }
    keep = std::string("n") + base;
    return {1e9, keep.c_str()};
}

inline std::vector<double> nice_ticks(double lo, double hi, int target = 6) {
    std::vector<double> t;
    if (!(hi > lo)) return t;
    const double raw = (hi - lo) / target;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    const double f = raw / mag;
    const double step = (f < 1.5 ? 1 : f < 3 ? 2 : f < 7 ? 5 : 10) * mag;
    for (double v = std::ceil(lo / step) * step; v <= hi + 1e-9 * step; v += step) t.push_back(std::fabs(v) < 1e-12 * step ? 0.0 : v);
    return t;
}

struct Series {
    std::vector<double> x;
    std::vector<float> y;
    std::string color = "#4fc3f7";
    std::string name;
};
struct VMark { double x; std::string color, label; };

// Line plot; every column keeps its min and max, so no peak is lost to decimation.
inline std::string svg_plot(const std::string& title, const std::string& xlabel, const std::string& ylabel,
                            const std::vector<Series>& series, double xscale, double ylo, double yhi,
                            const std::vector<VMark>& marks = {}, int W = 920, int H = 300) {
    const int L = 62, R = 14, T = 26, B = 40;
    const int pw = W - L - R, ph = H - T - B;
    double xlo = 1e300, xhi = -1e300;
    for (const auto& s : series) if (!s.x.empty()) { xlo = std::min(xlo, s.x.front()); xhi = std::max(xhi, s.x.back()); }
    if (!(xhi > xlo)) { xlo = 0; xhi = 1; }
    auto X = [&](double x) { return L + (x - xlo) / (xhi - xlo) * pw; };
    auto Y = [&](double y) { return T + (1.0 - (std::clamp(y, ylo, yhi) - ylo) / (yhi - ylo)) * ph; };
    std::ostringstream o;
    o << "<svg viewBox=\"0 0 " << W << " " << H << "\" xmlns=\"http://www.w3.org/2000/svg\" class=\"plot\">";
    o << "<rect x=\"" << L << "\" y=\"" << T << "\" width=\"" << pw << "\" height=\"" << ph << "\" class=\"pbg\"/>";
    for (double t : nice_ticks(xlo * xscale, xhi * xscale)) {
        const double px = X(t / xscale);
        o << "<line x1=\"" << px << "\" y1=\"" << T << "\" x2=\"" << px << "\" y2=\"" << T + ph << "\" class=\"grid\"/>";
        o << "<text x=\"" << px << "\" y=\"" << T + ph + 15 << "\" class=\"tick\" text-anchor=\"middle\">" << num(t, 4) << "</text>";
    }
    for (double t : nice_ticks(ylo, yhi, 5)) {
        const double py = Y(t);
        o << "<line x1=\"" << L << "\" y1=\"" << py << "\" x2=\"" << L + pw << "\" y2=\"" << py << "\" class=\"grid\"/>";
        o << "<text x=\"" << L - 6 << "\" y=\"" << py + 4 << "\" class=\"tick\" text-anchor=\"end\">" << num(t, 4) << "</text>";
    }
    for (const auto& s : series) {
        const std::size_t n = s.y.size();
        if (n == 0) continue;
        o << "<polyline fill=\"none\" stroke=\"" << s.color << "\" stroke-width=\"1.1\" points=\"";
        if (n <= static_cast<std::size_t>(pw) * 2) {
            for (std::size_t i = 0; i < n; ++i) o << X(s.x[i]) << "," << Y(s.y[i]) << " ";
        } else {
            for (int c = 0; c < pw; ++c) {
                const std::size_t a = static_cast<std::size_t>(static_cast<double>(c) / pw * static_cast<double>(n));
                const std::size_t b = std::min(n, static_cast<std::size_t>(static_cast<double>(c + 1) / pw * static_cast<double>(n)) + 1);
                float mn = s.y[a], mx = s.y[a];
                std::size_t imn = a, imx = a;
                for (std::size_t i = a; i < b; ++i) {
                    if (s.y[i] < mn) { mn = s.y[i]; imn = i; }
                    if (s.y[i] > mx) { mx = s.y[i]; imx = i; }
                }
                const std::size_t i1 = std::min(imn, imx), i2 = std::max(imn, imx);
                o << X(s.x[i1]) << "," << Y(s.y[i1]) << " ";
                if (i2 != i1) o << X(s.x[i2]) << "," << Y(s.y[i2]) << " ";
            }
        }
        o << "\"/>";
    }
    for (const auto& m : marks) {
        const double px = X(m.x);
        if (px < L || px > L + pw) continue;
        o << "<line x1=\"" << px << "\" y1=\"" << T << "\" x2=\"" << px << "\" y2=\"" << T + ph << "\" stroke=\"" << m.color
          << "\" stroke-width=\"1\" stroke-dasharray=\"4 3\"/>";
        if (!m.label.empty())
            o << "<text x=\"" << px + 3 << "\" y=\"" << T + 11 << "\" class=\"mark\" fill=\"" << m.color << "\">" << html_escape(m.label) << "</text>";
    }
    o << "<text x=\"" << L + pw / 2 << "\" y=\"" << H - 6 << "\" class=\"axl\" text-anchor=\"middle\">" << html_escape(xlabel) << "</text>";
    o << "<text x=\"14\" y=\"" << T + ph / 2 << "\" class=\"axl\" text-anchor=\"middle\" transform=\"rotate(-90 14 " << T + ph / 2 << ")\">" << html_escape(ylabel) << "</text>";
    o << "<text x=\"" << L << "\" y=\"16\" class=\"ptitle\">" << html_escape(title) << "</text>";
    if (series.size() > 1) {
        int lx = L + pw - 4;
        for (auto it = series.rbegin(); it != series.rend(); ++it) {
            if (it->name.empty()) continue;
            const int wtxt = static_cast<int>(it->name.size()) * 6 + 22;
            lx -= wtxt;
            o << "<line x1=\"" << lx << "\" y1=\"13\" x2=\"" << lx + 14 << "\" y2=\"13\" stroke=\"" << it->color << "\" stroke-width=\"2\"/>"
              << "<text x=\"" << lx + 18 << "\" y=\"16\" class=\"tick\">" << html_escape(it->name) << "</text>";
        }
    }
    o << "</svg>";
    return o.str();
}

inline void heat_color(double t, std::uint8_t* c) {   // t in [0,1]
    static const double st[5][3] = {{8, 10, 40}, {20, 70, 170}, {30, 190, 190}, {240, 220, 50}, {255, 70, 40}};
    t = std::clamp(t, 0.0, 1.0) * 4.0;
    const int i = std::min(3, static_cast<int>(t));
    const double f = t - i;
    for (int k = 0; k < 3; ++k) c[k] = static_cast<std::uint8_t>(st[i][k] + f * (st[i + 1][k] - st[i][k]));
}

inline std::string svg_rd(const ProcResult& r, double fs, double t0, int W = 920, int H = 360) {
    const int L = 70, Rm = 16, T = 26, B = 44;
    const int pw = W - L - Rm, ph = H - T - B;
    const std::size_t rows = r.rd_rows, cols = r.rd_cols;
    double mx = 0.0;
    for (float v : r.rd) mx = std::max<double>(mx, v);
    const double lo_db = 10.0 * std::log10(std::max(r.rd_floor_w, 1e-300)) - 3.0;
    const double hi_db = std::max(10.0 * std::log10(std::max(mx, 1e-300)), lo_db + 10.0);
    const std::uint32_t iw = static_cast<std::uint32_t>(std::min<std::size_t>(cols, 1400)), ih = static_cast<std::uint32_t>(rows);
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(iw) * ih * 3);
    for (std::uint32_t y = 0; y < ih; ++y) {
        const std::size_t row = rows - 1 - y;   // +Doppler at the top
        for (std::uint32_t x = 0; x < iw; ++x) {
            const std::size_t a = static_cast<std::size_t>(x) * cols / iw, b = std::max(a + 1, static_cast<std::size_t>(x + 1) * cols / iw);
            float v = 0.0f;
            for (std::size_t j = a; j < b && j < cols; ++j) v = std::max(v, r.rd[row * cols + j]);
            heat_color((10.0 * std::log10(std::max<double>(v, 1e-300)) - lo_db) / (hi_db - lo_db), &rgb[(static_cast<std::size_t>(y) * iw + x) * 3]);
        }
    }
    const std::string png = base64(png_rgb(rgb, iw, ih));
    const double r0 = radar::range_from_bin(wrap_bins(static_cast<double>(r.rd_gate_start) - t0, static_cast<double>(r.Ns)), fs);
    const double r1 = r0 + radar::range_from_bin(static_cast<double>(cols), fs);
    const double fd_lo = -static_cast<double>(rows / 2) * r.doppler_res_hz, fd_hi = static_cast<double>(rows - rows / 2) * r.doppler_res_hz;
    const Unit ru = pick_unit(std::max(std::fabs(r0), std::fabs(r1)), "m", true);
    const Unit du = pick_unit(std::max(std::fabs(fd_lo), std::fabs(fd_hi)), "Hz");
    std::ostringstream o;
    o << "<svg viewBox=\"0 0 " << W << " " << H << "\" xmlns=\"http://www.w3.org/2000/svg\" class=\"plot\">";
    o << "<image x=\"" << L << "\" y=\"" << T << "\" width=\"" << pw << "\" height=\"" << ph << "\" preserveAspectRatio=\"none\" "
      << "style=\"image-rendering:pixelated\" href=\"data:image/png;base64," << png << "\"/>";
    for (double t : nice_ticks(r0 * ru.scale, r1 * ru.scale)) {
        const double px = L + (t / ru.scale - r0) / (r1 - r0) * pw;
        o << "<line x1=\"" << px << "\" y1=\"" << T + ph << "\" x2=\"" << px << "\" y2=\"" << T + ph + 4 << "\" class=\"axis\"/>"
          << "<text x=\"" << px << "\" y=\"" << T + ph + 16 << "\" class=\"tick\" text-anchor=\"middle\">" << num(t, 4) << "</text>";
    }
    for (double t : nice_ticks(fd_lo * du.scale, fd_hi * du.scale, 5)) {
        const double py = T + (1.0 - (t / du.scale - fd_lo) / (fd_hi - fd_lo)) * ph;
        o << "<line x1=\"" << L - 4 << "\" y1=\"" << py << "\" x2=\"" << L << "\" y2=\"" << py << "\" class=\"axis\"/>"
          << "<text x=\"" << L - 7 << "\" y=\"" << py + 4 << "\" class=\"tick\" text-anchor=\"end\">" << num(t, 4) << "</text>";
    }
    for (const auto& d : r.rd_dets) {
        const double px = L + (d.range_m - r0) / (r1 - r0) * pw;
        const double py = T + (1.0 - (d.doppler_hz - fd_lo) / (fd_hi - fd_lo)) * ph;
        if (px < L || px > L + pw || py < T || py > T + ph) continue;
        o << "<circle cx=\"" << px << "\" cy=\"" << py << "\" r=\"7\" fill=\"none\" stroke=\"#fff\" stroke-width=\"1.5\"/>";
    }
    o << "<text x=\"" << L + pw / 2 << "\" y=\"" << H - 6 << "\" class=\"axl\" text-anchor=\"middle\">Range [" << ru.name << "]</text>";
    o << "<text x=\"14\" y=\"" << T + ph / 2 << "\" class=\"axl\" text-anchor=\"middle\" transform=\"rotate(-90 14 " << T + ph / 2 << ")\">Doppler [" << du.name << "]</text>";
    o << "<text x=\"" << L << "\" y=\"16\" class=\"ptitle\">Range-Doppler map (colour: " << num(lo_db, 4) << " to " << num(hi_db, 4)
      << " dB re 1 W; circles = 2-D CFAR detections)</text></svg>";
    return o.str();
}

inline const char* kCss = R"CSS(
body{background:#10141a;color:#d7dde5;font:14px/1.5 -apple-system,Segoe UI,Roboto,Helvetica,Arial,sans-serif;margin:0}
.wrap{max-width:1000px;margin:0 auto;padding:24px 20px 60px}
h1{font-size:22px;margin:0 0 4px}h2{font-size:16px;margin:30px 0 8px;border-bottom:1px solid #2a3340;padding-bottom:4px;color:#9fd3ff}
.sub{color:#8b97a6;margin-bottom:16px}
table{border-collapse:collapse;width:100%;margin:6px 0 10px}th,td{text-align:left;padding:5px 9px;border-bottom:1px solid #222b36}
th{color:#8b97a6;font-weight:600;font-size:12px;text-transform:uppercase;letter-spacing:.04em}
td.n{font-variant-numeric:tabular-nums}
.b{display:inline-block;padding:1px 8px;border-radius:9px;font-size:11px}
.b.file{background:#173d2b;color:#6fe3a2}.b.est{background:#4a3a12;color:#ffd166}.b.def{background:#4a2420;color:#ff9a8a}.b.usr{background:#1c3350;color:#8cc4ff}.b.unk{background:#333;color:#aaa}
.plot{width:100%;height:auto;background:#0b0f14;border:1px solid #222b36;border-radius:6px;margin:6px 0}
.pbg{fill:#0b0f14}.grid{stroke:#1e2733;stroke-width:1}.axis{stroke:#6b7787}
.tick{fill:#8b97a6;font-size:11px}.axl{fill:#aab5c4;font-size:12px}.ptitle{fill:#e6edf5;font-size:13px;font-weight:600}.mark{font-size:10px}
.note{background:#1b2230;border-left:3px solid #ffd166;padding:8px 12px;margin:6px 0;border-radius:3px}
.ok{border-left-color:#6fe3a2}.sum{background:#141b25;border:1px solid #2a3340;border-radius:8px;padding:10px 16px;margin:10px 0}
.sum b{color:#fff}.foot{margin-top:40px;color:#6b7787;font-size:12px}
)CSS";

inline std::string badge(Src s) {
    const char* cls = s == Src::File ? "file" : s == Src::Estimated ? "est" : s == Src::Default ? "def" : s == Src::User ? "usr" : "unk";
    return std::string("<span class=\"b ") + cls + "\">" + src_name(s) + "</span>";
}

template <class T>
inline void meta_row(std::ostringstream& o, const char* name, const Field<T>& f, const std::string& val) {
    o << "<tr><td>" << name << "</td><td class=\"n\">" << (f.known() ? val : std::string("unknown")) << "</td><td>" << badge(f.src) << "</td></tr>";
}

inline std::string build_report(const Capture& c, const Estimate& e, const ProcResult& r, const ProcOptions& opt) {
    const Meta& m = c.meta;
    const double fs = m.fs.v;
    std::ostringstream o;
    o << "<!doctype html><html><head><meta charset=\"utf-8\"><title>SigAn report - " << html_escape(c.path) << "</title><style>" << kCss
      << "</style></head><body><div class=\"wrap\">";
    char when[64];
    const std::time_t now = std::time(nullptr);
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", std::localtime(&now));
    o << "<h1>Signal analysis report</h1><div class=\"sub\">" << html_escape(c.path) << " &middot; " << c.format << " &middot; "
      << num(c.file_mb, 4) << " MB &middot; " << when << "</div>";

    // ---- summary ----
    o << "<div class=\"sum\">";
    if (!r.peaks.empty() && r.K > 0) {
        const auto& p = r.peaks[0];
        o << "Strongest return: <b>" << fmt_si(p.range_m, "m") << "</b> at <b>" << num(p.snr_db, 4) << " dB</b> above the noise floor"
          << (r.K > 1 ? " (" + std::to_string(r.K) + " pulses integrated)" : "") << ". ";
    }
    if (!r.rd_dets.empty()) {
        const auto& d = r.rd_dets[0];
        o << "Best range-Doppler detection: <b>" << fmt_si(d.range_m, "m") << "</b>, Doppler <b>" << fmt_si(d.doppler_hz, "Hz") << "</b>";
        if (!std::isnan(d.velocity_mps)) o << ", radial velocity <b>" << num(d.velocity_mps, 4) << " m/s</b> (+ = closing)";
        o << ". ";
    }
    if (m.waveform.known()) o << "Waveform: <b>" << wf_name(m.waveform.v) << "</b>" << (e.class_detail.empty() ? "" : " (" + e.class_detail + ")") << ". ";
    if (!r.signal_present) o << "<b>No signal found.</b> ";
    if (r.peaks.empty() && r.rd_dets.empty() && r.signal_present && r.K > 0) o << "No target above the detection threshold. ";
    o << "</div>";

    // ---- parameters ----
    o << "<h2>Signal parameters</h2><table><tr><th>Parameter</th><th>Value</th><th>Source</th></tr>";
    meta_row(o, "Sample rate", m.fs, fmt_si(m.fs.v, "Hz"));
    meta_row(o, "Carrier frequency", m.fc, fmt_si(m.fc.v, "Hz"));
    meta_row(o, "Waveform", m.waveform, wf_name(m.waveform.v));
    meta_row(o, "Pulse width", m.tau, fmt_si(m.tau.v, "s"));
    meta_row(o, "PRI", m.pri, fmt_si(m.pri.v, "s") + "  (PRF " + fmt_si(m.pri.v > 0 ? 1.0 / m.pri.v : 0, "Hz") + ")");
    meta_row(o, "Bandwidth", m.bandwidth, fmt_si(m.bandwidth.v, "Hz"));
    if (m.chirp_rate.known()) meta_row(o, "Chirp rate", m.chirp_rate, fmt_si(m.chirp_rate.v, "Hz/s"));
    if (m.code_length.known()) meta_row(o, "Code length", m.code_length, std::to_string(m.code_length.v));
    if (m.center_offset.known()) meta_row(o, "Frequency offset of the pulse", m.center_offset, fmt_si(m.center_offset.v, "Hz"));
    if (m.t0_samples.known()) meta_row(o, "Range zero (transmit instant)", m.t0_samples, num(m.t0_samples.v, 6) + " samples");
    o << "</table>";
    if (e.noise_w > 0.0)
        o << "<table><tr><th>Measured</th><th>Value</th></tr><tr><td>Noise power per sample</td><td class=\"n\">" << num(e.noise_w) << " W (|x|&sup2;)</td></tr>"
          << "<tr><td>Input SNR per sample</td><td class=\"n\">" << num(e.snr_in_db, 4) << " dB</td></tr>"
          << "<tr><td>Pulses found in the record</td><td class=\"n\">" << (e.continuous ? std::string("continuous signal") : std::to_string(e.pulses.size())) << "</td></tr>"
          << (r.K ? "<tr><td>Pulses processed</td><td class=\"n\">" + std::to_string(r.K) + "</td></tr>" : std::string())
          << (r.n_pulse ? "<tr><td>Matched-filter gain</td><td class=\"n\">" + num(r.mf_gain_db, 4) + " dB</td></tr>" : std::string())
          << "</table>";

    // ---- notes ----
    std::vector<std::string> notes = c.notes;
    notes.insert(notes.end(), r.notes.begin(), r.notes.end());
    if (!r.replica_source.empty()) notes.push_back("Matched-filter replica: " + r.replica_source + ".");
    if (!notes.empty()) {
        o << "<h2>What was assumed or could not be done</h2>";
        for (const auto& n : notes) o << "<div class=\"note\">" << html_escape(n) << "</div>";
    }

    // ---- plots ----
    o << "<h2>Plots</h2>";
    if (!c.rx.empty()) {
        // time domain: power in dB
        const std::size_t N = c.rx.size();
        Series s;
        s.x.resize(N);
        s.y.resize(N);
        float pk = 0;
        for (std::size_t i = 0; i < N; ++i) { s.x[i] = static_cast<double>(i) / fs; s.y[i] = std::norm(c.rx[i]); pk = std::max(pk, s.y[i]); }
        const double ref = std::max<double>(pk, 1e-300);
        for (auto& v : s.y) v = static_cast<float>(10.0 * std::log10(std::max<double>(v, 1e-300) / ref));
        const Unit tu = pick_unit(static_cast<double>(N) / fs, "s");
        std::vector<VMark> mk;
        for (const auto& p : e.pulses) mk.push_back({p.start / fs, "#ffd166", ""});
        if (mk.size() > 40) mk.clear();
        o << svg_plot("Received power vs time (dB re peak; dashed = detected pulse starts)", std::string("Time [") + tu.name + "]", "dB",
                      {s}, tu.scale, -60.0, 3.0, mk);
        // spectrum
        if (!r.psd_db.empty()) {
            Series sp;
            for (std::size_t i = 0; i < r.psd_db.size(); ++i) { sp.x.push_back(r.psd_f[i]); sp.y.push_back(r.psd_db[i]); }
            sp.color = "#9be564";
            const Unit fu = pick_unit(fs / 2.0, "Hz");
            o << svg_plot("Power spectral density (Welch, Hann; dB re peak)", std::string("Frequency [") + fu.name + "]", "dB", {sp}, fu.scale, -80.0, 3.0);
            o << "<div class=\"sub\">Spectral peak at " << fmt_si(r.psd_peak_f, "Hz") << ", peak " << num(r.psd_peak_to_median_db, 4)
              << " dB above the median level, 99 % occupied bandwidth " << fmt_si(r.bw99, "Hz") << ".</div>";
        }
    }
    if (!r.prof_int.empty()) {
        const std::size_t n = r.prof_int.size();
        const double fl = std::max(r.floor_w, 1e-300);
        auto to_db = [&](const std::vector<float>& v) {
            Series s;
            s.x.resize(v.size());
            s.y.resize(v.size());
            for (std::size_t i = 0; i < v.size(); ++i) {
                s.x[i] = radar::range_from_bin(static_cast<double>(i) - r.t0, fs);
                s.y[i] = static_cast<float>(10.0 * std::log10(std::max<double>(v[i], 1e-300) / fl));
            }
            return s;
        };
        Series s0 = to_db(r.prof_first);
        s0.color = "#5b8bb0"; s0.name = "pulse 1";
        Series s1 = to_db(r.prof_int);
        s1.color = "#4fc3f7"; s1.name = r.K > 1 ? std::to_string(r.K) + " pulses integrated" : "pulse 1";
        std::vector<Series> ser;
        if (r.K > 1) ser.push_back(s0);
        ser.push_back(s1);
        if (!r.cfar_thr.empty()) {
            Series th = to_db(r.cfar_thr);
            th.color = "#ff7043"; th.name = "CFAR threshold (pulse 1)";
            ser.push_back(th);
        }
        double ymax = 10.0;
        for (const auto& p : r.peaks) ymax = std::max(ymax, p.snr_db + 6.0);
        const double rmax = radar::range_from_bin(static_cast<double>(n), fs);
        const Unit ru = pick_unit(rmax, "m", true);
        std::vector<VMark> mk;
        for (const auto& p : r.peaks) if (p.above_threshold && !p.sidelobe) mk.push_back({p.range_m, "#ffd166", fmt_si(p.range_m, "m")});
        if (mk.size() > 8) mk.resize(8);
        o << svg_plot("Range profile after matched filtering (dB above floor)",
                      std::string("Range [") + ru.name + "]", "dB", ser, ru.scale, -5.0, std::ceil(ymax / 10.0) * 10.0, mk);
    }
    if (r.has_rd && !r.rd.empty()) o << svg_rd(r, fs, r.t0);

    // ---- tables ----
    auto peak_table = [&](const char* title, const std::vector<RangePeak>& v, bool snr_gate) {
        o << "<h2>" << title << "</h2>";
        if (v.empty()) { o << "<div class=\"note\">none</div>"; return; }
        o << "<table><tr><th>#</th><th>Range</th><th>Range [m]</th><th>Bin (refined)</th><th>SNR above floor</th><th></th></tr>";
        int k = 1;
        for (const auto& p : v) {
            o << "<tr><td>" << k++ << "</td><td class=\"n\">" << fmt_si(p.range_m, "m") << "</td><td class=\"n\">" << num(p.range_m, 8) << "</td><td class=\"n\">"
              << num(p.bin_refined, 8) << "</td><td class=\"n\">" << num(p.snr_db, 4) << " dB</td><td>"
              << (snr_gate && !p.above_threshold ? "below threshold" : (p.sidelobe ? "probable sidelobe of a stronger peak" : "")) << "</td></tr>";
        }
        o << "</table>";
    };
    peak_table(("Peaks of the range profile (threshold " + num(r.peak_thr_db, 3) + " dB above the floor)").c_str(), r.peaks, true);
    if (r.cfar_done) {
        peak_table(("CFAR detections, pulse 1 (Pfa " + num(opt.pfa, 2) + (r.cfar_neff > 0 ? ", " + num(r.cfar_neff, 4) + " effective cells" : std::string()) + ")").c_str(),
                   r.cfar_dets, false);
    }
    if (r.has_rd) {
        o << "<h2>Range-Doppler detections (2-D CFAR, Pfa " << num(opt.rd_pfa, 2) << ")</h2>";
        if (r.rd_dets.empty()) o << "<div class=\"note\">none</div>";
        else {
            o << "<table><tr><th>#</th><th>Range</th><th>Doppler</th><th>Velocity</th><th>SNR</th></tr>";
            int k = 1;
            for (const auto& d : r.rd_dets)
                o << "<tr><td>" << k++ << "</td><td class=\"n\">" << fmt_si(d.range_m, "m") << "</td><td class=\"n\">" << fmt_si(d.doppler_hz, "Hz")
                  << "</td><td class=\"n\">" << (std::isnan(d.velocity_mps) ? std::string("n/a") : num(d.velocity_mps, 5) + " m/s")
                  << "</td><td class=\"n\">" << num(d.snr_db, 4) << " dB</td></tr>";
            o << "</table>";
        }
    }

    // ---- limits ----
    o << "<h2>Resolution and limits</h2><table><tr><th>Quantity</th><th>Value</th></tr>";
    if (m.bandwidth.known() && m.bandwidth.v > 0)
        o << "<tr><td>Range resolution (c / 2B)</td><td class=\"n\">" << fmt_si(radar::kSpeedOfLight / (2.0 * m.bandwidth.v), "m") << "</td></tr>";
    if (m.pri.known()) o << "<tr><td>Unambiguous range (c &middot; PRI / 2)</td><td class=\"n\">" << fmt_si(radar::kSpeedOfLight * m.pri.v / 2.0, "m") << "</td></tr>";
    if (m.tau.known()) o << "<tr><td>Blind range (c &middot; tau / 2)</td><td class=\"n\">" << fmt_si(radar::kSpeedOfLight * m.tau.v / 2.0, "m") << "</td></tr>";
    if (m.fc.known() && m.fc.v > 0 && m.pri.known()) {
        const double lam = radar::kSpeedOfLight / m.fc.v;
        o << "<tr><td>Wavelength</td><td class=\"n\">" << fmt_si(lam, "m") << "</td></tr>"
          << "<tr><td>Unambiguous velocity</td><td class=\"n\">&plusmn; " << num(lam / (4.0 * m.pri.v), 5) << " m/s</td></tr>";
        if (r.rd_pulses > 1)
            o << "<tr><td>Velocity resolution</td><td class=\"n\">" << num(lam / (2.0 * m.pri.v * static_cast<double>(r.rd_pulses)), 4) << " m/s</td></tr>";
    }
    if (r.doppler_res_hz > 0) o << "<tr><td>Doppler bin spacing</td><td class=\"n\">" << fmt_si(r.doppler_res_hz, "Hz") << "</td></tr>";
    o << "</table>";

    // ---- truth check ----
    if (c.truth.present) {
        o << "<h2>Check against the values stored by RadarSim</h2><table><tr><th>Quantity</th><th>Stored in file</th><th>Measured here</th><th>Error</th></tr>";
        double rm = std::numeric_limits<double>::quiet_NaN(), vm = rm;
        if (!r.rd_dets.empty()) { rm = r.rd_dets[0].range_m; vm = r.rd_dets[0].velocity_mps; }
        else if (!r.peaks.empty()) rm = r.peaks[0].range_m;
        if (!r.peaks.empty() && r.rd_dets.empty()) rm = r.peaks[0].range_m;
        o << "<tr><td>Target range</td><td class=\"n\">" << num(c.truth.range_m, 8) << " m</td><td class=\"n\">" << num(rm, 8) << " m</td><td class=\"n\">"
          << num(rm - c.truth.range_m, 4) << " m</td></tr>";
        if (!std::isnan(vm))
            o << "<tr><td>Radial velocity</td><td class=\"n\">" << num(c.truth.velocity_mps, 5) << " m/s</td><td class=\"n\">" << num(vm, 5)
              << " m/s</td><td class=\"n\">" << num(vm - c.truth.velocity_mps, 4) << " m/s</td></tr>";
        o << "</table>";
    }
    o << "<div class=\"foot\">Generated by SigAn (companion to RadarSim). Values marked \"estimated\" or \"default\" were not in the file; check them before relying on the numbers.</div>";
    o << "</div></body></html>";
    return o.str();
}

}  // namespace sigan
