#pragma once
// Minimal SCPI client: text commands, IEEE 488.2 definite-length binary blocks, optional transcript log
// (every command and the start of every reply), so a first contact with a real instrument can be diagnosed.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include "sigan/live/transport.hpp"

namespace sigan::live {

class ScpiClient {
public:
    explicit ScpiClient(std::unique_ptr<Transport> t, const std::string& log_path = "") : t_(std::move(t)) {
        if (!log_path.empty()) log_.open(log_path, std::ios::app);
    }
    void log(const std::string& s) { if (log_) { log_ << s << "\n"; log_.flush(); } }

    bool send(const std::string& cmd, std::string& err) {
        log("> " + cmd);
        return t_->write(cmd + "\n", err);
    }
    bool query(const std::string& cmd, std::string& out, int timeout_ms, std::string& err) {
        if (!send(cmd, err)) return false;
        if (!read_line(out, timeout_ms, err)) return false;
        log("< " + out.substr(0, 120));
        return true;
    }
    bool query_block(const std::string& cmd, std::vector<std::uint8_t>& data, int timeout_ms, std::string& err) {
        if (!send(cmd, err)) return false;
        if (!read_block(data, timeout_ms, err)) return false;
        log("< [block " + std::to_string(data.size()) + " bytes]");
        return true;
    }
    void close() { t_->close(); }

private:
    bool fill(int timeout_ms, std::string& err) {
        char b[65536];
        const long k = t_->read(b, sizeof b, timeout_ms, err);
        if (k > 0) { buf_.append(b, static_cast<std::size_t>(k)); return true; }
        if (k == 0) err = "timeout waiting for the instrument (no reply within " + std::to_string(timeout_ms) + " ms)";
        return false;
    }
    bool need(std::size_t n, int timeout_ms, std::string& err) {
        const auto t0 = std::chrono::steady_clock::now();
        while (buf_.size() < n) {
            const int left = timeout_ms - static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
            if (left <= 0) { err = "timeout while reading data from the instrument"; return false; }
            if (!fill(left, err)) return false;
        }
        return true;
    }
    bool read_line(std::string& out, int timeout_ms, std::string& err) {
        const auto t0 = std::chrono::steady_clock::now();
        for (;;) {
            const std::size_t p = buf_.find('\n');
            if (p != std::string::npos) {
                out = buf_.substr(0, p);
                buf_.erase(0, p + 1);
                while (!out.empty() && (out.back() == '\r' || out.back() == ' ')) out.pop_back();
                return true;
            }
            const int left = timeout_ms - static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
            if (left <= 0) { err = "timeout waiting for the instrument's reply"; return false; }
            if (!fill(left, err)) return false;
        }
    }
    bool read_block(std::vector<std::uint8_t>& data, int timeout_ms, std::string& err) {
        // skip stray whitespace, then '#', digit n, n digits of length, then the data
        if (!need(2, timeout_ms, err)) return false;
        while (!buf_.empty() && (buf_[0] == '\n' || buf_[0] == '\r' || buf_[0] == ' ')) { buf_.erase(0, 1); if (!need(2, timeout_ms, err)) return false; }
        if (buf_[0] != '#') { err = "expected a binary block ('#') but got: " + buf_.substr(0, 60); buf_.clear(); return false; }
        const int nd = buf_[1] - '0';
        if (nd < 1 || nd > 9) { err = "unsupported block header (indefinite length '#0' is not supported)"; buf_.clear(); return false; }
        if (!need(2 + static_cast<std::size_t>(nd), timeout_ms, err)) return false;
        const std::size_t len = static_cast<std::size_t>(std::strtoull(buf_.substr(2, static_cast<std::size_t>(nd)).c_str(), nullptr, 10));
        if (len > (1ull << 31)) { err = "block length is implausible"; buf_.clear(); return false; }
        const std::size_t head = 2 + static_cast<std::size_t>(nd);
        if (!need(head + len, timeout_ms + static_cast<int>(len / 2000), err)) return false;   // allow time for big blocks
        data.assign(buf_.begin() + static_cast<std::ptrdiff_t>(head), buf_.begin() + static_cast<std::ptrdiff_t>(head + len));
        buf_.erase(0, head + len);
        std::string dummy;
        if (buf_.empty()) fill(30, dummy);   // trailing newline
        while (!buf_.empty() && (buf_[0] == '\n' || buf_[0] == '\r')) buf_.erase(0, 1);
        return true;
    }

    std::unique_ptr<Transport> t_;
    std::string buf_;
    std::ofstream log_;
};

}  // namespace sigan::live
