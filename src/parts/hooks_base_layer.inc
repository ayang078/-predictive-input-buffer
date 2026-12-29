// part: hooks_base_layer.inc - Custom TPS and the GJBaseGameLayer hooks (button handling, collision step).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
// v2.57 custom TPS: above 240 the level is stepped in 1/tps pieces. update() runs once per
// step and getModifiedDelta() hands the step through unrounded, so each call is exactly one
// physics step. (Below 240 the game's own step count would need patching, so 240 is the floor.)
static bool tpsDriving = false;
static double tpsCarry = 0.0;

class $modify(BufBaseGameLayer, GJBaseGameLayer) {
    // test 72: macro inputs go in here, at the start of the step, the way bots press them
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (autoplay.active && !buf.simulating && static_cast<GJBaseGameLayer*>(autoplay.layer) == static_cast<GJBaseGameLayer*>(this)) {
            macroStep(autoplay.layer);
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (autoplay.macroXd && autoplay.active && !buf.simulating && static_cast<GJBaseGameLayer*>(autoplay.layer) == static_cast<GJBaseGameLayer*>(this)) {
            macroStepXd(autoplay.layer);
        }
    }

    void update(float dt) {
        // test 93: the setting is read twice a second, not every frame
        static int tpsSetting = 240;
        static int tpsAge = 1000;
        if (++tpsAge > 30) {
            tpsAge = 0;
            tpsSetting = static_cast<int>(cbfSetting<int64_t>("tps"));
        }
        if (static_cast<GJBaseGameLayer*>(GameManager::get()->m_playLayer) == this && !tpsDriving) {
            wallFrame(true);  // v4.22: real frame times for the log
        }
        // v4.26: the first frames after a restart, and what's drawn while a late click's move glides
        auto* playing = static_cast<GJBaseGameLayer*>(GameManager::get()->m_playLayer) == this && !tpsDriving && !autoplay.active
            ? GameManager::get()->m_playLayer : nullptr;
        if (playing) {
            dt = spawnFrame(dt, m_isPracticeMode);
        }
        struct AfterFrame {
            PlayLayer* layer;
            float dt;
            int before;
            ~AfterFrame() {
                if (!layer) {
                    return;
                }
                if (spawnClock.ticks < 0) {
                    spawnClock.ticks = tickCount - before;
                }
                if (static_cast<PlayLayer*>(GameManager::get()->m_playLayer) == layer) {
                    glideFrame(layer, dt);
                }
            }
        } afterFrame { playing, dt, tickCount };
        // v3.0 test 14: while autoplay plays, physics steps are exactly 1/240 s even at the normal
        // 240 TPS. The game's own steps are frame time / step count, so the same inputs moved
        // you a little differently each attempt (replays went differently, the ghost guessed wrong)
        bool fixedStep = autoplay.active && static_cast<GJBaseGameLayer*>(autoplay.layer) == static_cast<GJBaseGameLayer*>(this);
        int tps = (fixedStep && tpsOverride > 0) ? tpsOverride : tpsSetting;
        if ((tps <= 240 && !fixedStep) || tpsDriving || !typeinfo_cast<PlayLayer*>(this)) {
            GJBaseGameLayer::update(dt);
            return;
        }
        double step = 1.0 / std::max(tps, 240);
        if (fixedStep) {
            auto* pl = static_cast<PlayLayer*>(static_cast<GJBaseGameLayer*>(this));
            if (autoplay.needRestart) {
                autoplay.needRestart = false;
                tpsCarry = 0.0;
                pl->resetLevel();
                return;
            }
            if (autoplay.generating) {
                // v3.0 test 25: the hidden run, as many steps as fit in ~30 ms of this frame
                auto begin = std::chrono::steady_clock::now();
                tpsDriving = true;
                int steps = 0;
                while (autoplay.generating && steps < 20000 &&
                       std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() < 30.0) {
                    GJBaseGameLayer::update(static_cast<float>(step));
                    ++steps;
                    if (!autoplay.generating || !autoplay.active) {
                        break;
                    }
                    if (pl->m_player1 && pl->m_player1->m_isDead) {
                        updateGenText(pl);
                        ++autoplay.genAttempts;
                        tpsDriving = false;
                        pl->resetLevel();
                        tpsDriving = true;
                        if (autoplay.sameDeaths >= 40) {
                            endGenerating("stuck at one spot, plays what it has");
                        }
                    }
                }
                tpsDriving = false;
                tpsCarry = 0.0;
                if (autoplay.generating) {
                    updateGenText(pl);
                    FMODAudioEngine::sharedEngine()->pauseAllAudio();
                }
                if (autoplay.needRestart) {
                    autoplay.needRestart = false;
                    pl->resetLevel();
                }
                return;
            }
        }
        tpsCarry += dt;
        int steps = static_cast<int>(tpsCarry / step);
        int cap = std::max(1, std::max(tps, 240) / 15);  // after a lag spike, catch up at most 1/15 s
        if (steps > cap) {
            steps = cap;
            tpsCarry = 0.0;
        }
        else {
            tpsCarry -= steps * step;
        }
        tpsDriving = true;
        // alpha.27: an xdBot macro made at a lower FPS: several physics steps a game frame, as then
        // (alpha.28: off: the game didn't take several steps a frame, it only slowed down)
        int chunk = 1;
        if (chunk > 1) {
            static int heldSteps = 0;
            heldSteps += steps;
            while (heldSteps >= chunk) {
                GJBaseGameLayer::update(static_cast<float>(step * chunk));
                heldSteps -= chunk;
            }
        }
        else {
            for (int i = 0; i < steps; ++i) {
                GJBaseGameLayer::update(static_cast<float>(step));
            }
        }
        tpsDriving = false;
    }

    double getModifiedDelta(float dt) {
        if (!tpsDriving) {
            return GJBaseGameLayer::getModifiedDelta(dt);
        }
        m_extraDelta = 0.0;
        if (m_resumeTimer > 0) {
            --m_resumeTimer;
            return 0.0;
        }
        return dt;
    }

    static void onModify(auto& self) {
        (void)self.setHookPriority("GJBaseGameLayer::canBeActivatedByPlayer", HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::handleButton", HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::collisionCheckObjects", HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::playerTouchedRing", HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::flipGravity", HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::gameEventTriggered", HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::playerWillSwitchMode", HOOK_PRIORITY);
    }

    // During a simulation the ghost may use each object once; the real activation
    // state is snapshotted and restored afterwards so the real player is unaffected.
    bool canBeActivatedByPlayer(PlayerObject* player, EffectGameObject* object) {
        if (buf.simulating) {
            if (!buf.smart || !isGhost(player) || !object) {
                return false;
            }
            // v2.16: an orb can be checked on every tick you're inside it. Before, the first
            // check already "spent" it, so the ghost could only click an orb on the very
            // first tick it touched it. Now an orb is only spent once the ghost used it.
            if (typeinfo_cast<RingObject*>(object)) {
                if (buf.orbsUsed.contains(object) || realUsedOrb(player, object)) {
                    return false;  // v4.20: or you used it already
                }
                snapshotObject(object);
                return true;
            }
            if (buf.simUsed.contains(object) || ghostSpent(player, object)) {
                return false;
            }
            if (buf.recordUsed) {
                buf.recordUsed->push_back(object);
            }
            if (buf.recordTouch) {
                buf.recordTouch->push_back({ buf.simTick, object->m_objectID, static_cast<int>(object->m_positionX), static_cast<int>(object->m_positionY) });
            }
            snapshotObject(object);
            return true;
        }
        bool ok = GJBaseGameLayer::canBeActivatedByPlayer(player, object);
        if (ok && object && player && !object->m_isMultiActivate && (player == m_player1 || player == m_player2) &&
            !typeinfo_cast<RingObject*>(object)) {
            buf.realUsedAt[player == m_player2 ? 1 : 0].try_emplace(object, tickCount);  // v4.25
        }
        return ok;
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int objectCount, float dt) {
        if (!buf.simulating) {
            // v4.27: where everything around you is, for the next attempts' forecasts
            if (objects && buf.enabled && player && (player == m_player1 || player == m_player2) && !player->m_isDead &&
                !player->m_isGoingLeft && !m_isPlatformer && buf.owner && static_cast<GJBaseGameLayer*>(buf.owner) == this) {
                recordTracks(player, *objects, objectCount);
            }
            if (!killSpots.empty() && player && (player == m_player1 || player == m_player2) && !player->m_isDead) {
                leaveKillSpots(player);  // v4.29
            }
            GJBaseGameLayer::collisionCheckObjects(player, objects, objectCount, dt);
            return;
        }
        static std::vector<GameObject*> relevant;
        relevant.clear();
        // v4.24: the same lists, without the decoration in them, for the rest of this tick's forecasts
        if (!buf.offscreenFill && !buf.addingObjects) {
            if (auto* kept = nearCache.get(objects, objectCount)) {
                objects = kept;
                objectCount = static_cast<int>(kept->size());
            }
        }
        // v4.27: with the first list, all the moved objects near the hidden player (see collectMovedNear)
        static std::vector<GameObject*> merged;
        if (movedN > 0 && buf.inCheck && !buf.addingObjects && isGhost(player)) {
            merged.clear();
            if (!movedGiven) {
                movedGiven = true;
                std::fill(movedSeen, movedSeen + movedN, true);
                merged.assign(movedCand, movedCand + movedN);
                buf.movedAdded += movedN;
            }
            for (int i = 0; i < objectCount; ++i) {
                if (!movedMarks.has((*objects)[i])) {
                    merged.push_back((*objects)[i]);
                }
            }
            objects = &merged;
            objectCount = static_cast<int>(merged.size());
        }
        if (static_cast<int>(relevant.capacity()) < objectCount) {
            relevant.reserve(objectCount);
        }

        // Hot loop: runs for every nearby object, every ghost tick. One type lookup per
        // object, no bounds-checked at(), and the ghost rect is only fetched if needed.
        uint64_t keep = buf.smart ? (COLLIDING_TYPES | INTERACT_TYPES) : COLLIDING_TYPES;
        bool haveRect = false;
        CCRect ghostRect;
        auto& list = *objects;
        bool noteSeen = buf.offscreenFill;
        for (int i = 0; i < objectCount; ++i) {
            auto* object = list[i];
            if (!object) {
                continue;
            }
            if (noteSeen) {
                buf.seenThisCheck.insert(object);
            }
            auto type = static_cast<unsigned>(object->m_objectType);
            uint64_t bit = type < 64 ? (1ull << type) : 0;
            if (keep & bit) {
                if (object == buf.graceObj && buf.simTick < buf.graceUntil) {
                    continue;  // v4.6: a first-tick forecast error (see intercept)
                }
                // v2.31: a hazard you're touching right now while alive is one the game doesn't
                // let kill you (a spike made to follow the player, noclip...). Seen in GRIEF:
                // a spike always sitting exactly on the player killed every wave prediction on
                // its first tick.
                // Decided on the first ticks and kept by object, so a spike that follows you
                // stays ignored even when "predict moving objects" moves it along.
                if (!buf.simDisabled.empty() && buf.simDisabled.contains(object)) {
                    continue;
                }
                if (buf.haveRealRect && (bit & HAZARD_TYPES)) {
                    if (!buf.harmless.empty() && buf.harmless.contains(object)) {
                        continue;
                    }
                    if (buf.simTick <= 1) {
                        auto const& r = object->getObjectRect();
                        if (r.intersectsRect(buf.realRect1) || r.intersectsRect(buf.realRect2)) {
                            buf.harmless.insert(object);
                            continue;
                        }
                    }
                }
                if (buf.trackClear && (bit & HAZARD_TYPES) && isGhost(player) && !(buf.goalRing && buf.goalClickAt < 0)) {
                    // v4.4: how close this run passes the hazard (the gap between the boxes)
                    if (!haveRect) {
                        ghostRect = player->getObjectRect();
                        haveRect = true;
                    }
                    auto const& r = object->getObjectRect();
                    float dx = std::max({ 0.f, r.getMinX() - ghostRect.getMaxX(), ghostRect.getMinX() - r.getMaxX() });
                    float dy = std::max({ 0.f, r.getMinY() - ghostRect.getMaxY(), ghostRect.getMinY() - r.getMaxY() });
                    buf.minClear = std::min(buf.minClear, std::max(dx, dy));
                }
                relevant.push_back(object);
                if (buf.trackMovers && (buf.simTick & 3) == 0 && ((COLLIDING_TYPES | INTERACT_TYPES) & bit)) {
                    watchObject(object);  // v4.4: orbs and pads too (v4.8: every 4th step is plenty)
                }
                continue;
            }
            if (!buf.smart) {
                continue;
            }
            if (letterBlock(object)) {
                if (buf.simDisabled.empty() || !buf.simDisabled.contains(object)) {
                    relevant.push_back(object);  // v4.24
                }
                continue;
            }
            bool stop = (STOP_TYPES & bit) != 0;
            bool size = (SIZE_TYPES & bit) != 0;
            float speed = (stop || size) ? 0.f : speedPortalValue(object->m_objectID);
            if (!stop && !size && speed <= 0.f) {
                continue;
            }
            // v4.27: only portals that are switched on (the game's lists hold the others too), each once
            if (object->m_isDisabled || (!buf.simDisabled.empty() && buf.simDisabled.contains(object)) ||
                (object->m_isGroupDisabled && std::find(buf.simEnabled.begin(), buf.simEnabled.end(), object) == buf.simEnabled.end())) {
                continue;
            }
            auto& done = buf.portalsDone[player == buf.ghost2 ? 1 : 0];
            if (!done.empty() && done.contains(object)) {
                continue;
            }
            if (!haveRect) {
                ghostRect = player->getObjectRect();
                haveRect = true;
            }
            if (ghostRect.intersectsRect(object->getObjectRect()) && touchesExactly(player, object)) {
                // v4.27: one you've already been through. (Before: any whose upright box you were in at your
                // click, so a slanted portal you were just about to reach was left out altogether.)
                auto* effect = object->m_objectType == GameObjectType::TeleportOrb ? nullptr : typeinfo_cast<EffectGameObject*>(object);
                if (effect && isGhost(player) && ghostSpent(player, effect)) {
                    done.insert(object);
                    continue;
                }
                if (stop) {
                    // v2.78.1: a teleport, dual or solo portal you're still inside when you click was taken
                    // already. Only portals ahead stop a prediction; teleport orbs still do, since they need a click.
                    if (buf.haveStartRects && buf.simTick <= 1 && object->m_objectType != GameObjectType::TeleportOrb &&
                        ((buf.startP1 && touchesExactly(buf.startP1, object)) || (buf.startP2 && touchesExactly(buf.startP2, object)))) {
                        done.insert(object);
                        continue;
                    }
                    // v2.79: mode portals ahead are taken by the ghost (once per run)
                    // v2.84: teleport and solo portals too
                    if (buf.portalPredict && isGhost(player) &&
                        (ghostTakePortal(player, object) || ghostTeleport(player, object) || ghostSoloPortal(object) ||
                            ghostDualPortal(player, object))) {
                        done.insert(object);
                        haveRect = false;  // (it may be somewhere else, or another size)
                        continue;
                    }
                    buf.ghostHitPortal = true;
                }
                else if (size) {
                    bool mini = object->m_objectType == GameObjectType::MiniSizePortal;
                    done.insert(object);
                    if ((player->m_vehicleSize < 1.f) != mini) {
                        player->togglePlayerScale(mini, true);
                        haveRect = false;
                    }
                }
                else if (player->m_playerSpeed != speed) {
                    // v3.0 test 52: the game's own speed change (no effects), not just the speed
                    // number: with only the number, the ghost after a speed portal moved at a slightly
                    // wrong speed and the route fell behind you
                    player->updateTimeMod(speed, true);
                    player->m_playerSpeed = speed;
                }
            }
        }
        // v2.85: objects a predicted toggle switched on: the game leaves switched-off objects
        // out, so the ones near the ghost are added (switched on just for this check)
        static std::vector<GameObject*> woke;
        woke.clear();
        if (!buf.simEnabled.empty() && player) {
            auto pos = player->getPosition();
            for (auto* object : buf.simEnabled) {
                auto type = static_cast<unsigned>(object->m_objectType);
                uint64_t bit = type < 64 ? (1ull << type) : 0;
                if ((!(keep & bit) && !(buf.smart && letterBlock(object))) || buf.simDisabled.contains(object) || std::abs(object->m_positionX - pos.x) > 200.f ||
                    std::abs(object->m_positionY - pos.y) > 200.f) {
                    continue;
                }
                if (object->m_isGroupDisabled) {
                    object->m_isGroupDisabled = false;
                    woke.push_back(object);
                }
                relevant.push_back(object);
            }
        }
        GJBaseGameLayer::collisionCheckObjects(player, &relevant, static_cast<int>(relevant.size()), dt);
        for (auto* object : woke) {
            object->m_isGroupDisabled = true;
        }
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        // v3.7.5 killswitch: every click goes straight to the game
        if (buf.killed && !buf.simulating && !buf.injecting) {
            if (button == 1 && (isPlayer1 || (!m_gameState.m_isDualMode && m_level && !m_level->m_twoPlayerMode))) {
                wide::st.physical = down;
                buf.isPlayer1 = isPlayer1;
                buf.realInput = buf.appliedInput = down;
                if (auto* pl = GameManager::get()->m_playLayer; fullLog.open && pl && static_cast<GJBaseGameLayer*>(pl) == this) {
                    fullInput(pl, down, isPlayer1, false, 0, 0.0, false);  // v4.7
                }
            }
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }
        // v3.0: while autoplay plays, your own clicks don't reach the game (Take Over: they do,
        // and the bot steps back for a moment after each one)
        if (autoplay.active && !buf.simulating && !buf.injecting) {
            if (!autoplay.takeOver) {
                return;
            }
            autoplay.userUntil = tickCount + st(down ? 90 : 60);
            autoplay.userTouched = true;
            autoplay.plan.clear();
            autoplay.verifyAt = -1;
        }
        if (!buf.simulating && button == 1 && !buf.injecting) {
            auto* p1 = this->m_player1;
            if (down || (p1 && (p1->m_isDart || p1->m_isRobot))) {
                finishDrift("");
                trust.active = false;  // v4.3: your next input: the save's forecast is no longer what happens
            }
            recordRealInput(down, p1);
            ++realInputs;  // v4.14
            if (down) {
                ++realPresses;
            }
            if (auto* pl = GameManager::get()->m_playLayer; pl && static_cast<GJBaseGameLayer*>(pl) == this) {
                routePreviewInput(pl, down);  // v4.15 (only with Route preview on)
            }
        }
        if (!buf.simulating && button == 1 && !buf.injecting) {
            // v6 port (v3.6.x): Wide early-click matching and Straight-fly guard see the input first
            auto* layer = GameManager::get()->m_playLayer;
            int wideRoute = wide::input(static_cast<GJBaseGameLayer*>(layer) == this ? layer : nullptr, down, isPlayer1);
            if (wideRoute == 2) {
                return;
            }
            if (wideRoute == 1) {
                benchInput(down);
                GJBaseGameLayer::handleButton(down, button, isPlayer1);
                return;
            }
        }
        if (!buf.simulating && button == 1 && !buf.injecting) {
            // v2.21 performance log: what this click cost, measured around the whole decision.
            buf.simRuns = 0;
            buf.simTicks = 0;
            buf.settleRejumps = 0;
            buf.nearSeen = buf.nearKept = buf.nearHits = 0;  // v4.24
            ++nearCache.stamp;  // (the game may have moved things since this tick's own forecasts)
            buf.safeWhyByDelay.fill(-2);  // v4.11: unknown
            buf.movedAdded = 0;
            buf.movingMax = 0;
            buf.tObjects = buf.tCheck = buf.tStep = buf.tSetup = 0.0;
            buf.horizonCut = 0;
            buf.graceObj = nullptr;
            buf.lastBase = -2;
            buf.lastBaseCut = false;
            buf.lastNeedBy = -1;
            buf.searchCut = false;
            buf.killerSeen = false;
            logPending = {};  // v4.9: filled by this click's decision
            buf.leftAlone = false;  // v4.16
            lateAsk.active = false;  // v4.23: a new input of yours
            lateAfter = -1;
            ModWork work;
            auto start = std::chrono::steady_clock::now();
            // v4.12: the alternate (P2-side) key arms it too in a one-player level
            if ((isPlayer1 || !(m_level && m_level->m_twoPlayerMode)) && down && buf.autoNormalRuns) {
                buf.rescueArmed = true;
            }
            // v3.6.x: one 4 ms deadline for this input, checked at every simulated step
            bool wasIdle = buf.queue.empty();
            buf.simDeadline = start + std::chrono::microseconds(4000);
            buf.simDeadlineOn = true;
            buf.simAborted = false;
            buf.clickExpired = false;
            buf.coreDone = false;
            bool held = intercept(this, down, isPlayer1);
            bool expired = buf.clickExpired || std::chrono::steady_clock::now() > buf.simDeadline;
            buf.simDeadlineOn = false;
            buf.simAborted = false;
            if (held && expired && wasIdle && !buf.coreDone) {
                // v3.6.x final timeout veto: your input goes through instead of an unfinished save
                // (v4.3: a save that was finished in time is kept)
                resetPending();
                buf.realInput = buf.appliedInput = down;
                held = false;
                say("time limit: {} passed through", down ? "press" : "release");
            }
            sweepGhostLayer();
            {
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                if (buf.simTicks >= 40) {
                    double us = ms * 1000.0 / static_cast<double>(buf.simTicks);
                    buf.tickCostUs = buf.tickCostUs <= 0.0 ? us : buf.tickCostUs * 0.7 + us * 0.3;  // v4.8
                }
            }
            {
                // v4.4: a click that used up most of its time says what it cost (so slow spots show in the log)
                static int lastSlow = -1000;
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                if (!buf.perfLog && ms > 3.0 && buf.simRuns > 0 && tickCount - lastSlow > st(60)) {
                    lastSlow = tickCount;
                    say("slow click: {:.1f} ms, {} forecasts, {} ghost ticks ({:.1f} us/tick), {} movers, {} moved objects added | "
                        "objects {:.2f} ms, hit checks {:.2f} ms, physics {:.2f} ms, setup {:.2f} ms | lists: {} objects, {} that matter, "
                        "reused {}x{}", ms,
                        buf.simRuns, buf.simTicks, ms * 1000.0 / static_cast<double>(std::max(1L, buf.simTicks)), buf.movingMax,
                        buf.movedAdded, buf.tObjects / 1000.0, buf.tCheck / 1000.0, buf.tStep / 1000.0, buf.tSetup / 1000.0,
                        buf.nearSeen, buf.nearKept, buf.nearHits,
                        buf.horizonCut > 0 ? fmt::format(" | look-ahead cut to {}t", buf.horizonCut) : std::string());
                }
            }
            if (buf.perfLog && buf.simRuns > 0) {
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                say("perf: {:.2f} ms, {} runs, {} ghost ticks ({:.1f} us/tick)", ms, buf.simRuns, buf.simTicks,
                    ms * 1000.0 / static_cast<double>(std::max(1L, buf.simTicks)));
            }
            if (fullLog.open) {
                auto* pl = GameManager::get()->m_playLayer;
                if (pl && static_cast<GJBaseGameLayer*>(pl) == this) {
                    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                    fullInput(pl, down, isPlayer1, held, held ? buf.shift : 0, ms, true);
                }
            }
            if (held) {
                return;
            }
        }
        if (!buf.simulating && button == 1) {
            benchInput(down);  // v2.75: what the game really gets (your clicks and delayed ones)
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void playerTouchedRing(PlayerObject* player, RingObject* ring) {
        if (buf.simulating) {
            if (!buf.smart || !isGhost(player)) {
                return;
            }
            if (realUsedOrb(player, ring)) {
                // v4.20: an orb you already used isn't "your next orb" and isn't clicked for you
                snapshotObject(ring);  // whatever the game changes on it is put back after the forecast
                GJBaseGameLayer::playerTouchedRing(player, ring);
                return;
            }
            snapshotObject(ring);
            buf.touchedOrb = true;
            if (buf.firstOrbTick < 0) {
                buf.firstOrbTick = buf.simTick;
            }
            buf.lastOrbTick = buf.simTick;
            if (buf.orbUsedTick >= 0 && !buf.orbsUsed.contains(ring)) {
                buf.laterOrbTouched = true;
                if (buf.laterOrbTick < 0) {
                    buf.laterOrbTick = buf.simTick;
                }
            }
            if (buf.orbGoal && buf.goalTick < 0) {
                bool mine = std::find(buf.pressRings.begin(), buf.pressRings.end(), ring) != buf.pressRings.end();
                if (buf.simTick <= buf.goalAfter || ring == buf.branchRing) {
                    if (!mine) {
                        buf.pressRings.push_back(ring);
                    }
                }
                else if (!mine) {
                    buf.goalTick = buf.simTick;  // v4.4: a new orb: your next click
                    if (buf.goalClickAt < 0 && player == buf.ghost1) {
                        buf.goalRing = ring;  // v4.5: followed through without clicking it
                        buf.goalLastTouch = buf.simTick;
                    }
                }
            }
            else if (buf.goalRing == ring) {
                buf.goalLastTouch = buf.simTick;
            }
        }
        GJBaseGameLayer::playerTouchedRing(player, ring);
        if (!buf.simulating && ring && player && (player == m_player1 || player == m_player2) && !player->m_isDead) {
            orbMemory.touched(ring, tickCount);  // v4.29
        }

        // v2.2 calculation mode: assume you click every orb you touch, on time. Without
        // this the ghost (which only has the one click being tested) misses the next orb in a
        // chain, falls, and the mod thinks a perfectly good click is a death.
        if (buf.simulating && buf.plan && player == buf.ghost1) {
            bool seen = false;
            for (size_t i = 0; i < buf.orbTouches.size(); ++i) {
                if (buf.orbTouches[i].first == ring) {
                    seen = true;
                    if (i < buf.orbTouchLast.size()) {
                        buf.orbTouchLast[i] = buf.simTick;
                    }
                }
            }
            if (!seen) {
                buf.orbTouches.push_back({ ring, buf.simTick });
                buf.orbTouchLast.resize(buf.orbTouches.size() - 1);
                buf.orbTouchLast.push_back(buf.simTick);
            }
        }
        bool autoOrb = buf.orbClick || (buf.orbAfterFirst && buf.orbUsedTick >= 0 && !buf.orbsUsed.contains(ring));
        if (buf.simulating && autoOrb && orbMemory.decoy(ring)) {
            autoOrb = false;  // v4.29: one you go past
        }
        if (buf.simulating && ((buf.goalClickAt >= 0 && ring == buf.branchRing) || (buf.goalClickAt < 0 && ring == buf.goalRing))) {
            autoOrb = false;  // v4.5: that orb is clicked when the run says (or not at all)
        }
        if (buf.simulating && autoOrb) {
            bool first = player == buf.ghost1;
            bool& held = first ? buf.held1 : buf.held2;
            bool& autoClick = first ? buf.auto1 : buf.auto2;
            int& autoAt = first ? buf.autoAt1 : buf.autoAt2;
            if (buf.orbClickDelay > 0) {
                if (!held && autoAt == -1) {
                    autoAt = buf.simTick + buf.orbClickDelay;  // v2.26: click later inside the orb
                }
            }
            else if (!held && !autoClick) {
                player->pushButton(PlayerButton::Jump);
                autoClick = true;
                if (buf.autoOrbTick < 0) {
                    buf.autoOrbTick = buf.simTick;  // v4.20
                }
            }
        }
    }

    // Gravity portals / blue pads / blue orbs: flip only the ghost, no layer effects.
    void flipGravity(PlayerObject* player, bool flip, bool noEffects) {
        if (buf.simulating) {
            if (buf.smart && isGhost(player) && player->m_isUpsideDown != flip) {
                player->flipGravity(flip, true);
                // v4.29: in a dual the other one turns over with it, as in the game's own version of this. A pad,
                // orb or portal one of you took left the other the wrong way up in every forecast (Kyouki 56.1%
                // and 72.7%: wrong in all 21 checks).
                if (buf.simSecond && buf.ghost1 && buf.ghost2 && !m_gameState.m_unlinkDualGravity &&
                    !(m_levelSettings && m_levelSettings->m_twoPlayerMode) && sameMode(buf.ghost1, buf.ghost2)) {
                    auto* other = player == buf.ghost1 ? buf.ghost2 : buf.ghost1;
                    other->flipGravity(!flip, true);
                }
            }
            return;
        }
        GJBaseGameLayer::flipGravity(player, flip, noEffects);
    }

    // Never let ghost activity fire event triggers in the real level.
    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (buf.simulating) {
            return;
        }
        GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }

    // v2.74: nothing the hidden ghost touches during a prediction may change the real level.
    // Toggle orbs, orbs / pads / collectibles with groups, item and counter triggers could
    // otherwise toggle or spawn groups and change item counters for real (once per
    // prediction run, many times a click), which broke triggers in some levels.
    void toggleGroupTriggered(int group, bool activate, std::vector<int> const& remapKeys, int triggerID, int controlID) {
        if (buf.simulating) {
            // v2.75: a toggle orb that switches a group off: the ghost stops colliding with
            // that group for the rest of this prediction (the real objects aren't touched)
            // v2.85: and one that switches a group on, the ghost starts colliding with it
            if (auto* objects = this->getGroup(group)) {
                simToggle(objects, activate);
            }
            return;
        }
        GJBaseGameLayer::toggleGroupTriggered(group, activate, remapKeys, triggerID, controlID);
    }

    void spawnGroup(int group, bool ordered, double delay, std::vector<int> const& remapKeys, int triggerID, int controlID) {
        if (buf.simulating) {
            return;
        }
        // v2.85: a delayed spawn: what it sets off is predicted from when it will happen
        if (buf.predictTriggers && delay > 0.0 && !ordered && remapKeys.empty() && group > 0 && pendingSpawns.size() < 64) {
            float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
            pendingSpawns.push_back({ group, tickCount + static_cast<int>(std::lround(delay * 60.0 / tickLength)) });
        }
        GJBaseGameLayer::spawnGroup(group, ordered, delay, remapKeys, triggerID, controlID);
    }

    void toggleGroup(int id, bool activate) {
        if (buf.simulating) {
            return;
        }
        GJBaseGameLayer::toggleGroup(id, activate);
    }

    void pickupItem(EffectGameObject* object) {
        if (buf.simulating) {
            return;
        }
        GJBaseGameLayer::pickupItem(object);
    }

    void updateCounters(int itemId, int value) {
        if (buf.simulating) {
            return;
        }
        GJBaseGameLayer::updateCounters(itemId, value);
    }

    void activateItemEditTrigger(ItemTriggerGameObject* object) {
        if (buf.simulating) {
            return;
        }
        GJBaseGameLayer::activateItemEditTrigger(object);
    }

    void activateItemCompareTrigger(ItemTriggerGameObject* object, std::vector<int> const& remapKeys) {
        if (buf.simulating) {
            return;
        }
        GJBaseGameLayer::activateItemCompareTrigger(object, remapKeys);
    }

    // Safety net in case a mode portal slips through: end prediction, change nothing.
    void playerWillSwitchMode(PlayerObject* player, GameObject* object) {
        if (buf.simulating) {
            buf.ghostHitPortal = true;
            return;
        }
        GJBaseGameLayer::playerWillSwitchMode(player, object);
        // v3.0 test 50: the corridor the game really made, next to the ghost's guess (export)
        if (autoplay.active && object && buf.portalLogs < 12 && boundedMode(object->m_objectType)) {
            ++buf.portalLogs;
            float lo = 0.f, hi = 0.f;
            corridorFor(object->getPositionY(), corridorHeight(this, object->m_objectType), lo, hi);
            say("portal check: {} portal at y {:.0f}: game corridor {:.0f}-{:.0f} (free {}), ghost corridor {:.0f}-{:.0f}",
                static_cast<int>(object->m_objectType), object->getPositionY(), getMinPortalY(), getMaxPortalY(), portalIsFree(this, object), lo,
                hi);
        }
    }
};
