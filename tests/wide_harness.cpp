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
    int simTick = 0, groundHorizon = 90, landingGoal = -1, leftGroundTick = -1;
    bool simDeadlineOn = false, simAborted = false, touchedOrb = false;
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
std::function<void(int)> onTick;  // per-tick scenery (on/off the ground)

void fresh() {
    wideForget();
    wide::st = wide::State{};
    trace.clear();
    buf.appliedInput = buf.realInput = false;
    player = PlayerObject{};
    onTick = nullptr;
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
        if (onTick) onTick(t);
        wide::step(&layer);
    }
}

int main() {
    buf.ghost1 = &ghost;
    layer.m_level = &level;
    layer.m_player1 = &player;

    puts("Fiberglass attempt 65: taps 53527-53529 safe (v3.7.4: the middle), key held to death at 53531");
    fresh();
    rule = [](int at, int hold, bool, int delay) {
        if (at < 0) return 53531 - tickCount - offset;                 // idle: dies at 53531
        if (at >= 53527 && at <= 53529 && hold == 1) return -1;        // the verified tap
        return delay + 3;                                              // anything else crashes
    };
    press(53521);
    run(53522, 53530);
    expect("game input", trace, "PRESS@53528 RELEASE@53529 ");
    lift(53540);
    run(53541, 53542);
    expect("late key-up absorbed", trace, "PRESS@53528 RELEASE@53529 ");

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
    expect("1-tick window kept; open window +2", trace, "PRESS@53128 RELEASE@53152 PRESS@53196 ");

    puts("Ordinary deferred click, holding safe");
    fresh();
    rule = [](int at, int, bool, int delay) { return (at < 0 || at >= 1010) ? (at < 0 ? 400 : -1) : delay + 3; };
    press(1000);
    run(1001, 1015);
    lift(1016);
    run(1017, 1040);
    expect("press 2 ticks into the window, then the real hold", trace, "PRESS@1012 RELEASE@1028 ");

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

    puts("Narrow windows (v3.7.4): the press goes to the middle of the verified timings");
    struct Win { const char* what; int from, to; const char* want; } wins[] = {
        { "between two spikes: 2 safe ticks -> the first", 7010, 7011, "PRESS@7010 " },
        { "column gap: 3 safe ticks -> the middle", 7010, 7012, "PRESS@7011 " },
        { "column gap: 5 safe ticks -> the middle", 7010, 7014, "PRESS@7012 " },
        { "1 safe tick -> that tick", 7010, 7010, "PRESS@7010 " },
    };
    for (auto& w : wins) {
        fresh();
        rule = [&](int at, int, bool, int delay) {
            if (at < 0) return 7030 - tickCount - offset;      // walking on: falls in at 7030
            return (at >= w.from && at <= w.to) ? -1 : delay + 3;
        };
        press(7000);
        run(7001, 7020);
        expect(w.what, trace.substr(0, 11), w.want);
    }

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
    onTick = [](int t) { player.m_isOnGround = t < 5003 || t >= 5020; };  // the auto jump is in the air 5003-5019
    run(4992, 5001);
    expect("still verified 2 ticks later: waits (your click can still come)", trace, "");
    run(5002, 5010);
    expect("jumps 1 tick before the last chance", trace.substr(0, 24), "PRESS@5002 RELEASE@5003 ");
    tickCount = 5004;
    int r1 = wide::input(&layer, true, true);
    int r2 = wide::input(&layer, false, true);
    expect("your matching late press + release absorbed", std::to_string(r1) + std::to_string(r2), "22");
    puts("Rescue: you click yourself before the last chance");
    fresh();
    buf.autoNormalRuns = true;
    press(4980);
    lift(4981);
    trace.clear();
    run(4992, 4995);
    press(4996);
    expect("your own click is used", trace, "PASS@4996 ");

    puts("Rescue: column gap, the fall into the pit is 40+ ticks away (v3.7.4)");
    fresh();
    buf.autoNormalRuns = true;
    rule = [](int at, int, bool, int delay) {
        ghost.m_isOnGround = at >= 0;
        if (at < 0) {                                       // walk off the edge after 4996,
            buf.leftGroundTick = 4997 - tickCount - offset; // hit the pit spikes at 5040
            return 5040 - tickCount - offset;
        }
        if (at < 4975) return -1;                           // earlier jumps are fine (arming click)
        return (at >= 4990 && at <= 4996) ? -1 : delay + 3; // the jump reaches the next column
    };
    press(4970);   // arms rescue: no crash in reach yet, passes
    lift(4971);
    trace.clear();
    run(4990, 5000);
    expect("jumps at 4995, one tick before the last chance", trace.substr(0, 24), "PRESS@4995 RELEASE@4996 ");
    fresh();
    buf.autoNormalRuns = true;
    rule = [](int at, int, bool, int delay) {
        ghost.m_isOnGround = at >= 0;
        if (at < 0) { buf.touchedOrb = true; buf.leftGroundTick = 4997 - tickCount - offset; return 5040 - tickCount - offset; }
        if (at < 4975) return -1;
        return (at >= 4990 && at <= 4996) ? -1 : delay + 3;
    };
    press(4970);
    lift(4971);
    trace.clear();
    run(4990, 5000);
    expect("an orb on the way down: leaves it to you", trace, "");
    fresh();
    buf.autoNormalRuns = true;
    rule = [](int at, int, bool, int delay) {
        if (at < 0) return 5040 - tickCount - offset;
        if (at < 4975) return -1;
        bool early = at >= 4990 && at <= 4996, late = at >= 5020 && at <= 5025;  // two ways through
        return (early || late) ? -1 : delay + 3;
    };
    press(4970);
    lift(4971);
    trace.clear();
    run(4990, 5030);
    expect("spike on flat ground, 2 ways through: 1 tick before the end of the last one", trace.substr(0, 24), "PRESS@5024 RELEASE@5025 ");
    buf.autoNormalRuns = false;

    puts("Spam (v3.7.5): a click waiting behind a held-back one counts from its turn");
    fresh();
    rule = [](int at, int, bool, int delay) {
        if (at < 0) return 400;
        if (at == 8010) return -1;                  // the first click's only safe tick
        if (at >= 8025 && at <= 8030) return -1;    // the second: after the first hop lands
        return delay + 3;                           // a tap mid-air does nothing: crash
    };
    press(8000);
    lift(8002);
    press(8004);
    lift(8005);
    run(8006, 8040);
    expect("second click waits for the landing (was: fired mid-air at 8021)", trace, "PRESS@8010 RELEASE@8012 PRESS@8025 RELEASE@8026 ");

    puts("Spam (v3.7.5): fast clicks get the earliest verified tick, slow ones the middle");
    fresh();
    rule = [](int at, int, bool, int delay) {
        if (at < 0) return 400;
        bool w1 = at >= 9010 && at <= 9014, w2 = at >= 9040 && at <= 9044;
        return (w1 || w2) ? -1 : delay + 3;
    };
    press(9000);
    lift(9001);
    run(9002, 9029);
    press(9030);    // 30 ticks after the last click: spam
    lift(9031);
    run(9032, 9050);
    expect("isolated click centered, spam click earliest", trace, "PRESS@9012 RELEASE@9013 PRESS@9040 RELEASE@9041 ");

    puts("Rescue (v3.7.5): your press after landing is your next jump, not the late copy");
    fresh();
    buf.autoNormalRuns = true;
    press(4980);
    lift(4981);
    rule = [](int at, int, bool, int delay) {
        if (at < 0) return (tickCount < 5004 ? 5005 : 5030) - tickCount - offset;
        return (at <= 5003 || at >= 5012) ? -1 : delay + 3;
    };
    onTick = [](int t) { player.m_isOnGround = t < 5003 || t >= 5011; };  // auto jump in the air 5003-5010
    trace.clear();
    run(4990, 5011);
    press(5012);
    expect("auto jump, then your landed press goes through (was: swallowed)", trace, "PRESS@5002 RELEASE@5003 PASS@5012 ");

    puts("Rescue (v3.7.5): a matched press held through the landing jumps again when safe");
    fresh();
    buf.autoNormalRuns = true;
    press(4980);
    lift(4981);
    rule = [](int at, int, bool, int delay) {
        if (at < 0) return (tickCount < 5004 ? 5005 : 5030) - tickCount - offset;
        return (at <= 5003 || at >= 5011) ? -1 : delay + 3;
    };
    onTick = [](int t) { player.m_isOnGround = t < 5003 || t >= 5011; };
    trace.clear();
    run(4990, 5003);
    press(5004);    // late copy of the auto jump, in the air: absorbed, still held
    run(5005, 5014);
    expect("absorbed in the air, then the held key re-jumps on landing", trace, "PRESS@5002 RELEASE@5003 PRESS@5011 ");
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
