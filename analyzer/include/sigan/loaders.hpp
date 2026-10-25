#pragma once
// SigAn loaders: RadarSim HDF5, RadarSim bin+JSON sidecar, SigMF, raw I/Q, CSV.
// Missing metadata is left Unknown here; the estimator, the user prompts or the defaults fill it in later.
#include <hdf5.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "radar/export_hdf5.hpp"
#include "radar/exporters.hpp"
#include "radar/fft.hpp"
#include "radar/waveforms.hpp"
#include "sigan/capture.hpp"

namespace sigan {

namespace fs_ = std::filesystem;

// ---------- tiny JSON helpers (flat key lookup is enough for our sidecars) ----------
inline bool json_find(const std::string& t, const std::string& key, std::size_t& pos) {
    const std::string k = "\"" + key + "\"";
    std::size_t p = t.find(k);
    if (p == std::string::npos) return false;
    p = t.find(':', p + k.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < t.size() && std::isspace(static_cast<unsigned char>(t[p]))) ++p;
    pos = p;
    return true;
}
inline bool json_num(const std::string& t, const std::string& key, double& out) {
    std::size_t p;
    if (!json_find(t, key, p)) return false;
    char* end = nullptr;
    const double v = std::strtod(t.c_str() + p, &end);
    if (end == t.c_str() + p) return false;
    out = v;
    return true;
}
inline bool json_str(const std::string& t, const std::string& key, std::string& out) {
    std::size_t p;
    if (!json_find(t, key, p) || p >= t.size() || t[p] != '"') return false;
    const std::size_t e = t.find('"', p + 1);
    if (e == std::string::npos) return false;
    out = t.substr(p + 1, e - p - 1);
    return true;
}
inline std::string read_text(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// ---------- sample decoding ----------
enum class RawFmt { CF32, CI16, CU8, CI8, RF32, RI16, RI8 };

inline bool parse_rawfmt(std::string s, RawFmt& f) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (s == "cf32" || s == "cf32_le" || s == "float32" || s == "fc32") { f = RawFmt::CF32; return true; }
    if (s == "ci16" || s == "ci16_le" || s == "int16" || s == "sc16") { f = RawFmt::CI16; return true; }
    if (s == "cu8") { f = RawFmt::CU8; return true; }
    if (s == "ci8" || s == "sc8") { f = RawFmt::CI8; return true; }
    if (s == "rf32" || s == "rf32_le") { f = RawFmt::RF32; return true; }
    if (s == "ri16" || s == "ri16_le") { f = RawFmt::RI16; return true; }
    if (s == "ri8") { f = RawFmt::RI8; return true; }
    return false;
}
inline bool is_real(RawFmt f) { return f == RawFmt::RF32 || f == RawFmt::RI16 || f == RawFmt::RI8; }
inline std::size_t bytes_per_value(RawFmt f) {
    switch (f) {
        case RawFmt::CF32: case RawFmt::RF32: return 4;
        case RawFmt::CI16: case RawFmt::RI16: return 2;
        default: return 1;
    }
}

// Analytic signal of a real record (FFT method): the negative frequencies are removed.
inline radar::CBuffer analytic_signal(const std::vector<float>& x) {
    const std::size_t n = x.size();
    if (n < 4) throw std::runtime_error("record too short");
    radar::CBuffer a(n), A(n), B(n);
    for (std::size_t i = 0; i < n; ++i) a[i] = radar::cf32{x[i], 0.0f};
    radar::Fft fwd(n, true), inv(n, false);
    fwd.execute(a.data(), A.data());
    for (std::size_t k = 0; k < n; ++k) {
        float g = 0.0f;
        if (k == 0 || (n % 2 == 0 && k == n / 2)) g = 1.0f;
        else if (k < (n + 1) / 2) g = 2.0f;
        A[k] *= g;
    }
    inv.execute(A.data(), B.data());
    const float s = 1.0f / static_cast<float>(n);
    for (auto& v : B) v *= s;
    return B;
}

// Reads a headerless binary file. scale: stored = original * scale (original = stored / scale).
inline radar::CBuffer read_raw(const std::string& path, RawFmt fmt, double scale, bool& was_real) {
    const std::uintmax_t bytes = fs_::file_size(path);
    const std::size_t vals = static_cast<std::size_t>(bytes / bytes_per_value(fmt));
    was_real = is_real(fmt);
    const std::size_t n = was_real ? vals : vals / 2;
    if (n < 4) throw std::runtime_error("file has fewer than 4 samples: " + path);
    radar::FilePtr f = radar::open_file(path, "rb");
    const double inv = (scale > 0.0) ? 1.0 / scale : 1.0;
    constexpr std::size_t kChunk = 1u << 16;
    std::vector<float> real_out;
    radar::CBuffer out;
    if (was_real) real_out.resize(n); else out.resize(n);
    std::vector<unsigned char> buf(kChunk * 2 * 4);
    std::size_t done = 0;
    const std::size_t per = was_real ? 1 : 2;
    while (done < n) {
        const std::size_t m = std::min(kChunk, n - done);
        const std::size_t nb = m * per * bytes_per_value(fmt);
        if (std::fread(buf.data(), 1, nb, f.get()) != nb) throw std::runtime_error("short read: " + path);
        for (std::size_t j = 0; j < m; ++j) {
            double a = 0.0, b = 0.0;
            switch (fmt) {
                case RawFmt::CF32: { float v[2]; std::memcpy(v, &buf[j * 8], 8); a = v[0]; b = v[1]; break; }
                case RawFmt::RF32: { float v; std::memcpy(&v, &buf[j * 4], 4); a = v; break; }
                case RawFmt::CI16: { std::int16_t v[2]; std::memcpy(v, &buf[j * 4], 4); a = v[0]; b = v[1]; break; }
                case RawFmt::RI16: { std::int16_t v; std::memcpy(&v, &buf[j * 2], 2); a = v; break; }
                case RawFmt::CU8: a = static_cast<double>(buf[j * 2]) - 127.5; b = static_cast<double>(buf[j * 2 + 1]) - 127.5; break;
                case RawFmt::CI8: a = static_cast<std::int8_t>(buf[j * 2]); b = static_cast<std::int8_t>(buf[j * 2 + 1]); break;
                case RawFmt::RI8: a = static_cast<std::int8_t>(buf[j]); break;
            }
            if (was_real) real_out[done + j] = static_cast<float>(a * inv);
            else out[done + j] = radar::cf32{static_cast<float>(a * inv), static_cast<float>(b * inv)};
        }
        done += m;
    }
    if (was_real) return analytic_signal(real_out);
    return out;
}

// ---------- RadarSim HDF5 ----------
inline bool h5_has(hid_t f, const char* name) { return H5Lexists(f, name, H5P_DEFAULT) > 0; }

inline bool h5_attr_get(hid_t f, const char* name, double& out) {
    if (H5Aexists(f, name) <= 0) return false;
    radar::H5Handle a(H5Aopen(f, name, H5P_DEFAULT), H5Aclose, name);
    return H5Aread(a.get(), H5T_NATIVE_DOUBLE, &out) >= 0;
}
inline bool h5_attr_get_str(hid_t f, const char* name, std::string& out) {
    if (H5Aexists(f, name) <= 0) return false;
    radar::H5Handle a(H5Aopen(f, name, H5P_DEFAULT), H5Aclose, name);
    radar::H5Handle t(H5Aget_type(a.get()), H5Tclose, "attr type");
    const std::size_t sz = H5Tget_size(t.get());
    std::vector<char> b(sz + 1, 0);
    if (H5Aread(a.get(), t.get(), b.data()) < 0) return false;
    out = b.data();
    return true;
}
inline radar::CBuffer h5_read_complex(hid_t f, const char* name) {
    radar::H5Handle ds(H5Dopen2(f, name, H5P_DEFAULT), H5Dclose, name);
    radar::H5Handle sp(H5Dget_space(ds.get()), H5Sclose, "space");
    const hssize_t n = H5Sget_simple_extent_npoints(sp.get());
    if (n <= 0) throw std::runtime_error(std::string("empty dataset: ") + name);
    radar::CBuffer out(static_cast<std::size_t>(n));
    radar::H5Handle ct = radar::h5_complex_type();
    if (H5Dread(ds.get(), ct.get(), H5S_ALL, H5S_ALL, H5P_DEFAULT, out.data()) < 0)
        throw std::runtime_error(std::string("cannot read dataset: ") + name);
    return out;
}

inline Capture load_radarsim_h5(const std::string& path) {
    Capture c;
    c.path = path;
    c.format = "RadarSim HDF5";
    radar::H5Handle file(H5Fopen(path.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT), H5Fclose, "open file");
    const hid_t f = file.get();
    double v = 0.0;
    if (h5_attr_get(f, "sample_rate_hz", v)) c.meta.fs.set(v, Src::File);
    if (h5_attr_get(f, "carrier_hz", v)) c.meta.fc.set(v, Src::File);
    if (h5_attr_get(f, "pri_s", v)) c.meta.pri.set(v, Src::File);
    if (h5_attr_get(f, "pulse_width_s", v)) c.meta.tau.set(v, Src::File);
    if (h5_attr_get(f, "sweep_bandwidth_hz", v) && v > 0) c.meta.bandwidth.set(v, Src::File);
    if (h5_attr_get(f, "code_length", v)) c.meta.code_length.set(static_cast<int>(v), Src::File);
    std::string w;
    if (h5_attr_get_str(f, "waveform", w)) {
        WfKind k = WfKind::Unknown;
        if (w == "CW") k = WfKind::CW; else if (w == "Pulse") k = WfKind::Pulse; else if (w == "LFM") k = WfKind::LFM;
        else if (w == "Barker") k = WfKind::Barker; else if (w == "Frank") k = WfKind::Frank;
        if (k != WfKind::Unknown) c.meta.waveform.set(k, Src::File);
    }
    double r = 0, vel = 0, snr = 0;
    if (h5_attr_get(f, "target_range_m", r) && h5_attr_get(f, "target_velocity_mps", vel)) {
        c.truth.present = true;
        c.truth.range_m = r;
        c.truth.velocity_mps = vel;
        if (!h5_attr_get(f, "snr_input_db", snr)) h5_attr_get(f, "input_snr_db", snr);
        c.truth.snr_in_db = snr;
    }
    double np = 0;
    if (h5_has(f, "rx")) {
        c.rx = h5_read_complex(f, "rx");
        if (h5_has(f, "tx_clean")) {
            c.ref = h5_read_complex(f, "tx_clean");
            if (h5_attr_get(f, "num_pulse_samples", np)) c.ref_active = static_cast<std::size_t>(np);
        }
        c.meta.t0_samples.set(0.0, Src::File);   // RadarSim: sample 0 = transmit start
    }
    if (h5_has(f, "rd_power")) {   // CPI export: processed range-Doppler map
        radar::H5Handle ds(H5Dopen2(f, "rd_power", H5P_DEFAULT), H5Dclose, "rd_power");
        double rows = 0, cols = 0, gs = 0, dres = 0, prf = 0;
        h5_attr_get(f, "doppler_rows", rows);
        h5_attr_get(f, "gate_len", cols);
        h5_attr_get(f, "gate_start_bin", gs);
        h5_attr_get(f, "doppler_resolution_hz", dres);
        h5_attr_get(f, "prf_hz", prf);
        c.rd.rows = static_cast<std::size_t>(rows);
        c.rd.cols = static_cast<std::size_t>(cols);
        c.rd.gate_start = static_cast<std::size_t>(gs);
        c.rd.doppler_res_hz = dres;
        c.rd.prf_hz = prf;
        c.rd.power.resize(c.rd.rows * c.rd.cols);
        if (c.rd.rows == 0 || c.rd.cols == 0 ||
            H5Dread(ds.get(), H5T_NATIVE_FLOAT, H5S_ALL, H5S_ALL, H5P_DEFAULT, c.rd.power.data()) < 0)
            throw std::runtime_error("cannot read rd_power");
        c.notes.push_back("This file is an already processed range-Doppler map (no raw I/Q). Only map-level analysis is possible.");
    }
    if (c.rx.empty() && c.rd.rows == 0) throw std::runtime_error("HDF5 file has neither /rx nor /rd_power");
    return c;
}

// ---------- bin + JSON sidecar (RadarSim export or any file with the same sidecar keys) ----------
inline Capture load_bin(const std::string& path, const std::string& fmt_hint, bool* hint_used = nullptr) {
    Capture c;
    c.path = path;
    const std::string side = path + ".json";
    double scale = 1.0;
    RawFmt fmt = RawFmt::CF32;
    bool have_fmt = false;
    if (fs_::exists(side)) {
        const std::string t = read_text(side);
        double v = 0.0;
        std::string s;
        if (json_num(t, "sample_rate_hz", v)) c.meta.fs.set(v, Src::File);
        if (json_num(t, "carrier_hz", v)) c.meta.fc.set(v, Src::File);
        if (json_num(t, "pri_s", v)) c.meta.pri.set(v, Src::File);
        if (json_num(t, "pulse_width_s", v)) c.meta.tau.set(v, Src::File);
        if (json_num(t, "scale_counts_per_unit", v) && v > 0) scale = v;
        if (json_str(t, "format", s)) have_fmt = parse_rawfmt(s, fmt);
        c.format = "bin + JSON sidecar";
    } else {
        c.format = "raw binary";
    }
    if (!fmt_hint.empty()) {
        RawFmt f2;
        if (!parse_rawfmt(fmt_hint, f2)) throw std::runtime_error("unknown --format '" + fmt_hint + "' (use cf32, ci16, cu8, ci8, rf32, ri16, ri8)");
        fmt = f2;
        have_fmt = true;
        if (hint_used) *hint_used = true;
    }
    if (!have_fmt) {
        fmt = RawFmt::CF32;
        c.notes.push_back("Sample format not stated: assumed interleaved float32 I/Q (cf32). Use --format to change.");
    }
    bool was_real = false;
    c.rx = read_raw(path, fmt, scale, was_real);
    if (was_real) c.notes.push_back("Real-valued samples: converted to an analytic (I/Q) signal with an FFT-based Hilbert transform.");
    return c;
}

// ---------- SigMF ----------
inline Capture load_sigmf(const std::string& meta_path) {
    const std::string t = read_text(meta_path);
    std::string stem = meta_path.substr(0, meta_path.size() - std::string(".sigmf-meta").size());
    std::string data = stem + ".sigmf-data";
    if (!fs_::exists(data)) throw std::runtime_error("SigMF data file missing: " + data);
    Capture c;
    c.path = data;
    c.format = "SigMF";
    std::string dt;
    RawFmt fmt = RawFmt::CF32;
    if (!json_str(t, "core:datatype", dt) || !parse_rawfmt(dt, fmt))
        throw std::runtime_error("SigMF datatype '" + dt + "' is not supported (use cf32_le, ci16_le, ci8, cu8, rf32_le, ri16_le)");
    double v = 0.0;
    if (json_num(t, "core:sample_rate", v)) c.meta.fs.set(v, Src::File);
    if (json_num(t, "core:frequency", v)) c.meta.fc.set(v, Src::File);
    bool was_real = false;
    c.rx = read_raw(data, fmt, 1.0, was_real);
    if (was_real) c.notes.push_back("Real-valued SigMF data converted to an analytic signal.");
    return c;
}

// ---------- CSV (index,time_s,i,q  or  time,value[,value]) ----------
inline Capture load_csv(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    Capture c;
    c.path = path;
    c.format = "CSV";
    std::string line;
    std::getline(f, line);
    std::vector<std::string> head;
    {
        std::stringstream ss(line);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            std::transform(tok.begin(), tok.end(), tok.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            head.push_back(tok);
        }
    }
    int ti = -1, ii = -1, qi = -1;
    for (std::size_t k = 0; k < head.size(); ++k) {
        if (head[k].find("time") != std::string::npos) ti = static_cast<int>(k);
        else if (head[k] == "i" || head[k].find("in-phase") != std::string::npos) ii = static_cast<int>(k);
        else if (head[k] == "q" || head[k].find("quad") != std::string::npos) qi = static_cast<int>(k);
    }
    if (ii < 0) throw std::runtime_error("CSV needs columns named i and q (and optionally time_s)");
    std::vector<double> t_s;
    std::vector<float> re, im;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string tok;
        std::vector<double> col;
        while (std::getline(ss, tok, ',')) col.push_back(std::strtod(tok.c_str(), nullptr));
        if (col.size() <= static_cast<std::size_t>(std::max(ii, qi))) continue;
        re.push_back(static_cast<float>(col[static_cast<std::size_t>(ii)]));
        im.push_back(qi >= 0 ? static_cast<float>(col[static_cast<std::size_t>(qi)]) : 0.0f);
        if (ti >= 0 && col.size() > static_cast<std::size_t>(ti)) t_s.push_back(col[static_cast<std::size_t>(ti)]);
    }
    if (re.size() < 4) throw std::runtime_error("CSV has fewer than 4 rows");
    c.rx.resize(re.size());
    for (std::size_t k = 0; k < re.size(); ++k) c.rx[k] = radar::cf32{re[k], im[k]};
    if (t_s.size() >= 2 && t_s[1] > t_s[0]) c.meta.fs.set(1.0 / (t_s[1] - t_s[0]), Src::File);
    return c;
}

// ---------- dispatcher ----------
inline std::string lower_ext(const std::string& p) {
    std::string e = fs_::path(p).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e;
}

inline Capture load_any(const std::string& path, const std::string& fmt_hint = "") {
    if (!fs_::exists(path)) throw std::runtime_error("file not found: " + path);
    const std::string e = lower_ext(path);
    Capture c;
    if (e == ".h5" || e == ".hdf5" || e == ".hdf") c = load_radarsim_h5(path);
    else if (e == ".sigmf-meta") c = load_sigmf(path);
    else if (e == ".sigmf-data") c = load_sigmf(path.substr(0, path.size() - 11) + ".sigmf-meta");
    else if (e == ".csv") c = load_csv(path);
    else if (e == ".json") c = load_bin(path.substr(0, path.size() - 5), fmt_hint);   // user passed the sidecar
    else c = load_bin(path, fmt_hint);
    c.file_mb = static_cast<double>(fs_::file_size(c.path)) / 1.0e6;
    if (c.rx.empty() && c.rd.rows == 0) throw std::runtime_error("no samples loaded");
    return c;
}

}  // namespace sigan
