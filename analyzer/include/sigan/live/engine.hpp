#pragma once
// SigAn live engine: one acquisition thread (source -> latest burst / ring buffer) and one analysis thread that
// repeatedly runs the same processing chain as the offline analyser on the newest window and publishes frames.
// Slow analysis never stalls acquisition: triggered sources keep only the newest burst (older ones are counted as
// dropped), streams keep a ring buffer.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "sigan/capture.hpp"
#include "sigan/estimate.hpp"
#include "sigan/live/source.hpp"
#include "sigan/live/tracker.hpp"
#include "sigan/process.hpp"

namespace sigan::live {

struct LiveConfig {
    std::size_t window_pulses = 64;      // pulses per analysis window (streams) / max pulses used per burst
    int min_update_ms = 100;             // minimum time between frames
    std::size_t ring_samples = 1u << 23; // stream ring buffer (8M samples = 64 MB)
    std::size_t lock_samples = 1u << 20; // stream: samples used to estimate PRI / waveform the first time
    double ref_range_m = 0.0;            // stream: range at which the strongest return is pinned (no trigger = no absolute range)
    Meta user;                           // values entered by the user (override file / estimates)
    ProcOptions opt;
    TrackerParams track;
};

struct LiveFrame {
    std::shared_ptr<Capture> cap;
    Estimate est;
    ProcResult res;
    std::vector<Track> tracks;
    std::uint64_t no = 0;
    double t_s = 0.0, proc_ms = 0.0;
};

struct LiveStatus {
    enum State { Idle, Starting, Running, Failed } state = Idle;
    std::string error, source_name, source_detail, note;
    bool locked = false, triggered = false;
    double fps = 0.0, proc_ms = 0.0, load = 0.0, fs = 0.0;
    std::uint64_t frames = 0, dropped = 0, blocks = 0, samples = 0;
};

class LiveEngine {
public:
    ~LiveEngine() { stop(); }

    void start(std::unique_ptr<Source> src, const LiveConfig& cfg) {
        stop();
        src_ = std::move(src);
        cfg_ = cfg;
        stop_ = false;
        {
            std::lock_guard<std::mutex> lk(m_);
            state_ = LiveStatus::Starting; error_.clear(); note_.clear(); latest_.reset(); frame_no_ = 0; frames_ = 0; dropped_ = 0; blocks_ = 0;
            samples_total_ = 0; head_abs_ = 0; pending_valid_ = false; fps_ = 0; proc_ms_ = 0; load_ = 0;
            ring_.assign(std::max<std::size_t>(cfg.ring_samples, 1024), radar::cf32{0, 0});
        }
        locked_ = false; shift_ = 0; relock_ = false; bad_frames_ = 0;
        tracker_.set_params(cfg.track);
        tracker_.reset();
        t_begin_ = std::chrono::steady_clock::now();
        acq_ = std::thread([this] { acq_loop(); });
        ana_ = std::thread([this] { ana_loop(); });
    }
    void stop() {
        stop_ = true;
        cv_.notify_all();
        if (acq_.joinable()) acq_.join();
        if (ana_.joinable()) ana_.join();
        if (src_) { src_->close(); src_.reset(); }
        std::lock_guard<std::mutex> lk(m_);
        if (state_ != LiveStatus::Failed) state_ = LiveStatus::Idle;
    }
    // new user values / options (also forces re-estimation of PRI, pulse width, waveform)
    void set_config(const LiveConfig& cfg) {
        std::lock_guard<std::mutex> lk(m_);
        cfg_ = cfg;
        relock_ = true;
        tracker_.set_params(cfg.track);
    }
    void relock() { relock_ = true; }
    void reset_tracks() { reset_tracks_ = true; }

    bool poll(std::shared_ptr<const LiveFrame>& out, std::uint64_t& last_no) {
        std::lock_guard<std::mutex> lk(m_);
        if (!latest_ || latest_->no == last_no) return false;
        out = latest_;
        last_no = latest_->no;
        return true;
    }
    LiveStatus status() const {
        std::lock_guard<std::mutex> lk(m_);
        LiveStatus s;
        s.state = state_; s.error = error_; s.note = note_;
        s.source_name = info_.name; s.source_detail = info_.detail; s.triggered = info_.triggered; s.fs = fs_;
        s.locked = locked_;
        s.fps = fps_; s.proc_ms = proc_ms_; s.load = load_;
        s.frames = frames_; s.dropped = dropped_; s.blocks = blocks_; s.samples = samples_total_;
        return s;
    }

private:
    static Meta overlay_meta(Meta m, const Meta& u) {
        auto ov = [](auto& d, const auto& s) { if (s.known()) d = s; };
        ov(m.fs, u.fs); ov(m.fc, u.fc); ov(m.pri, u.pri); ov(m.tau, u.tau); ov(m.bandwidth, u.bandwidth);
        ov(m.chirp_rate, u.chirp_rate); ov(m.center_offset, u.center_offset); ov(m.waveform, u.waveform);
        ov(m.code_length, u.code_length); ov(m.t0_samples, u.t0_samples);
        return m;
    }
    void fail(const std::string& e) {
        std::lock_guard<std::mutex> lk(m_);
        state_ = LiveStatus::Failed;
        error_ = e;
        stop_ = true;
        cv_.notify_all();
    }

    void acq_loop() {
        std::string err;
        if (!src_->open(err)) { fail(err); return; }
        {
            std::lock_guard<std::mutex> lk(m_);
            info_ = src_->info();
            state_ = LiveStatus::Running;
        }
        while (!stop_) {
            Block b;
            std::string e;
            if (!src_->next(b, 200, e)) {
                if (!e.empty()) { fail(e); return; }
                continue;
            }
            std::lock_guard<std::mutex> lk(m_);
            ++blocks_;
            fs_ = b.fs; fc_ = b.fc; triggered_ = b.triggered;
            samples_total_ += b.iq.size();
            if (b.triggered) {
                if (pending_valid_) ++dropped_;
                pending_ = std::move(b);
                pending_valid_ = true;
            } else {
                const std::size_t cap = ring_.size();
                std::size_t n = b.iq.size();
                const radar::cf32* p = b.iq.data();
                if (n > cap) { p += n - cap; head_abs_ += n - cap; n = cap; }
                std::size_t w = static_cast<std::size_t>(head_abs_ % cap);
                const std::size_t first = std::min(n, cap - w);
                std::copy(p, p + first, ring_.begin() + static_cast<std::ptrdiff_t>(w));
                std::copy(p + first, p + n, ring_.begin());
                head_abs_ += n;
            }
            cv_.notify_one();
        }
    }

    std::size_t stream_needed(double fs, const Meta& locked_meta, std::size_t window_pulses, std::size_t lock_samples) const {
        if (locked_ && locked_meta.pri.known()) {
            const double P = locked_meta.pri.v * fs;
            return static_cast<std::size_t>(std::ceil(static_cast<double>(window_pulses) * P + P + 8.0));
        }
        return lock_samples;
    }

    void copy_window(std::uint64_t abs_start, std::size_t n, radar::CBuffer& out) const {   // m_ held
        out.resize(n);
        const std::size_t cap = ring_.size();
        for (std::size_t i = 0; i < n; ++i) out[i] = ring_[static_cast<std::size_t>((abs_start + i) % cap)];
    }

    void ana_loop() {
        using clk = std::chrono::steady_clock;
        auto last_frame = clk::now();
        while (!stop_) {
            const auto t_start = clk::now();
            radar::CBuffer rx;
            double fs = 0, fc = 0;
            bool trig = false;
            std::uint64_t s_abs = 0;
            LiveConfig cfg;
            std::size_t win_pulses = 64;
            {
                std::unique_lock<std::mutex> lk(m_);
                cfg = cfg_;
                cv_.wait_for(lk, std::chrono::milliseconds(50), [&] {
                    return stop_ || (state_ == LiveStatus::Running && (triggered_ ? pending_valid_ : head_abs_ >= stream_needed(fs_, locked_meta_, cfg_.window_pulses, cfg_.lock_samples)));
                });
                if (stop_) break;
                if (state_ != LiveStatus::Running) continue;
                if (relock_) { locked_ = false; relock_ = false; bad_frames_ = 0; }
                if (reset_tracks_) { tracker_.reset(); reset_tracks_ = false; }
                cfg = cfg_;
                win_pulses = cfg.window_pulses;
                fs = fs_; fc = fc_; trig = triggered_;
                if (trig) {
                    if (!pending_valid_) continue;
                    rx = std::move(pending_.iq);
                    pending_valid_ = false;
                } else {
                    const std::size_t need = stream_needed(fs, locked_meta_, win_pulses, cfg.lock_samples);
                    if (head_abs_ < need) continue;
                    const std::size_t W = locked_ ? need - static_cast<std::size_t>(std::ceil(locked_meta_.pri.v * fs)) - 8 : need;
                    s_abs = head_abs_ - W - (locked_ ? shift_ : 0);
                    if (head_abs_ < W + (locked_ ? shift_ : 0)) continue;
                    copy_window(s_abs, W, rx);
                }
            }
            if (!(fs > 0.0) || rx.size() < 64) continue;

            try {
                auto frame = std::make_shared<LiveFrame>();
                const auto p0 = clk::now();
                process(cfg, std::move(rx), fs, fc, trig, *frame);
                const auto p1 = clk::now();
                frame->proc_ms = std::chrono::duration<double, std::milli>(p1 - p0).count();
                frame->t_s = std::chrono::duration<double>(p1 - t_begin_).count();
                std::vector<Detection> dets;
                const ProcResult& r = frame->res;
                if (!r.rd_dets.empty()) {
                    // drop range sidelobes of strong targets (they would otherwise become ghost tracks)
                    const double bw = frame->cap->meta.bandwidth.known() && frame->cap->meta.bandwidth.v > 0 ? frame->cap->meta.bandwidth.v : fs_ / 2.0;
                    const double res_r = radar::kSpeedOfLight / (2.0 * bw);
                    double zone = 8.0 * res_r;
                    const auto& mm = frame->cap->meta;
                    if (mm.waveform.known() && mm.waveform.v != WfKind::LFM && mm.tau.known()) zone = std::max(zone, radar::kSpeedOfLight * mm.tau.v / 2.0);  // coded pulses: sidelobes span the whole pulse
                    std::vector<RdDet> sorted = r.rd_dets;
                    std::sort(sorted.begin(), sorted.end(), [](const RdDet& a, const RdDet& b) { return a.snr_db > b.snr_db; });
                    std::vector<RdDet> kept;
                    for (const auto& d : sorted) {
                        bool ghost = false;
                        for (const auto& k : kept) {
                            const double dr = std::fabs(k.range_m - d.range_m);
                            if (dr < 2.0 * res_r || (dr < zone && k.snr_db - d.snr_db >= 10.0)) { ghost = true; break; }   // main-lobe skirt / sidelobe
                        }
                        if (!ghost) kept.push_back(d);
                    }
                    for (const auto& d : kept) { if (dets.size() >= 16) break; dets.push_back({d.range_m, d.velocity_mps, d.snr_db, !std::isnan(d.velocity_mps)}); }
                } else {
                    for (const auto& p : r.peaks) if (p.above_threshold && !p.sidelobe && dets.size() < 8) dets.push_back({p.range_m, 0.0, p.snr_db, false});
                }
                tracker_.update(frame->t_s, dets);
                frame->tracks = tracker_.tracks();
                {
                    std::lock_guard<std::mutex> lk(m_);
                    frame->no = ++frame_no_;
                    latest_ = frame;
                    ++frames_;
                    const double dt = std::chrono::duration<double>(p1 - last_frame).count();
                    last_frame = p1;
                    const double inst = dt > 1e-4 ? 1.0 / dt : 0.0;
                    fps_ = fps_ == 0.0 ? inst : 0.8 * fps_ + 0.2 * inst;
                    proc_ms_ = proc_ms_ == 0.0 ? frame->proc_ms : 0.8 * proc_ms_ + 0.2 * frame->proc_ms;
                    load_ = proc_ms_ / std::max<double>(cfg.min_update_ms, 1.0);
                    note_ = frame->cap->notes.empty() ? std::string() : std::string();
                }
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lk(m_);
                note_ = e.what();
                ++bad_frames_;
            }
            std::this_thread::sleep_until(t_start + std::chrono::milliseconds(cfg.min_update_ms));
        }
    }

    void process(const LiveConfig& cfg, radar::CBuffer rx, double fs, double fc, bool trig, LiveFrame& f) {
        auto cap = std::make_shared<Capture>();
        cap->format = "live: " + info_.name;
        cap->path = info_.name;
        cap->rx = std::move(rx);
        Meta base;
        base.fs.set(fs, Src::File);
        if (fc > 0.0) base.fc.set(fc, Src::File);
        Meta m = overlay_meta(base, cfg.user);
        if (locked_) {
            auto fill = [](auto& d, const auto& s) { if (!d.known() && s.known()) d = s; };
            fill(m.pri, locked_meta_.pri); fill(m.tau, locked_meta_.tau); fill(m.bandwidth, locked_meta_.bandwidth);
            fill(m.chirp_rate, locked_meta_.chirp_rate); fill(m.center_offset, locked_meta_.center_offset);
            fill(m.waveform, locked_meta_.waveform); fill(m.code_length, locked_meta_.code_length);
        }
        cap->meta = m;
        Estimate est;
        if (!locked_) estimate_structure(*cap, est); else est = locked_est_;
        if (!cap->meta.t0_samples.known()) cap->meta.t0_samples.set(0.0, trig ? Src::Default : Src::Estimated);
        ProcOptions opt = cfg.opt;
        opt.max_pulses = cfg.window_pulses;
        ProcResult res = analyze(*cap, opt);

        if (!trig && !res.peaks.empty()) {
            // stream: a free-running capture is cut at an arbitrary point of the PRI. Re-cut it so the strongest return sits in the middle of the
            // segment (no target pair is split by the segment edge), then pin that return to ref_range_m.
            const double Ns = static_cast<double>(res.Ns);
            const double off = res.peaks[0].bin_refined - Ns / 2.0;
            if (std::fabs(off) > 0.1 * Ns) {
                const std::size_t drop = static_cast<std::size_t>(off > 0 ? off : off + Ns);
                if (drop + 4 * static_cast<std::size_t>(Ns) < cap->rx.size()) {
                    cap->rx.erase(cap->rx.begin(), cap->rx.begin() + static_cast<std::ptrdiff_t>(drop));
                    res = analyze(*cap, opt);
                }
            }
        }
        if (!trig && !res.peaks.empty()) {
            const double Ns = static_cast<double>(res.Ns);
            (void)Ns;
            const double binM = radar::kSpeedOfLight / (2.0 * fs);
            const double delta = res.peaks[0].bin_refined - cfg.ref_range_m / binM;
            // relative ranges are NOT wrapped: the strongest return sits at ref_range_m, returns before it (earlier in the PRI) are negative
            auto wrap_r = [&](double r) { return r - delta * binM; };
            auto wrap_b = [&](double b) { return b - delta; };
            for (auto& p : res.peaks) { p.range_m = wrap_r(p.range_m); p.bin_refined = wrap_b(p.bin_refined); }
            for (auto& p : res.cfar_dets) { p.range_m = wrap_r(p.range_m); p.bin_refined = wrap_b(p.bin_refined); }
            for (auto& d : res.rd_dets) d.range_m = wrap_r(d.range_m);
            res.t0 = delta;
            cap->meta.t0_samples.set(delta, Src::Estimated);
            cap->notes.push_back("Free-running stream: there is no trigger, so absolute range is unknown. Ranges are relative: the strongest return is shown at " +
                                 std::to_string(cfg.ref_range_m) + " m. Use a triggered source (oscilloscope with radar sync) for absolute range and tracking.");
        }
        if (!locked_ && cap->meta.waveform.known() && cap->meta.pri.known() && cap->meta.tau.known() && !res.peaks.empty()) {
            std::lock_guard<std::mutex> lk(m_);
            locked_ = true;
            locked_meta_ = cap->meta;
            locked_est_ = est;
            shift_ = 0;
            TrackerParams tp = cfg.track;
            if (cap->meta.bandwidth.known() && cap->meta.bandwidth.v > 0.0)
                tp.gate_range_m = std::max(tp.gate_range_m, 8.0 * radar::kSpeedOfLight / (2.0 * cap->meta.bandwidth.v));
            tracker_.set_params(tp);
        }
        if (locked_ && res.peaks.empty() && ++bad_frames_ > 30) { locked_ = false; bad_frames_ = 0; }
        if (!res.peaks.empty()) bad_frames_ = 0;
        f.cap = cap;
        f.est = est;
        f.res = std::move(res);
    }

    // state
    std::unique_ptr<Source> src_;
    LiveConfig cfg_;
    mutable std::mutex m_;
    std::condition_variable cv_;
    std::thread acq_, ana_;
    std::atomic<bool> stop_{false}, relock_{false}, reset_tracks_{false};
    LiveStatus::State state_ = LiveStatus::Idle;
    std::string error_, note_;
    SourceInfo info_;
    double fs_ = 0, fc_ = 0;
    bool triggered_ = false;
    Block pending_;
    bool pending_valid_ = false;
    std::vector<radar::cf32> ring_;
    std::uint64_t head_abs_ = 0, samples_total_ = 0, blocks_ = 0, dropped_ = 0, frames_ = 0, frame_no_ = 0;
    std::shared_ptr<const LiveFrame> latest_;
    double fps_ = 0, proc_ms_ = 0, load_ = 0;
    bool locked_ = false;
    Meta locked_meta_;
    Estimate locked_est_;
    std::size_t shift_ = 0;
    int bad_frames_ = 0;
    Tracker tracker_;
    std::chrono::steady_clock::time_point t_begin_;
};

}  // namespace sigan::live
