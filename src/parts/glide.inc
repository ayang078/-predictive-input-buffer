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
        std::vector<basu::TrailGlide> trail;       // v4.31 wave: the turns being moved (`now` is their sum)
        std::vector<geode::Ref<PointNode>> corners;  // (theirs, so an address can't be used again)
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
        g.trail.clear();
        g.corners.clear();
        CCPoint off = seen - p->getPosition() + g.now;  // (with what's left of the last one)
        if (std::abs(off.x) + std::abs(off.y) < (p->m_isShip ? 0.2f : 0.75f)) {
            return;
        }
        g.from = g.now = off;
        g.age = 0.f;
        g.seconds = p->m_isShip ? GLIDE_SECONDS_SHIP : GLIDE_SECONDS;
        g.on = true;
    }

    // v4.31 a wave: its turn counts from `path[0]` now, and `path` is the way from there to where you are. What
    // the trail is made of is changed to that at once, and what's drawn goes there over GLIDE_SECONDS, the corner
    // sliding back along the line you had drawn (src/trail_glide.hpp). `seen`, `tip`: you and the end of the trail
    // before the move.
    void glideWave(PlayLayer* layer, int who, CCPoint seen, CCPoint tip, std::vector<CCPoint> const& path) {
        auto* p = glidePlayer(layer, who);
        auto* trail = p ? p->m_waveTrail : nullptr;
        auto* points = trail ? trail->m_pointArray : nullptr;
        if (!points || !trail->m_drawStreak || points->count() == 0 || path.empty()) {
            glideStart(layer, who, seen);
            return;
        }
        CCPoint at = p->getPosition();
        // (the trail's points could sit a fixed way off the player's: then these do too)
        CCPoint shift = tip - seen;
        if (std::abs(shift.x) + std::abs(shift.y) < 8.f) {
            shift = CCPoint {};
        }
        CCPoint corner = path.front() + shift;
        CCPoint drawn = corner;
        bool moved = false;
        while (points->count() > 1) {
            auto* node = static_cast<PointNode*>(points->lastObject());
            bool after = p->m_isGoingLeft ? node->m_point.x < corner.x - 0.01f : node->m_point.x > corner.x + 0.01f;
            if (!after) {
                break;
            }
            drawn = node->m_point;  // (the first one after it: where you turned)
            auto& g = glides[who];
            for (size_t i = 0; i < g.trail.size(); ++i) {
                if (g.trail[i].id == node) {
                    g.trail.erase(g.trail.begin() + i);
                    g.corners.erase(g.corners.begin() + i);
                    break;
                }
            }
            points->removeLastObject();
            moved = true;
        }
        if (!moved) {
            glideStart(layer, who, seen);
            return;
        }
        trail->addPoint(corner);
        auto* node = static_cast<PointNode*>(points->lastObject());
        // a floor or ceiling on the way: the line has a corner there too
        for (size_t i = 1; i + 1 < path.size(); ++i) {
            CCPoint in = path[i] - path[i - 1], out = path[i + 1] - path[i];
            if (std::abs(in.x * out.y - in.y * out.x) > 0.05f * std::hypot(in.x, in.y) * std::hypot(out.x, out.y)) {
                trail->addPoint(path[i] + shift);
            }
        }
        trail->m_currentPoint = at + shift;
        auto& g = glides[who];
        if (g.trail.size() >= basu::TRAIL_GLIDES) {
            g.trail.erase(g.trail.begin());
            g.corners.erase(g.corners.begin());
        }
        g.corners.emplace_back(node);
        g.trail.push_back({ node, { drawn.x - corner.x, drawn.y - corner.y }, { seen.x - at.x, seen.y - at.y }, 0.f, 1.f });
        g.from = CCPoint {};
        g.now = CCPoint {};
        for (auto const& t : g.trail) {
            g.now = g.now + CCPoint { t.tail.x * t.left, t.tail.y * t.left };
        }
        g.on = true;
    }

    // draws the trail again, with the glide where it is now (the game drew it before this frame's part of it)
    void glideRedraw(PlayerObject* p) {
        if (p && p->m_isDart && p->m_waveTrail && p->m_waveTrail->m_drawStreak && p->m_waveTrail->m_pointArray) {
            p->m_waveTrail->updateStroke(0.f);
        }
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
            bool wave = !g.trail.empty();
            if (!p || !p->m_mainLayer || p->m_isDead) {
                glideClear(g, p);
                if (wave) {
                    glideRedraw(p);
                }
                continue;
            }
            float step = std::clamp(dt, 0.f, 0.05f);
            if (wave) {
                g.now = CCPoint {};
                for (size_t i = 0; i < g.trail.size();) {
                    auto& t = g.trail[i];
                    t.age += step;
                    t.left = basu::glideLeft(t.age, GLIDE_SECONDS);
                    if (t.left <= 0.f) {
                        g.trail.erase(g.trail.begin() + i);
                        g.corners.erase(g.corners.begin() + i);
                        continue;
                    }
                    g.now = g.now + CCPoint { t.tail.x * t.left, t.tail.y * t.left };
                    ++i;
                }
                if (g.trail.empty()) {
                    glideClear(g, p);
                    glideRedraw(p);
                    continue;
                }
            }
            else {
                g.age += step;
                float part = basu::glideLeft(g.age, g.seconds);
                if (part <= 0.f) {
                    glideClear(g, p);
                    continue;
                }
                g.now = CCPoint { g.from.x * part, g.from.y * part };
            }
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
            if (wave) {
                glideRedraw(p);
            }
        }
    }

    // the glide of the player this trail belongs to, or null (nearly always: nothing of the level is read then)
    Glide* glideOf(HardStreak* streak) {
        if (!glides[0].on && !glides[1].on) {
            return nullptr;
        }
        auto* layer = GameManager::get()->m_playLayer;
        if (!layer || !streak) {
            return nullptr;
        }
        for (int who = 0; who < 2; ++who) {
            auto* p = glidePlayer(layer, who);
            if (glides[who].on && p && p->m_waveTrail == streak) {
                return &glides[who];
            }
        }
        return nullptr;
    }

    // How it was before: v4.26 moved the corner to where the turn counts from at once, while the end of the trail
    // was still at the icon, and swung the line between them. v4.30 left the corner and drew the line on from the icon
    // at another angle for up to 0.3 s. Either way there was a line at an angle no wave flies at
    // (tests/trail_glide_test.cpp: 63 degrees off for both; now 0).
