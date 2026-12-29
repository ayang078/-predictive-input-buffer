// v4.24: the cube delay search and the forecast's object lists, taken out of the real source by run.py.
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>
#include <vector>

struct PlayLayer {};
struct PlayerObject {};
enum class GameObjectType { Solid = 0, Hazard = 2, Decoration = 7, WavePortal = 26, Special = 40 };
struct GameObject {
    GameObjectType m_objectType = GameObjectType::Decoration;
    int m_objectID = 1;
};
constexpr uint64_t typeBit(GameObjectType t) { return 1ull << static_cast<int>(t); }
constexpr uint64_t COLLIDING_TYPES = typeBit(GameObjectType::Solid) | typeBit(GameObjectType::Hazard);
constexpr uint64_t INTERACT_TYPES = 0, SIZE_TYPES = 0, STOP_TYPES = typeBit(GameObjectType::WavePortal);
float speedPortalValue(int id) { return id == 200 ? 0.7f : 0.f; }
int tickCount = 0;
struct {
    bool simAborted = false, smart = true;
    float firstStep = 1.f;
    double budgetMs = 1000.0;
    int orbUsedTick = -1;
    long nearSeen = 0, nearKept = 0, nearHits = 0;
} buf;
template <class... A> void say(char const*, A&&...) {}
int st(int n) { return n; }
constexpr int SAME_CRASH_TRIES = 4;
int searchFrom = 1, budgetCutK = 0, sameTries = 4, dbgBestK = 0, dbgBestRet = -1, subK = -1, subLo = 0, subHi = 0, subCarry = -1;
bool quickScore = false, pressSearch = false, pressOwn = false, needOrb = false;
bool idleWhole = false, needOrbGood = false, needOrbDecoy = false;
int idleActAt = -1;
int idleFor = -1;
bool searchAborted = false, resumeNow = false, crashFixed = false, pressCausedCrash = false, marginUsed = false;
enum class SimEnd { Ok, StopSearch };
double searchBudget() { return 1000.0; }
double clickMs() { return 0.0; }
bool clickOverTime() { return false; }
bool noPressLivesPast(PlayLayer*, PlayerObject*, PlayerObject*, bool, int) { return false; }

// the level: how long a press k ticks from now lives after it, and how many forecasts a tick has time for
std::function<int(int)> lives;
int room = 1000;
int orbUntil = 0;  // a press before this one is still inside the orb
int simulateOrbs(PlayLayer*, PlayerObject*, PlayerObject*, bool, int k, bool, int, int, int, SimEnd* end) {
    *end = SimEnd::Ok;
    if (room-- <= 0) {
        buf.simAborted = true;
        *end = SimEnd::StopSearch;
        return 0;
    }
    buf.orbUsedTick = k < orbUntil ? k : -1;
    return lives(k);
}
#include "cube_search.inc"

int search(int horizon, int maxDelay, int base) {
    int landed = 0;
    searchAborted = false;
    buf.simAborted = false;
    crashFixed = false;
    return searchDelay(nullptr, nullptr, nullptr, false, true, false, horizon, maxDelay, 9, base, &landed, true);
}

int main() {
    // Slaughterhouse 19.6%: too early hits the side of the next pillar, always at the same moment (t118);
    // from 6 ticks later on it lands on top
    lives = [](int k) { return k >= 6 ? 180 : 118 - k; };
    sameTries = 4;
    assert(search(180, 48, 118) == 0 && crashFixed);  // the old rule: "same crash at any timing"
    sameTries = 12;
    assert(search(180, 48, 118) == 6);

    // the clock runs out inside a timing: the search goes on with that timing on the next tick
    room = 3;
    assert(search(180, 48, 118) == 0 && searchAborted && budgetCutK == 3);  // +1..+3 were tried
    int from = std::max(1, budgetCutK);
    room = 1000;
    searchFrom = from;  // a tick later: +4 is +3 from there
    resumeNow = true;
    lives = [](int k) { return k >= 5 ? 180 : 117 - k; };
    assert(search(180, 47, 117) == 5);  // 1 waited + 5 = 6
    searchFrom = 1;
    resumeNow = false;
    room = 0;  // not even +1 fit (Shadow KOCMOC 69.39% and 75.88%)
    assert(search(180, 48, 64) == 0 && searchAborted && budgetCutK == 0);
    room = 1000;

    // v4.25: early in the air (Kyouki 10.03%, 63.6%): every press before +18 hits the spike above you at
    // t9..t12, not pressing lives 40 ticks. Without that known, four same crashes ended it.
    lives = [](int k) { return k >= 18 && k <= 24 ? 129 : k < 12 ? std::max(0, 9 - k) : 8; };
    sameTries = 4;
    auto small = [&](int max) {
        int landed = 0;
        searchAborted = buf.simAborted = crashFixed = false;
        return searchTwoPass(129, max, 9, &landed, [](int k, int target, SimEnd* e) {
            return simulateOrbs(nullptr, nullptr, nullptr, false, k, true, 129, 9, target, e);
        }, true);
    };
    idleFor = 9;
    assert(search(129, 48, 9) == 0 && small(48) == 0 && crashFixed);
    pressSearch = pressOwn = true;
    idleFor = 40;
    assert(search(129, 39, 9) == 18 && small(39) == 18);
    room = 9;  // out of time on the way: goes on with the timing it was cut off at
    assert(small(39) == 0 && searchAborted && budgetCutK > 0 && budgetCutK < 18);
    room = 1000;
    // late in an orb (Kyouki 47.94%): the press uses it and hits the spike below. A press after you've
    // fallen out of it does nothing and lives, and that isn't a save
    needOrb = true;
    orbUntil = 4;
    lives = [](int k) { return k < 4 ? 6 - k : 129; };
    idleWhole = true;  // not pressing lives too
    assert(search(129, 48, 6) == 0 && small(48) == 0 && !searchAborted && budgetCutK == 0);
    // v4.29: an orb you're meant to go past (Kyouki 72.5%, 86.6%): it crashes you, and the press after it counts
    needOrbDecoy = true;
    assert(search(129, 48, 6) == 4 && small(48) == 4);
    needOrbDecoy = idleWhole = false;
    // not known yet: only if that press does something (not pressing dies at 18)
    idleFor = 18;
    assert(search(129, 17, 6) == 4 && small(17) == 4);
    lives = [](int k) { return k < 4 ? 6 - k : k < 9 ? 18 - k : 129; };  // pressed in the air: nothing until +9
    assert(search(129, 17, 6) == 9 && small(17) == 9);
    needOrbGood = true;  // the orb is the right one: only a press in it will do
    assert(search(129, 17, 6) == 0 && small(17) == 0);
    needOrbGood = false;
    lives = [](int k) { return k < 4 ? 6 - k : 129; };
    needOrb = false;
    assert(search(129, 48, 6) == 4);  // (without the rule it was)
    // v4.29: the press does nothing yet: the same crash with it and without it, until you reach an orb at +9
    // (Kyouki 76%)
    pressOwn = false;
    idleFor = 29;
    idleActAt = 9;
    sameTries = 2;
    lives = [](int k) { return k >= 9 && k < 14 ? 129 : 29 - k; };
    auto smallest = [&] {
        int landed = 0;
        searchAborted = buf.simAborted = crashFixed = false;
        return searchSmallest(129, 28, 29, &landed, [](int k, int target, SimEnd* e) {
            return simulateOrbs(nullptr, nullptr, nullptr, false, k, true, 129, 9, target, e);
        }, 1000.0, true, true);
    };
    assert(search(129, 28, 29) == 9 && smallest() == 9);
    idleActAt = -1;
    assert(search(129, 28, 29) == 0 && smallest() == 0 && crashFixed);
    sameTries = 4;
    pressSearch = pressOwn = false;
    idleFor = -1;

    // the object lists: only what matters is kept, order the same, a changed list is seen
    std::vector<GameObject> objects(400);
    objects[3].m_objectType = GameObjectType::Hazard;
    objects[50].m_objectType = GameObjectType::Special;
    objects[50].m_objectID = 1755;
    objects[51].m_objectType = GameObjectType::Special;
    objects[51].m_objectID = 9999;
    objects[99].m_objectID = 200;
    objects[200].m_objectType = GameObjectType::WavePortal;
    objects[399].m_objectType = GameObjectType::Solid;
    std::vector<GameObject*> list;
    for (auto& o : objects) {
        list.push_back(&o);
    }
    static NearCache cache;
    std::vector<GameObject*> want { &objects[3], &objects[50], &objects[99], &objects[200] };
    assert(*cache.get(&list, 399) == want);
    for (int i = 0; i < 5000; ++i) {
        assert(*cache.get(&list, 399) == want);
    }
    assert(buf.nearHits == 5000 && buf.nearSeen == 399);
    want.push_back(&objects[399]);
    assert(*cache.get(&list, 400) == want);
    std::swap(list[3], list[4]);
    objects[4].m_objectType = GameObjectType::Hazard;
    ++tickCount;  // a new tick: sorted out again
    assert(cache.get(&list, 400)->size() == 6);
    ++cache.stamp;  // a new click in the same tick: too
    long seen = buf.nearSeen;
    cache.get(&list, 400);
    assert(buf.nearSeen == seen + 400);
    static NearCache fresh;
    fresh.get(&list, 400);
    list[10] = &objects[3];
    assert(!fresh.get(&list, 400) && fresh.off);  // changed under it: switched off
    assert(!cache.get(&list, 10));
    std::puts("cube_search_test ok");
}
