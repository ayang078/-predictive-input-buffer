// Cube landing rule test. Extract both actual helpers from src/main.cpp:
//   sed -n '/^inline bool landingAirReady/,/^}/p; /^inline bool landingDone/,/^}/p' src/main.cpp > tests/landing.inc
//   g++ -std=c++20 -o /tmp/lt tests/landing_test.cpp && /tmp/lt
#include <cstdio>
#include <string>
#include <vector>
#include "landing.inc"

// Mirrors the landing portion of simulate(), after its collision/death and
// portal/mode checks. Short local single-cube hops use two actual air ticks;
// ordinary forecasts keep six. No airtime is inferred from a teleport.
// ground[t] = on the ground at tick t; dies = tick of a crash (-1 none). Returns "safe@t" / "dies@t".
std::string run(std::vector<int> const& ground, int dies, int goal, bool oldRule,
                bool singleCube = true, bool shortHops = true, int ordinaryAir = 6, int shortAir = 2) {
    int air = 0, groundTicks = 0;
    for (int tick = 0; tick < static_cast<int>(ground.size()); ++tick) {
        if (tick == dies) return "dies@" + std::to_string(tick);
        if (!ground[tick]) { ++air; groundTicks = 0; continue; }
        if (!landingAirReady(air, shortHops ? goal : -1, singleCube, ordinaryAir, shortAir)) continue;
        bool done = oldRule ? (groundTicks > 2 && (goal < 0 || tick >= goal)) : landingDone(groundTicks, tick, goal, 2);
        if (done) return "safe@" + std::to_string(tick);
        ++groundTicks;
    }
    return "survived";
}
std::vector<int> path(int airUntil, int groundFor, int total) {
    std::vector<int> g(total, 0);
    for (int t = airUntil; t < airUntil + groundFor && t < total; ++t) g[t] = 1;
    return g;
}
int fails = 0;
void expect(char const* what, std::string const& got, std::string const& want) {
    bool ok = got == want;
    fails += !ok;
    std::printf("  %-4s %-62s %s\n", ok ? "ok" : "FAIL", what, got.c_str());
    if (!ok) std::printf("       expected: %s\n", want.c_str());
}
int main() {
    // idle crash at tick 10 -> goal 13. The jump lands on a one-tick block at 14, then the
    // next spike (which needs your NEXT click) is at 30.
    auto oneTick = path(14, 1, 60);
    expect("one-tick platform after the hazard (v3.6.8 rule): safe", run(oneTick, 30, 13, false), "safe@14");
    expect("same jump with the v3.7.2 rule: 'dies' at the next spike", run(oneTick, 30, 13, true), "dies@30");
    // back-to-back jumps: lands at 16 for 2 ticks, next jump needed at 18 (crash at 24)
    auto tight = path(16, 2, 60);
    expect("tight double jump: first hop counts on landing", run(tight, 24, 13, false), "safe@16");
    expect("tight double jump with the v3.7.2 rule", run(tight, 24, 13, true), "dies@24");
    // landing BEFORE the hazard point never counts
    auto early = path(11, 1, 60);
    expect("landing before the goal does not count", run(early, 30, 13, false), "dies@30");
    // A ceiling-bump hop can land before six air ticks. In 3.7.8 that check
    // rejected a valid current hop and continued into the next required click.
    for (int air = 2; air <= 5; ++air) {
        auto hop = path(air, 1, 60);
        auto label = std::to_string(air) + "-tick local headhitter hop ends on its landing";
        expect(label.c_str(), run(hop, 30, 2, false), "safe@" + std::to_string(air));
        expect("same short hop with 3.7.8 minimum is rejected",
               run(hop, 30, 2, false, true, false), "dies@30");
        expect("short local landing before hazard goal is rejected",
               run(hop, 30, air + 1, false), "dies@30");
    }
    auto hop = path(4, 1, 60);
    expect("short hop collides on landing: death wins", run(hop, 4, 2, false), "dies@4");
    expect("short hop lands exactly at its goal", run(hop, 30, 4, false), "safe@4");
    expect("zero-air grounded/teleport result is not a hop", run(path(0, 40, 60), 30, 0, false), "dies@30");
    expect("one-air-tick contact is not enough", run(path(1, 40, 60), 30, 0, false), "dies@30");
    expect("non-cube context retains six-air minimum", run(hop, 30, 2, false, false), "dies@30");
    expect("ordinary short hop still cannot finish early", run(hop, 30, -1, false), "dies@30");
    // st() scales the real-physics minimum; at 480 TPS four observed steps
    // represent the same airtime as two at 240 TPS.
    expect("scaled short minimum accepts four actual air steps",
           run(path(4, 1, 60), 30, 2, false, true, true, 12, 4), "safe@4");
    expect("scaled minimum rejects three actual air steps",
           run(path(3, 1, 60), 30, 2, false, true, true, 12, 4), "dies@30");
    // outside a local Wide check (goal -1) the native rule is unchanged: 4 ground ticks
    auto longGround = path(14, 10, 60);
    expect("normal buffer: still needs 4 ground ticks", run(longGround, -1, -1, false), "safe@17");
    expect("normal buffer: one-tick landing is not enough", run(oneTick, 30, -1, false), "dies@30");
    std::printf("\n%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails != 0;
}
