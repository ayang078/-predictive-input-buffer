// part: hooks_level.inc - Hooks: end screen, pause menu, mod load, PlayLayer, editor, streak, effect objects, game objects, orbs.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).

class $modify(BufEndLevelLayer, EndLevelLayer) {
    void customSetup() {
        EndLevelLayer::customSetup();
        benchFinish();  // a completed run is the best recording there is
        benchFlush();
        endAttempt();
    }
};

// v2.94: the pause menu has a button for the menu again (v2.92 had dropped it, so on phones,
// with no menu key, there was no way to open it inside a level)
// v2.99.4: the pause menu button is added by one function, from two places. On iOS the game
// builds the pause menu with its setup inlined, so the customSetup hook alone never ran there;
// PlayLayer::pauseGame (below) adds it after the pause menu is shown. Never added twice.
static void addPauseButton(CCNode* pause) {
    if (!pause || pause->getChildByID("click-before-frames-menu"_spr)) {
        return;
    }
    // v3.0: can be switched off in the menu's Settings (the menu key still opens it)
    if (!Mod::get()->getSavedValue<bool>("pause-button", false)) {  // v4.9.1: off unless turned on in Tools
        return;
    }
    // test 91: the CBF icon (was a heart on a purple circle)
    auto* sprite = cbfIcon(42.f);
    if (!sprite) {
        return;
    }
    auto* button = CCMenuItemExt::createSpriteExtra(sprite, [](CCMenuItemSpriteExtra*) {
        BufferMenu::open();
    });
    button->setID("click-before-frames-button"_spr);
    auto* menu = CCMenu::create();
    menu->addChild(button);
    auto win = CCDirector::get()->getWinSize();
    menu->setPosition({ win.width - 40.f, 40.f });
    menu->setID("click-before-frames-menu"_spr);
    pause->addChild(menu, 10);
}

class $modify(BufPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        addPauseButton(this);
    }
};

// v2.99.1: startup checkpoints in the Geode log (each written once), to find where a phone
// that crashes on start stops
#define CBF_STEP(name)                                  \
    do {                                                \
        static bool cbfStepDone = false;                \
        if (!cbfStepDone) {                             \
            cbfStepDone = true;                         \
            geode::log::info("startup step: {}", name); \
        }                                               \
    } while (false)

$on_mod(Loaded) {
    CBF_STEP("loaded: reading settings");
    buf.console = cbfSetting<bool>("debug-console");
    buf.showPath = cbfSetting<bool>("show-path");
    recoverGlobals();
    // v2.58: low latency is switched on for everyone once (it can still be turned off), and
    // the stage you picked last comes back, the same in every level.
    if (!Mod::get()->getSavedValue<bool>("low-latency-v258", false)) {
        if (Mod::get()->hasSetting("low-latency")) Mod::get()->setSettingValue<bool>("low-latency", true);
        Mod::get()->setSavedValue("low-latency-v258", true);
    }
    buf.stage = std::clamp(Mod::get()->getSavedValue<int>("stage", buf.stage), 0, STAGE_COUNT - 1);
    // v2.62: per-level settings off (switched off once): every level uses the same switches
    if (!Mod::get()->getSavedValue<bool>("per-level-v262", false)) {
        if (Mod::get()->hasSetting("per-level-settings")) Mod::get()->setSettingValue<bool>("per-level-settings", false);
        Mod::get()->setSavedValue("per-level-v262", true);
    }
    CBF_STEP("loaded: settings read, applying stage");
    readSettings();
    applyStage();
    CBF_STEP("loaded: stage applied");
#ifdef GEODE_IS_WINDOWS
    if (buf.console) {
        AllocConsole();
        FILE* out = nullptr;
        freopen_s(&out, "CONOUT$", "w", stdout);
        SetConsoleTitleA("Click Before Frames - Live Console");
    }
#endif
    if (Loader::get()->isModLoaded("syzzi.click_between_frames")) {
        say("Click Between Frames detected: mid-tick sync {}", buf.cbfSync ? "on" : "off");
        cbfRestore();  // test 78: if the game closed while a macro had it off
    }
    if (Loader::get()->isModLoaded("square3ang.cbfextrapolate")) {
        say("CBF Extrapolate detected: visual only, predictions unaffected");
    }
    say("Click Before Frames v3.0 loaded. Stage key cycles: 0.5f -> 1f -> 2f -> 4f -> 6f -> 8f -> custom -> off");
}

class $modify(BufPlayLayer, PlayLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("PlayLayer::destroyPlayer", HOOK_PRIORITY);
        (void)self.setHookPriority("PlayLayer::playEndAnimationToPos", HOOK_PRIORITY);
    }

    // v4.27: a forecast going through a gravity portal, pad or orb showed its lines on your screen, and left their
    // sprites behind in the level
    void playGravityEffect(bool flip) {
        if (!buf.simulating) {
            PlayLayer::playGravityEffect(flip);
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // (v3.0 test 9: the game "kills" you with its hidden anticheat spike in the first ticks of
        // every attempt; that isn't a death, and it made autoplay learn nothing)
        // test 76: player 2 dying in a dual part is a death too (tests 27-75 didn't see it: no log, and a
        // macro that died there was never planned around)
        bool p2Dual = player == m_player2 && m_gameState.m_isDualMode && m_player1 && !m_player1->m_isDead;
        if (autoplay.active && !buf.simulating && (player == m_player1 || p2Dual) && !player->m_isDead && object != m_anticheatSpike &&
            !autoplay.diedThisAttempt) {
            int at = autoplay.attemptTick;
            bool replaying = !m_isPracticeMode && autoplay.knownUntil > 0 && at <= autoplay.knownUntil;
            bool expected = autoplay.planSafeUntil > at + 2;
            say("autoplay died at {:.1f}% as {} (tick {}): {}", getCurrentPercent(), MODE_NAMES[modeIndex(m_player1, m_gameState.m_isDualMode ? m_player2 : nullptr)], at,
                replaying ? "while replaying what it learned (the replay went differently)"
                          : expected ? fmt::format("the ghost expected to survive {} more ticks (prediction was wrong here)",
                                           autoplay.planSafeUntil - at)
                                     : "no safe route was found in time (search)");
            // v3.0 test 18: what killed you, next to what the ghost thought would
            say("  you hit object {} (type {}) at x {:.0f} y {:.0f} when at x {:.0f} y {:.0f} | {}", object ? object->m_objectID : 0,
                object ? static_cast<int>(object->m_objectType) : -1, object ? object->getPositionX() : 0.f, object ? object->getPositionY() : 0.f,
                player->getPositionX(), player->getPositionY(), autoplay.killer.empty() ? "no ghost report" : autoplay.killer);
            if (p2Dual) {
                say("  (that was player 2, in a dual part)");
            }
            // alpha.24: what the object is: moved from where the level puts it, which groups, high
            // detail, hidden (Heliopolis: two bots passed this exact spot; here the spike kills)
            if (object) {
                std::string groups;
                if (object->m_groups) {
                    for (int g = 0; g < std::min<int>(object->m_groupCount, 10); ++g) {
                        if ((*object->m_groups)[g] > 0) {
                            groups += fmt::format("{}{}", groups.empty() ? "" : ",", (*object->m_groups)[g]);
                        }
                    }
                }
                say("  the object: placed at x {:.0f} y {:.0f} (now {:.0f},{:.0f}), groups [{}], high detail {}, hidden {}, group off {}, visible {}, opacity {}",
                    object->m_startPosition.x, object->m_startPosition.y, object->getPositionX(), object->getPositionY(), groups,
                    object->m_isHighDetail, object->m_isHide, object->m_isGroupDisabled, object->isVisible(), static_cast<int>(object->getOpacity()));
            }
            if (route.active) {
                say("  route: planned {} ticks past you{}; {} tests so far, {:.2f} ms each", route.end - tickCount,
                    route.stuck ? " (stuck)"
                    : route.sprinting ? fmt::format(" (looking for a way past tick {}: at {}, down to {}{})", route.death - route.origin,
                                            route.cand - route.origin, route.lower - route.origin, route.fine ? ", tick by tick" : "")
                                      : "",
                    routeSimCount, routeSimCount ? routeSimMs / routeSimCount : 0.0);
                say("  off-screen objects the route's ghost was given: {} ({} of them after the check)", buf.offscreenAdded,
                    buf.offscreenFallback);
            }
            // v3.0 test 26: the ghost didn't see what killed you: where you died is avoided from now on
            if (expected && !replaying) {
                auto r = player->getObjectRect();
                float w = r.size.width * 0.6f, h = r.size.height * 0.6f;
                // (test 59 also marked what killed you and grew a spot you died at again: in
                // Aquamarine's 48% wave two grown marks closed the gap between them, and every route
                // there was "stuck". Test 60: back to the spot where you died only)
                buf.autoDangers.push_back(CCRect(r.getMidX() - w / 2.f, r.getMidY() - h / 2.f, w, h));
                say("  the ghost didn't see this: the spot is marked, autoplay keeps out of it ({} marked)", buf.autoDangers.size());
            }
            autoplay.diedThisAttempt = true;
        }
        if (buf.simulating && isGhost(player)) {
            buf.ghostDied = true;
            wokeHits += object && buf.simOn.contains(object) ? 1 : 0;  // v4.29
            // v2.30 diagnostics: remember the first thing that kills the press-now ghost
            if (buf.captureKiller && !buf.killerSeen) {
                buf.killerSeen = true;
                buf.killerTick = buf.simTick;
                buf.ghostDeathRect = player->getObjectRect();
                buf.killerGhost2 = player == buf.ghost2;
                buf.killerObj = object;
                if (object) {
                    buf.killerId = object->m_objectID;
                    buf.killerType = static_cast<int>(object->m_objectType);
                    buf.killerNoTouch = object->m_isNoTouch;
                    buf.killerDisabled = object->m_isDisabled;
                    buf.killerRect = object->getObjectRect();
                }
                else {
                    buf.killerId = 0;
                    buf.killerType = -1;
                }
            }
            return;
        }
        // v2.34: let the game (and noclip / other mods) decide first, and only reset if you
        // really died. With noclip this is called every tick you're inside a spike; resetting
        // before it marked the button released each tick, the next tick pressed it again to
        // match you, and a held button turned into 100-200 clicks a second.
        bool wasDead = player && player->m_isDead;
        if (player && !buf.simulating && lateHoldDeath(this, player, object)) {
            return;  // v4.23 Late clicks: your click may be just coming
        }
        lateLag = player && lateGrace.active && !player->m_isDead ? std::max(0, tickCount - lateGrace.tick) : 0;
        PlayLayer::destroyPlayer(player, object);
        if (!player || wasDead || !player->m_isDead) {
            return;
        }
        ModWork work;  // v4.22
        wall.dead = true;
        wall.diedAt = WallClock::now();
        wall.worst = wall.worstMod = 0.0;
        wall.wait = -1.0;
        wall.reportTick = -1;
        // v2.84: if the game still has the button down (a delayed release that hadn't fired
        // yet, or an auto press), let go now. Dropping the queue alone left the game holding,
        // so the next attempt started with the icon holding by itself until you clicked.
        // If you really are still holding, it's pressed again once the attempt starts.
        if (buf.appliedInput && buf.owner == this) {
            sendButton(this, false);
        }
        resetPending();
        buf.appliedInput = false;
        buf.autoReleased = false;
        buf.autoClicked = false;
        buf.waveRescued = false;
        buf.rapid = 0;
        forgetPress();
        fullDeath(this, player, object);  // v4.7 (before the forecast check's own line)
        memoryDeath();
        trustDeath(noteKillSpot(player, object));  // v4.29: with what killed you
        if (buf.leftAlone && buf.sinceInput <= st(90)) {
            leftAloneDeath(buf.leftAloneX);  // v4.18
        }
        // v4.17: forgotten only after trustDeath judged them. They were cleared a few lines before it,
        // so "you died after a held-back click" (v4.13 / v4.14) never fired once in any log.
        lateClickDeath();  // v4.23
        turnMemory.died(buf.sinceInput);  // v4.28
        orbMemory.died();                 // v4.29
        glideReset(this);  // v4.26
        lateForget();
        saveWatch.active = false;  // v4.13
        autoWatch.active = false;
        clearSaveMarks();  // v4.14
        logCheck.active = false;  // v4.14: also without the full log (it runs either way now)
        benchFinish();
        refreshHeatmap();
        endAttempt();
        finishDrift(" (died)");
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {  // 2.2091 dropped useReplay
        // v2.99.6: the last level was replaced without being quit (seen with Versus, which
        // opens levels on its own). Its nodes are already freed, and the new level can even
        // be created at the same address, so `buf.owner == this` matched during loading and
        // resetLevel touched the old level's freed nodes (crash reading 0xFFFFFFFFFFFFFFFF).
        // Forget all of it before the game starts loading, without touching any of it.
        if (buf.owner) {
            forgetLeftLevel();
        }
        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }
        dropGhosts();
        readSettings();
        applyStage();
        exportLines.clear();
        logClock = 0;
        // v4.15: the clock restarts, so a wave rescue from an earlier level would look like it was
        // made just now (negative age): every death counted as "after a WAVE RESCUE" (Tidal: 0
        // turns, 57 deaths "after" one) and rescues were blocked
        buf.waveRescueClock = -100000;
        buf.waveRescued = false;
        moversBuilt = -1;      // v4.8
        buf.tickCostUs = 0.0;  // v4.8
        fullOpen(this);  // v4.7
        loadMemory(level);
        if (statsKey != memoryKey) {
            statsKey = memoryKey;
            turnMemory.clear();  // v4.28: kept while you play the same level
            sessionStats = {};
        }
        attemptStats = {};
        benchNeedStart = true;
        benchRecording = false;
        benchBest = {};
        benchBestDirty = false;
        benchBestTicks = benchSavedTicks();
        loadProfile();
        untrusted.clear();      // v4.3 trust check: per level session
        lateBad.clear();        // v4.22
        turnMemory.drop();
        lateForget();
        lateWatch.active = false;
        wall.dead = false;
        wall.haveFrame = false;
        leftAloneSpots.clear();  // v4.18
        verifiedFor.clear();    // v4.16
        buf.realOrbs[0].clear();  // v4.20
        buf.realOrbs[1].clear();
        buf.realUsedAt[0].clear();
        buf.realUsedAt[1].clear();
        autoUntrusted.clear();  // v4.13
        followedStrikes.clear();  // v4.14
        forecastStrikes.clear();  // v4.25
        clearSaveMarks();
        trust.active = false;
        guideLoad(this, true);  // v4.2 macro guide
        buf.ghost1 = makeGhost(this);
        buf.ghost2 = makeGhost(this);
        buf.ghostLayerBase = buf.ghostLayer->getChildrenCount();
        if (buf.lateClicks) {
            while (lateMakeSnap(this)) {}  // v4.23: while the level loads (switched on later: one a tick)
        }

        // In-game console (F9): hidden unless the player opens it.
        constexpr float W = PANEL_W;
        constexpr float H = PANEL_H;
        auto win = CCDirector::get()->getWinSize();
        buf.panel = CCNode::create();
        buf.panel->setPosition({ 8.f, win.height - H - 8.f });
        buf.panel->setZOrder(1000);

        // Background: the game's own blue background art, cropped to the panel and
        // darkened from top to bottom so the text stays readable.
        auto* stencil = CCLayerColor::create({ 255, 255, 255, 255 }, W, H);
        auto* clip = CCClippingNode::create(stencil);
        if (auto* art = CCSprite::create("game_bg_01_001.png")) {
            auto size = art->getContentSize();
            art->setScale(std::max(W / size.width, H / size.height));
            art->setPosition({ W / 2.f, H / 2.f });
            art->setColor({ 40, 120, 255 });
            art->setOpacity(150);
            clip->addChild(art);
        }
        auto* shade = CCLayerGradient::create({ 0, 0, 0, 50 }, { 0, 0, 0, 140 }, { 0.f, -1.f });
        shade->setContentSize({ W, H });
        clip->addChild(shade);
        auto* header = CCLayerColor::create({ 0, 0, 0, 80 }, W, 28.f);
        header->setPosition({ 0.f, H - 28.f });
        clip->addChild(header);
        auto* rule = CCLayerColor::create({ 255, 255, 255, 45 }, W - 16.f, 1.f);
        rule->setPosition({ 8.f, H - 46.f });
        clip->addChild(rule);
        buf.panel->addChild(clip);

        if (auto* frame = CCScale9Sprite::create("GJ_square07.png")) {
            frame->setContentSize({ W, H });
            frame->setPosition({ W / 2.f, H / 2.f });
            frame->setOpacity(190);
            buf.panel->addChild(frame);
        }

        auto* title = CCLabelBMFont::create("Click Before Frames", "goldFont.fnt");
        title->setScale(0.55f);
        title->setAnchorPoint({ 0.f, 0.5f });
        title->setPosition({ 10.f, H - 14.f });
        buf.panel->addChild(title);

        auto* version = CCLabelBMFont::create(Mod::get()->getVersion().toVString().c_str(), "chatFont.fnt");
        version->setScale(0.45f);
        version->setOpacity(150);
        version->setAnchorPoint({ 1.f, 0.5f });
        version->setPosition({ W - 10.f, H - 14.f });
        buf.panel->addChild(version);

        buf.panelTitle = CCLabelBMFont::create("", "bigFont.fnt");
        buf.panelTitle->setScale(0.4f);
        buf.panelTitle->setAnchorPoint({ 0.f, 0.5f });
        buf.panelTitle->setPosition({ 10.f, H - 37.f });
        buf.panel->addChild(buf.panelTitle);

        buf.panelLines.clear();
        for (size_t i = 0; i < PANEL_LINES; ++i) {
            auto* line = CCLabelBMFont::create("", "chatFont.fnt");
            line->setScale(0.55f);
            line->setAnchorPoint({ 0.f, 0.5f });
            line->setPosition({ 10.f, H - 57.f - i * 13.f });
            buf.panel->addChild(line);
            buf.panelLines.push_back(line);
        }

        // v2.79: the hint shows the keys you set
        auto* mod = Mod::get();
        auto keyName = [mod](char const* key) {
            auto binds = mod->getSettingValue<std::vector<Keybind>>(key);
            return binds.empty() ? std::string("-") : binds.front().toString();
        };
        auto hintText = fmt::format("{} assistance   {} menu   {} copy log", keyName("bind-toggle"),
            keyName("bind-menu"), keyName("bind-export"));
        auto* hint = CCLabelBMFont::create(hintText.c_str(), "chatFont.fnt");
        hint->setScale(0.45f);
        hint->setColor({ 160, 190, 255 });
        hint->setAnchorPoint({ 0.5f, 0.5f });
        hint->setPosition({ W / 2.f, 9.f });
        buf.panel->addChild(hint);

        this->addChild(buf.panel);
        refreshPanel();

        // v2.95: the watermark is back (v2.92 had dropped it), shorter and smaller than before;
        // on phones smaller still, so it doesn't sit on the touch controls
#ifdef GEODE_IS_MOBILE
        constexpr float WATERMARK_SCALE = 0.18f;
#else
        constexpr float WATERMARK_SCALE = 0.22f;
#endif
        buf.watermark = CCLabelBMFont::create("", "bigFont.fnt");
        buf.watermark->setScale(WATERMARK_SCALE);
        buf.watermark->setColor({ 150, 205, 255 });
        buf.watermark->setOpacity(150);
        buf.watermark->setAnchorPoint({ 0.f, 0.f });
        buf.watermark->setPosition({ 4.f, 3.f });
        buf.watermark->setZOrder(1000);
        this->addChild(buf.watermark);
        buf.usedThisAttempt = false;
        refreshWatermark();

        buf.autoTag = CCLabelBMFont::create("AUTO INPUTS ON", "bigFont.fnt");
        buf.autoTag->setScale(0.24f);
        buf.autoTag->setColor({ 255, 120, 120 });
        buf.autoTag->setOpacity(153);  // 60%, like the console; still readable in a recording
        buf.autoTag->setAnchorPoint({ 1.f, 0.f });
        buf.autoTag->setPosition({ win.width - 6.f, 4.f });
        buf.autoTag->setZOrder(1000);
        this->addChild(buf.autoTag);
        refreshAutoTag();

        buf.hintLabel = CCLabelBMFont::create("", "bigFont.fnt");
        buf.hintLabel->setColor({ 255, 170, 215 });
        buf.hintLabel->setOpacity(0);
        buf.hintLabel->setPosition({ win.width / 2.f, win.height - 40.f });
        buf.hintLabel->setZOrder(1000);
        this->addChild(buf.hintLabel);

        buf.heatNode = nullptr;
        if (m_progressBar) {
            buf.heatNode = CCDrawNode::create();
            m_progressBar->addChild(buf.heatNode, 5);
            refreshHeatmap();
        }

        // Path view lives in the object layer, so it scrolls with the level.
        buf.pathNode = CCDrawNode::create();
        // v2.48: above the level's shader effects when it has that layer; inside the shader
        // layer, dark or glow shaders could hide the path completely.
        (m_aboveShaderObjectLayer ? m_aboveShaderObjectLayer : m_objectLayer)->addChild(buf.pathNode, 9999);

        buf.realInput = false;
        buf.appliedInput = false;
        buf.isPlayer1 = true;
        buf.sinceInput = 999;
        buf.rapid = 0;
        forgetPress();
        buf.owner = this;
        assist::OffDot::sync(this, assistanceOn());
        return true;
    }

    // v2.99.6: a level that went away without onQuit. Its nodes may be freed, so they're only
    // forgotten (never touched). The ghosts are let go of the same way (like Android): they
    // still point at the old level, so deleting them isn't safe.
    static void forgetLeftLevel() {
        fullClose("level replaced");  // v4.7
        benchFinish();
        benchRecording = false;
        saveMemory();
        restoreGlobals();
        memoryKey.clear();
        buf.hintLabel = nullptr;
        buf.heatNode = nullptr;
        buf.ghost1 = nullptr;
        buf.ghost2 = nullptr;
        buf.ghostLayer = nullptr;
        lateSnaps.fill(nullptr);  // v4.23
        lateSnaps2.fill(nullptr);
        glideReset(nullptr);  // v4.26
        dropGhosts();  // with the ghosts gone this only clears pointers and state
        routePreviewEnd();  // v4.15
        forgetAutoplay();
    }

    void onQuit() {
        // v4.3: the log is copied (and saved to the logs folder) by itself when you leave a level
        if (buf.owner == this && !exportLines.empty()) {
            exportConsole(true);
        }
        fullClose("left the level");  // v4.7
        buf.realOrbs[0].clear();  // v4.20: no stale object pointers across levels
        buf.realOrbs[1].clear();
        buf.realUsedAt[0].clear();
        buf.realUsedAt[1].clear();
        assist::OffDot::sync(this, true);
        wideForget();
        benchFinish();
        benchFlush();
        benchRecording = false;
        saveMemory();
        restoreGlobals();
        buf.hintLabel = nullptr;
        buf.heatNode = nullptr;
        memoryKey.clear();
        stopAutoplay("");
        routePreviewEnd();  // v4.15: before its hidden players are let go
        dropSnaps(true);
        dropGhosts();
        PlayLayer::onQuit();
    }

    void levelComplete() {
        if (fullLog.open && !(autoplay.active && autoplay.generating)) {
            ++fullLog.completes;
            fullWrite(fmt::format("[{:>6}] LEVEL COMPLETE (attempt {})", logClock, fullLog.attempts));  // v4.7
            fullFlush();
        }
        bool wasGenerating = autoplay.active && autoplay.layer == this && autoplay.generating;
        autoplayFinished(this);
        if (wasGenerating) {
            return;  // the hidden run reached the end: no end screen, the shown run starts next frame
        }
        PlayLayer::levelComplete();
    }

    // v3.0 test 25: while the path is made a death restarts at once (the game's own restart a
    // second later would cut into the next attempt)
    void delayedResetLevel() {
        if (autoplay.active && autoplay.layer == this) {
            double since = std::chrono::duration<double>(std::chrono::steady_clock::now() - autoplay.genEnded).count();
            bool justEnded = autoplay.genEnded.time_since_epoch().count() != 0 && since < 1.5 && !(m_player1 && m_player1->m_isDead);
            if (autoplay.generating || justEnded) {
                return;
            }
        }
        PlayLayer::delayedResetLevel();
    }

    void resetLevel() {
        auto resetStart = WallClock::now();  // v4.22
        glideReset(buf.owner == this ? this : nullptr);  // v4.26
        lateForget();
        turnMemory.drop();  // v4.28
        orbMemory.drop();   // v4.29
        lateWatch.active = false;
        forgetRunning();  // v4.22: what was moving in the last attempt (a checkpoint puts back its own)
        moversBuilt = -1;  // v4.8: objects go back to their start, the cached movers are stale
        // v4.20: a restart / respawn resets the orbs too
        buf.realOrbs[0].clear();
        buf.realOrbs[1].clear();
        buf.realUsedAt[0].clear();
        buf.realUsedAt[1].clear();
        // v4.12: your input rhythm starts over with the attempt (the gap across a restart isn't one)
        recentGaps[0] = recentGaps[1] = recentGaps[2] = 1000;
        logCheck.active = false;  // v4.14
        preview.restart = true;   // v4.15: Route preview starts over from you
        preview.pending.clear();
        buf.sinceInput = 999;
        buf.rapid = 0;
        wideForget();
        buf.rescueArmed = false;
        buf.autoReleased = buf.autoClicked = false;
        buf.waveRescued = false;
        // v3.0 test 9: an attempt that ended in a real death (the game restarts with you dead)
        // test 81: or player 2 died in a dual part (player 1 isn't dead then)
        bool p2Died = m_gameState.m_isDualMode && m_player2 && m_player2->m_isDead;
        if (autoplay.active && autoplay.layer == this && ((m_player1 && m_player1->m_isDead) || p2Died || autoplay.diedThisAttempt)) {
            autoplayDied(this);
        }
        triggerChecks.clear();  // v2.84
        attemptStartTick = tickCount;  // v2.84.3
        benchFinish();
        benchNeedStart = true;
        endAttempt();
        buf.usedThisAttempt = false;
        // v2.84: same on a restart (R, checkpoints, practice): never start an attempt with the
        // game holding a button you already let go of
        // v2.86: the game also restarts the attempt while the level is still loading; sending
        // a button then (v2.84/v2.85) crashed when you left a level and opened one again
        if (buf.owner != this) {
            PlayLayer::resetLevel();
            return;
        }
        if (buf.appliedInput && !buf.realInput && !(autoplay.active && m_isPracticeMode)) {
            sendButton(this, false);
        }
        resetPending();
        forgetPress();
        refreshAutoTag();
        if (buf.pathNode) {
            buf.pathNode->clear();
        }
        buf.autoReleased = false;
        buf.autoClicked = false;
        buf.waveRescued = false;
        drift.active = false;
        auto gameStart = WallClock::now();
        PlayLayer::resetLevel();
        double gameMs = msSince(gameStart);
        fullAttempt(this);  // v4.7
        // v2.85: start every attempt from the game's own button state. A release you made while
        // your icon was dead never reached the mod, so it still thought you were holding and
        // pressed for you as the attempt started (the cube jumped by itself until you clicked).
        // Now the mod only presses when you press.
        syncHeld(this);
        if (autoplay.active) {
            autoplayAttemptStart(this);
        }
        if (wall.dead) {  // v4.22: reported 30 ticks into the attempt (deliverPending)
            wall.wait = std::chrono::duration<double, std::milli>(resetStart - wall.diedAt).count();
            wall.restart = msSince(resetStart);
            wall.restartGame = gameMs;
            wall.reportTick = tickCount + 30;
            spawnClock.frames = 3;  // v4.26
            spawnClock.wanted = spawnClock.given = 0.f;
            spawnClock.ticks = 0;
        }
    }

    // v4.22: the triggers running when a checkpoint is made come back with it, as far along as they
    // were. The forecast used to keep the ones from the attempt you died in instead: after a respawn it
    // still moved objects by triggers that hadn't fired yet, or had them further along than they were.
    CheckpointObject* createCheckpoint() {
        auto* checkpoint = PlayLayer::createCheckpoint();
        if (checkpoint && buf.owner == this) {
            saveRunning(checkpoint);
        }
        return checkpoint;
    }

    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        PlayLayer::loadFromCheckpoint(checkpoint);
        if (checkpoint && buf.owner == this) {
            restoreRunning(checkpoint);
        }
    }

    // v2.99.4: see addPauseButton (iOS never ran the PauseLayer::customSetup hook)
    void pauseGame(bool unfocused) {
        wideForget();
        wall.haveFrame = false;  // v4.22: the time you're paused isn't a slow frame
        wall.dead = false;
        wall.reportTick = -1;
        PlayLayer::pauseGame(unfocused);
        if (auto* scene = CCDirector::get()->getRunningScene()) {
            for (auto* child : CCArrayExt<CCNode*>(scene->getChildren())) {
                if (typeinfo_cast<PauseLayer*>(child)) {
                    addPauseButton(child);
                }
            }
        }
    }

    void togglePracticeMode(bool practiceMode) {
        PlayLayer::togglePracticeMode(practiceMode);
        refreshWatermark();
        refreshAutoTag();
    }

    void playEndAnimationToPos(CCPoint position) {
        if (buf.simulating) {
            return;
        }
        PlayLayer::playEndAnimationToPos(position);
    }

    // v2.78.3: the level's own circle effect (orb / pad hits) is never spawned by a ghost
    void spawnCircle() {
        if (buf.simulating) {
            return;
        }
        PlayLayer::spawnCircle();
    }
};

class $modify(BufEditorLayer, LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        bool ok = LevelEditorLayer::init(level, noUI);
        dropGhosts();
        return ok;
    }
};

class $modify(BufHardStreak, HardStreak) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("HardStreak::addPoint", HOOK_PRIORITY);
    }

    void addPoint(CCPoint point) {
        if (buf.simulating) {
            return;
        }
        HardStreak::addPoint(point);
    }

    // v4.31: while a late click's move glides, the trail is drawn as if the click counted from a little less
    // early each frame (trail_glide.hpp). Only for the drawing: its points are put back after it.
    void updateStroke(float dt) {
        auto* g = buf.simulating ? nullptr : glideOf(this);
        if (!g) {
            HardStreak::updateStroke(dt);
            return;
        }
        CCPoint tip = m_currentPoint;
        if (g->trail.empty() || !m_pointArray) {
            m_currentPoint = tip + g->now;  // (no corner known: only its end goes with the icon)
            HardStreak::updateStroke(dt);
            m_currentPoint = tip;
            return;
        }
        int count = static_cast<int>(m_pointArray->count());
        auto** nodes = reinterpret_cast<PointNode**>(m_pointArray->data->arr);
        static std::vector<std::pair<int, CCPoint>> was;
        was.clear();
        auto end = basu::trailShift(g->trail, nodes, count, [&](int i, basu::TrailVec by) {
            was.push_back({ i, nodes[i]->m_point });
            nodes[i]->m_point = nodes[i]->m_point + CCPoint { by.x, by.y };
        });
        m_currentPoint = tip + CCPoint { end.x, end.y };
        HardStreak::updateStroke(dt);
        m_currentPoint = tip;
        for (auto const& [i, point] : was) {
            nodes[i]->m_point = point;
        }
    }
};

class $modify(BufEffectGameObject, EffectGameObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("EffectGameObject::triggerObject", HOOK_PRIORITY);
    }

    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (buf.simulating) {
            return;
        }
        if (buf.predictTriggers) {
            noteTriggerFire(layer, this);  // v2.84.2: any trigger with a target group, for the self-check
        }
        // v2.81: when a move (v2.83: or rotation) started, so a prediction can follow the rest of it
        if ((m_objectID == 901 || m_objectID == 1346) && buf.predictTriggers && m_duration > 0.f && firedMoves.size() < 256) {
            ModWork work;  // v4.22
            firedMoves[this] = tickCount;
            startTriggerCheck(layer, this);  // v2.84
        }
        EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }

    // v2.78.3: visual only, never from a ghost
    void playTriggerEffect() {
        if (buf.simulating) {
            return;
        }
        EffectGameObject::playTriggerEffect();
    }

    // v2.84.6: a pad's own animation (it played when a ghost touched the pad, before you did:
    // seen after gravity changes)
    void animationTriggered() {
        if (buf.simulating) {
            return;
        }
        EffectGameObject::animationTriggered();
    }
};

class $modify(BufGameObject, GameObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("GameObject::playShineEffect", HOOK_PRIORITY);
    }

    void playShineEffect() {
        if (buf.simulating) {
            return;
        }
        GameObject::playShineEffect();
    }

    // v2.78.3: visual only, never from a ghost
    void playDestroyObjectAnim(GJBaseGameLayer* layer) {
        if (buf.simulating) {
            return;
        }
        GameObject::playDestroyObjectAnim(layer);
    }
};

// v2.57: an orb the ghost uses while trying ticks played its "used" animation on the real
// level (seen on dash orbs before you reached them). The state is restored afterwards
// anyway, so ghosts skip the visuals.
class $modify(BufRingObject, RingObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("RingObject::powerOnObject", HOOK_PRIORITY);
        (void)self.setHookPriority("RingObject::spawnCircle", HOOK_PRIORITY);
    }

    void powerOnObject(int state) {
        if (buf.simulating) {
            return;
        }
        RingObject::powerOnObject(state);
    }

    void spawnCircle() {
        if (buf.simulating) {
            return;
        }
        RingObject::spawnCircle();
    }

    // v2.78.3: the activation call itself too (orbs and dash orbs still animated early)
    // v2.99.3: not on iOS/macOS. There it is a 12-byte stub that jumps into powerOnObject
    // (hooked above anyway), too short for an arm64 hook, which overwrote powerOnObject's start.
#if !defined(GEODE_IS_IOS) && !defined(GEODE_IS_MACOS)
    void triggerActivated(float xPosition) {
        if (buf.simulating) {
            return;
        }
        RingObject::triggerActivated(xPosition);
    }
#endif
};

