#include <algorithm>
#include <cassert>
#include <cstdio>
#include "../src/edge_order.hpp"

struct PlayLayer {};
struct PlayerObject {};
struct {
    bool checkManualWaveBounds = false, manualWaveExitedBounds = false, offscreenFill = false;
    bool captureKiller = false;
    int baseEscape = -1, baseCrash = -1;
} buf;
int st(int ticks) { return ticks; }
enum class SimEnd;
int simulateOrbs(PlayLayer*, PlayerObject*, PlayerObject*, bool, int, bool, int, int, int, SimEnd*);
#include "wave_score.inc"

int runs = 0;
bool waveTouchesWall = false;
int simulateOrbs(PlayLayer*, PlayerObject*, PlayerObject*, bool, int, bool, int, int nextEdge, int stopAt, SimEnd* end) {
    ++runs;
    *end = SimEnd::Ok;
    buf.manualWaveExitedBounds = waveTouchesWall && buf.checkManualWaveBounds &&
        basu::waveLeavesCorridor(89.f, 99.f, 90.f, 390.f);
    return nextEdge >= 0 ? stopAt : 14;
}

int main() {
    // A queued press/release/press must each reach a separate update, but an
    // existing gap longer than one tick is preserved.
    int release = basu::orderedWaveEdge(5, false, 5, true);
    assert(release == 6 && basu::orderedWaveEdge(5, true, release, false) == 7);
    assert(basu::orderedWaveEdge(12, false, 5, true) == 12);
    assert(basu::orderedWaveEdge(5, true, 5, true) == 5);
    assert(!basu::waveLeavesCorridor(100.f, 106.f, 90.f, 390.f));
    assert(basu::waveLeavesCorridor(386.f, 391.f, 90.f, 390.f));

    SimEnd end;
    waveTouchesWall = true;
    assert(waveScore(nullptr, nullptr, nullptr, false, 2, false, 50, 24, &end) == 14);
    assert(runs == 1 && !buf.checkManualWaveBounds);
    // Without known wall contact, keep the original next-turn scoring.
    waveTouchesWall = false;
    runs = 0;
    assert(waveScore(nullptr, nullptr, nullptr, false, 2, true, 50, 24, &end) == 50);
    assert(runs == 2);
    waveTouchesWall = true;
    runs = 0;
    assert(waveScore(nullptr, nullptr, nullptr, false, 0, false, 50, 24, &end) == 50);
    assert(runs == 2);
    std::puts("PASS wave edge ordering, known corridor rejection, and original current-input scoring");
}
