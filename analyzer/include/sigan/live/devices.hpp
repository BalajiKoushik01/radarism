#pragma once
// Hardware registry, identification and LAN discovery.
//  - drivers():       every driver SigAn ships (this list is what the GUI offers)
//  - classify_idn():  recognise an instrument from its *IDN? reply (vendor, kind, matching driver, advice)
//  - discover_hosts() / discover_lan(): find SCPI instruments on the network
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "sigan/live/scpi.hpp"
#include "sigan/live/source_spec.hpp"
#include "sigan/live/transport.hpp"

namespace sigan::live {

enum class DriverId { Simulator, KeysightScope, RohdeScope, TekScope, RigolScope, RtlSdr, IqTcpConnect, IqTcpListen, IqFile };

struct DriverInfo {
    DriverId id;
    const char* label;      // shown in the GUI
    const char* category;   // Oscilloscope / SDR / Stream / Simulator
    bool network;           // uses host + port
    bool scpi;              // identified with *IDN?
    int default_port;
    const char* status;     // honest verification state
    const char* notes;
};

inline const std::vector<DriverInfo>& drivers() {
    static const std::vector<DriverInfo> d = {
        {DriverId::KeysightScope, "Keysight oscilloscope (Infiniium, InfiniiVision, UXR/MXR/EXR)", "Oscilloscope", true, true, 5025, "tested against a mock scope", "I and Q on two channels, or one real IF channel"},
        {DriverId::RohdeScope, "Rohde & Schwarz oscilloscope (RTO, RTP, RTE, RTB, MXO)", "Oscilloscope", true, true, 5025, "tested against a mock scope", "REAL,32 data"},
        {DriverId::TekScope, "Tektronix oscilloscope (MSO/DPO 4/5/6 series, TDS)", "Oscilloscope", true, true, 4000, "tested against a mock scope", "port 4000 is the Tektronix raw-socket default; 5025 on newer models"},
        {DriverId::RigolScope, "Rigol oscilloscope (DS/MSO/DHO)", "Oscilloscope", true, true, 5555, "tested against a mock scope", "one read of up to about 125k points per channel"},
        {DriverId::RtlSdr, "RTL-SDR dongle via rtl_tcp", "SDR", true, false, 1234, "tested against a mock rtl_tcp", "start `rtl_tcp -a <ip>` on the machine with the dongle; at most about 2.4 MS/s"},
        {DriverId::IqTcpConnect, "Raw I/Q stream: connect to a TCP server", "Stream", true, false, 5555, "tested", "any SDR bridge or GNU Radio TCP sink; sample rate must be given"},
        {DriverId::IqTcpListen, "Raw I/Q stream: wait for a TCP sender", "Stream", true, false, 5555, "tested", "SigAn listens, the sender connects"},
        {DriverId::IqFile, "Raw I/Q file, FIFO or stdin ('-')", "Stream", false, false, 0, "tested", "a growing file is followed like `tail -f`"},
        {DriverId::Simulator, "Built-in simulator (no hardware)", "Simulator", false, false, 0, "tested", "LFM or Barker bursts with moving targets"},
    };
    return d;
}

inline const DriverInfo& driver(DriverId id) {
    for (const auto& d : drivers()) if (d.id == id) return d;
    return drivers().back();
}

struct DeviceClass {
    std::string vendor, model, idn;
    enum Kind { Unknown, Scope, SignalGenerator, SpectrumAnalyzer, Awg, Other } kind = Unknown;
    bool has_driver = false;       // can SigAn capture from it?
    DriverId driver = DriverId::Simulator;
    std::string advice;            // what the user should do
};

inline std::string upper(std::string s) { for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }
inline bool starts_with_any(const std::string& m, std::initializer_list<const char*> p) {
    for (const char* x : p) if (m.rfind(x, 0) == 0) return true;
    return false;
}

inline DeviceClass classify_idn(const std::string& idn_in) {
    DeviceClass c;
    std::string idn = idn_in;
    while (!idn.empty() && (idn.back() == '\n' || idn.back() == '\r' || idn.back() == ' ')) idn.pop_back();
    c.idn = idn;
    const std::string U = upper(idn);
    const auto comma = U.find(',');
    std::string vend = comma == std::string::npos ? U : U.substr(0, comma);
    std::string model;
    if (comma != std::string::npos) {
        const auto c2 = U.find(',', comma + 1);
        model = U.substr(comma + 1, c2 == std::string::npos ? std::string::npos : c2 - comma - 1);
        while (!model.empty() && model.front() == ' ') model.erase(model.begin());
    }
    c.model = model;
    auto has = [&](const char* s) { return vend.find(s) != std::string::npos; };
    const char* gen_advice = "This is a signal generator: it outputs signals and cannot be captured. Connect its output (through suitable attenuation) to an oscilloscope or SDR and select that instrument. Generator control is planned.";
    const char* san_advice = "This is a spectrum / signal analyser. I/Q capture from analysers is not supported yet. Use a scope or SDR, or export I/Q to a file and open it.";
    if (has("KEYSIGHT") || has("AGILENT") || has("HEWLETT")) {
        c.vendor = "Keysight";
        if (starts_with_any(model, {"MSO", "DSO", "DSA", "MXR", "EXR", "UXR", "S-", "DSOX", "MSOX", "DSOS", "MSOS", "DSOZ", "MSOV", "DSAV"})) { c.kind = DeviceClass::Scope; c.has_driver = true; c.driver = DriverId::KeysightScope; }
        else if (starts_with_any(model, {"N51", "E443", "E442", "E82", "M938", "M9484", "M9383"})) { c.kind = DeviceClass::SignalGenerator; c.advice = gen_advice; }
        else if (starts_with_any(model, {"N90", "N91", "N93", "N96", "N99", "E444", "MXA", "PXA", "EXA", "CXA", "UXA"})) { c.kind = DeviceClass::SpectrumAnalyzer; c.advice = san_advice; }
        else if (starts_with_any(model, {"N52", "N53", "N54", "E83", "E50"})) { c.kind = DeviceClass::Other; c.advice = "This looks like a network analyser: not a radar signal source. Choose an oscilloscope or SDR instead."; }
        else if (starts_with_any(model, {"33", "81", "M81", "M819", "M8190", "M8195", "N82", "N8241", "N8242"})) { c.kind = DeviceClass::Awg; c.advice = "This is a function / arbitrary waveform generator: output only. Capture its output with a scope or SDR."; }
    } else if (has("ROHDE")) {
        c.vendor = "Rohde & Schwarz";
        if (starts_with_any(model, {"RTO", "RTP", "RTE", "RTB", "RTM", "MXO", "RTC", "RTH"})) { c.kind = DeviceClass::Scope; c.has_driver = true; c.driver = DriverId::RohdeScope; }
        else if (starts_with_any(model, {"SMW", "SMB", "SMA", "SMBV", "SMJ", "SMU", "SGS", "SMC", "SMCV", "SMF", "SMM", "SMBV"})) { c.kind = DeviceClass::SignalGenerator; c.advice = gen_advice; }
        else if (starts_with_any(model, {"FSW", "FSV", "FPL", "FPS", "FSP", "FSQ", "ESW", "FSH", "ETL", "FSL", "FSVA", "FSWP"})) { c.kind = DeviceClass::SpectrumAnalyzer; c.advice = san_advice; }
    } else if (has("TEKTRONIX")) {
        c.vendor = "Tektronix";
        if (starts_with_any(model, {"MSO", "DPO", "MDO", "TDS", "DSA", "TBS", "TPS"})) { c.kind = DeviceClass::Scope; c.has_driver = true; c.driver = DriverId::TekScope; }
        else if (starts_with_any(model, {"AWG", "AFG"})) { c.kind = DeviceClass::Awg; c.advice = "This is a waveform generator: output only. Capture its output with a scope or SDR."; }
        else if (starts_with_any(model, {"RSA", "SPECMON"})) { c.kind = DeviceClass::SpectrumAnalyzer; c.advice = san_advice; }
    } else if (has("RIGOL")) {
        c.vendor = "Rigol";
        if (starts_with_any(model, {"DS", "MSO", "DHO", "MHO"}) && !starts_with_any(model, {"DSA"})) { c.kind = DeviceClass::Scope; c.has_driver = true; c.driver = DriverId::RigolScope; }
        else if (starts_with_any(model, {"DG", "DSG"})) { c.kind = DeviceClass::SignalGenerator; c.advice = gen_advice; }
        else if (starts_with_any(model, {"DSA", "RSA"})) { c.kind = DeviceClass::SpectrumAnalyzer; c.advice = san_advice; }
    } else if (has("SIGAN")) {
        c.vendor = "SigAn mock"; c.kind = DeviceClass::Scope; c.has_driver = true; c.driver = DriverId::KeysightScope;
    } else {
        c.vendor = comma == std::string::npos ? "unknown" : vend;
    }
    if (c.kind == DeviceClass::Unknown) c.advice = "Instrument not recognised. If it is an oscilloscope, choose its vendor's driver by hand.";
    return c;
}

struct FoundDevice {
    std::string host;
    int port = 0;
    std::string idn;
    DeviceClass cls;
};

// Probe one host:port for a SCPI instrument. Returns true if it answered *IDN?.
inline bool probe_scpi(const std::string& host, int port, int connect_ms, int idn_ms, FoundDevice& out) {
    std::string err;
    auto t = tcp_connect(host, port, connect_ms, err);
    if (!t) return false;
    ScpiClient c(std::move(t));
    std::string id;
    if (!c.query("*IDN?", id, idn_ms, err)) return false;
    out.host = host; out.port = port; out.idn = id; out.cls = classify_idn(id);
    return true;
}

// Scan an explicit host list (also used by tests) on the usual SCPI socket ports. Runs probes in parallel.
inline std::vector<FoundDevice> discover_hosts(const std::vector<std::string>& hosts, const std::vector<int>& ports = {5025, 5555, 4000},
                                               int connect_ms = 400, int idn_ms = 1200) {
    std::vector<FoundDevice> found;
    std::mutex m;
    std::atomic<std::size_t> next{0};
    std::vector<std::pair<std::string, int>> jobs;
    for (const auto& h : hosts) for (int p : ports) jobs.emplace_back(h, p);
    auto worker = [&] {
        for (;;) {
            const std::size_t i = next++;
            if (i >= jobs.size()) return;
            FoundDevice f;
            if (probe_scpi(jobs[i].first, jobs[i].second, connect_ms, idn_ms, f)) { std::lock_guard<std::mutex> lk(m); found.push_back(f); }
        }
    };
    std::vector<std::thread> th;
    const std::size_t nt = std::min<std::size_t>(64, std::max<std::size_t>(1, jobs.size()));
    for (std::size_t i = 0; i < nt; ++i) th.emplace_back(worker);
    for (auto& t : th) t.join();
    std::sort(found.begin(), found.end(), [](const FoundDevice& a, const FoundDevice& b) { return a.host == b.host ? a.port < b.port : a.host < b.host; });
    return found;
}

// Hosts of the local IPv4 subnets (capped at 254 per interface; a larger network is limited to the /24 around our address).
inline std::vector<std::string> local_subnet_hosts() {
    std::vector<std::string> out;
    ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0) return out;
    for (ifaddrs* p = ifa; p; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET || !p->ifa_netmask || (p->ifa_flags & IFF_LOOPBACK)) continue;
        const std::uint32_t ip = ntohl(reinterpret_cast<sockaddr_in*>(p->ifa_addr)->sin_addr.s_addr);
        std::uint32_t mask = ntohl(reinterpret_cast<sockaddr_in*>(p->ifa_netmask)->sin_addr.s_addr);
        if (mask < 0xFFFFFF00u) mask = 0xFFFFFF00u;
        const std::uint32_t net = ip & mask;
        for (std::uint32_t h = 1; h < (~mask); ++h) {
            const std::uint32_t a = net | h;
            if (a == ip) continue;
            char b[32];
            std::snprintf(b, sizeof b, "%u.%u.%u.%u", (a >> 24) & 255, (a >> 16) & 255, (a >> 8) & 255, a & 255);
            out.emplace_back(b);
        }
    }
    freeifaddrs(ifa);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

inline std::vector<FoundDevice> discover_lan() { return discover_hosts(local_subnet_hosts()); }

// ---- rtl_tcp (RTL-SDR) ----------------------------------------------------------------------------------------
// Protocol: server sends "RTL0" + tuner type + gain count (12 bytes), then raw unsigned 8-bit I/Q. The client sends 5-byte
// commands: one command byte and a big-endian 32-bit value.
struct RtlSpec {
    std::string host = "127.0.0.1";
    int port = 1234;
    double fc = 100e6, fs = 2.4e6;   // fc = radar carrier (for velocity)
    double tune_hz = 0.0;            // tuner frequency; 0 = fc (use when a down-converter sits in front of the dongle)
    double gain_db = -1.0;   // < 0: automatic gain
};

inline bool rtl_command(Transport& t, std::uint8_t cmd, std::uint32_t v, std::string& err) {
    std::string m(5, '\0');
    m[0] = static_cast<char>(cmd);
    for (int i = 0; i < 4; ++i) m[1 + i] = static_cast<char>((v >> (24 - 8 * i)) & 0xFF);
    return t.write(m, err);
}

inline StreamSpec rtl_stream_spec(const RtlSpec& r) {
    StreamSpec s;
    s.kind = StreamKind::TcpConnect;
    s.host = r.host; s.port = r.port; s.format = "cu8"; s.fs = r.fs; s.fc = r.fc;
    s.name = "RTL-SDR";
    s.block_samples = 1u << 18;
    s.on_open = [r](Transport& t, std::string& err) {
        unsigned char hdr[12];
        std::size_t got = 0;
        const auto t0 = std::chrono::steady_clock::now();
        while (got < sizeof hdr) {
            if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() > 4000) { err = "no rtl_tcp header received: is this an rtl_tcp server?"; return false; }
            const long k = t.read(hdr + got, sizeof hdr - got, 500, err);
            if (k < 0) return false;
            got += static_cast<std::size_t>(k);
        }
        if (std::string(reinterpret_cast<char*>(hdr), 4) != "RTL0") { err = "the server did not identify itself as rtl_tcp"; return false; }
        if (!rtl_command(t, 0x02, static_cast<std::uint32_t>(r.fs), err)) return false;            // sample rate
        const double tune = r.tune_hz > 0.0 ? r.tune_hz : r.fc;
        if (tune > 2.2e9) { err = "an RTL-SDR tunes up to about 1.7 GHz: set the tuner frequency (after a down-converter) instead of the radar carrier"; return false; }
        if (!rtl_command(t, 0x01, static_cast<std::uint32_t>(tune), err)) return false;            // centre frequency
        if (r.gain_db >= 0.0) {
            if (!rtl_command(t, 0x03, 1, err) || !rtl_command(t, 0x04, static_cast<std::uint32_t>(r.gain_db * 10.0), err)) return false;   // manual gain, tenths of dB
        } else if (!rtl_command(t, 0x03, 0, err)) return false;
        return true;
    };
    return s;
}

}  // namespace sigan::live
