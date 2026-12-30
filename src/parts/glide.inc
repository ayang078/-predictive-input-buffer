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
        bool wave = false;    // v4.30: closes at a steady speed, so the trail stays made of straight lines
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

    // v4.30: a corner in the wave's trail, exactly where the trail ends on screen right now (addPoint adds what's
    // left of a glide, as the end of the trail has it)
    void glideMark(PlayerObject* p) {
        auto* trail = p && p->m_isDart ? p->m_waveTrail : nullptr;
        if (trail && trail->m_drawStreak && trail->m_pointArray && trail->m_pointArray->count() > 0) {
            trail->addPoint(trail->m_currentPoint);
        }
    }

    // v4.30: what a wave closes the gap with, on top of its own speed. Under half of it, so the line only gets a
    // bit steeper or flatter for a moment and never turns back.
    float glideWaveSpeed(PlayerObject* p) {
        return std::clamp(static_cast<float>(std::abs(p->m_yVelocity)) * 60.f * 0.45f, 110.f, 280.f);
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
        g.wave = p->m_isDart;
        g.seconds = p->m_isShip ? GLIDE_SECONDS_SHIP
            : g.wave ? std::clamp(std::hypot(off.x, off.y) / glideWaveSpeed(p), 0.03f, 0.3f) : GLIDE_SECONDS;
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
                bool wave = g.wave;
                glideClear(g, p);
                if (wave) {
                    glideMark(p);  // v4.30: from here on the trail is where you are
                }
                continue;
            }
            float part = g.wave ? left : left * left * (3.f - 2.f * left);  // slow start, slow end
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

    // v4.30: v4.26 moved the corner you had already drawn back to where the turn counted from, and swung the line
    // from there to the icon while it glided: the trail bent. A turn during the glide put its corner at your hitbox,
    // up to 30 units from the icon and the end of the trail: it flashed off to the side and back (191 late wave clicks
    // in the Dec 30 logs). Now nothing that's drawn is touched: the line goes on from the icon (glideMark in
    // lateApply), a little steeper or flatter, until it's where you are, and new corners go where the icon is drawn.
