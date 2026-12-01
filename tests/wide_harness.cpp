// Logic test for src/wide.inc: the real Wide / Rescue / Straight-fly guard code compiled
// against stand-in game objects and a scripted predictor (simulate / simulateOrbs).
//   g++ -std=c++20 -O1 -o wide_harness tests/wide_harness.cpp && ./wide_harness
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

struct CCPoint { float x = 0, y = 0; };
struct PlayerObject {
    bool m_isDead = false, m_isShip = false, m_isBird = false, m_isBall = false, m_isDart = false, m_isRobot = false,
         m_isSpider = false, m_isSwing = false, m_isDashing = false, m_isOnGround = true;
    CCPoint getPosition() const { return {}; }
};
struct GJGameLevel { bool m_twoPlayerMode = false; };
struct GameState { bool m_isDualMode = false; };
struct PlayLayer {
    bool m_isPlatformer = false, m_levelEndAnimationStarted = false;
    GameState m_gameState;
    GJGameLevel* m_level = nullptr;
    PlayerObject* m_player1 = nullptr;
};

struct Buffer {
    PlayerObject* ghost1 = nullptr;
    bool simulating = false, injecting = false, ghostDied = false, ghostHitPortal = false, ghostSwitched = false, ghostSolo = false;
    bool realInput = false, appliedInput = false, fullHorizon = false, skipPress = false, orbClick = false, assumeOrbs = true;
    bool enabled = true, isPlayer1 = true, cbfSync = true, inRealUpdate = false, explain = false, autoNormalRuns = false;
    float firstStep = 1.f, tickDx = 0, tickStartX = 0;
    int simTick = 0, groundHorizon = 90, landingGoal = -1;
    bool simDeadlineOn = false, simAborted = false;
    std::chrono::steady_clock::time_point simDeadline{};
    bool wideEnabled = true, shipGuard = true;
    int wideWindowMs = 1000;
    struct { bool empty() const { return true; } } queue;
} buf;
struct { bool active = false; } autoplay;
int tickCount = 0;
int delaySetting = 16;
namespace cbfprofile { long long delayTicks() { return delaySetting; } }
enum class SimEnd { Ok, StopSearch };

std::string trace;
void sendButton(PlayLayer*, bool down) {
    char t[48];
    snprintf(t, sizeof t, "%s@%d ", down ? "PRESS" : "RELEASE", tickCount);
    trace += t;
    buf.appliedInput = down;
}
void resetPending() {}
template <class... A> void say(A&&...) {}

// Scripted predictor. `offset` turns a forecast-relative press tick into an absolute tick.
int offset = 0;
// result for an absolute press tick and hold (-1 held, else ticks), or idle (press = -1).
// return >= 0: dies at that forecast tick; -1 safe for the whole forecast.
std::function<int(int absPress, int hold, bool down, int delay)> rule;
int simulate(PlayLayer*, PlayerObject*, PlayerObject*, bool, int delay, bool down, int horizon, int releaseAfter, int, SimEnd* end) {
    *end = SimEnd::Ok;
    buf.ghostDied = false;
    int absPress = buf.skipPress ? -1 : tickCount + offset + delay;
    int death = rule(absPress, releaseAfter, down, delay);
    int total = delay + horizon;
    if (death < 0 || death >= total) {
        buf.simTick = total - 1;
        return horizon;
    }
    buf.ghostDied = true;
    buf.simTick = death;
    if (death < delay) {
        *end = SimEnd::StopSearch;
        return 0;
    }
    return death - delay;
}
int simulateOrbs(PlayLayer* l, PlayerObject* a, PlayerObject* b, bool d, int delay, bool down, int h, int r, int s, SimEnd* e) {
    return simulate(l, a, b, d, delay, down, h, r, s, e);
}

namespace {
#include "../src/wide.inc"
}

int fails = 0;
void expect(const char* what, std::string const& got, std::string const& want) {
    bool ok = got == want;
    fails += !ok;
    printf("  %-4s %-60s %s\n", ok ? "ok" : "FAIL", what, got.c_str());
    if (!ok) printf("       expected: %s\n", want.c_str());
}

PlayerObject player, ghost;
GJGameLevel level;
PlayLayer layer;

void fresh() {
    wideForget();
    wide::st = wide::State{};
    trace.clear();
    buf.appliedInput = buf.realInput = false;
    player = PlayerObject{};
}
void press(int now) {
    tickCount = now;
    offset = 1;  // between updates: forecast tick 0 is the next real tick
    if (wide::input(&layer, true, true) == 1) trace += "PASS@" + std::to_string(now) + " ";
}
void lift(int now) {
    tickCount = now;
    if (wide::input(&layer, false, true) == 1) trace += "RAW-RELEASE@" + std::to_string(now) + " ";
}
void run(int from, int to) {
    for (int t = from; t <= to; ++t) {
        tickCount = t;
        offset = 0;  // inside the tick: forecast tick 0 is this tick
        wide::step(&layer);
    }
}

int main() {
    buf.ghost1 = &ghost;
    layer.m_level = &level;
    layer.m_player1 = &player;

    puts("Fiberglass attempt 65: tap at 53527 is the only safe press, key held to death at 53531");
    fresh();
    rule = [](int at, int hold, bool, int delay) {
        if (at < 0) return 53531 - tickCount - offset;                 // idle: dies at 53531
        if (at >= 53527 && at <= 53529 && hold == 1) return -1;        // the verified tap
        return delay + 3;                                              // anything else crashes
    };
    press(53521);
    run(53522, 53530);
    expect("game input", trace, "PRESS@53527 RELEASE@53528 ");
    lift(53540);
    run(53541, 53542);
    expect("late key-up absorbed", trace, "PRESS@53527 RELEASE@53528 ");

    puts("Attempt 55: second click after a click shifted 14 ticks");
    fresh();
    rule = [](int at, int hold, bool, int delay) {
        (void)hold;
        if (at < 0) return 400;
        if (at == 53128 || at >= 53194) return -1;
        return delay + 3;
    };
    press(53114);
    run(53115, 53137);
    lift(53138);
    run(53139, 53183);
    press(53184);
    run(53185, 53200);
    expect("second press at its verified tick", trace, "PRESS@53128 RELEASE@53152 PRESS@53194 ");

    puts("Ordinary deferred click, holding safe");
    fresh();
    rule = [](int at, int, bool, int delay) { return (at < 0 || at >= 1010) ? (at < 0 ? 400 : -1) : delay + 3; };
    press(1000);
    run(1001, 1015);
    lift(1016);
    run(1017, 1040);
    expect("press then the real hold", trace, "PRESS@1010 RELEASE@1026 ");

    puts("Safe now: passes straight through");
    fresh();
    rule = [](int, int, bool, int) { return -1; };
    press(2000);
    lift(2010);
    expect("untouched", trace, "PASS@2000 RAW-RELEASE@2010 ");

    puts("Verified at +6, then the predictor rejects it every tick (max delay 16)");
    fresh();
    int admitted = 0;
    rule = [&](int at, int, bool, int delay) {
        if (at < 0) return 900;
        if (tickCount == 3000 && at == 3006) { ++admitted; return -1; }  // admission only
        return delay + 3;
    };
    press(3000);
    run(3001, 3300);
    expect("fires at target + max delay + 1, not after 1 s", trace, "PRESS@3023 ");

    puts("Wide off for ship / wave / robot: legacy path");
    fresh();
    player.m_isShip = true;
    tickCount = 4000;
    expect("ship press goes to the legacy buffer", std::to_string(wide::input(&layer, true, true)), "0");
    player = PlayerObject{};
    player.m_isDart = true;
    expect("wave press goes to the legacy buffer", std::to_string(wide::input(&layer, true, true)), "0");

    puts("Rescue: grounded cube, idle crash within the delay, jump safe");
    fresh();
    buf.autoNormalRuns = true;
    rule = [](int at, int hold, bool, int delay) {
        if (at < 0) return 5005 - tickCount;  // idle dies at 5005
        (void)hold;
        return at <= 5003 ? -1 : delay + 1;
    };
    press(4990);   // arms rescue (safe now -> passes)
    lift(4991);
    trace.clear();
    run(4992, 4999);
    expect("auto jump then release next tick", trace.substr(0, 24), "PRESS@4992 RELEASE@4993 ");
    tickCount = 4994;
    int r1 = wide::input(&layer, true, true);
    int r2 = wide::input(&layer, false, true);
    expect("your matching late press + release absorbed", std::to_string(r1) + std::to_string(r2), "22");
    buf.autoNormalRuns = false;

    puts("Straight-fly guard (1 = lets go)");
    struct Row { const char* what; int hold, late, now, want; } rows[] = {
        { "crash 20 ahead (beyond 12): leave it", 20, 20, -1, 0 },
        { "crash 8 ahead, last moment, letting go safe", 8, 9, -1, 1 },
        { "crash 8 ahead, letting go also crashes later", 8, 9, 30, 0 },
        { "crash 8 ahead, letting go next tick still fine", 8, -1, -1, 0 },
        { "crash 8 ahead, letting go next tick buys time", 8, 25, -1, 0 },
        { "holding safe", -1, -1, -1, 0 },
    };
    for (auto& r : rows) {
        fresh();
        player.m_isShip = true;
        rule = [&](int, int, bool down, int delay) {
            if (down) return r.hold;
            return delay == 1 ? r.late : r.now;
        };
        expect(r.what, std::to_string(wide::shipProbe(&layer)), std::to_string(r.want));
    }
    puts("Straight-fly guard in play: lets go, absorbs your key until lifted");
    fresh();
    player.m_isShip = true;
    rule = [](int, int, bool down, int delay) { return down ? 8 : (delay == 1 ? 9 : -1); };
    tickCount = 6000;
    wide::input(&layer, true, true);          // ship press: legacy path, game holds
    buf.appliedInput = true;
    run(6001, 6001);
    int a = wide::input(&layer, true, true);  // repeat edge while blocked
    int b = wide::input(&layer, false, true); // your release
    expect("released for you, then your key absorbed", trace + std::to_string(a) + std::to_string(b), "RELEASE@6001 22");

    puts("Straight-fly guard in play: your hold comes back once pressing again is safe (v3.7.3)");
    fresh();
    player.m_isShip = true;
    // keep holding (no press in the run) crashes at 8; pressing again crashes at 8 until tick 6004
    rule = [](int absPress, int, bool down, int delay) {
        if (down && absPress < 0) return tickCount < 6004 ? 8 : -1;  // keep holding (safe once it's safe again)
        if (down) return absPress < 6004 ? 8 : -1;          // press again now
        return delay == 1 ? 9 : -1;                         // let go next tick / now
    };
    tickCount = 6000;
    wide::input(&layer, true, true);
    buf.appliedInput = true;
    run(6001, 6006);
    expect("let go at the last moment, hold back when safe", trace, "RELEASE@6001 PRESS@6004 ");
    int up = wide::input(&layer, false, true);
    expect("your later key-up goes to the game as normal", std::to_string(up), "0");
    fresh();
    player.m_isShip = true;
    rule = [](int absPress, int, bool down, int delay) {
        if (down) return 8;                                  // holding / pressing again always crashes
        return delay == 1 ? 9 : -1;
    };
    tickCount = 6100;
    wide::input(&layer, true, true);
    buf.appliedInput = true;
    run(6101, 6110);
    expect("pressing again still crashes: stays released", trace, "RELEASE@6101 ");

    printf("\n%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails != 0;
}
