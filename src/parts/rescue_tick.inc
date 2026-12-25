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
        say("aim: press moved {}t later, into the middle of the timings that make it ({} of the next {} work from here)", pick,
            b - a + 1, b + 1);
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
        // v2.85: nothing is sent to the game while you're dead (a press then carried over into
        // the next attempt)
        if (player->m_isDead) {
            return;
        }
        if ((buf.avoidMovers || buf.predictMovers || buf.observeMovers) && !watched.empty()) {
            updateWatched();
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
