// sigan_demo: writes sample captures for trying the analyser (single pulse, LFM burst with two targets, Barker burst).
#include <cstdio>
#include <filesystem>
#include <string>
#include "radar/cpi.hpp"
#include "radar/export_hdf5.hpp"
#include "radar/exporters.hpp"
#include "radar/simulation.hpp"
#include "sigan/demo_gen.hpp"

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "sigan_demo";
    try {
        std::filesystem::create_directories(dir);
        // 1. single pulse with everything stored (RadarSim HDF5)
        {
            radar::SimulationParams p;
            p.wf.type = radar::WaveformType::LFM;
            p.wf.fs = 10e6; p.wf.pri = 1e-3; p.wf.tau = 100e-6; p.wf.bandwidth = 2e6;
            p.ch.fc = 10e9; p.ch.range_m = 30e3; p.ch.velocity_mps = 0.0;
            p.ch.snr_db = 0.0; p.ch.seed = 99;
            const auto r = radar::simulate(p);
            radar::write_hdf5(dir + "/single_pulse.h5", *r);
        }
        // 2. LFM burst, two targets, raw float32 + sidecar that carries only fs and fc (like RadarSim's bin export)
        {
            const auto b = sigan::lfm_two_targets();
            const auto x = sigan::make_burst(b);
            radar::write_bin(dir + "/burst_lfm.bin", x, radar::BinFormat::Float32, b.base.wf.fs, b.base.ch.fc, "rx", false);
        }
        // 3. Barker-13 burst
        {
            const auto b = sigan::barker_one_target();
            const auto x = sigan::make_burst(b);
            radar::write_bin(dir + "/burst_barker.bin", x, radar::BinFormat::Float32, b.base.wf.fs, b.base.ch.fc, "rx", false);
        }
        // 4. already processed CPI map (RadarSim CPI export)
        {
            radar::SimulationParams p;
            p.wf.type = radar::WaveformType::LFM;
            p.wf.fs = 1e6; p.wf.pri = 1e-3; p.wf.tau = 100e-6; p.wf.bandwidth = 2e5;
            p.ch.fc = 10e9; p.ch.range_m = 30e3; p.ch.velocity_mps = 3.7474; p.ch.snr_db = -10.0;
            radar::CpiParams c;
            c.pulses = 64; c.gate_len = 256;
            const auto r = radar::simulate_cpi(p, c);
            radar::write_hdf5_cpi(dir + "/cpi_map.h5", *r);
        }
        std::printf("demo files written to %s\n", dir.c_str());
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
