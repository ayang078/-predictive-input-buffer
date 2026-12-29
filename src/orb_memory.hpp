#pragma once
// v4.29 which orbs are decoys: what happened the times you used each orb, and the times you went past it.
// No Geode or game types here, so tests/orb_memory_test.cpp can check it.
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace basu {

class OrbMemory {
public:
    // one tick inside an orb without having used it
    void touched(void const* orb, int tick) {
        if (auto* w = find(orb)) {
            if (!w->used) {
                w->tick = tick;
            }
            return;
        }
        open.push_back({ orb, tick, false });
    }
    void used(void const* orb, int tick) {
        if (auto* w = find(orb)) {
            w->used = true;
            w->tick = tick;
            return;
        }
        open.push_back({ orb, tick, true });
    }
    // you're alive `live` ticks after it: it worked out
    void step(int tick, int live) {
        for (auto it = open.begin(); it != open.end();) {
            if (tick - it->tick >= live) {
                auto& n = notes[it->orb];
                ++(it->used ? n.lived : n.skipped);
                it = open.erase(it);
            }
            else {
                ++it;
            }
        }
    }
    void died() {
        for (auto const& w : open) {
            if (w.used) {
                ++notes[w.orb].died;
            }
        }
        open.clear();
    }
    void drop() { open.clear(); }  // a respawn
    void clear() {
        open.clear();
        notes.clear();
    }

    bool good(void const* orb) const {
        auto it = notes.find(orb);
        return it != notes.end() && it->second.lived > 0;
    }
    // Using it always killed you, and you've gone past it without using it and lived. Both, because the
    // first tries at a hard part die after the right orb too.
    bool decoy(void const* orb) const {
        auto it = notes.find(orb);
        return it != notes.end() && it->second.lived == 0 && it->second.died > 0 && it->second.skipped > 0;
    }
    bool idle() const { return open.empty(); }

private:
    struct Note {
        int lived = 0, died = 0, skipped = 0;
    };
    struct Watch {
        void const* orb;
        int tick;
        bool used;
    };
    Watch* find(void const* orb) {
        for (auto& w : open) {
            if (w.orb == orb) {
                return &w;
            }
        }
        return nullptr;
    }
    std::unordered_map<void const*, Note> notes;
    std::vector<Watch> open;
};

// v4.29 where something killed you, by how far along you were. A forecast that goes through the same place
// crashes there too, even when it can't see what's in the way (Kyouki 90.89%: 5 deaths on one saw, each
// forecast right about your path to within 0.0 units and flying straight through it).
struct KillSpot {
    void const* object = nullptr;
    double x = 0.0;                             // yours
    float reach = 6.f;                          // how far around that it counts
    float left = 0, right = 0, low = 0, high = 0;  // the object's box
    bool round = false;                         // a circle or a turned box: only as close as you really got
    float cx = 0, cy = 0, gap = 0;              // its middle, and from there to your box when you died
    int inside = 0;                             // ticks in a row you were in it and lived

    // you: middle and half size
    bool hits(double px, float py, float half) const {
        if (px < x - reach || px > x + reach) {
            return false;
        }
        float mx = static_cast<float>(px);
        if (round) {
            float dx = std::max(0.f, std::abs(mx - cx) - half), dy = std::max(0.f, std::abs(py - cy) - half);
            return dx * dx + dy * dy <= gap * gap;
        }
        float in = std::max(0.f, half - 0.5f);
        return mx + in > left && mx - in < right && py + in > low && py - in < high;
    }
};

}  // namespace basu
