// part: ghost_sim.inc - Forecast core: object snapshots and restore, collision injection, simulate().
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    void snapshotObject(GameObject* object) {
        if (!object || buf.simUsed.contains(object)) {
            return;
        }
        buf.simUsed.insert(object);
        ObjSnapshot s { object, object->m_isActivated, nullptr, false, false, false };
        if (auto* effect = typeinfo_cast<EffectGameObject*>(object)) {
            s.effect = effect;
            s.activated = effect->m_activated;
            s.byP1 = effect->m_activatedByPlayer1;
            s.byP2 = effect->m_activatedByPlayer2;
            s.animated = effect->m_animationTriggered;
        }
        buf.snapshots.push_back(s);
    }

    // v2.88: anything a ghost added to the real level during a prediction (the dash start
    // effect of dash orbs, bursts...) is removed afterwards. Dash orbs still flashed before
    // you reached them: those effects go onto the level's layers, not the ghost's own.
    struct NodeMark {
        CCNode* node;
        unsigned count;
    };
    std::vector<NodeMark> levelMarks;

    void markLevelNodes(PlayLayer* layer) {
        levelMarks.clear();
        auto add = [](CCNode* n) {
            if (n) {
                levelMarks.push_back({ n, n->getChildrenCount() });
            }
        };
        add(layer);
        add(layer->m_objectLayer);
        if (layer->m_aboveShaderObjectLayer != layer->m_objectLayer) {
            add(layer->m_aboveShaderObjectLayer);
        }
        if (layer->m_objectLayer && layer->m_objectLayer->getChildren()) {
            for (auto* child : CCArrayExt<CCNode*>(layer->m_objectLayer->getChildren())) {
                add(child);
            }
        }
    }

    void sweepLevelNodes() {
        for (auto const& m : levelMarks) {
            auto* kids = m.node->getChildren();
            while (kids && kids->count() > m.count) {
                m.node->removeChild(static_cast<CCNode*>(kids->lastObject()), true);
            }
        }
        levelMarks.clear();
    }

    void restoreObjects() {
        sweepLevelNodes();
        for (auto const& s : buf.snapshots) {
            s.object->m_isActivated = s.isActivated;
            if (s.effect) {
                s.effect->m_activated = s.activated;
                s.effect->m_activatedByPlayer1 = s.byP1;
                s.effect->m_activatedByPlayer2 = s.byP2;
                s.effect->m_animationTriggered = s.animated;
            }
        }
        buf.snapshots.clear();
        buf.simUsed.clear();
        buf.orbsUsed.clear();
        buf.simDisabled.clear();
        buf.simEnabled.clear();
        buf.simOn.clear();
    }

    void advanceGhost(PlayerObject* ghost, float dt) {
        ghost->update(dt);
        ghost->updateRotation(dt);
    }

    // v3.0 test 27: the level index's objects near a hidden player that GD didn't give it this step
    void injectOffscreen(PlayLayer* layer, PlayerObject* ghost, float dt) {
        static std::vector<GameObject*> extra;
        extra.clear();
        auto pos = ghost->getPosition();
        int b = static_cast<int>(std::floor(pos.x / 64.f));
        for (int k = b - 3; k <= b + 3; ++k) {
            auto it = buf.objIndex.find(k);
            if (it == buf.objIndex.end()) {
                continue;
            }
            for (auto* o : it->second) {
                if (std::abs(o->m_positionX - pos.x) < 200.f && std::abs(o->m_positionY - pos.y) < 200.f && !buf.seenThisCheck.contains(o)) {
                    extra.push_back(o);
                }
            }
        }
        if (buf.gBounds) {
            // test 50: the corridor's floor and ceiling, under / over the ghost
            for (int i = 0; i < 2; ++i) {
                auto*& slab = buf.boundSlabs[i];
                if (!slab) {
                    slab = GameObject::createWithKey(1);
                    if (!slab) {
                        continue;
                    }
                    slab->retain();
                    slab->setScaleX(40.f);
                }
                float y = i == 0 ? buf.gBoundLo - 15.f : buf.gBoundHi + 15.f;
                slab->setPosition({ pos.x, y });
                slab->m_positionX = pos.x;
                slab->m_positionY = y;
                slab->setObjectRectDirty(true);
                slab->m_isOrientedBoxDirty = true;
                extra.push_back(slab);
            }
        }
        if (!extra.empty()) {
            buf.offscreenAdded += static_cast<long long>(extra.size());
            buf.addingObjects = true;  // v4.24
            layer->collisionCheckObjects(ghost, &extra, static_cast<int>(extra.size()), dt);
            buf.addingObjects = false;
        }
    }

    // v4.6: GD finds the objects to check by the area each one was filed under, and the forecast
    // moves objects without refiling them, so a spike that moves a long way (a big moving block)
    // was never checked where the forecast put it, and the ghost went through it. Moved objects
    // near the ghost that GD didn't hand over are checked too.
    // v4.27: handed over with the first list of the check. They used to go in from postCollision, but the game
    // only puts solids and hazards on a list there, and has gone through that list by then: so no moving block or
    // saw that wasn't filed near you at your click could ever touch the hidden player.
    constexpr int MOVED_MOST = 256;
    GameObject* movedCand[MOVED_MOST];
    bool movedSeen[MOVED_MOST];
    int movedN = 0;
    bool movedGiven = false;
    struct {
        std::array<GameObject*, 1024> key {};
        std::array<int, 1024> when {};
        int now = 0;

        size_t slot(GameObject* o) const {
            size_t i = (reinterpret_cast<uintptr_t>(o) >> 5) * 2654435761u % key.size();
            while (when[i] == now && key[i] != o) {
                i = (i + 1) % key.size();
            }
            return i;
        }
        bool has(GameObject* o) const {
            return when[slot(o)] == now;
        }
        void put(GameObject* o) {
            size_t i = slot(o);
            key[i] = o;
            when[i] = now;
        }
    } movedMarks;

    // v4.29: what a predicted trigger switched on is on for the whole check. It was only on while the game sorted
    // its list, and the game hits you with spikes, saws and blocks after that, from the list, leaving out whatever
    // is off: so since v2.85 not one hazard or block that switches on ahead of you could touch the hidden player.
    // Kyouki 17-20%, 22.8%, 51.8%, 89.6%, 90.9%: "it said you'd be fine", straight through the same saws.
    std::vector<GameObject*> wokeNow;

    void wakeNear(PlayerObject* ghost) {
        wokeNow.clear();
        if (!buf.simulating || buf.simEnabled.empty()) {
            return;
        }
        double gx = ghost->getPositionX(), gy = ghost->getPositionY();
        for (auto* o : buf.simEnabled) {
            if (o->m_isGroupDisabled && std::abs(o->m_positionX - gx) <= 200.0 && std::abs(o->m_positionY - gy) <= 200.0 &&
                !buf.simDisabled.contains(o)) {
                o->m_isGroupDisabled = false;
                wokeNow.push_back(o);
            }
        }
    }

    void sleepAgain() {
        for (auto* o : wokeNow) {
            o->m_isGroupDisabled = true;
        }
        wokeNow.clear();
    }

    void collectMovedNear(PlayerObject* ghost) {
        movedN = 0;
        movedGiven = false;
        ++movedMarks.now;
        if (!buf.simulating || (movers.empty() && scriptedObjects.empty() && tracked.empty() && wokeNow.empty())) {
            return;
        }
        double gx = ghost->getPositionX(), gy = ghost->getPositionY();
        auto add = [&](GameObject* o) {
            if (movedN >= MOVED_MOST || std::abs(o->m_positionX - gx) > 150.0 || std::abs(o->m_positionY - gy) > 150.0 ||
                o->m_isGroupDisabled) {
                return;
            }
            if (movedMarks.has(o)) {
                return;
            }
            movedMarks.put(o);
            movedCand[movedN] = o;
            movedSeen[movedN] = false;
            ++movedN;
        };
        for (auto* o : wokeNow) {
            if (hasType(COLLIDING_TYPES | INTERACT_TYPES, o) || letterBlock(o)) {
                add(o);  // (first: they matter most, and the game's own lists may leave them out)
            }
        }
        for (auto const& m : movers) {
            if (m.placed) {
                add(m.object);
            }
        }
        for (auto const& o : scriptedObjects) {
            if (o.placed) {
                add(o.object);
            }
        }
        for (auto const& t : tracked) {
            if (t.placed) {
                add(t.object);
            }
        }
    }

    void injectMoved(PlayLayer* layer, PlayerObject* ghost, float dt) {
        if (movedN == 0) {
            return;
        }
        static std::vector<GameObject*> extra;
        extra.clear();
        for (int j = 0; j < movedN; ++j) {
            if (!movedSeen[j]) {
                movedSeen[j] = true;
                extra.push_back(movedCand[j]);
            }
        }
        if (!extra.empty()) {
            buf.movedAdded += static_cast<long>(extra.size());
            buf.addingObjects = true;  // v4.24
            layer->collisionCheckObjects(ghost, &extra, static_cast<int>(extra.size()), dt);
            buf.addingObjects = false;
        }
    }

    void checkGhost(PlayLayer* layer, PlayerObject* ghost, float dt) {
        wakeNear(ghost);  // v4.29
        struct Sleep {
            ~Sleep() {
                sleepAgain();
            }
        } sleep;
        collectMovedNear(ghost);
        ghost->m_collisionLogTop->removeAllObjects();
        ghost->m_collisionLogBottom->removeAllObjects();
        ghost->m_collisionLogLeft->removeAllObjects();
        ghost->m_collisionLogRight->removeAllObjects();
        buf.seenThisCheck.clear();
        buf.inCheck = true;
        buf.postCollisionSeen = false;
        layer->checkCollisions(ghost, dt, false);
        buf.inCheck = false;
        if (!buf.postCollisionSeen && !buf.ghostDied) {
            injectMoved(layer, ghost, dt);  // v4.6: GD didn't call postCollision in this check
        }
        movedN = 0;
        // v4.29: where something really killed you, the forecast crashes too
        if (buf.simulating && !buf.ghostDied && !killSpots.empty()) {
            auto r = ghost->getObjectRect();
            for (auto const& k : killSpots) {
                if (k.hits(r.getMidX(), r.getMidY(), r.size.height / 2.f) && !buf.simDisabled.contains(killSpotObject(k))) {
                    layer->destroyPlayer(ghost, killSpotObject(k));  // (only noted: it's a hidden player)
                    ++killSpotHits;
                    break;
                }
            }
        }
        if (buf.simulating && buf.gBounds && !buf.ghostDied && ghost->m_isDart) {
            // test 53: the wave dies on the corridor's floor / ceiling (your "object 0" deaths)
            auto r = ghost->getObjectRect();
            if (basu::waveLeavesCorridor(r.getMinY(), r.getMaxY(), buf.gBoundLo, buf.gBoundHi)) {
                buf.manualWaveExitedBounds = buf.checkManualWaveBounds;
                buf.ghostDied = true;
            }
        }
        if (buf.offscreenFill && !buf.postCollisionSeen && !buf.objIndex.empty() && !buf.ghostDied) {
            // test 33: GD didn't call postCollision in this check: the far objects go in after it
            auto before = buf.offscreenAdded;
            injectOffscreen(layer, ghost, dt);
            buf.offscreenFallback += buf.offscreenAdded - before;
        }
        if (buf.simulating && !buf.ghostDied && !buf.autoDangers.empty()) {
            auto r = ghost->getObjectRect();
            for (auto const& d : buf.autoDangers) {
                if (r.intersectsRect(d)) {
                    buf.ghostDied = true;
                    break;
                }
            }
        }
    }

    bool isFlying(PlayerObject* player) {
        return player->m_isDart || player->m_isBird || player->m_isSwing || player->m_isShip;
    }

    // Orb auto-clicks last one ghost update, then let go (unless the test itself is holding).
    void releaseAutoClicks() {
        if (buf.auto1) {
            if (!buf.held1 && buf.ghost1) {
                buf.ghost1->releaseButton(PlayerButton::Jump);
            }
            buf.auto1 = false;
        }
        if (buf.auto2) {
            if (!buf.held2 && buf.ghost2) {
                buf.ghost2->releaseButton(PlayerButton::Jump);
            }
            buf.auto2 = false;
        }
    }

    enum class SimEnd { Ok, StopSearch };

    // v4.17: a forecast crashed while its ghost was still dashing (it never lets go of a dash)
    void noteDashCrash(bool dashing) {
        if (dashing && buf.ghostDashStart >= 0 && buf.dashLetGo < 0) {
            buf.dashCrashSeen = true;
            buf.dashCrashStart = buf.ghostDashStart;
        }
    }

    // v4.24: a big level gives every hit check hundreds of objects, nearly all of them decoration, and the
    // forecast read every one of them again on every step of every timing it tried. Which of them can
    // matter doesn't change while one tick's forecasts run (the forecast moves objects without refiling
    // them), so each of the game's lists is sorted out once per click or tick and the short list is used after that.
    // The first uses, and then one in 64, are checked against the game's list; a difference switches this
    // off for the session.
    struct NearCache {
        struct Entry {
            std::vector<GameObject*>* from = nullptr;
            GameObject** data = nullptr;
            int count = 0;
            int tick = -1;
            int stamp = -1;
            bool smart = false;
            std::vector<GameObject*> kept;
        };
        std::array<Entry, 256> entries;
        std::vector<GameObject*> check;
        int stamp = 0;  // goes up with every click of yours
        long uses = 0;
        bool off = false;

        static bool matters(GameObject* o, bool smart) {
            return hasType(COLLIDING_TYPES, o) ||
                (smart && (hasType(INTERACT_TYPES | STOP_TYPES | SIZE_TYPES, o) || letterBlock(o) || speedPortalValue(o->m_objectID) > 0.f));
        }

        static void fill(std::vector<GameObject*>& out, std::vector<GameObject*> const& list, int count, bool smart) {
            out.clear();
            for (int i = 0; i < count; ++i) {
                if (list[i] && matters(list[i], smart)) {
                    out.push_back(list[i]);
                }
            }
        }

        std::vector<GameObject*>* get(std::vector<GameObject*>* list, int count) {
            if (off || count < 24 || count > static_cast<int>(list->size())) {
                return nullptr;  // short lists are as quick as they are
            }
            auto& e = entries[(reinterpret_cast<uintptr_t>(list) >> 4) * 2654435761u % entries.size()];
            if (e.from != list || e.data != list->data() || e.count != count || e.tick != tickCount || e.stamp != stamp || e.smart != buf.smart) {
                e.from = list;
                e.data = list->data();
                e.count = count;
                e.tick = tickCount;
                e.stamp = stamp;
                e.smart = buf.smart;
                fill(e.kept, *list, count, buf.smart);
                buf.nearSeen += count;
                buf.nearKept += static_cast<long>(e.kept.size());
                return &e.kept;
            }
            ++uses;
            if (uses < 2000 || uses % 64 == 0) {
                fill(check, *list, count, buf.smart);
                if (check != e.kept) {
                    off = true;
                    say("forecast lists: one changed during a tick, reading them in full from now on");
                    return nullptr;
                }
            }
            ++buf.nearHits;
            return &e.kept;
        }
    } nearCache;

    // Returns ticks survived after the input (horizon = fully safe).
    // releaseAfter: ticks after the input at which the ghost does the opposite (-1 = never).
    // stopAt: stop as soon as this many ticks were survived (the caller already knows
    // that's good enough), instead of always running the full horizon.
    int simulateOnce(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter,
        int stopAt, SimEnd* end) {
        *end = SimEnd::Ok;
        buf.settleLand = -1;
        buf.manualWaveExitedBounds = false;
        if (!buf.ghost1) {
            *end = SimEnd::StopSearch;  // v3.6.x: a missing ghost is not a safe prediction
            return 0;
        }
        buf.leftGroundTick = -1;
        buf.simExtra = 0;
        buf.switchTick = -1;
        buf.turnTick = -1;
        buf.simulating = true;
        // v4.10 safety net: whatever way this function is left, everything it moved in the real
        // level goes back. Today its one early return comes before anything is touched, and the
        // 4 ms time limit ends the loop and falls through to the normal restore below; this guard
        // only acts if a future change adds another way out.
        struct RestoreGuard {
            bool armed = true;
            ~RestoreGuard() {
                if (!armed) return;
                restoreScripted();
                if (!movers.empty()) {
                    placeMovers(0);
                }
                restoreTracked();
                restoreObjects();
                buf.simulating = false;
            }
        } restoreGuard;
        markLevelNodes(layer);
        buf.ghostDied = false;
        buf.ghostHitPortal = false;
        buf.ghostSwitched = false;
        buf.ghostSolo = false;
        buf.firstOrbTick = -1;
        buf.lastOrbTick = -1;
        buf.laterOrbTick = -1;
        buf.minClear = 1e9f;
        buf.goalTick = -1;
        buf.goalAfter = std::max({ delay + st(2), buf.goalAfterMin, buf.goalClickAt >= 0 ? buf.goalClickAt + st(2) : 0 });
        buf.pressRings.clear();
        buf.goalRing = nullptr;
        buf.goalLastTouch = -1;
        buf.goalEnd = -1;
        int goalTapEnd = -1;
        buf.laterOrbTouched = false;
        buf.orbUsedTick = -1;
        buf.orbUsedRing = nullptr;
        buf.autoOrbTick = -1;     // v4.20
        buf.ghostDashStart = -1;  // v4.17
        bool dashingNow = false;

        bool second = dual && buf.ghost2 && p2;
        buf.simSecond = second;
        buf.haveRealRect = buf.ignoreTouching;
        buf.harmless.clear();
        buf.portalsDone[0].clear();
        buf.portalsDone[1].clear();
        // v2.78.1: always known, so mode portals you're still inside are skipped (see
        // collisionCheckObjects)
        buf.haveStartRects = true;
        PlayerObject* from1 = buf.simFrom ? buf.simFrom : p1;
        buf.realRect1 = from1->getObjectRect();
        buf.realRect2 = second ? p2->getObjectRect() : buf.realRect1;
        buf.startP1 = from1;
        buf.startP2 = second ? p2 : nullptr;
        copyState(buf.ghost1, from1);
        if (second) {
            copyState(buf.ghost2, p2);
        }
        buf.held1 = buf.held2 = buf.simFrom ? buf.simFromHeld : buf.appliedInput;
        int off = buf.simFrom ? buf.simOffset : 0;
        buf.gBounds = false;
        if (buf.offscreenFill) {
            if (buf.simFrom) {
                buf.gBounds = buf.simFromBounds;
                buf.gBoundLo = buf.simFromLo;
                buf.gBoundHi = buf.simFromHi;
            }
            else {
                realBounds(layer, p1, buf.gBounds, buf.gBoundLo, buf.gBoundHi);
            }
        }
        else if (buf.checkManualWaveBounds && !dual && !buf.simFrom && p1->m_isDart) {
            // Trust the classic corridor only while the last portal is a wave
            // portal and the real icon is within its bounds. Free-mode and
            // start positions without a known portal keep the old behavior.
            auto* portal = layer->m_gameState.m_lastActivatedPortal1;
            if (portal && portal->m_objectType == GameObjectType::WavePortal) {
                realBounds(layer, p1, buf.gBounds, buf.gBoundLo, buf.gBoundHi);
                if (buf.gBounds && basu::waveLeavesCorridor(buf.realRect1.getMinY(), buf.realRect1.getMaxY(),
                        buf.gBoundLo, buf.gBoundHi)) {
                    buf.gBounds = false;
                }
            }
        }
        buf.auto1 = buf.auto2 = false;
        buf.autoAt1 = buf.autoAt2 = -1;

        // v4.6 wave: before a delayed input fires, the ghost is in the opposite state
        // (holding before a delayed release, released before a delayed press).
        bool waveRun = p1->m_isDart || (second && p2->m_isDart);
        if (buf.waveV46 && waveRun && delay > 0 && !buf.skipPress) {
            pressGhost(buf.ghost1, !down);
            if (second) {
                pressGhost(buf.ghost2, !down);
            }
        }

        float dt = buf.tickLength;
        if (!(dt > 0.001f && dt < 2.0f)) {
            dt = TICK;
        }

        // (v1 forced a fake !down button event here for delay > 0, which made delayed
        //  runs start from a different jump-buffer state than the "press now" run.
        //  The ghost now simply mirrors the real player's button state, except in wave,
        //  which keeps the v4.6 behaviour above.)

        bool flying = isFlying(p1) || (dual && p2 && isFlying(p2));
        bool spiderRun = buf.spiderSmart && (p1->m_isSpider || (second && p2->m_isSpider));
        // v2.40: a UFO that lands on something has finished its flap, like a cube jump
        bool ufoRun = buf.ufoSmart && (p1->m_isBird || (second && p2->m_isBird));
        // v2.45 ball: a flip in a tight corridor can land after only a few ticks, and a ball
        // often lands right next to a spike on the new surface, so short flips count as
        // landings and the landing has to last longer before the flip is called safe.
        bool ballRun = buf.ballSmart && (p1->m_isBall || (second && p2->m_isBall));
        int total = delay + horizon;
        int survived = 0;
        int airTicks = 0;
        int groundTicks = 0;
        int tick = 0;
        bool died = false;
        bool safe = false;
        int safeWhy = 0;  // v4.9: see buf.runSafeWhy
        // v4.11: the landing rule called this run safe at landTick; it still has to live until settleUntil
        bool settleOn = !buf.plan && !buf.cpSink && !buf.yBand;
        int settleUntil = -1;
        int landTick = -1;
        int switchAt = -1;  // v4.12: the tick a mode portal changed the ghost's mode

        auto setupStart = std::chrono::steady_clock::now();
        prepareMovers();
        collectScripted(layer, off + total);
        linkScriptedMovers();
        if (buf.frozen) {
            // v4.23: replays the ticks just gone by: everything stays where it is now
            movers.clear();
            scriptedMoves.clear();
            scriptedObjects.clear();
            moversBuilt = -1;
        }
        collectTracked(layer, buf.ghost1->getPositionX(), total);  // v4.27
        buf.tSetup += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - setupStart).count();
        buf.movingMax = std::max(buf.movingMax, static_cast<long>(movers.size() + scriptedObjects.size()));
        if (off > 0 && buf.crossPos) {
            // test 27: starting further along the route: triggers between you and the start went
            // off when the route passed them
            double startX = buf.ghost1->getPositionX();
            auto const& rp = *buf.crossPos;
            for (auto& m : scriptedMoves) {
                if (m.armed || m.x > startX + 60.0) {
                    continue;
                }
                int at = -1;
                for (size_t k = 0; k < rp.size() && static_cast<int>(k) + buf.crossBase < off; ++k) {
                    bool reached = m.touch ? CCRect(m.rect.origin.x - 15.f, m.rect.origin.y - 15.f, m.rect.size.width + 30.f,
                                                 m.rect.size.height + 30.f)
                                                 .containsPoint(rp[k])
                                           : rp[k].x >= m.x;
                    if (reached) {
                        at = buf.crossBase + static_cast<int>(k);
                        break;
                    }
                }
                if (at < 0) {
                    continue;  // the route didn't get to it before this test starts: the test sets it off itself
                }
                m.armed = true;
                m.fireStep = std::max(0, at) + m.delay;
            }
        }
        float lastDx = buf.tickDx;  // v4.21: how far the last whole tick moved
        float prevY = buf.ghost1->getPositionY();
        bool everGround = buf.ghost1->m_isOnGround;
        for (; tick < total; ++tick) {
            // v6 port (v3.6.x): Wide checks stop at their deadline, at any simulated step
            if (buf.simDeadlineOn && (tick & 3) == 0 && std::chrono::steady_clock::now() > buf.simDeadline) {
                buf.simAborted = true;
                buf.clickExpired = true;
                break;
            }
            second = buf.simSecond;  // v2.84: after a solo portal only P1 goes on (v2.85: after a dual portal both)
            bool timeIt = (tick & 7) == 0;  // v4.8: every 8th step is timed (x8 in the totals)
            auto t0 = timeIt ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
            if (!movers.empty()) {
                placeMovers(off + tick + 1);  // where they'll be after this step
            }
            if (!scriptedMoves.empty()) {
                // v2.81: a move / rotate / toggle trigger the ghost has reached goes off
                fireScripted(buf.ghost1->getPositionX(), buf.ghost1->getObjectRect(), off + tick);
                placeScripted(off + tick + 1);
            }
            if (timeIt) {
                buf.tObjects += 8.0 * std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            }
            buf.simTick = tick;
            // v2.26: orb auto-clicks that wait a few ticks into the orb fire here, if the
            // ghost is still inside an orb by then.
            if (buf.autoAt1 >= 0 && tick >= buf.autoAt1) {
                if (!buf.held1 && buf.ghost1->m_touchingRings->count() > 0) {
                    buf.ghost1->pushButton(PlayerButton::Jump);
                    buf.auto1 = true;
                    if (buf.autoOrbTick < 0) {
                        buf.autoOrbTick = tick;  // v4.20
                    }
                }
                buf.autoAt1 = -2;
            }
            if (second && buf.autoAt2 >= 0 && tick >= buf.autoAt2) {
                if (!buf.held2 && buf.ghost2->m_touchingRings->count() > 0) {
                    buf.ghost2->pushButton(PlayerButton::Jump);
                    buf.auto2 = true;
                    if (buf.autoOrbTick < 0) {
                        buf.autoOrbTick = tick;  // v4.20
                    }
                }
                buf.autoAt2 = -2;
            }
            float subCut = 0.f;
            if (tick == delay && !buf.skipPress) {
                if (buf.pressFrac > 0.f && down && !second && buf.ghost1->m_isOnGround && (tick > 0 || buf.firstStep >= 1.f)) {
                    slideAlong(buf.ghost1, lastDx * buf.pressFrac);  // v4.21
                    subCut = buf.pressFrac;
                }
                pressGhost(buf.ghost1, down);
                if (second) {
                    pressGhost(buf.ghost2, down);
                }
            }
            if (buf.retapAt >= 0) {
                // v2.15: a second tap (let go, press, let go): "flip back" for the spider
                int t = tick - delay - buf.retapAt;
                if (t == 0 || t == 1 || t == 5) {
                    pressGhost(buf.ghost1, t == 1);
                    if (second) {
                        pressGhost(buf.ghost2, t == 1);
                    }
                }
            }
            // v4.17: this forecast ends the dash here, the way you can by letting go
            if (buf.dashLetGo >= 0 && down && tick == delay + buf.dashLetGo && buf.held1 &&
                (buf.ghost1->m_isDashing || (second && buf.ghost2->m_isDashing))) {
                pressGhost(buf.ghost1, false);
                if (second) {
                    pressGhost(buf.ghost2, false);
                }
                releaseAfter = -1;
            }
            // v2.16: a dash lasts as long as you hold, so the ghost doesn't let go mid-dash.
            if (down && releaseAfter >= 0 && tick == delay + releaseAfter && buf.ghost1->m_isDashing) {
                ++releaseAfter;
            }
            if (releaseAfter >= 0 && tick == delay + releaseAfter) {
                // let go of a press (or, for a wave release, press again: the turn back)
                pressGhost(buf.ghost1, !down);
                if (second) {
                    pressGhost(buf.ghost2, !down);
                }
            }
            if (buf.goalClickAt >= 0) {
                // v4.5: this run clicks the next orb here (let go first if still holding)
                if (tick == buf.goalClickAt) {
                    if (buf.held1) {
                        pressGhost(buf.ghost1, false);
                    }
                    pressGhost(buf.ghost1, true);
                    goalTapEnd = tick + std::max(1, buf.goalTap);
                }
                else if (tick == goalTapEnd && buf.held1) {
                    pressGhost(buf.ghost1, false);
                }
            }
            if (buf.plan) {
                for (int t : *buf.plan) {
                    if (t == tick) {
                        bool now = !buf.held1;
                        pressGhost(buf.ghost1, now);
                        if (second) {
                            pressGhost(buf.ghost2, now);
                        }
                    }
                }
            }

            // v2.18: with CBF the click lands partway through a tick, so the ghost's first
            // step is only the rest of that tick; after it, ghost and game are on the same
            // tick boundaries again.
            float stepDt = tick == 0 ? dt * buf.firstStep : dt;
            stepDt *= 1.f - subCut;  // v4.21
            float stepX = buf.ghost1->getPositionX();
            dashingNow = buf.ghost1->m_isDashing || (second && buf.ghost2->m_isDashing);  // v4.17
            if (dashingNow && buf.ghostDashStart < 0) {
                buf.ghostDashStart = tick;
            }
            auto t1 = timeIt ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
            double clock = clockStep(dt) * (stepDt / dt);  // v4.27
            buf.ghost1->m_totalTime += clock;
            advanceGhost(buf.ghost1, stepDt);
            if (second) {
                buf.ghost2->m_totalTime += clock;
                advanceGhost(buf.ghost2, stepDt);
            }
            if (!tracked.empty()) {
                auto t3 = timeIt ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
                placeTracked(buf.ghost1->getPositionX(), buf.ghost1->getPositionY());  // v4.27
                if (timeIt) {
                    buf.tObjects += 8.0 * std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t3).count();
                }
            }
            if (subCut <= 0.f && (tick > 0 || buf.firstStep >= 1.f)) {
                lastDx = buf.ghost1->getPositionX() - stepX;
            }
            releaseAutoClicks();
            if (buf.ghostDied) {
                died = true;
                noteDashCrash(dashingNow || buf.ghost1->m_isDashing || (second && buf.ghost2->m_isDashing));  // v4.17
                break;
            }

            // v2.36: after a mid-tick (CBF) click the game finishes the tick and then runs its
            // normal collision check with the full step, so the ghost does the same.
            // v4.29: every tick, before its collision check, the game drops the orbs you didn't touch in the last
            // one. Nothing did that for the hidden player: an orb it had touched once counted as touched for the
            // rest of the forecast, so a press tested after you had left an orb still used it. Every orb you're
            // meant to go past looked impossible to wait out (Kyouki 72.5%: all of +1..+16 "crash in 3t" on a dash
            // orb, 17 deaths, while a press at the right spot 3 ticks later made it in 8 attempts).
            buf.ghost1->resetTouchedRings(false);
            if (second) {
                buf.ghost2->resetTouchedRings(false);
            }
            auto t2 = timeIt ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
            checkGhost(layer, buf.ghost1, dt);
            if (!buf.ghostDied && second) {
                checkGhost(layer, buf.ghost2, dt);
            }
            if (timeIt) {
                auto t3 = std::chrono::steady_clock::now();
                buf.tStep += 8.0 * std::chrono::duration<double, std::micro>(t2 - t1).count();
                buf.tCheck += 8.0 * std::chrono::duration<double, std::micro>(t3 - t2).count();
            }
            if (buf.ghostDied) {
                died = true;
                noteDashCrash(dashingNow || buf.ghost1->m_isDashing || (second && buf.ghost2->m_isDashing));  // v4.17
                break;
            }
            if (buf.yBand && std::abs(buf.ghost1->getPositionY() - buf.yBandCenter) > buf.yBandHalf) {
                died = true;  // test 45: out of the route's band (not a real death)
                break;
            }
            if (buf.recordPath) {
                buf.recordPath->push_back(buf.ghost1->getPosition());
                if (buf.recordNotes) {
                    buf.recordNotes->push_back(playerNote(buf.ghost1));
                }
            }
            if (buf.cpSink && buf.cpEvery > 0 && (tick + 1) % buf.cpEvery == 0) {
                buf.cpSink(tick + 1, buf.ghost1, buf.held1);  // test 27: a route state to go on from
            }
            if (buf.ghostHitPortal) {
                safe = tick >= delay;
                safeWhy = 3;
                break;
            }
            if (buf.goalTick >= 0) {
                if (buf.goalClickAt >= 0 || !buf.goalRing) {
                    if (tick >= buf.goalTick + st(3)) {
                        safe = tick >= delay;  // v4.4: reached the next orb alive (and lived 3 ticks in it)
                        safeWhy = 2;
                        break;
                    }
                }
                else if (tick > buf.goalLastTouch + 1 || tick >= buf.goalTick + st(40)) {
                    buf.goalEnd = std::min(tick, buf.goalLastTouch);  // v4.5: out of the orb it didn't click
                    safe = tick >= delay;
                    safeWhy = 2;
                    break;
                }
            }
            if (buf.ghost1->m_isOnGround) {
                everGround = true;
            }
            else if (everGround && buf.leftGroundTick < 0) {
                buf.leftGroundTick = tick;  // v3.7.4: where a run walks off an edge (v3.7.6: after standing)
            }
            {
                float y = buf.ghost1->getPositionY();
                if (buf.turnDir && buf.turnTick < 0 && tick >= delay && (y - prevY) * static_cast<float>(buf.turnDir) > 0.01f) {
                    buf.turnTick = tick;  // v3.7.6 Straight-fly: the ship has turned the way the new input pushes
                }
                prevY = y;
            }

            if (tick < delay) {
                continue;
            }
            ++survived;
            if (survived >= stopAt + buf.simExtra) {
                // v3.7.6 (Wide checks): a forecast doesn't end in the middle of a fall. It goes on
                // until the ghost lands or crashes (up to 90 more ticks): a jump that falls short
                // between elevated columns used to look survived because the crash came later.
                auto* g = buf.ghost1;
                if (buf.extendFalls && buf.simExtra < st(90) && !g->m_isOnGround && !buf.ghostSwitched && !g->m_isShip &&
                    !g->m_isBird && !g->m_isDart && !g->m_isSwing && (!second || !buf.ghost2->m_isOnGround)) {
                    ++buf.simExtra;
                    ++total;
                }
                else {
                    break;
                }
            }
            // v4.12: through a mode portal the ghost never steers the new mode, so every run that took
            // the portal crashed somewhere after it and none counted (Fiberglass 22%: cube jumps into
            // the ship portal, "+6t -> 99t of 120", no save, death). Living PORTAL_SETTLE ticks in the
            // new mode with no input counts as made it, like a landing: what follows is your next input.
            if (buf.ghostSwitched && switchAt < 0) {
                switchAt = tick;
            }
            if (settleOn && switchAt >= 0 && tick >= delay && tick >= switchAt + st(PORTAL_SETTLE)) {
                safe = true;
                safeWhy = 3;
                break;
            }
            // v4.11: landed; safe once the next few ticks are survived too (a landing 2 ticks before a
            // wall or a crush used to count: Shadow defeated circ 61.99%, saved 12 times, died every time)
            if (settleUntil >= 0) {
                if (tick >= settleUntil) {
                    safe = true;
                    safeWhy = 1;
                    break;
                }
                continue;
            }
            // v2.79: after a portal changed the ghost's mode, only surviving the look-ahead counts
            // (the cube's "landed = safe" rule doesn't fit the new mode)
            if ((flying && !ufoRun) || buf.ghostSwitched || buf.fullHorizon) {
                continue;
            }

            bool grounded = buf.ghost1->m_isOnGround && (!second || buf.ghost2->m_isOnGround);
            if (grounded && airTicks > 0 && buf.captureKiller) {
                buf.baseTouchedDown = true;
            }
            if (!grounded) {
                ++airTicks;
                groundTicks = 0;
                continue;
            }
            // v2.15 spider: a flip is a teleport with no air time, so the cube's "was in the
            // air, then landed" never happened and every spider run went the full 130 ticks
            // into obstacles that need your next click. Now: standing on a surface for
            // SPIDER_LAND ticks after the input = the flip is done and safe.
            if (spiderRun) {
                if (++groundTicks >= st(SPIDER_LAND)) {
                    safe = true;
                    safeWhy = 1;
                    break;
                }
                continue;
            }
            // Only a local Wide cube forecast may finish a short headhitter
            // hop. This is a grounded collision result, not a ceiling contact:
            // death/portal/mode checks above and the hazard goal below remain.
            bool singleCube = !second && !isFlying(buf.ghost1) && !buf.ghost1->m_isBall &&
                              !buf.ghost1->m_isRobot && !buf.ghost1->m_isSpider;
            if (!landingAirReady(airTicks, buf.landingGoal, singleCube, st(ballRun ? 2 : 6), st(2))) {
                continue;
            }
            if (landingDone(groundTicks, tick, buf.landingGoal, st(ballRun ? 8 : 2))) {
                if (settleOn) {
                    landTick = tick - groundTicks;  // its first tick on the ground
                    settleUntil = tick + st(LANDING_SETTLE);
                    continue;
                }
                safe = true;
                safeWhy = 1;
                break;
            }
            ++groundTicks;
        }

        if (died && buf.goalTick >= 0 && buf.goalRing && buf.goalClickAt < 0 && tick > buf.goalTick && tick >= delay) {
            // v4.5: it crashed inside / right after the next orb, which it didn't click: it made it there
            died = false;
            buf.ghostDied = false;
            safe = true;
            safeWhy = 2;
            buf.goalEnd = std::max(buf.goalTick, std::min(tick - 1, buf.goalLastTouch));
        }
        if (died && settleUntil >= 0) {
            buf.settleLand = landTick;  // v4.11: crashed right after its landing
        }
        if (buf.goalClickAt < 0) {
            // v4.9 (full log): why this run counted as safe, and when
            // v4.13: -3 = it stopped before its look-ahead was over (a search's shorter target, or out
            // of time), so it says nothing past that tick ("crash in 0t | fine whole look-ahead (t0)")
            buf.runSafeWhy = safe ? (safeWhy == 2 && buf.goalTick >= 0 ? 2 : safeWhy)
                : died ? -1
                : (survived >= horizon && !buf.simAborted) ? 0 : -3;
            buf.runSafeAt = safeWhy == 2 && buf.goalTick >= 0 ? buf.goalTick : tick;
            if (delay >= 0 && delay < static_cast<int>(buf.safeAtByDelay.size()) && buf.ghostShiftX == 0.f && buf.retapAt < 0 &&
                !buf.recordPath) {
                buf.safeAtByDelay[delay] = buf.runSafeAt;
                buf.safeWhyByDelay[delay] = buf.runSafeWhy;
            }
        }
        restoreScripted();
        if (!movers.empty()) {
            placeMovers(0);  // back exactly where they were (v4.8: kept for this tick's other forecasts)
        }
        restoreTracked();
        ++buf.simRuns;
        buf.simTicks += tick + 1;

        // Died or hit an unsimulated portal before the delayed input even fired:
        // longer delays can't do better, stop searching.
        if ((died || buf.ghostHitPortal) && tick < delay) {
            *end = SimEnd::StopSearch;
        }
        if (buf.simAborted) {
            *end = SimEnd::StopSearch;  // v3.6.x: out of time counts as a failed trial and ends the search
        }
        restoreObjects();
        buf.ghost1->stopAllActions();
        if (buf.ghost2) {
            buf.ghost2->stopAllActions();
        }
        // v2.78.3: a ghost that used an orb or dashed started its particles (orb burst, dash
        // fire) right where the orb is, before you got there
        if (buf.firstOrbTick >= 0) {
            buf.ghost1->stopParticles();
            if (buf.ghost2) {
                buf.ghost2->stopParticles();
            }
        }
        buf.lastRunSwitched = buf.ghostSwitched;
        buf.simulating = false;
        restoreGuard.armed = false;  // restored above
        return safe ? horizon : survived;
    }

    // v4.11: one forecast. When the landing rule's run crashes within LANDING_SETTLE ticks of its
    // landing, it's tried once more jumping again right at the landing (holding into a landing
    // jumps again): back-to-back jumps and one-tick platforms still count, a landing right in front
    // of a wall or a crush doesn't. If that doesn't make it either, the plain run is what it reports.
    int simulate(PlayLayer* layer, PlayerObject* p1, PlayerObject* p2, bool dual, int delay, bool down, int horizon, int releaseAfter,
        int stopAt, SimEnd* end) {
        size_t mark = buf.recordPath ? buf.recordPath->size() : 0;
        size_t markNotes = buf.recordNotes ? buf.recordNotes->size() : 0;
        int ret = simulateOnce(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, end);
        int land = buf.settleLand;
        if (land < 0 || buf.simAborted || buf.retapAt >= 0 || buf.goalClickAt >= 0 || buf.plan || buf.cpSink || land - delay - 1 < 0) {
            return ret;
        }
        auto rewind = [&] {
            if (buf.recordPath && buf.recordPath->size() > mark) {
                buf.recordPath->resize(mark);
            }
            if (buf.recordNotes && buf.recordNotes->size() > markNotes) {
                buf.recordNotes->resize(markNotes);
            }
        };
        rewind();
        // v4.24: what the callers read about the plain run. It was simply run again to get this back when the
        // re-jump didn't make it either, so every timing with a bad landing cost three forecasts: at
        // Slaughterhouse 19.6% pressing as you did used up the whole click by itself.
        auto facts = [] {
            return std::tie(buf.ghostDied, buf.ghostHitPortal, buf.ghostSwitched, buf.ghostSolo, buf.firstOrbTick, buf.lastOrbTick,
                buf.laterOrbTick, buf.minClear, buf.goalTick, buf.goalAfter, buf.pressRings, buf.goalRing, buf.goalLastTouch, buf.goalEnd,
                buf.laterOrbTouched, buf.touchedOrb, buf.orbUsedTick, buf.autoOrbTick, buf.ghostDashStart, buf.dashCrashSeen,
                buf.dashCrashStart, buf.leftGroundTick, buf.simExtra, buf.switchTick, buf.turnTick, buf.settleLand,
                buf.manualWaveExitedBounds, buf.lastRunSwitched, buf.runSafeWhy, buf.runSafeAt);
        };
        std::decay_t<decltype(std::apply([](auto&... v) { return std::make_tuple(v...); }, facts()))> plain = facts();
        bool capture = buf.captureKiller;
        buf.captureKiller = false;  // what it crashed into is the plain run's
        buf.retapAt = land - delay - 1;  // the retap presses one tick after this: on the landing tick
        SimEnd again;
        int rejump = simulateOnce(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, &again);
        buf.retapAt = -1;
        buf.captureKiller = capture;
        if (!buf.ghostDied && !buf.simAborted) {
            ++buf.settleRejumps;
            *end = again;
            return rejump;
        }
        rewind();
        if (!buf.recordPath && !buf.recordNotes && !buf.extendFalls) {
            facts() = plain;
            return ret;
        }
        return simulateOnce(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, end);
    }

    // v2.4: simulate() with the orb setting; if that run touched an orb and didn't make
    // it, also try the other choice (click it / skip it) and keep whichever lives longer,
    // like a player who only clicks the orb when they need it.
    // v2.57: hard time cap for one click's whole decision. The search loops have their own
    // budget, but orb clicks also ran unbudgeted work (orb alignment, the both-ways and late
    // orb clicks in every run, robust and more-time checks) and could take several frames.
    std::chrono::steady_clock::time_point clickStart;
    bool clickTimed = false;

