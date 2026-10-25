#pragma once
// SigAn processing chain: range compression of every pulse, non-coherent integration, peak detection,
// 1-D CFAR, range-Doppler map over the burst, 2-D CFAR, spectrum. Reuses the validated RadarSim core.
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <string>
#include <vector>
#include "radar/cfar.hpp"
#include "radar/cfar2d.hpp"
#include "radar/cfar_neff.hpp"
#include "radar/channel.hpp"
#include "radar/fft.hpp"
#include "radar/matched_filter.hpp"
#include "radar/peak_detect.hpp"
#include "radar/peak_interp.hpp"
#include "sigan/capture.hpp"
#include "sigan/estimate.hpp"

namespace sigan {

struct ProcOptions {
    double peak_thr_db = -1.0;        // < 0: automatic (12 dB single pulse, 9 dB for 4+ pulses)
    std::size_t max_peaks = 16;
    double pfa = 1e-6;                // 1-D CFAR
    double rd_pfa = 1e-6;             // 2-D CFAR
    radar::MfWeighting mf_window = radar::MfWeighting::None;
    std::size_t max_pulses = 1024;
    std::size_t rd_max_cols = 8192;
    double max_rd_mb = 400.0;
    int slow_pad = 2;                 // Doppler FFT zero-padding factor
};

struct RangePeak {
    std::size_t bin = 0;
    double bin_refined = 0.0, range_m = 0.0, power_w = 0.0, snr_db = 0.0;
    bool above_threshold = false;
    bool sidelobe = false;      // inside the sidelobe zone of a much stronger peak: probably not a separate target
};

struct RdDet {
    double range_m = 0.0, doppler_hz = 0.0, velocity_mps = std::numeric_limits<double>::quiet_NaN();
    double snr_db = 0.0, power_w = 0.0;
};

struct ProcResult {
    std::size_t Ns = 0, K = 0, n_pulse = 0;
    double t0 = 0.0;
    std::string replica_source;
    radar::CBuffer replica;
    std::vector<float> prof_first, prof_int, cfar_thr;
    double floor_w = 0.0, peak_thr_db = 0.0, cfar_neff = 0.0, mf_gain_db = 0.0;
    std::vector<RangePeak> peaks;
    std::vector<RangePeak> cfar_dets;
    bool cfar_done = false;
    // range-Doppler
    bool has_rd = false;
    std::vector<float> rd;
    std::size_t rd_rows = 0, rd_cols = 0, rd_gate_start = 0, rd_pulses = 0;
    double rd_floor_w = 0.0, doppler_res_hz = 0.0, prf_hz = 0.0, vel_res = std::numeric_limits<double>::quiet_NaN();
    std::vector<RdDet> rd_dets;
    // spectrum
    std::vector<float> psd_db;
    std::vector<double> psd_f;
    double psd_peak_f = 0.0, psd_peak_to_median_db = 0.0, bw99 = 0.0;
    bool signal_present = true;
    std::vector<std::string> notes;
};

class MfEngine {
public:
    MfEngine(const radar::CBuffer& h, double energy)
        : n_(h.size()), fwd_(h.size(), true), inv_(h.size(), false), hc_(h.size()), a_(h.size()), A_(h.size()), B_(h.size()),
          scale_(static_cast<float>(1.0 / (energy * static_cast<double>(h.size())))) {
        radar::CBuffer H(n_);
        fwd_.execute(h.data(), H.data());
        for (std::size_t i = 0; i < n_; ++i) hc_[i] = std::conj(H[i]);
    }
    void run(const radar::cf32* seg, radar::CBuffer& out) {
        std::copy(seg, seg + n_, a_.begin());
        fwd_.execute(a_.data(), A_.data());
        for (std::size_t i = 0; i < n_; ++i) B_[i] = A_[i] * hc_[i];
        out.resize(n_);
        inv_.execute(B_.data(), out.data());
        for (auto& v : out) v *= scale_;
    }
private:
    std::size_t n_;
    radar::Fft fwd_, inv_;
    radar::CBuffer hc_, a_, A_, B_;
    float scale_;
};

inline std::size_t next_pow2(std::size_t n) { std::size_t m = 1; while (m < n) m <<= 1; return m; }

inline radar::WaveformParams wf_params(const Meta& m, std::size_t Ns) {
    radar::WaveformParams wp;
    wp.fs = m.fs.v;
    wp.pri = static_cast<double>(Ns) / m.fs.v;
    wp.tau = m.tau.known() ? m.tau.v : 0.0;
    wp.bandwidth = m.bandwidth.known() ? m.bandwidth.v : 0.0;
    wp.code_length = m.code_length.known() ? m.code_length.v : 13;
    switch (m.waveform.v) {
        case WfKind::LFM: wp.type = radar::WaveformType::LFM; break;
        case WfKind::Barker: wp.type = radar::WaveformType::Barker; break;
        case WfKind::Frank: wp.type = radar::WaveformType::Frank; break;
        default: wp.type = radar::WaveformType::Pulse; break;
    }
    return wp;
}

inline double wrap_bins(double b, double n) { b = std::fmod(b, n); return b < 0 ? b + n : b; }

// ---------- spectrum (Welch, Hann) ----------
inline void compute_spectrum(const radar::CBuffer& x, double fs, ProcResult& r) {
    std::size_t L = 64;
    while (L * 2 <= x.size() && L < 16384) L *= 2;
    if (x.size() < L) return;
    const std::size_t hop = L / 2;
    const std::size_t nseg = (x.size() - L) / hop + 1;
    const std::size_t stride = std::max<std::size_t>(1, nseg / 512);
    radar::Fft fwd(L, true);
    radar::CBuffer a(L), A(L);
    std::vector<double> w(L), acc(L, 0.0);
    double wp = 0.0;
    for (std::size_t i = 0; i < L; ++i) { w[i] = radar::taper_value(radar::MfWeighting::Hann, i, L); wp += w[i] * w[i]; }
    std::size_t cnt = 0;
    for (std::size_t s = 0; s < nseg; s += stride) {
        for (std::size_t i = 0; i < L; ++i) a[i] = x[s * hop + i] * static_cast<float>(w[i]);
        fwd.execute(a.data(), A.data());
        for (std::size_t i = 0; i < L; ++i) acc[i] += std::norm(A[i]);
        ++cnt;
    }
    std::vector<double> p(L);
    for (std::size_t i = 0; i < L; ++i) p[(i + L / 2) % L] = acc[i] / (static_cast<double>(cnt) * wp * fs);   // W/Hz, fftshifted
    double pmax = 0.0;
    std::size_t kmax = 0;
    for (std::size_t i = 0; i < L; ++i) if (p[i] > pmax) { pmax = p[i]; kmax = i; }
    std::vector<double> sorted = p;
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(L / 2), sorted.end());
    const double med = sorted[L / 2];
    r.psd_db.resize(L);
    r.psd_f.resize(L);
    for (std::size_t i = 0; i < L; ++i) {
        r.psd_db[i] = static_cast<float>(10.0 * std::log10(std::max(p[i], 1e-300) / std::max(pmax, 1e-300)));
        r.psd_f[i] = (static_cast<double>(i) - static_cast<double>(L / 2)) * fs / static_cast<double>(L);
    }
    r.psd_peak_f = r.psd_f[kmax];
    r.psd_peak_to_median_db = 10.0 * std::log10(std::max(pmax, 1e-300) / std::max(med, 1e-300));
    // 99 % occupied bandwidth, noise floor removed
    double tot = 0.0;
    std::vector<double> pe(L);
    for (std::size_t i = 0; i < L; ++i) { pe[i] = std::max(p[i] - med, 0.0); tot += pe[i]; }
    if (tot > 0.0) {
        double lo = 0.0;
        std::size_t a0 = 0, b0 = L - 1;
        for (std::size_t i = 0; i < L; ++i) { lo += pe[i]; if (lo >= 0.005 * tot) { a0 = i; break; } }
        lo = 0.0;
        for (std::size_t i = L; i-- > 0;) { lo += pe[i]; if (lo >= 0.005 * tot) { b0 = i; break; } }
        r.bw99 = static_cast<double>(b0 - a0 + 1) * fs / static_cast<double>(L);
    }
}

inline std::vector<RdDet> rd_detect(const std::vector<float>& map, std::size_t rows, std::size_t cols, std::size_t gate_start,
                                    std::size_t Ns, double fs, double fc, double t0, double dop_res, double pfa, int guard_r,
                                    double& floor_w, std::size_t zero_row) {
    radar::RBuffer m(map.begin(), map.end());
    floor_w = clipped_mean(map.data(), map.size(), 8.0);
    radar::Cfar2dParams cp;
    cp.pfa = pfa;
    cp.guard_range = std::max(2, guard_r);
    cp.train_range = static_cast<int>(std::clamp<std::size_t>(cols / 8, 6, 24));
    radar::Cfar2dResult res = radar::ca_cfar_2d(m, rows, cols, cp);
    std::vector<RdDet> out;
    const double lambda = (fc > 0.0) ? radar::kSpeedOfLight / fc : 0.0;
    for (const auto& d : res.detections) {
        if (out.size() >= 32) break;
        double dr = 0.0, dc = 0.0;
        const std::size_t i = d.row, j = d.col;
        if (i > 0 && i + 1 < rows) dr = radar::parabolic_offset(map[(i - 1) * cols + j], map[i * cols + j], map[(i + 1) * cols + j]);
        if (j > 0 && j + 1 < cols) dc = radar::parabolic_offset(map[i * cols + j - 1], map[i * cols + j], map[i * cols + j + 1]);
        RdDet r;
        const double bin = wrap_bins(static_cast<double>(gate_start + j) + dc - t0, static_cast<double>(Ns));
        r.range_m = radar::range_from_bin(bin, fs);
        r.doppler_hz = (static_cast<double>(i) + dr - static_cast<double>(zero_row)) * dop_res;
        if (lambda > 0.0) r.velocity_mps = lambda * r.doppler_hz / 2.0;
        r.power_w = d.power;
        r.snr_db = 10.0 * std::log10(std::max<double>(d.power, 1e-300) / std::max(floor_w, 1e-300));
        out.push_back(r);
    }
    return out;
}

inline ProcResult analyze(Capture& c, const ProcOptions& opt) {
    ProcResult r;
    Meta& m = c.meta;
    if (!m.fs.known() || !(m.fs.v > 0)) throw std::runtime_error("sample rate is unknown");
    const double fs = m.fs.v;

    // ---------- processed RD map only ----------
    if (c.rx.empty() && c.rd.rows > 0) {
        if (!m.pri.known() && c.rd.prf_hz > 0) m.pri.set(1.0 / c.rd.prf_hz, Src::File);
        r.has_rd = true;
        r.rd = c.rd.power;
        r.rd_rows = c.rd.rows;
        r.rd_cols = c.rd.cols;
        r.rd_gate_start = c.rd.gate_start;
        r.prf_hz = c.rd.prf_hz;
        r.doppler_res_hz = c.rd.doppler_res_hz;
        const std::size_t Ns = m.pri.known() ? static_cast<std::size_t>(std::llround(m.pri.v * fs)) : c.rd.gate_start + c.rd.cols;
        r.Ns = Ns;
        r.rd_dets = rd_detect(r.rd, r.rd_rows, r.rd_cols, r.rd_gate_start, Ns, fs, m.fc.known() ? m.fc.v : 0.0, 0.0,
                              r.doppler_res_hz, opt.rd_pfa, 6, r.rd_floor_w, r.rd_rows / 2);
        r.rd_pulses = r.rd_rows;
        return r;
    }

    const std::size_t N = c.rx.size();
    compute_spectrum(c.rx, fs, r);
    if (m.waveform.known() && m.waveform.v == WfKind::CW) {
        r.signal_present = r.psd_peak_to_median_db > 15.0;
        if (!r.signal_present) r.notes.push_back("No narrow-band signal stands out of the noise (peak only " +
                                                 std::to_string(r.psd_peak_to_median_db).substr(0, 4) + " dB above the median).");
        return r;
    }
    if (!m.pri.known() || !m.tau.known() || !m.waveform.known())
        throw std::runtime_error("PRI, pulse width and waveform must be known or estimated before processing");

    // ---------- geometry of the burst ----------
    const double pri_samples = m.pri.v * fs;
    const std::size_t Ns = static_cast<std::size_t>(std::llround(pri_samples));
    if (Ns < 16) throw std::runtime_error("PRI is shorter than 16 samples");
    if (Ns > N) { r.notes.push_back("The record is shorter than one PRI: the PRI was clipped to the record length."); }
    const std::size_t Nuse = std::min(Ns, N);
    r.Ns = Nuse;
    r.t0 = m.t0_samples.known() ? m.t0_samples.v : 0.0;
    if (std::fabs(pri_samples - std::round(pri_samples)) > 1e-3)
        r.notes.push_back("PRI * Fs = " + std::to_string(pri_samples) + " samples is not an integer: pulse positions are rounded individually (error below 0.5 sample).");

    // ---------- replica ----------
    std::size_t n_active = 0;
    radar::CBuffer h;
    if (!c.ref.empty() && c.ref.size() == Nuse) {
        h = c.ref;
        n_active = c.ref_active ? c.ref_active : static_cast<std::size_t>(std::llround(m.tau.v * fs));
        r.replica_source = "clean reference stored in the file (tx_clean)";
    } else if (m.waveform.v == WfKind::PolyCoded) {
        h.assign(Nuse, radar::cf32{0, 0});
        const PulseInfo* best = nullptr;
        Estimate e2;
        detect_pulses(c.rx, e2);
        for (const auto& p : e2.pulses) if (!p.partial && (!best || p.power_w > best->power_w)) best = &p;
        if (!best) throw std::runtime_error("cannot build a replica: no complete pulse found");
        n_active = std::min<std::size_t>(static_cast<std::size_t>(best->width), Nuse);
        for (std::size_t i = 0; i < n_active; ++i) h[i] = c.rx[static_cast<std::size_t>(best->start) + i];
        r.replica_source = "measured pulse (waveform type not recognised)";
    } else {
        h = build_replica(m, Nuse, n_active);
        r.replica_source = std::string("ideal ") + wf_name(m.waveform.v) + " built from " +
                           (m.tau.src == Src::File || m.tau.src == Src::User ? "given" : "estimated") + " parameters";
    }
    r.n_pulse = n_active;
    r.replica = h;
    double e_h = 0.0;
    for (std::size_t i = 0; i < n_active; ++i) e_h += std::norm(h[i]);
    if (!(e_h > 0.0)) throw std::runtime_error("replica has zero energy");
    double norm = e_h;
    radar::CBuffer hw = h;
    if (opt.mf_window != radar::MfWeighting::None) {
        hw = radar::weighted_replica(h, n_active, opt.mf_window);
        double coh = 0.0;
        for (std::size_t i = 0; i < n_active; ++i) coh += static_cast<double>(std::real(std::conj(hw[i]) * h[i]));
        norm = coh;
        double ew = 0.0;
        for (std::size_t i = 0; i < n_active; ++i) ew += std::norm(hw[i]);
        r.mf_gain_db = 10.0 * std::log10(coh * coh / ew);
    } else {
        r.mf_gain_db = 10.0 * std::log10(e_h);
    }
    // noise-power normalisation: a unit-amplitude echo gives |y|^2 = 1 (RadarSim convention)
    MfEngine eng(hw, norm);

    // ---------- pulses ----------
    const long long t0i = static_cast<long long>(std::llround(r.t0));
    std::size_t K = 0;
    {
        long long avail = static_cast<long long>(N) - 0;
        while (static_cast<long long>(std::llround(static_cast<double>(K) * pri_samples)) + static_cast<long long>(Nuse) <= avail && K < opt.max_pulses) ++K;
        if (K == 0) K = 1;
    }
    r.K = K;
    r.prf_hz = 1.0 / m.pri.v;
    const std::size_t store_k = std::min<std::size_t>(K, static_cast<std::size_t>(opt.max_rd_mb * 1e6 / (8.0 * static_cast<double>(Nuse))));
    if (store_k < K) r.notes.push_back("Range-Doppler uses the first " + std::to_string(store_k) + " of " + std::to_string(K) + " pulses (memory limit).");
    std::vector<radar::CBuffer> Y;
    Y.reserve(store_k);
    std::vector<double> acc(Nuse, 0.0);
    radar::CBuffer seg(Nuse), y;
    for (std::size_t k = 0; k < K; ++k) {
        const long long s = static_cast<long long>(std::llround(static_cast<double>(k) * pri_samples));
        // t0 is applied to the range axis only; the segments start at sample 0 of each PRI
        for (std::size_t i = 0; i < Nuse; ++i) {
            const std::size_t idx = static_cast<std::size_t>(s) + i;
            seg[i] = idx < N ? c.rx[idx] : radar::cf32{0, 0};
        }
        eng.run(seg.data(), y);
        for (std::size_t i = 0; i < Nuse; ++i) acc[i] += std::norm(y[i]);
        if (k == 0) {
            r.prof_first.resize(Nuse);
            for (std::size_t i = 0; i < Nuse; ++i) r.prof_first[i] = std::norm(y[i]);
        }
        if (k < store_k) Y.push_back(y);
    }
    (void)t0i;
    r.prof_int.resize(Nuse);
    for (std::size_t i = 0; i < Nuse; ++i) r.prof_int[i] = static_cast<float>(acc[i] / static_cast<double>(K));

    // ---------- floor and peaks ----------
    r.floor_w = clipped_mean(r.prof_int.data(), Nuse, 1.0 + 8.0 / std::sqrt(static_cast<double>(K)));
    r.peak_thr_db = opt.peak_thr_db >= 0.0 ? opt.peak_thr_db : (K >= 4 ? 9.0 : 12.0);
    const radar::WaveformParams wp = wf_params(m, Nuse);
    const std::size_t sep = radar::suggest_peak_separation(wp);
    {
        radar::RBuffer pw(r.prof_int.begin(), r.prof_int.end());
        const auto pk = radar::find_peaks(pw, r.floor_w, r.peak_thr_db, sep, opt.max_peaks, fs);
        for (const auto& p : pk) {
            RangePeak q;
            q.bin = p.bin;
            q.bin_refined = wrap_bins(p.bin_refined - r.t0, static_cast<double>(Nuse));
            q.range_m = radar::range_from_bin(q.bin_refined, fs);
            q.power_w = p.power;
            q.snr_db = p.snr_db;
            q.above_threshold = p.above_threshold;
            r.peaks.push_back(q);
        }
        // flag probable sidelobes: close to a stronger peak (within ~6 compressed-pulse widths) and at least 10 dB below it
        const double zone = 6.0 * static_cast<double>(sep);
        for (std::size_t i = 1; i < r.peaks.size(); ++i)
            for (std::size_t j = 0; j < i; ++j) {
                double d = std::fabs(static_cast<double>(r.peaks[i].bin) - static_cast<double>(r.peaks[j].bin));
                d = std::min(d, static_cast<double>(Nuse) - d);
                if (d <= zone && r.peaks[j].snr_db - r.peaks[i].snr_db >= 10.0) { r.peaks[i].sidelobe = true; break; }
            }
    }

    // ---------- 1-D CFAR on the first pulse (valid single-look statistics) ----------
    {
        int g = static_cast<int>(std::max<std::size_t>(4, sep + 2));
        int t = static_cast<int>(std::clamp<std::size_t>(Nuse / 16, 8, 64));
        while (t > 4 && Nuse < static_cast<std::size_t>(2 * (g + t) + 1)) --t;
        radar::CfarParams cp;
        cp.guard_cells = g;
        cp.train_cells = t;
        cp.pfa = opt.pfa;
        if (radar::validate_cfar(cp, Nuse).empty()) {
            try {
                const auto cc = radar::noise_correlation_power(hw, n_active, static_cast<std::size_t>(2 * (g + t)));
                cp.effective_cells = radar::cfar_effective_cells(cc, g, t);
                r.cfar_neff = cp.effective_cells;
            } catch (...) {}
            radar::RBuffer p0(r.prof_first.begin(), r.prof_first.end());
            const auto res = radar::ca_cfar(p0, cp);
            r.cfar_thr.assign(res.threshold.begin(), res.threshold.end());
            r.cfar_done = true;
            for (auto d : res.detections) {
                RangePeak q;
                q.bin = d;
                const double off = radar::peak_offset(p0, d);
                q.bin_refined = wrap_bins(static_cast<double>(d) + off - r.t0, static_cast<double>(Nuse));
                q.range_m = radar::range_from_bin(q.bin_refined, fs);
                q.power_w = p0[d];
                q.snr_db = 10.0 * std::log10(std::max<double>(p0[d], 1e-300) / std::max(r.floor_w, 1e-300));
                q.above_threshold = true;
                r.cfar_dets.push_back(q);
            }
        } else {
            r.notes.push_back("CFAR skipped: the PRI is too short for a CFAR window.");
        }
    }

    // ---------- range-Doppler over the burst ----------
    if (store_k >= 4 && !r.peaks.empty()) {
        const std::size_t cols = std::min<std::size_t>(Nuse, opt.rd_max_cols);
        std::size_t gate0 = 0;
        if (cols < Nuse) {
            const std::size_t centre = r.peaks[0].bin;
            gate0 = (centre + Nuse - cols / 2) % Nuse;
            r.notes.push_back("Range-Doppler gate: " + std::to_string(cols) + " range bins around the strongest peak (the PRI has " + std::to_string(Nuse) + ").");
        }
        const std::size_t Lf = next_pow2(store_k * static_cast<std::size_t>(std::max(1, opt.slow_pad)));
        radar::Fft fwd(Lf, true);
        radar::CBuffer a(Lf), A(Lf);
        std::vector<double> w(store_k);
        double sw = 0.0;
        for (std::size_t k = 0; k < store_k; ++k) { w[k] = radar::taper_value(radar::MfWeighting::Hann, k, store_k); sw += w[k]; }
        r.rd.assign(Lf * cols, 0.0f);
        for (std::size_t j = 0; j < cols; ++j) {
            const std::size_t col = (gate0 + j) % Nuse;
            std::fill(a.begin(), a.end(), radar::cf32{0, 0});
            for (std::size_t k = 0; k < store_k; ++k) a[k] = Y[k][col] * static_cast<float>(w[k]);
            fwd.execute(a.data(), A.data());
            for (std::size_t i = 0; i < Lf; ++i)
                r.rd[((i + Lf / 2) % Lf) * cols + j] = static_cast<float>(std::norm(A[i]) / (sw * sw));
        }
        r.has_rd = true;
        r.rd_rows = Lf;
        r.rd_cols = cols;
        r.rd_gate_start = gate0;
        r.rd_pulses = store_k;
        r.doppler_res_hz = r.prf_hz / static_cast<double>(Lf);
        if (m.fc.known() && m.fc.v > 0.0)
            r.vel_res = radar::kSpeedOfLight / m.fc.v * r.prf_hz / (2.0 * static_cast<double>(store_k));
        r.rd_dets = rd_detect(r.rd, Lf, cols, gate0, Nuse, fs, m.fc.known() ? m.fc.v : 0.0, r.t0, r.doppler_res_hz, opt.rd_pfa,
                              static_cast<int>(std::max<std::size_t>(4, sep)), r.rd_floor_w, Lf / 2);
    } else if (K < 4) {
        r.notes.push_back("Only " + std::to_string(K) + " pulse(s): no range-Doppler map or velocity (needs 4 or more pulses).");
    }
    if (!(m.fc.known() && m.fc.v > 0.0))
        r.notes.push_back("Carrier frequency unknown: Doppler is shown in Hz only, velocity is not computed.");
    return r;
}

}  // namespace sigan
