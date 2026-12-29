// part: ghost_portals.inc - Ghost identity, wave corridor bounds, and how the ghost takes portals (teleport, dual, solo).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    int tickCount = 0;  // physics ticks of player 1 since the game started

    bool isGhost(PlayerObject* p) {
        return p && (p == buf.ghost1 || p == buf.ghost2);
    }

    // v4.20: the orb was already used by the real player this ghost stands in for (ghost 1 is
    // player 1, ghost 2 is player 2), so the ghost can't use it again. Before, every forecast
    // made while you were still inside the orb you'd just clicked let the ghost click it again:
    // on Shardscapes' double / triple green orbs and the mini robot's blue orbs, 40 of 57 failed
    // forecast checks were a release where the forecast changed gravity within 4 ticks and you
    // didn't, each switching its spot off, and the second click of a double orb could look like a
    // crash and be moved 3-12 ticks later.
    bool realUsedOrb(PlayerObject* ghost, GameObject* ring) {
        // a route forecast going on from a saved route state (buf.simFrom) may start behind you,
        // before you used those orbs: it keeps the old rule
        if (!ring || buf.simFrom) {
            return false;
        }
        int who = ghost == buf.ghost2 ? 1 : 0;
        if (buf.replayUsed && std::find(buf.replayUsed->begin(), buf.replayUsed->end(), ring) != buf.replayUsed->end()) {
            return true;  // v4.25
        }
        if (!buf.realOrbs[who].contains(ring)) {
            return false;
        }
        auto at = buf.realUsedAt[who].find(ring);
        return at == buf.realUsedAt[who].end() || at->second < buf.replayFrom;
    }

    // v4.25: the same for gravity portals, pads and size portals. The game lets you use each of them once
    // (unless it's set to multi activate), but the ghost took every one it touched, so a click made while you
    // were still inside a portal or pad you had just been through sent the ghost through it again. Kyouki 9.3%:
    // a blue orb (3825, 891) on top of a gravity portal (3826, 891): in your game the orb turned you over, in
    // the forecast the portal turned you straight back, and the spot was then left alone as "forecast wrong".
    bool ghostSpent(PlayerObject* ghost, EffectGameObject* object) {
        if (!object || buf.simFrom) {
            return false;
        }
        if (buf.replayUsed && std::find(buf.replayUsed->begin(), buf.replayUsed->end(), object) != buf.replayUsed->end()) {
            return true;
        }
        if (object->m_isMultiActivate) {
            return false;
        }
        int who = ghost == buf.ghost2 ? 1 : 0;
        if (auto at = buf.realUsedAt[who].find(object); at != buf.realUsedAt[who].end()) {
            return at->second < buf.replayFrom;
        }
        auto* pl = GameManager::get()->m_playLayer;
        auto* real = !pl ? nullptr : who == 1 ? pl->m_player2 : pl->m_player1;
        return real && object->hasBeenActivatedByPlayer(real);  // before a checkpoint, say
    }

    // v4.27: the game's own test for touching a portal. A turned object's box is the upright one around it, much
    // bigger than the object, so the game then compares the turned boxes. The forecast only used the upright one,
    // and went through every slanted portal early: your wave was mini 10 units too soon, again and again (Kyouki
    // 38.6%, 62%, 63%, Sonic Wave Infinity, Wavterminal: 37 of 97 forecasts found wrong on Dec 27).
    bool touchesExactly(PlayerObject* player, GameObject* object) {
        auto* layer = GameManager::get()->m_playLayer;
        if (object->m_objectRadius > 0.f && layer) {
            return layer->playerCircleCollision(player, object);
        }
        if (!player->getObjectRect().intersectsRect(object->getObjectRect())) {
            return false;
        }
        if (!object->m_shouldUseOuterOb) {
            return true;
        }
        auto* a = object->getOrientedBox();
        player->updateOrientedBox();
        auto* b = player->getOrientedBox();
        return !a || !b || (a->overlaps1Way(b) && b->overlaps1Way(a));
    }

    // Called from the real player's orb hooks: remembers an orb you really used.
    void noteRealOrb(PlayerObject* player, RingObject* ring) {
        auto* pl = GameManager::get()->m_playLayer;
        if (!ring || !pl || isGhost(player) || ring->m_isMultiActivate) {
            return;
        }
        int who = player == pl->m_player1 ? 0 : (player == pl->m_player2 ? 1 : -1);
        if (who < 0) {
            return;
        }
        buf.realOrbs[who].insert(ring);
        orbMemory.used(ring, tickCount);  // v4.29
        buf.realUsedAt[who].try_emplace(ring, tickCount);  // v4.25
        // full log only: where your orbs are and which kind (object id), for reading orb parts later
        if (fullLog.open) {
            fullWrite(fmt::format("[{:>6}] orb used{} at x {:.0f}, y {:.0f} (obj {}), you at x {:.0f}, y {:.0f}", logClock,
                who == 1 ? " by P2" : "", ring->getPositionX(), ring->getPositionY(), ring->m_objectID, player->getPositionX(),
                player->getPositionY()));
        }
    }

    // v2.79 predict through portals: a mode portal the ghost reaches switches the ghost's own
    // mode (the player's toggles, no effects), and the prediction keeps going instead of
    // stopping there. Only the ghost changes; the level's floor / ceiling for the new mode
    // isn't set, so a ship or wave right after a portal is predicted without those bounds.
    // Dual portals still stop the prediction (v2.84: teleport and solo portals are taken, see
    // ghostTeleport). Returns false for those.
    bool boundedMode(GameObjectType t) {
        return t == GameObjectType::ShipPortal || t == GameObjectType::UfoPortal || t == GameObjectType::WavePortal ||
            t == GameObjectType::SwingPortal || t == GameObjectType::BallPortal || t == GameObjectType::SpiderPortal;
    }

    GameObjectType portalTypeOf(PlayerObject* p) {
        if (p->m_isShip) return GameObjectType::ShipPortal;
        if (p->m_isBird) return GameObjectType::UfoPortal;
        if (p->m_isDart) return GameObjectType::WavePortal;
        if (p->m_isSwing) return GameObjectType::SwingPortal;
        if (p->m_isBall) return GameObjectType::BallPortal;
        if (p->m_isSpider) return GameObjectType::SpiderPortal;
        if (p->m_isRobot) return GameObjectType::RobotPortal;
        return GameObjectType::CubePortal;
    }

    // the corridor's height: the game's own number when it gives a sensible one, else 10 blocks
    // (8 for ball and spider)
    float corridorHeight(GJBaseGameLayer* layer, GameObjectType t) {
        float h = layer ? layer->getGroundHeightForMode(static_cast<int>(t)) : 0.f;
        if (h > 120.f && h < 600.f) {
            return h;
        }
        return (t == GameObjectType::BallPortal || t == GameObjectType::SpiderPortal) ? 240.f : 300.f;
    }

    bool portalIsFree(GJBaseGameLayer* layer, GameObject* portal) {
        bool freeMode = layer && layer->m_gameState.m_isFreeMode;
        if (auto* e = typeinfo_cast<EffectGameObject*>(portal)) {
            freeMode = freeMode || e->m_cameraIsFreeMode;
        }
        return freeMode;
    }

    // v3.0 test 53: the game snaps the corridor to the block grid (a wave portal at y 268 made the
    // corridor 90-390: centre 240), and its floor is never below the ground (90). Test 50 centred it
    // on the portal itself, 28 units too high.
    void corridorFor(float portalY, float h, float& lo, float& hi) {
        float c = std::floor(portalY / 30.f) * 30.f;
        lo = std::max(90.f, c - h * 0.5f);
        hi = lo + h;
    }

    void ghostBoundsFromPortal(GameObject* portal, GameObjectType t) {
        auto* layer = GameManager::get()->m_playLayer;
        if (!boundedMode(t) || portalIsFree(layer, portal)) {
            buf.gBounds = false;
            return;
        }
        corridorFor(portal->getPositionY(), corridorHeight(layer, t), buf.gBoundLo, buf.gBoundHi);
        buf.gBounds = true;
    }

    // the corridor you're in for real right now
    void realBounds(PlayLayer* layer, PlayerObject* p, bool& has, float& lo, float& hi) {
        has = false;
        if (!layer || !p) {
            return;
        }
        auto t = portalTypeOf(p);
        auto* portal = layer->m_gameState.m_lastActivatedPortal1;
        if (!boundedMode(t) || !portal || portalIsFree(layer, portal)) {
            return;
        }
        // test 53: from the last portal you took (m_portalY read 0 in the game's own state)
        corridorFor(portal->getPositionY(), corridorHeight(layer, t), lo, hi);
        has = true;
    }

    // (as the game compares them: the wave isn't looked at)
    bool sameMode(PlayerObject* a, PlayerObject* b) {
        return a->m_isShip == b->m_isShip && a->m_isBall == b->m_isBall && a->m_isBird == b->m_isBird && a->m_isSpider == b->m_isSpider &&
            a->m_isRobot == b->m_isRobot && a->m_isSwing == b->m_isSwing;
    }

    bool ghostTakePortal(PlayerObject* g, GameObject* portal) {
        GameObjectType type = portal->m_objectType;
        switch (type) {
            case GameObjectType::CubePortal:
            case GameObjectType::ShipPortal:
            case GameObjectType::UfoPortal:
            case GameObjectType::BallPortal:
            case GameObjectType::WavePortal:
            case GameObjectType::RobotPortal:
            case GameObjectType::SpiderPortal:
            case GameObjectType::SwingPortal:
                break;
            default:
                return false;
        }
        bool already = (type == GameObjectType::ShipPortal && g->m_isShip) || (type == GameObjectType::UfoPortal && g->m_isBird) ||
            (type == GameObjectType::BallPortal && g->m_isBall) || (type == GameObjectType::WavePortal && g->m_isDart) ||
            (type == GameObjectType::RobotPortal && g->m_isRobot) || (type == GameObjectType::SpiderPortal && g->m_isSpider) ||
            (type == GameObjectType::SwingPortal && g->m_isSwing) ||
            (type == GameObjectType::CubePortal && !g->m_isShip && !g->m_isBird && !g->m_isBall && !g->m_isDart && !g->m_isRobot &&
                !g->m_isSpider && !g->m_isSwing);
        ghostBoundsFromPortal(portal, type);  // test 50 (a portal of the mode you're in sets it again)
        if (already) {
            return true;
        }
        if (g->m_isShip) g->toggleFlyMode(false, true);
        if (g->m_isBird) g->toggleBirdMode(false, true);
        if (g->m_isBall) g->toggleRollMode(false, true);
        if (g->m_isDart) g->toggleDartMode(false, true);
        if (g->m_isRobot) g->toggleRobotMode(false, true);
        if (g->m_isSpider) g->toggleSpiderMode(false, true);
        if (g->m_isSwing) g->toggleSwingMode(false, true);
        switch (type) {
            case GameObjectType::ShipPortal: g->toggleFlyMode(true, true); break;
            case GameObjectType::UfoPortal: g->toggleBirdMode(true, true); break;
            case GameObjectType::BallPortal: g->toggleRollMode(true, true); break;
            case GameObjectType::WavePortal: g->toggleDartMode(true, true); break;
            case GameObjectType::RobotPortal: g->toggleRobotMode(true, true); break;
            case GameObjectType::SpiderPortal: g->toggleSpiderMode(true, true); break;
            case GameObjectType::SwingPortal: g->toggleSwingMode(true, true); break;
            default: break;  // cube: every mode off
        }
        // v4.29: in a dual, two players in the same mode are upside down from each other
        if (auto* pl = GameManager::get()->m_playLayer; pl && buf.simSecond && buf.ghost2 && isGhost(g) && !(pl->m_level && pl->m_level->m_twoPlayerMode)) {
            auto* other = g == buf.ghost1 ? buf.ghost2 : buf.ghost1;
            if (sameMode(g, other) && !(type == GameObjectType::CubePortal && (pl->m_gameState.m_unlinkDualGravity || other->m_isDart)) &&
                type != GameObjectType::WavePortal && g->m_isUpsideDown == other->m_isUpsideDown) {
                g->flipGravity(!other->m_isUpsideDown, true);
            }
        }
        if (!buf.ghostSwitched) {
            buf.switchTick = buf.simTick;  // v3.7.6: Wide judges a portal reached alive
        }
        buf.ghostSwitched = true;
        return true;
    }

    // v2.84 teleport portals: the ghost jumps by the blue -> orange offset (how plain teleport
    // pairs move you) and keeps going instead of the prediction stopping there. Portals with
    // forces, redirects or gravity changes still stop it. Returns false for those.
    bool ghostTeleport(PlayerObject* g, GameObject* object) {
        if (object->m_objectType != GameObjectType::TeleportPortal) {
            return false;
        }
        if (object->m_objectID != 747) {
            return object->m_objectID == 749;  // touching the orange end does nothing
        }
        auto* t = static_cast<TeleportPortalObject*>(object);
        if (t->m_staticForceEnabled || t->m_redirectForceEnabled || t->m_redirectDash || t->m_gravityMode < 0 || t->m_gravityMode > 3) {
            return false;
        }
        // v3.0 test 46: a teleport that also sets gravity (1 normal, 2 flipped, 3 toggle); the route
        // stopped at those as "a portal it can't take" (Tidal Wave 14%)
        if (t->m_gravityMode != 0) {
            bool want = t->m_gravityMode == 2 ? true : t->m_gravityMode == 1 ? false : !g->m_isUpsideDown;
            if (want != g->m_isUpsideDown) {
                g->flipGravity(want, true);
            }
        }
        // v4.29: this pair leaves your x alone (its exit is drawn 10 units further left, and that was added too)
        // and puts you at the exit's height, whatever height you went in at. In 21 failed forecast checks on Dec
        // 28 / 29, in 6 levels, the forecast came out 10 units (7 for a small portal) behind, up to 48 off in height.
        double dx = 0.0, dy = t->m_teleportYOffset;
        if (t->m_orangePortal && t->m_orangePortal != t) {
            dy = t->m_orangePortal->m_positionY - (t->m_saveOffset ? t->m_positionY : static_cast<double>(g->getPositionY()));
        }
        if (t->m_ignoreY) {
            dy = 0.0;
        }
        if (dx == 0.0 && dy == 0.0) {
            return true;
        }
        CCPoint shift { static_cast<float>(dx), static_cast<float>(dy) };
        CCPoint pos = g->getPosition() + shift;
        g->setPosition(pos);
        g->m_position = pos;
        g->m_lastPosition = g->m_lastPosition + shift;
        g->m_isOnGround = false;
        return true;
    }

    // v2.84 solo portals: with two players, only P1 goes on after it (the prediction used to
    // stop there); already solo, it changes nothing.
    bool ghostSoloPortal(GameObject* object) {
        if (object->m_objectType != GameObjectType::SoloPortal) {
            return false;
        }
        buf.ghostSolo = true;
        buf.simSecond = false;
        return true;
    }

    void copyState(PlayerObject* ghost, PlayerObject* real);
    void pressGhost(PlayerObject* ghost, bool down);

    // v2.85 dual portals: P2 appears where P1 is, same mode and size, upside down compared to
    // P1, holding what P1 holds, and both go on (the prediction used to stop there). Already
    // dual, it changes nothing.
    bool ghostDualPortal(PlayerObject* g, GameObject* object) {
        if (object->m_objectType != GameObjectType::DualPortal) {
            return false;
        }
        if (buf.simSecond) {
            return true;
        }
        if (g != buf.ghost1 || !buf.ghost2) {
            return false;
        }
        auto* g2 = buf.ghost2;
        float shift = buf.ghostShiftX;
        buf.ghostShiftX = 0.f;
        copyState(g2, g);
        buf.ghostShiftX = shift;
        g2->setPosition(g->getPosition());
        g2->m_position = g->m_position;
        g2->m_lastPosition = g->m_lastPosition;
        g2->flipGravity(!g->m_isUpsideDown, true);
        pressGhost(g2, buf.held1);
        buf.simSecond = true;
        buf.ghostSolo = false;
        return true;
    }

    void wideForget();

