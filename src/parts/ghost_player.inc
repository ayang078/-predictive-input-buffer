// part: ghost_player.inc - The ghost players: creating them, copying your state into them, sending buttons, hold statistics.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v4.23 Late clicks: where you were at the start of each of the last ticks (hidden players)
    std::array<PlayerObject*, 37> lateSnaps {};   // the last one holds the state being tried
    std::array<PlayerObject*, 37> lateSnaps2 {};  // v4.26: player 2 at the same ticks (dual)
    std::array<basu::LateStep, 36> lateSteps {};  // v4.30: 16 before
    int lateHead = 0, lateCount = 0;

    void lateForget() {
        lateCount = 0;
        lateAsk.active = false;
        lateGrace.active = false;
    }

    void dropGhosts() {
        lateForget();
#ifdef GEODE_IS_ANDROID
        // v2.87 Android: the ghosts are linked to the level that is closing, and deleting them
        // while it was being torn down crashed on Android (the freed memory is reused at once,
        // so the crash showed up in random other mods: music, labels, the scheduler). They're
        // only let go of here; a hidden player per level is a small cost.
        buf.ghost1 = nullptr;
        buf.ghost2 = nullptr;
        buf.ghostLayer = nullptr;
        lateSnaps.fill(nullptr);
        lateSnaps2.fill(nullptr);
#else
        for (auto* set : { &lateSnaps, &lateSnaps2 }) for (auto*& s : *set) {
            if (s) {
                s->removeFromParentAndCleanup(true);
                s->release();
                s = nullptr;
            }
        }
        for (auto** g : { &buf.ghost1, &buf.ghost2 }) {
            if (*g) {
                (*g)->removeFromParentAndCleanup(true);
                (*g)->release();
                *g = nullptr;
            }
        }
        if (buf.ghostLayer) {
            buf.ghostLayer->removeAllChildrenWithCleanup(true);
            buf.ghostLayer->release();
            buf.ghostLayer = nullptr;
        }
#endif
        // panel nodes are owned by the PlayLayer
        buf.panel = nullptr;
        buf.panelTitle = nullptr;
        buf.panelLines.clear();
        buf.pathNode = nullptr;
        buf.autoTag = nullptr;
        buf.watermark = nullptr;
        buf.simulating = false;
        buf.injecting = false;
        buf.rapid = 0;
        buf.autoReleased = false;
        buf.autoClicked = false;
        buf.waveRescued = false;
        buf.recordPath = nullptr;
        buf.recordNotes = nullptr;
        watched.clear();
        forgetMoveTriggers();
        drift.active = false;
        resetPending();
        // v2.86: a level you left can't leave a "button down" behind for the next one
        buf.realInput = false;
        buf.appliedInput = false;
        buf.owner = nullptr;
    }

    // PERF: v1 created ghosts with the PlayLayer as their parent layer and put them in
    // the object layer. PlayerObject::init adds ~13 particle systems, 2 motion streaks,
    // a wave trail and a ghost trail to that parent layer, so every frame the game was
    // updating and drawing two invisible players' worth of effects (which also kept
    // emitting wherever the ghost was last simulated). Ghosts now live in a detached
    // layer that is never added to the scene: cocos never visits/draws it and its
    // nodes' scheduled updates stay paused, so the ghosts cost nothing between clicks.
    PlayerObject* makeGhost(PlayLayer* layer) {
        if (!buf.ghostLayer) {
            buf.ghostLayer = CCLayer::create();
            buf.ghostLayer->retain();
        }
        auto* ghost = PlayerObject::create(1, 1, layer, buf.ghostLayer, true);
        ghost->retain();
        ghost->setPosition(CCPoint(0.f, 105.f));
        ghost->setVisible(false);
        buf.ghostLayer->addChild(ghost);
        return ghost;
    }

    // v2.24: anything the ghosts left in their layer since they were made (trail fade-outs,
    // effect nodes...) is removed with cleanup, which also takes it off the scheduler and
    // the action manager. Without this every prediction left a few paused nodes behind,
    // and the game iterates all of them every frame: the FPS sank a little with each save.
    void sweepGhostLayer() {
        if (!buf.ghostLayer) {
            return;
        }
        auto* children = buf.ghostLayer->getChildren();
        while (children && children->count() > buf.ghostLayerBase) {
            auto* node = static_cast<CCNode*>(children->lastObject());
            buf.ghostLayer->removeChild(node, true);
        }
    }

    // v2.85: what the game itself thinks: is the jump button down for this player?
    bool gameHolds(PlayerObject* player) {
        if (!player) {
            return false;
        }
        auto it = player->m_holdingButtons.find(static_cast<int>(PlayerButton::Jump));
        return it != player->m_holdingButtons.end() && it->second;
    }

    void syncHeld(PlayLayer* layer) {
        resetPending();
        buf.realInput = buf.appliedInput = gameHolds(layer->m_player1);
    }

    void sendButton(PlayLayer* layer, bool down) {
        buf.injecting = true;
        buf.appliedInput = down;
        layer->handleButton(down, 1, buf.isPlayer1);
        buf.injecting = false;
    }

    void pressGhost(PlayerObject* ghost, bool down) {
        (ghost == buf.ghost1 ? buf.held1 : buf.held2) = down;
        if (down) {
            ghost->pushButton(PlayerButton::Jump);
        }
        else {
            ghost->releaseButton(PlayerButton::Jump);
        }
    }

    // v4.21: moves a player standing on the ground `dx` along, for a press partway through a tick:
    // the first part of the tick is spent on the ground, the rest of it (a shorter step) jumping.
    // Used the same way by the ghost and by you, so the forecast and the real press match.
    void slideAlong(PlayerObject* player, float dx) {
        float mx = player->m_position.x;
        CCPoint pos = player->getPosition();
        pos.x += dx;
        player->setPosition(pos);
        player->m_position.x = mx + dx;
    }

    // the physics state itself (v4.23: apart from copyState, so Late clicks can put it on you too)
    void copyMotion(PlayerObject* ghost, PlayerObject* real) {
        ghost->m_gravityMod = real->m_gravityMod;
        ghost->m_isOnGround = real->m_isOnGround;
        ghost->m_isUpsideDown = real->m_isUpsideDown;
        ghost->m_vehicleSize = real->m_vehicleSize;
        ghost->m_playerSpeed = real->m_playerSpeed;
        ghost->m_isDashing = real->m_isDashing;
        ghost->m_lastActivatedPortal = real->m_lastActivatedPortal;

        // Button / jump-buffer state. Without this the ghost keeps whatever button
        // state the PREVIOUS simulation left it in (usually "held"), so on some clicks
        // its pushButton() is a no-op or it auto-jumps from hold, and the prediction
        // flips between right and wrong from click to click.
        ghost->m_holdingButtons = real->m_holdingButtons;
        ghost->m_jumpBuffered = real->m_jumpBuffered;
        ghost->m_wasJumpBuffered = real->m_wasJumpBuffered;
        ghost->m_stateJumpBuffered = real->m_stateJumpBuffered;
        ghost->m_stateRingJump = real->m_stateRingJump;
        ghost->m_stateRingJump2 = real->m_stateRingJump2;
        ghost->m_wasRobotJump = real->m_wasRobotJump;
        ghost->m_touchedRing = real->m_touchedRing;
        ghost->m_touchedPad = real->m_touchedPad;
        ghost->m_touchedGravityPortal = real->m_touchedGravityPortal;
        if (!buf.fullState) {
            return;
        }

        // v2.8: everything else the physics step reads, so every mode matches the real
        // player: cube / ball / ufo / wave / robot / spider / swing, mini, upside down,
        // reverse (going left), sideways, dual. copyAttributes() doesn't carry most of
        // it, the slope state above all (wave and cube riding slopes drifted without it).
        ghost->m_isShip = real->m_isShip;
        ghost->m_isBird = real->m_isBird;
        ghost->m_isBall = real->m_isBall;
        ghost->m_isDart = real->m_isDart;
        ghost->m_isRobot = real->m_isRobot;
        ghost->m_isSpider = real->m_isSpider;
        ghost->m_isSwing = real->m_isSwing;
        ghost->m_isGoingLeft = real->m_isGoingLeft;
        ghost->m_isSideways = real->m_isSideways;
        ghost->m_reverseSync = real->m_reverseSync;
        ghost->m_reverseRelated = real->m_reverseRelated;
        ghost->m_maybeReverseSpeed = real->m_maybeReverseSpeed;
        ghost->m_maybeReverseAcceleration = real->m_maybeReverseAcceleration;
        ghost->m_speedMultiplier = real->m_speedMultiplier;
        ghost->m_gravity = real->m_gravity;
        ghost->m_yStart = real->m_yStart;
        ghost->m_fixGravityBug = real->m_fixGravityBug;
        ghost->m_fixRobotJump = real->m_fixRobotJump;
        ghost->m_enable22Changes = real->m_enable22Changes;
        ghost->m_enableImpulseFix = real->m_enableImpulseFix;
        ghost->m_totalTime = real->m_totalTime;

        ghost->m_lastPosition = real->m_lastPosition;  // v2.18: spider / move triggers read it (CBF sets it per tick)

        // vertical motion
        ghost->m_yVelocity = real->m_yVelocity;
        ghost->m_fallSpeed = real->m_fallSpeed;
        ghost->m_yVelocityBeforeSlope = real->m_yVelocityBeforeSlope;
        ghost->m_yVelocityRelated = real->m_yVelocityRelated;
        ghost->m_yVelocityRelated3 = real->m_yVelocityRelated3;
        ghost->m_groundYVelocity = real->m_groundYVelocity;
        ghost->m_accelerationOrSpeed = real->m_accelerationOrSpeed;
        ghost->m_isAccelerating = real->m_isAccelerating;
        ghost->m_maybeIsFalling = real->m_maybeIsFalling;
        ghost->m_isOnGround2 = real->m_isOnGround2;
        ghost->m_isOnGround3 = real->m_isOnGround3;
        ghost->m_isOnGround4 = real->m_isOnGround4;
        ghost->m_stateOnGround = real->m_stateOnGround;
        ghost->m_lastLandTime = real->m_lastLandTime;
        ghost->m_lastJumpTime = real->m_lastJumpTime;
        ghost->m_lastFlipTime = real->m_lastFlipTime;
        ghost->m_lastSpiderFlipTime = real->m_lastSpiderFlipTime;
        ghost->m_lastGroundedPos = real->m_lastGroundedPos;
        ghost->m_blackOrbRelated = real->m_blackOrbRelated;
        ghost->m_padRingRelated = real->m_padRingRelated;
        ghost->m_ringJumpRelated = real->m_ringJumpRelated;

        // slopes
        ghost->m_isOnSlope = real->m_isOnSlope;
        ghost->m_wasOnSlope = real->m_wasOnSlope;
        ghost->m_slopeVelocity = real->m_slopeVelocity;
        ghost->m_maybeUpsideDownSlope = real->m_maybeUpsideDownSlope;
        ghost->m_currentSlope = real->m_currentSlope;
        ghost->m_currentSlope2 = real->m_currentSlope2;
        ghost->m_currentPotentialSlope = real->m_currentPotentialSlope;
        ghost->m_isCollidingWithSlope = real->m_isCollidingWithSlope;
        ghost->m_collidingWithSlopeId = real->m_collidingWithSlopeId;
        ghost->m_slopeFlipGravityRelated = real->m_slopeFlipGravityRelated;
        ghost->m_slopeAngle = real->m_slopeAngle;
        ghost->m_slopeAngleRadians = real->m_slopeAngleRadians;
        ghost->m_slopeRotation = real->m_slopeRotation;
        ghost->m_currentSlopeYVelocity = real->m_currentSlopeYVelocity;
        ghost->m_isCurrentSlopeTop = real->m_isCurrentSlopeTop;
        ghost->m_slopeStartTime = real->m_slopeStartTime;
        ghost->m_slopeEndTime = real->m_slopeEndTime;
        ghost->m_slopeSlidingMaybeRotated = real->m_slopeSlidingMaybeRotated;
        ghost->m_stateDartSlide = real->m_stateDartSlide;

        // what it's standing on / touching
        ghost->m_lastGroundObject = real->m_lastGroundObject;
        ghost->m_preLastGroundObject = real->m_preLastGroundObject;
        ghost->m_maybeLastGroundObject = real->m_maybeLastGroundObject;
        ghost->m_collidedObject = real->m_collidedObject;
        ghost->m_objectSnappedTo = real->m_objectSnappedTo;
        ghost->m_snapDistance = real->m_snapDistance;
        ghost->m_lastCollisionBottom = real->m_lastCollisionBottom;
        ghost->m_lastCollisionTop = real->m_lastCollisionTop;
        ghost->m_lastCollisionLeft = real->m_lastCollisionLeft;
        ghost->m_lastCollisionRight = real->m_lastCollisionRight;
        ghost->m_collidedTopMinY = real->m_collidedTopMinY;
        ghost->m_collidedBottomMaxY = real->m_collidedBottomMaxY;
        ghost->m_collidedLeftMaxX = real->m_collidedLeftMaxX;
        ghost->m_collidedRightMinX = real->m_collidedRightMinX;

        // dash orbs
        ghost->m_dashX = real->m_dashX;
        ghost->m_dashY = real->m_dashY;
        ghost->m_dashAngle = real->m_dashAngle;
        ghost->m_dashStartTime = real->m_dashStartTime;
        ghost->m_dashRing = real->m_dashRing;
        ghost->m_dashFireFrame = real->m_dashFireFrame;

        // force / boost / state triggers already acting on the player
        ghost->m_stateForce = real->m_stateForce;
        ghost->m_stateForceVector = real->m_stateForceVector;
        ghost->m_affectedByForces = real->m_affectedByForces;
        ghost->m_stateBoostX = real->m_stateBoostX;
        ghost->m_stateBoostY = real->m_stateBoostY;
        ghost->m_stateHitHead = real->m_stateHitHead;
        ghost->m_stateFlipGravity = real->m_stateFlipGravity;
        ghost->m_stateNoAutoJump = real->m_stateNoAutoJump;
        ghost->m_stateScale = real->m_stateScale;
        ghost->m_maybeStateForce2 = real->m_maybeStateForce2;

        // 2.2091 physics state the ghost must start from (names from the 2.2091 bindings)
        ghost->m_prevCollisionBottom = real->m_prevCollisionBottom;
        ghost->m_prevCollisionTop = real->m_prevCollisionTop;
        ghost->m_noPotentialSlope = real->m_noPotentialSlope;
        ghost->m_slopeCenterOffset = real->m_slopeCenterOffset;
        ghost->m_lastSlopeSnapY = real->m_lastSlopeSnapY;
        ghost->m_lastSlopeSnapAtFarEdge = real->m_lastSlopeSnapAtFarEdge;
        ghost->m_lastSlopeSnapAtNearEdge = real->m_lastSlopeSnapAtNearEdge;
        ghost->m_brokeBlockSincePress = real->m_brokeBlockSincePress;
        ghost->m_isRising = real->m_isRising;
        ghost->m_usedRings = real->m_usedRings;
        ghost->m_touchedForceIds = real->m_touchedForceIds;
        ghost->m_platformXMove = real->m_platformXMove;
        ghost->m_hasPlatformMomentum = real->m_hasPlatformMomentum;
        ghost->m_platformMomentum = real->m_platformMomentum;

        // v4.13: the rest of the player's physics state. Until now these kept whatever the ghost had
        // at the end of its previous forecast (a stale "started falling" / "landed since flip" /
        // "mode changed at" from another run), a likely part of the drift right after robot
        // releases and mode / size / gravity portals. Each is copied only if this game version has it.
#define BASU_COPY(field) [](auto* g, auto* r) { if constexpr (requires { g->field = r->field; }) { g->field = r->field; } }(ghost, real)
        BASU_COPY(m_hasStartedFalling); BASU_COPY(m_statePreJump); BASU_COPY(m_decreaseBoostSlide); BASU_COPY(m_touchingGround);
        BASU_COPY(m_wasTouchingGround); BASU_COPY(m_ringJumpedSincePress); BASU_COPY(m_landedSinceFlip); BASU_COPY(m_gameModeChangedTime);
        BASU_COPY(m_usedRingThisStep); BASU_COPY(m_touchedCustomRing); BASU_COPY(m_specialGroundHit); BASU_COPY(m_isOnIce);
        BASU_COPY(m_isSliding); BASU_COPY(m_reverseCooldown); BASU_COPY(m_reverseSyncStep); BASU_COPY(m_fallStartY);
        BASU_COPY(m_lastGroundXDeltaTime); BASU_COPY(m_collidingBetweenSteps); BASU_COPY(m_slopeIsDownhill); BASU_COPY(m_slopeResnapped);
        BASU_COPY(m_stateNoWallPush); BASU_COPY(m_wasCollidingTopOrBottom); BASU_COPY(m_slopeJumpCount); BASU_COPY(m_slopeJumpResetTime);
        BASU_COPY(m_hasEverJumped); BASU_COPY(m_hasEverHitRing); BASU_COPY(m_wasTeleported); BASU_COPY(m_diagonalYStep);
        BASU_COPY(m_forcedSlopeSlide); BASU_COPY(m_slopeSpeedBonus); BASU_COPY(m_platformRideTime); BASU_COPY(m_maybeIsColliding);
        BASU_COPY(m_maybeCanRunIntoBlocks); BASU_COPY(m_isOutOfBounds);  // v4.27: the second tick out of bounds kills
#undef BASU_COPY
    }

    void copyState(PlayerObject* ghost, PlayerObject* real) {
        if (!ghost || !real) {
            return;  // v4.26.2: a missing copy must never end the game
        }
        ghost->setVisible(false);
        ghost->resetTouchedRings(true);
        ghost->copyAttributes(real);
        // v4.21: the orbs you're inside right now. The game uses an orb the moment you press if you're
        // already touching it. The ghost started with none, so it only used the orb after its first step
        // (and on the ground it jumped first): in the Dec 24 logs none of the 14 orb clicks with a
        // measured forecast matched exactly (0.2-4 units off), against 337 of 360 other clicks.
        if (real->m_touchingRings && ghost->m_touchingRings && ghost != real) {
            for (auto* ring : CCArrayExt<GameObject*>(real->m_touchingRings)) {
                if (ring) {
                    ghost->m_touchingRings->addObject(ring);
                }
            }
            // v4.29: and which of them you touched in the last check (the next tick keeps only those)
            ghost->m_touchedRings.clear();
            for (int id : real->m_touchedRings) {
                ghost->m_touchedRings.insert(id);
            }
        }
        ghost->setScale(real->getScale());
        ghost->setContentSize(real->getContentSize());
        ghost->m_width = real->m_width;
        ghost->m_height = real->m_height;
        if (buf.ghostShiftX != 0.f) {
            // v2.28 robustness check: start the ghost a little ahead of / behind you, the way a
            // real run is a fraction of a tick off from the prediction.
            CCPoint pos = real->getPosition();
            pos.x += buf.ghostShiftX;
            ghost->setPosition(pos);
            ghost->m_position = pos;
        }
        copyMotion(ghost, real);
    }

    // Your recent input timings, so predictions model what you actually do instead of
    // an infinite hold: cube taps (holding auto-re-jumps) and robot holds (they set the
    // jump height).
    constexpr int HOLD_SAMPLES = 8;

    struct HoldStats {
        int samples[HOLD_SAMPLES] = {};
        int count = 0;
        int index = 0;

        void add(int ticks) {
            samples[index] = std::clamp(ticks, 1, 240);
            index = (index + 1) % HOLD_SAMPLES;
            count = std::min(count + 1, HOLD_SAMPLES);
        }

        // percentile of the recent samples, or `fallback` with no samples yet
        int pick(int fallback, int percent) const {
            if (count == 0) {
                return fallback;
            }
            int tmp[HOLD_SAMPLES];
            std::copy(samples, samples + count, tmp);
            int at = std::min(count - 1, count * percent / 100);
            std::nth_element(tmp, tmp + at, tmp + count);
            return tmp[at];
        }
    };

    HoldStats tapHold, robotHold;
    // v4.3: robot presses that come right after your last robot release (double clicks) keep their
    // own hold lengths: those taps are much shorter than a normal robot jump's hold
    HoldStats robotQuickHold;
    int lastRobotRelease = -100000;
    bool robotQuickPress = false;   // the press being decided came right after a robot release
    constexpr int ROBOT_QUICK = 40; // ticks

    enum class InputKind { Tap, Wave, Robot, Other };
    int pressTick = -1;
    InputKind pressKind = InputKind::Other;

    // Cube / ball / ufo / spider / swing are tapped. Ship, wave and robot are held, and
    // each keeps its own samples so long holds don't pollute the cube's tap length.
    InputKind kindOf(PlayerObject* p) {
        if (!p || p->m_isShip) {
            return InputKind::Other;
        }
        if (p->m_isDart) {
            return InputKind::Wave;
        }
        return p->m_isRobot ? InputKind::Robot : InputKind::Tap;
    }

    void recordRealInput(bool down, PlayerObject* p1) {
        if (down) {
            pressTick = tickCount;
            pressKind = kindOf(p1);
            robotQuickPress = pressKind == InputKind::Robot && tickCount - lastRobotRelease <= st(ROBOT_QUICK);
            return;
        }
        if (pressKind == InputKind::Robot) {
            lastRobotRelease = tickCount;
        }
        if (pressTick < 0) {
            return;
        }
        int held = tickCount - pressTick;
        pressTick = -1;
        if (buf.autoReleased) {
            return;  // the game already let go earlier; this length isn't a real hold
        }
        switch (pressKind) {
            case InputKind::Tap: tapHold.add(held); break;
            case InputKind::Robot: (robotQuickPress ? robotQuickHold : robotHold).add(held); break;
            default: break;
        }
    }

    // A hold that spans a death / restart / new level isn't a real tap length.
    void forgetPress() {
        pressTick = -1;
    }

    int holdEstimate() {
        return tapHold.pick(st(12), 50);  // ~50 ms, a typical tap
    }

    // v4.3: the robot hold this press most likely gets (a double click's second press: your
    // double-click holds), and the shortest one you can be counted on for (a quarter of your holds
    // are shorter): a save may make you hold longer (your release is held back), never shorter
    HoldStats const& robotStats() {
        return robotQuickPress && robotQuickHold.count >= 2 ? robotQuickHold : robotHold;
    }
    int robotUsual(int fallback) {
        return robotStats().pick(fallback, 50);
    }
    int robotShortest() {
        return robotStats().pick(0, 25);
    }

