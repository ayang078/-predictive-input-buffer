#pragma once
// v4.28 how long you hold each wave turn, by place.
// No Geode or game types here, so tests/turn_memory_test.cpp can check it.
//
// A wave turn is nearly always "safe if you turn again within N ticks". Whether that's any good depends on
// you: at some spots you hold 12 ticks, at others 40. In the Dec 28 logs, when the last times at the same
// place were all longer than N, 84 of 119 of those turns ended in a crash; when one was shorter, 20 of 148.
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace basu {

// v4.28 a turn that lasts only a moment, made by someone who isn't tapping. `gap`: ticks between your last two
// inputs. In the Dec 28 logs (1,508 wave turns): 16 ticks or less and not tapping, 214 of 253 ended in a crash;
// up to 24, where a turn within 8 ticks of it lasted much longer, 59 of 60. It clips a corner: Sonic Wave
// Infinity 38.25%, presses at x 21688-21691 last 13-15 ticks, one at 21696 lasts 53.
// Returns how long another timing has to last to be the one you meant, 0: leave this one.
constexpr int SHORT_TURN = 24;
constexpr int clipsCorner(int lasts, int gap, int tick = 1) {
    if (lasts > SHORT_TURN * tick || gap < lasts) {
        return 0;
    }
    return lasts + (lasts <= 16 * tick ? 12 : 16) * tick;
}

class TurnMemory {
public:
    static constexpr float NEAR_X = 24.f;
    static constexpr float NEAR_Y = 40.f;
    static constexpr int LAST = 3;     // the latest times that count
    static constexpr int KEEP = 24;    // per 24 units of level
    static constexpr int CLOSE = 8;    // ticks: a crash clearly before N says nothing about N

    // your input. `since`: ticks since the one before it, which ends there
    void input(bool wave, bool down, float x, float y, int since) {
        finish(since, false);
        if (wave) {
            open = true;
            now = { down, false, 0, x, y };
        }
    }
    void died(int since) { finish(since, true); }
    void drop() { open = false; }  // a respawn, a new level
    void clear() {
        open = false;
        holds.clear();
    }

    // This turn needs your next one within `need` ticks. 0: you do that here, or it isn't known. Otherwise
    // how long it should last by itself, going by your last times here.
    int wanted(bool down, float x, float y, int need) const {
        int found = 0, shortest = -1, longest = 0;
        Hold const* last[LAST] = {};
        int slot = slotOf(x);
        // newest first, over the three slots around you
        std::vector<Hold const*> around;
        for (int s = slot - 1; s <= slot + 1; ++s) {
            if (auto it = holds.find(s); it != holds.end()) {
                for (auto const& h : it->second) {
                    if (h.down == down && std::abs(h.x - x) <= NEAR_X && std::abs(h.y - y) <= NEAR_Y &&
                        !(h.died && h.length < need - CLOSE)) {
                        around.push_back(&h);
                    }
                }
            }
        }
        std::sort(around.begin(), around.end(), [](Hold const* a, Hold const* b) { return a->order > b->order; });
        for (auto const* h : around) {
            if (found < LAST) {
                last[found++] = h;
            }
        }
        if (found == 0) {
            return 0;
        }
        for (int i = 0; i < found; ++i) {
            if (last[i]->died) {
                longest = std::max(longest, last[i]->length);
            }
            else if (last[i]->length < need) {
                return 0;  // you've turned in time here
            }
            else {
                shortest = shortest < 0 ? last[i]->length : std::min(shortest, last[i]->length);
            }
        }
        // (a hold that ended in a crash only says "at least that long")
        int want = shortest >= 0 ? shortest + 2 : longest + 10;
        return std::max(want, need + CLOSE);
    }

private:
    struct Hold {
        bool down = false;
        bool died = false;
        int length = 0;
        float x = 0.f, y = 0.f;
        long order = 0;
    };

    static int slotOf(float x) { return static_cast<int>(std::floor(x / NEAR_X)); }

    void finish(int since, bool died) {
        if (!open) {
            return;
        }
        open = false;
        if (since < 0 || since >= 900) {
            return;
        }
        now.length = since;
        now.died = died;
        now.order = ++count;
        auto& list = holds[slotOf(now.x)];
        if (static_cast<int>(list.size()) >= KEEP) {
            list.erase(list.begin());
        }
        list.push_back(now);
    }

    bool open = false;
    Hold now;
    long count = 0;
    std::unordered_map<int, std::vector<Hold>> holds;
};

}  // namespace basu
