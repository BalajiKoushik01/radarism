// sigan_live_cli: headless live analysis. Prints one line per frame; useful for bring-up with real instruments.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include "sigan/live/devices.hpp"
#include "sigan/live/engine.hpp"
#include "sigan/live/source_spec.hpp"
#include "sigan/units.hpp"

using namespace sigan;
using namespace sigan::live;

static void usage() {
    std::puts(
        "sigan_live_cli  - live radar signal analysis\n"
        "Source (one of):\n"
        "  --sim [0|1]                      built-in simulator (0 = LFM 2 targets, 1 = Barker)\n"
        "  --scpi HOST[:PORT]               oscilloscope over LAN (default port 5025)\n"
        "  --auto HOST[:PORT]               identify the instrument (*IDN?) and pick the driver automatically\n"
        "  --scan [HOST,HOST,...]           find SCPI instruments (local subnet, or the given hosts) and exit\n"
        "  --rtl HOST[:PORT]                RTL-SDR via rtl_tcp (uses --fs --fc, --gain)\n"
        "  --usbtmc /dev/usbtmc0            oscilloscope over USB\n"
        "     --profile keysight|rs|tek|rigol   (default keysight)\n"
        "     --ch-i N --ch-q N             I and Q channels (--ch-q 0 = single real channel)\n"
        "     --if-hz F  --points N  --fc F\n"
        "  --tcp-connect HOST:PORT | --tcp-listen PORT | --file PATH   raw I/Q stream\n"
        "     --format cf32|ci16|ci8|cu8  --fs F (required)  --fc F\n"
        "Options: --pri V --tau V --bw V --window N --interval MS --frames N --seconds S --log FILE --ref-range M\n");
}

int main(int argc, char** argv) {
    SourceSpec ss;
    LiveConfig cfg;
    int frames = 0;
    double seconds = 0;
    bool auto_probe = false, use_rtl = false;
    RtlSpec rtl_spec;
    double rtl_gain = -1.0;
    auto val = [&](int& i) -> const char* { return i + 1 < argc ? argv[++i] : (usage(), std::exit(2), ""); };
    auto num = [&](int& i) { double v = 0; const char* s = val(i); if (!parse_value(s, v)) { std::fprintf(stderr, "bad value: %s\n", s); std::exit(2); } return v; };
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-h" || a == "--help") { usage(); return 0; }
        else if (a == "--sim") { ss.kind = SourceSpec::Sim; if (i + 1 < argc && argv[i + 1][0] != '-') ss.sim.scenario = std::atoi(argv[++i]); }
        else if (a == "--scpi") {
            ss.kind = SourceSpec::Scope; std::string h = val(i); auto p = h.find(':');
            if (p != std::string::npos) { ss.scope.port = std::atoi(h.c_str() + p + 1); h.resize(p); }
            ss.scope.host = h;
        }
        else if (a == "--usbtmc") { ss.kind = SourceSpec::Scope; ss.scope.usb_path = val(i); }
        else if (a == "--profile") {
            std::string p = val(i);
            ss.scope.profile = (p == "rs" || p == "rohde" || p == "r&s") ? ScopeProfile::RohdeSchwarz : (p == "tek" || p == "tektronix") ? ScopeProfile::Tektronix
                               : (p == "rigol") ? ScopeProfile::Rigol : ScopeProfile::Keysight;
        }
        else if (a == "--auto") {
            ss.kind = SourceSpec::Scope; std::string h = val(i); auto p = h.find(':');
            int port = 5025;
            if (p != std::string::npos) { port = std::atoi(h.c_str() + p + 1); h.resize(p); }
            ss.scope.host = h; ss.scope.port = port; auto_probe = true;
        }
        else if (a == "--scan") {
            std::vector<std::string> hosts;
            if (i + 1 < argc && argv[i + 1][0] != '-') { std::string l = argv[++i]; std::size_t s0 = 0; while (s0 <= l.size()) { auto e = l.find(',', s0); if (e == std::string::npos) e = l.size(); if (e > s0) hosts.push_back(l.substr(s0, e - s0)); s0 = e + 1; } }
            else hosts = local_subnet_hosts();
            std::fprintf(stderr, "scanning %zu hosts ...\n", hosts.size());
            const auto found = discover_hosts(hosts);
            for (const auto& f : found) std::printf("%s:%d  %s  [%s]%s\n", f.host.c_str(), f.port, f.idn.c_str(), f.cls.vendor.c_str(), f.cls.has_driver ? "" : (" - " + f.cls.advice).c_str());
            if (found.empty()) std::printf("no SCPI instruments found\n");
            return 0;
        }
        else if (a == "--rtl") {
            std::string h = val(i); RtlSpec r; auto p = h.find(':');
            if (p != std::string::npos) { r.port = std::atoi(h.c_str() + p + 1); h.resize(p); }
            r.host = h; rtl_spec = r; use_rtl = true;
        }
        else if (a == "--gain") rtl_gain = num(i);
        else if (a == "--ch-i") ss.scope.ch_i = std::atoi(val(i));
        else if (a == "--ch-q") ss.scope.ch_q = std::atoi(val(i));
        else if (a == "--if-hz") ss.scope.if_hz = num(i);
        else if (a == "--points") ss.scope.points = static_cast<long>(num(i));
        else if (a == "--fc") { double v = num(i); ss.scope.fc = v; ss.stream.fc = v; cfg.user.fc.set(v, Src::User); }
        else if (a == "--tcp-connect") {
            ss.kind = SourceSpec::Stream; ss.stream.kind = StreamKind::TcpConnect; std::string h = val(i); auto p = h.rfind(':');
            if (p == std::string::npos) { usage(); return 2; }
            ss.stream.port = std::atoi(h.c_str() + p + 1); h.resize(p); ss.stream.host = h;
        }
        else if (a == "--tcp-listen") { ss.kind = SourceSpec::Stream; ss.stream.kind = StreamKind::TcpListen; ss.stream.port = std::atoi(val(i)); }
        else if (a == "--file") { ss.kind = SourceSpec::Stream; ss.stream.kind = StreamKind::Path; ss.stream.path = val(i); }
        else if (a == "--format") ss.stream.format = val(i);
        else if (a == "--fs") { ss.stream.fs = num(i); }
        else if (a == "--pri") cfg.user.pri.set(num(i), Src::User);
        else if (a == "--tau") cfg.user.tau.set(num(i), Src::User);
        else if (a == "--bw") cfg.user.bandwidth.set(num(i), Src::User);
        else if (a == "--window") cfg.window_pulses = static_cast<std::size_t>(num(i));
        else if (a == "--interval") { ss.sim.interval_ms = std::atoi(val(i)); cfg.min_update_ms = ss.sim.interval_ms; }
        else if (a == "--frames") frames = std::atoi(val(i));
        else if (a == "--seconds") seconds = num(i);
        else if (a == "--log") ss.scope.log_path = val(i);
        else if (a == "--ref-range") cfg.ref_range_m = num(i);
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); usage(); return 2; }
    }
    if (use_rtl) {
        rtl_spec.fs = ss.stream.fs > 0 ? ss.stream.fs : 2.4e6; rtl_spec.fc = ss.stream.fc > 0 ? ss.stream.fc : (cfg.user.fc.known() ? cfg.user.fc.v : 100e6); rtl_spec.gain_db = rtl_gain;
        ss.kind = SourceSpec::Stream; ss.stream = rtl_stream_spec(rtl_spec);
    }
    if (auto_probe) {
        FoundDevice f;
        if (!probe_scpi(ss.scope.host, ss.scope.port, 3000, 3000, f)) { std::fprintf(stderr, "ERROR: no SCPI instrument answered at %s:%d\n", ss.scope.host.c_str(), ss.scope.port); return 1; }
        std::fprintf(stderr, "identified: %s  [%s]\n", f.idn.c_str(), f.cls.vendor.c_str());
        if (!f.cls.has_driver) { std::fprintf(stderr, "%s\n", f.cls.advice.c_str()); return 1; }
        ss.scope.profile = f.cls.driver == DriverId::RohdeScope ? ScopeProfile::RohdeSchwarz : f.cls.driver == DriverId::TekScope ? ScopeProfile::Tektronix
                           : f.cls.driver == DriverId::RigolScope ? ScopeProfile::Rigol : ScopeProfile::Keysight;
    }
    LiveEngine eng;
    eng.start(make_source(ss), cfg);
    std::uint64_t last = 0;
    int got = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (;;) {
        std::shared_ptr<const LiveFrame> f;
        if (eng.poll(f, last)) {
            ++got;
            std::printf("#%llu  %.0f ms  peaks:", static_cast<unsigned long long>(f->no), f->proc_ms);
            int n = 0;
            for (const auto& p : f->res.peaks) if (p.above_threshold && !p.sidelobe && n++ < 4) std::printf(" %.1fm/%.1fdB", p.range_m, p.snr_db);
            std::printf("  tracks:");
            for (const auto& t : f->tracks) if (t.confirmed) std::printf(" T%d[%.1fm %.2fm/s]", t.id, t.range_m, t.vel_mps);
            std::printf("\n");
            std::fflush(stdout);
            if (frames > 0 && got >= frames) break;
        }
        const auto st = eng.status();
        if (st.state == LiveStatus::Failed) { std::fprintf(stderr, "ERROR: %s\n", st.error.c_str()); eng.stop(); return 1; }
        if (seconds > 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > seconds) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const auto st = eng.status();
    std::fprintf(stderr, "frames %llu  dropped %llu  proc %.1f ms\n", (unsigned long long)st.frames, (unsigned long long)st.dropped, st.proc_ms);
    eng.stop();
    return got > 0 ? 0 : 1;
}
