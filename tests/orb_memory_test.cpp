#include "../src/orb_memory.hpp"
#include <cstdio>
#include <cstdlib>

static void check(bool ok, char const* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        std::exit(1);
    }
}

int main() {
    basu::OrbMemory m;
    int a = 0, b = 0;
    auto run = [&](int* orb, int from, bool use, int dieAt) {
        m.drop();
        for (int t = from; t < from + 200; ++t) {
            if (t < from + 10) {
                m.touched(orb, t);
            }
            if (use && t == from + 5) {
                m.used(orb, t);
            }
            if (dieAt >= 0 && t == from + dieAt) {
                m.died();
                return;
            }
            m.step(t, 72);
        }
    };
    check(!m.decoy(&a) && !m.good(&a), "nothing known");
    run(&a, 0, true, 20);
    run(&a, 0, true, 40);
    check(!m.decoy(&a), "died with it twice: could still be the right orb, played badly");
    run(&a, 0, false, 30);
    check(!m.decoy(&a), "went past it and died");
    run(&a, 0, false, -1);
    check(m.decoy(&a) && !m.good(&a), "past it and lived");
    run(&a, 0, true, -1);
    check(!m.decoy(&a) && m.good(&a), "used it and lived");
    run(&b, 0, true, 150);
    check(m.good(&b), "a death long after it isn't the orb's");
    m.clear();
    check(!m.good(&b), "clear");
    m.used(&a, 5);
    m.drop();
    m.died();
    check(!m.decoy(&a) && m.idle(), "respawn");

    basu::KillSpot k;
    k.x = 100;
    k.left = 110, k.right = 120, k.low = 0, k.high = 20;
    check(k.hits(106, 10, 5), "in the box");
    check(!k.hits(104, 10, 5), "next to it");
    check(!k.hits(106, 26, 5), "over it");
    check(!k.hits(107, 10, 5), "further on: it may have moved");
    k.round = true;
    k.cx = 110, k.cy = 10, k.gap = 5;
    check(k.hits(100, 10, 5), "as close as you got");
    check(!k.hits(99, 10, 5), "not that close");
    std::puts("orb memory: ok");
}
