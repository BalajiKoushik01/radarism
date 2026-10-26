#include <gtest/gtest.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include "sigan/demo_gen.hpp"
#include "sigan/live/engine.hpp"
#include "sigan/live/mock_scope.hpp"
#include "sigan/live/source_spec.hpp"

using namespace sigan;
using namespace sigan::live;

namespace {
bool wait_frame(LiveEngine& e, std::shared_ptr<const LiveFrame>& f, std::uint64_t& last, int ms, std::uint64_t min_no = 1) {
    const auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() < ms) {
        if (e.poll(f, last) && f->no >= min_no) return true;
        if (e.status().state == LiveStatus::Failed) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}
bool has_peak(const LiveFrame& f, double r, double tol) {
    for (const auto& p : f.res.peaks) if (p.above_threshold && !p.sidelobe && std::fabs(p.range_m - r) < tol) return true;
    return false;
}
}  // namespace

TEST(Live, TrackerConfirmsAndCoasts) {
    Tracker t;
    for (int k = 0; k < 8; ++k) t.update(0.1 * k, {{1000.0 + 2.0 * k, 20.0, 20.0, true}, {5000.0, -5.0, 15.0, true}});
    int conf = 0;
    for (const auto& tr : t.tracks()) if (tr.confirmed) ++conf;
    EXPECT_EQ(conf, 2);
    for (int k = 8; k < 20; ++k) t.update(0.1 * k, {});
    EXPECT_TRUE(t.tracks().empty());   // deleted after misses
}

TEST(Live, SimulatorEngineFindsAndTracksTargets) {
    SourceSpec ss;
    ss.sim.scenario = 0;
    ss.sim.interval_ms = 100;
    LiveConfig cfg;
    cfg.min_update_ms = 100;
    LiveEngine e;
    e.start(make_source(ss), cfg);
    std::shared_ptr<const LiveFrame> f;
    std::uint64_t last = 0;
    ASSERT_TRUE(wait_frame(e, f, last, 20000, 5));
    EXPECT_TRUE(has_peak(*f, 10000.0, 60.0) || has_peak(*f, 9990.0, 60.0));
    int conf = 0;
    for (const auto& t : f->tracks) if (t.confirmed) ++conf;
    EXPECT_EQ(conf, 2);
    EXPECT_TRUE(e.status().locked);
    e.stop();
}

static void scope_case(ScopeProfile prof, int ch_q) {
    MockScope m(0, 16);
    int port = 0;
    std::string err;
    ASSERT_TRUE(m.start(0, port, err)) << err;
    SourceSpec ss;
    ss.kind = SourceSpec::Scope;
    ss.scope.host = "127.0.0.1";
    ss.scope.port = port;
    ss.scope.profile = prof;
    ss.scope.ch_i = 1;
    ss.scope.ch_q = ch_q;
    ss.scope.fc = 10e9;
    ss.scope.timeout_ms = 10000;
    LiveConfig cfg;
    cfg.min_update_ms = 50;
    LiveEngine e;
    e.start(make_source(ss), cfg);
    std::shared_ptr<const LiveFrame> f;
    std::uint64_t last = 0;
    ASSERT_TRUE(wait_frame(e, f, last, 30000)) << e.status().error;
    if (ch_q != 0) {
        EXPECT_TRUE(has_peak(*f, 10000.0, 80.0)) << "no peak near 10 km";
        EXPECT_TRUE(has_peak(*f, 14250.0, 80.0)) << "no peak near 14.25 km";
    }
    EXPECT_TRUE(e.status().triggered);
    e.stop();
}

TEST(Live, KeysightScopeOverLoopback) { scope_case(ScopeProfile::Keysight, 2); }
TEST(Live, RohdeSchwarzScopeOverLoopback) { scope_case(ScopeProfile::RohdeSchwarz, 2); }

TEST(Live, TcpIqStreamRelativeRange) {
    // a server that streams cf32 I/Q (LFM, two targets 4.25 km apart) as an SDR would
    const auto b = lfm_two_targets();
    radar::CBuffer data;
    for (int k = 0; k < 14; ++k) { auto x = make_burst(b, k * 64 * b.base.wf.pri, k + 1); data.insert(data.end(), x.begin(), x.end()); }
    int ls = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = 0;
    ASSERT_EQ(::bind(ls, reinterpret_cast<sockaddr*>(&a), sizeof a), 0);
    ::listen(ls, 1);
    socklen_t al = sizeof a;
    ::getsockname(ls, reinterpret_cast<sockaddr*>(&a), &al);
    const int port = ntohs(a.sin_port);
    std::atomic<bool> quit{false};
    std::thread srv([&] {
        int c = ::accept(ls, nullptr, nullptr);
        if (c < 0) return;
        const char* p = reinterpret_cast<const char*>(data.data());
        const std::size_t total = data.size() * sizeof(radar::cf32);
        std::size_t off = 0;
        while (!quit) {
            const std::size_t n = std::min<std::size_t>(1 << 16, total - off);
            ssize_t w = ::send(c, p + off, n, MSG_NOSIGNAL);
            if (w <= 0) break;
            off = (off + static_cast<std::size_t>(w)) % total;
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        ::close(c);
    });
    SourceSpec ss;
    ss.kind = SourceSpec::Stream;
    ss.stream.kind = StreamKind::TcpConnect;
    ss.stream.host = "127.0.0.1"; ss.stream.port = port; ss.stream.format = "cf32"; ss.stream.fs = 10e6; ss.stream.fc = 10e9;
    LiveConfig cfg;
    cfg.min_update_ms = 100;
    cfg.ref_range_m = 0.0;
    LiveEngine e;
    e.start(make_source(ss), cfg);
    std::shared_ptr<const LiveFrame> f;
    std::uint64_t last = 0;
    const bool ok = wait_frame(e, f, last, 30000, 2);
    EXPECT_TRUE(ok) << e.status().error;
    if (ok) {
        EXPECT_FALSE(e.status().triggered);
        bool strong = false, second = false;
        for (const auto& p : f->res.peaks) {
            if (!p.above_threshold || p.sidelobe) continue;
            if (std::fabs(p.range_m) < 60.0) strong = true;
            if (std::fabs(p.range_m - 4250.0) < 80.0 || std::fabs(p.range_m + 4250.0) < 80.0) second = true;
        }
        EXPECT_TRUE(strong);
        EXPECT_TRUE(second);
    }
    e.stop();
    quit = true;
    ::shutdown(ls, SHUT_RDWR);
    ::close(ls);
    srv.join();
}

TEST(Live, ConnectFailureReportsError) {
    SourceSpec ss;
    ss.kind = SourceSpec::Scope;
    ss.scope.host = "127.0.0.1"; ss.scope.port = 1;
    LiveEngine e;
    e.start(make_source(ss), LiveConfig{});
    for (int i = 0; i < 300 && e.status().state != LiveStatus::Failed; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    EXPECT_EQ(e.status().state, LiveStatus::Failed);
    EXPECT_FALSE(e.status().error.empty());
    e.stop();
}
