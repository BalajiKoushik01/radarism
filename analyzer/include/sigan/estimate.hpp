#pragma once
// SigAn estimator: finds pulses in a record and estimates PRI, pulse width, modulation type, bandwidth and
// carrier offset. Everything it fills in is marked Src::Estimated; values already known (file / user) are kept.
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>
#include "radar/fft.hpp"
#include "radar/waveforms.hpp"
#include "sigan/capture.hpp"

namespace sigan {

struct PulseInfo {
    double start = 0.0;     // first sample at half amplitude
    double width = 0.0;     // samples at half amplitude
    double power_w = 0.0;   // mean raw power inside the pulse core
    bool partial = false;   // touches the start or end of the record
};

struct Estimate {
    double noise_w = 0.0;          // mean noise power per sample
    double pulse_power_w = 0.0;    // typical in-pulse power (signal + noise)
    double snr_in_db = 0.0;        // per-sample input SNR
    bool continuous = false;       // no gaps: CW / FMCW / noise-like continuous signal
    std::vector<PulseInfo> pulses;
    std::size_t smooth_len = 0;
    double pri_spread = 0.0;       // (max-min)/median of the pulse spacing
    double class_score = 0.0;      // template-match score of the chosen waveform (0..1)
    std::string class_detail;      // e.g. "Barker 13, tau 13.0 us"
};

inline std::size_t next_pow2_(std::size_t n) { std::size_t m = 1; while (m < n) m <<= 1; return m; }

inline double clipped_mean(const float* p, std::size_t n, double clip, int iters = 10) {
    if (n == 0) return 0.0;
    double m = 0.0;
    for (std::size_t i = 0; i < n; ++i) m += p[i];
    m /= static_cast<double>(n);
    for (int it = 0; it < iters; ++it) {
        double s = 0.0;
        std::size_t c = 0;
        const double lim = clip * m;
        for (std::size_t i = 0; i < n; ++i)
            if (p[i] <= lim) { s += p[i]; ++c; }
        if (c == 0) break;
        const double m2 = s / static_cast<double>(c);
        if (std::fabs(m2 - m) < 1e-4 * m) { m = m2; break; }
        m = m2;
    }
    return m;
}

inline double median_of(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const std::size_t k = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}

// Finds pulses with a smoothed power envelope and a threshold derived from the noise floor.
inline void detect_pulses(const radar::CBuffer& x, Estimate& e) {
    const std::size_t N = x.size();
    std::vector<float> p(N);
    for (std::size_t i = 0; i < N; ++i) p[i] = std::norm(x[i]);
    e.noise_w = clipped_mean(p.data(), N, 6.0);
    std::vector<double> pre(N + 1, 0.0);
    for (std::size_t i = 0; i < N; ++i) pre[i + 1] = pre[i] + p[i];

    for (std::size_t L : {std::size_t(8), std::size_t(32), std::size_t(128)}) {
        if (L * 4 > N) break;
        e.smooth_len = L;
        std::vector<float> env(N);
        const std::size_t h = L / 2;
        for (std::size_t i = 0; i < N; ++i) {
            const std::size_t a = i > h ? i - h : 0;
            const std::size_t b = std::min(N, i + (L - h));
            env[i] = static_cast<float>((pre[b] - pre[a]) / static_cast<double>(b - a));
        }
        const double thr = e.noise_w * (1.0 + 6.0 / std::sqrt(static_cast<double>(L)));
        struct Run { std::size_t a, b; };   // [a, b)
        std::vector<Run> runs;
        std::size_t i = 0;
        while (i < N) {
            if (env[i] <= thr) { ++i; continue; }
            std::size_t j = i;
            while (j < N && env[j] > thr) ++j;
            if (!runs.empty() && i - runs.back().b < 2 * L) runs.back().b = j;
            else runs.push_back({i, j});
            i = j;
        }
        std::vector<Run> keep;
        for (const Run& r : runs) if (r.b - r.a >= L) keep.push_back(r);
        if (keep.empty()) continue;

        e.pulses.clear();
        if (keep.size() == 1 && static_cast<double>(keep[0].b - keep[0].a) >= 0.9 * static_cast<double>(N)) {
            e.continuous = true;
            e.pulse_power_w = (pre[N] - 0.0) / static_cast<double>(N);
            return;
        }
        for (const Run& r : keep) {
            PulseInfo pi;
            const std::size_t ca = std::min(r.a + L, r.b), cb = (r.b > L) ? std::max(r.b - L, ca) : ca;
            const std::size_t m0 = (cb > ca) ? ca : r.a, m1 = (cb > ca) ? cb : r.b;
            const double pm = (pre[m1] - pre[m0]) / static_cast<double>(m1 - m0);
            const double lvl = 0.5 * (e.noise_w + pm);
            std::size_t s = r.a, f = r.b - 1;
            while (s < r.b && env[s] < lvl) ++s;
            while (f > s && env[f] < lvl) --f;
            // edge refinement: choose start / end that maximise sum(p - level) inside the pulse (step-edge ML)
            {
                const long long Ll = static_cast<long long>(L);
                std::vector<double> cs(1, 0.0);
                const long long lo = std::max<long long>(0, static_cast<long long>(s) - 2 * Ll);
                const long long hi = std::min<long long>(static_cast<long long>(N), static_cast<long long>(f) + 1 + 2 * Ll);
                for (long long i = lo; i < hi; ++i) cs.push_back(cs.back() + (static_cast<double>(p[static_cast<std::size_t>(i)]) - lvl));
                auto C = [&](long long i) { return cs[static_cast<std::size_t>(i - lo)]; };
                long long bs = static_cast<long long>(s), bf = static_cast<long long>(f) + 1;
                double bestJ = -1e300;
                for (long long a2 = std::max(lo, static_cast<long long>(s) - Ll); a2 <= static_cast<long long>(s) + Ll && a2 < hi; ++a2) {
                    long long fb = bf;
                    double bj = -1e300;
                    for (long long b2 = std::max(a2 + 1, static_cast<long long>(f) + 1 - Ll); b2 <= std::min(hi, static_cast<long long>(f) + 1 + Ll); ++b2)
                        if (C(b2) > bj) { bj = C(b2); fb = b2; }
                    if (bj - C(a2) > bestJ) { bestJ = bj - C(a2); bs = a2; bf = fb; }
                }
                s = static_cast<std::size_t>(bs);
                f = static_cast<std::size_t>(bf - 1);
            }
            pi.start = static_cast<double>(s);
            pi.width = static_cast<double>(f - s + 1);
            pi.power_w = pm;
            pi.partial = (r.a == 0 || r.b == N);
            e.pulses.push_back(pi);
        }
        return;
    }
    // nothing above the threshold: continuous signal or noise only (decided later with the spectrum)
    {
        std::vector<float> env(N);
        const std::size_t L = 8;
        for (std::size_t i = 0; i < N; ++i) {
            const std::size_t a = i > 4 ? i - 4 : 0, b = std::min(N, i + 4);
            env[i] = static_cast<float>((pre[b] - pre[a]) / static_cast<double>(b - a));
        }
        double mu = 0.0, sd = 0.0;
        for (float v : env) mu += v;
        mu /= static_cast<double>(N);
        for (float v : env) sd += (v - mu) * (v - mu);
        sd = std::sqrt(sd / static_cast<double>(N));
        e.continuous = (sd / std::max(mu, 1e-300) < 2.0 / std::sqrt(static_cast<double>(L)));
        e.pulse_power_w = mu;
    }
}

// ---- template matching of the strongest complete pulse ----
struct Hyp {
    WfKind kind = WfKind::Pulse;
    int L = 0;            // code length
    double bw = 0.0;      // LFM sweep bandwidth
    int sign = 1;         // chirp direction
    std::size_t n = 0;    // pulse length in samples
    double score = 0.0;
    int lag = 0;
};

inline radar::CBuffer make_template(const Hyp& h, double fs) {
    radar::WaveformParams wp;
    wp.fs = fs;
    wp.tau = static_cast<double>(h.n) / fs;
    wp.pri = 4.0 * wp.tau;
    wp.bandwidth = h.bw;
    wp.code_length = h.L;
    switch (h.kind) {
        case WfKind::LFM: wp.type = radar::WaveformType::LFM; break;
        case WfKind::Barker: wp.type = radar::WaveformType::Barker; break;
        case WfKind::Frank: wp.type = radar::WaveformType::Frank; break;
        default: wp.type = radar::WaveformType::Pulse; break;
    }
    radar::Waveform w = radar::generate(wp);
    radar::CBuffer t(w.samples.begin(), w.samples.begin() + static_cast<std::ptrdiff_t>(w.n_pulse));
    if (h.kind == WfKind::LFM && h.sign < 0) for (auto& v : t) v = std::conj(v);
    return t;
}

// Builds the ideal replica (length = PRI samples, zero padded) from the known / estimated parameters.
inline radar::CBuffer build_replica(const Meta& m, std::size_t Ns, std::size_t& n_active) {
    radar::WaveformParams wp;
    wp.fs = m.fs.v;
    wp.pri = static_cast<double>(Ns) / m.fs.v;
    wp.tau = m.tau.v;
    wp.bandwidth = m.bandwidth.known() ? m.bandwidth.v : 0.0;
    wp.code_length = m.code_length.known() ? m.code_length.v : 13;
    switch (m.waveform.v) {
        case WfKind::LFM: wp.type = radar::WaveformType::LFM; break;
        case WfKind::Barker: wp.type = radar::WaveformType::Barker; break;
        case WfKind::Frank: wp.type = radar::WaveformType::Frank; break;
        default: wp.type = radar::WaveformType::Pulse; break;
    }
    radar::Waveform w = radar::generate(wp);
    n_active = w.n_pulse;
    radar::CBuffer r = std::move(w.samples);
    const bool down = m.chirp_rate.known() && m.chirp_rate.v < 0.0 && m.waveform.v == WfKind::LFM;
    const double off = m.center_offset.known() ? m.center_offset.v : 0.0;
    for (std::size_t i = 0; i < n_active; ++i) {
        radar::cf32 v = r[i];
        if (down) v = std::conj(v);
        if (off != 0.0) {
            const double ph = 2.0 * std::numbers::pi * off * static_cast<double>(i) / m.fs.v;
            v *= radar::cf32{static_cast<float>(std::cos(ph)), static_cast<float>(std::sin(ph))};
        }
        r[i] = v;
    }
    return r;
}

inline std::string fmt_si(double v, const char* unit) {
    const double a = std::fabs(v);
    const char* pre = "";
    double s = 1.0;
    if (a >= 1e9) { pre = "G"; s = 1e-9; } else if (a >= 1e6) { pre = "M"; s = 1e-6; }
    else if (a >= 1e3) { pre = "k"; s = 1e-3; } else if (a >= 1.0 || a == 0.0) { pre = ""; s = 1.0; }
    else if (a >= 1e-3) { pre = "m"; s = 1e3; } else if (a >= 1e-6) { pre = "u"; s = 1e6; } else { pre = "n"; s = 1e9; }
    char b[64];
    std::snprintf(b, sizeof b, "%.4g %s%s", v * s, pre, unit);
    return b;
}

inline void estimate_structure(Capture& c, Estimate& e) {
    Meta& m = c.meta;
    if (!m.fs.known() || !(m.fs.v > 0)) throw std::runtime_error("sample rate is unknown");
    const double fs = m.fs.v;
    const std::size_t N = c.rx.size();
    detect_pulses(c.rx, e);

    // signal power / SNR
    if (!e.pulses.empty()) {
        std::vector<double> pw;
        for (const auto& p : e.pulses) pw.push_back(p.power_w);
        e.pulse_power_w = median_of(pw);
    }
    if (e.pulse_power_w > e.noise_w && e.noise_w > 0.0)
        e.snr_in_db = 10.0 * std::log10((e.pulse_power_w - e.noise_w) / e.noise_w);

    if (e.continuous) {
        if (!m.waveform.known()) m.waveform.set(WfKind::CW, Src::Estimated);
        c.notes.push_back("No gaps found: treated as a continuous signal. Only spectral analysis is applied (pulse processing needs a pulsed signal).");
        return;
    }
    if (e.pulses.empty()) {
        c.notes.push_back("No pulses were found above the noise floor. If the signal is weaker than the per-sample noise, enter PRI, pulse width and waveform manually.");
        if (!m.pri.known()) m.pri.set(static_cast<double>(N) / fs, Src::Default);
        return;
    }

    // ---- pulse width ----
    {
        std::vector<double> w;
        for (const auto& p : e.pulses) if (!p.partial) w.push_back(p.width);
        if (w.empty()) for (const auto& p : e.pulses) w.push_back(p.width);
        if (!m.tau.known()) m.tau.set(median_of(w) / fs, Src::Estimated);
    }

    // ---- PRI: autocorrelation of the power envelope (robust when several echoes fall inside one PRI) ----
    if (!m.pri.known()) {
        double pri_s = 0.0;
        bool ok = false;
        const std::size_t M = next_pow2_(2 * N);
        radar::CBuffer a(M, radar::cf32{0, 0}), A(M), B(M);
        double mean = 0.0;
        for (std::size_t i = 0; i < N; ++i) mean += std::norm(c.rx[i]);
        mean /= static_cast<double>(N);
        for (std::size_t i = 0; i < N; ++i) a[i] = radar::cf32{static_cast<float>(std::norm(c.rx[i]) - mean), 0.0f};
        {
            radar::Fft fwd(M, true), inv(M, false);
            fwd.execute(a.data(), A.data());
            for (std::size_t i = 0; i < M; ++i) A[i] = radar::cf32{std::norm(A[i]), 0.0f};
            inv.execute(A.data(), B.data());
        }
        auto ac = [&](std::size_t lag) { return static_cast<double>(B[lag].real()); };
        const double tau_s = m.tau.v * fs;
        const std::size_t lo = std::max<std::size_t>(static_cast<std::size_t>(1.5 * tau_s) + 2, 8);
        const std::size_t hi = N / 2 + N / 8;   // need at least ~2 periods
        if (hi > lo + 4 && ac(0) > 0.0) {
            std::size_t best = lo;
            double bv = -1e300;
            for (std::size_t l = lo; l < std::min(hi, N - 1); ++l)
                if (ac(l) > bv) { bv = ac(l); best = l; }
            if (bv > 0.1 * ac(0) * (1.0 - static_cast<double>(best) / static_cast<double>(N)) * 0.3) {
                // refine with the farthest multiple that still shows a clear peak
                double lag = static_cast<double>(best);
                auto refine = [&](double guess, double w_samples) {
                    const std::size_t w = static_cast<std::size_t>(std::max(3.0, w_samples));
                    const std::size_t g = static_cast<std::size_t>(guess);
                    std::size_t bl = g;
                    double bvv = -1e300;
                    for (std::size_t l = (g > w ? g - w : 1); l <= g + w && l < N; ++l)
                        if (ac(l) > bvv) { bvv = ac(l); bl = l; }
                    double off = 0.0;
                    if (bl > 0 && bl + 1 < N) {
                        const double y0 = ac(bl - 1), y1 = ac(bl), y2 = ac(bl + 1);
                        const double d = y0 - 2 * y1 + y2;
                        if (d < 0) off = std::clamp(0.5 * (y0 - y2) / d, -0.5, 0.5);
                    }
                    return std::make_pair(static_cast<double>(bl) + off, bvv);
                };
                // step out through multiples of the period (x4 each time) so the search window always covers the accumulated error
                std::size_t kc = 1;
                const std::size_t kmax = static_cast<std::size_t>((static_cast<double>(N) * 0.9) / lag);
                while (kc < kmax) {
                    const std::size_t K = std::min(kmax, kc * 4);
                    const double err_per_period = 0.6 / static_cast<double>(kc);
                    const auto pk = refine(lag * static_cast<double>(K), 2.0 * static_cast<double>(K) * err_per_period + 2.0);
                    if (pk.second > 0.2 * bv * (1.0 - lag * static_cast<double>(K) / static_cast<double>(N))) {
                        lag = pk.first / static_cast<double>(K);
                        kc = K;
                    } else break;
                }
                pri_s = lag / fs;
                ok = true;
            }
        }
        if (ok) {
            m.pri.set(pri_s, Src::Estimated);
        } else {
            m.pri.set(static_cast<double>(N) / fs, Src::Default);
            c.notes.push_back("Fewer than two pulse periods in the record, so the PRI cannot be measured. Assumed: the record is exactly one PRI long. Enter the PRI if that is wrong.");
        }
    }
    // precision refinement from the pulse edges: least squares over all pairs of pulses that are a whole number of PRIs apart
    if (m.pri.src == Src::Estimated && e.pulses.size() >= 4) {
        double pri_n = m.pri.v * fs;
        for (int it = 0; it < 3; ++it) {
            double num_ = 0.0, den_ = 0.0;
            const std::size_t P = std::min<std::size_t>(e.pulses.size(), 4000);
            for (std::size_t i = 0; i < P; ++i)
                for (std::size_t j = i + 1; j < P && j < i + 400; ++j) {
                    const double d = e.pulses[j].start - e.pulses[i].start;
                    const double mm = std::round(d / pri_n);
                    if (mm < 1.0) continue;
                    const double tol = 1.5 * mm + 6.0;
                    if (std::fabs(d - mm * pri_n) > tol) continue;
                    num_ += d * mm;
                    den_ += mm * mm;
                }
            if (den_ <= 0.0) break;
            const double nn = num_ / den_;
            if (std::fabs(nn - pri_n) < 1e-9) break;
            pri_n = nn;
        }
        m.pri.set(pri_n / fs, Src::Estimated);
    }
    // jitter / stagger check: scatter of the pulse start phases inside the PRI
    if (m.pri.known() && e.pulses.size() >= 4) {
        const double pri_n = m.pri.v * fs;
        std::vector<double> ph;
        for (const auto& p : e.pulses) ph.push_back(std::fmod(p.start, pri_n));
        std::sort(ph.begin(), ph.end());
        double worst = 0.0, cs = ph[0], cmin = ph[0];
        for (std::size_t i = 1; i < ph.size(); ++i) {
            if (ph[i] - ph[i - 1] > 4.0 * static_cast<double>(e.smooth_len) + 0.02 * pri_n) { worst = std::max(worst, ph[i - 1] - cmin); cmin = ph[i]; }
            cs = ph[i];
        }
        worst = std::max(worst, cs - cmin);
        e.pri_spread = worst / pri_n;
        if (worst > 3.0 * static_cast<double>(e.smooth_len) + 2.0)
            c.notes.push_back("Pulse positions wander by " + std::to_string(worst).substr(0, 5) + " samples relative to the PRI grid: PRI jitter, stagger, or a moving target with range walk across the burst.");
    }

    // ---- waveform type by template matching on the strongest complete pulse ----
    const bool wf_given = (m.waveform.known() && m.waveform.src != Src::Estimated);
    const PulseInfo* best = nullptr;
    for (const auto& p : e.pulses)
        if (!p.partial && (!best || p.power_w > best->power_w)) best = &p;
    if (!best) best = &e.pulses[0];
    const long long n0 = std::max<long long>(4, std::llround(m.tau.v * fs));
    const long long s0 = static_cast<long long>(best->start);
    const long long margin = 8;
    auto at = [&](long long i) { return (i >= 0 && i < static_cast<long long>(N)) ? c.rx[static_cast<std::size_t>(i)] : radar::cf32{0, 0}; };

    // instantaneous phase step over the core of the pulse
    const long long c0 = s0 + n0 / 10, c1 = s0 + n0 - n0 / 10;
    std::vector<double> d;
    for (long long i = c0; i + 1 < c1; ++i) d.push_back(std::arg(at(i + 1) * std::conj(at(i))));
    if (d.size() < 8) return;
    const double dmed = median_of(d);
    // least-squares slope of d versus index (chirp)
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (std::size_t i = 0; i < d.size(); ++i) {
        const double xi = static_cast<double>(i), yi = d[i];
        sx += xi; sy += yi; sxx += xi * xi; sxy += xi * yi;
    }
    const double nn = static_cast<double>(d.size());
    const double slope_n = (nn * sxy - sx * sy) / (nn * sxx - sx * sx);   // rad / sample^2
    const double mean_d = sy / nn;
    const double w_off = dmed;                                          // robust carrier offset [rad/sample]

    const std::string lfm_centre_note =
        "LFM sweep assumed centred on 0 Hz. A sweep centred elsewhere cannot be told apart from a timing shift: it appears as a constant range offset of (centre offset / chirp rate) x c / 2.";
    if (wf_given) {   // file or user said what it is: only fill the missing numbers
        const double B = std::fabs(slope_n) * fs * static_cast<double>(n0) / (2.0 * std::numbers::pi);
        if (m.waveform.v == WfKind::LFM) {
            if (!m.bandwidth.known()) m.bandwidth.set(B, Src::Estimated);
            if (!m.chirp_rate.known()) m.chirp_rate.set((slope_n >= 0 ? 1.0 : -1.0) * (m.bandwidth.v) / m.tau.v, Src::Estimated);
        } else if (!m.bandwidth.known()) {
            m.bandwidth.set(fs / static_cast<double>(n0), Src::Estimated);
        }
        if (!m.center_offset.known()) {
            if (m.waveform.v == WfKind::LFM) { m.center_offset.set(0.0, Src::Default); c.notes.push_back(lfm_centre_note); }
            else m.center_offset.set(w_off * fs / (2.0 * std::numbers::pi), Src::Estimated);
        }
        return;
    }
    std::vector<Hyp> hyps;
    const bool tau_fixed = (m.tau.src == Src::File || m.tau.src == Src::User);
    for (long long dn = tau_fixed ? 0 : -2; dn <= (tau_fixed ? 0 : 2); ++dn) {
        const long long n = n0 + dn;
        if (n < 4) continue;
        Hyp h; h.n = static_cast<std::size_t>(n);
        h.kind = WfKind::Pulse;
        if (dn == 0) hyps.push_back(h);   // pulse length is measured from the edges; only coded types search around it
        const double B = std::fabs(slope_n) * fs * static_cast<double>(n) / (2.0 * std::numbers::pi);
        if (dn == 0 && B * static_cast<double>(n) / fs >= 2.0 && B < 0.98 * fs) {
            Hyp l = h; l.kind = WfKind::LFM; l.bw = B; l.sign = slope_n >= 0 ? 1 : -1;
            hyps.push_back(l);
        }
        for (int L : {2, 3, 4, 5, 7, 11, 13}) {
            if (n % L) continue;
            Hyp b = h; b.kind = WfKind::Barker; b.L = L;
            hyps.push_back(b);
        }
        for (int L : {4, 9, 16, 25, 36, 49, 64}) {
            if (n % L) continue;
            Hyp b = h; b.kind = WfKind::Frank; b.L = L;
            hyps.push_back(b);
        }
    }
    double best_sc = -1.0;
    Hyp bh;
    for (Hyp& h : hyps) {
        radar::CBuffer t;
        try { t = make_template(h, fs); } catch (...) { continue; }
        double et = 0.0;
        for (auto& v : t) et += std::norm(v);
        for (long long lag = -3; lag <= 3; ++lag) {
            std::complex<double> acc{0, 0};
            double ex = 0.0;
            for (std::size_t j = 0; j < t.size(); ++j) {
                const std::complex<double> xv = at(s0 + lag + static_cast<long long>(j));
                const double ph = -w_off * static_cast<double>(j);
                const std::complex<double> tv = std::complex<double>(t[j]) * std::complex<double>(std::cos(ph), std::sin(ph));
                acc += xv * std::conj(tv);
                ex += std::norm(xv);
            }
            const double sc = std::abs(acc) / std::sqrt(std::max(ex * et, 1e-300));
            // simpler hypotheses win ties: small penalty on complexity
            const double pen = (h.kind == WfKind::Pulse) ? 0.0 : (h.kind == WfKind::LFM ? 0.004 : 0.01);
            if (sc - pen > best_sc) { best_sc = sc - pen; bh = h; bh.score = sc; bh.lag = static_cast<int>(lag); }
        }
    }
    (void)margin; (void)mean_d;
    e.class_score = bh.score;
    if (bh.score < 0.5) {
        m.waveform.set(WfKind::PolyCoded, Src::Estimated);
        c.notes.push_back("The pulse shape was not recognised (best template match " + std::to_string(bh.score).substr(0, 4) +
                          "). The measured pulse itself is used as the matched-filter replica.");
        return;
    }
    m.waveform.set(bh.kind, Src::Estimated);
    if (!tau_fixed) m.tau.set(static_cast<double>(bh.n) / fs, Src::Estimated);
    if (bh.kind == WfKind::LFM) { m.center_offset.set(0.0, Src::Default); c.notes.push_back(lfm_centre_note); }
    else m.center_offset.set(w_off * fs / (2.0 * std::numbers::pi), Src::Estimated);
    std::ostringstream os;
    os << wf_name(bh.kind);
    if (bh.kind == WfKind::LFM) {
        if (!m.bandwidth.known()) m.bandwidth.set(bh.bw, Src::Estimated);
        m.chirp_rate.set(bh.sign * bh.bw / (static_cast<double>(bh.n) / fs), Src::Estimated);
        os << ", sweep " << fmt_si(bh.bw, "Hz") << (bh.sign > 0 ? " up" : " down");
    } else if (bh.kind == WfKind::Barker || bh.kind == WfKind::Frank) {
        if (!m.code_length.known()) m.code_length.set(bh.L, Src::Estimated);
        if (!m.bandwidth.known()) m.bandwidth.set(fs * static_cast<double>(bh.L) / static_cast<double>(bh.n), Src::Estimated);
        os << ", length " << bh.L;
    } else {
        if (!m.bandwidth.known()) m.bandwidth.set(fs / static_cast<double>(bh.n), Src::Estimated);   // ~1/tau
    }
    e.class_detail = os.str();
}

}  // namespace sigan
