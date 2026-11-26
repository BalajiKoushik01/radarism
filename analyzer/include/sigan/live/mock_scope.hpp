#pragma once
// Mock SCPI oscilloscope for tests and for trying the live mode without hardware.
// It answers the Keysight (:DIGitize / :WAVeform:*) and Rohde & Schwarz (SINGle / CHANnelN:WAVeform1:DATA?) command
// sets with simulated radar bursts (I on channel 1, Q on channel 2). It only proves that our client follows the
// command sequences we implemented; a real instrument can differ in details.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "sigan/demo_gen.hpp"
#include "sigan/live/transport.hpp"

namespace sigan::live {

class MockScope {
public:
    explicit MockScope(int scenario = 0, int pulses = 16, std::string idn = "SIGAN,MOCKSCOPE,0,1.0") : scenario_(scenario), pulses_(pulses), idn_(std::move(idn)) {}
    ~MockScope() { stop(); }

    // returns the TCP port (pass 0 for any free port); false on failure
    bool start(int port, int& bound, std::string& err) {
        ls_ = ::socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        ::setsockopt(ls_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(static_cast<uint16_t>(port));
        if (::bind(ls_, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0 || ::listen(ls_, 2) < 0) { err = std::strerror(errno); return false; }
        socklen_t l = sizeof a;
        ::getsockname(ls_, reinterpret_cast<sockaddr*>(&a), &l);
        bound = ntohs(a.sin_port);
        run_ = true;
        th_ = std::thread([this] { loop(); });
        return true;
    }
    void stop() {
        run_ = false;
        if (ls_ >= 0) { ::shutdown(ls_, SHUT_RDWR); ::close(ls_); ls_ = -1; }
        if (th_.joinable()) th_.join();
    }
    int digitizes() const { return digitizes_; }

private:
    void loop() {
        while (run_) {
            pollfd p{ls_, POLLIN, 0};
            if (::poll(&p, 1, 100) != 1) continue;
            const int fd = ::accept(ls_, nullptr, nullptr);
            if (fd < 0) continue;
            serve(fd);
            ::close(fd);
        }
    }
    static std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
    static void send_all(int fd, const std::string& s) { std::size_t o = 0; while (o < s.size()) { const ssize_t k = ::send(fd, s.data() + o, s.size() - o, MSG_NOSIGNAL); if (k <= 0) return; o += static_cast<std::size_t>(k); } }
    static std::string block(const void* d, std::size_t n) {
        const std::string len = std::to_string(n);
        std::string o = "#" + std::to_string(len.size()) + len;
        o.append(static_cast<const char*>(d), n);
        o += "\n";
        return o;
    }
    void acquire() {
        BurstSpec b = scenario_ == 1 ? barker_one_target() : lfm_two_targets();
        b.pulses = pulses_;
        fs_ = b.base.wf.fs;
        const radar::CBuffer x = make_burst(b, 0.05 * static_cast<double>(digitizes_), static_cast<std::uint64_t>(digitizes_) + 1);
        if (scale_ == 0.0) {
            float pk = 0;
            for (const auto& v : x) pk = std::max({pk, std::fabs(v.real()), std::fabs(v.imag())});
            scale_ = 0.3 / std::max(pk, 1e-30f);   // peak about 0.3 V
        }
        i_.resize(x.size()); q_.resize(x.size());
        for (std::size_t k = 0; k < x.size(); ++k) { i_[k] = static_cast<float>(x[k].real() * scale_); q_[k] = static_cast<float>(x[k].imag() * scale_); }
        ++digitizes_;
    }
    void serve(int fd) {
        std::string buf;
        int src = 1;
        bool rigol = false;
        const double yinc = 1.0e-5;   // volts per count
        while (run_) {
            pollfd p{fd, POLLIN, 0};
            if (::poll(&p, 1, 100) != 1) continue;
            char tmp[1024];
            const ssize_t k = ::recv(fd, tmp, sizeof tmp, 0);
            if (k <= 0) return;
            buf.append(tmp, static_cast<std::size_t>(k));
            std::size_t nl;
            while ((nl = buf.find('\n')) != std::string::npos) {
                const std::string cmd = lower(buf.substr(0, nl));
                buf.erase(0, nl + 1);
                const std::vector<float>& d = (src == 2) ? q_ : i_;
                if (cmd == "*idn?") send_all(fd, idn_ + "\n");
                else if (cmd == "*opc?") send_all(fd, "1\n");
                else if (cmd.rfind(":digitize", 0) == 0 || cmd == "single" || cmd == "acquire:state run") acquire();
                else if (cmd == ":single") { rigol = true; acquire(); }
                else if (cmd == ":trigger:status?") send_all(fd, "STOP\n");
                else if (cmd.rfind("data:source ch", 0) == 0) src = cmd.back() == '2' ? 2 : 1;
                else if (cmd == "horizontal:recordlength?") send_all(fd, std::to_string(d.size()) + "\n");
                else if (cmd == "wfmoutpre:xincr?") { char b[64]; std::snprintf(b, sizeof b, "%.12g\n", 1.0 / fs_); send_all(fd, b); }
                else if (cmd == "wfmoutpre:ymult?") { char b[64]; std::snprintf(b, sizeof b, "%.12g\n", yinc); send_all(fd, b); }
                else if (cmd == "wfmoutpre:yoff?" || cmd == "wfmoutpre:yzero?") send_all(fd, "0\n");
                else if (cmd == "curve?") {
                    std::vector<std::int16_t> w(d.size());
                    for (std::size_t j = 0; j < d.size(); ++j) w[j] = static_cast<std::int16_t>(std::lround(std::clamp(d[j] / yinc, -32767.0, 32767.0)));
                    send_all(fd, block(w.data(), w.size() * 2));
                }
                else if (cmd.rfind(":waveform:source", 0) == 0 || cmd.rfind(":waveform:sour", 0) == 0) src = cmd.back() == '2' ? 2 : 1;
                else if (cmd == ":waveform:preamble?") {
                    char b[200];
                    std::snprintf(b, sizeof b, "1,0,%zu,1,%.12g,0,0,%.12g,0,%d\n", d.size(), 1.0 / fs_, yinc, rigol ? 32768 : 0);
                    send_all(fd, b);
                } else if (cmd == ":waveform:data?") {
                    std::vector<std::int16_t> w(d.size());
                    for (std::size_t j = 0; j < d.size(); ++j) w[j] = static_cast<std::int16_t>(std::lround(std::clamp(d[j] / yinc, -32767.0, 32767.0)) + (rigol ? 32768 : 0));   // Rigol: unsigned counts
                    send_all(fd, block(w.data(), w.size() * 2));
                } else if (cmd == "acquire:srate?" || cmd == ":acquire:srate?") {
                    char b[64]; std::snprintf(b, sizeof b, "%.12g\n", fs_); send_all(fd, b);
                } else if (cmd == "channel1:waveform1:data?" || cmd == "channel2:waveform1:data?") {
                    const std::vector<float>& dd = (cmd[7] == '2') ? q_ : i_;
                    send_all(fd, block(dd.data(), dd.size() * 4));
                } else if (cmd == ":system:error?" || cmd == "system:error?") send_all(fd, "0,\"No error\"\n");
                // everything else (format / mode / points settings) is accepted silently
            }
        }
    }

    int scenario_, pulses_;
    std::string idn_;
    int ls_ = -1;
    std::atomic<bool> run_{false};
    std::thread th_;
    int digitizes_ = 0;
    double fs_ = 10e6, scale_ = 0.0;
    std::vector<float> i_, q_;
};

}  // namespace sigan::live
