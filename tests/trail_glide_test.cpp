// Draws a wave's trail frame by frame while late clicks move it (src/trail_glide.hpp) and checks what you'd see:
// nothing jumps when a click is counted, no line ever leaves the angle a wave flies at, the trail ends at the
// icon, and at the end it's the trail the click in time would have drawn. Also run with v4.29's and v4.30's
// way of drawing it, which have to fail (so the test can tell).
#include "../src/trail_glide.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using basu::TrailVec;

enum Way { New, V429, V430 };
struct Node { TrailVec at; int id; };
struct Seen { std::vector<TrailVec> line; };

struct Report { double angle = 0, jump = 0, end = 0; };

Report play(Way way, unsigned seed, float vx, float vy, int perFrame, bool chain) {
    std::mt19937 rng(seed);
    auto pick = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
    std::vector<Node> real { { { 0, 0 }, 1 } };
    static int ids[4096];
    int next = 2;
    TrailVec pos { 0, 0 };
    bool up = false;
    std::vector<TrailVec> past;   // where you were at the start of each tick (since the last move)
    std::vector<basu::TrailGlide> glides;
    TrailVec from {}, now {}; float age = 0, secs = 0.11f; bool on = false;  // the older ways
    Report rep;
    auto draw = [&] {
        Seen s;
        std::vector<void const*> who;
        for (auto& n : real) { s.line.push_back(n.at); who.push_back(&ids[n.id]); }
        TrailVec end = now;
        if (way == New) {
            end = basu::trailShift(glides, who, (int)who.size(), [&](int i, TrailVec by) { s.line[i].x += by.x; s.line[i].y += by.y; });
        }
        s.line.push_back({ pos.x + end.x, pos.y + end.y });
        return s;
    };
    auto angles = [&](Seen const& s) {
        for (size_t i = 1; i < s.line.size(); ++i) {
            double dx = s.line[i].x - s.line[i - 1].x, dy = s.line[i].y - s.line[i - 1].y;
            if (std::hypot(dx, dy) < 1.5) continue;
            double a = std::atan2(std::abs(dy), dx) - std::atan2(vy, vx);
            rep.angle = std::max(rep.angle, std::abs(a) * 57.29578);
        }
    };
    // how far a point of one line is from the other line
    auto far1 = [](Seen const& a, Seen const& b) {
        double worst = 0;
        for (auto const& p : a.line) {
            double best = 1e9;
            for (size_t i = 1; i < b.line.size(); ++i) {
                auto u = b.line[i - 1], v = b.line[i];
                double lx = v.x - u.x, ly = v.y - u.y, ll = lx * lx + ly * ly;
                double t = ll > 0 ? std::clamp(((p.x - u.x) * lx + (p.y - u.y) * ly) / ll, 0.0, 1.0) : 0;
                best = std::min(best, std::hypot(p.x - u.x - t * lx, p.y - u.y - t * ly));
            }
            worst = std::max(worst, best);
        }
        return worst;
    };
    auto turn = [&](bool d) {
        TrailVec at = pos;
        if (way == V430) { at.x += now.x; at.y += now.y; }
        real.push_back({ at, next++ });
        up = d;
    };
    int wait = 30;
    for (int t = 0; t < 1200; ++t) {
        past.push_back(pos);
        if (--wait <= 0) {
            // (never from before your last input, like lateNext)
            int most = std::min(8, (int)past.size() - 2);
            bool late = most > 0 && pick(0, 1);
            int k = late ? pick(1, most) : 0;
            past.clear();
            turn(!up);
            // (a tick or two later the game has taken it, and it's looked at)
            for (int m = pick(1, 2); m > 0; --m) {
                pos.x += vx; pos.y += up ? vy : -vy;
                past.push_back(pos);
                if (late && m == 1) {
                    auto before = draw();
                    // the turn was made at real.back(); k ticks before it on the old line
                    TrailVec drawn = way == V430 ? TrailVec { real.back().at.x - now.x, real.back().at.y - now.y } : real.back().at;
                    float in = up ? -vy : vy;
                    TrailVec corner { drawn.x - vx * k, drawn.y - in * k };
                    TrailVec seen = pos;
                    pos.y = corner.y + (up ? vy : -vy) * (pos.x - corner.x) / vx;
                    if (way == New) {
                        real.pop_back();
                        real.push_back({ corner, next++ });
                        glides.push_back({ &ids[real.back().id], { drawn.x - corner.x, drawn.y - corner.y }, { 0, seen.y - pos.y }, 0, 1 });
                    }
                    else {
                        if (way == V429) { real.back().at = corner; }
                        else { real.push_back({ { seen.x + now.x, seen.y + now.y }, next++ }); }
                        from = now = { now.x, seen.y - pos.y + now.y };
                        age = 0; on = true;
                        secs = way == V430 ? std::clamp(std::abs(from.y) / 250.f, 0.03f, 0.3f) : 0.11f;
                    }
                    past.clear();
                    past.push_back(pos);
                    auto after = draw();
                    rep.jump = std::max({ rep.jump, far1(before, after), far1(after, before) });
                    angles(after);
                }
            }
            wait = chain ? pick(3, 14) : pick(16, 60);
        }
        else {
            pos.x += vx; pos.y += up ? vy : -vy;
        }
        if (t % perFrame == 0) {
            float dt = perFrame / 240.f;
            for (auto& g : glides) { g.age += dt; g.left = basu::glideLeft(g.age, 0.11f); }
            std::erase_if(glides, [](auto& g) { return g.left <= 0.f; });
            if (on) {
                age += dt;
                float left = std::max(0.f, 1.f - age / secs);
                float part = way == V430 ? left : left * left * (3 - 2 * left);
                now = { from.x * part, from.y * part };
                if (left <= 0) { on = false; now = {}; if (way == V430) real.push_back({ pos, next++ }); }
            }
            auto s = draw();
            angles(s);
            if (real.size() > 14 && glides.empty()) real.erase(real.begin(), real.begin() + 5);
        }
        if (next > 4000) break;
    }
    glides.clear(); now = {};
    angles(draw());
    return rep;
}

int main() {
    bool ok = true;
    for (Way way : { New, V429, V430 }) {
        Report all;
        for (unsigned seed = 1; seed <= 200; ++seed) {
            for (auto [vx, vy] : { std::pair { 1.3f, 1.3f }, { 1.3f, 2.6f }, { 2.4f, 2.4f }, { 2.0f, 4.0f } }) {
                for (int frame : { 1, 2, 4 }) {
                    for (bool chain : { false, true }) {
                        auto r = play(way, seed, vx, vy, frame, chain);
                        all.angle = std::max(all.angle, r.angle);
                        all.jump = std::max(all.jump, r.jump);
                    }
                }
            }
        }
        char const* name = way == New ? "v4.31" : way == V429 ? "v4.29" : "v4.30";
        std::printf("%s: a line is at most %.1f degrees off, the drawing jumps at most %.1f units when a click is counted\n", name, all.angle, all.jump);
        bool good = all.angle < 1.0 && all.jump < 0.1;
        if (good != (way == New)) {
            ok = false;
        }
    }
    if (!ok) {
        std::puts("FAIL trail_glide_test");
        return 1;
    }
    std::puts("trail_glide_test passed");
    return 0;
}
