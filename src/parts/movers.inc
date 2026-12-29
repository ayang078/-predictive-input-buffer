// part: movers.inc - Moving objects seen in the level: watching them, the per-tick cache, placing them where they will be.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v2.4 moving-object guard: objects the ghost collided with are watched every tick,
    // and any that moved recently make the decision "don't buffer" (the ghost sees the
    // level frozen at the click, so it tests them in the wrong place).
    void watchObject(GameObject* object) {
        auto [it, added] = watched.try_emplace(object, Watched { object->m_positionX, object->m_positionY, -MOVER_TICKS });
        if (added) {
            it->second.rot = object->getRotation();
        }
        if (!added && tickCount - it->second.movedTick < st(MOVER_TICKS)) {
            buf.sawMover = true;
        }
    }

    // v2.41: objects that moved on the last step, so predictions don't have to search the
    // whole watch list for them.
    std::vector<GameObject*> movingNow;
    int moversBuilt = -1;    // v4.8: the real tick the movers were worked out on (see prepareMovers)
    long moversBuildId = 0;

    void updateWatched() {
        moversBuilt = -1;  // v4.8: the movers change with this
        if (watched.size() > WATCH_LIMIT) {
            watched.clear();
        }
        movingNow.clear();
        // v2.41: objects far from you (passed long ago, or far ahead) are dropped instead of
        // being checked every step; predictions never reach further than ~300 units.
        double px = 0.0;
        bool prune = false;
        if (auto* layer = GameManager::get()->m_playLayer; layer && layer->m_player1) {
            px = layer->m_player1->getPosition().x;
            prune = true;
        }
        for (auto it = watched.begin(); it != watched.end();) {
            auto* object = it->first;
            auto& w = it->second;
            if (prune && std::abs(object->m_positionX - px) > 800.0) {
                it = watched.erase(it);
                continue;
            }
            double rot = object->getRotation();
            if (object->m_positionX != w.x || object->m_positionY != w.y || rot != w.rot) {
                // called every step, so the change is the movement per step
                bool consecutive = tickCount - w.movedTick == 1;
                w.pvx = consecutive ? w.vx : 0.0;
                w.pvy = consecutive ? w.vy : 0.0;
                w.vx = object->m_positionX - w.x;
                w.vy = object->m_positionY - w.y;
                double dr = rot - w.rot;
                w.vrot = std::remainder(dr, 360.0);
                w.x = object->m_positionX;
                w.y = object->m_positionY;
                w.rot = rot;
                w.movedTick = tickCount;
                movingNow.push_back(object);
            }
            else if (tickCount - w.movedTick > 1) {
                w.vx = w.vy = w.pvx = w.pvy = w.vrot = 0.0;  // stopped
            }
            ++it;
        }
    }

    // v2.27 moving-object prediction. Objects near your path that are moving right now are
    // moved along their current motion during a prediction (where they'll be k steps
    // later), and put back exactly afterwards. Straight-line movement only: easing,
    // rotation and toggles still aren't predicted.
    // v2.68: also curved paths (rotate triggers move objects around a center, Orbit's saws):
    // when the direction of motion turned between the last two steps, it keeps turning by the
    // same angle each step, and objects that spin keep spinning. Still put back exactly after.
    struct Mover {
        GameObject* object;
        double x, y, vx, vy;
        double turn = 0.0;  // radians the motion direction turns per step (0 = straight)
        double rotX = 0.0, rotY = 0.0, vrot = 0.0;  // both axes kept as they were (skewed objects)
        double ax = 0.0, ay = 0.0;  // v2.75: speeding up / slowing down (easing), per step
        int accelSteps = 0;         // v2.75: how long the easing is followed (until it would stop / over 3x speed)
        bool placed = false;        // v4.6: moved from where it is (put back after the forecast)
        bool always = false;        // v4.6: a move trigger moves it too (its base position is set every step)
    };
    std::vector<Mover> movers;

    // v4.6: a forecast step only moves the objects near the ghost (the others can't touch it that
    // step), and only what the collision check reads (position, hitbox), not the sprites. Moving
    // every object of a big moving structure fully, every step, made forecast steps up to 10x
    // slower in levels like Cosmic Cyclone, so clicks ran out of time before any search.
    constexpr double MOVE_NEAR = 400.0;
    void quickPlace(GameObject* o, double x, double y) {
        o->cocos2d::CCNode::setPosition({ static_cast<float>(x), static_cast<float>(y) });
        o->m_positionX = x;
        o->m_positionY = y;
        o->setObjectRectDirty(true);
        o->m_isOrientedBoxDirty = true;
    }

    bool movedByKnownTrigger(GameObject* object);

    // v4.8: the movers only change once per real tick (when the watch list is updated), so a
    // click's forecasts share them instead of each working them out again
    void collectMovers();
    void prepareMovers() {
        if (moversBuilt == tickCount && moversBuilt >= 0) {
            // only while every one of them is still exactly where it was when worked out (the game
            // may have moved them since, in the same tick): they're put back there afterwards
            bool same = true;
            for (auto const& m : movers) {
                if (m.object->m_positionX != m.x || m.object->m_positionY != m.y ||
                    (m.vrot != 0.0 && m.object->getRotationX() != m.rotX)) {
                    same = false;
                    break;
                }
            }
            if (same) {
                for (auto& m : movers) {
                    m.placed = false;
                    m.always = false;
                }
                return;
            }
        }
        collectMovers();
        moversBuilt = tickCount;
        ++moversBuildId;
    }

    void collectMovers() {
        movers.clear();
        if (!buf.predictMovers && !buf.observeMovers) {
            return;
        }
        for (auto* object : movingNow) {
            auto it = watched.find(object);
            if (it == watched.end()) {
                continue;
            }
            // v4.4: a move / rotate trigger the forecast follows exactly moves it already
            if (!buf.predictMovers && movedByKnownTrigger(object)) {
                continue;
            }
            auto const& w = it->second;
            if ((w.vx != 0.0 || w.vy != 0.0 || w.vrot != 0.0) && tickCount - w.movedTick <= 1) {
                Mover m { object, object->m_positionX, object->m_positionY, w.vx, w.vy };
                double speed = std::hypot(w.vx, w.vy);
                double prev = std::hypot(w.pvx, w.pvy);
                // v4.29: one big jump (an instant move trigger, or back and forth) isn't a speed. Carried on in a line it
                // sent the object off at 30 units a tick, so the forecast hit it where it wasn't and missed it where it was
                if (speed > 8.0) {
                    double way = prev > 1e-6 ? (w.vx * w.pvx + w.vy * w.pvy) / (speed * prev) : 0.0;
                    if (way < 0.85 || speed / prev < 0.4 || speed / prev > 2.5) {
                        continue;
                    }
                }
                if (speed > 1e-6 && prev > 1e-6) {
                    double turn = std::remainder(std::atan2(w.vy, w.vx) - std::atan2(w.pvy, w.pvx), 6.283185307179586);
                    double ratio = speed / prev;
                    // a steady turn at a steady speed; anything wilder stays a straight line
                    if (std::abs(turn) > 1e-4 && std::abs(turn) < 0.5 && ratio > 0.8 && ratio < 1.25) {
                        m.turn = turn;
                    }
                    // v2.75: straight, but faster or slower than the step before: eased movement
                    else if (std::abs(turn) <= 1e-4 && std::abs(ratio - 1.0) > 1e-3 && ratio > 0.5 && ratio < 2.0) {
                        m.ax = w.vx - w.pvx;
                        m.ay = w.vy - w.pvy;
                        double along = (m.ax * w.vx + m.ay * w.vy) / speed;  // + speeding up, - slowing down
                        double steps = along < 0.0 ? speed / -along : 2.0 * speed / along;
                        m.accelSteps = static_cast<int>(std::min(steps, 1000.0));
                    }
                }
                m.rotX = object->getRotationX();
                m.rotY = object->getRotationY();
                m.vrot = w.vrot;
                movers.push_back(m);
            }
        }
    }

    void placeMovers(int steps) {
        bool restore = steps == 0;
        bool window = !restore && buf.simulating && buf.ghost1;
        double gx = 0.0, gy = 0.0;
        if (window) {
            gx = buf.ghost1->getPositionX();
            gy = buf.ghost1->getPositionY();
        }
        for (auto& m : movers) {
            if (restore && !m.placed) {
                continue;  // never moved
            }
            double x = m.x + m.vx * steps;
            double y = m.y + m.vy * steps;
            if (m.accelSteps > 0 && steps > 0) {
                // eased: the speed keeps changing the same way, then stays (stopped or at 3x)
                int n = std::min(steps, m.accelSteps);
                double grow = 0.5 * n * (n + 1);
                x = m.x + m.vx * steps + m.ax * (grow + static_cast<double>(n) * (steps - n));
                y = m.y + m.vy * steps + m.ay * (grow + static_cast<double>(n) * (steps - n));
            }
            if (m.turn != 0.0 && steps > 0) {
                // sum of the step vector turned by `turn` once more every step
                std::complex<double> v { m.vx, m.vy };
                auto rho = std::polar(1.0, m.turn);
                auto moved = v * rho * (1.0 - std::pow(rho, steps)) / (1.0 - rho);
                x = m.x + moved.real();
                y = m.y + moved.imag();
            }
            if (window && !m.always) {
                bool nearNow = std::abs(m.object->m_positionX - gx) < MOVE_NEAR && std::abs(m.object->m_positionY - gy) < MOVE_NEAR;
                bool nearThen = std::abs(x - gx) < MOVE_NEAR && std::abs(y - gy) < MOVE_NEAR;
                if (!nearNow && !nearThen) {
                    continue;  // far from the ghost before and after this step
                }
            }
            if (m.vrot != 0.0) {
                double spun = steps == 0 ? 0.0 : m.vrot * steps;
                m.object->setRotationX(static_cast<float>(m.rotX + spun));
                m.object->setRotationY(static_cast<float>(m.rotY + spun));
            }
            if (restore) {
                m.object->setPosition({ static_cast<float>(x), static_cast<float>(y) });
                m.object->m_positionX = x;
                m.object->m_positionY = y;
                m.object->setObjectRectDirty(true);
                m.object->m_isOrientedBoxDirty = true;
            }
            else {
                quickPlace(m.object, x, y);
            }
            m.placed = !restore;
        }
    }

    // v2.81 move triggers ahead: spikes, blocks and orbs that are still right now but that a
    // move trigger further along will start moving (the ORBIT case: the prediction saw them
    // frozen where they were). When the ghost passes such a trigger during a prediction, its
    // group starts moving the way the game moves it (offset, duration, easing), on top of
    // any motion it already has; everything is put back exactly afterwards. Only plain moves:
    // target mode, lock to player / camera and spawn / touch triggered moves are skipped.
    // v2.83: rotate triggers too (saws and arms that start spinning, around their center
    // group or each in place), and toggle triggers that switch a group off (the ghost stops
    // colliding with it, like a toggle orb since v2.75).
    // v2.85: spawn triggers too, followed through their delays to the move / rotate / toggle
    // triggers they set off (and spawn triggers they set off, 4 deep), and toggles that switch
    // a group on (the ghost starts colliding with it).
    enum class TriggerKind { Move, Rotate, Toggle, Spawn };
