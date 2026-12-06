// Logic test for src/wide.inc: the real Wide / Rescue / Straight-fly guard code compiled
// against stand-in game objects and a scripted predictor (simulate / simulateOrbs).
//   g++ -std=c++20 -O1 -o wide_harness tests/wide_harness.cpp && ./wide_harness
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>
#include <string>

struct CCPoint { float x = 0, y = 0; };
struct CCRect { float midY = 0; float getMidY() const { return midY; } };
struct PlayerObject {
    bool m_isDead = false, m_isShip = false, m_isBird = false, m_isBall = false, m_isDart = false, m_isRobot = false,
         m_isSpider = false, m_isSwing = false, m_isDashing = false, m_isOnGround = true, m_isUpsideDown = false;
    CCPoint getPosition() const { return {}; }
    float getPositionY() const { return 0; }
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
    bool extendFalls = false;
    int simExtra = 0, switchTick = -1, turnDir = 0, turnTick = -1;
    bool captureKiller = false, killerSeen = false;
    int killerType = -1;
    CCRect killerRect, ghostDeathRect;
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
PlayerObject player, ghost;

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
// Ship world: a point ship between a floor and a ceiling (spikes) that change along the run.
// Holding pushes it up (0.35 per tick, at most 3.5 per tick), letting go pulls it down the same.
struct ShipWorld {
    bool on = false;
    float y = 0, vy = 0;
    std::function<float(int)> floor, ceil;  // by absolute tick
    int crashes = 0, firstCrash = -1, guardActs = 0;
    bool flipped = false;
    int lastHandBack = -100, regrabs = 0;  // guard grabbing again within 3 ticks of handing back
    int physicalTick = -100000, priorityViolations = 0, trials = 0;
} ship;
constexpr float SHIP_ACC = 0.35f, SHIP_MAX = 3.5f;
void shipStep(float& y, float& vy, bool held) {
    bool up = held != ship.flipped;  // flipped gravity: holding pushes down
    vy = std::clamp(vy + (up ? SHIP_ACC : -SHIP_ACC), -SHIP_MAX, SHIP_MAX);
    y += vy;
}
int shipSimulate(int delay, bool down, int horizon, SimEnd* end) {
    ++ship.trials;
    float y = ship.y, vy = ship.vy;
    bool held = buf.appliedInput;
    buf.turnTick = -1;
    int total = delay + horizon;
    for (int t = 0; t < total; ++t) {
        if (!buf.skipPress && t >= delay) held = down;
        float before = y;
        shipStep(y, vy, held);
        if (buf.turnDir && buf.turnTick < 0 && t >= delay && (y - before) * buf.turnDir > 0.01f) buf.turnTick = t;
        int at = tickCount + offset + t;
        if (y <= ship.floor(at) || y >= ship.ceil(at)) {
            buf.ghostDied = true;
            if (buf.captureKiller && !buf.killerSeen) {
                buf.killerSeen = true;
                buf.killerType = 0;
                buf.ghostDeathRect.midY = y;
                buf.killerRect.midY = y <= ship.floor(at) ? ship.floor(at) - 10 : ship.ceil(at) + 10;
            }
            buf.simTick = t;
            if (t < delay) {
                *end = SimEnd::StopSearch;
                return 0;
            }
            return t - delay;
        }
    }
    buf.simTick = total - 1;
    return horizon;
}

int nextSpike = 0;  // a run whose landing doesn't count runs on into this (forecast tick)
int simulate(PlayLayer*, PlayerObject*, PlayerObject*, bool, int delay, bool down, int horizon, int releaseAfter, int, SimEnd* end) {
    *end = SimEnd::Ok;
    buf.ghostDied = false;
    buf.simExtra = 0;
    buf.ghostSwitched = false;
    buf.switchTick = -1;
    buf.leftGroundTick = -1;
    if (ship.on) return shipSimulate(delay, down, horizon, end);
    int absPress = buf.skipPress ? -1 : tickCount + offset + delay;
    int death = rule(absPress, releaseAfter, down, delay);
    int total = delay + horizon + buf.simExtra;
    if (death <= -2) {
        // landed at forecast tick L: counts when past the cube goal, else runs on into the next spike
        int landed = -2 - death;
        if (buf.landingGoal < 0 || landed >= buf.landingGoal) {
            buf.simTick = landed;
            ghost.m_isOnGround = true;
            return horizon;
        }
        death = nextSpike;
    }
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

GJGameLevel level;
PlayLayer layer;
std::function<void(int)> onTick;  // per-tick scenery (on/off the ground)

void fresh() {
    wideForget();
    wide::st = wide::State{};
    trace.clear();
    buf.appliedInput = buf.realInput = false;
    buf.isPlayer1 = true;
    player = PlayerObject{};
    onTick = nullptr;
    ship = ShipWorld{};
}
// Both native routes deliver this edge; only 2 means Wide consumed it.
void shipKey(bool down) {
    ship.physicalTick = tickCount;
    if (wide::input(&layer, down, true) != 2) buf.appliedInput = buf.realInput = down;
    else ++ship.priorityViolations;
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
        bool before = buf.appliedInput;
        bool wasBlocked = wide::st.shipBlocked;
        auto traceLen = trace.size();
        wide::step(&layer);
        if (ship.on) {
            if (trace.size() != traceLen && buf.appliedInput != before) {
                ++ship.guardActs;
                if (t - ship.physicalTick <= 1) ++ship.priorityViolations;
            }
            if (wasBlocked && !wide::st.shipBlocked && buf.appliedInput != before) ship.lastHandBack = t;
            if (!wasBlocked && wide::st.shipBlocked) {
                if (t - ship.lastHandBack <= 3) ++ship.regrabs;
            }
            shipStep(ship.y, ship.vy, buf.appliedInput);
            if (ship.y <= ship.floor(t) || ship.y >= ship.ceil(t)) {
                if (ship.firstCrash < 0) ship.firstCrash = t;
                ++ship.crashes;
                ship.y = (ship.floor(t) + ship.ceil(t)) / 2;  // put it back to keep counting
                ship.vy = 0;
            }
        }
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

    puts("Alternate jump channel: preserve the native edge while Wide owns the tick");
    fresh();
    int alternateTrials = 0;
    rule = [&](int at, int, bool, int delay) {
        ++alternateTrials;
        if (at < 0 || at >= 2110) return -1;
        return delay + 3;  // another timing would be preferred if this edge were buffered
    };
    run(2100, 2100);
    tickCount = 2101;
    int altDown = wide::input(&layer, true, false);
    run(2102, 2103);
    bool altHeld = wide::st.physical && buf.appliedInput && !buf.isPlayer1;
    tickCount = 2104;
    int altUp = wide::input(&layer, false, false);
    run(2105, 2108);
    expect("alternate press and release use the straight-through route", std::to_string(altDown) + std::to_string(altUp), "11");
    expect("Wide neither erases the hold nor forecasts or replays the alternate tap",
        std::to_string(altHeld && !wide::st.physical && !buf.appliedInput && !buf.isPlayer1 && trace.empty() && !alternateTrials), "1");
    for (bool twoPlayer : { false, true }) {
        fresh();
        level.m_twoPlayerMode = twoPlayer;
        layer.m_gameState.m_isDualMode = !twoPlayer;
        int down = wide::input(&layer, true, false);
        int up = wide::input(&layer, false, false);
        expect(twoPlayer ? "true two-player alternate channel is untouched" : "dual alternate channel is untouched",
            std::to_string(down) + std::to_string(up) + std::to_string(wide::st.physical || !buf.isPlayer1), "000");
    }
    level.m_twoPlayerMode = layer.m_gameState.m_isDualMode = false;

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
    fresh();
    buf.autoNormalRuns = true;
    rule = [](int at, int, bool, int delay) {
        if (at < 0) return (tickCount < 5004 ? 5005 : 5030) - tickCount - offset;
        return (at <= 5003 || at >= 5006) ? -1 : delay + 3;
    };
    onTick = [](int t) { player.m_isOnGround = t < 5003 || t >= 5011; };
    press(4980);
    lift(4981);
    trace.clear();
    run(4990, 5006);
    press(5006); // A new click four ticks after Rescue, still airborne.
    lift(5007);
    expect("Rescue does not eat a fresh airborne tap outside the duplicate window", trace,
        "PRESS@5002 RELEASE@5003 PASS@5006 RAW-RELEASE@5007 ");
    buf.autoNormalRuns = false;

    puts("Elevated columns (v3.7.6): the fall takes longer than the forecast");
    fresh();
    nextSpike = 80;  // after landing on the next column, the following spike needs your next click
    rule = [](int at, int, bool, int delay) {
        int rel = at - tickCount - offset;
        if (at < 0) {                                       // walk off at 2030, fall, hit the bottom at 2140
            buf.leftGroundTick = 2030 - tickCount - offset;
            ghost.m_isOnGround = false;
            buf.simExtra = 60;                              // found by going on through the fall
            return 2140 - tickCount - offset;
        }
        if (at >= 2010 && at <= 2016) return -2 - (rel + 40);  // lands on the next column
        buf.simExtra = 40;                                  // falls short / walks off: crash in the pit
        return rel + 70;
    };
    press(2000);
    lift(2001);
    run(2002, 2020);
    expect("early click goes to the middle of the reaching timings", trace, "PRESS@2012 RELEASE@2013 ");
    nextSpike = 0;

    puts("Mode portals (v3.7.6): reaching the portal alive is a success");
    fresh();
    rule = [](int at, int, bool, int delay) {
        int rel = at - tickCount - offset;
        if (at >= 0 && at < 3005) return rel + 10;          // too early: into a spike before the portal
        buf.ghostSwitched = true;                           // reaches the ship portal at 3061 alive,
        buf.switchTick = 3061 - tickCount - offset;         // then (no input in ship mode) falls
        return 3076 - tickCount - offset;
    };
    press(3000);
    lift(3001);
    run(3002, 3010);
    expect("early click moved to a timing that reaches the portal (was: passed as is)", trace, "PRESS@3007 RELEASE@3008 ");
    fresh();
    rule = [](int at, int, bool, int delay) {
        if (at >= 0) return -1;
        buf.ghostSwitched = true;                           // the portal comes before your press could act
        buf.switchTick = 0;
        return 5;
    };
    press(3100);
    expect("portal taken before the press: hands off", trace, "PASS@3100 ");

    puts("Straight-fly guard (v3.7.6): flights through a simulated ship world");
    auto flight = [](const char* what, float lo, float hi, std::function<float(int)> ceilAt, std::function<bool(int)> holding,
                      bool arm, int ticks, bool expectSafe, int maxActs, float startY = NAN,
                      std::function<float(int)> floorAt = nullptr, bool flipped = false, bool rapid = false) {
        fresh();
        player.m_isShip = true;
        ship.on = true;
        ship.y = std::isnan(startY) ? (lo + std::min(hi, 200.f)) / 2 : startY;
        ship.floor = floorAt ? floorAt : [lo](int) { return lo; };
        ship.ceil = ceilAt ? ceilAt : [hi](int) { return hi; };
        player.m_isUpsideDown = flipped;
        ship.flipped = flipped;
        tickCount = 10000;
        offset = 0;
        if (arm) { shipKey(true); shipKey(false); }
        bool key = false;
        onTick = [&](int t) {
            bool want = holding(t);
            if (want != key) { key = want; shipKey(want); }
        };
        run(10001, 10000 + ticks);
        char got[96];
        snprintf(got, sizeof got, "crashes %d, guard acts %d, flip-flops %d", ship.crashes, ship.guardActs, ship.regrabs);
        bool ok = (rapid || (expectSafe ? ship.crashes == 0 : ship.crashes > 0)) && ship.guardActs <= maxActs &&
            ship.regrabs == 0 && ship.priorityViolations == 0;
        fails += !ok;
        printf("  %-4s %-60s %s\n", ok ? "ok" : "FAIL", what, got);
    };
    auto always = [](bool v) { return std::function<bool(int)>([v](int) { return v; }); };
    // 40-unit corridor of spikes: the ship needs ~17 units to stop from full speed
    flight("corridor, you hold the whole time: hugs the ceiling", 0, 40, nullptr, always(true), true, 600, true, 1000);
    flight("corridor, you let go the whole time: hugs the floor", 0, 40, nullptr, always(false), true, 600, true, 1000);
    flight("corridor, random taps keep physical priority", 0, 40, nullptr, [](int t) { return ((t * 2654435761u) >> 7) % 3 == 0; },
        true, 600, true, 1000, NAN, nullptr, false, true);
    flight("corridor, slow taps (12 on, 12 off)", 0, 40, nullptr, [](int t) { return (t / 12) % 2 == 0; }, true, 600, true, 1000);
    flight("tight 25-unit corridor, you hold", 0, 25, nullptr, always(true), true, 600, true, 1000);
    // open air: your own flying is never touched
    flight("open air, long holds and drops: guard never acts", -2000, 2000, nullptr, [](int t) { return (t / 60) % 2 == 0; }, true, 480,
        true, 0);
    // big move: a low ceiling slab appears ahead while you hold upward
    // big move: you hold up under a ceiling at 70 that steps down to 35 ahead
    flight("ceiling steps down ahead while you hold: drops under it in time", 0, 0,
        [](int t) { return t < 10150 ? 70.f : 35.f; }, always(true), true, 400, true, 1000, 10.f);
    flight("same, ceiling steps back up: your hold climbs again", 0, 0,
        [](int t) { return (t >= 10150 && t < 10250) ? 35.f : 70.f; }, always(true), true, 400, true, 1000, 10.f);
    // never pressed this attempt: it doesn't press for you
    flight("never pressed this attempt: no pressing for you", 0, 40, nullptr, always(false), false, 200, false, 0);
    // v3.7.7: your own flying with room to correct is never touched
    flight("open ship part: you hold into a ceiling, lots of room below: yours", -2000, 40, nullptr, always(true), true, 200, false, 0,
        0.f);
    // a player who reacts in time: where the ship would stop if you switched now (speed^2 / 2a)
    auto stopAt = []() { return ship.y + (ship.vy > 0 ? 1.f : -1.f) * ship.vy * ship.vy / (2 * SHIP_ACC); };
    {
        fresh();
        player.m_isShip = true;
        ship.on = true;
        ship.y = 100;
        ship.floor = [](int) { return 0.f; };
        ship.ceil = [](int) { return 200.f; };
        tickCount = 12500;
        offset = 0;
        shipKey(true);
        shipKey(false);
        bool key = false;
        onTick = [&](int t) {  // big ups and downs between 40 and 160
            bool want = key;
            if (!key && stopAt() < 40) want = true;
            if (key && stopAt() > 160) want = false;
            if (want != key) { key = want; shipKey(want); }
        };
        run(12501, 13100);
        char got[96];
        snprintf(got, sizeof got, "crashes %d, guard acts %d", ship.crashes, ship.guardActs);
        bool ok = ship.crashes == 0 && ship.guardActs == 0;
        fails += !ok;
        printf("  %-4s %-60s %s\n", ok ? "ok" : "FAIL", "wide section (200 units), your own big moves: never touched", got);
    }
    {
        // a clean player in a 40-unit corridor: switches when the ship would stop 6 units off a wall
        fresh();
        player.m_isShip = true;
        ship.on = true;
        ship.y = 20;
        ship.floor = [](int) { return 0.f; };
        ship.ceil = [](int) { return 40.f; };
        tickCount = 13000;
        offset = 0;
        shipKey(true);
        shipKey(false);
        bool key = false;
        onTick = [&](int) {
            bool want = key;
            if (!key && ship.vy < 0 && stopAt() < 6) want = true;
            if (key && ship.vy > 0 && stopAt() > 34) want = false;
            if (want != key) { key = want; shipKey(want); }
        };
        run(13001, 13600);
        char got[96];
        snprintf(got, sizeof got, "crashes %d, guard acts %d", ship.crashes, ship.guardActs);
        bool ok = ship.crashes == 0 && ship.guardActs == 0;
        fails += !ok;
        printf("  %-4s %-60s %s\n", ok ? "ok" : "FAIL", "tight corridor flown cleanly by you: never touched", got);
    }
    // corridors that move
    auto slopeLo = [](int t) { return 0.6f * (t - 10000); };
    auto slopeHi = [](int t) { return 0.6f * (t - 10000) + 40.f; };
    flight("corridor sloping up, you hold", 0, 0, slopeHi, always(true), true, 400, true, 1000, 20.f, slopeLo);
    flight("corridor sloping up, you let go", 0, 0, slopeHi, always(false), true, 400, true, 1000, 20.f, slopeLo);
    auto downLo = [](int t) { return -0.6f * (t - 10000); };
    auto downHi = [](int t) { return -0.6f * (t - 10000) + 40.f; };
    flight("corridor sloping down, you hold", 0, 0, downHi, always(true), true, 400, true, 1000, 20.f, downLo);
    auto zigLo = [](int t) { int k = (t - 10000) % 160; return (k < 80 ? 0.5f * k : 0.5f * (160 - k)); };
    auto zigHi = [](int t) { int k = (t - 10000) % 160; return (k < 80 ? 0.5f * k : 0.5f * (160 - k)) + 40.f; };
    flight("zigzag corridor, random taps keep physical priority", 0, 0, zigHi, [](int t) { return ((t * 2246822519u) >> 9) % 2 == 0; },
        true, 640, true, 1000, 20.f, zigLo, false, true);
    flight("floor steps up ahead while you let go: climbs over in time", 0, 0, [](int) { return 70.f; }, always(false), true, 400, true,
        1000, 50.f, [](int t) { return t < 10150 ? 0.f : 35.f; });
    // flipped gravity: holding pushes down
    flight("flipped gravity corridor, you hold", 0, 40, nullptr, always(true), true, 600, true, 1000, NAN, nullptr, true);
    flight("flipped gravity corridor, random taps keep physical priority", 0, 40, nullptr,
        [](int t) { return ((t * 2654435761u) >> 7) % 3 == 0; }, true, 600, true, 1000, NAN, nullptr, true, true);
    // not single-player ship: left alone
    {
        fresh();
        player.m_isShip = true;
        layer.m_gameState.m_isDualMode = true;
        ship.on = true;
        ship.y = 30;
        ship.vy = 3.5f;
        ship.floor = [](int) { return 0.f; };
        ship.ceil = [](int) { return 40.f; };
        tickCount = 12000;
        shipKey(true);
        trace.clear();
        run(12001, 12010);
        expect("dual mode: guard stays out", trace, "");
        layer.m_gameState.m_isDualMode = false;
    }

    puts("Straight-fly guard: 60 random corridors (drift, steps, 25-55 units), random tapping");
    {
        int withGuard = 0, without = 0, acts = 0, violations = 0;
        for (int seed = 1; seed <= 60; ++seed) {
            for (int guard = 0; guard < 2; ++guard) {
                fresh();
                buf.shipGuard = guard;
                player.m_isShip = true;
                ship.on = true;
                // corridor: center drifts, height changes in steps every 40-110 ticks
                struct Seg { int from; float center, slope, height; };
                auto segs = std::make_shared<std::vector<Seg>>();
                unsigned r = seed * 2654435761u;
                auto rnd = [&r]() { r = r * 1664525u + 1013904223u; return (r >> 8) & 0xffff; };
                float c = 30;
                for (int t = 0; t < 700;) {
                    float h = 25 + rnd() % 31;
                    float sl = ((int)(rnd() % 9) - 4) * 0.15f;
                    segs->push_back({ t, c, sl, h });
                    int len = 40 + rnd() % 71;
                    c += sl * len;
                    t += len;
                }
                auto at = [segs](int t, bool top) {
                    int k = t - 10000;
                    Seg s = segs->front();
                    for (auto& x : *segs) if (x.from <= k) s = x;
                    float mid = s.center + s.slope * (k - s.from);
                    return top ? mid + s.height / 2 : mid - s.height / 2;
                };
                ship.floor = [at](int t) { return at(t, false); };
                ship.ceil = [at](int t) { return at(t, true); };
                ship.y = at(10000, false) + 10;
                tickCount = 10000;
                offset = 0;
                shipKey(true);
                shipKey(false);
                int rate = 2 + seed % 4;
                bool key = false;
                unsigned rr = seed * 40503u;
                onTick = [&](int t) {
                    rr = rr * 1103515245u + 12345u;
                    bool want = ((rr >> 10) % rate) == 0 ? !key : key;
                    if (want != key) { key = want; shipKey(want); }
                };
                run(10001, 10600);
                (guard ? withGuard : without) += ship.crashes;
                if (guard) acts += ship.guardActs;
                violations += ship.priorityViolations;
            }
        }
        buf.shipGuard = true;
        char got[96];
        snprintf(got, sizeof got, "crashes %d with guard, %d without (guard acts %d)", withGuard, without, acts);
        // A helper can improve the aggregate without replacing rapid physical inputs.
        bool ok = withGuard < without && acts > 0 && violations == 0;
        fails += !ok;
        printf("  %-4s %-60s %s\n", ok ? "ok" : "FAIL", "random straight flies: assistance with physical priority", got);
    }

    puts("Straight-fly guard: your key catching up hands control back");
    fresh();
    player.m_isShip = true;
    ship.on = true;
    ship.y = 10;
    ship.vy = 3.5f;
    ship.floor = [](int) { return 0.f; };
    ship.ceil = [](int) { return 40.f; };
    tickCount = 11000;
    shipKey(true);  // you hold, rushing at the ceiling
    run(11001, 11012);
    bool took = !buf.appliedInput && wide::st.shipBlocked;
    int r = wide::input(&layer, false, true);  // even when the game already has this state, deliver the real edge
    expect("guard let go, your release reaches the game and ends the override",
        std::to_string(took) + std::to_string(r) + std::to_string(wide::st.shipBlocked), "110");

    int beforeEdge = ship.trials;
    wide::step(&layer);
    ++tickCount;
    wide::step(&layer);
    expect("guard leaves the physical edge and following tick alone", std::to_string(ship.trials - beforeEdge), "0");
    ++tickCount;
    wide::step(&layer);
    expect("the next eligible ship tick can forecast again", std::to_string(ship.trials > beforeEdge), "1");

    fresh();
    player.m_isShip = true;
    tickCount = 11300;
    int alternateShip = wide::input(&layer, true, false);
    expect("guard tracks alternate ship input before it tries to take over",
        std::to_string(alternateShip == 1 && !buf.isPlayer1 && wide::st.physical &&
            wide::st.shipArmed && wide::st.lastShipEdge == tickCount), "1");

    printf("\n%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails != 0;
}
