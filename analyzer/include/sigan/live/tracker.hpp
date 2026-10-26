#pragma once
// Simple multi-target tracker for the live mode: nearest-neighbour association on (range, radial velocity),
// alpha-beta smoothing, M-of-N confirmation, coasting and deletion.
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <vector>

namespace sigan::live {

struct TrackPoint { double t, range_m, vel_mps, snr_db; };

struct Track {
    int id = 0;
    bool confirmed = false;
    double range_m = 0.0, vel_mps = 0.0, snr_db = 0.0;   // smoothed state (velocity + = closing)
    double last_t = 0.0, first_t = 0.0;
    int hits = 0, misses = 0, updates = 0;
    unsigned history_bits = 0;      // last 5 updates, 1 = detected
    bool has_vel = false;
    std::deque<TrackPoint> trail;
};

struct TrackerParams {
    double gate_range_m = 150.0;    // association gate (set to a few range cells by the caller)
    double gate_vel_mps = 4.0;
    double alpha = 0.6, beta = 0.25;
    int confirm_hits = 3;           // hits within the last 5 updates
    int delete_misses = 5;
    std::size_t trail_len = 200;
};

struct Detection { double range_m, vel_mps, snr_db; bool has_vel; };

class Tracker {
public:
    explicit Tracker(const TrackerParams& p = {}) : p_(p) {}
    void set_params(const TrackerParams& p) { p_ = p; }
    void reset() { tracks_.clear(); next_id_ = 1; }

    void update(double t, const std::vector<Detection>& dets) {
        std::vector<char> used(dets.size(), 0);
        // predict
        for (auto& tr : tracks_) {
            const double dt = std::max(t - tr.last_t, 0.0);
            tr.range_m -= tr.vel_mps * dt;
        }
        // greedy association, strongest detections first
        std::vector<std::size_t> order(dets.size());
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return dets[a].snr_db > dets[b].snr_db; });
        std::vector<char> matched(tracks_.size(), 0);
        for (std::size_t di : order) {
            const Detection& d = dets[di];
            int best = -1;
            double bd = std::numeric_limits<double>::max();
            for (std::size_t ti = 0; ti < tracks_.size(); ++ti) {
                if (matched[ti]) continue;
                const Track& tr = tracks_[ti];
                const double dr = std::fabs(d.range_m - tr.range_m);
                const double dv = (d.has_vel && tr.has_vel) ? std::fabs(d.vel_mps - tr.vel_mps) : 0.0;
                if (dr > p_.gate_range_m || dv > p_.gate_vel_mps) continue;
                const double cost = dr / p_.gate_range_m + dv / p_.gate_vel_mps;
                if (cost < bd) { bd = cost; best = static_cast<int>(ti); }
            }
            if (best >= 0) {
                Track& tr = tracks_[static_cast<std::size_t>(best)];
                const double dt = std::max(t - tr.last_t, 1e-3);
                const double rr = d.range_m - tr.range_m;
                tr.range_m += p_.alpha * rr;
                if (d.has_vel) {
                    tr.vel_mps = tr.has_vel ? tr.vel_mps + p_.alpha * (d.vel_mps - tr.vel_mps) : d.vel_mps;
                    tr.has_vel = true;
                } else {
                    tr.vel_mps += -p_.beta * rr / dt;   // closing speed from range change
                }
                tr.snr_db = d.snr_db;
                tr.last_t = t;
                ++tr.hits; tr.misses = 0; ++tr.updates;
                tr.history_bits = ((tr.history_bits << 1) | 1u) & 0x1Fu;
                matched[static_cast<std::size_t>(best)] = 1;
                used[di] = 1;
                push(tr, t);
            }
        }
        for (std::size_t ti = 0; ti < tracks_.size(); ++ti)
            if (!matched[ti]) { ++tracks_[ti].misses; ++tracks_[ti].updates; tracks_[ti].history_bits = (tracks_[ti].history_bits << 1) & 0x1Fu; tracks_[ti].last_t = t; }
        for (std::size_t di = 0; di < dets.size(); ++di) {
            if (used[di]) continue;
            Track tr;
            tr.id = next_id_++;
            tr.range_m = dets[di].range_m; tr.vel_mps = dets[di].has_vel ? dets[di].vel_mps : 0.0; tr.has_vel = dets[di].has_vel;
            tr.snr_db = dets[di].snr_db; tr.first_t = tr.last_t = t;
            tr.hits = 1; tr.updates = 1; tr.history_bits = 1;
            push(tr, t);
            tracks_.push_back(tr);
        }
        for (auto& tr : tracks_) {
            int recent = 0;
            for (int b = 0; b < 5; ++b) recent += (tr.history_bits >> b) & 1u;
            if (!tr.confirmed && recent >= p_.confirm_hits) tr.confirmed = true;
        }
        tracks_.erase(std::remove_if(tracks_.begin(), tracks_.end(), [&](const Track& tr) {
            return tr.misses >= p_.delete_misses || (!tr.confirmed && tr.misses >= 2);
        }), tracks_.end());
    }
    const std::vector<Track>& tracks() const { return tracks_; }

private:
    void push(Track& tr, double t) {
        tr.trail.push_back({t, tr.range_m, tr.vel_mps, tr.snr_db});
        while (tr.trail.size() > p_.trail_len) tr.trail.pop_front();
    }
    TrackerParams p_;
    std::vector<Track> tracks_;
    int next_id_ = 1;
};

}  // namespace sigan::live
