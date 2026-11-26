#pragma once
// Live sample sources. A Source delivers blocks of complex baseband samples.
//   triggered = true : every block is a complete acquisition that starts at the transmit instant (oscilloscope / analyser
//                      with a radar sync trigger, simulator). Range zero is the block start.
//   triggered = false: a free-running sample stream (SDR, pipe). Range zero is not known; see LiveConfig::ref_range_m.
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "radar/types.hpp"
#include "sigan/demo_gen.hpp"
#include "sigan/live/scpi.hpp"
#include "sigan/live/transport.hpp"
#include "sigan/loaders.hpp"

namespace sigan::live {

struct Block {
    radar::CBuffer iq;
    double fs = 0.0, fc = 0.0;
    bool triggered = false;
};

struct SourceInfo {
    std::string name, detail;
    double fs = 0.0, fc = 0.0;
    bool triggered = false;
};

class Source {
public:
    virtual ~Source() = default;
    virtual bool open(std::string& err) = 0;
    virtual void close() {}
    virtual SourceInfo info() const = 0;
    // true + non-empty block: data. false + empty err: timeout (nothing yet). false + err: fatal.
    virtual bool next(Block& b, int timeout_ms, std::string& err) = 0;
};

// ---------------------------------------------------------------- simulator
struct SimSpec {
    int scenario = 0;          // 0 = LFM, two moving targets; 1 = Barker-13, one target
    int interval_ms = 200;     // time between bursts
};

class SimSource : public Source {
public:
    explicit SimSource(const SimSpec& s) : spec_(s) {
        burst_ = s.scenario == 1 ? barker_one_target() : lfm_two_targets();
        t0_ = std::chrono::steady_clock::now();
    }
    bool open(std::string&) override { t0_ = std::chrono::steady_clock::now(); last_ = t0_ - std::chrono::milliseconds(spec_.interval_ms); return true; }
    SourceInfo info() const override {
        SourceInfo i;
        i.name = "Simulator";
        i.detail = std::string(spec_.scenario == 1 ? "Barker-13, one target" : "LFM, two moving targets") + ", burst every " + std::to_string(spec_.interval_ms) + " ms";
        i.fs = burst_.base.wf.fs; i.fc = burst_.base.ch.fc; i.triggered = true;
        return i;
    }
    bool next(Block& b, int timeout_ms, std::string&) override {
        using namespace std::chrono;
        const auto due = last_ + milliseconds(spec_.interval_ms);
        const auto now = steady_clock::now();
        if (now < due) {
            const auto wait = duration_cast<milliseconds>(due - now);
            if (wait.count() > timeout_ms) { std::this_thread::sleep_for(milliseconds(timeout_ms)); return false; }
            std::this_thread::sleep_for(wait);
        }
        last_ = steady_clock::now();
        const double t = std::fmod(duration<double>(last_ - t0_).count(), 300.0);   // scenario repeats every 5 minutes
        b.iq = make_burst(burst_, t, ++count_);
        b.fs = burst_.base.wf.fs; b.fc = burst_.base.ch.fc; b.triggered = true;
        return true;
    }
private:
    SimSpec spec_;
    BurstSpec burst_;
    std::chrono::steady_clock::time_point t0_, last_;
    std::uint64_t count_ = 0;
};

// ---------------------------------------------------------------- raw I/Q stream (TCP / pipe / file)
enum class StreamKind { TcpConnect, TcpListen, Path };

struct StreamSpec {
    StreamKind kind = StreamKind::TcpConnect;
    std::string host = "127.0.0.1", path;
    int port = 5555;
    std::string name;               // display name (empty = "I/Q stream")
    std::string format = "cf32";    // cf32, ci16, ci8, cu8
    double fs = 0.0, fc = 0.0;
    double scale = 1.0;             // stored = original * scale (ci16 from SDRs: leave 1, amplitude is then in counts)
    std::size_t block_samples = 1u << 16;
    std::function<bool(Transport&, std::string&)> on_open;   // device handshake after connecting (e.g. rtl_tcp)
};

class StreamSource : public Source {
public:
    explicit StreamSource(const StreamSpec& s) : spec_(s) {}
    bool open(std::string& err) override {
        if (!(spec_.fs > 0.0)) { err = "a stream has no header: the sample rate must be given"; return false; }
        if (!parse_rawfmt(spec_.format, fmt_) || is_real(fmt_)) { err = "stream format must be one of cf32, ci16, ci8, cu8 (complex)"; return false; }
        switch (spec_.kind) {
            case StreamKind::TcpConnect: t_ = tcp_connect(spec_.host, spec_.port, 5000, err); break;
            case StreamKind::TcpListen: t_ = tcp_accept_one(spec_.port, 30000, err); break;
            case StreamKind::Path: t_ = open_path(spec_.path, false, err); break;
        }
        if (!t_) return false;
        if (spec_.on_open && !spec_.on_open(*t_, err)) return false;
        return true;
    }
    void close() override { if (t_) t_->close(); }
    SourceInfo info() const override {
        SourceInfo i;
        i.name = spec_.name.empty() ? "I/Q stream" : spec_.name;
        i.detail = spec_.kind == StreamKind::Path ? spec_.path : (spec_.kind == StreamKind::TcpConnect ? spec_.host + ":" + std::to_string(spec_.port) : "listening on port " + std::to_string(spec_.port));
        i.detail += ", " + spec_.format;
        i.fs = spec_.fs; i.fc = spec_.fc; i.triggered = false;
        return i;
    }
    bool next(Block& b, int timeout_ms, std::string& err) override {
        const std::size_t bps = 2 * bytes_per_value(fmt_);
        const std::size_t want = spec_.block_samples * bps;
        const auto t0 = std::chrono::steady_clock::now();
        while (raw_.size() < want) {
            const int left = timeout_ms - static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
            if (left <= 0) return false;
            unsigned char tmp[1 << 16];
            const long k = t_->read(tmp, sizeof tmp, left, err);
            if (k < 0) return false;
            if (k == 0) continue;
            raw_.insert(raw_.end(), tmp, tmp + k);
        }
        const std::size_t n = spec_.block_samples;
        b.iq.resize(n);
        const double inv = spec_.scale > 0.0 ? 1.0 / spec_.scale : 1.0;
        const unsigned char* p = raw_.data();
        for (std::size_t j = 0; j < n; ++j) {
            double a = 0, q = 0;
            switch (fmt_) {
                case RawFmt::CF32: { float v[2]; std::memcpy(v, p + j * 8, 8); a = v[0]; q = v[1]; break; }
                case RawFmt::CI16: { std::int16_t v[2]; std::memcpy(v, p + j * 4, 4); a = v[0]; q = v[1]; break; }
                case RawFmt::CU8: a = static_cast<double>(p[j * 2]) - 127.5; q = static_cast<double>(p[j * 2 + 1]) - 127.5; break;
                case RawFmt::CI8: a = static_cast<std::int8_t>(p[j * 2]); q = static_cast<std::int8_t>(p[j * 2 + 1]); break;
                default: break;
            }
            b.iq[j] = radar::cf32{static_cast<float>(a * inv), static_cast<float>(q * inv)};
        }
        raw_.erase(raw_.begin(), raw_.begin() + static_cast<std::ptrdiff_t>(want));
        b.fs = spec_.fs; b.fc = spec_.fc; b.triggered = false;
        return true;
    }
private:
    StreamSpec spec_;
    RawFmt fmt_ = RawFmt::CF32;
    std::unique_ptr<Transport> t_;
    std::vector<unsigned char> raw_;
};

// ---------------------------------------------------------------- SCPI oscilloscope
enum class ScopeProfile { Keysight, RohdeSchwarz, Tektronix, Rigol };

struct ScopeSpec {
    std::string host = "192.168.0.10", usb_path;   // usb_path e.g. /dev/usbtmc0 (Linux usbtmc driver); empty = LAN
    int port = 5025;
    ScopeProfile profile = ScopeProfile::Keysight;
    int ch_i = 1, ch_q = 2;          // ch_q = 0: single real channel (IF / RF sampled), converted to I/Q
    double fc = 0.0;                 // RF carrier of the radar (the scope does not know it)
    double if_hz = 0.0;              // real-channel mode: IF frequency to shift to baseband
    long points = 0;                 // record length (0 = leave the instrument's setting)
    int timeout_ms = 20000;
    std::string log_path;            // SCPI transcript
};

class ScopeSource : public Source {
public:
    explicit ScopeSource(const ScopeSpec& s) : spec_(s) {}
    bool open(std::string& err) override {
        std::unique_ptr<Transport> t = spec_.usb_path.empty() ? tcp_connect(spec_.host, spec_.port, 5000, err) : open_path(spec_.usb_path, true, err);
        if (!t) return false;
        c_ = std::make_unique<ScpiClient>(std::move(t), spec_.log_path);
        std::string id;
        if (!c_->query("*IDN?", id, 5000, err)) { err = "the instrument did not answer *IDN?: " + err; return false; }
        idn_ = id;
        switch (spec_.profile) {
            case ScopeProfile::Keysight:
                if (!c_->send(":WAVeform:FORMat WORD", err) || !c_->send(":WAVeform:BYTeorder LSBFirst", err) || !c_->send(":WAVeform:POINts:MODE RAW", err)) return false;
                if (spec_.points > 0 && !c_->send(":WAVeform:POINts " + std::to_string(spec_.points), err)) return false;
                break;
            case ScopeProfile::RohdeSchwarz:
                if (!c_->send("FORMat:DATA REAL,32", err) || !c_->send("FORMat:BORDer LSBFirst", err)) return false;
                if (spec_.points > 0 && !c_->send("ACQuire:POINts:VALue " + std::to_string(spec_.points), err)) return false;
                break;
            case ScopeProfile::Tektronix:
                if (!c_->send("HEADer OFF", err) || !c_->send("DATa:ENCdg SRIbinary", err) || !c_->send("WFMOutpre:BYT_Or LSB", err) ||
                    !c_->send("DATa:WIDth 2", err))
                    return false;
                break;
            case ScopeProfile::Rigol:
                if (!c_->send(":WAVeform:MODE RAW", err) || !c_->send(":WAVeform:FORMat WORD", err)) return false;
                if (spec_.points > 0 && !c_->send(":WAVeform:POINts " + std::to_string(spec_.points), err)) return false;
                break;
        }
        return true;
    }
    void close() override { if (c_) c_->close(); }
    SourceInfo info() const override {
        SourceInfo i;
        i.name = spec_.profile == ScopeProfile::Keysight ? "Keysight scope" : spec_.profile == ScopeProfile::RohdeSchwarz ? "R&S scope" : spec_.profile == ScopeProfile::Tektronix ? "Tektronix scope" : "Rigol scope";
        i.detail = idn_.empty() ? (spec_.usb_path.empty() ? spec_.host : spec_.usb_path) : idn_;
        i.fc = spec_.fc; i.triggered = true;
        i.fs = last_fs_;
        return i;
    }
    bool next(Block& b, int, std::string& err) override {
        std::vector<float> ch[2];
        const int chans[2] = {spec_.ch_i, spec_.ch_q};
        const int nch = spec_.ch_q > 0 ? 2 : 1;
        double fs = 0.0;
        if (spec_.profile == ScopeProfile::Tektronix) {
            if (!c_->send("ACQuire:STOPAfter SEQuence", err) || !c_->send("ACQuire:STATE RUN", err)) return false;
            std::string r;
            if (!c_->query("*OPC?", r, spec_.timeout_ms, err)) return false;
            if (!c_->query("HORizontal:RECOrdlength?", r, spec_.timeout_ms, err)) return false;
            const long rl = std::strtol(r.c_str(), nullptr, 10);
            for (int k = 0; k < nch; ++k) {
                if (!c_->send("DATa:SOUrce CH" + std::to_string(chans[k]), err) || !c_->send("DATa:STARt 1", err)) return false;
                const long stop = spec_.points > 0 ? spec_.points : (rl > 0 ? rl : 1000000);
                if (!c_->send("DATa:STOP " + std::to_string(stop), err)) return false;
                double xinc = 0, ymult = 0, yoff = 0, yzero = 0;
                auto num = [&](const char* q, double& v) { std::string a; if (!c_->query(q, a, spec_.timeout_ms, err)) return false; v = std::strtod(a.c_str(), nullptr); return true; };
                if (!num("WFMOutpre:XINcr?", xinc) || !num("WFMOutpre:YMUlt?", ymult) || !num("WFMOutpre:YOFf?", yoff) || !num("WFMOutpre:YZEro?", yzero)) return false;
                if (!(xinc > 0.0) || !(ymult != 0.0)) { err = "unexpected waveform scaling from the Tektronix scope (XINcr " + std::to_string(xinc) + ", YMUlt " + std::to_string(ymult) + ")"; return false; }
                fs = 1.0 / xinc;
                std::vector<std::uint8_t> raw;
                if (!c_->query_block("CURVe?", raw, spec_.timeout_ms, err)) return false;
                ch[k].resize(raw.size() / 2);
                for (std::size_t i = 0; i < ch[k].size(); ++i) { std::int16_t x; std::memcpy(&x, &raw[2 * i], 2); ch[k][i] = static_cast<float>((static_cast<double>(x) - yoff) * ymult + yzero); }
            }
        } else if (spec_.profile == ScopeProfile::Rigol) {
            std::string r;
            if (!c_->send(":SINGle", err)) return false;
            bool stopped = false;
            const auto t0 = std::chrono::steady_clock::now();
            while (!stopped && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() < spec_.timeout_ms) {
                if (!c_->query(":TRIGger:STATus?", r, spec_.timeout_ms, err)) return false;
                stopped = r.rfind("STOP", 0) == 0;
                if (!stopped) std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
            if (!stopped) { err = "the Rigol scope did not finish the single acquisition (no trigger?)"; return false; }
            for (int k = 0; k < nch; ++k) {
                if (!c_->send(":WAVeform:SOURce CHANnel" + std::to_string(chans[k]), err)) return false;
                std::string pre;
                if (!c_->query(":WAVeform:PREamble?", pre, spec_.timeout_ms, err)) return false;
                double v[10] = {0};
                int n = 0;
                const char* p = pre.c_str();
                while (n < 10 && *p) { char* e = nullptr; v[n++] = std::strtod(p, &e); if (e == p) break; p = e; while (*p == ',' || *p == ' ') ++p; }
                if (n < 10 || !(v[4] > 0.0)) { err = "unexpected :WAVeform:PREamble? reply: " + pre; return false; }
                fs = 1.0 / v[4];
                std::vector<std::uint8_t> raw;
                if (!c_->query_block(":WAVeform:DATA?", raw, spec_.timeout_ms, err)) return false;
                const bool word = (static_cast<int>(v[0]) == 1);
                const std::size_t cnt = word ? raw.size() / 2 : raw.size();
                ch[k].resize(cnt);
                for (std::size_t i = 0; i < cnt; ++i) {
                    double rv;
                    if (word) { std::uint16_t x; std::memcpy(&x, &raw[2 * i], 2); rv = x; } else rv = static_cast<double>(raw[i]);
                    ch[k][i] = static_cast<float>((rv - v[8] - v[9]) * v[7]);   // Rigol: (value - YORigin - YREFerence) * YINCrement
                }
            }
        } else if (spec_.profile == ScopeProfile::Keysight) {
            std::string cmd = ":DIGitize CHANnel" + std::to_string(chans[0]);
            if (nch == 2) cmd += ",CHANnel" + std::to_string(chans[1]);
            if (!c_->send(cmd, err)) return false;
            std::string r;
            if (!c_->query("*OPC?", r, spec_.timeout_ms, err)) return false;
            for (int k = 0; k < nch; ++k) {
                if (!c_->send(":WAVeform:SOURce CHANnel" + std::to_string(chans[k]), err)) return false;
                std::string pre;
                if (!c_->query(":WAVeform:PREamble?", pre, spec_.timeout_ms, err)) return false;
                double v[10] = {0};
                int n = 0;
                const char* s = pre.c_str();
                while (n < 10 && *s) { char* e = nullptr; v[n++] = std::strtod(s, &e); if (e == s) break; s = e; while (*s == ',' || *s == ' ') ++s; }
                if (n < 10 || !(v[4] > 0.0)) { err = "unexpected :WAVeform:PREamble? reply: " + pre; return false; }
                fs = 1.0 / v[4];
                std::vector<std::uint8_t> raw;
                if (!c_->query_block(":WAVeform:DATA?", raw, spec_.timeout_ms, err)) return false;
                const bool word = (static_cast<int>(v[0]) == 1);
                const std::size_t cnt = word ? raw.size() / 2 : raw.size();
                ch[k].resize(cnt);
                for (std::size_t i = 0; i < cnt; ++i) {
                    double raw_v;
                    if (word) { std::int16_t x; std::memcpy(&x, &raw[2 * i], 2); raw_v = x; }
                    else raw_v = static_cast<double>(raw[i]);
                    ch[k][i] = static_cast<float>((raw_v - v[9]) * v[7] + v[8]);
                }
            }
        } else {
            if (!c_->send("SINGle", err)) return false;
            std::string r;
            if (!c_->query("*OPC?", r, spec_.timeout_ms, err)) return false;
            if (!c_->query("ACQuire:SRATe?", r, spec_.timeout_ms, err)) return false;
            fs = std::strtod(r.c_str(), nullptr);
            if (!(fs > 0.0)) { err = "unexpected ACQuire:SRATe? reply: " + r; return false; }
            for (int k = 0; k < nch; ++k) {
                std::vector<std::uint8_t> raw;
                if (!c_->query_block("CHANnel" + std::to_string(chans[k]) + ":WAVeform1:DATA?", raw, spec_.timeout_ms, err)) return false;
                ch[k].resize(raw.size() / 4);
                std::memcpy(ch[k].data(), raw.data(), ch[k].size() * 4);
            }
        }
        last_fs_ = fs;
        if (nch == 2) {
            const std::size_t n = std::min(ch[0].size(), ch[1].size());
            if (n < 16) { err = "the scope returned fewer than 16 samples"; return false; }
            b.iq.resize(n);
            for (std::size_t i = 0; i < n; ++i) b.iq[i] = radar::cf32{ch[0][i], ch[1][i]};
        } else {
            if (ch[0].size() < 16) { err = "the scope returned fewer than 16 samples"; return false; }
            b.iq = analytic_signal(ch[0]);
            if (spec_.if_hz != 0.0)
                for (std::size_t i = 0; i < b.iq.size(); ++i) {
                    const double ph = -2.0 * 3.14159265358979323846 * spec_.if_hz * static_cast<double>(i) / fs;
                    b.iq[i] *= radar::cf32{static_cast<float>(std::cos(ph)), static_cast<float>(std::sin(ph))};
                }
        }
        b.fs = fs; b.fc = spec_.fc; b.triggered = true;
        return true;
    }
private:
    ScopeSpec spec_;
    std::unique_ptr<ScpiClient> c_;
    std::string idn_;
    double last_fs_ = 0.0;
};

}  // namespace sigan::live
