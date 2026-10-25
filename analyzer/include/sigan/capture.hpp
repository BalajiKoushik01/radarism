#pragma once
// SigAn: data model for a loaded capture. Every metadata value remembers WHERE it came from, so the report can
// say "given by the file", "estimated", "default (assumed)" or "entered by the user".
#include <cstddef>
#include <string>
#include <vector>
#include "radar/types.hpp"

namespace sigan {

enum class Src { Unknown, File, Estimated, Default, User };

inline const char* src_name(Src s) {
    switch (s) {
        case Src::File: return "from file";
        case Src::Estimated: return "estimated";
        case Src::Default: return "default (assumed)";
        case Src::User: return "entered by user";
        default: return "unknown";
    }
}

template <class T>
struct Field {
    T v{};
    Src src = Src::Unknown;
    bool known() const { return src != Src::Unknown; }
    void set(const T& x, Src s) { v = x; src = s; }
};

enum class WfKind { Unknown, CW, Pulse, LFM, Barker, Frank, PolyCoded };

inline const char* wf_name(WfKind k) {
    switch (k) {
        case WfKind::CW: return "CW / continuous";
        case WfKind::Pulse: return "Unmodulated pulse";
        case WfKind::LFM: return "LFM (chirp)";
        case WfKind::Barker: return "Barker phase code";
        case WfKind::Frank: return "Frank polyphase code";
        case WfKind::PolyCoded: return "Coded pulse (type not resolved)";
        default: return "Unknown";
    }
}

struct Meta {
    Field<double> fs;            // sample rate [Hz]            (required)
    Field<double> fc;            // carrier frequency [Hz]      (needed for velocity only)
    Field<double> pri;           // pulse repetition interval [s]
    Field<double> tau;           // pulse width [s]
    Field<double> bandwidth;     // sweep / occupied bandwidth [Hz]
    Field<double> chirp_rate;    // [Hz/s], signed
    Field<double> center_offset; // mean frequency offset of the pulse from baseband centre [Hz]
    Field<WfKind> waveform;
    Field<int> code_length;
    Field<double> t0_samples;    // sample index that coincides with the transmit instant (range zero)
};

// Values stored by RadarSim, used to check the analyser's answer (never used for the processing itself).
struct Truth {
    bool present = false;
    double range_m = 0.0, velocity_mps = 0.0, snr_in_db = 0.0;
};

struct RdMap {                    // an already range-Doppler processed map (RadarSim CPI export)
    std::vector<float> power;     // rows x cols, fftshifted Doppler rows
    std::size_t rows = 0, cols = 0, gate_start = 0;
    double doppler_res_hz = 0.0, prf_hz = 0.0;
};

struct Capture {
    std::string path, format;          // format: "RadarSim HDF5", "bin+json", "SigMF", "raw", "csv"
    radar::CBuffer rx;                 // received I/Q (may be empty if only an RD map was given)
    radar::CBuffer ref;                // optional clean reference / replica (one PRI long, zero padded)
    std::size_t ref_active = 0;        // active samples in ref (0 = unknown)
    Meta meta;
    Truth truth;
    RdMap rd;                          // rd.rows > 0 when the file is an RD map
    std::vector<std::string> notes;    // warnings and remarks collected while loading / estimating
    double file_mb = 0.0;
};

}  // namespace sigan
