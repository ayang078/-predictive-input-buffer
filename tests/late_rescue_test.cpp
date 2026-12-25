// Plays src/late_rescue.hpp against small toy levels with exact forecasts (the ghost is the same code).
#include "../src/late_rescue.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>
using basu::LateRescue;
using basu::LateTune;

// ---- toy levels: x moves 1 a tick
struct Wave {  // a zigzag corridor
    double y = -18; bool held = false; int x = 0;
    static double mid(int x) { int p = x % 80; return p < 40 ? p * 0.9 - 18 : 18 - (p - 40) * 0.9; }
    void set(bool d) { held = d; }
    bool step() { ++x; y += held ? 1.0 : -1.0; return std::abs(y - mid(x)) < 13.0; }
};
struct Ship {
    double y = 0, v = 0; bool held = false; int x = 0;
    void set(bool d) { held = d; }
    bool step() { ++x; v += held ? 0.05 : -0.05; v = std::clamp(v, -1.6, 1.6); y += v; return std::abs(y) < 40.0; }
};
struct Cube {  // spikes every 110 ticks
    double y = 0, v = 0; bool held = false, buffered = false; int x = 0;
    void set(bool d) { held = d; buffered = d; }
    bool step() {
        ++x;
        if (y <= 0 && held) { v = 2.0; y = 0.001; }
        if (y > 0) { y += v; v -= 0.08; if (y <= 0) { y = 0; v = 0; } }
        int p = x % 110;
        return !(p >= 60 && p <= 74 && y < 12.0);
    }
    bool grounded() const { return y <= 0; }
};

template <class L> int runLevel(L g, std::vector<int> toggles, int horizon) {
    for (int t = 0; t < horizon; ++t) {
        for (int k : toggles) if (k == t) g.set(!g.held);
        if (!g.step()) return t;
    }
    return horizon;
}

template <class L> struct World {
    L const& g; bool tap; int hold; int budget;
    int idle(int w) { --budget; return runLevel(g, {}, w); }
    int makes(int d, int crashIn) {
        --budget;
        int rem = crashIn - d;
        auto lived = [&](std::vector<int> t, int need) { return runLevel(g, t, d + need) - d; };
        if (tap) {
            int need = 60, r = lived({ d, d + hold }, need);
            return r >= need ? 2 : r >= std::max(16, rem + 12) ? 1 : 0;
        }
        int need = std::max(20, rem + 12);
        int best = lived({ d }, need);
        for (int f : { 4, 8, 14, 22 }) if (best < need && f < best) best = std::max(best, lived({ d, d + f }, need));
        return best >= need ? 2 : best >= std::max(12, rem + 10) ? 1 : 0;
    }
    bool time() const { return budget > 0; }
};

struct Result { int ticks = 0, made = 0, skipped = 0; };

// a player who does the right thing, `late` ticks late now and then
template <class L> Result play(bool tap, bool rescueOn, int late, unsigned seed, int length, bool never = false, int perTick = 3) {
    L g; LateRescue r; LateTune t; Result out;
    std::mt19937 rng(seed);
    bool real = false;
    int releaseAt = -1;            // the made press's own release
    std::vector<std::pair<int, bool>> mine;  // your inputs to come
    int hold = 8;
    for (int now = 0; now < length; ++now) {
        // the player: sees the crash ahead and plans an input a comfortable 5-10 ticks before the last moment
        if (!never && mine.empty() && real == g.held && !r.active) {
            World<L> eyes { g, tap, hold, 1 << 30 };
            int c = eyes.idle(60);
            if (c < 60 && !(tap && real)) {
                int last = -1;
                for (int d = c - 1; d >= 0 && last < 0; --d) if (eyes.makes(d, c) == 2) last = d;
                if (last >= 0) {
                    int d = std::max(0, last - 3 - static_cast<int>(rng() % 5));
                    if (rng() % 3 == 0) d = last + late;
                    mine.push_back({ now + d, !real });
                    if (tap) mine.push_back({ now + d + hold, real });
                }
            }
        }
        // your inputs
        while (!mine.empty() && mine.front().first <= now) {
            bool d = mine.front().second; mine.erase(mine.begin());
            real = d;
            auto what = r.input(d, g.held, now, t, false);
            r.yours(now);
            switch (what) {
                case LateRescue::Input::Skip: ++out.skipped; break;
                case LateRescue::Input::SkipAndHold: ++out.skipped; releaseAt = -1; break;
                case LateRescue::Input::LetGoFirst: g.set(false); releaseAt = -1; g.set(d); break;
                default: if (g.held != d) g.set(d); releaseAt = -1; break;
            }
        }
        if (releaseAt >= 0 && now >= releaseAt) { g.set(false); releaseAt = -1; }
        if (rescueOn) {
            r.upkeep(now, real, g.held, releaseAt >= 0, t, true);
            if (!r.active && g.held != real && releaseAt < 0) g.set(real);
            if (releaseAt < 0 && !(tap && g.held)) {
                World<L> w { g, tap, hold, perTick };
                if (r.step(now, t, w)) {
                    r.made(now, tap); ++out.made;
                    g.set(!g.held);
                    if (tap) releaseAt = now + hold;
                }
            }
        }
        if (!g.step()) { out.ticks = now; return out; }
    }
    out.ticks = length;
    // in sync at the end unless one is out
    assert(r.active || g.held == real || releaseAt >= 0);
    return out;
}

template <class L> void level(char const* name, bool tap, std::vector<int> lates) {
    constexpr int LEN = 4000, N = 60;
    for (int late : lates) {
        long off = 0, on = 0; int doneOff = 0, doneOn = 0, made = 0, skipped = 0;
        for (int s = 0; s < N; ++s) {
            auto a = play<L>(tap, false, late, 100 + s, LEN);
            auto b = play<L>(tap, true, late, 100 + s, LEN);
            off += a.ticks; on += b.ticks; doneOff += a.ticks >= LEN; doneOn += b.ticks >= LEN; made += b.made; skipped += b.skipped;
        }
        std::printf("%-5s %2dt late: finished %2d/%d without, %2d/%d with (%.1f made for you a run, %.1f of yours skipped)\n", name, late,
            doneOff, N, doneOn, N, made / double(N), skipped / double(N));
        if (late == 0) assert(doneOn == N);
        assert(on >= off);
        if (late >= 2 && late <= 10) assert(doneOn >= N * 9 / 10);
    }
    // on time: it never acts
    int madeOnTime = 0;
    for (int s = 0; s < N; ++s) madeOnTime += play<L>(tap, true, -4, 500 + s, LEN).made;
    std::printf("%-5s on time: %d made for you in %d runs\n", name, madeOnTime, N);
    assert(madeOnTime == 0);
    // no input at all: one, then nothing more (it isn't an autoplayer)
    auto n = play<L>(tap, true, 0, 1, LEN, true);
    std::printf("%-5s no input: %d made, dead at %d\n", name, n.made, n.ticks);
    assert(n.made <= 1 && n.ticks < LEN);
    // hardly any time per tick: still in time
    int ok = 0;
    for (int s = 0; s < N; ++s) ok += play<L>(tap, true, 6, 900 + s, LEN, false, 1).ticks >= LEN;
    std::printf("%-5s one forecast a tick, 6t late: %d/%d finished\n", name, ok, N);
}

int main() {
    level<Wave>("wave", false, { 0, 2, 4, 6, 10 });
    level<Ship>("ship", false, { 0, 2, 4, 6, 10 });
    level<Cube>("cube", true, { 0, 2, 4, 6, 10, 15 });
    // the hand-over rules
    LateTune t; LateRescue r;
    r.made(100, true);
    assert(r.input(true, true, 105, t, false) == LateRescue::Input::SkipAndHold && !r.active);
    r.reset(0); r.made(100, true);
    assert(r.input(true, false, 112, t, false) == LateRescue::Input::Skip && r.active && r.copied);
    assert(!r.upkeep(120, true, false, false, t, true));
    assert(r.input(false, false, 124, t, false) == LateRescue::Input::Skip && !r.active);
    r.reset(0); r.made(100, true);
    assert(r.input(true, false, 121, t, false) == LateRescue::Input::Normal && !r.active);
    r.reset(0); r.made(100, true);
    assert(r.input(true, true, 125, t, false) == LateRescue::Input::LetGoFirst);
    r.reset(0); r.made(100, true);  // robot: keeps its own release
    assert(r.input(true, true, 104, t, true) == LateRescue::Input::Skip && r.copied);
    r.reset(0); r.made(100, false);
    assert(r.input(false, false, 103, t, false) == LateRescue::Input::Skip && !r.active);
    r.reset(0); r.made(100, false);
    assert(!r.upkeep(110, true, false, false, t, true));
    assert(r.upkeep(124, true, false, false, t, true) && r.locked && !r.active);
    r.yours(130); assert(!r.locked);
    std::puts("late_rescue_test ok");
}
