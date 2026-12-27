#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
// v4.27: where an object really was, by how far along the level you were (your x). A level moves its
// objects the same way on every attempt, so what was seen once is better than any guess at the triggers
// behind it. No Geode or game types here, so tests/object_track_test.cpp can check it.
namespace basu {

struct TrackPose {
    double px = 0.0;  // your x when it was here
    float x = 0.f, y = 0.f, rot = 0.f;
    bool off = false;  // its group was switched off
};

inline bool samePose(TrackPose const& a, TrackPose const& b) {
    return std::abs(a.x - b.x) < 0.01f && std::abs(a.y - b.y) < 0.01f && std::abs(a.rot - b.rot) < 0.01f && a.off == b.off;
}

struct ObjectTrack {
    static constexpr double GAP = 12.0;        // not seen for longer than this while it moved: not known there
    static constexpr float DIFFERENT = 6.f;    // units
    static constexpr size_t MOST = 6000;

    std::vector<TrackPose> known, now;  // from earlier attempts, and this one (both by px)
    int strikes = 0;                    // attempts in a row it was somewhere else at the same px

    // it follows you, or moves at random: what was seen says nothing about next time
    bool usable() const {
        return strikes < 2;
    }

    void record(TrackPose const& p) {
        if (!now.empty() && p.px < now.back().px) {
            commit();  // you went back (a teleport)
        }
        if (!now.empty() && p.px == now.back().px) {
            now.back() = p;
            return;
        }
        size_t n = now.size();
        if (n >= 2 && samePose(now[n - 1], p) && samePose(now[n - 2], p)) {
            now.back().px = p.px;  // at rest: two points are enough
        }
        else if (n < MOST) {
            now.push_back(p);
        }
    }

    static bool lookup(std::vector<TrackPose> const& v, double px, TrackPose& out) {
        if (v.empty() || px < v.front().px || px > v.back().px) {
            return false;
        }
        auto b = std::lower_bound(v.begin(), v.end(), px, [](TrackPose const& p, double x) { return p.px < x; });
        if (b == v.begin() || b->px == px) {
            out = *b;
            return true;
        }
        auto a = b - 1;
        if (b->px - a->px > GAP && !samePose(*a, *b)) {
            return false;
        }
        double f = (px - a->px) / (b->px - a->px);
        out = f < 0.5 ? *a : *b;
        out.px = px;
        out.x = static_cast<float>(a->x + (b->x - a->x) * f);
        out.y = static_cast<float>(a->y + (b->y - a->y) * f);
        return true;
    }

    bool at(double px, TrackPose& out) const {
        return lookup(now, px, out) || lookup(known, px, out);
    }

    // the stretch it was ever seen from
    std::pair<double, double> seenFrom() const {
        double lo = 1e18, hi = -1e18;
        for (auto const* v : { &now, &known }) {
            if (!v->empty()) {
                lo = std::min(lo, v->front().px);
                hi = std::max(hi, v->back().px);
            }
        }
        return { lo, hi };
    }

    // is it known to be anywhere else than (x, y) while you go from px0 to px1?
    bool changes(double px0, double px1, float x, float y, bool off) const {
        for (auto const* v : { &now, &known }) {
            if (v->empty() || v->front().px > px1 || v->back().px < px0) {
                continue;
            }
            auto a = std::lower_bound(v->begin(), v->end(), px0, [](TrackPose const& p, double x0) { return p.px < x0; });
            if (a != v->begin()) {
                --a;
            }
            for (; a != v->end(); ++a) {
                if (std::abs(a->x - x) > 0.3f || std::abs(a->y - y) > 0.3f || a->off != off) {
                    return true;
                }
                if (a->px > px1) {
                    break;
                }
            }
        }
        return false;
    }

    // the attempt is over: this one's places replace the older ones along the same stretch
    void commit() {
        if (now.size() < 2) {
            now.clear();
            return;
        }
        double lo = known.empty() ? 0.0 : std::max(now.front().px, known.front().px);
        double hi = known.empty() ? -1.0 : std::min(now.back().px, known.back().px);
        if (hi - lo > 5.0) {
            bool different = false;
            for (int i = 0; i <= 16; ++i) {
                double px = lo + (hi - lo) * i / 16.0;
                TrackPose a, b;
                if (lookup(now, px, a) && lookup(known, px, b) &&
                    (std::abs(a.x - b.x) > DIFFERENT || std::abs(a.y - b.y) > DIFFERENT || a.off != b.off)) {
                    different = true;
                    break;
                }
            }
            strikes = different ? strikes + 1 : 0;
        }
        std::vector<TrackPose> all;
        for (auto const& p : known) {
            if (p.px < now.front().px) {
                all.push_back(p);
            }
        }
        all.insert(all.end(), now.begin(), now.end());
        for (auto const& p : known) {
            if (p.px > now.back().px) {
                all.push_back(p);
            }
        }
        if (all.size() <= MOST) {
            known = std::move(all);
        }
        now.clear();
    }
};

}  // namespace basu
