#pragma once
// v4.23 Late clicks: which earlier moments your own click may count from.
// No Geode or game types here, so tests/late_click_test.cpp plays it against small toy levels.
//
// Nothing is ever clicked for you. Only a click you made, that crashes as you made it and that no later
// timing saves, is looked at. Then the last ticks are played again with that click a tick earlier, then
// two, ... and the first one that makes it is where you go on from. If none does, nothing is touched.
namespace basu {

struct LateStep {
    int tick = 0;       // the state at the start of this tick, before its input
    bool held = false;  // the game had the button down
    int kind = 0;       // mode, size and gravity
    float speed = 0.f;
    int orbs = 0;       // orbs you had used by then
    bool dash = false;
};

// v4.30 doubled these. v4.31: the wave has its old ones back. Of the 16 late wave clicks on Dec 31 that moved you
// more than 30 units, 12 died within 60 ticks anyway, and they were the ones you saw most. The others keep the longer
// time: a ship is moved 7 units at most in it.
constexpr int LATE_MAX_WAVE = 8;        // 2 frames at 60 fps
constexpr int LATE_MAX_SHIP = 16;       // 4 frames
constexpr int LATE_MAX_CLICK = 20;      // every other mode: 5 frames
constexpr float LATE_MAX_SHIFT = 45.f;  // 1.5 blocks
constexpr float LATE_MAX_SHIFT_WAVE = 30.f;

// steps[0] is the newest. The next earlier moment from index `from` on, or -1. It stops at anything that
// makes the past a different situation: an input of yours, a portal, an orb, a dash, a respawn.
template <class Steps>
int lateNext(Steps const& steps, int count, int clickTick, bool down, int from, int maxBack) {
    int first = 0;
    while (first < count && steps[first].tick > clickTick) {
        ++first;
    }
    for (int i = first; i < count; ++i) {
        auto const& s = steps[i];
        if (clickTick - s.tick >= maxBack || s.held == down || s.dash) {
            return -1;
        }
        auto const& n = steps[first];
        if (s.tick != n.tick - (i - first) || s.kind != n.kind || s.speed != n.speed || s.orbs != n.orbs) {
            return -1;
        }
        if (i >= from) {
            return i;
        }
    }
    return -1;
}

}  // namespace basu
