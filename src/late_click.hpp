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

// v4.30: 16 / 20 ticks and 48 / 60 units, from 8 / 12 and 30 / 45. On Dec 30, 299 late wave and ship clicks tried all
// 8 moments and 52 others all 12. With the trail and icon closing the gap smoothly the bigger moves can be used.
constexpr int LATE_MAX_TICKS = 16;      // wave and ship: 4 frames at 60 fps
constexpr int LATE_MAX_CLICK = 20;      // every other mode: 5 frames
constexpr float LATE_MAX_SHIFT = 60.f;  // 2 blocks
constexpr float LATE_MAX_SHIFT_WAVE = 48.f;
constexpr int LATE_NEAR_TICKS = 8;      // a wave turn that makes it but doesn't last
constexpr float LATE_NEAR_SHIFT = 30.f;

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
