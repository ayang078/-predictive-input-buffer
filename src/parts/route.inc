// part: route.inc - The autoplay route.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // ===== v3.0 test 27: the route =====
    // A route is planned from where you are toward the end of the level (up to 10 s ahead), a bit
    // more every tick. Hidden-player states are saved along it every 0.2 s, so it grows from its
    // end (not from you every time). Where it dies, an input is tried one tick earlier at a time
    // (latest first), and the middle of the window that works is kept. Nothing works: the last
    // input is taken back and it looks before it (up to 8 times). You're checked against the
    // route every tick; off it, it plans again from where you are.
    struct RoutePoint {
        int tick;  // the state at the start of this tick (before its inputs)
        PlayerObject* snap;
        bool held;
        bool hasBounds = false;  // test 50: the corridor the ghost was in there
        float lo = 0.f, hi = 0.f;
    };
    struct RouteGroup {
        int first;
        int last;
    };
    struct Route {
        bool active = false;
        int origin = 0;
        bool originHeld = false;
        std::vector<int> flips;  // absolute ticks the button flips at, ascending
        std::vector<RouteGroup> groups;
        std::vector<RoutePoint> cps;
        std::vector<CCPoint> pos;  // pos[k]: where the route is after tick posBase + k
        int posBase = 0;
        int end = 0;  // the route is planned up to the start of this tick
        bool sprinting = false;
        int death = 0;
        int cand = 0;
        int lower = 0;
        int variant = 0;
        int windowHi = -1;
        int windowVariant = 0;
        int bestT = -1;  // test 29: the input that got furthest so far in this search
        int bestV = 0;
        int bestEnd = 0;
        int sprintTests = 0;  // test 41: what the search did, for the "stuck" report
        int orbTries = 0;
        int orbBest = 0;
        int lowest = INT_MAX;
        int orbT = -1;  // test 38: an input whose path reaches an orb the route hadn't touched
        int orbV = 0;
        int orbEnd = 0;
        int takebacks = 0;
        int frontier = 0;
        std::set<int> bannedFirst;
        bool stuck = false;
        int stuckAt = 0;
        int drawnAt = -1000;
        bool changed = false;
        bool fine = false;  // test 28: the search goes a few ticks at a time first, then tick by tick
        int candStart = 0;
        int lastRecheck = -1000;
        int lastAnchor = -100000;  // test 56
        int recheckFails = 0;  // test 33: re-checks in a row that died sooner than the route
        int beforeLimit = INT_MAX;  // test 32: after a take-back, the next search looks before it
        int bandOffUntil = INT_MIN;  // test 45: the band is off for tests starting before this tick
        std::vector<std::array<int, 3>> windows;  // v4.15: each accepted click {picked, first, last timing that works}
        bool afterTakeback = false;  // test 37: the next working timing is taken as it is (latest first)
        std::vector<int> orbFirst;  // test 35: clicks in the middle of the orbs passed before the death, tried first
        std::vector<std::pair<int, int>> orbRanges;  // test 39: when the route touches orbs (first, last tick)
        std::string why;
    };
    Route route;
    double routeSimMs = 0.0;  // test 28: what the route's tests cost (shown at a death)
    int routeSimCount = 0;
    int routeReports = 0;
    int routeDrifts = 0;
    int routeRechecks = 0;
    std::map<int, int> routeStuckSpots;
    void routeCountersReset() {
        routeStuckSpots.clear();
        buf.portalLogs = 0;
        routeReports = 0;
        routeDrifts = 0;
        routeRechecks = 0;
        routeSimMs = 0.0;
        routeSimCount = 0;
        buf.offscreenAdded = 0;
        buf.offscreenFallback = 0;
    }
    constexpr int SNAP_MAX = 48;
    // v4.15: how much one route step plans (ticks), and how far ahead of you it goes. Autoplay keeps
    // 240 and 2400 (10 s); Route preview plans in small steps (one step is never cut in two, so a
    // small one keeps each frame's share short) and 3 s ahead.
    int routeChunkTicks = 240;
    int routeAheadTicks = 2400;
    std::vector<PlayerObject*> snapFree;
    std::vector<PlayerObject*> snapAll;
    CCLayer* snapLayer = nullptr;
    PlayLayer* snapOwner = nullptr;

    // the saved states are hidden players of their own, made once per level when autoplay starts
    // test 57: the pathfinder's own pool of saved states
    constexpr int PF_SNAPS = 64;
    std::vector<PlayerObject*> pfFree;
    // test 64: the step check (your state at the start of a tick, played one tick by the ghost)
    struct StepCheck {
        PlayerObject* snap = nullptr;
        int tick = -1;
        bool held = false;
        bool want = false;
        bool hasB = false;
        float lo = 0.f, hi = 0.f;
        int steps = 0;
        int off = 0;
        int logged = 0;
        float maxD = 0.f;
        CCPoint maxAt {};
        int lastSummary = 0;
    };
    StepCheck stepChk;
    // v4.15: Route preview makes them a few at a time (all at once was a hitch mid-attempt)
    void makeSnapsUpTo(PlayLayer* layer, size_t maxNew) {
        if (snapOwner != layer) {
            stepChk = {};
            pfFree.clear();
            snapFree.clear();  // another level's: let go of in onQuit (or left, see dropSnaps)
            snapAll.clear();
            snapLayer = nullptr;
            snapOwner = layer;
        }
        if (!snapLayer) {
            snapLayer = CCLayer::create();
            snapLayer->retain();
        }
        size_t made = 0;
        while (snapAll.size() < static_cast<size_t>(SNAP_MAX + PF_SNAPS) && made++ < maxNew) {
            auto* s = PlayerObject::create(1, 1, layer, snapLayer, true);
            s->retain();
            s->setVisible(false);
            snapLayer->addChild(s);
            snapAll.push_back(s);
            if (snapFree.size() < static_cast<size_t>(SNAP_MAX)) {
                snapFree.push_back(s);
            }
            else {
                pfFree.push_back(s);
            }
        }
        if (!stepChk.snap && !pfFree.empty() && snapAll.size() >= static_cast<size_t>(SNAP_MAX + PF_SNAPS)) {
            stepChk.snap = pfFree.back();
            pfFree.pop_back();
        }
    }

    void makeSnaps(PlayLayer* layer) {
        makeSnapsUpTo(layer, SIZE_MAX);
    }

    void dropSnaps(bool release) {
#ifdef GEODE_IS_ANDROID
        release = false;  // like the ghosts (v2.87): never deleted while a level closes on Android
#endif
        if (release) {
            for (auto* s : snapAll) {
                s->removeFromParentAndCleanup(true);
                s->release();
            }
            if (snapLayer) {
                snapLayer->removeAllChildrenWithCleanup(true);
                snapLayer->release();
            }
        }
        snapAll.clear();
        snapFree.clear();
        pfFree.clear();
        stepChk = {};
        snapLayer = nullptr;
        snapOwner = nullptr;
    }

    // test 57: the pathfinder's own saved states (kept apart from the route's)
    bool pfActive = false;
    int pfStepLen = 0;
    PlayerObject* pfOut = nullptr;
    bool pfOutHeld = false;
    bool pfOutB = false;
    float pfOutLo = 0.f, pfOutHi = 0.f;

    void pfSink(int rel, PlayerObject* ghost, bool held) {
        if (rel != pfStepLen || pfOut || pfFree.empty()) {
            return;
        }
        pfOut = pfFree.back();
        pfFree.pop_back();
        copyState(pfOut, ghost);
        pfOutHeld = held;
        pfOutB = buf.gBounds;
        pfOutLo = buf.gBoundLo;
        pfOutHi = buf.gBoundHi;
    }

    PlayerObject* takeSnap() {
        if (snapFree.empty()) {
            return nullptr;
        }
        auto* s = snapFree.back();
        snapFree.pop_back();
        return s;
    }

    void beamReset();
    void pfReset();
    void routeReset() {
        for (auto& c : route.cps) {
            snapFree.push_back(c.snap);
        }
        route = {};
        beamReset();
        pfReset();
    }

    void routeKeepCps(int upTo) {
        // the saved states after `upTo` belong to a route that changed there
        while (route.cps.size() > 1 && route.cps.back().tick > upTo) {
            snapFree.push_back(route.cps.back().snap);
            route.cps.pop_back();
        }
        int keep = std::max(0, route.cps.back().tick - route.posBase);
        if (static_cast<int>(route.pos.size()) > keep) {
            route.pos.resize(keep);
        }
        route.end = route.cps.back().tick;
        route.changed = true;
    }

    std::vector<CCPoint> routeRec;
    std::vector<RoutePoint> routeNewCps;
    int routeSimStart = 0;

    void routeCpSink(int rel, PlayerObject* ghost, bool held) {
        if (route.cps.size() + routeNewCps.size() >= static_cast<size_t>(SNAP_MAX) - 2) {
            return;
        }
        auto* s = takeSnap();
        if (!s) {
            return;
        }
        copyState(s, ghost);
        routeNewCps.push_back({ routeSimStart + rel, s, held, buf.gBounds, buf.gBoundLo, buf.gBoundHi });
    }

    int routeCpEvery() {
        return st(48);
    }

    // the route's hidden player from saved state `from`, with `flips`, for `length` ticks: how many it lives
    int routeSim(PlayLayer* layer, PlayerObject* p1, RoutePoint const& from, std::vector<int> const& flips, int length, bool record) {
        std::vector<int> rel;
        for (int t : flips) {
            if (t >= from.tick) {
                rel.push_back(t - from.tick);
            }
        }
        float savedStep = buf.firstStep;
        bool orbClick = buf.orbClick, orbAfter = buf.orbAfterFirst, portals = buf.portalPredict;
        buf.firstStep = 1.f;
        buf.fullHorizon = true;
        buf.simFrom = from.snap;
        buf.simFromHeld = from.held;
        buf.simFromBounds = from.hasBounds;
        buf.simFromLo = from.lo;
        buf.simFromHi = from.hi;
        buf.simOffset = from.tick - tickCount;
        buf.crossPos = &route.pos;
        buf.crossBase = route.posBase - tickCount;
        buf.offscreenFill = true;
        buf.orbClick = false;
        buf.orbAfterFirst = false;
        buf.portalPredict = true;
        buf.orbTouches.clear();
        buf.orbTouchLast.clear();
        buf.plan = &rel;
        buf.skipPress = true;
        routeRec.clear();
        routeNewCps.clear();
        routeSimStart = from.tick;
        if (record) {
            buf.recordPath = &routeRec;
            if (from.snap) {
                buf.cpEvery = pfActive ? pfStepLen : routeCpEvery();
                buf.cpSink = pfActive ? &pfSink : &routeCpSink;
            }
        }
        buf.yBand = from.snap && (from.snap->m_isDart || from.snap->m_isShip) && from.tick > route.bandOffUntil;
        if (buf.yBand) {
            buf.yBandCenter = from.snap->getPositionY();
            buf.yBandHalf = 75.f;
        }
        SimEnd end;
        auto simStart = std::chrono::steady_clock::now();
        int lived = simulate(layer, p1, nullptr, false, 0, true, length, -1, length, &end);
        routeSimMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - simStart).count();
        buf.yBand = false;
        ++routeSimCount;
        buf.recordPath = nullptr;
        buf.cpEvery = 0;
        buf.cpSink = nullptr;
        buf.skipPress = false;
        buf.plan = nullptr;
        buf.simFrom = nullptr;
        buf.crossPos = nullptr;
        buf.offscreenFill = false;
        buf.orbClick = orbClick;
        buf.orbAfterFirst = orbAfter;
        buf.portalPredict = portals;
        buf.fullHorizon = false;
        buf.firstStep = savedStep;
        ++autoplay.sims;
        return lived;
    }

    bool routeHeldAt(int t) {
        // the button just before tick t's own flips
        bool held = route.originHeld;
        for (int f : route.flips) {
            if (f >= t) {
                break;
            }
            held = !held;
        }
        return held;
    }

    RoutePoint const& routeCpAtOrBefore(int t) {
        size_t i = route.cps.size();
        while (i > 1 && route.cps[i - 1].tick > t) {
            --i;
        }
        return route.cps[i - 1];
    }

    void routeStart(PlayLayer* layer, PlayerObject* p1) {
        routeReset();
        auto* s = takeSnap();
        if (!s) {
            return;
        }
        copyState(s, p1);
        route.active = true;
        route.origin = tickCount;
        route.originHeld = buf.appliedInput;
        RoutePoint cp0 { tickCount, s, buf.appliedInput };
        realBounds(layer, p1, cp0.hasBounds, cp0.lo, cp0.hi);
        route.cps.push_back(cp0);
        route.posBase = tickCount;
        route.end = tickCount;
        route.frontier = tickCount;
        route.changed = true;
    }

    // v3.0 test 34: where the route got stuck (by level x, 60 units a slot) and how often. Kept for
    // the level while autoplay is on: each time it's stuck at the same spot again, the next search
    // there goes deeper (more take-backs, further back), so attempts make progress instead of
    // getting stuck the same way every time

    float routeXAt(int tick) {
        int k = tick - route.posBase - 1;
        if (k >= 0 && k < static_cast<int>(route.pos.size())) {
            return route.pos[k].x;
        }
        return route.pos.empty() ? 0.f : route.pos.back().x;
    }

    int routeStuckHere(int tick) {
        int slot = static_cast<int>(routeXAt(tick) / 60.f);
        int n = 0;
        for (int d = -1; d <= 1; ++d) {
            auto it = routeStuckSpots.find(slot + d);
            if (it != routeStuckSpots.end()) {
                n = std::max(n, it->second);
            }
        }
        return std::min(n, 6);
    }

    void routeStuck(PlayLayer* layer, std::string why) {
        ++routeStuckSpots[static_cast<int>(routeXAt(route.death) / 60.f)];
        route.sprinting = false;
        route.stuck = true;
        route.stuckAt = route.death;
        route.why = why;
        autoplay.killer = "route: " + why;
        if (routeReports < 16) {
            ++routeReports;
            say("route stuck {:.1f} s ahead: {}", (route.death - tickCount) / static_cast<double>(st(240)), why);
            // v3.0 test 41: what it was doing there, to see which move it never tries
            int k = route.death - route.posBase - 1;
            CCPoint at = k >= 0 && k < static_cast<int>(route.pos.size()) ? route.pos[k] : CCPoint {};
            auto const& cp = routeCpAtOrBefore(route.death);
            char const* mode = cp.snap->m_isShip ? "ship" : cp.snap->m_isDart ? "wave" : cp.snap->m_isBall ? "ball" : cp.snap->m_isBird ? "UFO"
                : cp.snap->m_isRobot ? "robot" : cp.snap->m_isSpider ? "spider" : cp.snap->m_isSwing ? "swing" : "cube";
            int orbsNear = 0;
            std::string orbList;
            int b = static_cast<int>(std::floor(at.x / 64.f));
            for (int kk = b - 8; kk <= b + 2; ++kk) {
                auto it = buf.objIndex.find(kk);
                if (it == buf.objIndex.end()) {
                    continue;
                }
                for (auto* o : it->second) {
                    if (typeinfo_cast<RingObject*>(o) && o->m_positionX > at.x - 500.f && o->m_positionX < at.x + 120.f) {
                        ++orbsNear;
                        if (orbsNear <= 6) {
                            orbList += fmt::format(" {}@{:.0f},{:.0f}", o->m_objectID, o->m_positionX, o->m_positionY);
                        }
                    }
                }
            }
            say("  stuck detail: dies at x {:.0f} y {:.0f} as {} (button {} before it); searched back to {:.2f} s before, {} tests; "
                "furthest any input got: {} ticks past it; orbs near (id@x,y): {}{}; touched on the way: {}; orb clicks tried {}, best {} ticks past",
                at.x, at.y, mode, routeHeldAt(route.death) ? "held" : "let go",
                route.lowest == INT_MAX ? 0.0 : (route.death - route.lowest) / static_cast<double>(st(240)), route.sprintTests,
                route.bestEnd - route.death, orbsNear, orbList, route.orbRanges.size(), route.orbTries, route.orbBest);
        }
    }

    void routeBeginSprint(int death) {
        route.sprinting = true;
        route.death = death;
        int lastFlip = route.flips.empty() ? -1000000 : route.flips.back();
        route.lower = std::max({ death - st(240 + 60 * routeStuckHere(death)), lastFlip + 1, tickCount + 1, route.cps.front().tick });
        // v3.0 test 32: right after a take-back, only inputs BEFORE the one taken back: test 31 put
        // nearly the same input back a tick or two off (a wave turn at the same peak, 8 times over)
        route.cand = std::min(death - 1, route.beforeLimit - st(2));
        route.beforeLimit = INT_MAX;
        route.candStart = route.cand;
        route.variant = 0;
        route.windowHi = -1;
        route.fine = false;
        route.bestT = -1;
        route.bestEnd = death;
        route.orbT = -1;
        route.orbEnd = 0;
        route.sprintTests = 0;
        route.orbTries = 0;
        route.orbBest = 0;
        route.lowest = INT_MAX;
        route.orbFirst.clear();
        route.orbRanges.clear();
    }

    // v3.0 test 39: a click while touching an orb only has to get a little past the death: in an
    // orb chain each click only lives until the next orb (which gets its own search), so the 0.5 s
    // rule never let one through (60% of Stereo Madness)
    int routeNeeded(int t) {
        for (auto const& [a, b] : route.orbRanges) {
            if (t >= a - st(2) && t <= b) {
                return st(30);
            }
        }
        return st(120);
    }

    int routeCoarseStep(int t) {
        auto const& cp = routeCpAtOrBefore(t);
        return (cp.snap->m_isDart || cp.snap->m_isShip) ? st(2) : st(3);
    }

    // a flip group at t: variant 0 outside wave / ship while let go is a tap, otherwise a flip
    std::vector<int> routeWith(int t, bool tap) {
        std::vector<int> f = route.flips;
        f.push_back(t);
        if (tap) {
            f.push_back(t + st(3));
        }
        return f;
    }

    // v3.0 test 55: still holding outside wave / ship: an orb or a jump needs a new click (let go,
    // press again a tick later, let go after 4). The route only ever let go there, so an orb reached
    // while holding was never clicked (Aquamarine 33.5%: "orb clicks tried 0", button held).
    bool routeReclickMode(int t) {
        auto const& cp = routeCpAtOrBefore(t);
        bool holdMode = cp.snap->m_isDart || cp.snap->m_isShip;
        return !holdMode && routeHeldAt(t);
    }

    std::vector<int> routeReclick(int t) {
        std::vector<int> f = route.flips;
        f.push_back(t);
        f.push_back(t + 1);
        f.push_back(t + 1 + st(3));
        return f;
    }

    bool routeTapMode(int t) {
        auto const& cp = routeCpAtOrBefore(t);
        bool holdMode = cp.snap->m_isDart || cp.snap->m_isShip;
        return !holdMode && !routeHeldAt(t);
    }

    void routeAccept(PlayLayer* layer, PlayerObject* p1, int hi, int lo, int variant) {
        int t = (hi + lo) / 2;  // the middle of the timings that work: room on both sides
        route.windows.push_back({ t, std::min(hi, lo), std::max(hi, lo) });  // v4.15 (Route preview)
        bool tapMode = routeTapMode(t);
        bool tap = variant == 0 && tapMode;
        if (variant == 1 && routeReclickMode(t)) {
            route.flips.push_back(t);
            route.flips.push_back(t + 1);
            route.flips.push_back(t + 1 + st(3));
            route.groups.push_back({ t, t + 1 + st(3) });
            route.sprinting = false;
            route.afterTakeback = false;
            routeKeepCps(t);
            return;
        }
        route.flips.push_back(t);
        int last = t;
        if (tap) {
            last = t + st(3);
            route.flips.push_back(last);
        }
        else if (tapMode) {
            // v3.0 test 37: a held press outside wave / ship (it jumps again on every landing while
            // held, and nothing ever let go: the cube hopped along flat ground for no reason). Let go
            // at the first of these that still gets as far as holding does.
            auto const& cp = routeCpAtOrBefore(t);
            int length = route.death - cp.tick + st(120);
            int held = routeSim(layer, p1, cp, route.flips, length, false);
            for (int r : { st(10), st(20), st(35), st(60) }) {
                auto f = route.flips;
                f.push_back(t + r);
                if (routeSim(layer, p1, cp, f, length, false) >= std::min(held, length)) {
                    last = t + r;
                    route.flips.push_back(last);
                    break;
                }
            }
        }
        route.groups.push_back({ t, last });
        route.sprinting = false;
        route.afterTakeback = false;
        routeKeepCps(t);
    }

