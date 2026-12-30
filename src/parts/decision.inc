// part: decision.inc - Wave rhythm and intercept(): the decision for every click.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    void pushGap(int gap) {
        recentGaps[2] = recentGaps[1];
        recentGaps[1] = recentGaps[0];
        recentGaps[0] = gap;
    }
    // your spam rhythm: the last three gaps all 6-24 ticks and close to each other (0 = no rhythm)
    int waveRhythm() {
        int lo = std::min({ recentGaps[0], recentGaps[1], recentGaps[2] });
        int hi = std::max({ recentGaps[0], recentGaps[1], recentGaps[2] });
        if (lo < st(6) || hi > st(24) || hi * 10 > lo * 17) {
            return 0;
        }
        return (recentGaps[0] + recentGaps[1] + recentGaps[2] + 1) / 3;
    }

    // v4.2 macro guide (defined with the macro reader)
    void guideLoad(PlayLayer* layer, bool force);
    int guideDelay(PlayLayer* layer, PlayerObject* p1, bool down, int maxDelay);

    bool intercept(GJBaseGameLayer* self, bool down, bool isPlayer1) {
        ClickTimer timer;
        clickBudget();
        auto* layer = GameManager::get()->m_playLayer;
        if (!layer) {
            return false;
        }
        // v2.85 no-hitch: a search going on from an earlier tick starts after the delays it
        // already tried. A new input of yours meanwhile ends it: the waiting click becomes a
        // plain delayed click, and this input follows it as usual.
        bool resuming = resumeNow;
        searchFrom = resuming ? std::max(1, resumeEntry.from) : 1;
        budgetCutK = 0;
        searchAborted = false;  // v4.24
        sameTries = SAME_CRASH_TRIES;
        pressSearch = pressOwn = needOrb = false;  // v4.25
        needOrbGood = needOrbDecoy = idleWhole = false;  // v4.29
        idleActAt = -1;
        idleFor = -1;
        struct SearchFromReset {
            ~SearchFromReset() {
                searchFrom = 1;
                buf.planNow = false;
                buf.orbGoal = false;
                buf.graceObj = nullptr;  // v4.6: only for this click's own forecasts
            }
        } searchFromReset;
        if (!resuming) {
            for (auto& q : buf.queue) {
                q.resume = false;
            }
        }
        // v4.12: in a one-player level the alternate (P2-side) key is player 1's too
        bool steersP1 = isPlayer1 || !(layer->m_level && layer->m_level->m_twoPlayerMode);
        // v2.80: the mod already clicked for you here; your own late click (press and its
        // release) is swallowed so it doesn't jump a second time
        if (buf.autoClicked && steersP1 && !resuming) {
            // v4.13: only a press within RESCUE_COPY ticks of the auto click is your late copy of it
            // (and then its release too); a later press is a new click of yours. The auto click's own
            // hold ends there (robot keeps it: its height is in the hold) and your press is decided
            // as usual.
            // Your late copy no longer gets dropped either: while the auto click is still held, its
            // planned release is cancelled and it stays held as long as you hold (holding through a
            // landing jumps again, as without the mod; in v4.12 the auto release let go under your
            // held key, so that next jump never came).
            int since = tickCount - buf.autoClickTick;
            bool copy = down ? since <= st(RESCUE_COPY) || (layer->m_player1->m_isRobot && !layer->m_player1->m_isOnGround)
                             : buf.autoSwallowing;
            if (copy) {
                buf.realInput = down;
                if (down) {
                    buf.autoSwallowing = true;
                    if (!buf.queue.empty() && !buf.queue.back().down && buf.appliedInput) {
                        buf.queue.clear();
                        buf.autoHoldYours = true;
                        say("AUTO click: your press {}t after it is its late copy: it stays held while you hold", since);
                    }
                    else {
                        say("AUTO click: your own press ignored ({}t after it: already clicked for you)", since);
                    }
                    return true;
                }
                buf.autoClicked = false;
                buf.autoSwallowing = false;
                if (buf.autoHoldYours) {
                    buf.autoHoldYours = false;
                    buf.appliedInput = false;
                    say("AUTO click: let go with your release");
                    return false;  // your release lets it go
                }
                say("AUTO click: your own release ignored (already let go)");
                return true;
            }
            buf.autoClicked = false;
            buf.autoSwallowing = false;
            buf.autoHoldYours = false;
            autoWatch.active = false;  // what happens now is your own click's
            if (down) {
                if (!buf.queue.empty() && !buf.queue.back().down && buf.appliedInput) {
                    buf.queue.clear();  // the auto click's release: let go now, your press comes next
                    sendButton(layer, false);
                }
                say("AUTO click: your press {}t after it is a new click, decided as usual", since);
            }
            else {
                return true;  // a release with no swallowed press: nothing of yours to let go of
            }
        }

        auto* level = layer->m_level;
        bool twoPlayer = level && level->m_twoPlayerMode;
        // v2.55: a P2-side input in a two-player level only steers Player 2 while dual mode is
        // on; before that it moves Player 1 (Relief's wave parts), so it's buffered like a P1 input.
        if (twoPlayer && !isPlayer1 && layer->m_gameState.m_isDualMode) {
            return false;
        }
        // In two-player levels P2 is someone else: never simulate P1's input on it.
        bool dual = !twoPlayer && layer->m_gameState.m_isDualMode && layer->m_player2;

        if (!resuming) {
            buf.isPlayer1 = isPlayer1;
            buf.realInput = down;
            if (down) {
                saveWatch.active = false;  // v4.11
                autoWatch.active = false;  // v4.13
            }
        }
        if (buf.autoReleased && !resuming) {
            // the game already let go for you: your real release has nothing left to do
            buf.autoReleased = false;
            buf.autoDash = false;
            if (!down) {
                return true;
            }
        }
        if (buf.waveRescued && !resuming && steersP1) {
            // v4.10: the wave rescue already turned this way for you: your own turn has nothing left
            // to do. The opposite input is yours to steer with as usual.
            buf.waveRescued = false;
            if (down == buf.waveRescueDown && buf.appliedInput == down) {
                say("WAVE RESCUE: your own {} came {}t after it (already done)", down ? "press" : "release",
                    logClock - buf.waveRescueClock);
                buf.shift = 0;
                buf.lastBase = -2;  // not judged
                return true;
            }
        }
        if (!buf.enabled || layer->m_levelEndAnimationStarted) {
            buf.appliedInput = down;
            return false;
        }
        if (buf.practiceOnly && !layer->m_isPracticeMode) {
            buf.appliedInput = down;
            return false;
        }
        // v2.4: the ghost never presses left/right, so platformer predictions are meaningless.
        if (layer->m_isPlatformer) {
            buf.appliedInput = down;
            return false;
        }

        auto* p1 = self->m_player1;
        auto* p2 = dual ? layer->m_player2 : nullptr;

        // v2.18 Click Between Frames: a click that arrives in the middle of P1's physics step
        // landed `midTick` of the way through the tick (measured from how far P1 has moved
        // since the tick started). The ghost then starts with the rest of that tick, and
        // delayed inputs are queued one tick sooner, because the game's next tick boundary
        // is already the ghost's tick 1.
        float midTick = 0.f;
        if (buf.cbfSync && buf.inRealUpdate && p1 && std::abs(buf.tickDx) > 0.01f && !resuming) {
            midTick = std::clamp((p1->getPosition().x - buf.tickStartX) / buf.tickDx, 0.f, 0.999f);
        }
        buf.firstStep = 1.f - midTick;
        struct FirstStepReset {
            ~FirstStepReset() {
                buf.firstStep = 1.f;
            }
        } firstStepReset;
        int early = midTick > 0.f ? 1 : 0;

        // v4.23: you've just hit something: this is the click a death is waiting for (lateHoldDeath). It goes
        // to the game, and the next tick looks whether it would have made it a little earlier.
        if (lateGrace.active && p1 && steersP1 && !resuming && !dual && !lateGrace.over) {
            resetPending();
            pushGap(buf.sinceInput);
            turnMemory.died(buf.sinceInput);  // v4.28
            buf.sinceInput = 0;
            bool wave = p1->m_isDart || (dual && p2 && p2->m_isDart);
            int look = wave ? fullWaveHorizon((p1->m_isDart ? p1 : p2)->m_vehicleSize < 1.f)
                            : st(isFlying(p1) || (dual && p2 && isFlying(p2)) ? 48 : 120);
            lateAsk = { true, down, buf.inRealUpdate, tickCount, realInputs, 0, look, 0 };
            lateAfter = tickCount - lateGrace.tick;
            buf.appliedInput = down;
            return false;
        }

        bool anyShip = p1 && (p1->m_isShip || (p2 && p2->m_isShip));
        if (!p1 || p1->m_isDead || (anyShip && !buf.shipBuffer)) {
            resetPending();
            buf.appliedInput = down;
            return false;
        }

        if (down && buf.queue.empty()) {
            buf.releaseShift = 0;
        }

        bool p1Wave = p1->m_isDart;
        bool anyWave = p1Wave || (p2 && p2->m_isDart);
        bool mini = (p1Wave && p1->m_vehicleSize < 1.f) || (p2 && p2->m_isDart && p2->m_vehicleSize < 1.f);
        // v4.2 plan ahead: cube, ball, UFO, robot, spider and swing clicks (wave and ship stay as they were)
        buf.planNow = buf.planAhead && !anyWave && !anyShip;
        buf.orbGoal = buf.planNow;  // v4.4

        // Wave spam: don't fight fast inputs. Counted for every input, including ones made
        // while a delayed input is waiting (v2.5.1 skipped those, so a spam that started
        // with a buffered click never reached the streak and its taps got collapsed).
        // Once the streak is reached, anything still waiting is dropped and your inputs
        // go straight to the game until you pause for longer than the spam gap.
        // v2.44: ship is steered by feathering, so it gets its own, much shorter spam gap;
        // otherwise nearly every ship input counted as spam and was never buffered.
        int spamGap = st(anyShip && !anyWave ? std::clamp(buf.shipSpamGap, 2, 40) : std::clamp(buf.spamGap, 4, 40));
        if (!resuming) {
            if (buf.sinceInput < spamGap) {
                ++buf.rapid;
            }
            else {
                buf.rapid = 0;
            }
            pushGap(buf.sinceInput);  // v4.3
            turnMemory.input(p1->m_isDart, down, p1->getPositionX(), p1->getPositionY(), buf.sinceInput);  // v4.28
            buf.sinceInput = 0;
        }
        bool anyUfo = p1->m_isBird || (p2 && p2->m_isBird);
        bool anyBall = p1->m_isBall || (p2 && p2->m_isBall);
        bool anySwing = p1->m_isSwing || (p2 && p2->m_isSwing);
        if ((anyWave || anyShip || (anyUfo && buf.ufoSmart) || (anyBall && buf.ballSmart) || (anySwing && buf.swingSmart)) &&
            buf.rapid >= buf.spamStreak) {
            if (buf.explain) {
                say("pass {}: spam ({} fast inputs in a row, gap < {}t)", down ? "press" : "release", buf.rapid, spamGap);
            }
            // v2.47: path view marks inputs that skipped prediction (gray dot on you), so a
            // missing path isn't mistaken for a broken mod
            if (buf.showPath && buf.pathNode) {
                buf.pathNode->clear();
                buf.pathNode->drawDot(p1->getPosition(), 4.f, { 0.6f, 0.6f, 0.65f, 0.9f });
            }
            // v2.63.2: waiting inputs are played one per tick, in order, starting next tick, with
            // this one right after them. v2.61 dropped them (like v2.48), so a turn you made
            // just never happened; v2.49 sent them all at once, which turned a waiting press +
            // this release into a zero-length tap.
            if (!buf.queue.empty()) {
                int tick = 0;
                for (auto& q : buf.queue) {
                    q.ticksLeft = tick++;
                }
                queueInput(tick, down);
                return true;
            }
            buf.appliedInput = down;
            return false;
        }

        // v4.6 wave mode only: while a delayed input waits, a quick opposite input fires
        // one tick after it; pressing the same way again cancels that. (The default wave
        // mode shifts it like the cube does, below, so your zigzag keeps its shape.)
        if (!buf.queue.empty() && anyWave && buf.waveV46) {
            auto first = buf.queue.front();
            buf.queue.erase(buf.queue.begin() + 1, buf.queue.end());
            if (down != first.down) {
                queueInput(first.ticksLeft + 1, down);
            }
            return true;
        }

        // A delay is in progress: shift this input by the same amount so your
        // rhythm (tap length, hold length, follow-up clicks) is preserved.
        if (!buf.queue.empty()) {
            auto const& previous = buf.queue.back();
            int after = previous.ticksLeft;
            // low latency: a new press isn't shifted, it goes right after what's already queued
            int requested = buf.lowLatency && down ? after : std::max(buf.shift - early, after);
            queueInput(anyWave ? basu::orderedWaveEdge(requested, down, after, previous.down) : requested, down);
            return true;
        }

        // Releases only matter for wave and robot.
        if (!p1Wave) {
            bool robot = p1->m_isRobot;
            bool wave2 = false;
            if (p2 && !robot) {
                wave2 = p2->m_isDart;
                if (!wave2) {
                    robot = p2->m_isRobot;
                }
            }
            // v2.16: letting go ends a dash, so dash releases are predicted like robot ones.
            bool dashing = p1->m_isDashing || (p2 && p2->m_isDashing);
            if (!wave2 && !down && !robot && !dashing && !anyShip) {
                if (buf.releaseShift > 0) {
                    // the press was delayed, so its release is delayed by the same amount:
                    // the hold length the ghost was tested with is the one the game gets
                    buf.shift = buf.releaseShift;
                    buf.releaseShift = 0;
                    queueInput(buf.shift, false);
                    return true;
                }
                buf.appliedInput = false;
                return false;
            }
        }

        bool anyFlyer = isFlying(p1) || (p2 && isFlying(p2));  // wave / ufo / swing
        int horizon = st(anyFlyer ? 48 : std::clamp(buf.groundHorizon, 48, 240));
        if (anyWave) {
            horizon = fullWaveHorizon(mini);
        }
        // v4.8: where forecast steps are slow (big moving structures: New Record, Cosmic Cyclone),
        // a 120-tick forecast of pressing as you did used the whole click, so no other timing was
        // ever tried ("best +1t -> 0t"). There the look-ahead is shortened so a search still fits.
        if (!anyWave && buf.tickCostUs > 8.0) {
            int fit = static_cast<int>(HARD_MS * 1000.0 * 0.3 / buf.tickCostUs);
            int cut = std::max(st(60), fit);
            if (cut < horizon) {
                horizon = cut;
                buf.horizonCut = cut;
            }
        }
        int maxDelay = st(anyWave ? buf.ticksWave : (anyShip ? std::clamp(buf.shipMaxDelay, 0, 16) : buf.ticksAll));
        // v4.30: when you aren't tapping, a wave click may wait half as long again and a ship click a frame more, for
        // the ones nothing sooner fixes (the search takes the smallest wait that makes it). On Dec 30, 80 wave clicks
        // and 149 ship clicks had their crash well past the longest wait and found nothing in it.
        if (recentGaps[0] > st(20) && maxDelay > 0) {
            if (anyWave) {
                maxDelay = std::min(maxDelay + maxDelay / 2, std::max(maxDelay, st(24)));
            }
            else if (anyShip) {
                maxDelay = std::max(maxDelay, std::min(maxDelay + st(4), st(8)));
            }
        }
        if (buf.lowLatency) {
            maxDelay = std::min(maxDelay, st(4));  // at most 1 frame (60 fps) of delay
        }
        if (buf.perMode) {
            maxDelay = st(buf.modeTicks[modeIndex(p1, p2)]);  // v2.88: your frames for this mode (over low latency's cap)
        }
        // v3.0: a mode (normal or mini size) switched off on the Modes page gets raw clicks
        {
            int mi = modeIndex(p1, p2);
            PlayerObject* who = (mi == 4 && p2 && p2->m_isDart && !p1->m_isDart) ? p2 : p1;
            bool mini = who->m_vehicleSize < 0.95f;
            if (buf.modeOff & (1u << (mi * 2 + (mini ? 1 : 0)))) {
                maxDelay = 0;
            }
        }
        // v4.14 wave tapping fast: a held-back turn is at most half your last gap late, so it
        // still comes well before your next tap. A bigger hold made your next tap wait behind it
        // (both turns at once) or left it a sliver of a segment: in mini wave spam that broke your
        // rhythm.
        if (anyWave && recentGaps[0] <= st(20)) {
            maxDelay = std::min(maxDelay, std::max(st(1), recentGaps[0] / 2));
        }
        if (resuming) {
            maxDelay -= resumeEntry.elapsed;  // the time since your click counts
            if (maxDelay < searchFrom) {
                maxDelay = 0;
            }
        }
        if (maxDelay <= 0) {
            if (buf.explain) {
                say("pass {}: max delay is 0 for this mode", down ? "press" : "release");
            }
            buf.appliedInput = down;
            return false;
        }

        // Wave releases are predicted separately, so hold there. Robot jump height depends
        // on the hold, so use your usual robot hold (once known); everything else (cube,
        // ball, ufo, spider, swing) re-triggers while held, so model a tap.
        bool anyRobot = p1->m_isRobot || (p2 && p2->m_isRobot);
        int releaseAfter = -1;
        if (down && !anyWave && !anyShip) {
            releaseAfter = anyRobot ? robotUsual(-1) : holdEstimate();
        }

        // v4.3 trust check: a spot where a save's forecast was wrong this session gets no saves
        // v4.14: wave too, and spots found by the outcome / forecast checks (see distrustAround)
        bool distrusted = !untrusted.empty() && untrustedNear(sliceOf(p1));
        // v4.2 macro guide: the bot's next input of this kind, if it's up to the max delay away
        int guideK = (buf.guideOn && !resuming && !twoPlayer && !anyShip && !distrusted) ? guideDelay(layer, p1, down, maxDelay) : -1;

        // On the ground a press is a jump; only move it onto an orb if the setting says so.
        bool grounded = p1->m_isOnGround && (!p2 || p2->m_isOnGround);
        if (buf.explain && down && grounded && !buf.orbAlignGround && !anyWave && !anyShip && buf.orbAlign && buf.smart && !resuming) {
            // v2.42: is there an orb right ahead that this ground jump could have been moved onto?
            SimEnd probeEnd;
            buf.skipPress = true;
            buf.orbClick = false;
            int window = st(std::clamp(buf.orbWindow, 1, 64));
            simulate(layer, p1, p2, dual, 0, true, window + 2, -1, window + 2, &probeEnd);
            buf.skipPress = false;
            buf.orbClick = buf.assumeOrbs;
            if (buf.firstOrbTick >= 0 && buf.firstOrbTick <= window) {
                say("orb: you'd touch an orb at t{}, but this press is from the ground ('also from the ground' is off)",
                    buf.firstOrbTick);
            }
        }
        if (down && !anyWave && !anyShip && buf.orbAlign && buf.smart && (!grounded || buf.orbAlignGround) && !resuming && guideK <= 0 &&
            !distrusted) {
            int orbLanded = 0;
            int k = memorySaysSkip(sliceOf(p1)) ? 0 : alignOrb(layer, p1, p2, dual, horizon, releaseAfter, memoryDelay(sliceOf(p1)), maxDelay, &orbLanded);
            if (k > 0 && (buf.clickExpired || std::chrono::steady_clock::now() > buf.simDeadline)) {
                k = 0;  // v3.6.x: a timed-out orb alignment is discarded
            }
            if (k > 0 && trainInstead(layer, k, down, "orb")) {
                decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
                buf.appliedInput = down;
                return false;
            }
            if (k > 0) {
                // v2.80.1: says so when it isn't a full save (the orb is used, but a crash still follows)
                say("ORB {} +{}t ({:g}f) -> {}t{}", buf.orbWasTiming ? "timing" : "press", k, k * TICK, orbLanded,
                    orbLanded < horizon ? fmt::format(" (not a full save: still crashes in {}t)", orbLanded) : std::string());
                buf.coreDone = true;  // alignOrb already drops a timing it didn't finish in time
                noteSave(layer, k);
                buf.trustOrbAligned = true;
                decided(layer, p1, p2, dual, k, down, horizon, releaseAfter);
                buf.trustOrbAligned = false;
                buf.shift = k;
                queueInput(k - early, down);
                return true;
            }
        }

        buf.sawMover = false;
        buf.trackMovers = buf.avoidMovers || buf.predictMovers || buf.observeMovers;
        SimEnd end;
        bool cubeStyleWave = anyWave && !buf.waveV46;
        bool robotPress = down && anyRobot && !anyWave && buf.robotSmart;
        // v2.82 robot release: letting go sets the jump's height, so it's judged like the press
        // (the jump has to land safely) instead of "lives a bit longer than letting go now"
        bool robotRelease = !down && anyRobot && !anyWave && !anyShip && buf.robotSmart;
        bool anySpider = p1->m_isSpider || (p2 && p2->m_isSpider);
        bool spiderPress = down && anySpider && !anyWave && !robotPress && buf.spiderSmart;
        bool ufoPress = down && anyUfo && !anyWave && !anyShip && buf.ufoSmart;  // v2.40
        // v2.51 swing: one flip, then nothing for the whole look-ahead, crashes into what your
        // next flip would have avoided. Scored like the UFO: could one more flip have saved it?
        bool swingPress = down && anySwing && !anyWave && !anyShip && !ufoPress && buf.swingSmart;
        ufoPress = ufoPress || swingPress;
        bool shipInput = anyShip && !anyWave;  // v2.25: press or release, both steer the ship
        // v4.26: a press that flips a spider or a ball (or both in a dual)
        bool routePress = down && (anySpider || anyBall) && !anyWave && !anyShip && !anyRobot && !ufoPress && !twoPlayer;

        // v4.3 wave spam (Plan ahead): in a fast zigzag every input "died" at your next one (the
        // normal check wants 16 quiet ticks after a turn), so nothing was ever saved and each input
        // cost a full search. With a steady rhythm, the forecast now turns where your next input
        // comes: an input is fine if it lasts until then; one that crashes first (too early) is
        // held back the least it takes to make it past your next turn.
        int rhythm = (cubeStyleWave && buf.planAhead && !dual && !resuming && guideK <= 0 && !distrusted) ? waveRhythm() : 0;
        if (rhythm > 0) {
            struct PlanReset {
                bool bounds = buf.checkManualWaveBounds;
                ~PlanReset() {
                    buf.plan = nullptr;
                    buf.checkManualWaveBounds = bounds;
                }
            } planReset;
            std::vector<int> turn { rhythm };
            auto rhythmRun = [&](int k, int target, SimEnd* e) {
                buf.plan = &turn;
                buf.checkManualWaveBounds = k > 0 && !buf.offscreenFill;  // no shortcuts through a known wall
                int r = simulateOrbs(layer, p1, p2, dual, k, down, horizon, -1, target, e);
                buf.plan = nullptr;
                if (buf.manualWaveExitedBounds) {
                    r = 0;
                }
                return r;
            };
            std::string tag = midTick > 0.f ? fmt::format(" @{:.2f}", midTick) : std::string();
            int after = std::min(rhythm, st(10));  // how long past your next turn it has to make it
            SimEnd e0;
            int now = rhythmRun(0, rhythm + after, &e0);
            if (now >= rhythm + st(2) || e0 == SimEnd::StopSearch || buf.train) {
                buf.lastBase = now >= rhythm + st(2) ? horizon : now;  // v4.12 full log: judged (fine if you keep your rhythm)
                buf.lastHorizon = horizon;
                decided(layer, p1, p2, dual, 0, down, horizon, -1);
                buf.appliedInput = down;
                return false;
            }
            int last = std::min(maxDelay, rhythm - st(4));
            for (int k = 1; k <= last && !clickOverTime(); ++k) {
                SimEnd e;
                int target = rhythm - k + after;
                int ret = rhythmRun(k, target, &e);
                if (e == SimEnd::StopSearch) {
                    break;
                }
                if (ret >= target) {
                    // v4.12: and without that next turn it has to last until 4 ticks past it
                    SimEnd plain;
                    buf.checkManualWaveBounds = !buf.offscreenFill;
                    int alone = simulateOrbs(layer, p1, p2, dual, k, down, horizon, -1, rhythm - k + st(4), &plain);
                    if (buf.simAborted) {
                        break;
                    }
                    if (alone < rhythm - k + st(4) || buf.manualWaveExitedBounds) {
                        if (buf.explain) {
                            say("spam +{}t: needs your next turn by t{} (your rhythm {}t), skipped", k, k + alone, rhythm);
                        }
                        continue;
                    }
                    buf.coreDone = !buf.simAborted;
                    buf.lastBase = now;  // v4.12 full log: this input was judged
                    buf.lastHorizon = rhythm + after;
                    noteSave(layer, k);
                    say("SAVED {}{} +{}t ({:g}f)  {}->{}  [spam, your rhythm {}t]", down ? "press" : "release", tag, k, k * TICK, now,
                        k + ret, rhythm);
                    decided(layer, p1, p2, dual, k, down, horizon, -1);
                    buf.shift = k;
                    queueInput(k - early, down);
                    return true;
                }
            }
            if (buf.explain) {
                say("spam (rhythm {}t): {}{} crashes in {}t and no hold-back up to +{}t fixes it with your rhythm", rhythm,
                    down ? "press" : "release", tag, now, last);
            }
            // v4.12: then the normal wave search gets it (as before v4.3), with whatever time is left
            if (clickOverTime() || buf.simAborted) {
                decided(layer, p1, p2, dual, 0, down, horizon, -1);
                buf.appliedInput = down;
                return false;
            }
        }
        buf.captureKiller = true;
        buf.baseTouchedDown = false;
        buf.killerSeen = false;
        buf.baseEscape = -1;
        buf.aheadFails = 0;
        buf.killerObj = nullptr;
        auto runBase = [&]() {
            return cubeStyleWave ? waveScore(layer, p1, p2, dual, 0, down, horizon, horizon, &end)
                 : robotPress    ? robotScore(layer, p1, p2, dual, 0, horizon, horizon, &end)
                 : spiderPress   ? spiderScore(layer, p1, p2, dual, 0, horizon, releaseAfter, horizon, &end)
                 : ufoPress      ? ufoScore(layer, p1, p2, dual, 0, horizon, releaseAfter, horizon, &end)
                 : shipInput     ? shipScore(layer, p1, p2, dual, 0, down, horizon, horizon, &end)
                                 : simulateOrbs(layer, p1, p2, dual, 0, down, horizon, releaseAfter, horizon, &end);
        };
        buf.dashCrashSeen = false;  // v4.17
        buf.dashCrashStart = -1;
        // v4.24: a search going on from the last tick: pressing now is the timing after the one you clicked
        // at, and that one was tried and crashed. The time goes into timings not tried yet.
        bool baseKnown = resuming && resumeEntry.base > 0 && !cubeStyleWave && !shipInput;
        end = SimEnd::Ok;
        if (baseKnown) {
            buf.settleLand = -1;
            buf.lastRunSwitched = false;
            buf.ghostHitPortal = false;
            buf.ghostDied = true;
            buf.goalTick = -1;
            buf.goalRing = nullptr;
            buf.baseTouchedDown = resumeEntry.touchedDown;
        }
        int base = baseKnown ? std::min(resumeEntry.base, horizon - 1) : runBase();
        bool baseOrb = baseKnown ? resumeEntry.needOrb
                                 : down && buf.orbUsedTick >= 0 && buf.orbUsedTick <= st(2) &&
                (buf.autoOrbTick < 0 || buf.autoOrbTick > buf.orbUsedTick);  // v4.25
        // v4.29: the orb you're in: has it worked out before, or is it one to go past?
        bool inOrb = false, inGood = false, inDecoy = false;
        if (down) {
            for (auto* p : { p1, dual ? p2 : nullptr }) {
                if (!p || !p->m_touchingRings) {
                    continue;
                }
                for (auto* ring : CCArrayExt<GameObject*>(p->m_touchingRings)) {
                    if (ring && !realUsedOrb(p == p1 ? buf.ghost1 : buf.ghost2, ring)) {
                        inOrb = true;
                        inGood = inGood || orbMemory.good(ring);
                        inDecoy = inDecoy || orbMemory.decoy(ring);
                    }
                }
            }
        }
        bool baseBadLanding = resuming ? resumeEntry.badLanding : base < horizon && buf.settleLand >= 0;
        bool baseCut = buf.simAborted;  // v4.13: out of time before its end (not a crash at that tick)
        bool baseDashCrash = buf.dashCrashSeen;
        int baseDashStart = buf.dashCrashStart;
        int baseHold = robotUsedHold;  // v2.82: the hold that made pressing now safe
        bool baseOrbFail = base < horizon && buf.aheadFails > 0;  // v4.5: pressing now gets to the next orb, but can't click it
        bool baseSwitched = buf.lastRunSwitched;
        buf.captureKiller = false;
        buf.trackMovers = false;
        // v2.83: through a mode portal the ghost never clicks again, so the new mode's first
        // obstacle killed it. If one more click saves it, this input is fine as it is.
        if (baseSwitched && base < horizon && !cubeStyleWave && !shipInput && end != SimEnd::StopSearch && buf.baseEscape < 0) {
            int at = nextClickAt(layer, p1, p2, dual, 0, down, horizon, releaseAfter, base);
            if (at >= 0) {
                buf.baseEscape = at;
                buf.baseCrash = base;
                base = horizon;
            }
        }
        // v4.17 dash orbs: the forecast holds a dash until it crashes (v2.16), but you end a dash by
        // letting go. Fiberglass's dash orb (ball, 4x): pressed in the orb, the forecast dashed on and hit
        // a spike 39-40t later, so the press was held 15-18t; held that long it died 4-5t after firing,
        // 5 times in a row, until you turned the buffer off and clicked it yourself. If letting go of the
        // dash at some point makes it, your press is fine as you made it and goes through untouched.
        if (down && baseDashCrash && baseDashStart >= 0 && base < horizon && !baseCut && !cubeStyleWave && !anyWave && !shipInput &&
            end != SimEnd::StopSearch && !buf.simAborted && clickMs() < HARD_MS * 0.5) {
            int length = std::min(horizon, base + st(40));
            int letGo = -1;
            int tries = 0;
            for (int at = baseDashStart + st(3); at <= base - st(2) && tries < 12; at += st(3), ++tries) {
                if (clickOverTime() || clickMs() > HARD_MS * 0.6) {
                    break;
                }
                buf.dashLetGo = at;
                SimEnd e;
                int r = simulateOrbs(layer, p1, p2, dual, 0, down, length, releaseAfter, length, &e);
                buf.dashLetGo = -1;
                if (buf.simAborted) {
                    break;
                }
                if (r >= length) {
                    letGo = at;
                    break;
                }
            }
            if (letGo >= 0) {
                say("dash: holding the dash crashes at t{}, letting go of it at t{} makes it: your press goes through as you made it",
                    base, letGo);
                base = horizon;
            }
        }

        // v2.30 diagnostics: a ghost that dies within a few ticks while you live means the
        // prediction doesn't match you there. Log what killed it and how both hitboxes compare.
        if (buf.killerSeen && (base <= st(3) || (buf.deathLog && base < horizon))) {
            // v4.13: measured from the player whose ghost died
            auto real = (buf.killerGhost2 && p2 ? p2 : p1)->getObjectRect();
            auto const& g = buf.ghostDeathRect;
            if (buf.killerType >= 0) {
                auto const& k = buf.killerRect;
                say("ghost killed at t{} by obj {} (type {}{}{}) at dx {:.1f} dy {:.1f} size {:.1f}x{:.1f}", buf.killerTick, buf.killerId,
                    buf.killerType, buf.killerNoTouch ? ", no-touch" : "", buf.killerDisabled ? ", disabled" : "",
                    k.getMidX() - real.getMidX(), k.getMidY() - real.getMidY(), k.size.width, k.size.height);
            }
            else {
                say("ghost killed at t{} by no object (crushed / out of bounds / slope)", buf.killerTick);
            }
            say("  hitbox ghost{} {:.1f}x{:.1f} vs you {:.1f}x{:.1f}, ghost moved dx {:.1f} dy {:.1f}{}{}",
                buf.killerGhost2 && p2 ? " (P2)" : "", g.size.width, g.size.height,
                real.size.width, real.size.height, g.getMidX() - real.getMidX(), g.getMidY() - real.getMidY(),
                buf.predictMovers ? " (moving objects predicted)" : "",
                buf.triggersAhead > 0 ? fmt::format(" ({} move triggers ahead predicted)", buf.triggersAhead) : std::string());
            // v2.54: which players exist and which one your clicks move
            auto desc = [](PlayerObject* p) {
                if (!p) {
                    return std::string("none");
                }
                char const* mode = p->m_isDart ? "wave" : p->m_isShip ? "ship" : p->m_isBird ? "ufo" : p->m_isBall ? "ball"
                    : p->m_isRobot ? "robot" : p->m_isSpider ? "spider" : p->m_isSwing ? "swing" : "cube";
                return fmt::format("{}{}{}", mode, p->m_controlsDisabled ? " controls-off" : "", p->isVisible() ? "" : " hidden");
            };
            say("  players: P1 {} | P2 {} | dual {} | predicted {}", desc(layer->m_player1), desc(layer->m_player2),
                layer->m_gameState.m_isDualMode, p1 == layer->m_player1 ? "P1" : "P2");
        }

        // v4.6: the forecast crashes on its very first tick (the ghost has barely moved) while
        // you're fine: that's the forecast being wrong about that object right now (usually a
        // moving one), and no timing could dodge a crash that early anyway. The object is left
        // out for the forecast's first 6 ticks and pressing now is judged again, so the rest of
        // the path still gets checked and saved instead of the click passing through unhelped.
        // v4.29: not when the click itself moved you into it (a spider's flip: excused 8 times on Dec 28 / 29, and
        // you died of it within 14 ticks all 8 times)
        auto jump = (buf.killerGhost2 && p2 ? p2 : p1)->getObjectRect().getMidY() - buf.ghostDeathRect.getMidY();
        if (buf.planNow && !anyWave && !shipInput && !dual && !resuming && base <= st(1) && std::abs(jump) < 12.f && buf.killerSeen && buf.killerObj &&
            buf.killerType >= 0 && end != SimEnd::StopSearch && !buf.simAborted && clickMs() < HARD_MS * 0.5) {
            auto* first = buf.killerObj;
            int firstId = buf.killerId;
            buf.graceObj = first;
            buf.graceUntil = st(3);  // v4.10: was 6
            buf.captureKiller = true;
            buf.killerSeen = false;
            buf.killerObj = nullptr;
            buf.aheadFails = 0;
            int again = runBase();
            buf.captureKiller = false;
            buf.trackMovers = false;
            // v4.10: only when the path clearly goes on past the ignored ticks. "1t -> 2t" and
            // "0t -> 6t" (crashing right as the window ended) were the object really in the way.
            if (again > buf.graceUntil + st(6) && !buf.simAborted) {
                say("forecast: obj {} hit the ghost on its first tick while you're fine: left out for {}t ({}t -> {}t)", firstId,
                    buf.graceUntil, base, again);
                base = again;
                baseHold = robotUsedHold;
                baseSwitched = buf.lastRunSwitched;
                baseOrbFail = base < horizon && buf.aheadFails > 0;
            }
            else {
                buf.graceObj = nullptr;
                if (!buf.simAborted) {
                    say("forecast: obj {} hit the ghost on its first tick; leaving it out for {}t only got to {}t, so the crash stands",
                        firstId, st(3), again);
                }
            }
        }

        buf.lastBase = base;  // v4.7 full log
        buf.lastBaseCut = baseCut && base < horizon;
        buf.lastHorizon = horizon;
        buf.lastNeedBy = (cubeStyleWave && base >= horizon && buf.baseEscape >= 0 && buf.baseCrash > 0) ? buf.baseCrash : -1;

        // v2.36: with CBF, where inside the tick the click landed (0 = on the tick)
        std::string tickTag = midTick > 0.f ? fmt::format(" @{:.2f}", midTick) : std::string();

        // v4.2 macro guide: the bot clicked a little after you. Its tick (or one next to it) is used
        // when the forecast says it makes it as well as this mode's saves have to.
        if (guideK > 0 && !buf.train) {
            bool fullNeed = (down && !anyFlyer && !anyRobot && !anySpider && !anyWave) || robotPress || robotRelease || ufoPress;
            int gTarget = (fullNeed || base >= horizon) ? horizon : std::min(horizon, base + st(12));
            for (int k : { guideK, guideK - 1, guideK + 1 }) {
                if (k < 1 || k > maxDelay || clickOverTime()) {
                    continue;
                }
                SimEnd ge;
                int ret = cubeStyleWave ? waveScore(layer, p1, p2, dual, k, down, horizon, gTarget, &ge)
                        : robotPress    ? robotScore(layer, p1, p2, dual, k, horizon, gTarget, &ge)
                        : spiderPress   ? spiderScore(layer, p1, p2, dual, k, horizon, releaseAfter, gTarget, &ge)
                        : ufoPress      ? ufoScore(layer, p1, p2, dual, k, horizon, releaseAfter, gTarget, &ge)
                                        : simulateOrbs(layer, p1, p2, dual, k, down, horizon, releaseAfter, gTarget, &ge);
                if (ge == SimEnd::StopSearch) {
                    break;
                }
                if (ret >= gTarget) {
                    if (robotPress) {
                        releaseAfter = robotUsedHold;
                    }
                    buf.coreDone = !buf.simAborted;
                    noteSave(layer, k);
                    say("MACRO {}{} +{}t ({:g}f)  bot +{}t{}", down ? "press" : "release", tickTag, k, k * TICK, guideK,
                        base >= horizon ? "" : fmt::format(", now dies in {}t", base));
                    decided(layer, p1, p2, dual, k, down, horizon, releaseAfter);
                    buf.shift = k;
                    queueInput(k - early, down);
                    return true;
                }
            }
            if (buf.explain) {
                say("macro guide: the bot's +{}t doesn't make it in the forecast, the buffer decides", guideK);
            }
        }

        if (base >= horizon) {
            // v2.43 more time at death spots. This input is only safe if your next input comes
            // in time, and level memory has seen you die here repeatedly: try small delays
            // that push the crash further away (or remove it), so you get more time to react.
            // Only at those spots, so normal play isn't delayed.
            bool reactMode = cubeStyleWave || shipInput || ufoPress || spiderPress;
            if (buf.moreTime && buf.learn && reactMode && buf.baseEscape >= 0 && spotAround(sliceOf(p1)).deaths >= 2) {
                int crash0 = buf.baseCrash;
                int bestK = 0;
                int bestCrash = crash0;
                int hold = (cubeStyleWave || shipInput) ? -1 : releaseAfter;
                // v2.67: wave / ship input that's already safe (if you keep reacting) is held back
                // at most 1 frame here. Up to 4f (16t) made fast zigzags at death spots feel late:
                // every later click in the rhythm gets shifted by the same amount.
                int moreMax = (cubeStyleWave || shipInput) ? std::min(maxDelay, st(4)) : maxDelay;
                for (int k = 1; k <= moreMax; ++k) {
                    SimEnd e;
                    if (clickOverTime()) {
                        break;
                    }
                    int ret = simulateOrbs(layer, p1, p2, dual, k, down, horizon, hold, horizon, &e);
                    if (e == SimEnd::StopSearch) {
                        break;
                    }
                    if (ret >= horizon) {
                        bestK = k;
                        bestCrash = -1;  // no crash at all
                        break;
                    }
                    int crashAt = k + ret;  // ticks from now
                    if (crashAt >= crash0 + st(8) && crashAt > bestCrash) {
                        bestK = k;
                        bestCrash = crashAt;
                    }
                }
                if (bestK > 0 && !buf.train) {
                    buf.coreDone = !buf.simAborted;
                    noteSave(layer, bestK);
                    say("MORE TIME {}{} +{}t: crash t{} -> {} (died here {}x)", down ? "press" : "release", tickTag, bestK, crash0,
                        bestCrash < 0 ? std::string("none") : fmt::format("t{}", bestCrash), spotAround(sliceOf(p1)).deaths);
                    decided(layer, p1, p2, dual, bestK, down, horizon, releaseAfter);
                    buf.shift = bestK;
                    queueInput(bestK - early, down);
                    return true;
                }
            }
            if (buf.explain) {
                if (buf.baseEscape >= 0) {
                    say("pass {}{}: safe only if you react by t{} (else crash at t{})", down ? "press" : "release", tickTag,
                        buf.baseEscape, buf.baseCrash);
                }
                else {
                    say("pass {}{}: safe now (survives the {}t look-ahead)", down ? "press" : "release", tickTag, horizon);
                }
            }
            // v4.28 wave: this turn is only safe if you turn again within baseCrash ticks. That's no use when you
            // clip a corner with it, or when you've always held longer here (turnWant). Shadow 53.9% on Dec 28: 17
            // deaths, every one "safe if your next input comes within 12-16t", while a press 2-4 ticks later or 1-6
            // ticks earlier lived 42t. So it waits for a timing that lasts; if none does, Late clicks looks earlier.
            // (v4.8 did this to every turn and broke tapping: v4.14. Not while you tap faster than it needs.)
            if (cubeStyleWave && buf.baseEscape >= 0 && buf.baseCrash > 0 && !twoPlayer && !distrusted &&
                !buf.train && !resuming && guideK <= 0 && !buf.simAborted) {
                int need = buf.baseCrash;
                auto w = turnWant(p1, down, need, horizon);
                int escape = buf.baseEscape;
                if (w.least > 0) {
                    int lasted = 0;
                    int pick = waveLonger(layer, p1, p2, dual, down, 1, std::min(maxDelay, st(6)), horizon, w, &lasted);
                    buf.baseEscape = escape;
                    buf.baseCrash = need;
                    if (pick > 0) {
                        buf.coreDone = true;
                        noteSave(layer, pick);
                        say("SAVED {}{} +{}t ({:g}f)  wave: it lasted {}t without your next turn, now {}t", down ? "press" : "release", tickTag,
                            pick, pick * TICK, need, lasted);
                        decided(layer, p1, p2, dual, pick, down, horizon, releaseAfter);
                        buf.shift = pick;
                        buf.lastNeedBy = lasted >= horizon ? -1 : lasted;
                        queueInput(pick - early, down);
                        return true;
                    }
                    if (buf.lateClicks && !dual && !p1->m_isDashing) {
                        lateAsk = { true, down, buf.inRealUpdate, tickCount, realInputs, need, horizon, 0, 0, true, w.least, w.want };
                    }
                }
            }
            // v4.5 (Plan ahead): this input is safe and takes you into your next orb. The orb is
            // clicked at three times inside it (a quarter, half, three quarters in); if waiting one
            // or two ticks makes more of those work (a jump into a green / red orb that only works
            // when you click it just right), the input waits.
            if (buf.planNow && buf.orbGoal && !anyWave && !shipInput && !spiderPress && !ufoPress && !twoPlayer && !dual &&
                !distrusted && !buf.train && !resuming && guideK <= 0 && buf.baseEscape < 0 && !buf.simAborted &&
                clickMs() < HARD_MS * 0.3) {
                int hold = robotPress ? (baseHold > 0 ? baseHold : robotUsual(st(20))) : releaseAfter;
                auto leadScore = [&](int k, int* made, int* planned) {
                    SimEnd e;
                    buf.orbClick = buf.assumeOrbs;
                    int r = simulate(layer, p1, p2, dual, k, down, horizon, hold, horizon, &e);
                    if (e == SimEnd::StopSearch || r < horizon || buf.goalTick < 0 || !buf.goalRing) {
                        return -1;
                    }
                    orbAhead(layer, p1, p2, dual, k, down, horizon, hold, horizon, r, true);
                    if (lastAhead.planned == 0 || lastAhead.tried < lastAhead.planned) {
                        return -1;  // out of time
                    }
                    *made = lastAhead.made;
                    *planned = lastAhead.planned;
                    return lastAhead.made;
                };
                int made0 = 0, planned0 = 0;
                int s0 = leadScore(0, &made0, &planned0);
                if (s0 >= 0 && made0 < planned0) {
                    int pick = 0, pickMade = made0;
                    for (int k = 1; k <= std::min(maxDelay, st(2)) && clickMs() < HARD_MS * 0.6; ++k) {
                        int made = 0, planned = 0;
                        if (leadScore(k, &made, &planned) >= 0 && made > pickMade) {
                            pick = k;
                            pickMade = made;
                        }
                    }
                    if (pick > 0 && !buf.simAborted) {
                        buf.coreDone = true;
                        noteSave(layer, pick);
                        say("SAVED {}{} +{}t ({:g}f)  next orb: {}/{} -> {}/{} click times make it", down ? "press" : "release", tickTag,
                            pick, pick * TICK, made0, planned0, pickMade, planned0);
                        if (robotPress) {
                            robotUsedHold = hold;
                        }
                        decided(layer, p1, p2, dual, pick, down, horizon, robotPress ? hold : releaseAfter);
                        buf.shift = pick;
                        queueInput(pick - early, down);
                        return true;
                    }
                }
            }
            // v4.6 (Plan ahead): pressing now is safe, but only just: it passes a spike or saw
            // within 3 units (a headhitter, a tight gap). A real click is a hair off the forecast,
            // so if waiting 1-3 ticks passes everything clearly wider, the input waits for that.
            if (buf.planNow && (down || robotRelease) && !anyWave && !shipInput && !spiderPress && !ufoPress && !twoPlayer && !dual &&
                !distrusted && !buf.train && !resuming && guideK <= 0 && buf.baseEscape < 0 && !buf.simAborted &&
                clickMs() < HARD_MS * 0.35) {
                int hold = robotPress ? (baseHold > 0 ? baseHold : robotUsual(st(20))) : releaseAfter;
                struct ClearReset {
                    ~ClearReset() { buf.trackClear = false; }
                } clearReset;
                auto clearAt = [&](int k, float* c) {
                    buf.trackClear = true;
                    SimEnd e;
                    int r = simulateOrbs(layer, p1, p2, dual, k, down, horizon, hold, horizon, &e);
                    buf.trackClear = false;
                    *c = std::min(buf.minClear, 60.f);
                    return e == SimEnd::StopSearch ? -1 : r;
                };
                float c0 = 60.f;
                if (clearAt(0, &c0) >= horizon && c0 < 3.f) {
                    int pick = 0;
                    float pickC = c0;
                    for (int k = 1; k <= std::min(maxDelay, st(3)) && clickMs() < HARD_MS * 0.6; ++k) {
                        float c = 0.f;
                        if (clearAt(k, &c) < horizon) {
                            break;  // the safe timings end here
                        }
                        if (c > pickC + 1.5f) {
                            pick = k;
                            pickC = c;
                        }
                    }
                    if (pick > 0 && !buf.simAborted) {
                        buf.coreDone = true;
                        noteSave(layer, pick);
                        say("SAVED {}{} +{}t ({:g}f)  safe but tight: passes hazards by {:.1f} -> {:.1f} units", down ? "press" : "release",
                            tickTag, pick, pick * TICK, c0, pickC);
                        if (robotPress) {
                            robotUsedHold = hold;
                        }
                        decided(layer, p1, p2, dual, pick, down, horizon, robotPress ? hold : releaseAfter);
                        buf.shift = pick;
                        queueInput(pick - early, down);
                        return true;
                    }
                }
            }
            // v4.26: it lands safely, but does it lead anywhere? (see routeDead) If it's certain it doesn't, and a
            // timing a little later does, the press waits for that one.
            if (routePress && buf.planAhead && !resuming && !distrusted && !buf.train && !baseCut && !buf.simAborted &&
                buf.safeWhyByDelay[0] == 1 && clickMs() < HARD_MS * 0.5 &&
                routeDead(layer, p1, p2, dual, 0, releaseAfter, buf.safeAtByDelay[0]) == 1) {
                int pick = 0;
                for (int k = 1; k <= std::min(maxDelay, st(8)) && clickMs() < HARD_MS * 0.8; ++k) {
                    SimEnd e;
                    int r = simulateOrbs(layer, p1, p2, dual, k, down, horizon, releaseAfter, horizon, &e);
                    if (r < horizon || buf.simAborted) {
                        break;
                    }
                    if (buf.runSafeWhy != 1 || routeDead(layer, p1, p2, dual, k, releaseAfter, buf.runSafeAt) == 0) {
                        pick = buf.simAborted ? 0 : k;
                        break;
                    }
                }
                if (pick > 0) {
                    buf.coreDone = true;
                    noteSave(layer, pick);
                    say("SAVED press{} +{}t ({:g}f)  lands either way, but as you did it no next click gets through", tickTag, pick, pick * TICK);
                    decided(layer, p1, p2, dual, pick, down, horizon, releaseAfter);
                    buf.shift = pick;
                    queueInput(pick - early, down);
                    if (pick - early >= 1 && pick < maxDelay) {
                        auto& q = buf.queue.back();
                        q.routeHorizon = horizon;
                        q.aimRelease = releaseAfter;
                        q.aimFrom = q.ticksLeft;
                        q.aimMax = maxDelay - early;
                        q.aimX = p1->getPositionX();
                    }
                    return true;
                }
                if (buf.simAborted) {
                    buf.simAborted = buf.clickExpired = false;  // your click is safe as it is: this was extra
                }
            }
            // v2.82: a robot press that's only safe with a hold unlike your usual one
            if (robotPress && baseHold > 0) {
                int usual = robotUsual(st(20));
                if (std::abs(baseHold - usual) >= st(3)) {
                    if (buf.explain) {
                        say("robot: safe with a {} hold ({}t, you usually hold {}t)", baseHold > usual ? "longer" : "shorter", baseHold,
                            usual);
                    }
                    releaseAfter = baseHold;  // the path view / drift check show the hold that works
                }
            }
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            buf.appliedInput = down;
            return false;
        }

        // v2.27: a cube / ball press that only crashes after a normal jump would have landed
        // (~90 ticks) dies to the next obstacle, not this click: no delay helps, so don't
        // spend the whole time budget searching (it was most of the per-click lag).
        bool groundPress = down && !anyFlyer && !anyRobot && !anySpider && !anyWave;
        // v2.63: only once the jump came back down. A long jump (Acheron's first: ~94 ticks in
        // the air, then onto a spike) crashes late too, and that crash *is* this click's.
        // v4.24: and not when it crashes right as it lands (into the side of the block it lands on, or the
        // spike behind it): that landing is this press's own. Slaughterhouse 19.6%, from one two-block pillar
        // over three spikes to the next: 1-3 ticks early hit the side of the second pillar at t115-118,
        // called "the next obstacle's", so no other timing was ever tried. A tick later lands on top.
        if (groundPress && buf.lateCrash > 0 && base >= st(buf.lateCrash) && buf.baseTouchedDown && !baseBadLanding && !resuming) {
            if (buf.explain) {
                say("pass press: crash only at {}t, after the jump would land (late crash rule)", base);
            }
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            buf.appliedInput = down;
            return false;
        }

        // v2.13 memory: saves at this spot kept ending in deaths, so the prediction can't be
        // trusted here. Leave the input alone.
        int slice = sliceOf(p1);
        if (distrusted) {
            // v4.16: the forecast here went wrong only after it had matched you for `verified` ticks. A
            // press that crashes inside that stretch crashes for real (that part of the forecast was
            // right), so it's still moved to a timing that gets through that stretch: the middle of the
            // first run of timings that do (margin on both sides, since beyond it the forecast isn't
            // trusted). Anything else here is left alone as before. Robot (hold height), wave and ship
            // aren't touched here.
            int verified = verifiedNear(slice);
            int window = verified - st(2);
            if (buf.planAhead && down && !anyWave && !shipInput && !robotPress && !anyRobot && !dual && !twoPlayer && !resuming &&
                guideK <= 0 && !buf.train && window >= st(8) && base < window && !baseCut && !buf.simAborted &&
                clickMs() < HARD_MS * 0.6) {
                int k0 = -1;
                int k1 = -1;
                for (int k = std::max(1, searchFrom); k <= maxDelay && !clickOverTime(); ++k) {
                    SimEnd e;
                    int r = spiderPress ? spiderScore(layer, p1, p2, dual, k, window, releaseAfter, window, &e)
                          : ufoPress    ? ufoScore(layer, p1, p2, dual, k, window, releaseAfter, window, &e)
                                        : simulateOrbs(layer, p1, p2, dual, k, down, window, releaseAfter, window, &e);
                    if (buf.simAborted) {
                        break;
                    }
                    if (r >= window) {
                        if (k0 < 0) {
                            k0 = k;
                        }
                        k1 = k;
                        if (k1 - k0 >= st(16)) {
                            break;
                        }
                    }
                    else if (k0 >= 0) {
                        break;  // the first run of working timings ended
                    }
                }
                if (k0 > 0 && !buf.simAborted) {
                    int pick = std::min((k0 + k1) / 2, k0 + st(8));
                    buf.coreDone = true;
                    buf.lastHorizon = window;
                    noteSave(layer, pick);
                    say("SAVED {}{} +{}t ({:g}f)  {}->{}t  [forecast here was right for {}t, so saved within that: timings +{}..+{} get "
                        "through, the middle]",
                        down ? "press" : "release", tickTag, pick, pick * TICK, base, window, verified, k0, k1);
                    decided(layer, p1, p2, dual, pick, down, window, releaseAfter);
                    buf.shift = pick;
                    queueInput(pick - early, down);
                    return true;
                }
            }
            if (tickCount - untrustNoted > st(120)) {
                untrustNoted = tickCount;
                say("plan: the forecast was wrong at this spot earlier, input left alone");
            }
            buf.leftAlone = true;  // v4.16 (death line)
            buf.leftAloneX = p1->getPositionX();
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            buf.appliedInput = down;
            return false;
        }
        if (memorySaysSkip(slice)) {
            say("memory: saves here failed before, input left alone");
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            pending.skipped = true;
            buf.appliedInput = down;
            return false;
        }

        int landed = 0;
        int saved = 0;
        bool fromMemory = false;
        crashFixed = false;
        pressCausedCrash = false;  // v4.18
        // v4.24: a wall at the landing is always hit at the same moment, however much too early the press
        // is, so there the same crash four times in a row doesn't mean no timing clears it
        if (groundPress && baseBadLanding) {
            sameTries = st(12);
        }
        // v4.25: every press that isn't wave or ship: how long do you live without it? That's how long it can
        // wait, and if it's longer than pressing now lives, you're early and a later press can be the right one
        // however soon this one crashes. In two Kyouki sessions 63 fatal presses were early (another attempt's
        // press a little later was fine): 34 ran out of time and weren't looked at any further because the
        // crash was less than 20 ticks off, 12 were called too late or the same crash at any timing.
        bool freePress = down && !anyWave && !shipInput;
        if (freePress && !baseCut && !buf.simAborted) {
            pressSearch = true;
            needOrb = baseOrb;
            needOrbGood = needOrb && inGood;    // v4.29
            needOrbDecoy = needOrb && inDecoy && !inGood;
            if (resuming && resumeEntry.idle > 0) {
                idleFor = resumeEntry.idle - 1;
            }
            else if (base <= maxDelay + st(2) && clickMs() < HARD_MS * 0.6) {
                idleFor = idleLives(layer, p1, p2, dual, std::min(maxDelay + st(3), horizon));
            }
            if (idleFor >= 0) {
                pressOwn = idleFor > base + st(2);
                maxDelay = std::min(maxDelay, std::max(idleFor - 1, 0));
            }
        }
        // v2.13 memory: the delay that worked here on earlier runs is tried first, so the
        // same gap gets the same save every time.
        // The same judgement this mode's search uses, for a single delay.
        // v4.29 ship: waiting may not turn your press into an orb click you didn't make. Kyouki 86-87%, a row of pink
        // orbs to fly past: "SAVED press +2..+4t" straight into one, dead every time. An orb that has worked out
        // before is fine; a new one only if it lives the whole look-ahead without needing another click right after.
        auto shipAt = [&](int k, int target, SimEnd* e) {
            int r = shipScore(layer, p1, p2, dual, k, down, horizon, target, e);
            if (down && r >= target && !inOrb && buf.orbUsedTick >= 0 && buf.orbUsedTick <= k + st(1) && buf.orbUsedRing &&
                !orbMemory.good(buf.orbUsedRing)) {
                if (orbMemory.decoy(buf.orbUsedRing)) {
                    return 0;
                }
                SimEnd plain;
                bool click = buf.orbClick;
                buf.orbClick = false;
                int alone = simulate(layer, p1, p2, dual, k, down, horizon, -1, horizon, &plain);
                buf.orbClick = click;
                return alone >= horizon ? r : 0;
            }
            return r;
        };
        auto scoreAt = [&](int k, int target, SimEnd* e) {
            return cubeStyleWave ? waveScore(layer, p1, p2, dual, k, down, horizon, target, e)
                 : robotPress    ? robotScore(layer, p1, p2, dual, k, horizon, target, e)
                 : spiderPress   ? spiderScore(layer, p1, p2, dual, k, horizon, releaseAfter, target, e)
                 : ufoPress      ? ufoScore(layer, p1, p2, dual, k, horizon, releaseAfter, target, e)
                 : shipInput     ? shipAt(k, target, e)
                                 : simulateOrbs(layer, p1, p2, dual, k, down, horizon, releaseAfter, target, e);
        };

        // v2.69: a cube / ball jump save has to land safely. A save that only lived 12 ticks
        // longer than pressing now still crashed later in the same jump (Acheron's first jump:
        // +32t..+40t "saves" that died ~130 ticks later, every time); those clicks now go
        // through untouched instead of being moved by up to 10 frames for nothing.
        // v2.75: robot jumps and UFO / swing flaps too (no more half saves there either)
        // v4.12: ship too (a ship save that only lived 12 ticks longer still crashed)
        // v4.26: spider too. "Lives 12 ticks longer" was all a spider save had to do: 212 of those on Dec 26, 32% dead
        // within 60 ticks, against 16% of the ones that made it all the way.
        int needed = (groundPress || robotPress || robotRelease || ufoPress || shipInput || spiderPress) ? horizon : std::min(horizon, base + st(12));
        int learned = memoryDelay(slice);
        if (learned >= searchFrom && learned <= maxDelay && !(anyWave && buf.waveV46)) {
            int target = needed;
            SimEnd e;
            int ret = scoreAt(learned, target, &e);
            if (ret >= target) {
                saved = learned;
                landed = ret;
                fromMemory = true;
            }
        }
        if (saved <= 0) {
            saved = cubeStyleWave ? searchWave(layer, p1, p2, dual, down, horizon, maxDelay, base, &landed)
                  : robotPress    ? searchTwoPass(horizon, maxDelay, base, &landed, [&](int k, int target, SimEnd* e) {
                        return robotScore(layer, p1, p2, dual, k, horizon, target, e);
                    }, true)
                  : robotRelease  ? searchSmallest(horizon, maxDelay, base, &landed, [&](int k, int target, SimEnd* e) {
                        return simulateOrbs(layer, p1, p2, dual, k, false, horizon, -1, target, e);
                    }, searchBudget(), false, true)
                  : spiderPress   ? searchTwoPass(horizon, maxDelay, base, &landed, [&](int k, int target, SimEnd* e) {
                        return spiderScore(layer, p1, p2, dual, k, horizon, releaseAfter, target, e);
                    }, true)
                  : shipInput     ? searchSmallest(horizon, maxDelay, base, &landed, [&](int k, int target, SimEnd* e) {
                        return shipAt(k, target, e);
                    }, searchBudget(), false, true)
                  : ufoPress      ? searchTwoPass(horizon, maxDelay, base, &landed, [&](int k, int target, SimEnd* e) {
                        return ufoScore(layer, p1, p2, dual, k, horizon, releaseAfter, target, e);
                    }, true)
                                  : searchDelay(layer, p1, p2, dual, down, anyWave, horizon, maxDelay, releaseAfter, base, &landed,
                                        groundPress);
        }
        // v4.29 ship: your press is in an orb that crashes you, and up to 4 ticks later you're still in it. Wait
        // until you've left it (16 ticks at most), if pressing there lives the whole look-ahead
        if (saved <= 0 && shipInput && down && inOrb && !inGood && !dual && !baseCut && !buf.simAborted && maxDelay > 0 &&
            clickMs() < HARD_MS * 0.6) {
            int lives = idleLives(layer, p1, p2, dual, st(18));
            int out = buf.lastOrbTick + 2;
            int last = std::min(st(16), lives - 2);
            for (int k = std::max(maxDelay + 1, out); lives > 0 && k <= std::min(last, out + st(4)) && !clickOverTime(); ++k) {
                SimEnd e;
                int r = shipScore(layer, p1, p2, dual, k, down, horizon, horizon, &e);
                if (buf.simAborted) {
                    break;
                }
                if (r >= horizon && (buf.orbUsedTick < 0 || buf.orbUsedTick > k + st(2))) {
                    saved = k;
                    landed = r;
                    maxDelay = std::max(maxDelay, k);
                    say("orb: it crashes you here ({}t), your press waits until you're past it", base);
                    break;
                }
            }
            buf.simAborted = false;
        }
        // v4.26: no spider timing makes it all the way: one that crashes clearly later (30 ticks, counted from now)
        // still gets past what kills you now
        if (saved <= 0 && spiderPress && budgetCutK == 0 && !searchAborted && dbgBestK > 0 && dbgBestK + dbgBestRet >= base + st(30)) {
            saved = dbgBestK;
            landed = needed = dbgBestRet;
        }
        // v4.21: no whole tick works, but between two of them the crash changes: the press waits there and
        // the next tick looks for the timing between them (refineSubTick), with time of its own
        if (saved <= 0 && groundPress && subK >= early && !dual && !twoPlayer && buf.planAhead && !buf.train && buf.queue.empty()) {
            say("no whole tick makes it: +{}t lives {}t, +{}t lives {}t, looking between them", subK, subLo, subK + 1, subHi);
            decided(layer, p1, p2, dual, subK, down, horizon, releaseAfter);
            buf.coreDone = true;
            buf.shift = subK;
            queueInput(subK - early, down);
            auto& q = buf.queue.back();
            q.subHorizon = horizon;
            q.subLo = subLo;
            q.subHi = subHi;
            q.aimRelease = releaseAfter;
            q.aimX = p1->getPositionX();
            return true;
        }
        // v2.85 no-hitch: the search ran out of time before trying every delay. Your click waits
        // one tick and the search goes on from there with fresh time (the delays it already
        // tried all crashed, so waiting a tick loses nothing), instead of giving up.
        int resumes = resuming ? resumeEntry.resumes : 0;
        // v4.13: only while later timings can still matter: a timing at or past the crash can't
        // (the ghost dies before the input fires), and a crash this close leaves nothing to search
        // v4.21: back on for cube / ball presses that crash 20+ ticks out (56 OUT OF TIME deaths on
        // Dec 24): as you did it crashes anyway, so a tick or two more to search costs nothing
        // v4.24: a timing cut off halfway counts as not tried (searchAborted)
        // v4.25: every press (not wave or ship) goes on for up to 4 ticks, as long as you live that long
        // without it. Pressing now crashes, so waiting loses nothing, and Late clicks can still count it from
        // before the wait if no later timing makes it.
        // v4.26: 4 ticks only when the crash is this press's own (you're early, it's close, or it's in the jump
        // itself), and only while the search gets anywhere: 355 presses went in up to 4 ticks late for nothing on
        // Dec 26, most of them robot and UFO presses that tried one timing a tick. One tick otherwise.
        bool ownCrash = pressOwn || base <= st(40) || (groundPress && (baseBadLanding || !buf.baseTouchedDown) && base <= st(120));
        bool stuck = resumes >= 1 && budgetCutK < 2;
        bool pressResume = freePress && !baseCut && !stuck && budgetCutK + st(2) < (idleFor >= 0 ? idleFor : base);
        if (saved <= 0 && (budgetCutK > 0 || searchAborted) && budgetCutK < maxDelay &&
            (pressResume ? resumes < (ownCrash && !dual ? 4 : 1)  // (v4.26.1: in a dual nothing puts it back)
                         : !freePress && buf.noHitch && budgetCutK > 0 && resumes < MAX_RESUMES && budgetCutK + st(2) < base &&
                     base >= st(6) && !(anyWave && buf.waveV46))) {
            QueuedInput next { std::max(0, 1 - early), down, true, budgetCutK, (resuming ? resumeEntry.elapsed : 0) + 1, resumes + 1 };
            next.badLanding = baseBadLanding;
            next.touchedDown = buf.baseTouchedDown;
            next.idle = idleFor;
            next.needOrb = needOrb;
            if (freePress && budgetCutK >= 1) {
                next.base = base - 1;  // v4.24: known from this tick
            }
            if (buf.explain) {
                say("search goes on next tick (tried up to +{}t of {}t)", budgetCutK + (resuming ? resumeEntry.elapsed : 0),
                    maxDelay + (resuming ? resumeEntry.elapsed : 0));
            }
            buf.coreDone = buf.coreDone || pressResume;  // v4.21
            buf.shift = 1;
            buf.queue.push_back(next);
            return true;
        }
        if (saved <= 0) {
            say("no save: {}{} dies in {}t (max {}t, best +{}t -> {}t of {}){}{}", down ? "press" : "release", tickTag, base, maxDelay,
                dbgBestK, dbgBestRet, horizon, !crashFixed ? "" : base < st(30) ? " - too late: waiting only makes it crash sooner" : " - same crash at any timing (next obstacle)",
                (baseOrbFail ? std::string(" | next orb: no click inside it made it") : std::string()) +
                    (idleFor >= 0 ? fmt::format(" | without it you live {}t", idleFor) : std::string()));
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            // v4.23 Late clicks: your click crashes and waiting doesn't help. It goes to the game as you made
            // it, and the next tick looks whether it would have made it a few ticks earlier (lateClickTick).
            // v4.24: a jump that crashes before it's back on the ground, or right as it lands, is this press's
            // own crash however far off it is (Slaughterhouse 20.48%: pressed a few ticks late, onto the second
            // spike 65t later, and the click was never looked at)
            bool ownJump = groundPress && (baseBadLanding || !buf.baseTouchedDown) && base <= st(120);
            // (a search that went on for a tick or two sends your click at the start of a tick, like a mid-tick one)
            // v4.26: also in a dual, and a click that waited for nothing is always put back to when you made it
            bool look = !baseCut && (ownJump || base <= st(crashFixed ? 30 : 55));
            int waited = resuming ? resumeEntry.elapsed : 0;
            if (buf.lateClicks && !dual && !twoPlayer && (!resuming || freePress) && !buf.train && !p1->m_isDashing && (look || waited >= 2)) {
                lateAsk = { true, down, buf.inRealUpdate || resuming, tickCount, realInputs, base, horizon, 0, waited, look };
            }
            buf.appliedInput = down;
            return false;
        }

        // v4.3: the save is decided; what follows (robustness, path view) is optional and may run
        // out of time without throwing the save away
        buf.coreDone = !buf.simAborted;
        bool planNote = false;
        // v4.28 wave: the same for a save: the first timing that works may still clip the corner
        if (cubeStyleWave && !twoPlayer && !fromMemory && buf.coreDone && !buf.train && guideK <= 0 && !resuming && !distrusted &&
            clickMs() < HARD_MS * 0.6) {
            int lasts = waveLasts(layer, p1, p2, dual, saved, down, horizon);
            auto w = lasts > 0 && lasts < horizon ? turnWant(p1, down, lasts, horizon) : TurnWant {};
            if (w.least > 0) {
                int lasted = 0;
                int pick = waveLonger(layer, p1, p2, dual, down, saved + 1, std::min(maxDelay, saved + st(6)), horizon, w, &lasted);
                if (pick > 0) {
                    say("wave: +{}t lasts {}t without your next turn, +{}t lasts {}t", saved, lasts, pick, lasted);
                    saved = pick;
                    planNote = true;
                }
            }
        }
        // v4.4 (Plan ahead): the first timing that makes it only just makes it (one tick sooner
        // crashes). If one or two ticks later passes the hazards clearly wider, that one is used,
        // so a real run a hair off still makes it.
        if (buf.planNow && !anyWave && !fromMemory && buf.coreDone && clickMs() < HARD_MS * 0.4) {
            struct ClearReset {
                ~ClearReset() { buf.trackClear = false; }
            } clearReset;
            buf.trackClear = true;
            int target = needed;
            SimEnd e0;
            int r0 = scoreAt(saved, target, &e0);
            float c0 = std::min(buf.minClear, 60.f);
            int pick = saved;
            float pickClear = c0;
            for (int k = saved + 1; k <= std::min(maxDelay, saved + st(2)) && r0 >= target && !clickOverTime(); ++k) {
                SimEnd e;
                int r = scoreAt(k, target, &e);
                if (e == SimEnd::StopSearch || r < target) {
                    break;
                }
                float c = std::min(buf.minClear, 60.f);
                if (c > pickClear + 1.5f) {
                    pick = k;
                    pickClear = c;
                    landed = r;
                }
            }
            buf.trackClear = false;
            if (pick != saved && !buf.simAborted) {
                saved = pick;
                planNote = true;
            }
        }
        // v2.28 robustness check. A save can work in the exact predicted conditions and still
        // fail for real, because a real run is always a hair off (a fraction of a tick, a bit
        // of float error). So the chosen delay must also survive with you starting slightly
        // ahead of and behind where you are (half a tick of movement each way). If it only
        // works at the exact spot, the next few delays are tried for one that survives all
        // three; if none does, the original save is kept, so this never makes things worse.
        bool robustNote = false;
        if ((buf.robustSaves || buf.planNow) && !(anyWave && buf.waveV46)) {
            int target = needed;
            // half a tick of x movement: normal speed (0.9) covers 311.58 units a second
            float shift = std::max(0.3f, 0.5f * (311.58f / 240.f) * (std::abs(p1->m_playerSpeed) / 0.9f));
            auto robust = [&](int k) {
                for (float off : { shift, -shift }) {
                    buf.ghostShiftX = off;
                    SimEnd e;
                    int ret = scoreAt(k, target, &e);
                    buf.ghostShiftX = 0.f;
                    if (ret < target) {
                        return false;
                    }
                }
                return true;
            };
            if (clickMs() < HARD_MS * 0.5 && !robust(saved)) {  // v4.3: only with time to spare
                for (int k = saved + 1; k <= std::min(maxDelay, saved + st(3)) && !clickOverTime(); ++k) {
                    SimEnd e;
                    int ret = scoreAt(k, target, &e);
                    if (ret >= target && robust(k)) {
                        saved = k;
                        landed = ret;
                        robustNote = true;
                        break;
                    }
                }
            }
        }

        if (buf.avoidMovers) {
            // One extra run of the chosen delay with the moving-object watch on. (Watching
            // in every search run made cube searches hit the time budget.)
            buf.trackMovers = true;
            simulateOrbs(layer, p1, p2, dual, saved, down, horizon, releaseAfter, horizon, &end);
            buf.trackMovers = false;
        }
        if (buf.avoidMovers && buf.sawMover) {
            say("skip +{}t save: moving objects ahead", saved);
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            buf.appliedInput = down;
            return false;
        }

        if (trainInstead(layer, saved, down, swingPress ? "swing" : "")) {
            decided(layer, p1, p2, dual, 0, down, horizon, releaseAfter);
            buf.appliedInput = down;
            return false;
        }
        if (robotPress) {
            releaseAfter = robotUsedHold;  // the path view / drift check show the hold that works
        }
        noteSave(layer, saved);
        say("SAVED {}{} +{}t ({:g}f)  {}->{}  [max {}]{}{}", down ? "press" : "release", tickTag, saved, saved * TICK, base, landed, maxDelay,
            resuming ? fmt::format("  (search went on {}t)", resumeEntry.elapsed) : std::string(),
            planNote ? std::string(robustNote ? "  (wider, robust)" : "  (wider)")
            : robustNote ? std::string("  (robust)")
            : fromMemory ? std::string("  (memory)")
            : cubeStyleWave && marginUsed ? std::string("  +margin")
            : robotPress ? fmt::format("  hold {}t", robotUsedHold) : std::string());
        decided(layer, p1, p2, dual, saved, down, horizon, releaseAfter);
        buf.shift = saved;
        queueInput(saved - early, down);
        // v4.18: checked on the next tick for where it sits among the timings that make it
        // v4.24: also when the search took more than one tick (those presses sat right on the edge)
        bool routeAim = routePress && !fromMemory && buf.planAhead && !buf.train && needed >= horizon;  // v4.26
        if (((groundPress && !dual && saved - early >= 2) || (routeAim && saved - early >= 1)) && !twoPlayer && !fromMemory && buf.planAhead &&
            saved < maxDelay && !buf.train) {
            auto& q = buf.queue.back();
            (routeAim ? q.routeHorizon : q.aimHorizon) = horizon;
            q.aimRelease = releaseAfter;
            q.aimFrom = q.ticksLeft;
            q.aimMax = maxDelay - early;
            q.aimX = p1->getPositionX();
        }
        return true;
    }

    void cycleStage(int dir = 1) {
        int next = (buf.stage + dir + STAGE_COUNT) % STAGE_COUNT;
        if (dir != 0 && STAGES[next].custom) {
            next = (next + dir + STAGE_COUNT) % STAGE_COUNT;  // the key steps through Off and the presets
        }
        // v3.7.2: a stage is a Maximum input delay value, so the choice sticks (before, the
        // settings read right after put the old stage back)
        {
            auto* mod = Mod::get();
            int64_t cur = cbfprofile::delayTicks();
            if (cur > 0) {
                mod->setSavedValue<int64_t>("last-delay", cur);
            }
            int64_t ticks = !STAGES[next].enabled ? 0
                : STAGES[next].custom ? (cur > 0 ? cur : std::clamp<int64_t>(mod->getSavedValue<int64_t>("last-delay", 16), 1, 48))
                : STAGES[next].ticksAll;
            if (mod->hasSetting("delay-ticks")) {
                mod->setSettingValue<int64_t>("delay-ticks", ticks);
            }
        }
        buf.stage = next;
        resetPending();
        // A delayed input that was waiting is dropped; the game gets what you're really
        // holding now (otherwise, with the buffer switched off, it never would).
        auto* layer = GameManager::get()->m_playLayer;
        buf.waveRescued = false;
        lateForget();  // v4.23
        if (layer && !buf.autoReleased && buf.appliedInput != buf.realInput) {
            sendButton(layer, buf.realInput);
        }
        applyStage();
        readSettings();
        saveProfile();
        Mod::get()->setSavedValue("stage", buf.stage);  // v2.58: one stage for every level, kept on restart
        say("Stage (6) -> {}", stageText());
        refreshAutoTag();
        refreshWatermark();
        refreshPanel();
    }

