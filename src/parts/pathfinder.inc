// part: pathfinder.inc - The wave / ship pathfinder.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // ===== v3.0 test 57/58: the pathfinder (wave / ship) =====
    // When the route is stuck in wave or ship, many paths are followed side by side: every step
    // (6 ticks) each path either keeps the button or flips it (at the start of the step or halfway;
    // if all of those die, at every other tick of the step too), and its hidden player's state is
    // saved at the end of the step. Up to 8 living paths at different heights go on (the route's
    // own path is always one of them). Test 58: it runs while you play. As you come close, the
    // inputs of the path in the middle of the others are given to you, step by step, and only the
    // paths that agree with them go on. The first path that gets well past the death finishes it.
    struct PfNode {
        PlayerObject* snap = nullptr;
        bool held = false;
        bool onRoute = false;
        int tick = 0;
        std::vector<int> flips;  // from pf.start on
        bool hasB = false;
        float lo = 0.f, hi = 0.f;
        float y = 0.f;
    };
    struct Pathfinder {
        bool active = false;
        int origStart = 0;
        int start = 0;
        int death = 0;
        int target = 0;
        std::vector<int> base;  // inputs before start (given to you)
        std::vector<int> orig;  // the old route's inputs from origStart on
        std::vector<PfNode> frontier;
        std::vector<PfNode> next;
        size_t idx = 0;
        int variant = 0;
        int childrenOfNode = 0;
        int tests = 0;
        int steps = 0;
        int commits = 0;
        double ms = 0.0;
        int triedFor = INT_MIN;
    };
    Pathfinder pf;
    constexpr int PF_WIDTH = 8;

    void pfGive(PfNode& n) {
        if (n.snap) {
            pfFree.push_back(n.snap);
            n.snap = nullptr;
        }
    }

    void pfReset() {
        for (auto& n : pf.frontier) {
            pfGive(n);
        }
        for (auto& n : pf.next) {
            pfGive(n);
        }
        int tried = pf.triedFor;
        pf = {};
        pf.triedFor = tried;
    }

    bool pfStart(PlayLayer* layer, PlayerObject* p1) {
        if (route.cps.empty() || std::abs(pf.triedFor - route.death) < st(30) || pfFree.size() < 8) {
            return false;
        }
        auto const& dcp = routeCpAtOrBefore(route.death);
        if (!(dcp.snap->m_isDart || dcp.snap->m_isShip)) {
            return false;  // cube-like parts keep the jump search
        }
        pfReset();
        pf.triedFor = route.death;
        auto const& cp = routeCpAtOrBefore(std::max(route.death - st(720), tickCount + 2));
        if (cp.tick < tickCount + st(12)) {
            return false;  // test 59: its start would be behind you already (it "fell behind" at once)
        }
        auto* s = pfFree.back();
        pfFree.pop_back();
        copyState(s, cp.snap);
        PfNode root;
        root.snap = s;
        root.held = cp.held;
        root.onRoute = true;
        root.tick = cp.tick;
        root.hasB = cp.hasBounds;
        root.lo = cp.lo;
        root.hi = cp.hi;
        root.y = s->getPositionY();
        pf.origStart = pf.start = cp.tick;
        pf.death = route.death;
        pf.target = route.death + st(150);
        for (int f : route.flips) {
            (f < cp.tick ? pf.base : pf.orig).push_back(f);
        }
        pf.frontier.push_back(std::move(root));
        pf.active = true;
        if (routeReports < 16) {
            ++routeReports;
            say("route: stuck {:.1f} s ahead in {}, pathfinder from {:.1f} s before it", (route.death - tickCount) / static_cast<double>(st(240)),
                dcp.snap->m_isDart ? "wave" : "ship", (route.death - cp.tick) / static_cast<double>(st(240)));
        }
        return true;
    }

    void pfFinish(PlayLayer* layer, PfNode const& win) {
        route.flips = pf.base;
        route.flips.insert(route.flips.end(), win.flips.begin(), win.flips.end());
        int from = pf.origStart;
        route.groups.erase(std::remove_if(route.groups.begin(), route.groups.end(), [&](RouteGroup const& g) { return g.first >= from; }),
            route.groups.end());
        for (int f : route.flips) {
            if (f >= from) {
                route.groups.push_back({ f, f });
            }
        }
        route.stuck = false;
        route.sprinting = false;
        route.takebacks = 0;
        route.bannedFirst.clear();
        if (routeReports < 16) {
            ++routeReports;
            say("route: pathfinder found a way ({} steps, {} tests, {:.2f} ms each, {} given to you on the way)", pf.steps, pf.tests,
                pf.ms / std::max(1, pf.tests), pf.commits);
        }
        pfReset();
        routeKeepCps(from);
    }

    void pfFail(PlayLayer* layer, char const* why) {
        auto msg = fmt::format("the pathfinder {} ({} steps, {} tests, {:.2f} ms each)", why, pf.steps, pf.tests, pf.ms / std::max(1, pf.tests));
        // what was given to you stays (nothing given: the old route stays)
        if (pf.commits > 0) {
            route.flips = pf.base;
        }
        pfReset();
        routeStuck(layer, msg);
    }

    // the path in the middle of the others (the most room on both sides)
    size_t pfMiddle(std::vector<PfNode> const& v) {
        float lo = v.front().y, hi = v.front().y;
        for (auto const& n : v) {
            lo = std::min(lo, n.y);
            hi = std::max(hi, n.y);
        }
        float mid = (lo + hi) * 0.5f;
        size_t best = 0;
        for (size_t i = 1; i < v.size(); ++i) {
            if (std::abs(v[i].y - mid) < std::abs(v[best].y - mid)) {
                best = i;
            }
        }
        return best;
    }

    // the flips a variant puts in a step starting at t (-1 = no such variant)
    bool pfVariant(PfNode const& node, int v, int step, std::vector<int>& out) {
        out.clear();
        int t = node.tick;
        static int const offs[] = { 0, 3, 1, 2, 4, 5 };
        if (v == 0) {
            return true;  // keep the button
        }
        if (v >= 1 && v <= 6) {
            int o = st(offs[v - 1]);
            if (v >= 3 && (o == st(offs[0]) || o == st(offs[1]))) {
                return false;  // same tick as a coarse one (low tick rates)
            }
            if (o >= step) {
                return false;
            }
            out.push_back(t + o);
            return true;
        }
        if (v == 7) {
            // the old route's own inputs in this step, if none of the others is the same
            if (!node.onRoute) {
                return false;
            }
            for (int f : pf.orig) {
                if (f >= t && f < t + step) {
                    out.push_back(f);
                }
            }
            if (out.empty()) {
                return false;
            }
            if (out.size() == 1 && (out[0] == t || out[0] == t + st(3))) {
                return false;
            }
            return true;
        }
        return false;
    }

    bool pfMatchesOrig(PfNode const& node, std::vector<int> const& flips, int step) {
        std::vector<int> want;
        for (int f : pf.orig) {
            if (f >= node.tick && f < node.tick + step) {
                want.push_back(f);
            }
        }
        return want == flips;
    }

    void pfStep(PlayLayer* layer, PlayerObject* p1) {
        int step = st(6);
        if (pf.idx < pf.frontier.size()) {
            auto& node = pf.frontier[pf.idx];
            int v = pf.variant;
            std::vector<int> flips;
            bool have = v <= 7 && pfVariant(node, v, step, flips);
            if (have) {
                RoutePoint from { node.tick, node.snap, node.held, node.hasB, node.lo, node.hi };
                pfOut = nullptr;
                pfStepLen = step;
                pfActive = true;
                auto t0 = std::chrono::steady_clock::now();
                int lived = routeSim(layer, p1, from, flips, step, true);
                pf.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                pfActive = false;
                ++pf.tests;
                if (pfOut && lived >= step) {
                    PfNode child;
                    child.snap = pfOut;
                    child.held = pfOutHeld;
                    child.onRoute = node.onRoute && pfMatchesOrig(node, flips, step);
                    child.tick = node.tick + step;
                    child.flips = node.flips;
                    child.flips.insert(child.flips.end(), flips.begin(), flips.end());
                    child.hasB = pfOutB;
                    child.lo = pfOutLo;
                    child.hi = pfOutHi;
                    child.y = pfOut->getPositionY();
                    pf.next.push_back(std::move(child));
                    ++pf.childrenOfNode;
                }
                else if (pfOut) {
                    pfFree.push_back(pfOut);
                }
                pfOut = nullptr;
            }
            // next variant: 0, 1, 2, then 3..6 only if nothing lived, then 7 (the old route's)
            if (v == 2 && pf.childrenOfNode > 0) {
                pf.variant = 7;
            }
            else if (v < 7) {
                pf.variant = v + 1;
            }
            else {
                pf.variant = 8;
            }
            if (pf.variant > 7) {
                pf.variant = 0;
                pf.childrenOfNode = 0;
                ++pf.idx;
            }
            return;
        }
        // the round is over: the old paths go, the new ones are thinned out (one per 6 units of
        // height and button state, the route's own path first, at most 8 spread over the heights)
        for (auto& n : pf.frontier) {
            pfGive(n);
        }
        pf.frontier.clear();
        ++pf.steps;
        std::sort(pf.next.begin(), pf.next.end(), [](PfNode const& a, PfNode const& b) { return a.y < b.y; });
        std::vector<PfNode> kept;
        std::set<int> seenKeys;
        auto key = [](PfNode const& n) { return static_cast<int>(std::floor(n.y / 6.f)) * 2 + (n.held ? 1 : 0); };
        for (int pass = 0; pass < 2; ++pass) {
            for (auto& n : pf.next) {
                if (!n.snap || n.onRoute != (pass == 0)) {
                    continue;
                }
                if (seenKeys.insert(key(n)).second) {
                    kept.push_back(std::move(n));
                    n.snap = nullptr;
                }
                else {
                    pfGive(n);
                }
            }
        }
        pf.next.clear();
        std::sort(kept.begin(), kept.end(), [](PfNode const& a, PfNode const& b) { return a.y < b.y; });
        if (kept.size() > static_cast<size_t>(PF_WIDTH)) {
            std::vector<PfNode> spread;
            for (size_t i = 0; i < static_cast<size_t>(PF_WIDTH); ++i) {
                size_t j = i * (kept.size() - 1) / (PF_WIDTH - 1);
                if (kept[j].snap) {
                    spread.push_back(std::move(kept[j]));
                    kept[j].snap = nullptr;
                }
            }
            for (auto& n : kept) {
                if (n.onRoute && n.snap) {
                    spread.push_back(std::move(n));
                    n.snap = nullptr;
                }
                pfGive(n);
            }
            kept = std::move(spread);
        }
        if (kept.empty()) {
            pfFail(layer, "found no way either");
            return;
        }
        int at = kept.front().tick;
        if (at >= pf.target) {
            PfNode win = std::move(kept[pfMiddle(kept)]);
            for (auto& n : kept) {
                if (n.snap != win.snap) {
                    pfGive(n);
                }
                n.snap = nullptr;
            }
            pfFinish(layer, win);
            pfGive(win);
            return;
        }
        // test 58: you're coming close: the next step of the middle path is given to you
        while (tickCount + st(48) >= pf.start && pf.start + step <= at) {
            auto const& pick = kept[pfMiddle(kept)];
            std::vector<int> part;
            for (int f : pick.flips) {
                if (f < pf.start + step) {
                    part.push_back(f);
                }
            }
            std::vector<PfNode> agree;
            for (auto& n : kept) {
                std::vector<int> mine;
                for (int f : n.flips) {
                    if (f < pf.start + step) {
                        mine.push_back(f);
                    }
                }
                if (mine == part) {
                    n.flips.erase(n.flips.begin(), n.flips.begin() + static_cast<long>(part.size()));
                    agree.push_back(std::move(n));
                    n.snap = nullptr;
                }
                else {
                    pfGive(n);
                }
            }
            kept = std::move(agree);
            pf.base.insert(pf.base.end(), part.begin(), part.end());
            pf.start += step;
            ++pf.commits;
            route.flips = pf.base;
        }
        if (tickCount + st(2) >= at) {
            pf.frontier = std::move(kept);
            pfFail(layer, "fell behind you");
            return;
        }
        pf.frontier = std::move(kept);
        pf.idx = 0;
        pf.variant = 0;
        pf.childrenOfNode = 0;
    }

    void routeTakeBack(PlayLayer* layer, PlayerObject* p1) {
        int deeper = routeStuckHere(route.death);
        if (route.groups.empty() || route.takebacks >= 8 + 6 * deeper || route.groups.back().first <= tickCount + 1) {
            if (pfStart(layer, p1) || beamStart(layer, p1)) {  // test 57: the pathfinder in wave / ship
                route.sprinting = false;
                return;
            }
            routeStuck(layer, fmt::format("no input in the second before it gets through ({} taken back, {} times stuck here before)",
                                  route.takebacks, deeper));
            return;
        }
        auto g = route.groups.back();
        route.groups.pop_back();
        // v3.0 test 37: timings within 3 ticks of the one that failed aren't tried again; earlier
        // AND later ones are (test 32-36 only looked earlier, and a jump that had to be a bit later
        // was never found: Stereo Madness 20%)
        for (int d = -st(10); d <= st(10); ++d) {  // test 40: was 3 (it walked one jump down 7 ticks at a time)
            route.bannedFirst.insert(g.first + d);
        }
        route.afterTakeback = true;
        while (!route.flips.empty() && route.flips.back() >= g.first) {
            route.flips.pop_back();
        }
        ++route.takebacks;
        route.sprinting = false;
        routeKeepCps(g.first);
    }

    // one test of the search. Latest first: an input that gets well past the death is taken (the
    // middle of the timings that do). v3.0 test 29: none does -> the one that got furthest is
    // taken anyway, and the next death gets its own search (test 28 wanted one input to clear
    // everything up to 0.2 s past the death, so a part that needs two quick inputs was "stuck")
    void routeSprintStep(PlayLayer* layer, PlayerObject* p1) {
        if (!route.orbFirst.empty() && route.windowHi < 0) {
            int t = route.orbFirst.front();
            route.orbFirst.erase(route.orbFirst.begin());
            if (t >= route.lower && t < route.death && !route.bannedFirst.count(t)) {
                bool tapMode = routeTapMode(t);
                bool reclick = routeReclickMode(t);
                auto const& cp = routeCpAtOrBefore(t);
                int cpTick = cp.tick;
                int length = route.death - cpTick + routeNeeded(t);
                int lived = routeSim(layer, p1, cp, reclick ? routeReclick(t) : routeWith(t, tapMode), length, false);
                ++route.orbTries;
                route.orbBest = std::max(route.orbBest, cpTick + lived - route.death);
                if (lived >= length) {
                    routeAccept(layer, p1, t, t, reclick ? 1 : 0);  // the orb's middle gets through: taken as it is
                    return;
                }
                if (cpTick + lived > route.bestEnd) {
                    route.bestEnd = cpTick + lived;
                    route.bestT = t;
                    route.bestV = 0;
                }
            }
            return;
        }
        if (route.cand < route.lower) {
            if (route.windowHi >= 0) {
                routeAccept(layer, p1, route.windowHi, route.lower, route.windowVariant);
            }
            else if (route.orbT >= 0) {
                routeAccept(layer, p1, route.orbT, route.orbT, route.orbV);  // test 38: toward the orb
            }
            else if (route.bestT >= 0 && route.bestEnd >= route.death + st(6)) {
                routeAccept(layer, p1, route.bestT, route.bestT, route.bestV);
            }
            else if (!route.fine) {
                route.fine = true;  // the quick pass (every 2-3 ticks) found nothing: now every tick
                route.cand = route.candStart;
                route.variant = 0;
            }
            else if (route.bandOffUntil < route.death) {
                // test 45: nothing works inside the band here: this stretch may go anywhere
                auto const& cp = routeCpAtOrBefore(route.death);
                if (cp.snap->m_isDart || cp.snap->m_isShip || route.death - route.cps.front().tick < st(720)) {
                    route.bandOffUntil = route.death + st(240);
                    route.sprinting = false;
                    routeKeepCps(routeCpAtOrBefore(std::max(route.death - st(480), route.cps.front().tick)).tick);
                }
                else {
                    routeTakeBack(layer, p1);
                }
            }
            else {
                routeTakeBack(layer, p1);
            }
            return;
        }
        int t = route.cand;
        int step = route.fine ? 1 : routeCoarseStep(t);
        if (route.bannedFirst.count(t)) {
            route.cand -= step;
            route.variant = 0;
            return;
        }
        bool tapMode = routeTapMode(t);
        bool reclickMode = routeReclickMode(t);
        int variants = (tapMode || reclickMode) ? 2 : 1;
        int v = route.windowHi >= 0 ? route.windowVariant : route.variant;
        auto flips = (reclickMode && v == 1) ? routeReclick(t) : routeWith(t, tapMode && v == 0);
        auto const& cp = routeCpAtOrBefore(t);
        int cpTick = cp.tick;
        int length = route.death - cpTick + routeNeeded(t);
        int lived = routeSim(layer, p1, cp, flips, length, false);
        bool ok = lived >= length;
        ++route.sprintTests;
        route.lowest = std::min(route.lowest, t);
        if (!ok) {
            // v3.0 test 38: does this input's path reach an orb (touched after the input)? Then the
            // next search can click that orb (51% of Stereo Madness: a jump, then the orb above the
            // pillar; the jump alone dies, so it never looked like the way)
            for (auto const& [ring, touched] : buf.orbTouches) {
                if (cpTick + touched > t && cpTick + lived >= route.death && cpTick + lived > route.orbEnd) {
                    route.orbT = t;
                    route.orbV = v;
                    route.orbEnd = cpTick + lived;
                    break;
                }
            }
        }
        if (cpTick + lived > route.bestEnd) {
            route.bestEnd = cpTick + lived;
            route.bestT = t;
            route.bestV = v;
        }
        if (route.windowHi >= 0) {
            // measuring the window of timings that work. v3.0 test 36: the WHOLE window (up to
            // 0.25 s, 2 ticks a step): test 35 stopped after 8 ticks, so "the middle" was still
            // the last moment possible and every easy jump came out late and frame perfect
            int wstep = st(2);
            if (!ok) {
                routeAccept(layer, p1, route.windowHi, std::min(route.windowHi, t + wstep), route.windowVariant);
            }
            else if (route.windowHi - t >= st(60) || t - wstep < route.lower) {
                routeAccept(layer, p1, route.windowHi, t, route.windowVariant);
            }
            else {
                route.cand -= wstep;
            }
            return;
        }
        if (ok && route.afterTakeback) {
            routeAccept(layer, p1, t, t, v);  // test 37: right after a take-back: this timing itself
            return;
        }
        if (ok && !route.fine) {
            // the quick pass found one: tick by tick from just above it, for the latest
            route.fine = true;
            route.variant = v;
            route.cand = std::min(t + step - 1, route.candStart);
            if (route.cand == t) {
                route.windowHi = t;
                route.windowVariant = v;
                --route.cand;
            }
            return;
        }
        if (ok) {
            route.windowHi = t;
            route.windowVariant = v;
            --route.cand;
            return;
        }
        if (v + 1 < variants) {
            route.variant = v + 1;
        }
        else {
            route.variant = 0;
            route.cand -= step;
        }
    }

    // grow the route at its end; false when there's nothing to do
    bool routeExtend(PlayLayer* layer, PlayerObject* p1) {
        if (route.stuck || route.cps.size() >= static_cast<size_t>(SNAP_MAX) - 4) {
            return false;
        }
        auto from = route.cps.back();
        int length = std::min(st(routeChunkTicks), tickCount + st(routeAheadTicks) - from.tick);  // v4.15: was 240 / 2400
        if (length < st(12)) {
            return false;
        }
        // v3.0 test 38: still holding in a mode where holding means jumping again on every landing
        // (a hold from the ship carried through a cube portal: it hopped along for no reason). Let
        // go here if that does no worse.
        if (from.held && !(from.snap->m_isDart || from.snap->m_isShip) && routeHeldAt(from.tick + 1) == from.held) {
            int r = std::max(from.tick, tickCount + 1);
            bool flipAtR = std::find(route.flips.begin(), route.flips.end(), r) != route.flips.end();
            if (!flipAtR && (route.flips.empty() || route.flips.back() < r)) {
                int keep = routeSim(layer, p1, from, route.flips, length, false);
                auto f = route.flips;
                f.push_back(r);
                if (routeSim(layer, p1, from, f, length, false) >= keep) {
                    route.flips.push_back(r);
                    route.groups.push_back({ r, r });
                }
            }
        }
        int lived = routeSim(layer, p1, from, route.flips, length, true);
        for (auto const& c : routeNewCps) {
            route.cps.push_back(c);
        }
        route.pos.resize(std::max(0, from.tick - route.posBase));
        route.pos.insert(route.pos.end(), routeRec.begin(), routeRec.end());
        int got = static_cast<int>(routeRec.size());
        route.changed = true;
        if (lived >= length && got >= length) {
            route.end = from.tick + length;
            if (route.end > route.frontier + st(120)) {
                route.takebacks = 0;  // well past the last hard spot: a new one gets its own 8
            }
            route.frontier = std::max(route.frontier, route.end);
            return true;
        }
        if (lived >= length) {
            // it stopped at something it can't go through (a portal it doesn't simulate)
            route.end = from.tick + got;
            route.death = route.end;
            routeStuck(layer, "a portal the hidden player can't take");
            return false;
        }
        route.end = from.tick + lived;
        route.frontier = std::max(route.frontier, route.end);
        std::vector<std::pair<int, int>> orbs;  // (first, last) touch ticks, absolute
        for (size_t i = 0; i < buf.orbTouches.size() && i < buf.orbTouchLast.size(); ++i) {
            orbs.push_back({ from.tick + buf.orbTouches[i].second, from.tick + buf.orbTouchLast[i] });
        }
        routeBeginSprint(from.tick + lived);
        route.orbRanges = orbs;
        // v3.0 test 35: orbs it went through on the way: a click in the middle of each is tried
        // first, the nearest to the death first (orb clicks came out too early / late / missing)
        for (auto it = orbs.rbegin(); it != orbs.rend(); ++it) {
            int mid = (it->first + it->second) / 2;
            if (mid >= route.lower && mid < route.death) {
                route.orbFirst.push_back(mid);
            }
        }
        return true;
    }

    void routeDraw(PlayerObject* p1) {
        auto* d = autoplay.trailNode;
        if (!d || (!route.changed && tickCount - route.drawnAt < st(6))) {  // test 49: redrawn ~40x a second
            return;
        }
        route.changed = false;
        route.drawnAt = tickCount;
        d->clear();
        int from = std::max(0, tickCount - route.posBase);
        CCPoint prev = p1->getPosition();
        int step = std::max(1, st(4));
        for (int k = from; k < static_cast<int>(route.pos.size()); k += step) {
            auto const& pt = route.pos[k];
            if (std::abs(pt.x - prev.x) < 150.f && std::abs(pt.y - prev.y) < 150.f) {
                d->drawSegment(prev, pt, 1.2f, { 0.35f, 1.f, 0.65f, 1.f });
            }
            prev = pt;
        }
        bool held = route.originHeld;
        for (int f : route.flips) {
            held = !held;
            int k = f - route.posBase - 1;
            if (f >= tickCount && k >= 0 && k < static_cast<int>(route.pos.size())) {
                d->drawDot(route.pos[k], held ? 3.f : 2.f, held ? ccColor4F { 0.3f, 0.95f, 1.f, 1.f } : ccColor4F { 1.f, 0.45f, 0.75f, 1.f });
            }
        }
        if (route.stuck) {
            int k = route.stuckAt - route.posBase - 1;
            if (k >= 0 && k < static_cast<int>(route.pos.size())) {
                d->drawDot(route.pos[k], 5.f, { 1.f, 0.2f, 0.2f, 1.f });
            }
        }
    }

    // v3.0 test 46: the route starts again from where you are, keeping its inputs still to come
    // (they're checked again from here). Used by the re-check and, since test 46, by a drift (test
    // 45 threw the whole route away on a 5-unit drift, right before a spike, with no time to plan)
    bool routeRebase(PlayLayer* layer, PlayerObject* p1) {
            std::vector<int> future;
            std::vector<RouteGroup> futureGroups;
            for (int f : route.flips) {
                if (f >= tickCount) {
                    future.push_back(f);
                }
            }
            for (auto const& g : route.groups) {
                if (g.first >= tickCount) {
                    futureGroups.push_back(g);
                }
            }
            // the button just before this tick's own inputs, as the old route had it
            bool heldNow = routeHeldAt(tickCount);
            routeStart(layer, p1);
            if (!route.active) {
                return false;
            }
            route.originHeld = heldNow;
            route.cps.front().held = heldNow;
            route.flips = future;
            route.groups = futureGroups;
        return true;
    }

    // a tick of autoplay with the route; false = the route has nothing here (the short planner goes on)
    // test 64: what you and the ghost touch, for the step check
    std::string stepWhat(PlayerObject* p) {
        auto obj = [](GameObject* o) {
            return o ? fmt::format("{}@{:.0f},{:.0f}", o->m_objectID, o->getPositionX(), o->getPositionY()) : std::string("-");
        };
        return fmt::format("y {:.2f} vy {:.3f} ground {} slope {} upside {} hit {} on {} slopeObj {}", p->getPositionY(), p->m_yVelocity,
            p->m_isOnGround ? 1 : 0, p->m_isOnSlope ? 1 : 0, p->m_isUpsideDown ? 1 : 0, obj(p->m_collidedObject), obj(p->m_lastGroundObject),
            obj(p->m_currentSlope));
    }

    void stepCheck(PlayLayer* layer, PlayerObject* p1) {
        auto& c = stepChk;
        if (!c.snap || c.tick != tickCount - 1 || p1->m_isDead) {
            return;
        }
        std::vector<int> flips;
        if (c.want != c.held) {
            flips.push_back(c.tick);
        }
        RoutePoint from { c.tick, c.snap, c.held, c.hasB, c.lo, c.hi };
        routeSim(layer, p1, from, flips, 1, false);
        auto* g = buf.ghost1;
        if (!g) {
            return;
        }
        ++c.steps;
        float d = std::max(std::abs(g->getPositionX() - p1->getPositionX()), std::abs(g->getPositionY() - p1->getPositionY()));
        if (d > 0.1f) {
            ++c.off;
        }
        if (d > c.maxD) {
            c.maxD = d;
            c.maxAt = p1->getPosition();
        }
        if (d > 0.5f && c.logged < 24) {
            ++c.logged;
            say("step check tick {} ({}{}): ghost {:.2f} units off after one tick at x {:.0f}", c.tick, MODE_NAMES[modeIndex(p1, nullptr)],
                c.want != c.held ? ", button changed" : "", d, p1->getPositionX());
            say("   you:   {}", stepWhat(p1));
            say("   ghost: {}", stepWhat(g));
            say("   before: {}", stepWhat(c.snap));
        }
        if (tickCount - c.lastSummary >= st(2400)) {
            c.lastSummary = tickCount;
            say("step check: {} ticks, {} off by more than 0.1, most {:.2f} at x {:.0f} y {:.0f}", c.steps, c.off, c.maxD, c.maxAt.x, c.maxAt.y);
            c.maxD = 0.f;
        }
    }

    // test 92: the FPS guard. Your usual frame time is learned (the fastest frames of the last few
    // seconds); while frames take over 15% longer than that, autoplay plans with less time a frame
    // and checks less often, and goes back up slowly once they're quick again
    double fpsScale = 1.0;
    double frameBest = 0.0;
    int frameBestAge = 0;
    double frameAvg = 0.0;
    int fpsLogged = 0;

    void frameGuard(double frameMs) {
        if (frameMs > 200.0) {
            return;  // a hitch (loading, pausing), not the normal speed
        }
        if (frameBest <= 0.0 || frameMs < frameBest || ++frameBestAge > 600) {
            frameBest = frameMs;
            frameBestAge = 0;
        }
        frameAvg = frameAvg <= 0.0 ? frameMs : frameAvg * 0.9 + frameMs * 0.1;
        double before = fpsScale;
        if (frameAvg > frameBest * 1.15) {
            fpsScale = std::max(0.25, fpsScale * 0.92);
        }
        else {
            fpsScale = std::min(1.0, fpsScale * 1.01);
        }
        if (before >= 0.5 && fpsScale < 0.5 && fpsLogged < 5) {
            ++fpsLogged;
            say("autoplay: frames are slow ({:.1f} ms, usually {:.1f}): it plans with less time a frame for now", frameAvg, frameBest);
        }
    }

    bool routeTick(PlayLayer* layer, PlayerObject* p1, int at) {
        if (snapAll.empty() || snapOwner != layer) {
            return false;
        }
        // test 92: a debug tool: only with Drift Check on, and every 8th tick (it ran every tick)
        bool sampleStep = buf.driftCheck && tickCount % 8 == 0;
        if (sampleStep) {
            stepCheck(layer, p1);
        }
        stepChk.tick = -1;
        // are you where the route said you'd be?
        if (route.active && tickCount - 1 >= route.origin) {
            int k = tickCount - 1 - route.posBase;
            if (k >= 0 && k < static_cast<int>(route.pos.size())) {
                auto want = route.pos[k];
                auto now = p1->getPosition();
                // v3.0 test 54: only a big difference (10 units) replans at once; a small one is left to
                // the re-check from you, which replans only if it finds a death (a 5-unit ship
                // difference replanned 0.3 s before a wave portal: Aquamarine 69%)
                if (!pf.active && (std::abs(want.x - now.x) > 10.f || std::abs(want.y - now.y) > 10.f)) {  // test 58: not while the pathfinder gives you its inputs
                    if (routeDrifts < 12) {
                        ++routeDrifts;
                        say("route drift at tick {} ({}): you're at {:.0f},{:.0f}, the route said {:.0f},{:.0f}, planning again from you", at,
                            MODE_NAMES[modeIndex(p1, nullptr)], now.x, now.y, want.x, want.y);
                    }
                    if (!routeRebase(layer, p1)) {
                        return false;
                    }
                }
            }
        }
        // a stuck route you got well past (the short planner found a way): a new one from you
        if (route.active && route.stuck && tickCount > route.stuckAt + st(60)) {
            routeReset();
        }
        if (!route.active) {
            routeStart(layer, p1);
            if (!route.active) {
                return false;
            }
        }
        // v3.0 test 30: what moves is only known well once you're close (the objects have been seen
        // moving). Every 0.05 s the next 1.25 s of the route are played again from you, with the
        // objects as they are now; if that dies sooner than the route said, the route is planned
        // again from you, keeping its inputs still to come (they're checked again from there)
        // v3.0 test 49: every 6 ticks (was 12), from where you really are, with the path compared too
        // v3.0 test 61: also while it looks for a way past a stuck spot further on, or the pathfinder
        // runs (tests 27-60 stopped checking then, so an object that moved into the path you were
        // following wasn't seen and you flew into it). Then only a death sooner than the one it
        // already knows about counts, and the path isn't re-anchored.
        bool busy = route.sprinting || pf.active;
        int checkEnd = route.end;
        if (pf.active) {
            checkEnd = pf.commits > 0 ? pf.start : std::min(route.end, pf.death);
        }
        // test 92: 20 times a second (was 40), 10 when frames are slow
        int recheckEvery = fpsScale < 0.6 ? st(24) : st(12);
        if (route.active && tickCount - route.lastRecheck >= recheckEvery && checkEnd - tickCount > st(6)) {
            route.lastRecheck = tickCount;
            RoutePoint here { tickCount, nullptr, buf.appliedInput };
            int length = std::min(checkEnd, tickCount + (fpsScale < 0.6 ? st(480) : st(720))) - tickCount;  // test 63: 3 s ahead (test 92: 2 s while frames are slow)
            int lived = routeSim(layer, p1, here, route.flips, length, true);
            // the route's path off from where you'll really go (more than 3 units, while both live):
            // the route is put back onto you, keeping its inputs
            // v3.0 test 56: the route was planned far ahead, where the ghost sees some parts slightly
            // differently (Aquamarine's ship parts: 10 units off at the same spots every time, also
            // without Click Between Frames). Seen from near you it's right, so when the next second
            // seen from you leaves the route by more than 4 units, the route is put back onto you
            // now (~1 s before the spot), keeping its inputs; at most every 0.25 s
            bool off = false;
            CCPoint offAt {};
            float offBy = 0.f;
            for (int k = 0; k < static_cast<int>(routeRec.size()) && k < lived; k += 2) {
                int i = tickCount + k - route.posBase;
                if (i < 0 || i >= static_cast<int>(route.pos.size())) {
                    break;
                }
                float d = std::max(std::abs(routeRec[k].x - route.pos[i].x), std::abs(routeRec[k].y - route.pos[i].y));
                if (d > 4.f) {
                    off = true;
                    offAt = route.pos[i];
                    offBy = d;
                    break;
                }
            }
            if (off && !busy && lived >= length && tickCount - route.lastAnchor >= st(60)) {
                route.lastAnchor = tickCount;
                if (routeRechecks < 16) {
                    ++routeRechecks;
                    int slopes = 0;
                    int b = static_cast<int>(std::floor(offAt.x / 64.f));
                    for (int kk = b - 2; kk <= b + 2; ++kk) {
                        auto it = buf.objIndex.find(kk);
                        if (it == buf.objIndex.end()) {
                            continue;
                        }
                        for (auto* o : it->second) {
                            if (o->m_objectType == GameObjectType::Slope && std::abs(o->m_positionX - offAt.x) < 90.f &&
                                std::abs(o->m_positionY - offAt.y) < 90.f) {
                                ++slopes;
                            }
                        }
                    }
                    say("route re-anchored on you at tick {}: {:.0f} units off ahead at x {:.0f} y {:.0f} ({} slopes near it), inputs kept", at,
                        offBy, offAt.x, offAt.y, slopes);
                }
                if (!routeRebase(layer, p1)) {
                    return false;
                }
                route.lastRecheck = tickCount;
            }
            // test 33: one re-check isn't enough unless the death is close (guesses about moving
            // objects wobble, and every replan changed the path you see)
            route.recheckFails = lived < length ? route.recheckFails + 1 : 0;
            if (lived < length && (lived < st(90) || route.recheckFails >= 2 || (busy && lived < length - st(6)))) {
                if (routeRechecks < 12) {
                    ++routeRechecks;
                    say("route re-check at tick {}: it now dies {} ticks ahead, not past {} (something moved): planned again from you", at,
                        lived, length);
                }
                if (!routeRebase(layer, p1)) {
                    return false;
                }
                route.lastRecheck = tickCount;
            }
        }
        // the route's saved states behind you aren't needed any more
        while (route.cps.size() > 1 && route.cps[1].tick <= tickCount) {
            snapFree.push_back(route.cps.front().snap);
            route.cps.erase(route.cps.begin());
        }

        // plan: a slice of the frame
        unsigned frame = CCDirector::get()->getTotalFrames();
        if (frame != autoplay.frame) {
            autoplay.frame = frame;
            autoplay.frameMs = 0.0;
        }
        double frameMs = std::max(1.0, CCDirector::get()->getDeltaTime() * 1000.0);
        frameGuard(frameMs);
        // v3.0 test 44: back to about half a frame (test 35's double time dropped the FPS)
#ifdef GEODE_IS_MOBILE
        double budget = std::clamp(frameMs * 0.5, 2.0, 5.0);
#else
        double budget = std::clamp(frameMs * 0.5, 2.0, 8.0);
#endif
        if (route.end - tickCount < st(60) || pf.active) {
            budget *= 1.5;  // the planned part is about to run out (test 58: or the pathfinder is racing you)
        }
        // test 92: never more than your Prediction Budget setting, and less while frames are slow
        budget = std::min(budget, std::max(2.0, buf.userBudget * 1.25)) * fpsScale;
        auto start = std::chrono::steady_clock::now();
        double left = budget - autoplay.frameMs;
        while (left > 0.2) {
            if (pf.active) {
                pfStep(layer, p1);
            }
            else if (beam.active) {
                beamStep(layer, p1);
            }
            else if (route.sprinting) {
                routeSprintStep(layer, p1);
            }
            else if (!routeExtend(layer, p1)) {
                break;
            }
            double used = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            left = budget - autoplay.frameMs - used;
        }
        sweepGhostLayer();
        autoplay.frameMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

        if (tickCount >= route.end && route.stuck) {
            return false;  // stuck here: the short planner looks after this part
        }
        // (test 28: while the route is being redone from a saved state behind you, you keep its
        // inputs: test 27 let the short planner press here, which put you off the route, and the
        // route started over from nothing again and again)
        // the button as the route has it for this tick
        bool want = route.originHeld;
        for (int f : route.flips) {
            if (f > tickCount) {
                break;
            }
            want = !want;
        }
        if (stepChk.snap && !p1->m_isDead && buf.driftCheck && (tickCount + 1) % 8 == 0) {
            // test 64: your state now, played one tick by the ghost next time
            copyState(stepChk.snap, p1);
            stepChk.tick = tickCount;
            stepChk.held = buf.appliedInput;
            stepChk.want = want;
            realBounds(layer, p1, stepChk.hasB, stepChk.lo, stepChk.hi);
        }
        autoplaySet(layer, want);
        autoplay.plan.clear();
        autoplay.verifyAt = -1;
        autoplay.planSafeUntil = at + std::max(0, route.end - tickCount);
        if (!route.stuck) {
            autoplay.killer = "the route said this was safe";
        }
        routeDraw(p1);
        return true;
    }

    void buildObjIndex(PlayLayer* layer) {
        buf.objIndex.clear();
        if (!layer->m_objects) {
            return;
        }
        uint64_t keep = COLLIDING_TYPES | INTERACT_TYPES | STOP_TYPES | SIZE_TYPES;
        for (auto* o : CCArrayExt<GameObject*>(layer->m_objects)) {
            if (!o) {
                continue;
            }
            auto type = static_cast<unsigned>(o->m_objectType);
            uint64_t bit = type < 64 ? (1ull << type) : 0;
            if (!(keep & bit) && speedPortalValue(o->m_objectID) <= 0.f) {
                continue;
            }
            buf.objIndex[static_cast<int>(std::floor(o->m_positionX / 64.f))].push_back(o);
        }
    }

