// part: rescue_tick.inc - Per-tick work: Rescue (auto click), the Wave wall rescue, mover scouting, resumed searches, deliverPending().
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    void tryAutoRelease(PlayLayer* layer, PlayerObject* p1) {
        if ((!buf.autoRelease && !buf.robotAutoRelease && !buf.dashAutoRelease) || buf.autoReleased || layer->m_isPlatformer) {
            return;
        }
        if (!layer->m_isPracticeMode && !buf.autoNormalRuns) {
            return;
        }
        // v4.12: no P1-only check: in a one-player level the alternate (P2-side) key steers player 1
        // too, and Rescue never ran for players who use it. Two-player levels are skipped below.
        if (!buf.queue.empty() || !buf.realInput || !buf.appliedInput || !buf.ghost1) {
            return;
        }
        if (layer->m_level && layer->m_level->m_twoPlayerMode) {
            return;
        }
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        auto* p2 = dual ? layer->m_player2 : nullptr;
        bool dash = p1->m_isDashing || (p2 && p2->m_isDashing);
        bool wave = !dash && (p1->m_isDart || (p2 && p2->m_isDart));
        bool robot = !dash && !wave && (p1->m_isRobot || (p2 && p2->m_isRobot));
        if (p1->m_isDead || !((dash && buf.dashAutoRelease) || (wave && buf.autoRelease) || (robot && buf.robotAutoRelease))) {
            return;
        }
        bool mini = (p1->m_isDart && p1->m_vehicleSize < 1.f) || (p2 && p2->m_isDart && p2->m_vehicleSize < 1.f);

        int window = st(std::clamp(buf.autoWindow, 2, 24));
        buf.sawMover = false;
        buf.skipPress = true;
        buf.orbClick = buf.assumeOrbs;
        SimEnd end;
        int hold = simulate(layer, p1, p2, dual, 0, true, window, -1, window, &end);
        buf.skipPress = false;
        if (buf.simAborted || hold >= window || buf.ghostHitPortal) {
            return;
        }

        // v2.12 robot: letting go ends the jump boost; judged like a cube jump (landing = safe).
        int horizon = wave ? fullWaveHorizon(mini) : st(std::clamp(buf.groundHorizon, 48, 240));
        if (dash && (p1->m_isDart || p1->m_isBird || p1->m_isSwing)) {
            horizon = st(48);
        }
        buf.trackMovers = buf.avoidMovers;
        int release = simulateOrbs(layer, p1, p2, dual, 0, false, horizon, -1, horizon, &end);
        buf.trackMovers = false;
        if (buf.simAborted || release < horizon) {
            return;  // v3.6.x: letting go must survive the complete prediction
        }
        if (buf.avoidMovers && buf.sawMover) {
            return;
        }
        buf.autoReleased = true;
        buf.autoDash = dash;
        sendButton(layer, false);
        say("AUTO release{}: holding dies in {}t, letting go lives {}t", dash ? " (dash)" : (robot ? " (robot)" : ""), hold, release);
    }

    // v2.80 auto-click (off by default; practice mode only unless 'Auto-release in normal
    // runs' is on, then the AUTO INPUTS ON tag shows): while you're not holding, check every
    // step whether doing nothing crashes within the auto window. If it does and a click right
    // now (with your usual hold) is fully safe, the mod clicks for you, lets go after that
    // hold, and swallows your own click if it still comes. Cube, ball, UFO, robot, spider and
    // swing; not wave / ship (constant control) or while dashing.
    void tryAutoClick(PlayLayer* layer, PlayerObject* p1) {
        buf.orbGoal = false;  // v4.4: only a click's own forecast stops at the next orb
        if (!buf.autoClick || buf.autoReleased || buf.autoClicked || layer->m_isPlatformer) {
            return;
        }
        if (!layer->m_isPracticeMode && !buf.autoNormalRuns) {
            return;
        }
        if (!buf.queue.empty() || buf.realInput || buf.appliedInput || !buf.ghost1) {  // v4.12: see tryAutoRelease
            return;
        }
        if (layer->m_level && layer->m_level->m_twoPlayerMode) {
            return;
        }
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        auto* p2 = dual ? layer->m_player2 : nullptr;
        // v4.13: not UFO or swing either: there every press is its own flap, so your press right after
        // an auto flap is a second flap, not a late copy of it (Fiberglass 45%: auto flap, your flap
        // ignored, death, 8 attempts in a row)
        auto skipMode = [](PlayerObject* p) {
            return p && (p->m_isDart || p->m_isShip || p->m_isDashing || p->m_isBird || p->m_isSwing);
        };
        if (p1->m_isDead || skipMode(p1) || skipMode(p2)) {
            return;
        }

        // 1. cheap: does doing nothing crash soon? v4.3: up to 24 ticks ahead (it was 2-6, and a
        // spike has to be jumped well before you reach it, so a late jump was never caught)
        int window = st(24);
        buf.sawMover = false;
        buf.skipPress = true;
        buf.orbClick = false;  // no clicks at all in the do-nothing run
        buf.trackMovers = buf.observeMovers;
        SimEnd end;
        int idle = simulate(layer, p1, p2, dual, 0, true, window, -1, window, &end);
        buf.trackMovers = false;
        buf.skipPress = false;
        buf.orbClick = buf.assumeOrbs;
        if (buf.simAborted || idle >= window || buf.ghostHitPortal) {
            return;
        }
        // v4.12: a crash 0-1 ticks away is either one no click can fix or the forecast being off
        // (a moving object), and a spot where a forecast was already wrong this session is left alone
        if (idle < st(2) || (!untrusted.empty() && untrustedNear(sliceOf(p1)))) {
            return;
        }
        if (!autoUntrusted.empty()) {  // v4.13
            int s = sliceOf(p1);
            if (autoUntrusted.contains(s - 1) || autoUntrusted.contains(s) || autoUntrusted.contains(s + 1)) {
                return;
            }
        }
        // v4.13: only when the crash is close enough that your own click is really late
        if (idle > st(RESCUE_MAX_IDLE)) {
            return;
        }

        // 2. a click now, held as long as you usually hold, must be fully safe
        bool flyer = isFlying(p1) || (p2 && isFlying(p2));
        int horizon = st(flyer ? 48 : std::clamp(buf.groundHorizon, 48, 120));
        int hold = std::max(1, p1->m_isRobot ? robotUsual(st(20)) : holdEstimate());
        buf.trackMovers = buf.avoidMovers;
        int press = simulateOrbs(layer, p1, p2, dual, 0, true, horizon, hold, horizon, &end);
        buf.trackMovers = false;
        int pressSafeAt = buf.runSafeWhy >= 0 ? buf.runSafeAt : horizon;
        if (buf.simAborted || press < horizon || (buf.avoidMovers && buf.sawMover)) {
            return;
        }
        // 3. v4.3: only at the last moment: while a click at the next check (2 ticks on) still
        // makes it too, your own click still has time to come
        if (idle > st(2)) {
            SimEnd later;
            int next = simulateOrbs(layer, p1, p2, dual, st(2), true, horizon, hold, horizon, &later);
            if (buf.simAborted || next >= horizon) {
                return;
            }
        }
        buf.autoClicked = true;
        buf.autoSwallowing = false;
        buf.autoHoldYours = false;
        buf.autoClickTick = tickCount;
        sendButton(layer, true);
        queueInput(hold, false);
        autoWatch.active = true;  // v4.13
        autoWatch.slice = sliceOf(p1);
        autoWatch.clickTick = tickCount;
        autoWatch.safeAt = pressSafeAt;
        say("AUTO click: last moment to click (doing nothing dies in {}t), clicked for you (hold {}t)", idle, hold);
    }

    // v4.10 Wave wall rescue (strict, off by default). Unlike the old wave auto-release (removed in
    // 3.7.8: it let go into open space), it only acts when ALL of these hold:
    //  1. doing nothing hits something within 2 ticks (a wall you can't miss any more),
    //  2. turning right now lives at least 16 ticks (or reaches a portal),
    //  3. turning one tick later would no longer make it (so your own turn had every chance).
    // Every turn it makes goes to the full log with the object it dodged.
    void tryWaveRescue(PlayLayer* layer, PlayerObject* p1) {
        buf.orbGoal = false;  // only a click's own forecast stops at the next orb
        if (!buf.ghost1 || !buf.queue.empty() || p1->m_isDead) {  // v4.12: see tryAutoRelease
            return;
        }
        if (!layer->m_isPracticeMode && !buf.autoNormalRuns) {
            return;
        }
        if ((layer->m_level && layer->m_level->m_twoPlayerMode) || layer->m_gameState.m_isDualMode) {
            return;
        }
        if (logClock - buf.waveRescueClock < st(8)) {
            return;
        }
        bool now = buf.appliedInput;
        // 1. doing nothing
        int soon = st(2);
        buf.skipPress = true;
        buf.orbClick = false;
        buf.captureKiller = true;
        buf.killerSeen = false;
        buf.killerObj = nullptr;
        SimEnd e;
        int idle = simulate(layer, p1, nullptr, false, 0, now, soon + 1, -1, soon + 1, &e);
        buf.captureKiller = false;
        buf.skipPress = false;
        bool killed = buf.ghostDied && !buf.ghostHitPortal;
        bool seen = buf.killerSeen;
        int killerId = buf.killerId, killerType = buf.killerType;
        CCRect killerRect = buf.killerRect;
        if (buf.simAborted || !killed || idle > soon) {
            buf.orbClick = buf.assumeOrbs;
            return;
        }
        // 2. turning now
        int need = st(16);
        SimEnd te;
        int turned = simulate(layer, p1, nullptr, false, 0, !now, need, -1, need, &te);
        bool portal = buf.ghostHitPortal;
        if (buf.simAborted || turned < need) {
            buf.orbClick = buf.assumeOrbs;
            if (!buf.simAborted) {
                say("WAVE RESCUE: no turn (doing nothing crashes in {}t, turning now lives only {}t)", idle, std::max(0, turned));
            }
            return;
        }
        // 3. the last moment only
        if (idle >= st(1)) {
            SimEnd le;
            int later = simulate(layer, p1, nullptr, false, st(1), !now, need, -1, need, &le);
            if (buf.simAborted || later >= need) {
                buf.orbClick = buf.assumeOrbs;
                return;  // a turn on the next tick still makes it: that one is yours
            }
        }
        buf.orbClick = buf.assumeOrbs;
        buf.waveRescued = true;
        buf.waveRescueDown = !now;
        buf.waveRescueClock = logClock;
        sendButton(layer, !now);
        auto real = p1->getObjectRect();
        say("WAVE RESCUE: turned for you ({}) at {:.2f}% (x {:.0f}, y {:.0f}) | doing nothing crashes in {}t into {} | turning now lives {}t{}",
            now ? "let go" : "pressed", layer->getCurrentPercent(), p1->getPositionX(), p1->getPositionY(), idle,
            seen ? fmt::format("obj {} (type {}) at dx {:.1f} dy {:.1f}", killerId, killerType, killerRect.getMidX() - real.getMidX(),
                       killerRect.getMidY() - real.getMidY())
                 : std::string("no object (floor / ceiling / bounds)"),
            need, portal ? " (reaches a portal)" : "");
    }

    // v4.4 (Plan ahead): every 6 ticks a short do-nothing forecast looks at what's around your path,
    // so objects that are moving right now (moved by anything: triggers the forecast doesn't
    // follow, animations, followers) already have a known speed when you click, and the forecast
    // puts them where they'll be instead of where they were
    void scoutMovers(PlayLayer* layer, PlayerObject* p1) {
        buf.orbGoal = false;  // v4.4: only a click's own forecast stops at the next orb
        if (!buf.observeMovers || !buf.ghost1 || buf.simulating || !p1 || p1->m_isDead || layer->m_isPlatformer ||
            tickCount % st(6) != 0 || tickCount - buf.lastAutoPoll < 2 || !buf.queue.empty()) {
            return;
        }
        bool twoPlayer = layer->m_level && layer->m_level->m_twoPlayerMode;
        bool dual = !twoPlayer && layer->m_gameState.m_isDualMode && layer->m_player2;
        auto* p2 = dual ? layer->m_player2 : nullptr;
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(500);
        buf.simDeadlineOn = true;
        buf.simAborted = false;
        buf.skipPress = true;
        buf.orbClick = false;
        buf.trackMovers = true;
        SimEnd e;
        int len = st(60);
        simulate(layer, p1, p2, dual, 0, true, len, -1, len, &e);
        buf.trackMovers = false;
        buf.skipPress = false;
        buf.orbClick = buf.assumeOrbs;
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        buf.clickExpired = false;
    }

    // v2.85 no-hitch: the decision for a click whose search ran out of time goes on, from where
    // you are now. No save found: the click goes to the game now.
    void resumeClick(PlayLayer* layer, QueuedInput const& q) {
        resumeNow = true;
        resumeEntry = q;
        // v4.12: the same 4 ms limit as a click (it ran without one)
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(4000);
        buf.simDeadlineOn = true;
        buf.simAborted = false;
        buf.coreDone = false;
        bool held = intercept(layer, q.down, buf.isPlayer1);
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        resumeNow = false;
        sweepGhostLayer();
        if (!held) {
            sendButton(layer, q.down);
            // v4.13: the full log logged this click as held back (it waited for the search); it wasn't
            // saved, so its death is judged as an unsaved click's, not "FORECAST WRONG (after a save)"
            if (fullLog.open && fullLog.lastKind == 4) {
                fullLog.lastKind = 3;
                fullLog.lastCut = fullLog.lastCrash < 0;  // no crash tick known: it ran out of time
                say("search went on {}t and found no save: your {} went through {}t late", q.elapsed, q.down ? "press" : "release",
                    q.elapsed);
            }
        }
    }

    // moves the waiting press (and your release after it) `pick` ticks later
    void moveHeld(int pick, float clickX) {
        for (auto& e : buf.queue) {
            e.ticksLeft += pick;  // the press and what's queued after it (your release)
        }
        buf.shift += pick;
        // the checks of this click were recorded for the old timing
        trust.active = false;
        if (std::abs(logCheck.clickX - clickX) < 0.5f) {
            logCheck.active = false;
        }
        if (saveWatch.active) {
            saveWatch.until += pick;
            saveWatch.safeAt += pick;
        }
        {
            auto& m = saveMarks[(saveMarkNext + saveMarks.size() - 1) % saveMarks.size()];  // this click's
            if (m.active && std::abs(m.x - clickX) < 0.5f && m.safeWhy != -2) {
                m.safeAt += pick;
            }
        }
    }

    // v4.18: a held press is aimed into the timings that make it, not at the first one. The search
    // takes the earliest timing whose forecast clears, so a forecast a tick or two off puts you right
    // on the edge. Shadow KOCMOC's mini double spikes (0.5x): your press at x 760 was held to x 765,
    // the first timing the forecast said cleared, and you landed on the second spike; x 766 cleared in
    // the next attempts (and in KOCMOC, 764 and 768 died, 767 cleared: a 3-unit window). The click
    // itself has no time left for this, so it's done on the next tick, from where you are then: the
    // timings up to 8 ticks later are tried, and the press moves to the middle of the run that makes
    // it (at most 4 ticks later). Your release moves with it, so your hold stays the same.
    void aimHeldPress(PlayLayer* layer) {
        auto& q = buf.queue.front();
        int horizon = q.aimHorizon;
        q.aimHorizon = 0;  // once
        auto* p1 = layer->m_player1;
        if (q.resume || !q.down || q.ticksLeft < 1 || !p1 || p1->m_isDead || buf.killed) {
            return;
        }
        int r0 = q.ticksLeft;
        int maxR = q.aimMax - (q.aimFrom - q.ticksLeft);
        if (maxR <= r0) {
            return;
        }
        int release = q.aimRelease;
        float clickX = q.aimX;
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(3000);
        buf.simDeadlineOn = true;
        buf.simAborted = false;
        int a = -1;
        int b = -1;
        for (int d = 0; d <= st(8) && r0 + d <= maxR; ++d) {
            SimEnd e;
            int r = simulateOrbs(layer, p1, layer->m_player2, false, r0 + d, true, horizon, release, horizon, &e);
            if (buf.simAborted || e == SimEnd::StopSearch) {
                break;
            }
            if (r >= horizon) {
                if (a < 0) {
                    a = d;
                }
                b = d;
            }
            else if (a >= 0 || d >= st(2)) {
                break;  // the run ended, or nothing near this timing makes it from here
            }
        }
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        sweepGhostLayer();
        if (a < 0) {
            return;
        }
        int pick = a + std::min((b - a) / 2, st(4));
        if (pick <= 0) {
            return;
        }
        moveHeld(pick, clickX);
        say("aim: press moved {}t later, into the middle of the timings that make it ({} of the next {} work from here)", pick,
            b - a + 1, b + 1);
    }

    // v4.23 Late clicks (key 9). v4.22's Late rescue clicked for you at the last moment. In your two Dec 25
    // logs it did that 297 times: 128 times you never clicked (90 of those died within 60 ticks), and it
    // took ways you weren't going. When your own click came within a tick of it, 2 of 45 died: your clicks
    // were right, just late. So now nothing is ever clicked for you. A click of yours that crashes, and
    // that waiting can't save, is played again from 1, 2, ... 8 ticks before it, and the first one that
    // makes it is where you go on from: as if you had clicked that much earlier.
    bool lateMakeSnap(PlayLayer* layer) {
        // (v4.26.1: lateSnaps2, the copies of player 2, aren't made any more: see lateClickTick)
        for (auto*& s : lateSnaps) {
            if (!s) {
                sweepGhostLayer();
                s = makeGhost(layer);
                buf.ghostLayerBase = buf.ghostLayer->getChildrenCount();
                return true;
            }
        }
        return false;
    }

    int lateKind(PlayerObject* p) {
        auto n = playerNote(p);
        return static_cast<int>(n[1]) * 4 + static_cast<int>(n[2]);
    }

    int lateKinds(PlayerObject* p, PlayerObject* p2) {
        return p2 ? 1000 * (1 + lateKind(p2)) + lateKind(p) : lateKind(p);
    }

    int lateOrbs() {
        return static_cast<int>(buf.realOrbs[0].size() + buf.realOrbs[1].size());
    }

    bool lateSteer(PlayerObject* p, PlayerObject* p2) {
        return p->m_isDart || p->m_isShip || (p2 && (p2->m_isDart || p2->m_isShip));
    }

    // where you are at the start of this tick (p2: only in a dual)
    void lateNote(PlayLayer* layer, PlayerObject* p, PlayerObject* p2) {
        if (lateMakeSnap(layer)) {
            lateCount = 0;
            return;
        }
        lateHead = (lateHead + 1) % static_cast<int>(lateSteps.size());
        lateCount = std::min(lateCount + 1, static_cast<int>(lateSteps.size()));
        bool simulating = buf.simulating;
        buf.simulating = true;  // copying a player's mode must not play effects
        copyState(lateSnaps[lateHead], p);
        if (p2) {
            copyState(lateSnaps2[lateHead], p2);
        }
        buf.simulating = simulating;
        lateSteps[lateHead] = { tickCount, buf.appliedInput, lateKinds(p, p2), p->m_playerSpeed, lateOrbs(),
            p->m_isDashing || (p2 && p2->m_isDashing) };
    }

    struct {
        int want = 0;
        bool got = false;
        bool held = false;              // the button there
        std::vector<GameObject*> orbs;  // orbs it used on the way
        std::vector<GameObject*> running, touched, all;  // v4.25: pads and portals; those plus the orbs
    } lateTry;

    void lateSink(int tick, PlayerObject* ghost, bool held) {
        if (tick == lateTry.want) {
            copyState(lateSnaps.back(), ghost);
            if (buf.simSecond && lateSnaps2.back()) {  // (a replay from single can go through a dual portal)
                copyState(lateSnaps2.back(), buf.ghost2);
            }
            lateTry.orbs.assign(buf.orbsUsed.begin(), buf.orbsUsed.end());
            lateTry.touched = lateTry.running;
            lateTry.all = lateTry.orbs;
            lateTry.all.insert(lateTry.all.end(), lateTry.touched.begin(), lateTry.touched.end());
            lateTry.held = held;
            lateTry.got = true;
        }
    }

    void lateTryClear(int want) {
        lateTry.want = want;
        lateTry.got = lateTry.held = false;
        lateTry.orbs.clear();
        lateTry.running.clear();
        lateTry.touched.clear();
        lateTry.all.clear();
    }

    // v4.30: the ticks since a click that was moved, as they'd have gone with it: noted in place of the ones you
    // really played, so the next click can count from earlier too. (They were forgotten, and in a fast wave part a
    // late click is often followed by another.) `lateKeepFrom`: the step the click counts from, 0 = the newest one
    int lateKeepFrom = 0;
    std::vector<CCPoint> latePath;  // v4.31 wave: where you'd have been at each of those ticks

    void latePathSink(int tick, PlayerObject* ghost, bool held) {
        if (tick > 0 && tick <= lateTry.want) {
            latePath.push_back(ghost->getPosition());
        }
        lateSink(tick, ghost, held);
    }

    void lateKeepSink(int tick, PlayerObject* ghost, bool held) {
        if (tick < lateTry.want && tick <= lateKeepFrom) {
            int size = static_cast<int>(lateSteps.size());
            int slot = (lateHead - (lateKeepFrom - tick) + size) % size;
            copyState(lateSnaps[slot], ghost);
            auto& s = lateSteps[slot];
            s.held = held;
            s.kind = lateKinds(ghost, nullptr);
            s.speed = ghost->m_playerSpeed;
            s.dash = ghost->m_isDashing;
        }
        lateSink(tick, ghost, held);
    }

    // plays `ticks` ticks from a remembered state with your input at their start; where that gets you is
    // in lateSnaps.back() (player 2: lateSnaps2.back())
    // v4.25: `own` are the orbs your click used. They're unused again while it plays, like everything else
    // you've used since then.
    bool latePlay(PlayLayer* layer, PlayerObject* from, PlayerObject* from2, bool held, bool down, int ticks,
        std::vector<RingObject*> const& own, void (*each)(int, PlayerObject*, bool) = nullptr) {
        lateTryClear(ticks);
        std::vector<std::array<bool, 4>> flags;
        for (auto* r : own) {
            flags.push_back({ r->m_isActivated, r->m_activated, r->m_activatedByPlayer1, r->m_activatedByPlayer2 });
            r->m_isActivated = r->m_activated = r->m_activatedByPlayer1 = r->m_activatedByPlayer2 = false;
        }
        buf.replayFrom = tickCount - ticks;
        buf.recordUsed = &lateTry.running;
        bool applied = buf.appliedInput, full = buf.fullHorizon, bounds = buf.checkManualWaveBounds;
        buf.appliedInput = held;
        buf.fullHorizon = true;
        buf.checkManualWaveBounds = from->m_isDart && !from2;
        buf.frozen = true;
        buf.orbClick = false;
        buf.cpEvery = each ? 1 : ticks;
        buf.cpSink = each ? each : lateSink;
        SimEnd e;
        simulateOnce(layer, from, from2, from2 != nullptr, 0, down, ticks, -1, ticks, &e);
        buf.cpSink = nullptr;
        buf.cpEvery = 0;
        buf.recordUsed = nullptr;
        buf.replayFrom = INT_MAX;
        for (size_t i = 0; i < own.size(); ++i) {
            own[i]->m_isActivated = flags[i][0];
            own[i]->m_activated = flags[i][1];
            own[i]->m_activatedByPlayer1 = flags[i][2];
            own[i]->m_activatedByPlayer2 = flags[i][3];
        }
        buf.orbClick = buf.assumeOrbs;
        buf.frozen = false;
        buf.checkManualWaveBounds = bounds;
        buf.fullHorizon = full;
        buf.appliedInput = applied;
        return lateTry.got && !buf.ghostDied && !buf.ghostHitPortal && !buf.ghostSwitched && !buf.ghostSolo && !buf.simAborted &&
            !buf.manualWaveExitedBounds && buf.simSecond == (from2 != nullptr);  // v4.26.2: not across a dual portal
    }

    // from that state on, with the button as you have it: judged like a click of yours in this mode
    int lateScore(PlayLayer* layer, PlayerObject* p, PlayerObject* p2, bool down, int horizon, int ago) {
        bool dual = p2 != nullptr;
        bool steer = lateSteer(p, p2);
        bool wave = p->m_isDart || (p2 && p2->m_isDart);
        bool ship = p->m_isShip || (p2 && p2->m_isShip);
        bool robot = p->m_isRobot || (p2 && p2->m_isRobot);
        bool spider = p->m_isSpider || (p2 && p2->m_isSpider);
        bool flap = p->m_isBird || p->m_isSwing || (p2 && (p2->m_isBird || p2->m_isSwing));
        int hold = !down || steer ? -1 : std::max(1, (robot ? robotUsual(st(20)) : holdEstimate()) - ago);
        buf.planNow = buf.orbGoal = buf.planAhead && !steer;
        buf.skipPress = true;
        buf.captureKiller = true;  // (waveScore notes when your next turn is needed)
        buf.baseEscape = -1;
        buf.replayUsed = &lateTry.all;  // v4.25
        SimEnd e;
        int r = wave ? waveScore(layer, p, p2, dual, 0, down, horizon, horizon, &e)
              : ship ? shipScore(layer, p, p2, dual, 0, down, horizon, horizon, &e)
              : down && spider && !robot ? spiderScore(layer, p, p2, dual, 0, horizon, hold, horizon, &e)
              : down && flap && !robot ? ufoScore(layer, p, p2, dual, 0, horizon, hold, horizon, &e)
              : simulateOrbs(layer, p, p2, dual, 0, down, horizon, hold, horizon, &e);
        // v4.28 robot: also the holds near yours, as a click of yours is judged. With only your usual hold,
        // earlier moments that a slightly different jump makes were "not fixable" (118 robot deaths on Dec 28).
        if (down && robot && r < horizon && !buf.simAborted) {
            int usual = robotUsual(st(20)), tried = 0;
            int holds[std::size(ROBOT_HOLDS)];
            std::copy(std::begin(ROBOT_HOLDS), std::end(ROBOT_HOLDS), holds);
            std::stable_sort(std::begin(holds), std::end(holds), [&](int a, int b) { return std::abs(st(a) - usual) < std::abs(st(b) - usual); });
            int first = r;
            for (int h : holds) {
                int left = st(h) - ago;
                if (std::abs(st(h) - usual) < st(3) || left < 1 || std::min(left, hold) > first) {
                    continue;
                }
                if (++tried > 2 || r >= horizon || buf.simAborted) {
                    break;
                }
                r = std::max(r, simulateOrbs(layer, p, p2, dual, 0, down, horizon, left, horizon, &e));
            }
        }
        buf.replayUsed = nullptr;
        buf.captureKiller = false;
        buf.skipPress = false;
        buf.planNow = buf.orbGoal = false;
        return buf.simAborted ? -1 : r;
    }

    // only orbs that change nothing but your own motion
    bool latePlainOrb(GameObject* o) {
        static constexpr uint64_t plain = typeBit(GameObjectType::YellowJumpRing) | typeBit(GameObjectType::PinkJumpRing) |
            typeBit(GameObjectType::RedJumpRing) | typeBit(GameObjectType::GravityRing) | typeBit(GameObjectType::GreenRing) |
            typeBit(GameObjectType::DropRing);
        return hasType(plain, o);
    }

    // the state in the last snapshot is one you can go on from
    bool lateFits(PlayerObject* p, PlayerObject* p2, std::vector<RingObject*> const& own) {
        auto near1 = [](PlayerObject* to, PlayerObject* real) {
            float most = real->m_isDart ? basu::LATE_MAX_SHIFT_WAVE : basu::LATE_MAX_SHIFT;
            return lateKind(to) / 2 == lateKind(real) / 2 && to->m_playerSpeed == real->m_playerSpeed && !to->m_isDashing &&
                std::abs(to->getPositionX() - real->getPositionX()) < 3.f &&
                std::abs(to->getPositionY() - real->getPositionY()) <= most;
        };
        if (!near1(lateSnaps.back(), p) || (p2 && !near1(lateSnaps2.back(), p2)) ||
            !std::all_of(lateTry.orbs.begin(), lateTry.orbs.end(), latePlainOrb)) {
            return false;
        }
        // v4.29 ship / wave: an earlier press may not take an orb yours didn't, unless that orb has worked out before.
        // In every mode: never one that's known to be a decoy.
        bool steer = lateSteer(p, p2);
        for (auto* r : lateTry.orbs) {
            if (std::find(own.begin(), own.end(), r) == own.end() && (orbMemory.decoy(r) || (steer && !orbMemory.good(r)))) {
                return false;
            }
        }
        // the orbs your click used are used again
        for (auto* r : own) {
            if (std::find(lateTry.orbs.begin(), lateTry.orbs.end(), r) == lateTry.orbs.end()) {
                return false;
            }
        }
        if (p2) {
            // two of you: which one used something new isn't known, so nothing new may be used
            if (lateTry.orbs.size() != own.size()) {
                return false;
            }
            for (auto* o : lateTry.touched) {
                if (!buf.realUsedAt[0].contains(o) && !buf.realUsedAt[1].contains(o)) {
                    return false;
                }
            }
        }
        return true;
    }

    void lateMove(PlayLayer* layer, PlayerObject* p, PlayerObject* to) {
        float x = p->getPositionX(), px = p->m_position.x, lx = p->m_lastPosition.x;  // x stays: song and triggers go by it
        float y = p->getPositionY();
        if (p->m_isUpsideDown != to->m_isUpsideDown) {
            layer->flipGravity(p, to->m_isUpsideDown, true);
        }
        copyMotion(p, to);
        p->setPosition({ x, to->getPositionY() });
        p->m_position.x = px;
        p->m_position.y = to->m_position.y;
        p->m_lastPosition.x = lx;
        // v4.28: a ship, wave, UFO or swing keeps the angle you see. The game turns it bit by bit toward the way
        // it moved since the last step (updateShipRotation), so it eases into the new line by itself. The hidden
        // player's angle was worked out from a last position it never got, and your own last position stayed
        // behind when you were moved: the nose jumped, then tipped once more.
        if (!(p->m_isShip || p->m_isDart || p->m_isBird || p->m_isSwing)) {
            p->setRotation(to->getRotation());
        }
        [](auto* q, float dy) {
            if constexpr (requires { q->m_lastPlayerPos.y; }) {
                q->m_lastPlayerPos.y += dy;
            }
            else {
                q->m_shipRotation.y += dy;  // (its name in older bindings)
            }
        }(p, p->getPositionY() - y);
    }

    void lateApply(PlayLayer* layer, PlayerObject* p, PlayerObject* p2) {
        CCPoint seen = p->getPosition(), seen2 = p2 ? p2->getPosition() : CCPoint {};
        CCPoint tip = p->m_isDart && p->m_waveTrail ? p->m_waveTrail->m_currentPoint : seen;
        lateMove(layer, p, lateSnaps.back());
        if (p->m_isDart && !p2 && latePath.size() > 1) {
            glideWave(layer, 0, seen, tip, latePath);  // v4.31
        }
        else {
            glideStart(layer, 0, seen);
        }
        if (p2) {
            lateMove(layer, p2, lateSnaps2.back());
            glideStart(layer, 1, seen2);
            return;  // (nothing new was used: lateFits)
        }
        for (auto* o : lateTry.orbs) {
            if (auto* ring = typeinfo_cast<RingObject*>(o)) {
                ring->m_activatedByPlayer1 = true;
                if (!buf.realOrbs[0].contains(ring)) {
                    noteRealOrb(p, ring);
                }
            }
        }
        // v4.25: and the pads and portals: you've been through them now
        for (auto* o : lateTry.touched) {
            auto* effect = typeinfo_cast<EffectGameObject*>(o);
            if (effect && !effect->m_isMultiActivate) {
                effect->m_activatedByPlayer1 = true;
                buf.realUsedAt[0].try_emplace(o, tickCount);
            }
        }
    }

    constexpr int LATE_MORE = 5;       // v4.30: 3 before; there are twice as many moments to try
    constexpr int LATE_MORE_WAVE = 3;  // v4.31: as many as before again

    void lateFix(PlayLayer* layer, PlayerObject* p, PlayerObject* p2) {
        auto& ask = lateAsk;
        int since = tickCount - ask.tick;
        int need = ask.mid ? 1 : 2;  // the game has to have taken your click first
        if (since < need) {
            return;
        }
        int more = p->m_isDart ? (lateGrace.active ? 1 : LATE_MORE_WAVE) : lateGrace.active ? 3 : LATE_MORE;
        int slice = sliceOf(p);
        bool bad = false;
        for (int s = slice - 1; s <= slice + 1; ++s) {
            auto it = lateBad.find(s);
            bad = bad || (it != lateBad.end() && it->second >= 2);
        }
        int count = lateCount;
        auto at = [&](int i) { return (lateHead - i + static_cast<int>(lateSteps.size())) % static_cast<int>(lateSteps.size()); };
        // v4.24: up to 4 ticks (it was 2): where a forecast step is slow, 2 only had time for one or two moments
        if (count == 0 || since > need + more || realInputs != ask.inputs || buf.appliedInput != ask.down || !buf.queue.empty() ||
            p->m_isDashing || (p2 && p2->m_isDashing) || lateSteps[lateHead].speed != p->m_playerSpeed ||
            (bad && ask.waited < 2)) {
            ask.active = false;  // it's a different situation by now
            if (fullLog.open && ask.from == 0 && ask.look) {
                say("LATE CLICK: not looked at ({})", bad ? "it went wrong twice here" : realInputs != ask.inputs ? "you clicked again"
                    : p->m_isDashing ? "dashing" : count == 0 ? "just respawned" : "something else changed since");
            }
            return;
        }
        decltype(lateSteps) steps;
        for (int i = 0; i < count; ++i) {
            steps[i] = lateSteps[at(i)];
        }
        // v4.25: a click that used an orb was never looked at ("it did something else"): in two Kyouki sessions
        // 35 late presses in an orb died without a try. The orb belongs to
        // the click: it's played again with it, and only an earlier moment that uses the same orb counts.
        std::vector<RingObject*> own;
        {
            int first = 0;
            while (first < count && steps[first].tick > ask.tick) {
                ++first;
            }
            for (int who = 0; who < 2; ++who) {
                for (auto const& [o, tick] : buf.realUsedAt[who]) {
                    auto* ring = tick >= ask.tick && buf.realOrbs[who].contains(o) ? typeinfo_cast<RingObject*>(o) : nullptr;
                    if (ring) {
                        own.push_back(ring);
                    }
                }
            }
            char const* why = first >= count ? "it came right after a respawn, or after another one that was counted"
                : lateOrbs() - static_cast<int>(own.size()) != steps[first].orbs ? "an orb from before the click"
                : !std::all_of(own.begin(), own.end(), [](RingObject* r) { return latePlainOrb(r); }) ? "an orb that does more than move you"
                : nullptr;
            if (why) {
                ask.active = false;
                if (fullLog.open && ask.look) {
                    say("LATE CLICK: not looked at ({})", why);
                }
                return;
            }
        }
        ClickTimer timer;
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(2500);
        buf.simDeadlineOn = true;
        buf.simAborted = false;
        bool steer = lateSteer(p, p2);
        bool dual = p2 != nullptr;
        int horizon = std::min(ask.horizon, st(120));
        auto* to = lateSnaps.back();
        auto* to2 = dual ? lateSnaps2.back() : nullptr;
        auto from2 = [&](int i) { return dual ? lateSnaps2[at(i)] : nullptr; };
        int found = -1, resume = -1;
        bool wave = p->m_isDart && !dual;
        bool partly = false;
        int enough = std::max(st(45), (lateGrace.active ? 0 : ask.base - since) + st(30));
        bool look = ask.look && !bad;
        // a crash further on that your next click takes care of isn't this click's
        if (look && !steer && ask.down && ask.from == 0 && !lateGrace.active && ask.base - since >= st(NEXT_CLICK_MIN + 8)) {
            buf.planNow = buf.skipPress = true;
            bool fine = nextClickAt(layer, p, p2, dual, 0, true, horizon, holdEstimate(), ask.base - since) >= 0;
            buf.planNow = buf.skipPress = false;
            look = !fine;
        }
        ask.look = look;
        int until = lateGrace.active ? std::min(ask.tick, lateGrace.tick) : ask.tick;  // from before you hit something
        bool anyWave = p->m_isDart || (p2 && p2->m_isDart);
        int back = st(!steer ? basu::LATE_MAX_CLICK : anyWave ? basu::LATE_MAX_WAVE : basu::LATE_MAX_SHIP);
        for (int i = look ? basu::lateNext(steps, count, until, ask.down, ask.from, back) : -1; i >= 0;
             i = basu::lateNext(steps, count, until, ask.down, i + 1, back)) {
            int ago = tickCount - steps[i].tick;
            int lives = latePlay(layer, lateSnaps[at(i)], from2(i), steps[i].held, ask.down, ago, own) && lateFits(p, p2, own)
                ? lateScore(layer, to, to2, ask.down, horizon, ago) : 0;
            // v4.28 wave: how long it lasts without your next turn counts too. The first moment that made it could
            // still clip the corner: 15 deaths within 60 ticks of a counted click in Sonic Wave Infinity.
            bool ok = lives >= horizon;
            if (ok && wave) {
                int lasts = buf.baseEscape < 0 ? horizon : buf.baseCrash;
                // (tapping: only as long as you tap)
                int full = std::min(horizon, ask.goal > 0 ? ask.full - since
                    : std::min(st(basu::SHORT_TURN), std::max(st(8), recentGaps[0] + st(4))));
                if (lasts < full) {
                    ok = false;
                    if (lasts >= ask.goal - since && lasts >= ask.best + (ask.best > 0 ? st(6) : 1)) {
                        ask.best = lasts;
                        ask.bestTick = steps[i].tick;
                    }
                }
            }
            if (buf.simAborted) {
                resume = i;
                break;
            }
            ++ask.tried;
            if (ok) {
                found = i;
                break;
            }
            if (!steer && lives >= enough && lives > ask.best) {
                ask.best = lives;
                ask.bestTick = steps[i].tick;
            }
        }
        // v4.28: no earlier moment makes it all the way, but one lives much longer than the click as you made
        // it (which crashes for sure): that one counts, and you have the time for your next click
        if (found < 0 && ask.best > 0 && (resume < 0 || since >= need + more)) {
            buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(800);
            buf.simAborted = false;
            for (int i = 0; i < count; ++i) {
                if (steps[i].tick != ask.bestTick) {
                    continue;
                }
                if (basu::lateNext(steps, count, until, ask.down, i, back) == i &&
                    latePlay(layer, lateSnaps[at(i)], from2(i), steps[i].held, ask.down, tickCount - steps[i].tick, own) &&
                    lateFits(p, p2, own) && !buf.simAborted) {
                    found = i;
                    partly = !wave;
                    if (wave) {
                        buf.baseEscape = 0;
                        buf.baseCrash = ask.best;
                    }
                }
                break;
            }
            resume = -1;
        }
        // v4.26: your click waited for a search that found nothing. It goes back to when you made it: in the
        // Dec 26 logs 355 presses went in up to 4 ticks late like that (Climax 41%, BEING HOME 36%: on nearly
        // every try), so a click you had timed right could still miss.
        bool givenBack = false;
        if (found < 0 && ask.waited >= 2 && (resume < 0 || since >= need + more)) {
            buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(800);
            buf.simAborted = false;
            for (int i = 0; i < count; ++i) {
                if (steps[i].tick != ask.tick - ask.waited + 1) {
                    continue;
                }
                if (basu::lateNext(steps, count, ask.tick, ask.down, i, st(basu::LATE_MAX_CLICK)) == i &&
                    latePlay(layer, lateSnaps[at(i)], from2(i), steps[i].held, ask.down, tickCount - steps[i].tick, own) &&
                    lateFits(p, p2, own)) {
                    found = i;
                    givenBack = true;
                }
                break;
            }
            resume = -1;
        }
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        buf.clickExpired = false;
        sweepGhostLayer();
        if (resume >= 0 && found < 0 && since < need + more) {
            ask.from = resume + 1;  // out of time: on from there next tick (one tick was noted since)
            return;
        }
        ask.active = false;
        if (found < 0) {
            if (look && ask.tried > 0) {
                say("LATE CLICK: not fixable, {} earlier moment{} tried{}", ask.tried, ask.tried == 1 ? "" : "s",
                    ask.goal > 0 ? fmt::format(" (it lasts {}t without your next turn)", ask.base) : std::string());
            }
            return;
        }
        float dy = std::abs(to->getPositionY() - p->getPositionY());
        if (dual) {
            dy = std::max(dy, std::abs(to2->getPositionY() - p2->getPositionY()));
        }
        // v4.30: the ticks since then are noted the way they'd have gone (a plain click only: no orb, pad or portal
        // on the way). Otherwise they aren't yours any more and are forgotten, as before.
        // v4.31 a wave: only the way from the turn to where you are, for its trail.
        bool kept = false;
        latePath.clear();
        if (wave) {
            auto before = lateTry;
            latePath.push_back(lateSnaps[at(found)]->getPosition());
            buf.simDeadlineOn = false;
            bool same = latePlay(layer, lateSnaps[at(found)], nullptr, steps[found].held, ask.down, tickCount - steps[found].tick, own,
                latePathSink);
            buf.simDeadlineOn = deadlineOn;
            buf.simAborted = false;
            buf.clickExpired = false;
            sweepGhostLayer();
            if (!same) {
                latePath.clear();
                if (!lateTry.got) {
                    lateTry = before;
                }
            }
        }
        else if (!dual && found > 0 && lateTry.all.empty()) {
            auto before = lateTry;
            lateKeepFrom = found;
            buf.simDeadlineOn = false;
            kept = latePlay(layer, lateSnaps[at(found)], nullptr, steps[found].held, ask.down, tickCount - steps[found].tick, own, lateKeepSink) &&
                lateTry.all.empty();
            buf.simDeadlineOn = deadlineOn;
            buf.simAborted = false;
            buf.clickExpired = false;
            sweepGhostLayer();
            if (!lateTry.got) {
                lateTry = before;
            }
        }
        lateApply(layer, p, p2);
        if (!kept) {
            lateCount = 0;
        }
        bool dying = lateGrace.active;
        lateGrace.active = false;
        // what happens from here isn't the forecast of the click as you made it
        trust.active = false;
        logCheck = {};
        saveWatch.active = false;
        clearSaveMarks();
        if (givenBack) {
            ++troubleAt(layer->getCurrentPercent()).back;
            say("your press counts from when you made it again ({}t earlier, moved you {:.0f} units): no timing made it", ask.waited - 1, dy);
            return;
        }
        lateWatch.active = true;
        lateWatch.slice = slice;
        lateWatch.tick = logClock;
        lateWatch.inputs = realInputs;
        int earlier = ask.tick - steps[found].tick + 1;
        say("LATE CLICK: counted your {} {}t earlier at {:.2f}% (x {:.0f}, {}): as you made it {} (moved you {:.0f} units{}{})",
            ask.down ? "press" : "release", earlier, layer->getCurrentPercent(), p->getPositionX(), modeName(p),
            dying ? std::string("you had just crashed") : ask.goal > 0
                ? fmt::format("it lasted only {}t without your next turn", ask.base) : fmt::format("it crashed in {}t", ask.base), dy,
            dual ? ", both of you" : "", lateTry.orbs.empty() ? "" : ", with the orb");
        if (partly) {
            say("LATE CLICK: no moment made it all the way; from there you live {}t, not {}t", ask.best, dying ? 0 : ask.base);
        }
        noteMoved(layer->getCurrentPercent(), dy);
        if (fullLog.open) {
            fullLog.checkNo = 0;
            fullLog.lastKind = 4;  // judged as a saved click from here
            fullLog.lastNo = fullLog.inputs;
            fullLog.lastMatterClock = logClock - since;
            fullLog.lastNeedBy = buf.baseEscape >= 0 && steer ? since + buf.baseCrash : -1;
            fullLog.lastHorizonT = since + horizon;
        }
    }

    // Of your 169 late clicks in those logs, 110 came before the crash and 28 more at it or within 4 ticks
    // (17 ms) after it. So a death waits that long for your click. If none comes, or it wouldn't have
    // helped, you die as always.
    // v4.30 made it 8. v4.31: 4 again. Every death waited twice as long, with you flying on through what killed you,
    // and of the late wave clicks that came 3 to 8 ticks after the crash 10 of 15 died anyway (1 or 2 ticks: 7 of 31).
    constexpr int LATE_GRACE = 4;

    bool lateHoldDeath(PlayLayer* layer, PlayerObject* p, GameObject* object) {
        if (lateGrace.active) {
            return !lateGrace.over;
        }
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        auto* p2 = dual ? layer->m_player2 : nullptr;
        if (dual) {
            return false;  // v4.26.1
        }
        if (!buf.lateClicks || !buf.enabled || buf.killed || buf.owner != layer || (p != layer->m_player1 && (!p2 || p != p2)) ||
            p->m_isDead || object == layer->m_anticheatSpike || layer->m_isPlatformer || layer->m_levelEndAnimationStarted ||
            autoplay.active || (layer->m_level && layer->m_level->m_twoPlayerMode) ||
            ((layer->m_player1->m_isShip || (p2 && p2->m_isShip)) && !buf.shipBuffer) || layer->m_player1->m_isDashing ||
            (p2 && p2->m_isDashing) || lateCount < 2 || lateSteps[lateHead].tick != tickCount ||
            (!lateAsk.active && !buf.queue.empty())) {
            return false;
        }
        int slice = sliceOf(layer->m_player1);
        for (int s = slice - 1; s <= slice + 1; ++s) {
            if (auto it = lateBad.find(s); it != lateBad.end() && it->second >= 2) {
                return false;
            }
        }
        lateGrace = { true, false, tickCount, object, p };
        return true;
    }

    void lateGraceEnd(PlayLayer* layer) {
        auto* p = lateGrace.player ? lateGrace.player : layer->m_player1;
        layer->destroyPlayer(p, lateGrace.object);
        if (!p->m_isDead) {
            lateGrace.active = false;  // (noclip)
        }
    }

    // no click came in time: the game kills you by itself while you're still touching it; if you aren't
    // any more, it's done here
    void lateGraceTick(PlayLayer* layer, bool asked) {
        if (!lateGrace.active || lateAsk.active) {
            return;
        }
        int since = tickCount - lateGrace.tick;
        bool wasOver = lateGrace.over;
        lateGrace.over = asked || since > st(LATE_GRACE);
        if (wasOver) {
            lateGraceEnd(layer);
        }
    }

    void lateClickTick(PlayLayer* layer, PlayerObject* p) {
        if (!buf.lateClicks) {
            lateForget();
            return;
        }
        bool twoPlayer = layer->m_level && layer->m_level->m_twoPlayerMode;
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        // v4.26.1: not in a dual. v4.26.0 did it there (copies of player 2 every tick, both of you moved), and the
        // game crashed in duals only: CCSpriteBatchNode::swap, a sprite with index -1, while drawing. Which of
        // the two did it isn't known, so neither happens in a dual until it is.
        if (twoPlayer || dual || layer->m_isPlatformer || layer->m_levelEndAnimationStarted || !buf.ghost1 ||
            autoplay.active) {
            if (lateGrace.active) {
                lateGrace.over = true;
                lateGraceEnd(layer);
            }
            lateForget();
            return;
        }
        auto* p2 = dual ? layer->m_player2 : nullptr;  // v4.26: both of you
        bool asked = lateAsk.active;
        if (asked) {
            lateFix(layer, p, p2);
        }
        lateGraceTick(layer, asked);
        if (!p->m_isDead && !(p2 && p2->m_isDead)) {
            lateNote(layer, p, p2);
        }
    }

    // a death right after one, with nothing else clicked: twice at a spot and it's left out there
    void lateClickDeath() {
        if (lateWatch.active && logClock - lateWatch.tick <= st(24) && realInputs == lateWatch.inputs) {
            if (++lateBad[lateWatch.slice] == 2) {
                say("LATE CLICK: twice now you died within {}t of one here: no more at this spot this session", st(24));
            }
        }
        lateWatch.active = false;
    }


    // v4.26 does this timing lead into a dead end? A flip that lands safely can still leave you where every
    // next click hits something and not clicking does too. Wavterminal 52.5% (ball and spider at once): the
    // first press was held to x 23942, the first tick that lands safely, and from there every second press died
    // at once; from x 23948 on there was a way through. 126 deaths there on Dec 26. It plays on from the landing
    // without a click, and if that crashes, tries a click on every second tick before the crash.
    // 1 yes, 0 no, -1 not known (moving objects around, a portal, out of time).
    int routeDead(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int k, int release, int landAt) {
        auto* snap = lateSnaps.back();
        auto* snap2 = dual ? lateSnaps2.back() : nullptr;
        if (!snap || dual || landAt < 0) {  // v4.26.1: not in a dual (it needs a copy of player 2)
            return -1;
        }
        int want = std::max(landAt + 1, k + std::max(release, 1) + st(2));
        int len = want - k + st(72);
        long moving = buf.movingMax;
        bool full = buf.fullHorizon;
        // the click's own notes on its timings (every forecast writes over them)
        struct Notes {
            decltype(buf.safeAtByDelay) at = buf.safeAtByDelay;
            decltype(buf.safeWhyByDelay) why = buf.safeWhyByDelay;
            int runAt = buf.runSafeAt, runWhy = buf.runSafeWhy;
            ~Notes() {
                buf.safeAtByDelay = at;
                buf.safeWhyByDelay = why;
                buf.runSafeAt = runAt;
                buf.runSafeWhy = runWhy;
            }
        } notes;
        lateTryClear(want);
        buf.movingMax = 0;
        buf.fullHorizon = true;
        buf.recordUsed = &lateTry.running;
        buf.cpSink = lateSink;
        buf.cpEvery = want;
        SimEnd e;
        int ret = simulateOnce(layer, p1, p2, dual, k, true, len, release, len, &e);
        buf.cpSink = nullptr;
        buf.cpEvery = 0;
        buf.recordUsed = nullptr;
        buf.fullHorizon = full;
        bool still = buf.movingMax == 0;
        buf.movingMax = std::max(moving, buf.movingMax);
        if (buf.simAborted || !lateTry.got || lateTry.held || !still || buf.ghostHitPortal || buf.ghostSwitched || buf.ghostSolo ||
            buf.simSecond != dual) {
            return -1;
        }
        if (!buf.ghostDied) {
            return 0;
        }
        int crash = k + ret - want;  // from the landing on, without a click
        if (crash < st(3)) {
            return -1;
        }
        bool applied = buf.appliedInput, dead = true;
        float step = buf.firstStep;
        buf.appliedInput = false;
        buf.firstStep = 1.f;
        buf.replayUsed = &lateTry.all;
        int need = st(14);
        for (int j = crash - 1; j >= 0; j -= st(2)) {
            int r = simulateOrbs(layer, snap, snap2, dual, j, true, need, release, need, &e);
            if (buf.simAborted) {
                break;
            }
            if (r >= need) {
                dead = false;
                break;
            }
        }
        buf.replayUsed = nullptr;
        buf.firstStep = step;
        buf.appliedInput = applied;
        return buf.simAborted ? -1 : dead ? 1 : 0;
    }

    // v4.26: a held spider or ball press, on every tick it waits: the timings from the one it was given on are
    // tried, then whether your next click has a way through from each. The press goes to the middle of the first
    // run of timings that make it and lead on (at most 4 ticks into it). Without one: the middle of those that
    // make it, as for the cube.
    void aimRoute(PlayLayer* layer) {
        auto& q = buf.queue.front();
        auto* p1 = layer->m_player1;
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        auto* p2 = layer->m_player2;
        if (q.resume || !q.down || q.ticksLeft < 1 || !p1 || p1->m_isDead || (dual && p2->m_isDead) || buf.killed) {
            q.routeHorizon = 0;
            return;
        }
        int horizon = q.routeHorizon;
        int r0 = q.ticksLeft;
        int most = std::clamp(q.aimMax - q.aimFrom, 0, static_cast<int>(q.route.size()) - 1);
        bool spider = p1->m_isSpider || (dual && p2->m_isSpider);
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(3000);
        buf.simDeadlineOn = true;
        buf.simAborted = false;
        int good = 0;
        for (int d = 0; d <= most; ++d) {
            auto& state = q.route[d];
            if (state == 0) {
                SimEnd e;
                int r = simulateOrbs(layer, p1, p2, dual, r0 + d, true, horizon, q.aimRelease, horizon, &e);
                int land = r >= horizon && buf.runSafeWhy == 1 ? tickCount + buf.runSafeAt : -1;
                if (r < horizon && spider && !buf.simAborted && e != SimEnd::StopSearch) {
                    r = spiderScore(layer, p1, p2, dual, r0 + d, horizon, q.aimRelease, horizon, &e);
                }
                if (buf.simAborted) {
                    break;
                }
                state = r >= horizon ? 1 : 2;
                q.routeLand[d] = land;
            }
            if (state == 1) {
                int dead = q.routeLand[d] < 0 ? -1 : routeDead(layer, p1, p2, dual, r0 + d, q.aimRelease, q.routeLand[d] - tickCount);
                if (buf.simAborted) {
                    break;
                }
                state = dead == 1 ? 3 : 4;
            }
            if (state == 4) {
                if (++good >= st(8)) {
                    break;
                }
            }
            else if (good > 0) {
                break;
            }
        }
        bool cut = buf.simAborted;
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        buf.clickExpired = false;
        sweepGhostLayer();
        if (cut && q.ticksLeft > 1) {
            return;  // on from there next tick
        }
        q.routeHorizon = 0;
        auto run = [&](auto const& in) {
            std::pair<int, int> r { -1, -1 };
            for (int d = 0; d <= most; ++d) {
                if (in(q.route[d])) {
                    r = { r.first < 0 ? d : r.first, d };
                }
                else if (r.first >= 0) {
                    break;
                }
            }
            return r;
        };
        auto [a, b] = run([](int v) { return v == 4; });
        bool leads = a >= 0;
        if (!leads) {
            std::tie(a, b) = run([](int v) { return v == 1 || v == 3; });
        }
        if (a < 0) {
            return;
        }
        int pick = a + std::min((b - a) / 2, st(4));
        int ends = static_cast<int>(std::count(q.route.begin(), q.route.end(), 3));
        if (pick <= 0) {
            return;
        }
        moveHeld(pick, q.aimX);
        say("aim: press moved {}t later ({} timings {}{})", pick, b - a + 1, leads ? "make it" : "make it, none known to lead on",
            ends > 0 ? fmt::format(", {} lead into a dead end", ends) : std::string());
    }


    // v4.21: a press between two ticks. The buffer's held presses always landed at the start of a tick
    // (240 a second), but with Click Between Frames your own land anywhere in one, and some jumps only
    // work in between: Defeated Circles' first jump (mini cube, 0.5x) needs the press inside less
    // than half of one tick. In the Dec 24 / 25 logs you pressed there 45 times, 25 of them early
    // enough to be held, and none was: every whole tick lands on the second spike or runs into the first.
    // The search found two neighbouring ticks that crash in different ways. This halves the space between
    // them until a press makes it, then takes the middle of the timings around it that do.
    void refineSubTick(PlayLayer* layer) {
        auto& q = buf.queue.front();
        int horizon = q.subHorizon;
        q.subHorizon = 0;  // once
        auto* p1 = layer->m_player1;
        if (!q.down || q.resume || !p1 || p1->m_isDead || buf.killed) {
            return;
        }
        int r0 = std::max(q.ticksLeft, 0);
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(3000);
        buf.simDeadlineOn = true;
        buf.simAborted = false;
        int safeAt = 0;
        int tried = 0;
        auto run = [&](float f) {
            buf.pressFrac = f;
            SimEnd e;
            int r = simulateOrbs(layer, p1, layer->m_player2, false, r0, true, horizon, q.aimRelease, horizon, &e);
            buf.pressFrac = 0.f;
            ++tried;
            return buf.simAborted ? -1 : r;
        };
        float a = 0.f;
        float b = 1.f;
        float hit = -1.f;
        for (int i = 0; i < 6; ++i) {
            float m = (a + b) * 0.5f;
            int r = run(m);
            if (r < 0) {
                break;  // out of time
            }
            if (r >= horizon) {
                hit = m;
                safeAt = buf.runSafeAt;
                break;
            }
            (std::abs(r - q.subLo) <= std::abs(r - q.subHi) ? a : b) = m;
        }
        float lo = hit;
        float hi = hit;
        for (int i = 0; i < 3 && hit > 0.f; ++i) {
            float m = (a + lo) * 0.5f;
            int r = run(m);
            if (r < 0) {
                break;
            }
            (r >= horizon ? lo : a) = m;
            m = (b + hi) * 0.5f;
            r = run(m);
            if (r < 0) {
                break;
            }
            (r >= horizon ? hi : b) = m;
        }
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        sweepGhostLayer();
        // this click's checks were recorded for the whole tick
        trust.active = false;
        saveWatch.active = false;
        if (std::abs(logCheck.clickX - q.aimX) < 0.5f) {
            logCheck.active = false;
        }
        auto& mark = saveMarks[(saveMarkNext + saveMarks.size() - 1) % saveMarks.size()];
        bool mine = mark.active && std::abs(mark.x - q.aimX) < 0.5f;
        if (hit < 0.f) {
            if (mine) {
                mark.active = false;
            }
            // nothing there: your press goes in now, and your release keeps its distance to it
            for (auto& e : buf.queue) {
                e.ticksLeft = std::max(0, e.ticksLeft - r0);
            }
            buf.shift = std::max(0, buf.shift - r0);
            say("between the ticks: none of {} timings made it, your press goes in now", tried);
            return;
        }
        q.frac = std::clamp((lo + hi) * 0.5f, 0.01f, 0.98f);
        if (mine) {
            mark.safeWhy = 1;
            mark.safeAt = safeAt + 1;
        }
        noteSave(layer, std::max(1, r0));
        say("SAVED press between two ticks: +{:.2f}t from here (timings +{:.2f}..+{:.2f} make it, {} tried)", r0 + q.frac, r0 + lo, r0 + hi,
            tried);
    }

    void deliverPending(PlayLayer* layer, PlayerObject* player) {
        if (buf.sinceInput <= 998) {
            ++buf.sinceInput;
        }
        // v4.19: speedhack changes go in the log; the header only has the speed you started at
        {
            static float lastSpeed = -1.f;
            float speed = CCDirector::get()->getScheduler()->getTimeScale();
            if (std::abs(speed - lastSpeed) > 0.004f) {
                if (lastSpeed >= 0.f) {
                    say("game speed now {:.2f}x", speed);
                }
                lastSpeed = speed;
            }
        }
        if (wall.reportTick >= 0 && tickCount >= wall.reportTick) {  // v4.22
            wall.reportTick = -1;
            wall.dead = false;
            if (fullLog.open) {
                fullWrite(fmt::format("[{:>6}] respawn: {:.0f} ms after you died | restart took {:.1f} ms (the game {:.1f}, this mod {:.1f}) | "
                                      "longest frame since then {:.0f} ms (this mod {:.1f}) | first frames: {:.1f} ms, played as {:.1f} ms ({} ticks)",
                    logClock, wall.wait, wall.restart, wall.restartGame,
                    std::max(0.0, wall.restart - wall.restartGame), wall.worst, wall.worstMod, spawnClock.wanted * 1000.f,
                    spawnClock.given * 1000.f, std::max(spawnClock.ticks, 0)));
            }
        }
        // v2.85: nothing is sent to the game while you're dead (a press then carried over into
        // the next attempt)
        if (player->m_isDead) {
            return;
        }
        if ((buf.avoidMovers || buf.predictMovers || buf.observeMovers) && !watched.empty()) {
            updateWatched();
        }
        lateClickTick(layer, player);  // v4.23 (only with Late clicks on)
        if (player->m_isDead) {
            return;
        }

        bool twoPlayer = layer->m_level && layer->m_level->m_twoPlayerMode;
        bool dual = !twoPlayer && layer->m_gameState.m_isDualMode && layer->m_player2;
        if (!buf.shipBuffer && (player->m_isShip || (dual && layer->m_player2->m_isShip))) {
            resetPending();
            buf.autoReleased = false;
            if (buf.appliedInput != buf.realInput) {
                sendButton(layer, buf.realInput);
            }
            return;
        }
        // Left wave / robot while auto-released: the game goes back to what you're really holding.
        bool autoMode = player->m_isDart || player->m_isRobot || (dual && (layer->m_player2->m_isDart || layer->m_player2->m_isRobot));
        if (buf.autoReleased && !buf.autoDash && !autoMode) {
            buf.autoReleased = false;
        }
        if (buf.waveRescued && !player->m_isDart) {
            buf.waveRescued = false;  // v4.10: left the wave: the game goes back to what you're holding
        }

        // v2.80: an auto-click you never followed up on ends after a while
        if (buf.autoClicked && !buf.realInput && tickCount - buf.autoClickTick > st(30)) {
            buf.autoClicked = false;
            buf.autoSwallowing = false;
            buf.autoHoldYours = false;
        }
        if (buf.queue.empty()) {
            if (buf.appliedInput != buf.realInput && !buf.autoReleased && !buf.autoClicked && !buf.waveRescued) {
                sendButton(layer, buf.realInput);
            }
            // v4.10 Wave wall rescue (its own switch), every physics tick with a 1 ms limit
            if (buf.waveRescue && buf.rescueArmed && !layer->m_isPlatformer && player->m_isDart && !player->m_isDashing &&
                !layer->m_levelEndAnimationStarted && !buf.waveRescued && buf.appliedInput == buf.realInput) {
                auto deadline = buf.simDeadline;
                bool deadlineOn = buf.simDeadlineOn;
                buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(1000);
                buf.simDeadlineOn = true;
                buf.simAborted = false;
                tryWaveRescue(layer, player);
                buf.simDeadline = deadline;
                buf.simDeadlineOn = deadlineOn;
                buf.simAborted = false;
            }
            // v3.6.x Rescue outside Wide: wave auto-release / missed-click help after a fresh press
            // this attempt, polled every second physics tick with a 1 ms limit
            bool allow = buf.autoNormalRuns && buf.rescueArmed && !layer->m_isPlatformer && !player->m_isShip &&
                         !layer->m_levelEndAnimationStarted;
            // v3.7.8: Rescue never lets go of your wave. Its release needed a path that coasts the whole
            // look-ahead with no more input, and in tight wave parts that's a path out of the route into
            // empty space (Shadow Solar Flare: "holding dies in 1t, letting go lives 50t" ~40 times at the
            // same headhitters, each followed by your press held back 7-15 ticks and a death). The wave
            // buffer for your own presses and releases is unchanged.
            buf.autoRelease = false;
            buf.autoClick = allow;
            buf.robotAutoRelease = buf.dashAutoRelease = false;
            if (allow && buf.appliedInput == buf.realInput && tickCount - buf.lastAutoPoll >= 2) {
                buf.lastAutoPoll = tickCount;
                buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(1500);  // v4.3: was 1 ms
                buf.simDeadlineOn = true;
                buf.simAborted = false;
                tryAutoRelease(layer, player);
                if (!buf.simAborted) {
                    tryAutoClick(layer, player);
                }
                buf.simDeadlineOn = false;
                buf.simAborted = false;
            }
            sweepGhostLayer();
            return;
        }

        // v4.21: once, at the first tick start after the click
        if (buf.queue.front().subHorizon > 0) {
            refineSubTick(layer);
        }
        if (buf.queue.front().routeHorizon > 0) {
            aimRoute(layer);  // v4.26
        }
        // v4.18: once, a tick after the click
        if (buf.queue.front().aimHorizon > 0 && buf.queue.front().ticksLeft < buf.queue.front().aimFrom) {
            aimHeldPress(layer);
        }
        // Check before decrementing: an input queued with N ticks fires right before
        // physics step N, which is exactly what simulate(delay = N) tested.
        while (!buf.queue.empty() && buf.queue.front().ticksLeft <= 0) {
            if (buf.queue.front().resume) {
                // v2.85 no-hitch: the search for this click goes on now
                auto q = buf.queue.front();
                buf.queue.pop_front();
                resumeClick(layer, q);
                continue;
            }
            bool down = buf.queue.front().down;
            float frac = buf.queue.front().frac;
            buf.queue.pop_front();
            buf.releaseShift = down ? buf.shift : 0;
            if (down != buf.appliedInput) {
                if (frac > 0.f && down && !dual && player == layer->m_player1 && player->m_isOnGround && buf.subCut <= 0.f) {
                    // v4.21: the first part of this tick on the ground, then the press (see the update hook)
                    buf.subShift = buf.tickDx * frac;
                    buf.subCut = frac;
                    slideAlong(player, buf.subShift);
                }
                sendButton(layer, down);
            }
        }
        for (auto& q : buf.queue) {
            --q.ticksLeft;
        }
        if (buf.queue.empty()) {
            buf.shift = 0;
        }
    }
