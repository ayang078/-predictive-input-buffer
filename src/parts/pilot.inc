// part: pilot.inc - v5.0 the pilot: the route planner plans the level ahead of you, and each click of yours goes in when that route needs it.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v5.0 the pilot. Until v4.15 each click was judged alone, by a forecast that assumes you never
    // click again; it could only ask "does this click crash", never "where does the route need it".
    // In the v4.15 logs 73 of 133 deaths (Cosmic Cyclone) were your NEXT click coming late after a
    // click the buffer had passed or saved.
    //
    // Now the route planner autoplay used (route.inc, pathfinder.inc, beam.inc) plans the level from
    // where you really are, a small share of every physics step, about 2.5 s ahead: which inputs the
    // level needs (press and release, every mode, orbs included), and for each one the window of
    // timings that work; it takes the middle of that window. Then:
    //   - your input of the same kind as the plan's next one, made before it (up to 12f early), waits
    //     and goes in when that planned input can: an early click becomes the planned click (in a
    //     wide window of timings that work, from 3 ticks past its start; in a narrow one, its middle)
    //   - an input the plan already had (you're on time or late inside its window) goes in at once
    //   - an input the plan doesn't want soon, or any input where there's no plan (still planning,
    //     no way found, a spot where its forecast went wrong, 2-player or dual), goes to the v4.15
    //     click-time judging as before; nothing is ever blocked
    // When you follow the plan, the game follows the plan and nothing has to be planned again. When
    // you leave it (late, or an input it didn't want), it's planned again from where you are.
    constexpr double PILOT_STEP_MS = 1.0;  // planning per physics step (a quarter of a 240/s step)
    constexpr double PILOT_RUSH_MS = 2.0;  // while the plan reaches less than 0.25 s ahead
    constexpr int PILOT_CHUNK = 48;        // ticks one route step plans at once (autoplay: 240)
    constexpr int PILOT_AHEAD = 600;       // how far ahead of you it plans (2.5 s; autoplay: 10 s)
    constexpr int PILOT_STEP_US = 4000;    // a step taking longer is cut off: its result would be
                                           // wrong, so the route starts over from you
    constexpr int PILOT_EARLY = 48;        // a click up to this early (12f) waits for the planned one
    constexpr float PILOT_DRIFT = 6.f;     // you this far from the planned path: planned again from you

    struct Pilot {
        PlayLayer* layer = nullptr;
        bool restart = true;
        bool indexed = false;
        int origin = 0;                 // tickCount the route was last started from you
        int lastOnPlan = -1;            // last tickCount you were where the plan had you
        // the last planned input you didn't make in time (for the death line)
        int missFlipClock = -100000, missHiClock = -100000;
        bool missDown = false;
        std::string restartWhy;
        int restartClock = -100000;
        // the last input the pilot decided
        int lastDecisionClock = -100000;
        int lastDecisionKind = 0;       // 1 at once (planned), 2 waited for the planned tick, 3 not wanted
        // the level session's totals
        int waited = 0, atOnce = 0, late = 0, notWanted = 0, noPlan = 0, restarts = 0, drifts = 0, cuts = 0;
        long long waitSum = 0;
        double msTotal = 0.0, msMax = 0.0;
        long long steps = 0;
        long long aheadSum = 0;
    } pilot;

    bool pilotPlaying(PlayLayer* layer) {
        return layer && !layer->m_isPlatformer && !layer->m_gameState.m_isDualMode && !(layer->m_level && layer->m_level->m_twoPlayerMode) &&
            !layer->m_levelEndAnimationStarted;
    }

    // the window of timings that work for the plan's input at tick f (when its search measured one)
    std::pair<int, int> pilotWindow(int f) {
        for (auto it = route.windows.rbegin(); it != route.windows.rend(); ++it) {
            if ((*it)[0] == f) {
                return { (*it)[1], (*it)[2] };
            }
        }
        return { f, f + st(2) };
    }

    // the button the plan has during physics step t
    bool pilotHeldDuring(int t) {
        return routeHeldAt(t + 1);
    }

    // the plan's last input at or before step t (-1 = none since it was started from you)
    int pilotLastFlip(int t) {
        int last = -1;
        for (int f : route.flips) {
            if (f > t) {
                break;
            }
            if (f > pilot.origin) {
                last = f;
            }
        }
        return last;
    }

    void pilotRestart(char const* why) {
        if (!pilot.restart) {
            pilot.restartWhy = why;
            pilot.restartClock = logClock;
        }
        pilot.restart = true;
    }

    // before each physics step: is the plan still yours, then plan a little further
    void pilotTick(PlayLayer* layer, PlayerObject* p1) {
        if (!buf.pilotOn || autoplay.active || !layer || !p1) {
            return;
        }
        if (pilot.layer != layer) {
            routeReset();
            pilot = {};
            pilot.layer = layer;
        }
        if (!pilotPlaying(layer) || p1->m_isDead || !buf.ghost1 || buf.owner != layer) {
            pilot.restart = true;
            return;
        }
        // the hidden players it plans with: 2 per step until all 112 are made (about 0.2 s)
        if (snapOwner != layer || snapAll.size() < static_cast<size_t>(SNAP_MAX + PF_SNAPS)) {
            makeSnapsUpTo(layer, 2);
            return;
        }
        if (!pilot.indexed || buf.objIndex.empty()) {
            buildObjIndex(layer);  // the level's objects by x, once a level (it plans past what GD gives it)
            pilot.indexed = true;
            return;
        }
        if (!buf.queue.empty() && !queueFromPilot) {
            pilotRestart("an input held back by the backup judging");  // planned again once it's in
            return;
        }
        // are you where the plan has you? (your position after the step that just ran)
        if (route.active && !pilot.restart) {
            int k = tickCount - 1 - route.posBase;
            if (k >= 0 && k < static_cast<int>(route.pos.size())) {
                auto want = route.pos[k];
                auto now = p1->getPosition();
                if (std::abs(want.x - now.x) > PILOT_DRIFT || std::abs(want.y - now.y) > PILOT_DRIFT) {
                    // an input of the plan you didn't make? (for the death line)
                    int f = pilotLastFlip(tickCount);
                    bool holdMode = p1->m_isDart || p1->m_isShip || p1->m_isRobot || p1->m_isSwing;
                    if (f >= 0 && pilotHeldDuring(f) != buf.appliedInput && (pilotHeldDuring(f) || holdMode)) {
                        int hi = pilotWindow(f).second;
                        pilot.missFlipClock = logClock - (tickCount - f);
                        pilot.missHiClock = logClock - (tickCount - hi);
                        pilot.missDown = pilotHeldDuring(f);
                    }
                    ++pilot.drifts;
                    pilotRestart("you left the planned path");
                }
                else {
                    pilot.lastOnPlan = tickCount;
                }
            }
            else if (k >= static_cast<int>(route.pos.size())) {
                pilotRestart("the plan fell behind you");
            }
        }
        // the saved states behind you aren't needed any more
        while (route.cps.size() > 1 && route.cps[1].tick <= tickCount) {
            snapFree.push_back(route.cps.front().snap);
            route.cps.erase(route.cps.begin());
        }
        auto start = std::chrono::steady_clock::now();
        if (pilot.restart || !route.active) {
            if (route.active || pilot.steps > 0) {
                ++pilot.restarts;
            }
            routeReset();
            routeStart(layer, p1);
            pilot.restart = false;
            pilot.origin = tickCount;
            if (!route.active) {
                return;
            }
        }
        double budget = route.end - tickCount < st(60) ? PILOT_RUSH_MS : PILOT_STEP_MS;
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        int reports = routeReports;
        routeReports = 1 << 20;  // its "route stuck" notes stay out of your console
        routeChunkTicks = PILOT_CHUNK;
        routeAheadTicks = PILOT_AHEAD;
        bool cut = false;
        double left = budget;
        while (left > 0.1 && route.active && !route.stuck) {
            buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(PILOT_STEP_US);
            buf.simDeadlineOn = true;
            buf.simAborted = false;
            bool more = true;
            if (pf.active) {
                pfStep(layer, p1);
            }
            else if (beam.active) {
                beamStep(layer, p1);
            }
            else if (route.sprinting) {
                routeSprintStep(layer, p1);
            }
            else {
                more = routeExtend(layer, p1);
            }
            if (buf.simAborted) {
                cut = true;
                break;
            }
            if (!more) {
                break;
            }
            left = budget - std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        }
        routeChunkTicks = 240;
        routeAheadTicks = 2400;
        routeReports = reports;
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        buf.clickExpired = false;
        sweepGhostLayer();
        if (cut) {
            ++pilot.cuts;
            pilotRestart("a planning step ran too long");
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        ++pilot.steps;
        pilot.msTotal += ms;
        pilot.msMax = std::max(pilot.msMax, ms);
        pilot.aheadSum += std::max(0, route.end - tickCount);
    }

    // the plan is good for deciding an input right now
    bool pilotReady(PlayLayer* layer, PlayerObject* p1) {
        if (!buf.pilotOn || autoplay.active || pilot.layer != layer || pilot.restart || !route.active || !pilotPlaying(layer) || !p1 ||
            p1->m_isDead) {
            return false;
        }
        int k = tickCount - route.posBase;  // where the plan has you after the step that just ran
        if (k < 0 || k >= static_cast<int>(route.pos.size())) {
            return false;
        }
        auto want = route.pos[k];
        auto now = p1->getPosition();
        if (std::abs(want.x - now.x) > PILOT_DRIFT || std::abs(want.y - now.y) > PILOT_DRIFT) {
            pilotRestart("you left the planned path");
            return false;
        }
        if (!untrusted.empty() && untrustedNear(sliceOf(p1))) {
            return false;  // its forecasts went wrong around here: the backup judging decides
        }
        return true;
    }

    // Your input `down`: which tick it should go in at, by the plan.
    //   0: no usable plan (the backup judging decides)
    //   1: now (the plan has it already: on time, or late inside its window)
    //   2: at *target (it waits for the planned tick)
    //   3: the plan doesn't want it soon (the backup judging decides)
    // a release changes the path in wave, ship and robot (and ends a dash); elsewhere it doesn't (a
    // cube's release only matters for jumping again on landing; it keeps its press's hold length)
    bool pilotReleaseMatters(PlayerObject* p1) {
        return p1 && (p1->m_isDart || p1->m_isShip || p1->m_isRobot || p1->m_isDashing);
    }

    int pilotDecide(PlayLayer* layer, PlayerObject* p1, bool down, int* target) {
        if (!down && !pilotReleaseMatters(p1)) {
            return 0;
        }
        if (!pilotReady(layer, p1)) {
            ++pilot.noPlan;
            return 0;
        }
        int next = tickCount + 1;  // the first step an input made now can go in at
        if (route.end < next + st(6) || (route.stuck && route.stuckAt <= next + st(60))) {
            ++pilot.noPlan;
            return 0;  // not planned that far yet, or no way found just ahead
        }
        if (pilotHeldDuring(next) == down) {
            int f = pilotLastFlip(next);
            if (f >= 0 && pilotHeldDuring(f) == down) {
                int hi = pilotWindow(f).second;
                if (next > f) {
                    ++pilot.late;
                    buf.planNote = next <= hi ? fmt::format("plan: {}t after the planned {}, still in time ({}t to spare)", next - f,
                                                    down ? "press" : "release", hi - next)
                                              : fmt::format("plan: {}t after the planned {}, {}t past the last timing that works", next - f,
                                                    down ? "press" : "release", next - hi);
                }
                else {
                    buf.planNote = fmt::format("plan: the planned {}, on time", down ? "press" : "release");
                }
            }
            else {
                buf.planNote = fmt::format("plan: the planned route has the button {} here", down ? "held" : "let go");
            }
            ++pilot.atOnce;
            return 1;
        }
        int f = -1;
        for (int t : route.flips) {
            if (t > next) {
                f = t;
                break;
            }
        }
        if (f < 0 || f > route.end) {
            ++pilot.notWanted;
            return 3;
        }
        // Not always the middle: inside a wide window, as soon as it's safely in (3 ticks past its
        // first timing that works), so a click that's already in time isn't held for nothing; in a
        // narrow window (under 8 ticks), its middle. Going in off the planned tick means it's planned
        // again from you right after.
        auto [lo, hi] = pilotWindow(f);
        int margin = hi - lo >= st(8) ? st(3) : (hi - lo) / 2;
        int earliest = std::min(f, lo + margin);
        if (earliest - next > st(PILOT_EARLY)) {
            ++pilot.notWanted;
            return 3;
        }
        if (next >= earliest) {
            buf.planNote = fmt::format("plan: inside the window of the planned {} ({:+}t to {:+}t from yours), at once", down ? "press" : "release",
                lo - next, hi - next);
            ++pilot.atOnce;
            return 1;
        }
        *target = earliest;
        ++pilot.waited;
        pilot.waitSum += earliest - next;
        buf.planNote = lo < hi ? fmt::format("plan: the planned {}, {}t after yours (timings that work: {:+}t to {:+}t from yours)",
                                     down ? "press" : "release", earliest - next, lo - next, hi - next)
                               : fmt::format("plan: the planned {}, {}t after yours", down ? "press" : "release", earliest - next);
        return 2;
    }

    // an input made while a planned one is still waiting: the plan's next input of its kind after
    // that one, if it's near (else -1, and it's shifted with the waiting one as before)
    int pilotFollow(PlayLayer* layer, PlayerObject* p1, bool down) {
        if (!queueFromPilot || buf.queue.empty() || (!down && !pilotReleaseMatters(p1)) || !pilotReady(layer, p1)) {
            return -1;
        }
        int last = tickCount + 1 + buf.queue.back().ticksLeft;  // the tick the waiting one goes in at
        if (pilotHeldDuring(last) == down) {
            return -1;
        }
        for (int t : route.flips) {
            if (t > last) {
                if (t <= route.end && t - last <= st(PILOT_EARLY)) {
                    buf.planNote = fmt::format("plan: the planned {}, {}t after yours", down ? "press" : "release", t - tickCount - 1);
                    return t;
                }
                break;
            }
        }
        return -1;
    }

    // v5.0: you just changed size or mode (in the step that just ran): next to which portal, and where
    void portalLearn(PlayLayer* layer, PlayerObject* p1) {
        if (portalCal.layer != layer) {
            portalCal = {};
            portalCal.layer = layer;
        }
        if (!p1 || p1->m_isDead) {
            portalCal.have = false;
            return;
        }
        bool mini = p1->m_vehicleSize < 1.f;
        int mode = static_cast<int>(portalTypeOf(p1));
        float x = p1->getPositionX();
        bool sizeChanged = portalCal.have && mini != portalCal.mini && std::abs(x - portalCal.x) < 30.f;
        bool modeChanged = portalCal.have && mode != portalCal.mode && std::abs(x - portalCal.x) < 30.f;
        portalCal.have = true;
        portalCal.mini = mini;
        portalCal.mode = mode;
        portalCal.x = x;
        if ((!sizeChanged && !modeChanged) || buf.objIndex.empty()) {
            return;
        }
        GameObject* best = nullptr;
        float bestDx = 1e9f;
        int b = static_cast<int>(std::floor(x / 64.f));
        for (int k = b - 3; k <= b + 1; ++k) {
            auto it = buf.objIndex.find(k);
            if (it == buf.objIndex.end()) {
                continue;
            }
            for (auto* o : it->second) {
                auto type = o->m_objectType;
                bool fits = (modeChanged && type == static_cast<GameObjectType>(mode)) ||
                    (sizeChanged && ((type == GameObjectType::MiniSizePortal && mini) || (type == GameObjectType::RegularSizePortal && !mini)));
                if (!fits) {
                    continue;
                }
                float dx = x - o->getPositionX();
                if (std::abs(dx) > 90.f || std::abs(p1->getPositionY() - o->getPositionY()) > 150.f) {
                    continue;
                }
                if (std::abs(dx) < std::abs(bestDx)) {
                    best = o;
                    bestDx = dx;
                }
            }
        }
        if (best && !portalCal.at.contains(best)) {
            portalCal.at[best] = bestDx;
            ++portalCal.learned;
            if (fullLog.open) {
                fullWrite(fmt::format("[{:>6}] portal: you took obj {} at {:+.1f} units from its middle; forecasts take it there from now on",
                    logClock, best->m_objectID, bestDx));
            }
        }
    }

    void pilotNoteDecision(int kind) {
        pilot.lastDecisionClock = logClock;
        pilot.lastDecisionKind = kind;
    }

    // leaving the level: the planner lets go of it (the snapshots go with dropSnaps in onQuit)
    void pilotEnd() {
        if (pilot.layer && !autoplay.active) {
            routeReset();
            buf.objIndex.clear();
        }
        pilot = {};
    }

    bool pilotDeathCause(PlayerObject* player, std::string* out) {
        if (!pilot.layer || pilot.lastDecisionClock < 0) {
            return false;
        }
        // a planned input you hadn't made when you died (checked right now), or missed just before
        if (route.active && !pilot.restart) {
            int f = pilotLastFlip(tickCount);
            bool holdMode = player->m_isDart || player->m_isShip || player->m_isRobot || player->m_isSwing;
            if (f >= 0 && pilotHeldDuring(f) != buf.appliedInput && (pilotHeldDuring(f) || holdMode) &&
                logClock - (tickCount - f) >= fullLog.lastMatterClock) {
                int hi = pilotWindow(f).second;
                *out = fmt::format("PLAN, YOUR CLICK LATE: the planned route needed your {} {}t before this{}; it hadn't come",
                    pilotHeldDuring(f) ? "press" : "release", tickCount - f,
                    hi > f ? fmt::format(" (timings up to {}t before this worked)", std::max(0, tickCount - hi)) : std::string());
                return true;
            }
        }
        if (pilot.missFlipClock >= fullLog.lastMatterClock && logClock - pilot.missFlipClock <= st(120)) {
            *out = fmt::format("PLAN, YOUR CLICK LATE: the planned route needed your {} {}t before this (timings up to {}t before this "
                               "worked); it hadn't come",
                pilot.missDown ? "press" : "release", logClock - pilot.missFlipClock, std::max(0, logClock - pilot.missHiClock));
            return true;
        }
        if (pilot.lastDecisionClock != fullLog.lastMatterClock) {
            return false;  // the last input that mattered was the backup judging's: its own cause
        }
        if (pilot.lastDecisionKind == 3) {
            *out = "OFF PLAN: your last input was one the planned route didn't want there (the backup judging decided it)";
            return true;
        }
        if (route.active && !pilot.restart && pilot.lastOnPlan >= tickCount - 1 && route.end > tickCount + 1) {
            *out = "PLAN WRONG: you were where the planned route had you and it said you'd live here; the level does something its "
                   "forecast doesn't (this spot uses the backup judging for the rest of the session)";
            distrustAround(player->getPositionX(), "a death on the planned route");
            return true;
        }
        if (pilot.restartClock >= fullLog.lastMatterClock) {
            *out = fmt::format("PLAN LOST: the plan was given up {}t before this ({}) and there was no new one in time",
                logClock - pilot.restartClock, pilot.restartWhy);
            return true;
        }
        return false;
    }

    std::string pilotSummary() {
        if (!buf.pilotOn) {
            return {};
        }
        int decided = pilot.waited + pilot.atOnce;
        return fmt::format("pilot: {} inputs went in by the planned route ({} waited for the planned tick, avg {:.1f}t; {} at once, {} of them "
                           "late) | {} the plan didn't want soon, {} with no plan ready (both to the backup judging) | planned again "
                           "{} times ({} times you left its path), {} steps cut off | {:.2f} ms a step on average, most {:.2f} ms, "
                           "{:.0f}t planned ahead on average",
            decided, pilot.waited, pilot.waited > 0 ? static_cast<double>(pilot.waitSum) / pilot.waited : 0.0, pilot.atOnce, pilot.late,
            pilot.notWanted, pilot.noPlan, pilot.restarts, pilot.drifts, pilot.cuts,
            pilot.steps > 0 ? pilot.msTotal / static_cast<double>(pilot.steps) : 0.0, pilot.msMax,
            pilot.steps > 0 ? static_cast<double>(pilot.aheadSum) / static_cast<double>(pilot.steps) : 0.0);
    }
