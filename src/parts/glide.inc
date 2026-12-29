// part: glide.inc - What you see when Late clicks moves you: the icon and trails glide there, only your real position jumps.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v4.26: a counted late click puts you where the click in time would have, all in one tick, and the icon
    // jumped there with you (Dec 26 logs: 205 in wave, 13 units in the middle, up to 44; the wave's trail got a
    // near-vertical piece). Your hitbox still goes there at once. What's drawn starts where you saw yourself
    // and closes the gap over GLIDE_SECONDS.
    constexpr float GLIDE_SECONDS = 0.11f;
    constexpr float GLIDE_SECONDS_SHIP = 0.2f;  // v4.28: a ship flies smoothly, so a quick shift stands out more

    struct Glide {
        CCPoint from {};      // drawn this far from the real position when it started
        float age = 0.f;
        float seconds = GLIDE_SECONDS;
        bool on = false;
        CCPoint now {};       // this frame's offset
        CCPoint put {};       // what's been added to the icon's node
        CCPoint last {};      // the node's position as it was left
        CCNode* node = nullptr;
    };
    std::array<Glide, 2> glides;

    PlayerObject* glidePlayer(PlayLayer* layer, int who) {
        return who ? layer->m_player2 : layer->m_player1;
    }

    // takes the icon back to the middle of the player
    void glideClear(Glide& g, PlayerObject* p) {
        if (g.node && p && p->m_mainLayer == g.node && g.node->getPosition().equals(g.last)) {
            g.node->setPosition(g.last - g.put);
        }
        g = {};
    }

    void glideReset(PlayLayer* layer) {
        for (int who = 0; who < 2; ++who) {
            glideClear(glides[who], layer ? glidePlayer(layer, who) : nullptr);
        }
    }

    // you were drawn at `seen` and are somewhere else now
    void glideStart(PlayLayer* layer, int who, CCPoint seen) {
        auto* p = glidePlayer(layer, who);
        if (!p) {
            return;
        }
        auto& g = glides[who];
        CCPoint off = seen - p->getPosition() + g.now;  // (with what's left of the last one)
        if (std::abs(off.x) + std::abs(off.y) < (p->m_isShip ? 0.2f : 0.75f)) {
            return;
        }
        g.from = g.now = off;
        g.age = 0.f;
        g.seconds = p->m_isShip ? GLIDE_SECONDS_SHIP : GLIDE_SECONDS;
        g.on = true;
    }

    // once a frame, after the game's own step
    void glideFrame(PlayLayer* layer, float dt) {
        if (layer->m_gameState.m_isDualMode) {
            glideReset(layer);  // v4.26.1
            return;
        }
        for (int who = 0; who < 2; ++who) {
            auto& g = glides[who];
            if (!g.on) {
                continue;
            }
            auto* p = glidePlayer(layer, who);
            if (!p || !p->m_mainLayer || p->m_isDead) {
                glideClear(g, p);
                continue;
            }
            g.age += std::clamp(dt, 0.f, 0.05f);
            float left = 1.f - std::min(g.age / g.seconds, 1.f);
            if (left <= 0.f) {
                glideClear(g, p);
                continue;
            }
            float part = left * left * (3.f - 2.f * left);  // slow start, slow end
            g.now = CCPoint { g.from.x * part, g.from.y * part };
            // the icon's node sits inside the player's, which is turned and scaled
            float turn = p->getRotation() * 0.017453293f;
            float sx = p->getScaleX(), sy = p->getScaleY();
            if (std::abs(sx) < 0.01f || std::abs(sy) < 0.01f) {
                continue;
            }
            CCPoint local {
                (g.now.x * std::cos(turn) - g.now.y * std::sin(turn)) / sx,
                (g.now.x * std::sin(turn) + g.now.y * std::cos(turn)) / sy,
            };
            auto* node = p->m_mainLayer;
            CCPoint base = node->getPosition();
            if (g.node == node && base.equals(g.last)) {
                base = base - g.put;  // nothing else moved it since
            }
            g.node = node;
            g.put = local;
            g.last = base + local;
            node->setPosition(g.last);
            if (p->m_regularTrail) {
                p->m_regularTrail->setPosition(p->getPosition() + g.now);
            }
        }
    }

    // the wave's trail ends where the icon is drawn
    CCPoint glideOffset(HardStreak* streak) {
        if (!glides[0].on && !glides[1].on) {
            return {};  // (nearly always: nothing of the level is read then)
        }
        auto* layer = GameManager::get()->m_playLayer;
        if (!layer || !streak) {
            return {};
        }
        for (int who = 0; who < 2; ++who) {
            auto* p = glidePlayer(layer, who);
            if (glides[who].on && p && p->m_waveTrail == streak) {
                return glides[who].now;
            }
        }
        return {};
    }

    // a wave turn that counts from earlier: its corner in the trail goes back to where the turn is now.
    // That point is on the line you had already drawn, so the trail looks like you turned there.
    void glideCorner(PlayerObject* p, CCPoint corner) {
        auto* trail = p && p->m_isDart ? p->m_waveTrail : nullptr;
        auto* points = trail ? trail->m_pointArray : nullptr;
        if (!points || points->count() == 0) {
            return;
        }
        bool moved = false;
        while (points->count() > 1) {
            auto* node = static_cast<PointNode*>(points->lastObject());
            bool after = p->m_isGoingLeft ? node->m_point.x < corner.x - 0.01f : node->m_point.x > corner.x + 0.01f;
            if (!after) {
                break;
            }
            points->removeLastObject();
            moved = true;
        }
        if (moved) {
            trail->addPoint(corner);
        }
    }
