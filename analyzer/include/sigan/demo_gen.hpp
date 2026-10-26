#pragma once
// Test / demo signal generator: builds coherent pulse trains with RadarSim's own simulator.
// Each pulse is simulated with the target range advanced by v*PRI, which gives the correct Doppler phase progression.
#include <cstdint>
#include <string>
#include <vector>
#include "radar/simulation.hpp"
#include "radar/types.hpp"

namespace sigan {

struct BurstSpec {
    radar::SimulationParams base;
    int pulses = 64;
};

// t_start_s: time of the first pulse (targets keep moving between bursts); seed_salt varies the noise per burst.
inline radar::CBuffer make_burst(const BurstSpec& b, double t_start_s = 0.0, std::uint64_t seed_salt = 0) {
    radar::CBuffer all;
    const std::size_t N = radar::total_samples(b.base.wf);
    all.reserve(N * static_cast<std::size_t>(b.pulses));
    for (int k = 0; k < b.pulses; ++k) {
        radar::SimulationParams p = b.base;
        const double t = t_start_s + static_cast<double>(k) * p.wf.pri;
        p.ch.range_m = b.base.ch.range_m - b.base.ch.velocity_mps * t;
        for (auto& e : p.extra_targets) e.range_m -= e.velocity_mps * t;
        p.ch.seed = b.base.ch.seed + seed_salt * 1000003ull + static_cast<std::uint64_t>(k);
        p.run_detection = false;
        const auto r = radar::simulate(p);
        all.insert(all.end(), r->rx.begin(), r->rx.end());
    }
    return all;
}

inline BurstSpec lfm_two_targets() {
    BurstSpec b;
    auto& p = b.base;
    p.wf.type = radar::WaveformType::LFM;
    p.wf.fs = 10e6; p.wf.pri = 200e-6; p.wf.tau = 20e-6; p.wf.bandwidth = 2e6;
    p.ch.fc = 10e9; p.ch.range_m = 10000.0; p.ch.velocity_mps = 20.0;
    p.ch.snr_mode = radar::SnrMode::Manual; p.ch.snr_db = 8.0; p.ch.seed = 777;
    p.extra_targets.push_back({14250.0, -10.0, -6.0});
    p.run_detection = false;
    b.pulses = 64;
    return b;
}

inline BurstSpec barker_one_target() {
    BurstSpec b;
    auto& p = b.base;
    p.wf.type = radar::WaveformType::Barker;
    p.wf.fs = 10e6; p.wf.pri = 200e-6; p.wf.tau = 13e-6; p.wf.code_length = 13;
    p.ch.fc = 10e9; p.ch.range_m = 6000.0; p.ch.velocity_mps = -15.0;
    p.ch.snr_mode = radar::SnrMode::Manual; p.ch.snr_db = 10.0; p.ch.seed = 4242;
    p.run_detection = false;
    b.pulses = 32;
    return b;
}

}  // namespace sigan
