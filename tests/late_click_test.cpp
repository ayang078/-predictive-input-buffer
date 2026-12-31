// Plays the Late clicks rules (src/late_click.hpp) in small toy levels: the last ticks are remembered, a
// click that crashes is played again from earlier ones, the way lateFix does it in the game. The forecast
// is the same code as the toy player, so this tests the rules, not Geometry Dash.
#include "../src/late_click.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <vector>

enum Mode { Wave, Ship, Cube };
char const* NAMES[] = { "wave", "ship", "cube" };

struct P {
    double y = 0, vy = 0;
    bool held = false, ground = true;
};

struct Level {
    Mode mode;
    std::vector<double> mid;     // corridor middle per tick (wave, ship)
    double half = 0;
    std::vector<int> spikes;     // cube: ticks with a spike on the ground
    int length = 0;
};

void press(Level const& l, P& p, bool down) {
    p.held = down;
    if (l.mode == Cube && down && p.ground) {
        p.vy = 11;
        p.ground = false;
    }
}

bool step(Level const& l, P& p, int t) {  // false: dead
    if (l.mode == Wave) {
        p.y += p.held ? 2.6 : -2.6;
    }
    else if (l.mode == Ship) {
        p.vy = std::clamp(p.vy + (p.held ? 0.12 : -0.12), -2.0, 2.0);
        p.y += p.vy;
    }
    else {
        if (!p.ground) {
            p.y += p.vy;
            p.vy -= 0.5;
            if (p.y <= 0) {
                p = { 0, 0, p.held, true };
            }
        }
        if (p.y < 30) {
            for (int s : l.spikes) {
                if (std::abs(t - s) <= 3) {
                    return false;
                }
            }
        }
        return true;
    }
    return t >= static_cast<int>(l.mid.size()) || std::abs(p.y - l.mid[t]) < l.half;
}

// the toy's scoring, like waveScore / shipScore: fine if it lives `need`, or one more turn makes it
int lives(Level const& l, P p, int t, int need, int turnAt = -1) {
    for (int i = 0; i < need; ++i) {
        if (i == turnAt) {
            press(l, p, !p.held);
        }
        if (!step(l, p, t + i)) {
            return i;
        }
    }
    return need;
}
bool fine(Level const& l, P const& p, int t, int need) {
    int r = lives(l, p, t, need);
    if (r >= need) {
        return true;
    }
    for (int back : { 4, 8, 12, 16, 24 }) {
        if (l.mode != Cube && r - back >= 4 && lives(l, p, t, std::min(need, r - back + 16), r - back) >= std::min(need, r - back + 16)) {
            return true;
        }
    }
    return false;
}

struct Result {
    bool finished = true;
    int fixed = 0, clicks = 0;
    double moved = 0;
};

constexpr int GRACE = 8;  // LATE_GRACE

Result run(Level const& l, std::vector<int> const& clicks, bool on) {
    Result res;
    P p;
    std::vector<P> past;  // at the start of each tick
    std::vector<bool> flips(l.length + 40);
    for (int c : clicks) {
        if (c >= 0 && c < l.length) flips[c] = true;
    }
    int forget = 0;       // nothing before this tick counts (a fix)
    int releaseAt = -1;
    int hit = -1;         // the tick you hit something: waits GRACE ticks for a click
    int need = l.mode == Cube ? 60 : 50;
    int back = l.mode == Cube ? basu::LATE_MAX_CLICK : l.mode == Wave ? basu::LATE_MAX_WAVE : basu::LATE_MAX_SHIP;
    for (int t = 0; t < l.length; ++t) {
        past.push_back(p);
        if (l.mode == Cube && t == releaseAt) {
            press(l, p, false);
        }
        if (flips[t]) {
            ++res.clicks;
            bool down = l.mode == Cube ? true : !p.held;
            P as = p;
            press(l, as, down);
            if (on && (hit >= 0 || !fine(l, as, t, need))) {
                std::vector<basu::LateStep> steps;
                for (int k = t; k >= std::max(forget, t - 15); --k) {
                    steps.push_back({ k, past[k].held, 0, 1.f, 0, false });
                }
                int until = hit >= 0 ? hit : t, n = static_cast<int>(steps.size());
                for (int i = basu::lateNext(steps, n, until, down, 0, back); i >= 0;
                     i = basu::lateNext(steps, n, until, down, i + 1, back)) {
                    P q = past[steps[i].tick];
                    press(l, q, down);
                    bool alive = true;
                    for (int k = steps[i].tick; k < t && alive; ++k) {
                        alive = step(l, q, k);
                    }
                    if (alive && std::abs(q.y - p.y) <= basu::LATE_MAX_SHIFT && fine(l, q, t, need)) {
                        if (steps[i].tick < t) {
                            ++res.fixed;
                            res.moved = std::max(res.moved, std::abs(q.y - p.y));
                        }
                        as = q;
                        forget = t + 1;
                        hit = -1;
                        break;
                    }
                }
            }
            p = as;
            releaseAt = t + 10;
            if (hit >= 0) {  // your click didn't help: you die
                res.finished = false;
                return res;
            }
        }
        bool alive = step(l, p, t);
        if (hit >= 0 ? t - hit >= GRACE : !alive && !on) {
            res.finished = false;
            return res;
        }
        if (!alive && hit < 0) {
            hit = t;
        }
    }
    res.finished = hit < 0;
    return res;
}

// a level and the clicks that go through its middle
Level make(Mode m, unsigned seed, std::vector<int>& ideal) {
    std::srand(seed);
    Level l { m, {}, m == Wave ? 14.0 : 16.0, {}, 500 };
    ideal.clear();
    if (m == Cube) {
        for (int t = 60; t < 460; t += 70 + std::rand() % 30) {
            l.spikes.push_back(t);
            ideal.push_back(t - 8);
        }
        return l;
    }
    P p;
    int next = m == Wave ? 1 : 6;
    for (int t = 0; t < l.length; ++t) {
        if (t == next) {
            press(l, p, !p.held);
            ideal.push_back(t);
            next = t + (m == Wave ? 18 + std::rand() % 16 : 14 + std::rand() % 8);
        }
        if (m == Wave) p.y += p.held ? 2.6 : -2.6;
        else { p.vy = std::clamp(p.vy + (p.held ? 0.12 : -0.12), -2.0, 2.0); p.y += p.vy; }
        l.mid.push_back(p.y);
    }
    return l;
}

int main() {
    int bad = 0;
    auto want = [&](bool ok, char const* what) {
        if (!ok) { std::printf("FAIL %s\n", what); ++bad; }
    };
    constexpr int RUNS = 60;
    for (Mode m : { Wave, Ship, Cube }) {
        for (int late : { 0, 2, 4, 6, 8 }) {
            int without = 0, with = 0, fixed = 0;
            double moved = 0;
            for (int s = 1; s <= RUNS; ++s) {
                std::vector<int> c;
                auto l = make(m, s, c);
                std::srand(s * 7);
                for (auto& t : c) t += late ? std::rand() % (late + 1) : 0;
                without += run(l, c, false).finished;
                auto r = run(l, c, true);
                with += r.finished;
                fixed += r.fixed;
                moved = std::max(moved, r.moved);
            }
            std::printf("%s 0-%dt late: finished %2d/%d without, %2d/%d with (%.1f fixed a run, moved at most %.0f units)\n", NAMES[m], late,
                without, RUNS, with, RUNS, static_cast<double>(fixed) / RUNS, moved);
            want(with >= without, "it never makes a run worse");
            want(late > 0 || fixed == 0, "on time: nothing is touched");
        }
        std::vector<int> c;
        auto l = make(m, 3, c);
        auto a = run(l, {}, false), b = run(l, {}, true);
        want(b.fixed == 0 && a.finished == b.finished, "no click: nothing is ever clicked, and you still die");
    }
    // what ends the past
    std::vector<basu::LateStep> s;
    for (int i = 0; i < 10; ++i) s.push_back({ 100 - i, false, 5, 1.f, 0, false });
    want(basu::lateNext(s, 10, 100, true, 0, 8) == 0 && basu::lateNext(s, 10, 100, true, 7, 8) == 7, "goes back");
    want(basu::lateNext(s, 10, 100, true, 8, 8) == -1, "at most 8 ticks");
    want(basu::lateNext(s, 10, 100, false, 0, 8) == -1, "already in that state");
    want(basu::lateNext(s, 10, 98, true, 0, 8) == 2, "starts at the click");
    auto t = s; t[3].held = true;  want(basu::lateNext(t, 10, 100, true, 3, 8) == -1, "not past your last input");
    t = s; t[3].kind = 9;          want(basu::lateNext(t, 10, 100, true, 3, 8) == -1, "not past a portal");
    t = s; t[3].orbs = -1;         want(basu::lateNext(t, 10, 100, true, 3, 8) == -1, "not past an orb");
    t = s; for (int i = 3; i < 10; ++i) t[i].tick -= 5;
    want(basu::lateNext(t, 10, 100, true, 3, 8) == -1, "not past a respawn");
    std::puts(bad ? "late_click_test FAILED" : "late_click_test ok");
    return bad != 0;
}
