#include <gtest/gtest.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "radar/exporters.hpp"
#include "radar/export_hdf5.hpp"
#include "sigan/demo_gen.hpp"
#include "sigan/estimate.hpp"
#include "sigan/loaders.hpp"
#include "sigan/process.hpp"
#include "sigan/report_html.hpp"

using namespace sigan;
namespace fs = std::filesystem;

static std::string tmp(const std::string& name) {
    const fs::path d = fs::temp_directory_path() / "sigan_tests";
    fs::create_directories(d);
    return (d / name).string();
}

TEST(SigAn, LfmBurstBlindEstimateAndRangeDoppler) {
    const auto b = lfm_two_targets();
    const auto x = make_burst(b);
    const std::string p = tmp("lfm.bin");
    radar::write_bin(p, x, radar::BinFormat::Float32, b.base.wf.fs, b.base.ch.fc, "rx", false);
    Capture c = load_any(p);
    EXPECT_TRUE(c.meta.fs.known());
    EXPECT_FALSE(c.meta.pri.known());
    Estimate e;
    estimate_structure(c, e);
    EXPECT_EQ(c.meta.waveform.v, WfKind::LFM);
    EXPECT_NEAR(c.meta.tau.v, 20e-6, 0.5e-6);
    EXPECT_NEAR(c.meta.pri.v, 200e-6, 0.2e-6);
    EXPECT_NEAR(c.meta.bandwidth.v, 2e6, 0.15e6);
    ProcOptions o;
    ProcResult r = analyze(c, o);
    ASSERT_EQ(r.K, 64u);
    ASSERT_FALSE(r.peaks.empty());
    EXPECT_NEAR(r.peaks[0].range_m, 10000.0 - 0.13, 16.0);
    ASSERT_TRUE(r.has_rd);
    bool t1 = false, t2 = false;
    for (const auto& d : r.rd_dets) {
        if (std::fabs(d.range_m - 10000.0) < 20.0 && std::fabs(d.velocity_mps - 20.0) < 0.6) t1 = true;
        if (std::fabs(d.range_m - 14250.0) < 20.0 && std::fabs(d.velocity_mps + 10.0) < 0.6) t2 = true;
    }
    EXPECT_TRUE(t1) << "primary target (10 km, +20 m/s) not found";
    EXPECT_TRUE(t2) << "second target (14.25 km, -10 m/s) not found";
    const std::string html = build_report(c, e, r, o);
    EXPECT_NE(html.find("Range-Doppler"), std::string::npos);
    EXPECT_NE(html.find("estimated"), std::string::npos);
}

TEST(SigAn, BarkerBurstIsRecognised) {
    const auto b = barker_one_target();
    const auto x = make_burst(b);
    const std::string p = tmp("barker.bin");
    radar::write_bin(p, x, radar::BinFormat::Float32, b.base.wf.fs, b.base.ch.fc, "rx", false);
    Capture c = load_any(p);
    Estimate e;
    estimate_structure(c, e);
    EXPECT_EQ(c.meta.waveform.v, WfKind::Barker);
    EXPECT_EQ(c.meta.code_length.v, 13);
    ProcOptions o;
    ProcResult r = analyze(c, o);
    bool ok = false;
    for (const auto& d : r.rd_dets)
        if (std::fabs(d.range_m - 6000.0) < 20.0 && std::fabs(d.velocity_mps + 15.0) < 0.6) ok = true;
    EXPECT_TRUE(ok);
}

TEST(SigAn, RadarSimHdf5UsesStoredReference) {
    radar::SimulationParams p;
    p.wf.type = radar::WaveformType::LFM;
    p.wf.fs = 10e6; p.wf.pri = 1e-3; p.wf.tau = 100e-6; p.wf.bandwidth = 2e6;
    p.ch.fc = 10e9; p.ch.range_m = 30123.4; p.ch.snr_db = 0.0; p.ch.seed = 5;
    const auto sim = radar::simulate(p);
    const std::string path = tmp("single.h5");
    radar::write_hdf5(path, *sim);
    Capture c = load_any(path);
    EXPECT_TRUE(c.truth.present);
    EXPECT_EQ(c.meta.waveform.v, WfKind::LFM);
    Estimate e;
    estimate_structure(c, e);
    ProcOptions o;
    ProcResult r = analyze(c, o);
    ASSERT_FALSE(r.peaks.empty());
    EXPECT_NEAR(r.peaks[0].range_m, 30123.4, 1.0);
    EXPECT_NE(r.replica_source.find("tx_clean"), std::string::npos);
}

TEST(SigAn, Ci16AndSigmfLoad) {
    radar::CBuffer x(2048);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = radar::cf32{std::cos(0.05f * static_cast<float>(i)), std::sin(0.05f * static_cast<float>(i))};
    const std::string data = tmp("t.sigmf-data");
    {
        auto f = radar::open_file(data, "wb");
        std::vector<std::int16_t> v(2 * x.size());
        for (std::size_t i = 0; i < x.size(); ++i) { v[2 * i] = static_cast<std::int16_t>(x[i].real() * 10000); v[2 * i + 1] = static_cast<std::int16_t>(x[i].imag() * 10000); }
        std::fwrite(v.data(), 2, v.size(), f.get());
    }
    {
        std::ofstream m(tmp("t.sigmf-meta"));
        m << "{\"global\": {\"core:datatype\": \"ci16_le\", \"core:sample_rate\": 2000000}, \"captures\": [{\"core:frequency\": 915000000}]}";
    }
    Capture c = load_any(tmp("t.sigmf-meta"));
    EXPECT_EQ(c.rx.size(), 2048u);
    EXPECT_NEAR(c.meta.fs.v, 2e6, 1.0);
    EXPECT_NEAR(c.meta.fc.v, 915e6, 1.0);
    EXPECT_NEAR(c.rx[10].real(), std::cos(0.5f) * 10000.0, 2.0);
    const std::string raw = tmp("t.iq");
    fs::copy_file(data, raw, fs::copy_options::overwrite_existing);
    Capture d = load_any(raw, "ci16");   // raw reader on the same bytes
    EXPECT_FALSE(d.meta.fs.known());
}

TEST(SigAn, CpiMapOnly) {
    radar::SimulationParams p;
    p.wf.type = radar::WaveformType::LFM;
    p.wf.fs = 1e6; p.wf.pri = 1e-3; p.wf.tau = 100e-6; p.wf.bandwidth = 2e5;
    p.ch.fc = 10e9; p.ch.range_m = 30e3; p.ch.velocity_mps = 3.7474; p.ch.snr_db = 0.0;
    radar::CpiParams cp;
    cp.pulses = 64; cp.gate_len = 256;
    const auto r = radar::simulate_cpi(p, cp);
    const std::string path = tmp("cpi.h5");
    radar::write_hdf5_cpi(path, *r);
    Capture c = load_any(path);
    ASSERT_GT(c.rd.rows, 0u);
    ProcOptions o;
    ProcResult pr = analyze(c, o);
    ASSERT_FALSE(pr.rd_dets.empty());
    EXPECT_NEAR(pr.rd_dets[0].range_m, 30e3, 160.0);
    EXPECT_NEAR(pr.rd_dets[0].velocity_mps, 3.7474, 0.4);
}

TEST(SigAn, UnitsAreHonest) {
    EXPECT_EQ(fmt_si(2.5e6, "Hz"), "2.5 MHz");
    EXPECT_EQ(fmt_si(20e-6, "s"), "20 us");
}
