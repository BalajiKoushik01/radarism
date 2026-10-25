// sigan_cli: analyse a radar capture (RadarSim HDF5, bin+JSON, SigMF, raw I/Q, CSV) and write an HTML report.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>
#include "sigan/capture.hpp"
#include "sigan/estimate.hpp"
#include "sigan/loaders.hpp"
#include "sigan/process.hpp"
#include "sigan/report_html.hpp"

using namespace sigan;

static void usage() {
    std::puts(
        "sigan_cli <file> [options]\n"
        "  Input: .h5 (RadarSim), .bin (+ .bin.json sidecar), .sigmf-meta, .csv, or any raw I/Q file with --format\n"
        "Signal parameters (anything not given is read from the file or estimated; numbers accept k, M, G, m, u, n):\n"
        "  --fs X        sample rate in Hz            --fc X     carrier frequency in Hz\n"
        "  --pri X       pulse repetition interval, s --tau X    pulse width, s\n"
        "  --bw X        sweep bandwidth, Hz          --wf W     cw | pulse | lfm | barker | frank\n"
        "  --code-len N  Barker / Frank code length   --format F cf32 | ci16 | cu8 | ci8 | rf32 | ri16 | ri8\n"
        "  --t0-samples N | --t0-time S | --t0 first-pulse    where range zero is (default: sample 0 = transmit start)\n"
        "Processing:\n"
        "  --pfa X (1e-6)  --rd-pfa X (1e-6)  --peak-db X  --window none|hamming|hann  --max-pulses N\n"
        "Output:\n"
        "  --out report.html (default: <file>.report.html)   --json result.json   --ask (confirm / enter values)   --quiet");
}

// 200u, 10M, 1.5k, 2e-6, 100us, 10MHz
static bool parse_value(std::string s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str()) return false;
    std::string rest(end);
    if (rest.size() >= 2 && (rest.substr(rest.size() - 2) == "Hz" || rest.substr(rest.size() - 2) == "hz")) rest.resize(rest.size() - 2);
    else if (!rest.empty() && rest.back() == 's') rest.pop_back();
    if (rest.size() == 1) {
        switch (rest[0]) {
            case 'G': v *= 1e9; break; case 'M': v *= 1e6; break; case 'k': case 'K': v *= 1e3; break;
            case 'm': v *= 1e-3; break; case 'u': v *= 1e-6; break; case 'n': v *= 1e-9; break; default: return false;
        }
    } else if (!rest.empty()) {
        return false;
    }
    out = v;
    return true;
}

static bool arg_num(int& i, int argc, char** argv, double& v, const char* name) {
    if (i + 1 >= argc || !parse_value(argv[i + 1], v)) { std::fprintf(stderr, "bad or missing value for %s\n", name); std::exit(2); }
    ++i;
    return true;
}

static std::string ask_line(const std::string& q) {
    std::cout << q << std::flush;
    std::string s;
    if (!std::getline(std::cin, s)) return "";
    return s;
}

// Ask about a numeric field. Known-from-file values are only shown; estimated / default ones can be changed.
static void ask_field(const char* name, Field<double>& f, const char* unit) {
    if (f.src == Src::File || f.src == Src::User) return;
    std::string q = std::string("  ") + name;
    if (f.known()) q += " = " + fmt_si(f.v, unit) + " (" + src_name(f.src) + ")  [Enter = keep, or type a value]: ";
    else q += " is unknown  [type a value, Enter = leave unknown]: ";
    for (;;) {
        const std::string a = ask_line(q);
        if (a.empty()) return;
        double v;
        if (parse_value(a, v) && v > 0) { f.set(v, Src::User); return; }
        std::cout << "  not a number, try again (examples: 10M, 200u, 1.5e9)\n";
    }
}

static const char* json_src(Src s) { return src_name(s); }

int main(int argc, char** argv) {
    if (argc < 2 || std::string(argv[1]) == "-h" || std::string(argv[1]) == "--help") { usage(); return argc < 2 ? 2 : 0; }
    std::string file = argv[1], fmt, out, jsonp, win = "none", t0mode;
    double fs = 0, fc = 0, pri = 0, tau = 0, bw = 0, t0s = -1, t0t = -1;
    int code_len = 0;
    std::string wf;
    bool ask = false, quiet = false;
    ProcOptions opt;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--fs") arg_num(i, argc, argv, fs, "--fs");
        else if (a == "--fc") arg_num(i, argc, argv, fc, "--fc");
        else if (a == "--pri") arg_num(i, argc, argv, pri, "--pri");
        else if (a == "--tau") arg_num(i, argc, argv, tau, "--tau");
        else if (a == "--bw") arg_num(i, argc, argv, bw, "--bw");
        else if (a == "--wf") wf = next();
        else if (a == "--code-len") code_len = std::atoi(next().c_str());
        else if (a == "--format") fmt = next();
        else if (a == "--t0-samples") arg_num(i, argc, argv, t0s, "--t0-samples");
        else if (a == "--t0-time") arg_num(i, argc, argv, t0t, "--t0-time");
        else if (a == "--t0") t0mode = next();
        else if (a == "--pfa") arg_num(i, argc, argv, opt.pfa, "--pfa");
        else if (a == "--rd-pfa") arg_num(i, argc, argv, opt.rd_pfa, "--rd-pfa");
        else if (a == "--peak-db") arg_num(i, argc, argv, opt.peak_thr_db, "--peak-db");
        else if (a == "--window") win = next();
        else if (a == "--max-pulses") opt.max_pulses = static_cast<std::size_t>(std::atoll(next().c_str()));
        else if (a == "--out") out = next();
        else if (a == "--json") jsonp = next();
        else if (a == "--ask") ask = true;
        else if (a == "--quiet") quiet = true;
        else { std::fprintf(stderr, "unknown option %s (try --help)\n", a.c_str()); return 2; }
    }
    if (win == "hamming") opt.mf_window = radar::MfWeighting::Hamming;
    else if (win == "hann") opt.mf_window = radar::MfWeighting::Hann;
    else if (win != "none") { std::fprintf(stderr, "--window must be none, hamming or hann\n"); return 2; }

    try {
        Capture c = load_any(file, fmt);
        Meta& m = c.meta;
        if (fs > 0) m.fs.set(fs, Src::User);
        if (fc > 0) m.fc.set(fc, Src::User);
        if (pri > 0) m.pri.set(pri, Src::User);
        if (tau > 0) m.tau.set(tau, Src::User);
        if (bw > 0) m.bandwidth.set(bw, Src::User);
        if (code_len > 0) m.code_length.set(code_len, Src::User);
        if (!wf.empty()) {
            WfKind k = WfKind::Unknown;
            if (wf == "cw") k = WfKind::CW; else if (wf == "pulse") k = WfKind::Pulse; else if (wf == "lfm") k = WfKind::LFM;
            else if (wf == "barker") k = WfKind::Barker; else if (wf == "frank") k = WfKind::Frank;
            if (k == WfKind::Unknown) { std::fprintf(stderr, "--wf must be cw, pulse, lfm, barker or frank\n"); return 2; }
            m.waveform.set(k, Src::User);
        }
        const bool interactive = ask && isatty(0);
        if (ask && !isatty(0)) std::fprintf(stderr, "note: --ask needs a terminal; continuing without questions\n");
        if (!m.fs.known()) {
            if (!interactive) { std::fprintf(stderr, "The sample rate is not in the file. Give it with --fs (for example --fs 10M), or run with --ask.\n"); return 3; }
            std::cout << "The file does not contain the sample rate.\n";
            ask_field("Sample rate [Hz]", m.fs, "Hz");
            if (!m.fs.known()) { std::fprintf(stderr, "cannot continue without a sample rate\n"); return 3; }
        }
        if (c.rx.empty()) {   // processed RD map only
            ProcResult r = analyze(c, opt);
            Estimate e;
            if (out.empty()) out = file + ".report.html";
            std::ofstream(out) << build_report(c, e, r, opt);
            std::printf("RD-map analysis: %zu detections. Report: %s\n", r.rd_dets.size(), out.c_str());
            return 0;
        }

        Estimate e;
        estimate_structure(c, e);
        if (!m.t0_samples.known()) {
            if (t0mode == "first-pulse" && !e.pulses.empty()) { m.t0_samples.set(e.pulses[0].start, Src::User); }
            else if (t0s >= 0) m.t0_samples.set(t0s, Src::User);
            else if (t0t >= 0) m.t0_samples.set(t0t * m.fs.v, Src::User);
            else {
                m.t0_samples.set(0.0, Src::Default);
                c.notes.push_back("Range zero is assumed to be sample 0 (the capture starts at the transmit instant). If the trigger is elsewhere use --t0-samples, --t0-time or --t0 first-pulse; ranges shift by a constant.");
            }
        } else if (t0s >= 0) m.t0_samples.set(t0s, Src::User);
        else if (t0t >= 0) m.t0_samples.set(t0t * m.fs.v, Src::User);

        if (interactive) {
            std::cout << "\nValues in use (check or change):\n";
            ask_field("Carrier frequency [Hz] (only needed for velocity)", m.fc, "Hz");
            ask_field("PRI [s]", m.pri, "s");
            ask_field("Pulse width [s]", m.tau, "s");
            ask_field("Bandwidth [Hz]", m.bandwidth, "Hz");
            ask_field("Range zero [samples]", m.t0_samples, "");
            if (m.waveform.src != Src::File && m.waveform.src != Src::User) {
                const std::string a = ask_line(std::string("  Waveform = ") + wf_name(m.waveform.v) + " (" + src_name(m.waveform.src) +
                                               ")  [Enter = keep, or cw / pulse / lfm / barker / frank]: ");
                if (a == "cw") m.waveform.set(WfKind::CW, Src::User); else if (a == "pulse") m.waveform.set(WfKind::Pulse, Src::User);
                else if (a == "lfm") m.waveform.set(WfKind::LFM, Src::User); else if (a == "barker") m.waveform.set(WfKind::Barker, Src::User);
                else if (a == "frank") m.waveform.set(WfKind::Frank, Src::User);
            }
        }

        ProcResult r = analyze(c, opt);
        if (out.empty()) out = file + ".report.html";
        {
            std::ofstream f(out);
            if (!f) throw std::runtime_error("cannot write " + out);
            f << build_report(c, e, r, opt);
        }
        if (!jsonp.empty()) {
            std::ofstream j(jsonp);
            j.setf(std::ios::fmtflags(0), std::ios::floatfield);
            j.precision(12);
            j << "{\n \"file\": \"" << file << "\",\n \"format\": \"" << c.format << "\",\n";
            auto fld = [&](const char* n, const Field<double>& f) {
                if (f.known()) j << " \"" << n << "\": {\"value\": " << f.v << ", \"source\": \"" << json_src(f.src) << "\"},\n";
            };
            fld("sample_rate_hz", m.fs); fld("carrier_hz", m.fc); fld("pri_s", m.pri); fld("pulse_width_s", m.tau); fld("bandwidth_hz", m.bandwidth);
            j << " \"waveform\": \"" << wf_name(m.waveform.v) << "\",\n \"pulses_processed\": " << r.K << ",\n \"peaks\": [";
            for (std::size_t i = 0; i < r.peaks.size(); ++i)
                j << (i ? "," : "") << "\n  {\"range_m\": " << r.peaks[i].range_m << ", \"snr_db\": " << r.peaks[i].snr_db << ", \"above_threshold\": " << (r.peaks[i].above_threshold ? "true" : "false") << "}";
            j << "\n ],\n \"rd_detections\": [";
            for (std::size_t i = 0; i < r.rd_dets.size(); ++i) {
                j << (i ? "," : "") << "\n  {\"range_m\": " << r.rd_dets[i].range_m << ", \"doppler_hz\": " << r.rd_dets[i].doppler_hz << ", \"velocity_mps\": ";
                if (std::isnan(r.rd_dets[i].velocity_mps)) j << "null"; else j << r.rd_dets[i].velocity_mps;
                j << ", \"snr_db\": " << r.rd_dets[i].snr_db << "}";
            }
            j << "\n ]\n}\n";
        }
        if (!quiet) {
            std::printf("%s  [%s, %.2f MB]\n", file.c_str(), c.format.c_str(), c.file_mb);
            std::printf("  fs %s | waveform %s (%s) | PRI %s (%s) | tau %s (%s)\n", fmt_si(m.fs.v, "Hz").c_str(), wf_name(m.waveform.v), src_name(m.waveform.src),
                        m.pri.known() ? fmt_si(m.pri.v, "s").c_str() : "?", src_name(m.pri.src), m.tau.known() ? fmt_si(m.tau.v, "s").c_str() : "?", src_name(m.tau.src));
            std::printf("  pulses processed %zu, matched filter: %s\n", r.K, r.replica_source.c_str());
            for (std::size_t i = 0; i < r.peaks.size() && i < 5; ++i)
                std::printf("  peak %zu: range %.3f m, %.1f dB%s\n", i + 1, r.peaks[i].range_m, r.peaks[i].snr_db, r.peaks[i].above_threshold ? "" : " (below threshold)");
            for (std::size_t i = 0; i < r.rd_dets.size() && i < 5; ++i)
                std::printf("  RD det %zu: range %.3f m, Doppler %.2f Hz, velocity %s m/s, %.1f dB\n", i + 1, r.rd_dets[i].range_m, r.rd_dets[i].doppler_hz,
                            std::isnan(r.rd_dets[i].velocity_mps) ? "n/a" : num(r.rd_dets[i].velocity_mps, 5).c_str(), r.rd_dets[i].snr_db);
            for (const auto& n : c.notes) std::printf("  note: %s\n", n.c_str());
            for (const auto& n : r.notes) std::printf("  note: %s\n", n.c_str());
            std::printf("  report: %s\n", out.c_str());
        }
        return 0;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        return 1;
    }
}
