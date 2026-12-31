#pragma once
// v4.31 the wave's trail while a late click's move glides.
// No Geode or game types here, so tests/trail_glide_test.cpp draws it frame by frame.
//
// A turn that counts from k ticks earlier has its corner k ticks back on the line you had already drawn, and
// you k ticks further along the new line. Anything in between is a turn that counts from fewer ticks earlier:
// the corner somewhere between the two on the old line, and all that comes after it moved by the matching part
// of the way. So with `left` going from 1 (what you saw) to 0 (what counts), the corner is moved by
// left * corner and everything after it, the end of the trail and the icon too, by left * tail. Every line
// stays at the angle a wave flies at, in every frame, and the trail always ends at the icon.
namespace basu {

struct TrailVec {
    float x = 0.f, y = 0.f;
};

constexpr int TRAIL_GLIDES = 8;  // at once, at most

struct TrailGlide {
    void const* id = nullptr;  // the corner of the turn that was moved
    TrailVec corner {};        // from where it counts to where it was drawn
    TrailVec tail {};          // the same for you
    float age = 0.f;
    float left = 1.f;
};

// the way from `real` to what's drawn, for a trail with these corners. `ids[i]`: corner i, oldest first.
// Calls move(i, vec) for each corner to move and returns what the end of the trail is moved by.
template <class Glides, class Ids, class Move>
TrailVec trailShift(Glides const& glides, Ids const& ids, int count, Move move) {
    TrailVec end;
    int at[TRAIL_GLIDES];
    int n = 0;
    for (auto const& g : glides) {
        if (n == TRAIL_GLIDES) {
            break;
        }
        end.x += g.tail.x * g.left;
        end.y += g.tail.y * g.left;
        at[n] = -1;  // (gone: it's behind the screen, so all that's left comes after it)
        for (int j = count - 1; j >= 0; --j) {
            if (ids[j] == g.id) {
                at[n] = j;
                break;
            }
        }
        ++n;
    }
    for (int i = 0; i < count; ++i) {
        TrailVec by;
        int k = 0;
        for (auto const& g : glides) {
            if (k == n) {
                break;
            }
            int corner = at[k++];
            if (i >= corner) {
                auto const& v = i == corner ? g.corner : g.tail;
                by.x += v.x * g.left;
                by.y += v.y * g.left;
            }
        }
        if (by.x != 0.f || by.y != 0.f) {
            move(i, by);
        }
    }
    return end;
}

// slow start, slow end
inline float glideLeft(float age, float seconds) {
    float left = seconds > 0.f ? 1.f - age / seconds : 0.f;
    left = left < 0.f ? 0.f : left > 1.f ? 1.f : left;
    return left * left * (3.f - 2.f * left);
}

}  // namespace basu
