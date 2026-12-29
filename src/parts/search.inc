// part: search.inc - The 4 ms time limit, path drawing, decided(), mode scorers (wave, robot, spider, ufo, ship) and the delay searches.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v2.70: how long the current click has been processed so far (0 outside a click)
    double clickMs() {
        return clickTimed ? std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - clickStart).count() : 0.0;
    }

    // v2.78.4: 1.25x (was 2x): with the searches now sharing the click's time, a whole save
    // stays close to the budget
    // v4.3: every limit stays under the click's hard 4 ms deadline (handleButton): past it the
    // forecasts are cut off mid-run, and v4.2 lost whole searches and finished saves to that
    static constexpr double HARD_MS = 4.0;
    double capMs(double ms) {
        return std::min(ms, HARD_MS * 0.9);
    }

    bool clickOverTime() {
        return clickMs() > capMs(buf.budgetMs * 1.25);
    }

    // v2.78.4: what's left of the click's time for a search. Each search used to get the full
    // budget on its own, on top of the base run, memory try and orb checks before it, so a
    // wave save on GRIEF could take 2-3 frames at 240 fps.
    // v2.80.2: but always at least half the budget. Orb alignment (up to 1.75x since v2.79)
    // could use all of it, and the normal search then stopped after one delay ("prediction
    // budget hit at +1 ticks" on almost every click near an orb, Heliopolis).
    double searchBudget() {
        return clickTimed ? std::max(capMs(buf.budgetMs) - clickMs(), 0.0) : buf.budgetMs;  // v3.6.x: share what is left
    }

    struct ClickTimer {
        ClickTimer() {
            clickStart = std::chrono::steady_clock::now();
            clickTimed = true;
        }
        ~ClickTimer() {
            clickTimed = false;
        }
    };

    // v4.5 (Plan ahead): a run that reached your next orb alive only counts if that orb can still
    // be clicked: it's clicked in the middle of the stretch you're inside it, then a quarter and
    // three quarters in (each a run of its own). With `all`, every one of those is tried (to score
    // how easy the orb is), otherwise the first that makes it is enough.
    struct OrbAhead {
        int planned = 0;  // click times to try
        int tried = 0;
        int made = 0;
        int span = 0;     // ticks you're inside the orb
    };
    OrbAhead lastAhead;

    int orbAhead(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter,
        int stopAt, int ret, bool all) {
        lastAhead = {};
        if (ret < stopAt || !buf.orbGoal || buf.goalTick < 0 || !buf.goalRing || buf.goalClickAt >= 0 || (dual && p2) ||
            buf.recordPath || buf.plan || buf.simFrom || buf.simAborted || clickMs() > HARD_MS * 0.7) {
            return ret;
        }
        int lo = buf.goalTick;
        int hi = std::max(lo, buf.goalEnd >= 0 ? buf.goalEnd : buf.goalLastTouch);
        int n = hi - lo;
        std::vector<int> times;
        for (int t : { lo + n / 2, lo + n / 4, lo + (3 * n) / 4 }) {
            if (std::find(times.begin(), times.end(), t) == times.end()) {
                times.push_back(t);
            }
        }
        lastAhead.planned = static_cast<int>(times.size());
        lastAhead.span = n + 1;

        // what the callers read about the run stays the plain run's
        GameObject* ring = buf.goalRing;
        int goalTick = buf.goalTick, goalEnd = buf.goalEnd, goalLast = buf.goalLastTouch;
        int orbUsed = buf.orbUsedTick, firstOrb = buf.firstOrbTick, lastOrb = buf.lastOrbTick, laterOrb = buf.laterOrbTick;
        int autoOrb = buf.autoOrbTick;  // v4.20
        bool laterTouched = buf.laterOrbTouched, touched = buf.touchedOrb, switched = buf.lastRunSwitched, died = buf.ghostDied;
        bool portal = buf.ghostHitPortal;
        int leftGround = buf.leftGroundTick, turn = buf.turnTick;
        float clear = buf.minClear;
        bool capture = buf.captureKiller;
        buf.captureKiller = false;
        buf.goalTap = std::clamp(holdEstimate(), st(2), st(12));

        int best = -1;
        for (int t : times) {
            if (clickMs() > HARD_MS * 0.75 || clickOverTime()) {
                break;
            }
            buf.goalClickAt = t;
            buf.branchRing = ring;
            SimEnd e;
            int r = simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, &e);
            buf.goalClickAt = -1;
            buf.branchRing = nullptr;
            if (buf.simAborted) {
                break;
            }
            ++lastAhead.tried;
            best = std::max(best, r);
            if (r >= stopAt) {
                ++lastAhead.made;
                if (!all) {
                    break;
                }
            }
        }

        buf.captureKiller = capture;
        buf.goalRing = ring;
        buf.goalTick = goalTick;
        buf.goalEnd = goalEnd;
        buf.goalLastTouch = goalLast;
        buf.orbUsedTick = orbUsed;
        buf.autoOrbTick = autoOrb;
        buf.firstOrbTick = firstOrb;
        buf.lastOrbTick = lastOrb;
        buf.laterOrbTick = laterOrb;
        buf.laterOrbTouched = laterTouched;
        buf.touchedOrb = touched;
        buf.lastRunSwitched = switched;
        buf.ghostDied = died;
        buf.ghostHitPortal = portal;
        buf.leftGroundTick = leftGround;
        buf.turnTick = turn;
        buf.minClear = clear;
        if (lastAhead.made > 0 || lastAhead.tried < lastAhead.planned) {
            return ret;  // a click inside the orb makes it (or out of time: the plain run stands)
        }
        ++buf.aheadFails;
        return std::min(best, stopAt - 1);  // no click inside the next orb makes it
    }

    int simulateOrbs(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter,
        int stopAt, SimEnd* end) {
        buf.orbClick = buf.assumeOrbs;
        buf.touchedOrb = false;
        int first = simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, end);
        first = orbAhead(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, first, false);
        if (buf.manualWaveExitedBounds || !buf.tryBothOrbs || !buf.smart || !buf.touchedOrb || first >= stopAt || clickOverTime()) {
            return first;
        }
        if (buf.assumeOrbs && buf.autoOrbTick < 0 && !buf.simAborted) {
            return first;  // v4.25: no orb was clicked for you on the way, so the three other ways to click them are this same run
        }
        SimEnd firstEnd = *end;
        buf.orbClick = !buf.assumeOrbs;
        int second = simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, end);
        second = orbAhead(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, second, false);
        buf.orbClick = buf.assumeOrbs;
        if (firstEnd != SimEnd::StopSearch) {
            *end = SimEnd::Ok;
        }
        if (buf.manualWaveExitedBounds) return first;
        int best = std::max(first, second);
        // v2.26: some orbs only work when clicked at a specific moment inside them (levels
        // like Orbit). The ghost's orb clicks are also tried 3 and 6 ticks into the orb.
        // v4.2: plan ahead does this too: you won't hit every later orb on its first tick
        if ((buf.orbTiming || (buf.planNow && clickMs() < HARD_MS * 0.3)) && best < stopAt && !clickOverTime()) {
            for (int late : { 3, 6 }) {
                buf.orbClick = true;
                buf.orbClickDelay = st(late);
                SimEnd lateEnd;
                int ret = simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, &lateEnd);
                ret = orbAhead(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, ret, false);
                buf.orbClickDelay = 0;
                buf.orbClick = buf.assumeOrbs;
                if (buf.manualWaveExitedBounds) return best;
                best = std::max(best, ret);
                if (best >= stopAt || clickOverTime()) {
                    break;
                }
            }
        }
        return best;
    }

    // Ghost 1's position after every tick of one run (until it dies or is safe).
    std::vector<CCPoint> recordRun(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon,
        int releaseAfter, bool* died = nullptr) {
        std::vector<CCPoint> path;
        buf.recordPath = &path;
        buf.orbClick = buf.assumeOrbs;
        SimEnd end;
        simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, delay + horizon, &end);
        buf.recordPath = nullptr;
        if (died) {
            *died = buf.ghostDied;
        }
        return path;
    }

    // v2.11 path view (F10): red = what your input would have done right now, green = what
    // the game actually gets. A dot marks where a delayed input fires, a red dot a crash.
    void drawPath(std::vector<CCPoint> const& path, int delay, ccColor4F color, bool died) {
        for (size_t i = 1; i < path.size(); ++i) {
            buf.pathNode->drawSegment(path[i - 1], path[i], 1.2f, color);
        }
        if (delay > 0 && delay <= static_cast<int>(path.size())) {
            buf.pathNode->drawDot(path[delay - 1], 3.f, { 1.f, 1.f, 1.f, 0.9f });
        }
        if (died && !path.empty()) {
            buf.pathNode->drawDot(path.back(), 4.f, { 1.f, 0.2f, 0.2f, 1.f });
        }
    }

    void showPaths(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int chosen, bool down, int horizon, int releaseAfter) {
        if (!buf.showPath || !buf.pathNode) {
            return;
        }
        buf.pathNode->clear();
        buf.pathHoldUntil = tickCount + st(45);
        bool nowDied = false;
        auto now = recordRun(layer, p1, p2, dual, 0, down, horizon, releaseAfter, &nowDied);
        ccColor4F red { 1.f, 0.3f, 0.3f, 0.85f };
        ccColor4F green { 0.3f, 1.f, 0.5f, 0.9f };
        drawPath(now, 0, chosen > 0 ? red : (nowDied ? red : green), nowDied);
        if (chosen > 0) {
            bool died = false;
            auto delayed = recordRun(layer, p1, p2, dual, chosen, down, horizon, releaseAfter, &died);
            drawPath(delayed, chosen, green, died);
        }
        // v2.13: spots on this path where the memory has seen you die a lot.
        if (buf.learn && !memory.empty()) {
            int last = INT_MIN;
            for (auto const& point : now) {
                int slice = static_cast<int>(std::floor(point.x / SLICE));
                if (slice != last && memoryRisky(slice)) {
                    buf.pathNode->drawDot(point, 3.5f, { 1.f, 0.6f, 0.1f, 0.95f });
                }
                last = slice;
            }
        }
    }

    // v2.4: record the ghost run for the input that was actually made (drift check).
    void startDrift(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter) {
        finishDrift("");
        if (!buf.driftCheck) {
            return;
        }
        drift.path = recordRun(layer, p1, p2, dual, delay, down, horizon, releaseAfter);
        drift.active = !drift.path.empty();
        // v2.38: a normal click is handled before the tick runs, so the first comparison is
        // one update later. A mid-tick (CBF) click is handled inside the tick, so the ghost's
        // first (partial) step ends at the very next tick start: compare from there.
        drift.index = buf.firstStep < 1.f ? 0 : -1;
        drift.compared = 0;
        drift.maxErr = 0.f;
        drift.maxAt = 0;
    }

    // How far a recorded forecast is compared with what you really do, given the orbs in it. Your
    // click used an orb: until the forecast reaches the next one. Otherwise until it touches its first
    // orb (it clicks later orbs by itself; you may not, or not on that tick).
    // v4.20: only a press uses an orb itself. A release's forecast that clicked an orb within 2 ticks
    // was taken as "your click used the orb" and compared through the forecast's own orb click (Shardscapes:
    // you let go just after a green orb, the forecast clicked an orb and flipped, you didn't: "forecast
    // wrong", spot switched off). And no comparison goes past an orb click the forecast made for you.
    int orbCheckLimit(int limit, int delay, bool down) {
        bool ownOrb = down && buf.orbUsedTick >= 0 && buf.orbUsedTick <= delay + st(2) &&
            (buf.autoOrbTick < 0 || buf.autoOrbTick > buf.orbUsedTick);
        if (ownOrb) {
            if (buf.laterOrbTick >= 0) {
                limit = std::min(limit, buf.laterOrbTick);
            }
        }
        else if (buf.firstOrbTick >= 0) {
            limit = std::min(limit, buf.firstOrbTick);
        }
        if (buf.autoOrbTick >= 0) {
            limit = std::min(limit, buf.autoOrbTick);
        }
        return limit;
    }

    // v4.9 full log: see LogCheck (next to FullLog)
    void recordLogCheck(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter,
        bool fromTrust) {
        logPending = {};
        logPending.releaseAt = down && releaseAfter >= 0 ? delay + releaseAfter : -1;  // v4.18
        if (fromTrust) {
            logPending.path = trust.path;
            logPending.limit = trust.limit;
        }
        else {
            if (clickMs() > HARD_MS * 0.55 || buf.simAborted) {
                // v4.11: no time to record the path, but this click's own run for this timing says
                // until when it vouched for you (so a death after that isn't called a wrong forecast)
                if (delay >= 0 && delay < static_cast<int>(buf.safeWhyByDelay.size()) && (buf.safeWhyByDelay[delay] >= -1 || buf.safeWhyByDelay[delay] == -3)) {
                    logPending.safeWhy = buf.safeWhyByDelay[delay];
                    logPending.safeAt = buf.safeAtByDelay[delay];
                    logPending.steered = p1->m_isDart || p1->m_isShip || (dual && p2 && (p2->m_isDart || p2->m_isShip));
                    logPending.index = 0;
                    logPending.recorded = true;
                    logPending.active = false;
                }
                return;  // no time left: this input's path isn't checked
            }
            buf.recordPath = &logPending.path;
            buf.recordNotes = &logPending.notes;
            buf.recordTouch = &logPending.touch;  // v4.24
            bool orbClick = buf.orbClick, orbAfter = buf.orbAfterFirst;
            buf.orbClick = buf.trustOrbAligned ? false : buf.assumeOrbs;
            buf.orbAfterFirst = buf.trustOrbAligned;
            SimEnd re;
            simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, delay + horizon, &re);
            buf.recordPath = nullptr;
            buf.recordNotes = nullptr;
            buf.recordTouch = nullptr;
            buf.orbClick = orbClick;
            buf.orbAfterFirst = orbAfter;
            if (buf.simAborted) {
                logPending.path.clear();
                logPending.notes.clear();
                return;
            }
            int limit = orbCheckLimit(static_cast<int>(logPending.path.size()), delay, down);  // v4.20
            if (p1->m_isRobot && down && releaseAfter > 0) {
                limit = std::min(limit, delay + releaseAfter);  // your real hold can differ from the forecast's
            }
            logPending.limit = std::min(limit, st(120));
        }
        logPending.safeWhy = buf.runSafeWhy;
        logPending.safeAt = buf.runSafeAt;
        logPending.steered = p1->m_isDart || p1->m_isShip || (dual && p2 && (p2->m_isDart || p2->m_isShip));
        logPending.index = buf.firstStep < 1.f ? 0 : -1;
        logPending.recorded = true;
        logPending.active = !logPending.path.empty();
    }

    // After every buffer decision: drift check + path view for the input the game gets.
    // v2.70: the extras after the search (robust check, drift check, path view) are skipped
    // once the click has used up its time, so one click can't stall a frame for long. The
    // search itself keeps its budget.
    void decided(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter) {
        memoryNote(p1, delay);
        if (delay > 0) {
            markSave(p1, p2, delay);  // v4.14
        }
        trust.active = false;
        saveWatch.active = false;
        // v4.3 trust check: a save (not wave or ship: those are steered input by input) with time to spare
        bool steered = p1->m_isDart || p1->m_isShip || (p2 && (p2->m_isDart || p2->m_isShip));
        if (delay > 0 && buf.planAhead && !steered && clickMs() < HARD_MS * 0.6) {
            // v4.4: recorded the way the save was judged (an orb alignment: your click is the orb
            // click, later orbs are clicked after it)
            trust.path.clear();
            buf.recordPath = &trust.path;
            bool orbClick = buf.orbClick, orbAfter = buf.orbAfterFirst;
            buf.orbClick = buf.trustOrbAligned ? false : buf.assumeOrbs;
            buf.orbAfterFirst = buf.trustOrbAligned;
            SimEnd re;
            simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, delay + horizon, &re);
            buf.recordPath = nullptr;
            buf.orbClick = orbClick;
            buf.orbAfterFirst = orbAfter;
            int limit = orbCheckLimit(static_cast<int>(trust.path.size()), delay, down);  // v4.20
            if (p1->m_isRobot && releaseAfter > 0) {
                limit = std::min(limit, delay + releaseAfter);  // your real hold can differ from the forecast's
            }
            trust.limit = std::min(limit, st(90));
            trust.active = !buf.simAborted && trust.limit > delay + st(4);
            trust.index = buf.firstStep < 1.f ? 0 : -1;
            trust.haveLast = false;  // v4.15
            trust.slice = sliceOf(p1);
            trust.delay = delay;
            // v4.4: only a robot's height depends on the hold (a cube's forecast ends at its landing)
            trust.release = down && releaseAfter >= 0 && p1->m_isRobot ? delay + releaseAfter : -1;
            trust.tapEnd = down && releaseAfter >= 0 ? delay + releaseAfter : -1;  // v4.18
            trust.heldPast = false;
        }
        // v4.11: no recorded forecast for this save: watch it by its forecast's safe end instead
        if (delay > 0 && buf.planAhead && !steered && !trust.active && delay < static_cast<int>(buf.safeAtByDelay.size()) &&
            buf.safeWhyByDelay[delay] >= 0) {
            saveWatch.active = true;
            saveWatch.slice = sliceOf(p1);
            saveWatch.delay = delay;
            saveWatch.clickTick = tickCount;
            saveWatch.safeAt = buf.safeAtByDelay[delay];
            saveWatch.until = buf.safeAtByDelay[delay];  // v4.13: not past it (a landing's includes its settle)
        }
        // v4.14: every judged input's forecast is checked against what really happens (it was only
        // with the full log open); where it goes clearly wrong, the spot is left alone
        recordLogCheck(layer, p1, p2, dual, delay, down, horizon, releaseAfter, trust.active);  // v4.9
        logPending.clickX = p1->getPositionX();
        if (!fullLog.open && logPending.recorded) {
            logCheck = std::move(logPending);
            logPending = {};
        }
        if (clickMs() > HARD_MS * 0.75) {
            finishDrift("");  // no time left for the debug runs this click
            return;
        }
        startDrift(layer, p1, p2, dual, delay, down, horizon, releaseAfter);
        showPaths(layer, p1, p2, dual, delay, down, horizon, releaseAfter);
    }

    // Full wave look-ahead from the setting (mini = 15 less).
    int fullWaveHorizon(bool mini) {
        int wh = std::clamp(buf.waveHorizon, 20, 160);
        return st(mini ? std::max(20, wh - 15) : wh);  // v4.6: 65 normal / 50 mini
    }

    // v2.83 two clicks ahead: a run can crash only because the ghost never clicks again (the
    // next obstacle needs your next click). One more tap is tried 8 / 16 / 26 ticks before the
    // crash, but never sooner than 24 ticks after this click (a real second click, not a
    // double tap). If it then lives 40 ticks past the old crash (or the whole look-ahead), the
    // crash wasn't this click's. Returns when that tap is (ticks after the click), or -1.
    constexpr int NEXT_CLICK_MARGINS[] = { 8, 16, 26 };
    constexpr int NEXT_CLICK_MIN = 24;

    int nextClickAt(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter,
        int ret) {
        if (!(buf.nextClick || buf.planNow) || ret >= horizon || ret < st(NEXT_CLICK_MIN + 8)) {
            return -1;
        }
        int length = std::min(horizon, ret + st(40));
        for (int margin : NEXT_CLICK_MARGINS) {
            int at = ret - st(margin);
            if (at < st(NEXT_CLICK_MIN) || clickOverTime()) {
                break;
            }
            buf.retapAt = at;
            SimEnd e;
            int r = simulate(layer, p1, p2, dual, delay, down, length, releaseAfter, length, &e);
            buf.retapAt = -1;
            if (r >= length) {
                return at;
            }
        }
        return -1;
    }

    // v2.6 orb alignment: a press made a little before reaching an orb would be wasted
    // (or jump off the ground instead). Find the delay that lands the press inside the
    // orb, like the cube buffer does for jumps. Returns that delay, or 0.
    // v2.78 hard orb timings (Orbit): every tick you're inside the orb is tried (not just the
    // first 6), the orbs after this one are clicked in the prediction too (with a few
    // timings each), and of the timings that are fully safe the middle one is picked, so a
    // real run a hair off still makes it; with robust saves it must also survive starting
    // half a tick ahead / behind.
    int alignOrb(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int horizon, int releaseAfter, int learned, int maxDelay,
        int* landed) {
        int window = st(std::clamp(buf.orbWindow, 1, 64));
        int found = 0;
        SimEnd end;
        buf.orbClick = false;  // the press being tested is the orb click
        buf.orbWasTiming = false;
        buf.orbAfterFirst = true;
        struct Reset {
            ~Reset() {
                buf.orbClick = buf.assumeOrbs;
                buf.orbAfterFirst = false;
                buf.orbClickDelay = 0;
                buf.ghostShiftX = 0.f;
                buf.goalAfterMin = -1;
            }
        } reset;

        // one timing k: your click k ticks from now; later orbs clicked on touch, then 3 / 6 /
        // 10 ticks into them if that dies. Returns ticks survived and whether your click used an orb.
        auto tryAt = [&](int k, bool* used) {
            int best = -1;
            *used = false;
            for (int late : { 0, 3, 6, 10 }) {
                buf.orbClickDelay = st(late);
                int ret = simulate(layer, p1, p2, dual, k, true, horizon, releaseAfter, horizon, &end);
                if (late == 0) {
                    *used = buf.orbUsedTick >= 0;
                }
                ret = orbAhead(layer, p1, p2, dual, k, true, horizon, releaseAfter, horizon, ret, false);  // v4.5: the orb after this one
                buf.orbClickDelay = 0;
                best = std::max(best, ret);
                if (ret >= horizon || buf.orbUsedTick < 0 || !buf.laterOrbTouched || !(buf.orbTiming || buf.planNow) || end == SimEnd::StopSearch) {
                    break;
                }
            }
            return best;
        };
        auto robustAt = [&](int k) {
            if (!(buf.robustSaves || buf.planNow)) {
                return true;
            }
            float shift = std::max(0.3f, 0.5f * (311.58f / 240.f) * (std::abs(p1->m_playerSpeed) / 0.9f));
            for (float off : { shift, -shift }) {
                buf.ghostShiftX = off;
                bool used;
                int ret = tryAt(k, &used);
                buf.ghostShiftX = 0.f;
                if (ret < horizon || !used) {
                    return false;
                }
            }
            return true;
        };

        // the orb timing that worked at this spot on earlier runs is tried first
        if (learned > 0 && learned <= maxDelay) {
            bool used;
            int ret = tryAt(learned, &used);
            if (used && ret >= horizon) {
                *landed = ret;
                return learned;
            }
        }

        // 1. Cheap probe: without pressing, does the ghost reach an orb soon, and how long
        //    does it stay inside it?
        buf.skipPress = true;
        buf.orbAfterFirst = false;
        int probeLen = std::min(maxDelay, std::max(window, st(40))) + 2;
        bool goal = buf.orbGoal;
        buf.orbGoal = false;  // v4.4: the probe has to see how long you stay in the orb
        simulate(layer, p1, p2, dual, 0, true, probeLen, -1, probeLen, &end);
        buf.orbGoal = goal;
        buf.skipPress = false;
        buf.orbAfterFirst = true;
        int touch = buf.firstOrbTick;
        int leave = buf.lastOrbTick;
        std::string trace;  // v2.42: what was tried, for the explain log
        if (touch < 0 || touch > window) {
            return 0;
        }
        buf.goalAfterMin = leave;  // v4.5: the orb being aligned is your click's own, the next one isn't

        bool nowUsed;
        int now = tryAt(0, &nowUsed);
        if (nowUsed && (now >= horizon || !(buf.orbTiming || buf.planNow))) {
            return 0;  // pressing now uses the orb and is safe: nothing to fix
        }
        // v4.20: your click already uses the orb and only crashes later: when a click of yours after it
        // makes that safe, the orb click is left alone (as v2.83 did when no timing was fully safe). On
        // Shardscapes and Fiberglass, orb clicks you'd already landed were held back 3-12 ticks again and
        // again at the same orbs (Shardscapes 68%: 5 of 11 tries, 70.7%: 4 of 12; Fiberglass 56.6%: 5 of 5).
        if (nowUsed) {
            int nowNext = nextClickAt(layer, p1, p2, dual, 0, true, horizon, releaseAfter, now);
            if (nowNext >= 0) {
                if (buf.explain) {
                    say("orb: press now uses it -> {}t, fine if you click again by t{}: left alone", now, nowNext);
                }
                return 0;
            }
        }
        // every tick from just before the orb to the last tick inside it
        int from = nowUsed ? 1 : std::max(1, touch - 1);
        int to = std::min(maxDelay, std::max(leave, touch + st(6)));
        int safeStart = -1, safeEnd = -1;
        std::vector<float> clearAt;  // v4.4 (Plan ahead): how close each safe timing passes a hazard
        struct ClearReset {
            ~ClearReset() { buf.trackClear = false; }
        } clearReset;
        buf.trackClear = buf.planNow;
        int bestRet = -1, bestK = 0;
        int bestAt = -1;  // v2.78.2: when the best timing crashes, counted from now (k + ret)
        std::string nextNote;  // v2.83: what the next-click check found
        // v2.79: orb clicks get more time (1.75x the budget for the scan, 2x with the robustness
        // check): at 240 fps one frame (~4 ms) only covered about 6 ticks of ORBIT's 20-tick orbs
        double orbBudget = std::min(buf.budgetMs * 1.75, HARD_MS * 0.4);  // v4.3: leaves time for the rest of the click
        for (int k = from; k <= to; ++k) {
            if (clickMs() > orbBudget) {
                trace += " (budget)";
                break;
            }
            bool used;
            int ret = tryAt(k, &used);
            if (buf.explain) {
                trace += fmt::format(" +{}:{}{}", k, ret, used ? "o" : "-");
            }
            if (end == SimEnd::StopSearch) {
                break;
            }
            if (!used) {
                if (safeStart >= 0) {
                    break;  // past the orb after a safe stretch
                }
                continue;
            }
            if (ret >= horizon) {
                if (safeStart < 0) {
                    safeStart = k;
                }
                safeEnd = k;
                clearAt.push_back(buf.minClear);
            }
            else if (safeStart >= 0) {
                break;  // the first safe stretch is over
            }
            // v2.78.2: timings are compared by when they crash counted from now, not from each
            // click: on ORBIT, clicking 9 ticks later lived 59 ticks after its click (crash at
            // t68) vs 50 for clicking now (t50), 18 ticks later, but 59 < 50 + 12 so it was
            // never picked
            if (k + ret > bestAt) {
                bestAt = k + ret;
                bestRet = ret;
                bestK = k;
            }
        }
        buf.trackClear = false;
        if (safeStart >= 0 && nowUsed) {
            // v4.20: you clicked inside the orb already: a move stays near the first timing that's safe
            // (at most 3 ticks into the safe stretch), not its middle (+6 to +12 ticks on long orbs)
            int capEnd = std::min(safeEnd, safeStart + 2 * st(3));
            if (capEnd < safeEnd) {
                safeEnd = capEnd;
                if (static_cast<int>(clearAt.size()) > safeEnd - safeStart + 1) {
                    clearAt.resize(safeEnd - safeStart + 1);
                }
            }
        }
        if (safeStart >= 0) {
            // the middle of the safe stretch, checked from there outwards for robustness
            int mid = (safeStart + safeEnd) / 2;
            // v4.4 (Plan ahead): or the timing that passes the hazards widest, when that's clearly
            // wider (threading a gap between a spike and a block: the middle tick can still graze)
            if (buf.planNow && static_cast<int>(clearAt.size()) == safeEnd - safeStart + 1) {
                int widest = mid;
                float best = std::min(clearAt[mid - safeStart], 60.f);
                for (int i = 0; i < static_cast<int>(clearAt.size()); ++i) {
                    float c = std::min(clearAt[i], 60.f);
                    if (c > best + 1.5f || (c > best - 0.01f && std::abs(safeStart + i - mid) < std::abs(widest - mid))) {
                        best = c;
                        widest = safeStart + i;
                    }
                }
                mid = widest;
            }
            found = mid;
            for (int off = 0; off <= safeEnd - safeStart; ++off) {
                int k = off % 2 == 0 ? mid + off / 2 : mid - (off + 1) / 2;
                if (k < safeStart || k > safeEnd) {
                    continue;
                }
                if (clickMs() > std::min(buf.budgetMs * 2.0, HARD_MS * 0.55) || robustAt(k)) {
                    found = k;
                    break;
                }
            }
            *landed = horizon;
        }
        // v2.80.1: nothing fully safe: the timing that crashes clearly latest. When clicking now
        // would miss the orb, 12 ticks later is enough (using the orb beats missing it).
        // v2.80.2: when clicking now already uses the orb, the crash must come at least 30 ticks
        // later: that gets past the obstacle that kills you now, and the later crash is the next
        // obstacle, which needs your next click (Heliopolis: now t21, +6t -> t77). Small gains
        // (v2.80.1 "ORB timing +4t -> 62t", then died anyway) still aren't taken.
        else {
            // v2.83: clicking now uses the orb and only dies to what your next click handles:
            // leave it. Otherwise the 30-tick rule, or a timing your next click makes safe.
            int nowNext = nowUsed && now >= 0 ? nextClickAt(layer, p1, p2, dual, 0, true, horizon, releaseAfter, now) : -1;
            if (nowNext >= 0) {
                nextNote = fmt::format(" (now is fine if you click again by t{})", nowNext);
            }
            else if (bestK > 0 && bestAt >= std::max(now, 0) + st(nowUsed ? 30 : 12)) {
                found = bestK;
                *landed = bestRet;
            }
            else if (bestK > 0 && bestAt > std::max(now, 0)) {
                int at = nextClickAt(layer, p1, p2, dual, bestK, true, horizon, releaseAfter, bestRet);
                if (at >= 0) {
                    found = bestK;
                    *landed = bestRet;
                    nextNote = fmt::format(" (safe if you click again by t{})", at);
                }
            }
        }
        buf.orbWasTiming = found > 0 && nowUsed;
        // v2.42 explain: "+k:ret o" = press k ticks later lives ret ticks and used the orb
        if (buf.explain) {
            say("orb: inside t{}-t{}, press now {} -> {}t |{} => {}{}{}", touch, leave, nowUsed ? "uses it" : "misses it", now,
                trace.empty() ? " (nothing to try)" : trace, found > 0 ? fmt::format("+{}t", found) : std::string("no pick"),
                safeStart >= 0 ? fmt::format(" (safe +{}..+{}t)", safeStart, safeEnd) : std::string(), nextNote);
        }
        return found;
    }

    // v2.1: best delayed run seen by the last search (shown in the "no save" log line)
    int dbgBestK = 0;
    int dbgBestRet = -1;
    // v2.85 no-hitch: the first delay a search tries (later than +1 when it goes on from a
    // previous tick), and where the last search ran out of time (0 = it didn't)
    int searchFrom = 1;
    int budgetCutK = 0;
    bool searchAborted = false;  // v4.24: the clock ran out in the middle of a timing (which wasn't judged)
    int sameTries = 4;           // v4.24: see SAME_CRASH_TRIES
    // set while a search is going on from a previous tick
    bool resumeNow = false;
    QueuedInput resumeEntry {};
    // v4.13: 1 (was 4). In your v4.12 logs every resumed search that found a save found it on the
    // first extra tick (11 of 12; one on the second), while the ones that went on 2-4 ticks found
    // nothing and your click went through that much late.
    constexpr int MAX_RESUMES = 1;

    // v2.7 wave scoring, the wave version of the cube's "landed safely". A wave never
    // lands, so a run that keeps going one way eventually hits a wall even in a normal
    // corridor, where you'd simply turn. So: if the run crashes, try turning back a bit
    // before the crash; if that turn survives, you had time to react and the run counts
    // as safe. Only crashes you couldn't have turned away from count as deaths.
    // v2.10: three turn points are tried (4, 8 and 12 ticks before the crash) instead of
    // one, so "you could have turned away" is found whenever it's true.
    constexpr int WAVE_TURN_MARGINS[] = { 4, 8, 12 };
    constexpr int WAVE_MIN_TURN = 6;      // a turn sooner than this after the input is too fast to count
    constexpr int WAVE_ESCAPE = 16;       // the turn must then survive this many ticks

    // `target`: surviving this long is already good enough, so the run stops there and the
    // turn-away checks are skipped (v2.10: saves most of the work in the search).
    int waveScore(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int target,
        SimEnd* end) {
        struct RestoreWaveBounds {
            bool previous = buf.checkManualWaveBounds;
            ~RestoreWaveBounds() { buf.checkManualWaveBounds = previous; }
        } restore;
        buf.checkManualWaveBounds = delay > 0 && !dual && !buf.offscreenFill;
        int ret = simulateOrbs(layer, p1, p2, dual, delay, down, horizon, -1, target, end);
        if (ret >= target || *end == SimEnd::StopSearch || buf.manualWaveExitedBounds) {
            return ret;
        }
        for (int margin : WAVE_TURN_MARGINS) {
            int turnAt = ret - st(margin);
            if (turnAt < st(WAVE_MIN_TURN)) {
                break;
            }
            int length = std::min(horizon, turnAt + st(WAVE_ESCAPE));
            SimEnd turnEnd;
            int turned = simulateOrbs(layer, p1, p2, dual, delay, down, length, turnAt, length, &turnEnd);
            if (turnEnd == SimEnd::Ok && !buf.manualWaveExitedBounds && turned >= length) {
                if (buf.captureKiller && buf.baseEscape < 0) {
                    buf.baseEscape = turnAt;
                    buf.baseCrash = ret;
                }
                return horizon;
            }
        }
        return ret;
    }

    // v4.28 wave: with this input k ticks from now and no other, how many ticks from now you live (up to
    // `horizon`), or -1 when it can't be said
    int waveLasts(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int k, bool down, int horizon) {
        struct RestoreWaveBounds {
            bool previous = buf.checkManualWaveBounds;
            ~RestoreWaveBounds() { buf.checkManualWaveBounds = previous; }
        } restore;
        buf.checkManualWaveBounds = k > 0 && !dual && !buf.offscreenFill;
        SimEnd e;
        int r = simulateOrbs(layer, p1, p2, dual, k, down, horizon, -1, horizon, &e);
        if (e == SimEnd::StopSearch || buf.simAborted || buf.manualWaveExitedBounds) {
            return -1;
        }
        return r >= horizon ? horizon : std::min(horizon, k + r);
    }

    // how long the turn should last: `want` going by your holds here, `least` still counts as clearly better.
    // 0, 0: it's fine as it is
    struct TurnWant {
        int want = 0, least = 0;
    };
    TurnWant turnWant(PlayerObject* p, bool down, int lasts, int horizon) {
        int known = turnMemory.wanted(down, p->getPositionX(), p->getPositionY(), lasts);
        int corner = basu::clipsCorner(lasts, recentGaps[0], st(1));
        if (known <= 0 && corner <= 0) {
            return {};
        }
        int least = corner > 0 ? corner : known;
        TurnWant w { std::min(horizon, std::max({ known, corner, 2 * lasts })), std::min(horizon, least) };
        return w.least >= lasts + st(4) ? w : TurnWant {};
    }

    // the first timing from `from` to `to` that lasts `want` ticks from now and still has a next turn that makes
    // it; else the one that lasts longest, at least `least`; else 0. `lasted`: how long
    int waveLonger(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, bool down, int from, int to, int horizon,
        TurnWant w, int* lasted) {
        int best = 0;
        *lasted = 0;
        for (int k = std::max(1, from); k <= to && clickMs() < HARD_MS * 0.75; ++k) {
            int lasts = waveLasts(layer, p1, p2, dual, k, down, horizon);
            if (lasts < 0 && buf.simAborted) {
                break;
            }
            if (lasts < w.least || lasts < *lasted + (best ? st(6) : 0)) {
                continue;
            }
            SimEnd e;
            bool fine = lasts >= horizon || waveScore(layer, p1, p2, dual, k, down, horizon, horizon, &e) >= horizon;
            if (buf.simAborted) {
                break;
            }
            if (fine) {
                best = k;
                *lasted = lasts;
                if (lasts >= w.want) {
                    break;
                }
            }
        }
        return best;
    }

    // v2.7 wave search, same rules as the cube: the smallest delay that is safe (or
    // clearly better than now) wins, so turns are only held back as long as needed.
    // v2.12 robot scoring. A robot press is a jump whose height you set by when you let go,
    // so "pressing now crashes" only if NO release time saves it. Your usual hold is tried
    // first, then short to long holds. (Before, only your usual hold was tested, so a press
    // that needed a shorter or longer hold looked like a death and got delayed for nothing.)
    // v2.82: 8 hold lengths up to a full-height jump (was 4, up to 45 ticks), tried nearest
    // to your usual hold first, so the jump height a gap needs is found more often.
    constexpr int ROBOT_HOLDS[] = { 4, 9, 14, 20, 27, 36, 48, 64 };
    int robotUsedHold = -1;   // hold length that made the last robot run survive

    // v2.73: quick pass of a robot / UFO / spider search: only the plain run per delay (your
    // usual robot hold, no extra flap / flip). Those modes tried up to 5x more runs per
    // delay, so the search ran out of time after 2-10 delays and missed saves further out.
    bool quickScore = false;

    int robotScore(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, int horizon, int target, SimEnd* end) {
        int usual = robotUsual(st(20));
        int best = simulateOrbs(layer, p1, p2, dual, delay, true, horizon, usual, target, end);
        int first = best;
        robotUsedHold = usual;
        if (best >= target || *end == SimEnd::StopSearch || quickScore) {
            return best;
        }
        int shortest = delay > 0 && buf.planNow ? robotShortest() : 0;
        int holds[std::size(ROBOT_HOLDS)];
        std::copy(std::begin(ROBOT_HOLDS), std::end(ROBOT_HOLDS), holds);
        std::stable_sort(std::begin(holds), std::end(holds), [&](int a, int b) { return std::abs(st(a) - usual) < std::abs(st(b) - usual); });
        int tried = 0;
        for (int hold : holds) {
            if (std::abs(st(hold) - usual) < st(3)) {
                continue;
            }
            // v4.13: the 4 holds nearest yours at most (Shardscapes: 1,200-1,600 forecast ticks per
            // click on robot holds; a save that needs a hold far from how you hold isn't one you'd do)
            if (tried >= 4) {
                break;
            }
            // v4.3: both runs hold until the shorter hold ends, so a crash before then is the same
            // crash (no need to run it); and a save can't count on a hold shorter than you do
            if (std::min(st(hold), usual) > first || st(hold) < shortest) {
                continue;
            }
            if (clickOverTime()) {
                break;
            }
            SimEnd e;
            ++tried;
            int ret = simulateOrbs(layer, p1, p2, dual, delay, true, horizon, st(hold), target, &e);
            if (ret > best) {
                best = ret;
                robotUsedHold = st(hold);
            }
            if (best >= target) {
                break;
            }
        }
        return best;
    }

    // v2.15 spider scoring, like the wave's: if the run crashes, tap again (flip back) a
    // little before the crash; if that survives, you could have reacted, so it's safe.
    constexpr int SPIDER_RETAP[] = { 4, 8, 12 };
    constexpr int SPIDER_MIN_RETAP = 4;

    int spiderScore(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, int horizon, int releaseAfter, int target,
        SimEnd* end) {
        int ret = simulateOrbs(layer, p1, p2, dual, delay, true, horizon, releaseAfter, target, end);
        if (ret >= target || *end == SimEnd::StopSearch || quickScore) {
            return ret;
        }
        for (int margin : SPIDER_RETAP) {
            int at = ret - st(margin);
            if (at < st(SPIDER_MIN_RETAP)) {
                break;
            }
            int length = std::min(horizon, at + st(16));
            buf.retapAt = at;
            SimEnd e;
            int retapped = simulateOrbs(layer, p1, p2, dual, delay, true, length, releaseAfter, length, &e);
            buf.retapAt = -1;
            if (retapped >= length) {
                if (buf.captureKiller && buf.baseEscape < 0) {
                    buf.baseEscape = at;
                    buf.baseCrash = ret;
                }
                return horizon;
            }
        }
        return ret;
    }

    // Same rules as the cube: the smallest delay that is safe (or clearly better) wins.
    // v2.72: the crash happens at the same moment however late the input comes (delay k
    // dies k ticks sooner, for the first SAME_CRASH_TRIES delays): it's the next obstacle's,
    // not this input's, so the rest of the search can't help. Robot and UFO searches spent
    // their whole time budget on exactly that, on almost every input.
    constexpr int SAME_CRASH_TRIES = 4;
    bool crashFixed = false;  // the last search stopped for that reason
    bool pressCausedCrash = false;  // v4.18: the last search found that not pressing lives past the crash

    // v4.21: the first pair of neighbouring timings (this tick, the next) in the last cube / ball search
    // that crash in clearly different ways: a timing between them may make it. -1 = none.
    int subK = -1;
    int subLo = 0;
    int subHi = 0;
    int subCarry = -1;  // how long the last timing tried lived (a search going on next tick starts from it)

    // v4.18: does NOT pressing at all live past the tick a press now crashes at? Then that crash is
    // the press's own (you jump into it), and a press held until after it can still work, so the
    // search goes on past it instead of calling the click too late. Shadow KOCMOC 1.2%: pressed 17t
    // before the jump (upside down, a spike between), "NO TIMING WORKED", died; the next attempts
    // pressed 17t later and lived.
    // (rescue_tick.inc)
    int routeDead(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int k, int release, int landAt);

    bool pressSearch = false;  // v4.25: this search is for a press of yours that isn't wave or ship
    bool pressOwn = false;     // not pressing lives clearly longer than pressing now: you're early
    bool needOrb = false;      // pressing now uses an orb, so a later press has to use one too
    int idleFor = -1;          // how long not pressing lives (-1 = not looked at)

    bool idleWhole = false;    // v4.29: not pressing lived as long as it was looked at
    bool needOrbGood = false;  // v4.29: that orb has worked out for you before
    bool needOrbDecoy = false; // v4.29: it's one to go past (orbMemory)
    int idleActAt = -1;        // v4.29: not pressing: when you first touch an orb, so a press does something again

    // v4.25: your click was in an orb, and by then you're out of it: that press does nothing and you just fall
    // past. Living through that isn't the click you made.
    // v4.29: unless that orb is a decoy, or the press does do something (it lives past where not pressing dies):
    // the orb crashed you, so it wasn't the orb you were after
    bool lostOrb(int k, int ret) {
        if (!needOrb || buf.simAborted || (buf.orbUsedTick >= 0 && buf.orbUsedTick <= k + st(2))) {
            return false;
        }
        if (needOrbGood) {
            return true;
        }
        return !needOrbDecoy && (idleFor < 0 || idleWhole || k + ret <= idleFor + st(8));
    }

    // v4.25: how long you'd live without pressing at all (up to len). A press can only wait until then, and
    // when it's past the crash of pressing now, that crash is the press's own and a later one can be right.
    int idleLives(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int len) {
        bool orbClick = buf.orbClick, goal = buf.orbGoal, full = buf.fullHorizon;
        buf.skipPress = true;
        buf.orbClick = false;
        buf.orbGoal = false;
        buf.fullHorizon = true;  // standing on the ground isn't the end of it
        int safeAt = buf.safeAtByDelay[0], safeWhy = buf.safeWhyByDelay[0];  // (those are about pressing now)
        SimEnd e;
        int ret = simulate(layer, p1, p2, dual, 0, true, len, -1, len, &e);
        idleWhole = ret >= len;
        idleActAt = buf.firstOrbTick;
        buf.safeAtByDelay[0] = safeAt;
        buf.safeWhyByDelay[0] = safeWhy;
        buf.skipPress = false;
        buf.orbClick = orbClick;
        buf.orbGoal = goal;
        buf.fullHorizon = full;
        return buf.simAborted ? -1 : ret;
    }

    bool noPressLivesPast(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int crashAt) {
        if (crashAt < 0 || clickOverTime()) {
            return false;
        }
        int len = crashAt + st(3);
        buf.skipPress = true;
        bool orbClick = buf.orbClick;
        buf.orbClick = false;
        SimEnd e;
        int ret = simulate(layer, p1, p2, dual, 0, true, len, -1, len, &e);
        buf.skipPress = false;
        buf.orbClick = orbClick;
        return !buf.simAborted && ret >= len;
    }

    bool sameCrash(int k, int ret, int base, int& streak) {
        if (streak >= 0 && std::abs(k + ret - base) <= 1) {
            ++streak;
        }
        else {
            streak = -1;
        }
        if (streak >= sameTries) {
            crashFixed = true;
            return true;
        }
        return false;
    }

    int searchSmallest(int horizon, int maxDelay, int base, int* landed, std::function<int(int, int, SimEnd*)> const& score,
        double budget = -1.0, bool quiet = false, bool needFull = false) {
        if (budget < 0.0) {
            budget = buf.budgetMs;
        }
        budget = std::min(budget, searchBudget());
        using clock = std::chrono::steady_clock;
        auto start = clock::now();
        int target = needFull ? horizon : std::min(horizon, base + st(12));
        dbgBestK = 0;
        dbgBestRet = -1;
        budgetCutK = 0;
        int streak = 0;
        bool jumped = false;
        for (int k = searchFrom; k <= maxDelay; ++k) {
            SimEnd end;
            int ret = score(k, target, &end);
            if (lostOrb(k, ret)) {
                if (needOrbGood) {
                    return 0;
                }
                if (clickOverTime()) {
                    budgetCutK = k;
                    return 0;
                }
                continue;  // v4.29: out of the orb; a later press can be the one
            }
            if (ret > dbgBestRet) {
                dbgBestRet = ret;
                dbgBestK = k;
            }
            if (end == SimEnd::StopSearch) {
                if (buf.simAborted && pressSearch) {
                    searchAborted = true;  // v4.25: as in searchDelay (v4.24)
                    budgetCutK = k - 1;
                }
                return 0;
            }
            if (ret >= target) {
                *landed = ret;
                return k;
            }
            if (sameCrash(k, ret, base, streak)) {
                if (pressSearch && pressOwn && !jumped) {
                    // v4.25: you're early: on from just before that crash, where a press starts to come after it
                    jumped = true;
                    crashFixed = false;
                    streak = 0;
                    k = std::max(k, base - st(2));
                    continue;
                }
                // v4.29: the press does nothing yet (you crash at the same moment without it): on from where you
                // reach an orb. Kyouki 76%: "same crash" at +1..+3, while a press 9 ticks later used the orb there
                if (pressSearch && !pressOwn && !jumped && idleActAt > k + 1 && idleActAt <= maxDelay) {
                    jumped = true;
                    crashFixed = false;
                    streak = 0;
                    k = idleActAt - 1;
                    continue;
                }
                return 0;
            }
            if (std::chrono::duration<double, std::milli>(clock::now() - start).count() > budget) {
                if (!quiet) {
                    say("prediction budget hit at +{} ticks", k);
                }
                budgetCutK = k;
                return 0;
            }
        }
        return 0;
    }

    // v2.73: quick pass over every delay first (half the budget), then the full scoring with
    // whatever time is left.
    int searchTwoPass(int horizon, int maxDelay, int base, int* landed, std::function<int(int, int, SimEnd*)> const& score,
        bool needFull = false) {
        quickScore = true;
        int k = searchSmallest(horizon, maxDelay, base, landed, score, searchBudget() * 0.5, true, needFull);
        quickScore = false;
        if (k > 0) {
            return k;
        }
        int quickCut = budgetCutK;
        crashFixed = false;
        double left = buf.budgetMs - clickMs();
        if (left < 0.5 || (pressSearch && buf.simAborted)) {
            say("prediction budget hit (quick pass only)");
            budgetCutK = pressSearch ? quickCut : 0;
            searchAborted = searchAborted || (pressSearch && quickCut == 0);  // v4.25
            return 0;
        }
        return searchSmallest(horizon, maxDelay, base, landed, score, left, false, needFull);
    }

    // v2.25 ship scoring. Like the wave: a crash only counts if you couldn't have recovered.
    // Ship has momentum, so recovery (the opposite input) is tried earlier before the crash:
    // 8, 16 and 24 ticks.
    constexpr int SHIP_RECOVER[] = { 8, 16, 24 };

    int shipScore(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int target,
        SimEnd* end) {
        int ret = simulateOrbs(layer, p1, p2, dual, delay, down, horizon, -1, target, end);
        if (ret >= target || *end == SimEnd::StopSearch) {
            return ret;
        }
        for (int margin : SHIP_RECOVER) {
            int turnAt = ret - st(margin);
            if (turnAt < st(WAVE_MIN_TURN)) {
                break;
            }
            int length = std::min(horizon, turnAt + st(WAVE_ESCAPE));
            SimEnd turnEnd;
            int turned = simulateOrbs(layer, p1, p2, dual, delay, down, length, turnAt, length, &turnEnd);
            if (turned >= length) {
                if (buf.captureKiller && buf.baseEscape < 0) {
                    buf.baseEscape = turnAt;
                    buf.baseCrash = ret;
                }
                return horizon;
            }
        }
        return ret;
    }

    // v2.40 UFO scoring. One flap and then nothing falls for the whole look-ahead into
    // whatever is below, which your next flap would have avoided. So if the run crashes,
    // try one more flap 6 / 12 / 18 ticks before the crash; if that survives, you could have
    // flapped, so the click counts as safe. Crashing up into something can't be fixed by
    // flapping, so those stay real crashes.
    constexpr int UFO_REFLAP[] = { 6, 12, 18 };

    int ufoScore(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, int horizon, int releaseAfter, int target,
        SimEnd* end) {
        int ret = simulateOrbs(layer, p1, p2, dual, delay, true, horizon, releaseAfter, target, end);
        if (ret >= target || *end == SimEnd::StopSearch || quickScore) {
            return ret;
        }
        for (int margin : UFO_REFLAP) {
            int at = ret - st(margin);
            if (at < st(4)) {
                break;
            }
            int length = std::min(horizon, at + st(20));
            buf.retapAt = at;
            SimEnd e;
            int reflapped = simulateOrbs(layer, p1, p2, dual, delay, true, length, releaseAfter, length, &e);
            buf.retapAt = -1;
            if (reflapped >= length) {
                if (buf.captureKiller && buf.baseEscape < 0) {
                    buf.baseEscape = at;
                    buf.baseCrash = ret;
                }
                return horizon;
            }
        }
        return ret;
    }

    bool marginUsed = false;  // the last wave save took the +1 tick safety margin

    int searchWave(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, bool down, int horizon, int maxDelay, int base,
        int* landed) {
        marginUsed = false;
        using clock = std::chrono::steady_clock;
        auto start = clock::now();
        double budget = searchBudget();
        int target = std::min(horizon, base + st(12));
        dbgBestK = 0;
        dbgBestRet = -1;
        budgetCutK = 0;
        for (int k = searchFrom; k <= maxDelay; ++k) {
            SimEnd end;
            int ret = waveScore(layer, p1, p2, dual, k, down, horizon, target, &end);
            if (ret > dbgBestRet) {
                dbgBestRet = ret;
                dbgBestK = k;
            }
            if (end == SimEnd::StopSearch) {
                return 0;
            }
            if (ret >= target) {
                *landed = ret;
                // v2.10 safety margin: the first safe delay is the one that only just clears
                // the spike corner, so a pixel of difference in the real run can still clip
                // it. If the next two delays are safe too, take the middle one: a tick of
                // room on both sides.
                if (buf.waveMargin && k + 2 <= maxDelay) {
                    SimEnd e1, e2;
                    if (waveScore(layer, p1, p2, dual, k + 1, down, horizon, target, &e1) >= target &&
                        waveScore(layer, p1, p2, dual, k + 2, down, horizon, target, &e2) >= target) {
                        marginUsed = true;
                        return k + 1;
                    }
                }
                return k;
            }
            if (std::chrono::duration<double, std::milli>(clock::now() - start).count() > budget) {
                say("prediction budget hit at +{} ticks", k);
                budgetCutK = k;
                return 0;
            }
        }
        return 0;
    }

    // Find the smallest delay that clearly beats pressing now. 0 = don't buffer.
    int searchDelay(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, bool down, bool anyWave, int horizon, int maxDelay,
        int releaseAfter, int base, int* landed, bool needFull = false) {
        using clock = std::chrono::steady_clock;
        auto start = clock::now();
        double budget = searchBudget();
        auto overBudget = [&] {
            return std::chrono::duration<double, std::milli>(clock::now() - start).count() > budget;
        };

        int target = needFull ? horizon : std::min(horizon, base + st(12));
        dbgBestK = 0;
        dbgBestRet = -1;
        int sameStreak = 0;
        int waveBestK = 0;
        int waveBestRet = base;
        budgetCutK = 0;
        pressCausedCrash = false;
        bool probed = false;
        subK = -1;  // v4.21
        int prevRet = searchFrom <= 1 ? base : resumeNow ? subCarry : -1;
        int prevK = searchFrom - 1;
        subCarry = -1;
        int subMin = buf.firstStep < 1.f ? 1 : 0;  // the tick you clicked in is already running
        for (int k = searchFrom; k <= maxDelay; ++k) {
            SimEnd end;
            // Wave needs the full run to compare gains; elsewhere reaching `target` is enough.
            int ret = simulateOrbs(layer, p1, p2, dual, k, down, horizon, releaseAfter, anyWave ? horizon : target, &end);
            if (lostOrb(k, ret)) {
                if (needOrbGood) {
                    break;
                }
                if (overBudget()) {
                    budgetCutK = anyWave ? 0 : k;
                    break;
                }
                continue;  // v4.29
            }
            if (ret > dbgBestRet) {
                dbgBestRet = ret;
                dbgBestK = k;
            }
            if (down && !anyWave && !buf.simAborted) {
                // v4.21: +5t lands on the second spike, +6t runs into the first: between the two is a
                // press that clears both (Defeated Circles' first jump: less than half of one tick)
                if (subK < 0 && prevRet >= 0 && prevK == k - 1 && prevK >= subMin && prevRet < target && ret < target &&
                    std::abs(prevRet - ret) >= st(8)) {
                    subK = prevK;
                    subLo = prevRet;
                    subHi = ret;
                }
                prevRet = ret;
                prevK = k;
                subCarry = ret;
            }
            if (end == SimEnd::StopSearch) {
                if (buf.simAborted && !anyWave) {
                    // v4.24: out of time inside this timing: it isn't known to crash, so the search goes on
                    // with it on the next tick (it was given up here, as if nothing had worked)
                    searchAborted = true;
                    budgetCutK = k - 1;
                }
                break;
            }
            if (anyWave) {
                // v4.6 wave rule: delaying a turn in a flat corridor naturally adds ~2 ticks
                // per tick of delay against the opposite wall, so only buffer when the delayed
                // run clearly clears a spike, saw or corner. A fully safe run needs
                // 2*k+6 extra ticks and ends the search; otherwise keep the best run that
                // gains at least 2*k+10 and beats the previous best by more than 2.
                if (ret >= horizon && ret - base >= k * 2 + 6) {
                    waveBestK = k;
                    waveBestRet = ret;
                    break;
                }
                if (ret >= base + k * 2 + 10 && ret > waveBestRet + 2) {
                    waveBestK = k;
                    waveBestRet = ret;
                    if (ret >= horizon) {
                        break;
                    }
                }
            }
            else if (ret < target && sameCrash(k, ret, base, sameStreak)) {
                // v4.18: unless not pressing lives past that crash (it's the press's own): then go on
                // from just before it, where a press starts to come after it
                if (down && !probed && k < base - st(1) && (idleFor >= 0 ? pressOwn : noPressLivesPast(layer, p1, p2, dual, base))) {
                    probed = true;
                    pressCausedCrash = true;
                    crashFixed = false;
                    sameStreak = 0;
                    k = std::max(k, base - st(2));
                    continue;
                }
                if (down && pressSearch && !pressOwn && !probed && idleActAt > k + 1 && idleActAt <= maxDelay) {  // v4.29
                    probed = true;
                    crashFixed = false;
                    sameStreak = 0;
                    k = idleActAt - 1;
                    continue;
                }
                break;
            }
            else if (ret >= target) {
                // v2.63: a delay that only lives 12 ticks longer can still crash later in the same
                // jump (Acheron's first jump: saved, then died on landing). Prefer the smallest
                // delay whose jump lands safely; if none does, keep this one.
                SimEnd full;
                if (ret < horizon && simulateOrbs(layer, p1, p2, dual, k, down, horizon, releaseAfter, horizon, &full) < horizon) {
                    for (int j = k + 1; j <= maxDelay && !overBudget(); ++j) {
                        SimEnd e;
                        int r = simulateOrbs(layer, p1, p2, dual, j, down, horizon, releaseAfter, horizon, &e);
                        if (e == SimEnd::StopSearch) {
                            break;
                        }
                        if (r >= horizon) {
                            *landed = r;
                            return j;
                        }
                    }
                }
                *landed = ret;
                return k;
            }
            if (overBudget()) {
                say("prediction budget hit at +{} ticks", k);
                budgetCutK = anyWave ? 0 : k;
                break;
            }
        }
        if (anyWave && waveBestK > 0) {
            *landed = waveBestRet;
            return waveBestK;
        }
        return 0;
    }

