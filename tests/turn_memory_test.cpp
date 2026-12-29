#include "../src/turn_memory.hpp"
#include <cstdio>
#include <cstdlib>

static void want(int got, int expected, char const* what) {
    if (got != expected) {
        std::printf("FAIL %s: got %d, expected %d\n", what, got, expected);
        std::exit(1);
    }
}

int main() {
    basu::TurnMemory m;
    auto turn = [&](bool down, float x, float y, int length, bool died) {
        m.input(true, down, x, y, 999);
        died ? m.died(length) : m.input(false, !down, x, y, length);
        m.drop();
    };
    want(m.wanted(true, 100, 100, 12), 0, "nothing known");
    turn(true, 100, 100, 13, true);
    want(m.wanted(true, 105, 110, 13), 23, "died holding it: at least 10 more");
    want(m.wanted(false, 105, 110, 13), 0, "the other way");
    want(m.wanted(true, 130, 110, 13), 0, "too far along");
    want(m.wanted(true, 105, 145, 13), 0, "another height");
    want(m.wanted(true, 105, 110, 40), 0, "a crash long before that says nothing");
    turn(true, 102, 100, 42, false);
    want(m.wanted(true, 100, 100, 13), 44, "what worked wins over the crash");
    want(m.wanted(true, 100, 100, 41), 49, "always a clear gain");
    turn(true, 98, 100, 30, false);
    want(m.wanted(true, 100, 100, 13), 32, "the shortest that worked");
    want(m.wanted(true, 100, 100, 35), 0, "you turn in time here");
    turn(true, 98, 100, 8, false);
    want(m.wanted(true, 100, 100, 13), 0, "you turned quickly last time");
    for (int i = 0; i < 3; ++i) {
        turn(true, 119, 100, 30, false);  // the next slot
    }
    want(m.wanted(true, 100, 100, 13), 32, "only the last three count");
    // a chain: each input ends the one before it
    m.clear();
    m.input(true, true, 500, 50, 999);
    m.input(true, false, 540, 90, 20);
    m.died(15);
    want(m.wanted(true, 500, 50, 12), 22, "chain, first");
    want(m.wanted(false, 540, 90, 12), 25, "chain, second");
    // a respawn in between drops the open one
    m.clear();
    m.input(true, true, 500, 50, 999);
    m.drop();
    m.input(true, false, 540, 90, 20);
    want(m.wanted(true, 500, 50, 12), 0, "dropped");
    // it doesn't grow without end
    for (int i = 0; i < 5000; ++i) {
        turn(true, 700, 50, 20, false);
    }
    want(m.wanted(true, 700, 50, 12), 22, "many");
    want(basu::clipsCorner(13, 70), 25, "a short turn");
    want(basu::clipsCorner(20, 70), 36, "a fairly short one");
    want(basu::clipsCorner(25, 70), 0, "long enough");
    want(basu::clipsCorner(13, 12), 0, "tapping faster than that");
    want(basu::clipsCorner(26, 70, 2), 50, "480 steps a second");
    std::puts("turn memory: ok");
}
