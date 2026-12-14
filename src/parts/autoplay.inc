// part: autoplay.inc - Macro playback like a bot, the macro guard, and the autoplay tick.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // ===== test 72: macros pressed like a bot =====
    // test 74: the game's step counter goes up by 2 a step (the macro's frames by 1: tests 70-73
    // played every macro at double speed). How much it moves a step is measured, and the macro's
    // step is the counter divided by that
    int progressPerStep = 0;
    int lastProgress = -1;
    int progressPerStepNow() {
        return progressPerStep > 0 ? progressPerStep : 2;
    }

    void measureProgress(PlayLayer* layer) {
        int p = static_cast<int>(layer->m_gameState.m_currentProgress);
        int d = p - lastProgress;
        if (lastProgress >= 0 && d >= 1 && d <= 8 && d != progressPerStep) {
            progressPerStep = d;
            say("macro: the game's step counter moves {} a step", d);
        }
        lastProgress = p;
    }

    int macroNow(PlayLayer* layer) {
        if (autoplay.macroXd) {
            return static_cast<int>(layer->m_gameState.m_levelTime * physicsTps()) + 1 + macroOffsetSetting;
        }
        int per = progressPerStep > 0 ? progressPerStep : 2;
        return static_cast<int>(layer->m_gameState.m_currentProgress) / per + macroOffsetSetting + autoplay.macroAutoOffset;
    }

    // test 73: a macro without position records only lines up from the level's start (test 71/72
    // played it by step from a start position too: the wrong inputs in the wrong places)
    bool macroUsable(PlayLayer* layer) {
        if (autoplay.macro.empty() || layer->m_isPracticeMode) {
            return false;
        }
        autoplay.macroByX = autoplay.macroForceX || (layer->m_startPosObject && !autoplay.macroX.empty());
        return !layer->m_startPosObject || autoplay.macroByX;
    }

    bool macroGapAt(int step) {
        for (auto const& [a, b] : autoplay.macroGaps) {
            if (step >= a && step < b) {
                return true;
            }
        }
        return false;
    }

    // ===== v3.1.1: the macro guard =====
    // Near a spot the macro died at before, the ghost plays the macro's next inputs from where you
    // really are (every 0.05 s, 1 s ahead). If it sees that death coming, the inputs before it are
    // tried 1-4 steps earlier or later, one at a time, until one way gets 0.5 s past it; that change
    // is kept in the macro (the rest isn't touched). Only near a known death, so a ghost that's
    // slightly wrong elsewhere never changes a good macro.
    struct MacroGuard {
        bool searching = false;
        int deathStep = 0;              // where the ghost sees it die (macro step)
        int need = 0;                   // ticks a fix has to live
        std::vector<std::pair<size_t, int>> tries;  // (macro index, shift)
        size_t next = 0;
        int lastCheck = -1000;
        int fixes = 0;
        int attemptLogged = -1;
    };
    MacroGuard mguard;
    // alpha.19: a death spot the guard found nothing for this attempt is left alone till the next one
    // (Heliopolis: the same search 20 times an attempt, 20 log lines, and frames lost)
    int mguardGaveUpStep = -1, mguardGaveUpAttempt = -1;

    std::vector<int> macroFlipsFrom(size_t from, int base, size_t changeIdx = SIZE_MAX, int shift = 0) {
        std::vector<int> flips;
        int last = INT_MIN;
        for (size_t i = from; i < autoplay.macro.size(); ++i) {
            int t = base + autoplay.macro[i].first + (i == changeIdx ? shift : 0);
            if (t <= last) {
                return {};  // the shift would cross the next input: not a valid try
            }
            flips.push_back(t);
            last = t;
        }
        return flips;
    }

    void macroGuard(PlayLayer* layer, PlayerObject* p1) {
        if (autoplay.macroXd || (autoplay.macroIsBrain && !autoplay.macroFixes.empty()) || autoplay.macroByX || autoplay.macroTwoPlayer || autoplay.macroDeaths.empty() || !autoplay.macroTuned ||
            autoplay.macroIdx >= autoplay.macro.size()) {
            mguard.searching = false;
            return;
        }
        int nowStep = autoplay.macroStepNow;
        int base = tickCount - nowStep;  // tick = base + macro step
        size_t from = autoplay.macroIdx;
        RoutePoint here { tickCount, nullptr, buf.appliedInput };
        if (!mguard.searching) {
            if (tickCount - mguard.lastCheck < st(12)) {
                return;
            }
            // only within 2 s before a death the macro had
            bool nearDeath = false;  // ("near" is a macro in Windows headers)
            for (int d : autoplay.macroDeaths) {
                if (d > nowStep && d - nowStep < st(480)) {
                    nearDeath = true;
                }
            }
            if (!nearDeath) {
                return;
            }
            mguard.lastCheck = tickCount;
            int length = st(240);
            auto flips = macroFlipsFrom(from, base);
            int lived = routeSim(layer, p1, here, flips, length, false);
            if (lived >= length) {
                return;
            }
            int dStep = nowStep + lived;
            bool known = false;
            for (int d : autoplay.macroDeaths) {
                if (std::abs(d - dStep) < st(30)) {
                    known = true;
                }
            }
            if (!known || lived < st(6)) {
                return;  // not the death it had (or too close to change anything)
            }
            if (mguardGaveUpAttempt == autoplay.attemptNo && std::abs(dStep - mguardGaveUpStep) < st(30)) {
                return;
            }
            mguard.searching = true;
            mguard.deathStep = dStep;
            mguard.need = std::min(length, lived + st(120));
            mguard.tries.clear();
            mguard.next = 0;
            // the inputs before the death, nearest first, each moved by 1..4 steps either way
            std::vector<size_t> idx;
            for (size_t i = from; i < autoplay.macro.size() && autoplay.macro[i].first <= dStep; ++i) {
                if (autoplay.macro[i].first > nowStep) {
                    idx.push_back(i);
                }
            }
            std::reverse(idx.begin(), idx.end());
            if (idx.size() > 6) {
                idx.resize(6);
            }
            for (int d : { 1, -1, 2, -2, 3, -3, 4, -4 }) {
                for (size_t i : idx) {
                    mguard.tries.push_back({ i, d });
                }
            }
            if (mguard.attemptLogged != autoplay.attemptNo) {
                mguard.attemptLogged = autoplay.attemptNo;
                say("macro guard: the ghost sees the macro die at step {} again: trying its inputs a little earlier or later", dStep);
            }
            return;
        }
        // searching: a few tries a tick
        for (int k = 0; k < 8 && mguard.next < mguard.tries.size(); ++k) {
            auto [i, d] = mguard.tries[mguard.next++];
            if (i < from || autoplay.macro[i].first + d <= nowStep) {
                continue;  // already played
            }
            auto flips = macroFlipsFrom(from, base, i, d);
            if (flips.empty()) {
                continue;
            }
            int lived = routeSim(layer, p1, here, flips, mguard.need, false);
            if (lived >= mguard.need) {
                int was = autoplay.macro[i].first;
                autoplay.macro[i].first += d;
                ++mguard.fixes;
                mguard.searching = false;
                say("macro guard: moved the {} at step {} by {:+d} step(s): the ghost gets past step {} that way", autoplay.macro[i].second ? "press" : "release",
                    was, d, mguard.deathStep);
                return;
            }
        }
        if (mguard.next >= mguard.tries.size()) {
            mguard.searching = false;
            mguardGaveUpStep = mguard.deathStep;
            mguardGaveUpAttempt = autoplay.attemptNo;
            say("macro guard: no small change gets past step {}: autoplay plans that part after the next death", mguard.deathStep);
        }
    }

    bool macroPlaying(PlayLayer* layer, PlayerObject* p1) {
        if (!macroUsable(layer)) {
            return false;
        }
        if (autoplay.macroByX) {
            return autoplay.macroIdx < autoplay.macro.size();
        }
        int now = macroNow(layer);
        bool gap = macroGapAt(now);
        if (gap != autoplay.macroInGap) {
            autoplay.macroInGap = gap;
            if (gap) {
                // test 82 (like Nova): the route starts from you holding the macro's own inputs and checks
                // them with the ghost; only where they'd die does it look for others (test 75 planned the
                // stretch from nothing, with half a second to do it)
                routeStart(layer, p1);
                if (route.active) {
                    int base = tickCount - autoplay.macroStepNow;
                    route.flips.clear();
                    route.groups.clear();
                    for (auto const& [m, down] : autoplay.macro) {
                        int t = base + m;
                        if (m >= autoplay.macroStepNow && t > tickCount) {
                            route.flips.push_back(t);
                            route.groups.push_back({ t, t });
                        }
                    }
                }
                say("autoplay: plans the stretch the macro dies in (from step {}), starting from the macro's own inputs", now);
            }
            else {
                // back to the macro: its button as it has it here
                size_t idx = 0;
                while (idx < autoplay.macro.size() && autoplay.macro[idx].first < now) {
                    ++idx;
                }
                autoplay.macroIdx = idx;
                autoplaySet(layer, idx > 0 && autoplay.macro[idx - 1].second);
                say("autoplay: back to the macro at step {}", now);
            }
        }
        return !gap && now < autoplay.macroEnd;
    }

    // the game's own button path (handleButton), as macro bots press
    void macroPress(PlayLayer* layer, bool down) {
        if (buf.appliedInput == down) {
            return;
        }
        buf.injecting = true;
        buf.appliedInput = down;
        layer->handleButton(down, 1, true);
        buf.injecting = false;
        ++autoplay.inputs;
        autoplay.attemptFlips.push_back({ autoplay.attemptTick, down });
        brainRecord(layer, down);
    }

    void macroApplyFix(PlayLayer* layer, PlayerObject* p1, int now);
    bool macroRecordAt(float x, float& y, float& r, bool second = false);
    bool macroPlaceAt(PlayLayer* layer, PlayerObject* p1, float x);
    // test 84: player 2's button in a 2-player level
    void macroPress2(PlayLayer* layer, bool down) {
        if (autoplay.held2 == down) {
            return;
        }
        buf.injecting = true;
        autoplay.held2 = down;
        layer->handleButton(down, 1, false);
        buf.injecting = false;
        ++autoplay.inputs;
    }

    // at the start of each game step, before the players move
    // alpha.26: after GJBaseGameLayer::processCommands, once a frame, as xdBot does (src/main.cpp,
    // handlePlaying): every input up to this frame, then every position record up to it (x, y, angle)
    void macroStepXd(PlayLayer* layer) {
        if (!autoplay.active || autoplay.layer != layer || autoplay.macro.empty() || layer->m_isPracticeMode || buf.simulating ||
            !macroUsable(layer) || layer->m_levelEndAnimationStarted) {
            return;
        }
        int frame = macroNow(layer);
        if (frame == autoplay.xdLastFrame && frame != 0) {
            return;
        }
        autoplay.xdLastFrame = frame;
        autoplay.macroStepNow = frame;
        auto* p1 = layer->m_player1;
        if (!p1) {
            return;
        }
        if (autoplay.macroSyncedFor != autoplay.attemptNo) {
            autoplay.macroSyncedFor = autoplay.attemptNo;
            autoplay.macroMidStart = !layer->m_startPosObject && p1->getPositionX() > 60.f;
            size_t idx = 0;
            while (idx < autoplay.macro.size() && autoplay.macro[idx].first < frame) {
                ++idx;
            }
            autoplay.macroIdx = idx;
            autoplay.macroIdx2 = 0;
            while (autoplay.macroIdx2 < autoplay.macroP2.size() && autoplay.macroP2[autoplay.macroIdx2].first < frame) {
                ++autoplay.macroIdx2;
            }
            autoplay.xdFixIdx = 0;
            while (autoplay.xdFixIdx < autoplay.macroFixes.size() && autoplay.macroFixes[autoplay.xdFixIdx].frame < frame) {
                ++autoplay.xdFixIdx;
            }
            autoplay.macroLogged = false;
            say("autoplay: playing the macro {} like xdBot from frame {}", autoplay.fromMacro, frame);
        }
        if (p1->m_isDead) {
            return;
        }
        while (autoplay.macroIdx < autoplay.macro.size() && frame >= autoplay.macro[autoplay.macroIdx].first) {
            macroPress(layer, autoplay.macro[autoplay.macroIdx].second);
            ++autoplay.macroIdx;
        }
        if (autoplay.macroTwoPlayer) {
            while (autoplay.macroIdx2 < autoplay.macroP2.size() && frame >= autoplay.macroP2[autoplay.macroIdx2].first) {
                macroPress2(layer, autoplay.macroP2[autoplay.macroIdx2].second);
                ++autoplay.macroIdx2;
            }
        }
        if (!macroFixesSetting) {
            return;
        }
        auto& fx = autoplay.macroFixes;
        auto* p2 = layer->m_player2;
        while (autoplay.xdFixIdx < fx.size() && frame >= fx[autoplay.xdFixIdx].frame) {
            auto const& f = fx[autoplay.xdFixIdx];
            if (f.x != 0.f && f.y != 0.f) {
                p1->setPosition({ f.x, f.y });
                ++autoplay.macroFixCount;
            }
            if (f.r != 0.f) {
                p1->setRotation(f.r);
            }
            if (layer->m_gameState.m_isDualMode && p2 && f.p2) {
                if (f.x2 != 0.f && f.y2 != 0.f) {
                    p2->setPosition({ f.x2, f.y2 });
                }
                if (f.r2 != 0.f) {
                    p2->setRotation(f.r2);
                }
            }
            ++autoplay.xdFixIdx;
        }
    }

    void macroStep(PlayLayer* layer) {
        if (!autoplay.active || autoplay.layer != layer || autoplay.macro.empty() || layer->m_isPracticeMode || buf.simulating) {
            return;
        }
        if (autoplay.macroXd) {
            return;  // alpha.26: after the game's commands (macroStepXd)
        }
        if (progressPerStep <= 0) {
            return;  // one more step to know how the counter moves
        }
        autoplay.macroStepNow = macroNow(layer);
        if (!macroUsable(layer)) {
            if (autoplay.macroSyncedFor != autoplay.attemptNo) {
                autoplay.macroSyncedFor = autoplay.attemptNo;
                say("autoplay: the macro {} has no position records, so it only plays from the level's start: autoplay plays this start position itself",
                    autoplay.fromMacro);
            }
            return;
        }
        auto* p1 = layer->m_player1;
        if (!p1 || p1->m_isDead || (autoplay.takeOver && tickCount < autoplay.userUntil)) {
            return;
        }
        int now = macroNow(layer);
        float px = p1->getPositionX();
        // the macro picks up where the attempt is: by step from the level's start, by x from a start pos
        if (autoplay.macroSyncedFor != autoplay.attemptNo) {
            autoplay.macroSyncedFor = autoplay.attemptNo;
            autoplay.macroMidStart = !layer->m_startPosObject && px > 60.f;
            autoplay.macroLastPx = -1.f;
            autoplay.fixPtr = 0;
            autoplay.macroNudged.clear();
            size_t idx = 0;
            while (idx < autoplay.macro.size() && (autoplay.macroByX ? autoplay.macroX[idx] <= px : autoplay.macro[idx].first < now)) {
                ++idx;
            }
            autoplay.macroIdx = idx;
            autoplay.macroLogged = false;
            macroPress(layer, idx > 0 && autoplay.macro[idx - 1].second);
            if (autoplay.macroTwoPlayer) {
                size_t i2 = 0;
                bool byX2 = autoplay.macroByX && autoplay.macroX2.size() == autoplay.macroP2.size();
                while (i2 < autoplay.macroP2.size() && (byX2 ? autoplay.macroX2[i2] <= px : autoplay.macroP2[i2].first < now)) {
                    ++i2;
                }
                autoplay.macroIdx2 = i2;
                autoplay.held2 = !(i2 > 0 && autoplay.macroP2[i2 - 1].second);  // so the next line presses it either way
                macroPress2(layer, i2 > 0 && autoplay.macroP2[i2 - 1].second);
            }
            say("autoplay: playing the macro {} (it comes first) from {}", autoplay.fromMacro,
                autoplay.macroByX ? fmt::format("x {:.0f}", px) : fmt::format("step {}", now));
        }
        if (!autoplay.macroByX && (now >= autoplay.macroEnd || macroGapAt(now))) {
            return;
        }
        if (!autoplay.macroByX && autoplay.macroInGap) {
            return;  // leaving a gap is handled once a step in macroPlaying
        }
        // alpha.10: played by position an input goes in on the step nearest its x (not the first step
        // past it), and you're put exactly where the bot was when it pressed: Grief's mini wave let go
        // up to a step late and peaked 2.6 units higher than the bot, into a spike (1.7%)
        float dx = autoplay.macroLastPx >= 0.f ? px - autoplay.macroLastPx : 0.f;
        autoplay.macroLastPx = px;
        if (dx < 0.f || dx > 8.f) {
            dx = 0.f;
        }
        float ahead = autoplay.macroForceX ? dx * 0.5f : 0.f;
        while (autoplay.macroIdx < autoplay.macro.size() &&
               (autoplay.macroByX ? autoplay.macroX[autoplay.macroIdx] <= px + ahead : autoplay.macro[autoplay.macroIdx].first <= now)) {
            if (!autoplay.macroLogged) {
                autoplay.macroLogged = true;
                say("macro: an input for step {} went in at step {} (x {:.1f})", autoplay.macro[autoplay.macroIdx].first, now, px);
            }
            if (autoplay.macroForceX && macroFixesSetting && dx > 0.f) {
                float mx = autoplay.macroX[autoplay.macroIdx];
                if (std::abs(mx - px) <= dx && macroPlaceAt(layer, p1, mx)) {
                    px = mx;
                }
            }
            macroPress(layer, autoplay.macro[autoplay.macroIdx].second);
            ++autoplay.macroIdx;
        }
        if (autoplay.macroTwoPlayer) {
            bool byX = autoplay.macroByX && autoplay.macroX2.size() == autoplay.macroP2.size();
            while (autoplay.macroIdx2 < autoplay.macroP2.size() &&
                   (byX ? autoplay.macroX2[autoplay.macroIdx2] <= px + ahead : autoplay.macroP2[autoplay.macroIdx2].first <= now)) {
                // alpha.11: as with player 1's list: you're put on the bot's spot as it presses (Grief's
                // clicks are all in this list)
                if (byX && autoplay.macroForceX && macroFixesSetting && dx > 0.f) {
                    float mx = autoplay.macroX2[autoplay.macroIdx2];
                    if (std::abs(mx - px) <= dx && macroPlaceAt(layer, p1, mx)) {
                        px = mx;
                    }
                }
                macroPress2(layer, autoplay.macroP2[autoplay.macroIdx2].second);
                ++autoplay.macroIdx2;
            }
        }
        // alpha.13: the nudge at a spot it keeps dying at; alpha.15: after the presses and just before
        // the spot (10 units): alpha.14 nudged 25 before, and the press after it snapped you back
        if (autoplay.macroForceX && dx > 0.f && !autoplay.macroNudges.empty()) {
            for (auto const& [k, n] : autoplay.macroNudges) {
                if (n > 0 && n <= 3 && px >= k - 10.f && px < k - 2.f && !autoplay.macroNudged.contains(k)) {
                    autoplay.macroNudged.insert(k);
                    float nx = px + dx * MACRO_NUDGE[n];
                    if (macroPlaceAt(layer, p1, nx)) {
                        say("macro: moved {:.2f} units along the bot's path at x {:.1f} (before the spot at x {})", nx - px, px, k);
                        px = nx;
                    }
                    else {
                        say("macro: couldn't move you along the bot's path at x {:.1f} (no record there)", px);
                    }
                }
            }
        }
        macroApplyFix(layer, p1, now);
    }

    // test 89 (as xdBot plays its macros): the bot's position record nearest where you are (by x, the
    // part that doesn't drift) puts you back on the macro's height and angle when you're slightly off,
    // so small physics differences don't add up into a death
    // alpha.10: the bot's height and angle at exactly this x, between its two records around it
    // (the nearest record alone was up to half a record off; with a 360 TPS macro at 240 that's enough
    // for Grief's mini wave to graze a spike)
    bool macroRecordAt(float x, float& y, float& r, bool second) {
        auto& fx = autoplay.macroFixes;
        if (fx.size() < 2) {
            return false;
        }
        if (autoplay.fixPtr >= fx.size() || fx[autoplay.fixPtr].x > x + 50.f) {
            autoplay.fixPtr = 0;
        }
        while (autoplay.fixPtr + 1 < fx.size() && fx[autoplay.fixPtr + 1].x <= x) {
            ++autoplay.fixPtr;
        }
        auto const& a = fx[autoplay.fixPtr];
        // alpha.14: player 2's record too (dual parts)
        auto ya = [&](MacroFix const& f) { return second ? f.y2 : f.y; };
        auto ra = [&](MacroFix const& f) { return second ? f.r2 : f.r; };
        if (second && !a.p2) {
            return false;
        }
        if (autoplay.fixPtr + 1 >= fx.size()) {
            y = ya(a);
            r = ra(a);
            return std::abs(a.x - x) <= 2.5f;
        }
        auto const& b = fx[autoplay.fixPtr + 1];
        float span = b.x - a.x;
        if (x < a.x - 2.5f || span <= 0.f || span > 5.f || (second && !b.p2)) {
            if (std::abs(a.x - x) > 2.5f) {
                return false;
            }
            y = ya(a);
            r = ra(a);
            return true;
        }
        float t = std::clamp((x - a.x) / span, 0.f, 1.f);
        y = ya(a) + (ya(b) - ya(a)) * t;
        float dr = std::remainder(ra(b) - ra(a), 360.f);
        r = ra(a) + dr * t;
        return true;
    }

    // alpha.14: you (and player 2 in a dual part) put on the bot's spot at this x. Alpha.13 left dual
    // parts out, and Grief's 36.1% is one: the nudges never happened
    bool macroPlaceAt(PlayLayer* layer, PlayerObject* p1, float x) {
        float y, r;
        if (!macroRecordAt(x, y, r) || std::abs(y - p1->getPositionY()) > 20.f) {
            return false;
        }
        float shift = x - p1->getPositionX();
        p1->setPosition({ x, y });
        p1->setRotation(r);
        auto* p2 = layer->m_player2;
        if (layer->m_gameState.m_isDualMode && p2 && !p2->m_isDead) {
            float y2, r2;
            if (macroRecordAt(x, y2, r2, true) && std::abs(y2 - p2->getPositionY()) <= 20.f) {
                p2->setPosition({ p2->getPositionX() + shift, y2 });
                p2->setRotation(r2);
            }
            else {
                p2->setPositionX(p2->getPositionX() + shift);
            }
        }
        return true;
    }

    void macroApplyFix(PlayLayer* layer, PlayerObject* p1, int now) {
        if (autoplay.macroFixes.empty() || !macroFixesSetting) {
            return;
        }
        auto& fx = autoplay.macroFixes;
        float px = p1->getPositionX();
        MacroFix const* best = nullptr;
        bool dualNow = layer->m_gameState.m_isDualMode && layer->m_player2 && !layer->m_player2->m_isDead;
        // v3.1.1: a brain run's records (every 3 steps and at each click, same TPS): the bot's height
        // between the two records around your x, near this step
        if (autoplay.macroIsBrain) {
            auto it = std::lower_bound(fx.begin(), fx.end(), now - 8, [](MacroFix const& f, int v) { return f.frame < v; });
            for (; it != fx.end() && std::next(it) != fx.end() && it->frame <= now + 8; ++it) {
                auto const& a = *it;
                auto const& b = *std::next(it);
                if (a.x <= px && px <= b.x && b.x - a.x < 12.f && b.frame - a.frame <= 4) {
                    float t = b.x > a.x ? (px - a.x) / (b.x - a.x) : 0.f;
                    auto put = [&](PlayerObject* p, float ya, float yb, float ra, float rb) {
                        float y = ya + (yb - ya) * t;
                        float dy = y - p->getPositionY();
                        if (std::abs(dy) < 0.01f || std::abs(dy) > 20.f) {
                            return;
                        }
                        p->setPositionY(y);
                        p->setRotation(ra + std::remainder(rb - ra, 360.f) * t);
                        ++autoplay.macroFixCount;
                        autoplay.macroFixMax = std::max(autoplay.macroFixMax, std::abs(dy));
                    };
                    put(p1, a.y, b.y, a.r, b.r);
                    if (dualNow && a.p2 && b.p2) {
                        put(layer->m_player2, a.y2, b.y2, a.r2, b.r2);
                    }
                    break;
                }
            }
            return;
        }
        if (autoplay.macroForceX) {
            float y, r;
            if (macroRecordAt(px, y, r)) {
                float dy = y - p1->getPositionY();
                if (std::abs(dy) >= 0.01f && std::abs(dy) <= 60.f) {
                    p1->setPositionY(y);
                    p1->setRotation(r);
                    ++autoplay.macroFixCount;
                    autoplay.macroFixMax = std::max(autoplay.macroFixMax, std::abs(dy));
                }
            }
            // alpha.14: player 2 in a dual part too, at the same x
            if (dualNow && macroRecordAt(px, y, r, true)) {
                auto* p2 = layer->m_player2;
                float dy = y - p2->getPositionY();
                if (std::abs(dy) >= 0.01f && std::abs(dy) <= 60.f) {
                    p2->setPositionY(y);
                    p2->setRotation(r);
                }
            }
            return;
        }
        if (autoplay.macroForceX) {
            // v3.1.1: by x (its frames are another TPS's): a pointer that moves along with you
            if (autoplay.fixPtr >= fx.size() || fx[autoplay.fixPtr].x > px + 50.f) {
                autoplay.fixPtr = 0;
            }
            while (autoplay.fixPtr + 1 < fx.size() && fx[autoplay.fixPtr + 1].x <= px) {
                ++autoplay.fixPtr;
            }
            for (size_t i = autoplay.fixPtr; i < fx.size() && i < autoplay.fixPtr + 3; ++i) {
                if (!best || std::abs(fx[i].x - px) < std::abs(best->x - px)) {
                    best = &fx[i];
                }
            }
        }
        else {
            auto it = std::lower_bound(fx.begin(), fx.end(), now - 3, [](MacroFix const& f, int v) { return f.frame < v; });
            for (; it != fx.end() && it->frame <= now + 2; ++it) {
                if (!best || std::abs(it->x - px) < std::abs(best->x - px)) {
                    best = &*it;
                }
            }
        }
        if (!best || std::abs(best->x - px) > 2.5f) {
            return;  // no record here, or you're somewhere else (a teleport): leave it
        }
        // v3.1.1: never into a block or a spike (a 6-unit fix pushed Penumbral's wave into the ceiling:
        // a death with no object). The player's box at the new height is checked against what's there.
        // alpha.21: only a fix that puts you deep inside a block (4 units) or into a spike's hitbox is left
        // out. Alpha.4 counted touching too, so a cube on the ground or riding a block lost its fixes
        // (Heliopolis: 93 left out an attempt, dead at 7.1%; v3.1.0, with no check, finished it)
        auto blocked = [&](PlayerObject* p, float dy) {
            auto full = p->getObjectRect();
            full.origin.y += dy;
            auto r = full;
            r.origin.x += 4.f;
            r.origin.y += 4.f;
            r.size.width = std::max(1.f, r.size.width - 8.f);
            r.size.height = std::max(1.f, r.size.height - 8.f);
            int b = static_cast<int>(std::floor(p->getPositionX() / 64.f));
            for (int k = b - 1; k <= b + 1; ++k) {
                auto it = buf.objIndex.find(k);
                if (it == buf.objIndex.end()) {
                    continue;
                }
                for (auto* o : it->second) {
                    auto t = o->m_objectType;
                    if (o->m_isDisabled || o->m_isDisabled2) {
                        continue;
                    }
                    if (t == GameObjectType::Solid && o->getObjectRect().intersectsRect(r)) {
                        return true;
                    }
                    if ((t == GameObjectType::Hazard || t == GameObjectType::AnimatedHazard) && o->getObjectRect().intersectsRect(full)) {
                        return true;
                    }
                }
            }
            return false;
        };
        // alpha.25: as xdBot plays its macros: you're put on the record's spot, x and y (the x only when
        // it's close, so a teleport isn't undone), with no check against what's there. Alpha.4 left out
        // records that touched a spike's box in this game, and those were the ones near spikes: Society
        // (2, 14 left out) and Heliopolis (34) died there; v3.1.0, with no check, finished Heliopolis
        auto fix = [&](PlayerObject* p, float x, float y, float r) {
            float dy = y - p->getPositionY();
            float dx = x - p->getPositionX();
            if ((std::abs(dy) < 0.01f && std::abs(dx) < 0.01f) || std::abs(dy) > (autoplay.macroForceX ? 60.f : 20.f)) {
                return;
            }
            if (!autoplay.macroForceX && std::abs(dx) <= 2.5f) {
                p->setPosition({ x, y });
            }
            else {
                p->setPositionY(y);
            }
            p->setRotation(r);
            ++autoplay.macroFixCount;
            autoplay.macroFixMax = std::max(autoplay.macroFixMax, std::abs(dy));
        };
        (void)blocked;
        float shiftX = std::abs(best->x - p1->getPositionX()) <= 2.5f ? best->x - p1->getPositionX() : 0.f;
        fix(p1, best->x, best->y, best->r);
        if (best->p2 && layer->m_gameState.m_isDualMode && layer->m_player2 && !layer->m_player2->m_isDead) {
            auto* p2 = layer->m_player2;
            fix(p2, p2->getPositionX() + shiftX, best->y2, best->r2);
        }
    }

    void autoplayTick(PlayLayer* layer, PlayerObject* p1) {
        if (!autoplay.active || autoplay.layer != layer || p1->m_isDead || !buf.ghost1 || buf.owner != layer) {
            return;
        }
        measureProgress(layer);  // test 74: once a physics step
        // v3.1.1: the run's position every 3 steps (for the global brain)
        {
            int step = static_cast<int>(layer->m_gameState.m_currentProgress) / std::max(1, progressPerStepNow());
            if (step % 3 == 0) {
                brainRecordPos(layer, step);
            }
        }
        // Take Over: your clicks go first; the bot plans again once you've stopped for a moment
        if (autoplay.takeOver && tickCount < autoplay.userUntil) {
            autoplay.plan.clear();
            autoplay.verifyAt = -1;
            return;
        }
        resetPending();
        int at = autoplay.attemptTick++;
        if (at % trailEvery() == 0 && static_cast<size_t>(at / trailEvery()) == autoplay.attemptTrail.size()) {
            autoplay.attemptTrail.push_back(p1->getPosition());
        }
        // what it learned in earlier attempts: replayed exactly, no searching
        // (not in an attempt autoplay was started in the middle of: the inputs are from the start)
        // v3.0 test 40: not while the route plans (it replayed the inputs that led into a dead end
        // right up to it, so the route had no room: Stereo Madness 60%, 3 deaths on the same tick).
        // Only a whole level learned to the end is replayed.
        // test 70: a macro: played by the game's step counter from the start of the attempt, the way
        // bots play it, up to where it keeps dying (then the route plans from there)
        // test 72: the macro is pressed at the start of the game's step (macroStep, from
        // GJBaseGameLayer::processCommands) the way bots play macros; here autoplay just doesn't plan
        // while the macro plays
        if (macroPlaying(layer, p1)) {
            macroGuard(layer, p1);  // v3.1.1
            return;
        }
        bool replayOk = autoplay.macro.empty();  // test 43: back on, up to 3 s before the last death (see autoplayDied); test 70: not with a macro
        if (replayOk && !layer->m_isPracticeMode && !autoplay.userTouched && at < autoplay.knownUntil) {
            while (autoplay.replayIdx < autoplay.known.size() && autoplay.known[autoplay.replayIdx].first <= at) {
                if (autoplay.known[autoplay.replayIdx].first == at) {
                    autoplaySet(layer, autoplay.known[autoplay.replayIdx].second);
                }
                ++autoplay.replayIdx;
            }
            return;
        }
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        // v3.0 test 27: the long route (not in dual parts: the short planner does those)
        if (!dual && routeTick(layer, p1, at)) {
            return;
        }
        if (dual && route.active) {
            routeReset();
        }
        auto* p2 = dual ? layer->m_player2 : nullptr;
        bool holdMode = p1->m_isDart || p1->m_isShip || (p2 && (p2->m_isDart || p2->m_isShip));
        // v3.0 test 17: the plan reaches 1.5 s ahead (300 ticks flying, 360 on the ground) and is
        // extended at its far end every frame. A hard part is planned for while it's still far
        // away (dozens of frames of search instead of one or two), and the next few ticks are
        // already settled, so nothing is decided at the last moment.
        bool flyer = isFlying(p1) || (p2 && isFlying(p2));
        PlanCtx c { layer, p1, p2, dual, st(flyer ? 300 : 360), buf.appliedInput, holdMode };
        c.at = at;
        c.banned = layer->m_isPracticeMode ? nullptr : &autoplay.banned;

        // follow the plan: flips due now (the queued plans were built before it, so they go)
        while (!autoplay.plan.empty() && autoplay.plan.front() <= tickCount) {
            autoplay.plan.erase(autoplay.plan.begin());
            autoplayFlip(layer);
            clearQueue();
        }
        c.held0 = buf.appliedInput;
        if (tickCount < autoplay.verifyAt) {
            return;
        }
        unsigned frame = CCDirector::get()->getTotalFrames();
        if (frame != autoplay.frame) {
            autoplay.frame = frame;
            autoplay.frameMs = 0.0;
        }
        // v3.0 test 17: about 45% of a frame for planning (so the frame rate holds at any FPS),
        // at most 8 ms on PC and 5 ms on phones
        double frameMs = std::max(1.0, CCDirector::get()->getDeltaTime() * 1000.0);
#ifdef GEODE_IS_MOBILE
        double frameBudget = std::clamp(frameMs * 0.45, 2.0, 5.0);
#else
        double frameBudget = std::clamp(frameMs * 0.45, 2.0, 8.0);
#endif
        if (at < st(6)) {
            frameBudget *= 3.0;  // the first ticks of an attempt or a respawn: plan properly at once
        }
        double left = frameBudget - autoplay.frameMs;
        if (autoplay.generating) {
            left = 3.0;  // test 26: short looks while it's safe, long ones only near a crash (below)
        }
        if (left < 0.25) {
            return;  // this frame's time is used up: keep following the plan, look again next frame
        }
        autoplay.searchStart = std::chrono::steady_clock::now();
        autoplay.searchCap = left;

        float savedStep = buf.firstStep;
        buf.firstStep = 1.f;  // autoplay acts at the start of a tick: the ghost's first step is whole
        buf.fullHorizon = true;
        std::vector<int> rel;
        for (int t : autoplay.plan) {
            rel.push_back(t - tickCount);
        }
        bool seeded = false;
        if (rel.empty() && c.held0 && !c.holdMode) {
            rel.push_back(0);  // outside wave / ship, holding means jumping again and again: let go
            seeded = true;
        }
        autoplay.sims = 0;
        int survived = simulatePlan(c, rel);
        bool changed = seeded;
        if (survived < st(30)) {
            // a crash is close: this frame may take longer (a tiny hitch beats a death)
            autoplay.searchCap = std::max(autoplay.searchCap, autoplay.generating ? 40.0 : frameBudget * 2.0);
        }
        if (survived >= c.horizon) {
            autoplay.stuck = 0;
        }
        else {
            // v3.0 test 20: work through the queue of plans, carrying on from last frame
            std::vector<int> curAbs;
            for (int t : rel) {
                curAbs.push_back(tickCount + t);
            }
            if (autoplay.queue.empty()) {
                autoplay.seen.clear();
                autoplay.seen.insert(curAbs);
                simulatePlan(c, rel);  // for the orbs it touches
                auto orbs = buf.orbTouches;
                enqueueChildren(c, curAbs, survived, orbs);
                autoplay.queueBase = tickCount;
            }
            int startLen = survived;
            while (!autoplay.queue.empty() && !planOutOfTime() && survived < c.horizon) {
                std::pop_heap(autoplay.queue.begin(), autoplay.queue.end());
                auto item = std::move(autoplay.queue.back());
                autoplay.queue.pop_back();
                std::vector<int> r;
                bool stale = false;
                for (int t : item.plan) {
                    stale = stale || t < tickCount;
                    r.push_back(t - tickCount);
                }
                if (stale) {
                    continue;
                }
                int len = simulatePlan(c, r);
                auto orbs = buf.orbTouches;
                if (len > item.score && !item.plan.empty()) {
                    // the newest press: the first flip added after the parent (a tap adds two)
                    int pressIndex = static_cast<int>(item.plan.size()) - 1;
                    if (pressIndex > 0 && !c.holdMode) {
                        bool tapRelease = (c.held0 != (pressIndex % 2 == 1)) && item.plan[pressIndex] - item.plan[pressIndex - 1] <= st(10);
                        if (tapRelease) {
                            --pressIndex;
                        }
                    }
                    enqueueNeighbours(c, item.plan, len, pressIndex);
                }
                if (len > survived) {
                    // only a plan that really lasts longer replaces the current one (v3.0 test 16
                    // also switched to equally bad plans: the wave turned for no reason)
                    rel = r;
                    survived = len;
                    changed = true;
                }
                if (len < c.horizon) {
                    enqueueChildren(c, item.plan, len, orbs);
                }
            }
            bool timedOut = planOutOfTime();
            if (survived > startLen) {
                autoplay.stuck = 0;
            }
            else if (autoplay.queue.empty() && (!timedOut || ++autoplay.stuck >= 3)) {
                // nothing better from here: take back the last flip that isn't about to happen, mark
                // it as failed there, and look for another way from the shorter plan
                autoplay.stuck = 0;
                for (size_t i = rel.size(); i-- > 0;) {
                    if (rel[i] > st(12)) {
                        if (c.banned) {
                            autoplay.banned.insert(at + rel[i]);
                        }
                        if (autoplay.reports < 8) {
                            ++autoplay.reports;
                            say("autoplay backs up at tick {} ({}): drops the flip at tick {} (plan lasted {} of {})", at,
                                MODE_NAMES[modeIndex(p1, p2)], at + rel[i], survived, c.horizon);
                        }
                        rel.resize(i);
                        changed = true;
                        survived = simulatePlan(c, rel);
                        clearQueue();
                        break;
                    }
                }
            }
        }
        // v3.0 test 18: when the plan still crashes soon, what kills the ghost (logged at a death)
        if (survived < c.horizon && survived < st(90)) {
            buf.captureKiller = true;
            buf.killerSeen = false;
            buf.baseTouchedDown = false;
            buf.baseEscape = -1;
            simulatePlan(c, rel);
            buf.captureKiller = false;
            if (buf.killerSeen) {
                autoplay.killer = fmt::format("ghost hit object {} (type {}{}{}) at x {:.0f} y {:.0f} when at x {:.0f} y {:.0f}", buf.killerId,
                    buf.killerType, buf.killerNoTouch ? ", no-touch" : "", buf.killerDisabled ? ", disabled" : "", buf.killerRect.getMidX(),
                    buf.killerRect.getMidY(), buf.ghostDeathRect.getMidX(), buf.ghostDeathRect.getMidY());
            }
            else {
                autoplay.killer = "ghost didn't hit an object (fell out of the level, or stopped)";
            }
        }
        else {
            autoplay.killer = "ghost thought this was safe";
        }
        buf.fullHorizon = false;
        buf.firstStep = savedStep;
        sweepGhostLayer();
        autoplay.frameMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - autoplay.searchStart).count();
        if (changed) {
            autoplay.plan.clear();
            for (int t : rel) {
                autoplay.plan.push_back(tickCount + t);
            }
            // flips due right now
            while (!autoplay.plan.empty() && autoplay.plan.front() <= tickCount) {
                autoplay.plan.erase(autoplay.plan.begin());
                autoplayFlip(layer);
            }
        }
        autoplay.planSafeUntil = at + survived;
        // a full plan is re-checked every few ticks; one that's still short keeps being worked on
        // (within the frame's time)
        autoplay.verifyAt = tickCount + (survived >= c.horizon ? st(8) : 1);
    }

