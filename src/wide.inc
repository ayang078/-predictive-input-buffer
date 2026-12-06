// ---- v3.6.x Wide window, Wide rescue and Straight-fly guard (v6 port) ---------------------
// Rebuilt as source from the v3.6.3 patch kit (intent.cpp / probe.cpp / policy.cpp), the
// reverse-engineered v3.6.5 binary and the v3.6.6 / v3.6.8 fixes:
//   * a queued click needs only 1 tick after the previous game release (not the old gap)
//   * if holding crashes at a verified timing but the verified one-tick tap is safe, the
//     tap fires and the later physical key-up is absorbed
//   * a click is never held more than Maximum input delay past its verified timing
//   * Straight-fly guard: crash within 12 ticks, letting go must survive 48
// Included from main.cpp inside an anonymous namespace, after simulate()/simulateOrbs().

namespace wide {
    using Clock = std::chrono::steady_clock;

    enum class Out { Stop = -2, Unknown = -1, Harmful = 0, Safe = 1 };
    enum Reason { CandidateSafe = 1, Early, CompleteFailure, InvalidContext, Budget, Portal, Incomplete, NoVerified, LocalSafe };

    struct Tap {
        int press = 0, deadline = 0, physRelease = 0, commit = 0, releaseDue = 0;
        int wait = 0;
        int turn = -1;          // v3.7.5: first tick it was next in line and allowed to fire
        bool released = false, active = false;
    };

    struct State {
        std::array<Tap, 8> taps{};
        int head = 0, count = 0;
        int lastTick = 0;
        bool tickValid = false, processing = false;
        int lastGameRelease = 0;
        bool havePrevious = false;

        bool engaged = false;
        PlayLayer* owner = nullptr;
        bool physical = false;  // P1 key physically down
        bool armed = false;     // Rescue: a fresh manual press happened this attempt
        int rescueState = 0;    // 1 auto press out, 2 absorbing a matched press, 4 grace window open
        int rescueTick = 0, lastRescuePoll = -1000;

        int tapState = 0;       // shortened tap: 1 proved, 2 pressed, 3 game released early
        int tapPress = 0;

        bool shipBlocked = false;  // Straight-fly guard has the ship (the game's input differs from your key)
        int lastShipEdge = -100000;
        int shipOverrideTick = 0;
        bool shipArmed = false;    // you pressed this attempt (the guard only presses for you after that)

        int lastPressTick = -100000;  // v3.7.5: your previous P1 press (fast clicking = spam)
        bool rapid = false;

        Reason lastReason = InvalidContext;
        int lastDelay = 0;
    };
    State st{};

    bool reached(int now, int at) { return now - at >= 0; }
    bool expired(int now, int at) { return now - at > 0; }
    Tap& tapAt(int offset) { return st.taps[(st.head + offset) & 7]; }
    Tap& front() { return tapAt(0); }
    void popFront() {
        front() = Tap{};
        st.head = (st.head + 1) & 7;
        --st.count;
    }
    int observedHold(Tap const& t) { return t.released ? std::max(1, t.physRelease - t.press) : -1; }

    void clearQueue() {
        st.taps.fill(Tap{});
        st.head = st.count = 0;
        st.lastTick = 0;
        st.tickValid = st.processing = st.havePrevious = false;
        st.lastGameRelease = 0;
        st.tapState = 0;
    }

    int delayTicks() { return buf.enabled ? static_cast<int>(cbfprofile::delayTicks()) : 0; }
    int windowTicks() { return std::min(240, (buf.wideWindowMs * 240 + 999) / 1000); }

    bool protectedMode(PlayLayer* layer) {
        if (!layer) return true;
        if (layer->m_isPlatformer || layer->m_gameState.m_isDualMode) return true;
        if (layer->m_level && layer->m_level->m_twoPlayerMode) return true;
        auto* p = layer->m_player1;
        return !p || p->m_isShip;
    }

    bool eligible(PlayLayer* layer) {
        if (!buf.wideEnabled || !buf.enabled || delayTicks() <= 0 || autoplay.active || !layer) return false;
        if (layer->m_levelEndAnimationStarted || protectedMode(layer)) return false;
        auto* p = layer->m_player1;
        return p && !p->m_isDead && !p->m_isDart && !p->m_isRobot && !p->m_isDashing;
    }

    bool cube(PlayerObject* p) {
        return !p->m_isShip && !p->m_isBird && !p->m_isBall && !p->m_isDart && !p->m_isRobot && !p->m_isSpider && !p->m_isSwing;
    }

    void send(PlayLayer* layer, bool down) {
        if (!layer) return;
        buf.isPlayer1 = true;
        sendButton(layer, down);
        buf.realInput = buf.appliedInput = down;
    }

    void forget() {
        clearQueue();
        st.rescueState = st.rescueTick = 0;
        st.lastPressTick = -100000;
        st.rapid = false;
        st.lastShipEdge = -100000;
        st.shipArmed = false;
        st.engaged = false;
        st.owner = nullptr;
    }

    // Leave Wide: hand the game the physical key state again.
    void cancel(bool sync) {
        if (sync && st.engaged && st.owner) {
            bool want = st.physical && !st.shipBlocked;
            if (buf.appliedInput != want) send(st.owner, want);
        }
        forget();
    }

    void enter(PlayLayer* layer) {
        if (st.engaged && st.owner == layer) return;
        cancel(false);
        resetPending();
        if (buf.appliedInput != st.physical) send(layer, st.physical);
        st.armed = false;
        st.owner = layer;
        st.engaged = true;
    }

    // ---- forecasts ---------------------------------------------------------------------------
    Clock::time_point deadline;

    struct Ctx {
        PlayLayer* layer;
        PlayerObject* player;
        float phase;
        int h;
        bool local = false;
        int goal = 0;
        Reason reason = InvalidContext;

        int pass = 0;       // v3.7.6: tick past which a candidate has passed the danger point
        int lastEdge = -1;  // v3.7.6: where the last run walked off an edge (-1 none)

        Out trial(bool idle, int delay, int hold, int forecast) {
            if (Clock::now() > deadline) {
                reason = Budget;
                return Out::Unknown;
            }
            auto savedSkip = buf.skipPress;
            auto savedOrb = buf.orbClick;
            auto savedFull = buf.fullHorizon;
            auto savedStep = buf.firstStep;
            auto savedGoal = buf.landingGoal;
            auto savedExtend = buf.extendFalls;
            buf.extendFalls = true;  // v3.7.6: through falls to the landing or the crash
            buf.skipPress = idle;
            buf.orbClick = idle ? false : buf.assumeOrbs;
            buf.fullHorizon = !(!idle && local);
            buf.landingGoal = (!idle && local) ? goal : -1;
            buf.firstStep = phase;
            buf.simDeadlineOn = true;
            buf.simDeadline = deadline;
            buf.simAborted = false;
            SimEnd end = SimEnd::Ok;
            int lived = idle ? simulate(layer, player, nullptr, false, 0, true, forecast, -1, forecast, &end)
                             : simulateOrbs(layer, player, nullptr, false, delay, true, forecast, hold, forecast, &end);
            bool aborted = buf.simAborted;
            int tick = buf.simTick;
            bool died = buf.ghostDied;
            bool portal = buf.ghostHitPortal || buf.ghostSwitched || buf.ghostSolo;
            bool switched = buf.ghostSwitched && !buf.ghostHitPortal && !buf.ghostSolo;
            int switchAt = buf.switchTick;
            int extra = buf.simExtra;
            bool grounded = buf.ghost1 && buf.ghost1->m_isOnGround;
            lastEdge = buf.leftGroundTick;
            buf.simDeadlineOn = false;
            buf.simAborted = false;
            buf.skipPress = savedSkip;
            buf.orbClick = savedOrb;
            buf.fullHorizon = savedFull;
            buf.firstStep = savedStep;
            buf.landingGoal = savedGoal;
            buf.extendFalls = savedExtend;

            if (aborted) {
                reason = Budget;
                return Out::Unknown;
            }
            if (portal) {
                // v3.7.6: a mode portal reached alive after the press (and past the danger point)
                // is a success. What happens after it depends on your inputs in the new mode, so a
                // crash there doesn't count. Before, any portal ahead made Wide give up.
                if (switched && switchAt >= delay && (idle || !local || switchAt >= pass)) {
                    reason = CandidateSafe;
                    return Out::Safe;
                }
                reason = Portal;
                return Out::Unknown;
            }
            if (end != SimEnd::Ok) {
                // died before the delayed press: waiting longer can't help
                if (delay > 0 && died && tick >= 0 && tick < delay) return Out::Stop;
                reason = Incomplete;
                return Out::Unknown;
            }
            if (lived < 0 || tick < 0 || tick > delay + forecast - 1 + extra) {
                reason = Incomplete;
                return Out::Unknown;
            }
            if (lived >= forecast) {
                // v3.7.6: crashed at the end of a fall that was still going when the forecast ended
                if (died && extra > 0 && tick >= delay && lived == tick - delay) {
                    reason = CompleteFailure;
                    return Out::Harmful;
                }
                if (died || tick < delay) {
                    reason = Incomplete;
                    return Out::Unknown;
                }
                if (tick >= delay + forecast - 1) {
                    reason = CandidateSafe;
                    return Out::Safe;
                }
                // only a collision-checked cube landing after the idle crash point ends early
                if (!idle && local && tick >= goal && grounded) {
                    reason = LocalSafe;
                    return Out::Safe;
                }
                reason = Incomplete;
                return Out::Unknown;
            }
            if (died && tick >= delay && lived == tick - delay) {
                reason = CompleteFailure;
                return Out::Harmful;
            }
            reason = Incomplete;
            return Out::Unknown;
        }

        // Unknown holds try a one-tick tap first, then holding, when alternatives are allowed.
        Out candidate(int delay, int hold, bool alternatives) {
            bool unknown = alternatives && hold == -1;
            Out out = trial(false, delay, unknown ? 1 : hold, h);
            if (out == Out::Harmful && unknown) out = trial(false, delay, -1, h);
            return out;
        }

        Out baseline(int forecast) {
            local = false;
            goal = 0;
            pass = 0;
            Out idle = trial(true, 0, -1, forecast);
            if (idle == Out::Harmful) {
                int death = buf.simTick;
                goal = death + 3;
                pass = death + 1;
                // v3.7.6: doing nothing walks off an edge and dies in the fall (elevated columns,
                // pits). The danger is the gap, not the bottom: a jump that lands somewhere at least
                // 6 ticks past the point where you'd have walked off has crossed it. (The crash at
                // the bottom of a long fall used to set the bar so late that landing on the next
                // column didn't count.)
                bool fell = lastEdge >= 0 && buf.ghost1 && !buf.ghost1->m_isOnGround;
                if (fell && lastEdge + 6 < goal) {
                    goal = lastEdge + 6;
                    pass = goal;
                }
                local = true;
            }
            return idle;
        }
    };

    int horizon(PlayerObject* p) {
        int n = std::clamp(buf.groundHorizon, 48, 180);
        return (p->m_isBird || p->m_isSwing) ? 48 : n;  // v3.6.5: UFO / swing look 48 ticks ahead
    }

    float inputPhase(PlayerObject* p) {
        if (buf.cbfSync && buf.inRealUpdate && std::abs(buf.tickDx) > 0.01f) {
            return 1.f - std::clamp((p->getPosition().x - buf.tickStartX) / buf.tickDx, 0.f, 0.999f);
        }
        return 1.f;
    }

    bool ready(PlayLayer* layer) {
        return layer && buf.ghost1 && !buf.simulating && eligible(layer) && layer->m_player1;
    }

    // v3.7.4: how many ticks past the first verified timing `first` to aim, so the press sits in
    // the middle of the run of verified timings (at most 2 ticks later; never past `max`).
    // window of 1-2 ticks: 0, 3-4 ticks: 1, 5+: 2. Out of time: what was verified so far.
    int centered(Ctx& ctx, int first, int max) {
        if (st.rapid) return 0;  // v3.7.5 spam/headhitters: a later jump steals time from your next one
        auto reason = ctx.reason;
        int run = 0;
        for (int k = 1; k <= 4 && first + k <= max; ++k) {
            if (Clock::now() > deadline || ctx.candidate(first + k, -1, true) != Out::Safe) break;
            ++run;
        }
        ctx.reason = reason;
        return std::min(2, run / 2);
    }

    // 1 press now; 0 verified future timing (lastDelay); negative: no adjustment possible.
    // resume: the search ran out of time after "press now" crashed (v3.6.5 budget resume).
    int admit(PlayLayer* layer, bool& resume) {
        resume = false;
        st.lastReason = InvalidContext;
        st.lastDelay = 0;
        if (!ready(layer)) return -1;
        auto* p = layer->m_player1;
        deadline = Clock::now() + std::chrono::microseconds(4000);
        int offset = buf.inRealUpdate ? 0 : 1;
        Ctx ctx{ layer, p, inputPhase(p), horizon(p) };
        Out base = cube(p) ? ctx.baseline(ctx.h) : Out::Safe;
        int result = -1;
        if (base != Out::Unknown && base != Out::Stop) {
            Out now = ctx.candidate(0, -1, true);
            if (now == Out::Safe) {
                result = 1;
            }
            else if (now == Out::Harmful) {
                int max = windowTicks();
                if (offset && max) --max;
                result = -2;
                ctx.reason = NoVerified;
                for (int d = 1; d <= max; ++d) {
                    Out future = ctx.candidate(d, -1, true);
                    if (future == Out::Safe) {
                        // v3.7.4: aim for the middle of the verified window, not its first tick.
                        // The first tick is the jump that only just reaches the next column or
                        // only just clears the spike; one tick of forecast error there kills.
                        st.lastDelay = d + centered(ctx, d, max) + offset;
                        result = 0;
                        ctx.reason = Early;
                        break;
                    }
                    if (future == Out::Unknown) {
                        if (ctx.reason == Budget) {
                            // keep the click and re-check it every tick from here
                            st.lastDelay = d + offset;
                            resume = true;
                            result = 0;
                        }
                        else {
                            result = -1;
                        }
                        break;
                    }
                    if (future == Out::Stop) break;
                }
            }
        }
        st.lastReason = ctx.reason;
        return result;
    }

    // Pending check for the oldest waiting click, once per tick. 1 fire, 0 wait, -1 fire (fallback).
    int pending(PlayLayer* layer, Tap const& tap) {
        if (!ready(layer)) return -1;
        auto* p = layer->m_player1;
        deadline = Clock::now() + std::chrono::microseconds(1000);
        Ctx ctx{ layer, p, 1.f, horizon(p) };
        int hold = observedHold(tap);
        if (hold > ctx.h) hold = -1;
        Out base = cube(p) ? ctx.baseline(ctx.h) : Out::Safe;
        if (base == Out::Unknown || base == Out::Stop) return -1;
        Out now = ctx.candidate(0, hold, false);
        if (now == Out::Safe) return 1;
        if (now != Out::Harmful) return -1;
        // v3.6.6: holding crashes here, but the verified one-tick tap may not
        if (hold == -1 && ctx.candidate(0, 1, false) == Out::Safe) {
            st.tapState = 1;
            st.tapPress = tap.press;
            return 1;
        }
        // v3.6.6: never more than Maximum input delay past the verified timing. v3.7.5: a click
        // that waited in line behind an adjusted one counts from its turn, not from your press
        // (spam: it used to fire at its turn mid-air, where a tap does nothing, and the hop was lost)
        int limit = std::min(32, delayTicks());
        int from = std::max(tap.press + tap.wait, tap.turn);
        if (reached(st.lastTick, from + limit + 1)) return -1;
        return 0;
    }

    // v3.7.5: 1 = pressing now and holding (a key held through a landing) is verified safe
    int heldJumpSafe(PlayLayer* layer) {
        if (!ready(layer)) return -1;
        auto* p = layer->m_player1;
        deadline = Clock::now() + std::chrono::microseconds(1000);
        Ctx ctx{ layer, p, 1.f, horizon(p) };
        Out base = ctx.baseline(ctx.h);
        if (base == Out::Unknown || base == Out::Stop) return -1;
        Out o = ctx.candidate(0, -1, false);
        return o == Out::Safe ? 1 : (o == Out::Harmful ? 0 : -1);
    }

    // Rescue: a grounded cube whose idle run crashes within the delay window and whose jump now
    // is safe gets a one-tick jump.
    int rescueProbe(PlayLayer* layer) {
        if (!ready(layer)) return -1;
        auto* p = layer->m_player1;
        if (!cube(p)) return -1;
        deadline = Clock::now() + std::chrono::microseconds(1000);
        Ctx ctx{ layer, p, 1.f, horizon(p) };
        int forecast = std::min(ctx.h, 48);
        buf.touchedOrb = false;
        Out idle = ctx.baseline(forecast);
        bool orbOnPath = buf.touchedOrb;
        int edge = buf.leftGroundTick;
        bool fell = edge >= 0 && buf.ghost1 && !buf.ghost1->m_isOnGround;
        if (idle == Out::Unknown || idle == Out::Stop) return -1;
        if (idle != Out::Harmful) return 0;
        int limit = std::min(32, delayTicks());
        int death = buf.simTick;
        // v3.7.4: column gaps / pits. Walking on means walking off an edge and dying in the fall,
        // which takes longer than Maximum input delay, so the old check came after the last
        // chance to jump. Now a crash beyond the delay counts when doing nothing walks off an
        // edge within 4 ticks (nothing later can save you then) and no orb is on the way down.
        if (death > limit && (orbOnPath || !fell || edge > 4)) return 0;
        Out jump = ctx.candidate(0, 1, false);
        if (jump != Out::Safe) return jump == Out::Harmful ? 0 : -1;
        // v3.7.4: wait while jumping 1 and 2 ticks from now is still verified: the jump goes one
        // tick before the last chance (your own click still counts until then), not on the
        // first tick that only just reaches. Unverified later timings: jump now.
        if (ctx.candidate(1, 1, false) == Out::Safe && ctx.candidate(2, 1, false) == Out::Safe) return 0;
        return 1;
    }

    // ---- queue ----------------------------------------------------------------------------
    bool schedule(int now, int ttl, int delay) {
        if (st.count >= 8 || ttl < 0 || delay > ttl) return false;
        Tap& t = tapAt(st.count++);
        t = Tap{};
        t.press = now;
        t.deadline = now + ttl;
        t.wait = delay;
        return true;
    }

    void shorten(Tap& t) {
        t.released = true;
        t.physRelease = t.press + 1;
        t.releaseDue = t.commit + 1;
    }

    bool anyUnreleased() {
        for (int i = 0; i < st.count; ++i) {
            if (!tapAt(i).released) return true;
        }
        return false;
    }

    // physical key-up: pair with the newest click still missing one
    bool release(int now) {
        if (st.tapState == 2 && st.count && front().active && front().press == st.tapPress && !front().released) {
            shorten(front());
            st.tapState = 0;
            return true;
        }
        if (st.tapState == 3) {
            st.tapState = 0;
            if (!anyUnreleased() && !buf.appliedInput) return true;
        }
        if (st.tapState == 2) st.tapState = 0;
        for (int i = st.count; i > 0; --i) {
            Tap& t = tapAt(i - 1);
            if (t.released) continue;
            t.released = true;
            t.physRelease = now;
            if (t.active) t.releaseDue = t.commit + std::max(1, now - t.press);
            return true;
        }
        return false;
    }

    void tick(int now, PlayLayer* layer) {
        if (st.processing || (st.tickValid && st.lastTick == now)) return;
        // shortened tap: release the game one tick after the press
        if (st.tapState == 2) {
            if (st.count && front().active && front().press == st.tapPress) {
                if (!front().released && reached(now, front().commit + 1)) {
                    shorten(front());
                    st.tapState = 3;
                }
            }
            else {
                st.tapState = 0;
            }
        }
        if (st.tapState == 3 && !st.physical) st.tapState = 0;

        st.processing = true;
        st.tickValid = true;
        st.lastTick = now;
        while (st.count) {
            Tap& t = front();
            if (t.active) {
                if (t.released && reached(now, t.releaseDue)) {
                    st.havePrevious = true;
                    st.lastGameRelease = now;
                    popFront();
                    send(layer, false);
                }
                break;  // never release and press another click in the same tick
            }
            // v3.6.6: one tick after the previous game release is enough
            if (st.havePrevious && !reached(now, st.lastGameRelease + 1)) break;
            if (!reached(now, t.press + t.wait)) break;
            if (t.turn < 0) t.turn = now;
            bool commit = expired(now, t.deadline);
            if (!commit) {
                int head = st.head, press = t.press;
                int proof = pending(layer, t);
                if (!st.processing || !st.count || st.head != head || t.press != press || t.active) break;
                commit = proof != 0;
                if (proof != 1) st.tapState = 0;
            }
            if (commit) {
                t.active = true;
                t.commit = now;
                if (t.released) t.releaseDue = now + observedHold(t);
                send(layer, true);
                if (st.tapState == 1) st.tapState = (st.tapPress == t.press && !t.released) ? 2 : 0;
            }
            else if (st.tapState == 1) {
                st.tapState = 0;
            }
            break;
        }
        st.processing = false;
    }

    void rescueStep(PlayLayer* layer, int now) {
        if ((st.rescueState & 1) && now != st.rescueTick) {
            st.rescueState &= ~1;
            send(layer, false);
        }
        int age = now - st.rescueTick;
        int window = std::min(32, delayTicks());
        if ((st.rescueState & 4) && age > window) st.rescueState &= ~4;
        auto* p = layer->m_player1;
        // v3.7.5: you're still holding the press that matched the auto jump and you've landed:
        // like a held key in normal GD, it jumps again now, when that jump is verified safe
        // (headhitters held through)
        if ((st.rescueState & 2) && st.physical && !buf.appliedInput && !(st.rescueState & 1) && p && p->m_isOnGround &&
            cube(p) && !st.count && st.lastRescuePoll != now) {
            st.lastRescuePoll = now;
            if (heldJumpSafe(layer) == 1) {
                st.rescueState &= ~6;
                send(layer, true);
            }
            return;
        }
        if (!buf.autoNormalRuns || !st.armed || st.count || st.physical || buf.appliedInput || (st.rescueState & 2) || !window ||
            !p || !p->m_isOnGround || !cube(p))
            return;
        if (st.lastRescuePoll == now || ((st.rescueState & 4) && age < 4)) return;
        st.lastRescuePoll = now;
        if (rescueProbe(layer) != 1) return;
        st.rescueState = 5;
        st.rescueTick = now;
        say("rescue: jumped for you (idle crash within {} ticks)", window);
        send(layer, true);
    }

    // ---- Straight-fly guard (single-player ship) --------------------------------------------------
    // v3.7.6, rebuilt. Your input steers; the guard only steps in at the last moment before your
    // current input would crash (ceiling while you hold, floor while you don't), and only when the
    // other input turns the ship around in time and leaves room after the turn. It gives your input
    // back as soon as there's room again (or at the last moment if staying would crash).
    // So holding hugs the ceiling, letting go hugs the floor, and a straight fly needs no micro
    // taps; in open air it only acts right before a crash. (Before: it only let go, only when
    // staying released for 48 ticks survived, which a straight-fly corridor never allows.)
    struct ShipRun {
        Out out = Out::Unknown;
        int crash = -1;  // crash tick (Harmful)
        int turn = -1;   // first tick the ship moved the way the new input pushes
        int dir = 0;     // that way, in the world: +1 up, -1 down
        int side = 0;    // where the thing it crashed into was: +1 above the ship, -1 below, 0 unknown
    };
    // v3.7.7: it only steps in when your input crashes within SHIP_SOON ticks, at the true last
    // moment (one tick later would be too late), and only when the ship is walled in: switching
    // runs into the other side within SHIP_WALLED ticks too. With room to correct (open ship parts,
    // big moves) it never touches your input. It hands back once there are SHIP_ROOM ticks of room
    // (more than SHIP_SOON, so it can't hand back and grab again on the next tick).
    static constexpr int SHIP_LOOK = 48, SHIP_TURN_ROOM = 6, SHIP_SOON = 24, SHIP_WALLED = 40, SHIP_ROOM = 30;

    // keep: no change from what the game has now; otherwise switch to `down` at `delay` and keep it
    ShipRun shipRun(PlayLayer* layer, PlayerObject* p, bool keep, bool down, int delay) {
        ShipRun r;
        if (Clock::now() > deadline) return r;
        auto savedSkip = buf.skipPress;
        auto savedOrb = buf.orbClick;
        auto savedFull = buf.fullHorizon;
        auto savedStep = buf.firstStep;
        auto savedTurn = buf.turnDir;
        buf.skipPress = keep;
        buf.orbClick = false;
        buf.fullHorizon = true;
        buf.firstStep = 1.f;
        // holding pushes a ship up (down with flipped gravity); letting go the other way
        int up = p->m_isUpsideDown ? -1 : 1;
        buf.turnDir = keep ? 0 : (down ? up : -up);
        r.dir = buf.turnDir;
        auto savedCapture = buf.captureKiller;
        buf.captureKiller = true;
        buf.killerSeen = false;
        buf.simDeadlineOn = true;
        buf.simDeadline = deadline;
        buf.simAborted = false;
        SimEnd end = SimEnd::Ok;
        int lived = simulate(layer, p, nullptr, false, delay, keep || down, SHIP_LOOK, -1, SHIP_LOOK, &end);
        bool aborted = buf.simAborted;
        bool portal = buf.ghostHitPortal || buf.ghostSwitched || buf.ghostSolo;
        bool died = buf.ghostDied;
        int tick = buf.simTick;
        r.turn = buf.turnTick;
        if (died && buf.killerSeen && buf.killerType >= 0) {
            r.side = buf.killerRect.getMidY() > buf.ghostDeathRect.getMidY() ? 1 : -1;
        }
        buf.captureKiller = savedCapture;
        buf.simDeadlineOn = false;
        buf.simAborted = false;
        buf.skipPress = savedSkip;
        buf.orbClick = savedOrb;
        buf.fullHorizon = savedFull;
        buf.firstStep = savedStep;
        buf.turnDir = savedTurn;
        if (aborted || portal) return r;           // can't tell: no action
        if (died) {
            r.out = Out::Harmful;                  // also before the switch (waiting that long kills)
            r.crash = tick;
            return r;
        }
        if (end != SimEnd::Ok) return r;
        r.out = lived >= SHIP_LOOK ? Out::Safe : Out::Unknown;
        return r;
    }
    // A switch helps when it doesn't crash, or when the ship turns around in time, gets well past the
    // point where staying would have crashed, and only crashes later on the side it's now heading
    // toward (a new danger, for the next switch). A crash on the side it was escaping (a ceiling that
    // steps down, a floor that steps up, momentum) means the switch came too late.
    static bool towardSide(ShipRun const& r) {
        return r.turn >= 0 && r.crash >= r.turn + SHIP_TURN_ROOM && r.side != 0 && r.side == r.dir;
    }
    static bool helps(ShipRun const& sw, ShipRun const& stay) {
        if (sw.out == Out::Safe) return true;
        return sw.out == Out::Harmful && towardSide(sw) && (stay.out != Out::Harmful || sw.crash > stay.crash + SHIP_TURN_ROOM);
    }
    static bool roomy(ShipRun const& r) {
        return r.out == Out::Safe || (r.out == Out::Harmful && towardSide(r) && r.crash >= SHIP_ROOM);
    }

    void shipControl(PlayLayer* layer, PlayerObject* p) {
        if (tickCount - st.lastShipEdge <= 1) return;
        bool have = buf.appliedInput, want = st.physical;
        deadline = Clock::now() + std::chrono::microseconds(1000);
        if (have != want) {
            // overriding you: hand back once there's room, or at the last moment before staying crashes
            bool back = tickCount - st.shipOverrideTick > 120;  // fail-safe: never longer than half a second
            if (!back) {
                ShipRun yours = shipRun(layer, p, false, want, 0);
                back = roomy(yours);
                if (!back) {
                    ShipRun stay = shipRun(layer, p, true, have, 0);
                    if (stay.out == Out::Harmful && stay.crash <= SHIP_SOON && helps(yours, stay)) {
                        back = !helps(shipRun(layer, p, false, want, 1), stay);
                    }
                }
            }
            if (back) {
                st.shipBlocked = false;
                send(layer, want);
            }
            return;
        }
        if (!have && !st.shipArmed) return;  // pressing for you only after you've pressed this attempt
        ShipRun stay = shipRun(layer, p, true, have, 0);
        if (stay.out != Out::Harmful || stay.crash > SHIP_SOON) return;  // no crash soon (or can't tell)
        ShipRun now = shipRun(layer, p, false, !have, 0);
        if (!helps(now, stay)) return;                                   // switching can't save it either
        if (now.out != Out::Harmful || now.crash > SHIP_WALLED) return;  // room to correct: yours (v3.7.7)
        if (helps(shipRun(layer, p, false, !have, 1), stay)) return;     // not the last moment: yours
        st.shipBlocked = true;
        st.shipOverrideTick = tickCount;
        send(layer, !have);
        say("ship: {} for you", have ? "let go" : "held");
    }

    bool shipGuardOn(PlayLayer* layer, PlayerObject* p) {
        return buf.shipGuard && buf.enabled && delayTicks() > 0 && !autoplay.active && p && p->m_isShip && !p->m_isDead &&
            !layer->m_isPlatformer && !layer->m_levelEndAnimationStarted && !layer->m_gameState.m_isDualMode &&
            !(layer->m_level && layer->m_level->m_twoPlayerMode) && buf.queue.empty() && buf.ghost1;
    }

    // ---- entry points ----------------------------------------------------------------------
    // Called for every physical P1/P2 input before the legacy buffer.
    // 0 = legacy path (intercept), 1 = straight to the game, 2 = consumed.
    int input(PlayLayer* layer, bool down, bool isPlayer1) {
        if (!layer || buf.simulating || buf.injecting) return 0;
        auto raw = [&] {
            st.physical = down;
            buf.isPlayer1 = isPlayer1;
            buf.realInput = buf.appliedInput = down;
            return 1;
        };
        if (!isPlayer1) {
            // Wide owns the P1 update while enabled. Sending an alternate
            // jump channel to the legacy queue here would leave it undrained.
            bool shared = !layer->m_isPlatformer && !layer->m_gameState.m_isDualMode &&
                !(layer->m_level && layer->m_level->m_twoPlayerMode);
            auto* player = layer->m_player1;
            bool guardedShip = shipGuardOn(layer, player);
            if (!shared || (!eligible(layer) && !st.shipBlocked && !guardedShip)) return 0;
            if (st.engaged) cancel(false);
            resetPending();
            st.shipBlocked = false;
            if (player && player->m_isShip) {
                st.lastShipEdge = tickCount;
                if (down) st.shipArmed = true;
            }
            return raw();
        }
        bool was = st.physical;
        if (down) st.shipArmed = true;
        if (layer->m_player1 && layer->m_player1->m_isShip) st.lastShipEdge = tickCount;
        if (st.shipBlocked) {
            st.shipBlocked = false;
            return raw();
        }
        if (!eligible(layer)) {
            st.physical = down;
            if (st.engaged) cancel(true);
            return 0;
        }
        // enter before recording this edge: syncing the game to the new press here would
        // deliver it at once instead of matching it
        enter(layer);
        st.physical = down;
        if (st.rescueState & 2) {
            if (!down) {
                st.rescueState &= ~6;
            }
            return 2;
        }
        if (down && !was && (st.rescueState & 4)) {
            // v3.7.5: only while the auto jump is still in the air. Once you've landed, this press
            // is your NEXT jump (spam/headhitters used to lose it here)
            if (tickCount - st.rescueTick <= std::min(3, delayTicks()) &&
                layer->m_player1 && !layer->m_player1->m_isOnGround) {
                st.rescueState |= 2;  // this press matches the auto jump: absorb it and its release
                return 2;
            }
            st.rescueState &= ~4;
        }
        if (down && was) {
            cancel(false);  // repeated device edge: hand it back to the game
            buf.realInput = buf.appliedInput = true;
            return 1;
        }
        if (down) {
            st.rapid = tickCount - st.lastPressTick < 48;  // v3.7.5: faster than ~5 clicks a second
            st.lastPressTick = tickCount;
            if (buf.autoNormalRuns) {
                st.armed = true;
                st.lastRescuePoll = tickCount;
            }
            int delay = 0;
            int ttl = windowTicks();
            if (!st.count) {
                bool resume = false;
                int decision = admit(layer, resume);
                if (decision != 0) {
                    buf.realInput = buf.appliedInput = true;
                    return 1;  // safe now, unsafe either way, or no completed proof: never withhold
                }
                delay = st.lastDelay;
                if (resume) ttl = std::min(ttl, std::min(32, delayTicks()) + delay);
                if (buf.explain) say("wide: press held back {} ticks{}", delay, resume ? " (re-check)" : "");
            }
            if (!schedule(tickCount, std::max(ttl, delay), delay)) {
                cancel(true);
                buf.realInput = buf.appliedInput = true;
                return 1;
            }
            buf.realInput = buf.appliedInput;
            return 2;
        }
        if (!release(tickCount)) {
            buf.realInput = buf.appliedInput = false;
            return 1;
        }
        buf.realInput = buf.appliedInput;
        return 2;
    }

    // Called once per real physics tick, before P1 moves. Returns true when Wide owns this tick.
    bool step(PlayLayer* layer) {
        if (!layer || buf.simulating) return false;
        // Straight-fly guard (v3.7.6)
        auto* p = layer->m_player1;
        if (shipGuardOn(layer, p)) {
            shipControl(layer, p);
        }
        else if (st.shipBlocked) {
            // out of the ship (portal, death, guard off): the game gets your own input again
            st.shipBlocked = false;
            if (p && !p->m_isDead && buf.appliedInput != st.physical) send(layer, st.physical);
        }
        if (!eligible(layer)) {
            if (st.engaged) cancel(true);
            return false;
        }
        enter(layer);
        tick(tickCount, layer);
        rescueStep(layer, tickCount);
        return true;
    }
}

void wideForget() {
    wide::forget();
    wide::st.shipBlocked = false;
    wide::st.armed = false;  // Rescue re-arms on your next fresh press (v3.6.x disarm)
}
