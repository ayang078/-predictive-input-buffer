#include <algorithm>
#include <cassert>
#include <climits>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <utility>
#define say(...) (void)0
struct GameState { double m_levelTime = 0; };
struct Obj {};
struct PlayLayer { GameState m_gameState; Obj* m_startPosObject = nullptr; bool m_isPlatformer = false; };
struct PlayerObject { float x = 0; float getPositionX() const { return x; } };
struct { bool guideOn = true; } buf;
int tickCount = 0;
int st(int t) { return t; }
double physicsTps() { return 240.0; }
struct Guide {
    bool xd = false; double fps = 240.0;
    std::vector<std::pair<int, bool>> inputs; std::vector<std::pair<int, float>> fixes; int skipNoted = -1000;
} guideState;
#include "guide.inc"
int fails = 0;
void check(bool ok, char const* what, int got) { std::printf("%s %-60s %d\n", ok ? "ok  " : "FAIL", what, got); fails += !ok; }
int main() {
    PlayLayer L; PlayerObject P;
    auto at = [&](double steps) { L.m_gameState.m_levelTime = steps / 240.0; };
    guideState.inputs = { {100, true}, {104, false}, {140, true}, {143, false}, {300, true} };
    at(95);  check(guideDelay(&L, &P, true, 32) == 5, "bot presses 5 steps after you: +5", guideDelay(&L, &P, true, 32));
    at(100); check(guideDelay(&L, &P, true, 32) == 0, "bot presses now: 0", guideDelay(&L, &P, true, 32));
    at(102); check(guideDelay(&L, &P, true, 32) == 0, "2 late against the bot: 0 (not the next press)", guideDelay(&L, &P, true, 32));
    at(110); check(guideDelay(&L, &P, true, 32) == 30, "10 late (past the late window): next press +30", guideDelay(&L, &P, true, 32));
    at(110); check(guideDelay(&L, &P, true, 16) == -1, "next press beyond max delay: -1", guideDelay(&L, &P, true, 16));
    at(101); check(guideDelay(&L, &P, false, 32) == 3, "a release goes to the bot's release: +3", guideDelay(&L, &P, false, 32));
    at(138); check(guideDelay(&L, &P, true, 32) == 2, "between a past and a next press: nearest", guideDelay(&L, &P, true, 32));
    at(200); check(guideDelay(&L, &P, true, 48) == -1, "nothing within 48: -1", guideDelay(&L, &P, true, 48));
    guideState.xd = true;  // xdBot numbers frames from 1
    at(95);  check(guideDelay(&L, &P, true, 32) == 4, "xdBot frame 100 is step 99: +4", guideDelay(&L, &P, true, 32));
    guideState.xd = false;
    guideState.fps = 120.0;  // a 120 fps macro: frame 100 = step 200
    at(190); check(guideDelay(&L, &P, true, 32) == 10, "120 fps macro: frame 100 at step 200: +10", guideDelay(&L, &P, true, 32));
    guideState.fps = 240.0;
    guideState.fixes = { {0, 0.f}, {240, 311.58f} };  // the bot moved 311.58 units in the first second
    at(95); P.x = 95 * 311.58f / 240.f;
    check(guideDelay(&L, &P, true, 32) == 5, "position lines up: used", guideDelay(&L, &P, true, 32));
    P.x += 40.f;
    check(guideDelay(&L, &P, true, 32) == -1, "40 units off the bot's position: not used", guideDelay(&L, &P, true, 32));
    Obj sp; L.m_startPosObject = &sp; P.x -= 40.f;
    check(guideDelay(&L, &P, true, 32) == -1, "start position: not used", guideDelay(&L, &P, true, 32));
    std::printf(fails ? "FAILED\n" : "ALL PASSED\n");
    return fails;
}
