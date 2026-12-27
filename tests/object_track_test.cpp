#include "../src/object_track.hpp"
#include <cassert>
#include <cstdio>
using namespace basu;

// a saw that rests, slides in from px 300 to 400, and rests again (like Kyouki 19%)
static TrackPose saw(double px, float dy = 0.f) {
    float f = px < 300 ? 0.f : px > 400 ? 1.f : static_cast<float>((px - 300) / 100);
    f = f * f * (3 - 2 * f);
    return { px, 500.f - 80.f * f, 700.f + 60.f * f + dy, 0.f, false };
}

static void run(ObjectTrack& t, double from, double to, double phase, float dy = 0.f) {
    for (double px = from + phase; px <= to; px += 2.4) t.record(saw(px, dy));
}

int main() {
    ObjectTrack t;
    TrackPose p;
    assert(!t.at(350, p) && !t.changes(200, 450, 500, 700, false));
    run(t, 100, 600, 0.0);
    assert(t.now.size() < 60);  // the resting parts take two points each
    assert(t.at(350, p));       // this attempt counts at once
    t.commit();
    assert(t.now.empty() && t.strikes == 0);
    for (double px = 101; px < 598; px += 1.7) {  // every place, also between two ticks
        assert(t.at(px, p));
        auto w = saw(px);
        assert(std::abs(p.x - w.x) < 0.1f && std::abs(p.y - w.y) < 0.1f);
    }
    assert(!t.at(90, p) && !t.at(700, p));
    assert(t.changes(200, 450, 500, 700, false));    // it's going to move
    assert(!t.changes(150, 250, 500, 700, false));   // not yet
    assert(!t.changes(450, 590, 420, 760, false));   // there already
    assert(t.changes(450, 590, 420, 760, true));     // but switched off now
    // the same again, half a tick off: still trusted
    run(t, 200, 500, 1.1);
    t.commit();
    assert(t.strikes == 0 && t.usable() && t.at(110, p) && t.at(590, p));
    for (size_t i = 1; i < t.known.size(); ++i) assert(t.known[i].px > t.known[i - 1].px);
    // elsewhere once (another start position): the new places count. Every time: not used
    run(t, 200, 500, 0.0, 30.f);
    t.commit();
    assert(t.strikes == 1 && t.usable() && t.at(350, p) && std::abs(p.y - saw(350, 30.f).y) < 0.1f);
    run(t, 200, 500, 0.0, -30.f);
    t.commit();
    assert(!t.usable());
    run(t, 200, 500, 0.0, -30.f);
    t.commit();
    assert(t.usable());
    // not seen while it moved: not known there
    ObjectTrack g;
    g.record({ 10, 0, 0, 0, false });
    g.record({ 12, 0, 0, 0, false });
    g.record({ 60, 90, 0, 0, false });
    g.record({ 62, 90, 0, 0, false });
    assert(!g.at(30, p) && g.at(11, p) && g.at(61, p) && p.x == 90);
    // going back starts over
    g.record({ 20, 0, 0, 0, false });
    assert(g.now.size() == 1 && !g.known.empty());
    std::puts("object_track_test ok");
}
