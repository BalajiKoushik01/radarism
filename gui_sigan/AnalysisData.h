#pragma once
// Everything the SigAn window needs for one analysis run. Immutable once published; the plot widgets keep it
// alive through shared_ptr, and the pyramids below borrow from it.
#include <QString>
#include <cmath>
#include <memory>
#include "radar/cpi.hpp"
#include "radar/minmax_pyramid.hpp"
#include "sigan/capture.hpp"
#include "sigan/estimate.hpp"
#include "sigan/process.hpp"

struct AnalysisData {
    std::shared_ptr<sigan::Capture> cap;
    sigan::Estimate est;
    sigan::ProcResult res;
    sigan::ProcOptions opt;
    double fs = 0.0, t0 = 0.0;
    radar::MinMaxPyramid iq_i, iq_q;      // borrowed from cap->rx (stride 2)
    radar::MinMaxPyramid pwr_db;          // received power vs time, dB re peak
    radar::MinMaxPyramid psd;             // dB re peak
    radar::MinMaxPyramid prof1, profI, thr;   // range profile (pulse 1, integrated, CFAR threshold), dB re floor
    radar::CpiResultPtr rd;               // adapter so the RadarSim range-Doppler widget can draw the map
};

inline std::shared_ptr<AnalysisData> makeAnalysisData(std::shared_ptr<sigan::Capture> cap, const sigan::Estimate& est,
                                                      const sigan::ProcResult& res, const sigan::ProcOptions& opt) {
    auto d = std::make_shared<AnalysisData>();
    d->cap = cap;
    d->est = est;
    d->res = res;
    d->opt = opt;
    d->fs = cap->meta.fs.v;
    d->t0 = cap->meta.t0_samples.known() ? cap->meta.t0_samples.v : 0.0;

    const std::size_t N = cap->rx.size();
    if (N >= 2) {
        const float* p = reinterpret_cast<const float*>(cap->rx.data());
        d->iq_i = radar::MinMaxPyramid(p, N, 2);
        d->iq_q = radar::MinMaxPyramid(p + 1, N, 2);
        radar::RBuffer db(N);
        float pk = 1e-30f;
        for (std::size_t i = 0; i < N; ++i) { db[i] = std::norm(cap->rx[i]); pk = std::max(pk, db[i]); }
        for (std::size_t i = 0; i < N; ++i) db[i] = 10.0f * std::log10(std::max(db[i], 1e-30f * pk) / pk);
        d->pwr_db = radar::MinMaxPyramid(std::move(db));
    }
    if (res.psd_db.size() >= 2) d->psd = radar::MinMaxPyramid(radar::RBuffer(res.psd_db.begin(), res.psd_db.end()));
    auto to_db = [&](const std::vector<float>& v) {
        radar::RBuffer o(v.size());
        const double fl = std::max(res.floor_w, 1e-300);
        for (std::size_t i = 0; i < v.size(); ++i) o[i] = static_cast<float>(10.0 * std::log10(std::max<double>(v[i], 1e-300) / fl));
        return o;
    };
    if (res.prof_int.size() >= 2) {
        d->profI = radar::MinMaxPyramid(to_db(res.prof_int));
        if (res.K > 1 && res.prof_first.size() == res.prof_int.size()) d->prof1 = radar::MinMaxPyramid(to_db(res.prof_first));
        if (!res.cfar_thr.empty()) d->thr = radar::MinMaxPyramid(to_db(res.cfar_thr));
    }
    if (res.has_rd && res.rd_rows > 0 && res.rd_cols > 0 && d->fs > 0.0 && res.Ns > 0) {
        auto cr = std::make_shared<radar::CpiResult>();
        const double binM = radar::kSpeedOfLight / (2.0 * d->fs);
        const long long Ns = static_cast<long long>(res.Ns);
        const long long shift = static_cast<long long>(std::llround(d->t0));
        const long long gs = (((static_cast<long long>(res.rd_gate_start) - shift) % Ns) + Ns) % Ns;
        cr->sim.wf.fs = d->fs;
        cr->sim.ch.fc = (cap->meta.fc.known() && cap->meta.fc.v > 0.0) ? cap->meta.fc.v : 10e9;   // velocity axis needs fc
        cr->sim.run_detection = true;
        cr->n = res.Ns;
        cr->gate_start = static_cast<std::size_t>(gs);
        cr->gate_len = res.rd_cols;
        cr->doppler_rows = res.rd_rows;
        cr->rd_power.assign(res.rd.begin(), res.rd.end());
        cr->rd_noise_floor_w = std::max(res.rd_floor_w, 1e-300);
        cr->report.prf_hz = res.prf_hz;
        const double dres = res.doppler_res_hz > 0.0 ? res.doppler_res_hz : 1.0;
        for (const auto& det : res.rd_dets) {
            radar::CpiDetection cd;
            long long col = (static_cast<long long>(std::llround(det.range_m / binM)) - gs) % Ns;
            if (col < 0) col += Ns;
            cd.gate_bin = static_cast<std::size_t>(std::min<long long>(col, static_cast<long long>(res.rd_cols) - 1));
            const long long row = std::llround(det.doppler_hz / dres) + static_cast<long long>(res.rd_rows / 2);
            cd.doppler_bin = static_cast<std::size_t>(std::clamp<long long>(row, 0, static_cast<long long>(res.rd_rows) - 1));
            cd.range_m = det.range_m;
            cd.doppler_hz = det.doppler_hz;
            cd.snr_db = det.snr_db;
            cr->detections.push_back(cd);
        }
        d->rd = cr;
    }
    return d;
}
