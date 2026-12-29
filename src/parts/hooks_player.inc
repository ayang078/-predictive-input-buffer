// part: hooks_player.inc - Hooks: PlayerObject (the per-tick entry point, collisions).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
class $modify(BufPlayerObject, PlayerObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("PlayerObject::playSpiderDashEffect", HOOK_PRIORITY);
        // v2.18: run before Click Between Frames, so this sees each physics tick once, with
        // its full dt, and CBF's mid-tick clicks arrive while inRealUpdate is set.
        (void)self.setHookPriority("PlayerObject::update", HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::incrementJumps", HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::ringJump", HOOK_PRIORITY);
    }

    // v3.0 test 27: a hidden player past the screen: GD has no objects for it out there, so the
    // level index adds the ones near it, inside GD's collision step (before it settles landing),
    // leaving out the ones GD did give it this step
    void postCollision(float dt, bool betweenSteps) {
        if (buf.simulating && buf.inCheck && isGhost(this)) {
            buf.postCollisionSeen = true;
            if (auto* layer = GameManager::get()->m_playLayer) {
                injectMoved(layer, this, dt);  // v4.6
            }
            if (buf.offscreenFill && !buf.objIndex.empty()) {
                if (auto* layer = GameManager::get()->m_playLayer) {
                    injectOffscreen(layer, this, dt);
                }
            }
        }
        PlayerObject::postCollision(dt, betweenSteps);
    }

    // Runs 240x/sec per player. Ghost steps (during a simulation) skip straight to
    // the original; F6 is no longer polled here (see BufKeyboard below).
    void update(float dt) {
        if (buf.simulating) {
            PlayerObject::update(dt);
            return;
        }
        auto* layer = GameManager::get()->m_playLayer;
        if (layer && this == layer->m_player1) {
            ModWork work;  // v4.22
            ++tickCount;
            clockTick(m_totalTime);  // v4.27
            if (!triggerChecks.empty()) {
                runTriggerChecks(layer);  // v2.84
            }
            ++logClock;
            if (!orbMemory.idle() && !lateGrace.active) {
                orbMemory.step(tickCount, st(ORB_LIVED));  // v4.29
            }
            if (buf.enabled) {
                buf.usedThisAttempt = true;
            }
            // test 93: at most 10 times a second (a busy log redrew every label every physics step)
            static int lastPanel = -1000;
            if (buf.panelDirty && (tickCount - lastPanel >= 24 || tickCount < lastPanel)) {
                buf.panelDirty = false;
                lastPanel = tickCount;
                refreshPanel();
            }
            if (benchNeedStart) {
                benchNeedStart = false;
                if (benchPending) {
                    benchPending = false;
                    benchCheck(layer, this);
                }
                benchStart(layer, this);
            }
            if (!lateGrace.active) {  // v4.23: not while a death is waiting for your click
                driftStep(this);
                trustStep(this);
                logCheckStep(this);  // v4.9
                checkDistrustStep(); // v4.14
                saveMarkTick();
            }
            if (fullLog.pend.size() > (1u << 20)) {
                fullFlush();  // v4.14: a long run with no death: written between clicks, not in one
            }
            if (buf.enabled && !buf.killed && !autoplay.active) {
                scoutMovers(layer, this);
            }
            memoryTick();
            if (autoplay.active) {
                autoplayTick(layer, this);
            }
            else if (buf.enabled && !buf.killed) {
                if (!wide::step(layer)) {
                    deliverPending(layer, this);
                }
                livePath(layer, this);
                routePreviewTick(layer, this);  // v4.15 (only with Route preview on)
            }
        }

        bool isP1 = layer && this == layer->m_player1;
        if (isP1) {
            // v2.37: getPosition() is updated every physics step; PlayerObject::m_position lags
            // behind, which kept CBF sync, the drift check, path view and memory slices off.
            buf.tickStartX = getPosition().x - buf.subShift;
            buf.inRealUpdate = true;
        }
        // v4.21: a held press landed partway through this tick (deliverPending moved you along the
        // ground for the first part): only the rest of the tick is left to step
        float subCut = isP1 ? buf.subCut : 0.f;
        float subShift = isP1 ? buf.subShift : 0.f;
        float lastX = m_lastPosition.x;
        PlayerObject::update(subCut > 0.f ? dt * (1.f - subCut) : dt);
        if (isP1 && subCut > 0.f) {
            if (m_lastPosition.x != lastX) {
                m_lastPosition.x -= subShift;  // where this tick really started (move triggers read it)
            }
            buf.subCut = 0.f;
            buf.subShift = 0.f;
        }
        if (isP1) {
            benchStep(this);
            buf.inRealUpdate = false;
            float dx = getPosition().x - buf.tickStartX;
            if (std::abs(dx) > 0.01f) {
                buf.tickDx = dx;
            }
            // The ghost must step with the dt the real player gets. v2.23: with unlocked FPS the
            // step length jitters from frame to frame, so use a running average; a big jump
            // (FPS cap or time warp changed) is taken over straight away. (P1 only: with CBF,
            // P2 can be stepped in pieces of a tick.)
            if (dt > 0.f) {
                float avg = buf.tickLength;
                buf.tickLength = (avg > 0.f && std::abs(dt - avg) < avg * 0.3f) ? avg * 0.9f + dt * 0.1f : dt;
            }
        }
    }

    void incrementJumps() {
        if (buf.simulating) {
            return;
        }
        PlayerObject::incrementJumps();
    }

    // v2.24: the ghost runs the real player's code, which also spawns visual effects
    // (circles, bump waves, trail fade-outs, spider run sprites, rotation actions). None
    // of it matters for physics, and some of it was added to the real level, so ghosts
    // skip all of it.
    bool ghostEffect() {
        // v4.26.1: any hidden player, the copies Late clicks keeps too (they aren't "ghosts" to isGhost, so a copy
        // that changed mode could still play its effects)
        if (!buf.simulating) {
            return false;
        }
        auto* layer = GameManager::get()->m_playLayer;
        return (isGhost(this) || !layer || (this != layer->m_player1 && this != layer->m_player2));
    }

    void spawnCircle() {
        if (!ghostEffect()) PlayerObject::spawnCircle();
    }

    void spawnDualCircle() {
        if (!ghostEffect()) PlayerObject::spawnDualCircle();
    }

    void spawnPortalCircle(ccColor3B color, float startRadius) {
        if (!ghostEffect()) PlayerObject::spawnPortalCircle(color, startRadius);
    }

    void spawnScaleCircle() {
        if (!ghostEffect()) PlayerObject::spawnScaleCircle();
    }

    void playBumpEffect(int objectType, GameObject* object) {
        if (!ghostEffect()) PlayerObject::playBumpEffect(objectType, object);
    }

    // v2.99.5: these 8 only hide ghost visuals (spawn flash, trails, spider run, rotations).
    // Together they crash the iOS launcher without JIT on the loading screen (Geode's
    // pre-patched helper), so iOS leaves them out; the buffer doesn't depend on them.
#ifndef GEODE_IS_IOS
    void playSpawnEffect() {
        if (!ghostEffect()) PlayerObject::playSpawnEffect();
    }

    void createFadeOutDartStreak() {
        if (!ghostEffect()) PlayerObject::createFadeOutDartStreak();
    }

    void fadeOutStreak2(float duration) {
        if (!ghostEffect()) PlayerObject::fadeOutStreak2(duration);
    }

    void playDynamicSpiderRun() {
        if (!ghostEffect()) PlayerObject::playDynamicSpiderRun();
    }

    void animatePlatformerJump(float scale) {
        if (!ghostEffect()) PlayerObject::animatePlatformerJump(scale);
    }

    void runBallRotation(float speed) {
        if (!ghostEffect()) PlayerObject::runBallRotation(speed);
    }

    void runBallRotation2() {
        if (!ghostEffect()) PlayerObject::runBallRotation2();
    }

    void runNormalRotation(bool notNormalMode, float speed) {
        if (!ghostEffect()) PlayerObject::runNormalRotation(notNormalMode, speed);
    }
#endif

    void toggleGhostEffect(GhostType type) {
        if (!ghostEffect()) PlayerObject::toggleGhostEffect(type);
    }

    void activateStreak() {
        if (!ghostEffect()) PlayerObject::activateStreak();
    }

    void playSpiderDashEffect(CCPoint from, CCPoint to) {
        if (buf.simulating) {
            return;
        }
        PlayerObject::playSpiderDashEffect(from, to);
    }

    void ringJump(RingObject* ring, bool skipCheck) {
        if (buf.simulating) {
            if (!buf.smart || !isGhost(this)) {
                return;
            }
            if (buf.orbsUsed.contains(ring) || realUsedOrb(this, ring)) {
                return;  // v4.20: nor one you already used
            }
            snapshotObject(ring);
            // v2.43: the game can still refuse the orb inside ringJump, so the orb only counts
            // as used if it actually changed the ghost's motion or gravity.
            double vy = m_yVelocity;
            bool upsideDown = m_isUpsideDown;
            bool dashing = m_isDashing;
            float px = getPositionX(), py = getPositionY();  // v4.20: a spider orb moves you instead
            PlayerObject::ringJump(ring, skipCheck);
            if (m_yVelocity != vy || m_isUpsideDown != upsideDown || m_isDashing != dashing || getPositionX() != px || getPositionY() != py) {
                buf.orbsUsed.insert(ring);
                if (buf.orbUsedTick < 0) {
                    buf.orbUsedTick = buf.simTick;
                    buf.orbUsedRing = ring;
                }
                if (buf.recordTouch) {  // v4.24
                    buf.recordTouch->push_back({ buf.simTick, ring->m_objectID, static_cast<int>(ring->m_positionX), static_cast<int>(ring->m_positionY) });
                }
            }
            return;
        }
        // v4.20: an orb you really used (it changed your motion or gravity, as the ghost's check above)
        double vy = m_yVelocity;
        bool upsideDown = m_isUpsideDown;
        bool dashing = m_isDashing;
        float px = getPositionX(), py = getPositionY();
        PlayerObject::ringJump(ring, skipCheck);
        if (m_yVelocity != vy || m_isUpsideDown != upsideDown || m_isDashing != dashing || getPositionX() != px || getPositionY() != py) {
            noteRealOrb(this, ring);
        }
    }

    // Dash orbs don't go through ringJump.
    void startDashing(DashRingObject* ring) {
        if (buf.simulating && isGhost(this)) {
            buf.orbsUsed.insert(ring);
            if (buf.orbUsedTick < 0) {
                buf.orbUsedTick = buf.simTick;
                buf.orbUsedRing = ring;
            }
        }
        else if (!buf.simulating) {
            noteRealOrb(this, ring);  // v4.20
        }
        PlayerObject::startDashing(ring);
    }
};

