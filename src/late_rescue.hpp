#pragma once
// v4.22 Late rescue: WHEN to make a late click for you, and what your own late click does then.
// No Geode or game types here, so tests/late_rescue_test.cpp plays it against small toy levels.
//
// The idea: as long as some input of yours in the next ticks still makes it, nothing happens. The plan
// is the LAST tick an input still helps. If you haven't made it by then, it's made for you there, and
// your own one, coming a few ticks later, is skipped (it's already done). It only stands in for a late
// click: if yours never comes, no second one is made until you do something yourself.
#include <algorithm>
#include <cstdlib>

namespace basu {

struct LateTune {
    int window = 60;    // how far ahead a crash is looked for (ticks)
    int look = 6;       // nothing ahead: look again after this many ticks
    int fine = 10;      // this close to the crash every tick is tried, further away every `step`
    int step = 2;
    int nearTicks = 10; // a full save this close before the last half-save is preferred
    int margin = 1;     // made this many ticks before the last one that works, if that works too
    int copy = 20;      // your press this soon after it is your late copy of it
    int giveBack = 24;  // no input of yours by then: the game goes back to what you're holding
};

struct LateRescue {
    enum class Input {
        Normal,       // decided as usual
        Skip,         // already done for you
        SkipAndHold,  // already done; its planned release is dropped, it stays held as long as you hold
        LetGoFirst,   // a new click of yours while the made one is still held: let go, then as usual
        PassRelease,  // your release ends the made press
    };

    // an input made for you
    bool active = false;
    bool tap = false;     // a press with its own release (cube-like); else a turn (wave, ship, dash)
    bool copied = false;  // your late press came after its release: skipped while you hold it
    int at = 0;
    int copiedAt = 0;
    bool locked = false;  // the last one was never followed by an input of yours

    // the plan for the crash ahead
    int nextLook = 0;
    int crashAt = -1;
    int actAt = -1;
    int cursor = -1;
    int halfAt = -1;
    int stuck = 0;
    int hopeless = 0;

    void forgetPlan(int next) {
        nextLook = next;
        crashAt = actAt = cursor = halfAt = -1;
        stuck = 0;
    }

    void reset(int now) {
        *this = {};
        nextLook = now;
    }

    // any input you really make: a new plan, and it may help again
    void yours(int now) {
        locked = false;
        hopeless = 0;
        forgetPlan(now);
    }

    // World: int idle(int window)  ticks until you crash doing nothing, >= window: none, -1: out of time
    //        int makes(int delay, int crashIn)  your input `delay` ticks from now: 2 makes it, 1 lives
    //                                           clearly longer than doing nothing, 0 doesn't, -1 out of time
    //        bool time()           time left this tick
    // true: make the input now
    template <class World>
    bool step(int now, LateTune const& t, World&& w) {
        if (active || locked) {
            return false;
        }
        if (crashAt < 0) {
            if (now < nextLook) {
                return false;
            }
            int c = w.idle(t.window);
            if (c < 0) {
                nextLook = now + 2;
                return false;
            }
            if (c >= t.window) {
                hopeless = 0;
                nextLook = now + t.look;
                return false;
            }
            crashAt = now + c;
            cursor = crashAt - 1;
        }
        if (now > crashAt + 1) {
            forgetPlan(now + t.look);  // you're past it: that forecast was off
            return false;
        }
        while (actAt < 0) {
            if (halfAt >= 0 && cursor < halfAt - t.nearTicks) {
                actAt = halfAt;
                break;
            }
            if (cursor < now) {
                if (halfAt >= 0) {
                    actAt = halfAt;
                    break;
                }
                ++hopeless;  // nothing helps from here: looked at again, less and less often
                forgetPlan(now + t.look * std::min(hopeless, 4));
                return false;
            }
            if (!w.time()) {
                return false;  // goes on next tick
            }
            int r = w.makes(cursor - now, crashAt - now);
            if (r < 0) {
                if (++stuck < 2) {
                    return false;
                }
                r = 0;  // too slow to tell twice: not counted on
            }
            stuck = 0;
            if (r == 2) {
                actAt = cursor;
                break;
            }
            if (r == 1 && halfAt < 0) {
                halfAt = cursor;
            }
            cursor -= crashAt - cursor < t.fine || halfAt >= 0 ? 1 : t.step;
        }
        if (now < actAt - t.margin) {
            return false;
        }
        // the moment: checked again from where you really are
        int crashIn = crashAt - now;
        int reach = std::max(1, std::min(t.window, crashIn + 3));
        int c = w.idle(reach);
        // (a window cut since the plan was made may not reach the crash: then it can't disagree)
        if (c >= 0 && (c < reach ? std::abs(c - crashIn) > 1 : crashIn < reach)) {
            forgetPlan(now + 1);  // the crash isn't where it was: the plan is off
            return false;
        }
        int r = c < 0 ? -1 : w.makes(0, crashIn);
        if (r > 0) {
            return true;
        }
        if (r < 0) {
            return now >= actAt;  // no time to check: the plan was made with the same forecasts
        }
        if (now < actAt) {
            return false;  // one tick early doesn't work: the planned tick itself does
        }
        forgetPlan(now + 1);
        return false;
    }

    void made(int now, bool isTap) {
        forgetPlan(now);
        active = true;
        tap = isTap;
        copied = false;
        at = now;
    }

    // your own input while one made for you is out. `applied`: the game has the button down now.
    // `holds`: this mode does something with a held button (a cube re-jumps, a UFO doesn't).
    // `keepRelease`: the planned release stays (robot: its hold is the jump's height).
    Input input(bool down, bool applied, int now, LateTune const& t, bool keepRelease) {
        if (!active) {
            return Input::Normal;
        }
        if (!tap) {
            active = false;
            return down == applied ? Input::Skip : Input::Normal;
        }
        if (down) {
            if (now - at > t.copy || copied) {
                active = false;
                return applied ? Input::LetGoFirst : Input::Normal;
            }
            if (applied && !keepRelease) {
                active = false;
                return Input::SkipAndHold;
            }
            copied = true;
            copiedAt = now;
            return Input::Skip;
        }
        bool was = applied;
        active = false;
        return was && !keepRelease ? Input::PassRelease : Input::Skip;
    }

    // every tick while it's out. true: over; the game goes back to exactly what you're holding
    bool upkeep(int now, bool real, bool applied, bool releaseWaiting, LateTune const& t, bool holds) {
        if (!active) {
            return false;
        }
        if (!tap) {
            if (real == applied) {
                active = false;
                return true;
            }
            if (now - at >= t.giveBack) {
                active = false;
                locked = true;
                return true;
            }
            return false;
        }
        if (copied) {
            // you're still holding your late press after the made one ended: a held cube jumps again
            if (!applied && holds && now - copiedAt > 16) {
                active = false;
                return true;
            }
            return false;
        }
        if (applied && !releaseWaiting) {
            active = false;  // its release got lost (a mode change dropped the queue)
            locked = true;
            return true;
        }
        if (!applied && now - at > std::max(t.copy, t.giveBack)) {
            active = false;
            locked = true;
            return true;
        }
        return false;
    }
};

}  // namespace basu
