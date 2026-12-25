// part: settings.inc - Settings: reading them, stages, per-mode delays, the click budget, watermark / auto tag, console export.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    void resetPending() {
        buf.queue.clear();
        buf.shift = 0;
        buf.releaseShift = 0;
    }

    void readModeTicks();

    void applyStage();

    void readSettings() {
        auto* mod = Mod::get();
        buf.smart = cbfSetting<bool>("smart-prediction");
        buf.portalPredict = cbfSetting<bool>("predict-through-portals");
        buf.budgetMs = cbfSetting<double>("sim-budget-ms");
        buf.autoBudget = cbfSetting<bool>("auto-budget");
        buf.practiceOnly = cbfSetting<bool>("practice-only");
        buf.groundHorizon = static_cast<int>(cbfSetting<int64_t>("ground-horizon"));
        buf.waveHorizon = static_cast<int>(cbfSetting<int64_t>("wave-horizon"));
        buf.assumeOrbs = cbfSetting<bool>("orb-assume-hit");
        buf.orbClick = buf.assumeOrbs;
        buf.tryBothOrbs = cbfSetting<bool>("orb-try-both");
        buf.avoidMovers = cbfSetting<bool>("avoid-moving-objects");
        buf.autoRelease = cbfSetting<bool>("wave-auto-release");
        buf.autoClick = cbfSetting<bool>("auto-click");
        buf.autoWindow = static_cast<int>(cbfSetting<int64_t>("auto-release-window"));
        buf.driftCheck = cbfSetting<bool>("drift-check");
        buf.spamGap = static_cast<int>(cbfSetting<int64_t>("wave-spam-gap"));
        buf.spamStreak = static_cast<int>(cbfSetting<int64_t>("wave-spam-streak"));
        buf.orbAlign = cbfSetting<bool>("orb-align");
        buf.orbTiming = cbfSetting<bool>("orb-timing");
        buf.orbAlignGround = cbfSetting<bool>("orb-align-ground");
        buf.fullState = cbfSetting<bool>("full-ghost-state");
        buf.learn = cbfSetting<bool>("level-memory");
        buf.robotSmart = cbfSetting<bool>("robot-smart");
        buf.spiderSmart = cbfSetting<bool>("spider-smart");
        buf.ufoSmart = cbfSetting<bool>("ufo-smart");
        buf.ballSmart = cbfSetting<bool>("ball-smart");
        buf.swingSmart = cbfSetting<bool>("swing-smart");
        buf.train = cbfSetting<bool>("training-mode");
        buf.perLevel = cbfSetting<bool>("per-level-settings");
        buf.heatmap = cbfSetting<bool>("death-heatmap");
        buf.saveDing = cbfSetting<bool>("save-ding");
        buf.moreTime = cbfSetting<bool>("more-time-death-spots");
        buf.dashAutoRelease = cbfSetting<bool>("dash-auto-release");
        buf.perfLog = cbfSetting<bool>("perf-log");
        buf.shipBuffer = cbfSetting<bool>("ship-assist");
        buf.lateCrash = static_cast<int>(cbfSetting<int64_t>("cube-late-crash"));
        buf.robustSaves = cbfSetting<bool>("robust-saves");
        buf.ignoreTouching = cbfSetting<bool>("ignore-touching-hazards");
        buf.deathLog = cbfSetting<bool>("death-log");
        buf.explain = cbfSetting<bool>("explain-inputs");
        // v2.35 low latency mode: for players who feel the buffer as input lag. Short searches
        // (no frame hitches), at most 1 frame of delay, no extra "margin" ticks, and clicks
        // made while a delay is waiting aren't shifted (see intercept).
        buf.predictMovers = cbfSetting<bool>("predict-moving-objects");
        buf.predictTriggers = cbfSetting<bool>("predict-move-triggers");
        buf.noHitch = cbfSetting<bool>("no-hitch-searches");
        buf.nextClick = cbfSetting<bool>("plan-next-click");
        buf.shipMaxDelay = static_cast<int>(cbfSetting<int64_t>("ship-max-delay"));
        readModeTicks();
        buf.shipSpamGap = static_cast<int>(cbfSetting<int64_t>("ship-spam-gap"));
        buf.cbfSync = cbfSetting<bool>("cbf-sync");
        buf.robotAutoRelease = cbfSetting<bool>("robot-auto-release");
        buf.autoNormalRuns = cbfSetting<bool>("auto-release-normal-runs");
        buf.wideEnabled = cbfSetting<bool>("wide-window");
        buf.wideWindowMs = static_cast<int>(std::clamp<int64_t>(cbfSetting<int64_t>("wide-window-ms"), 100, 1000));
        buf.shipGuard = false;  // v4.15: the "Straight-fly guard" switch (wide.inc) is gone; Straight fly replaces it
        buf.straightFly = cbfSetting<bool>("straight-fly");    // v4.15
        buf.routePreview = cbfSetting<bool>("route-preview");  // v4.15
        buf.planAhead = cbfSetting<bool>("plan-ahead");  // v4.2
        // v4.22: one Late rescue for every mode (lateRescueTick) replaces the three older ones: the
        // auto click (never wave, ship, UFO or swing), the wave wall rescue and Wide's
        buf.lateRescue = cbfprofile::rescue();
        buf.autoNormalRuns = false;
        buf.waveRescue = false;
        buf.fullLogOn = cbfSetting<bool>("full-log");     // v4.7
        buf.observeMovers = buf.planAhead;                // v4.4
        buf.guideOn = cbfSetting<bool>("macro-guide");    // v4.2
        buf.waveV46 = cbfSetting<bool>("wave-v46");
        buf.waveMargin = cbfSetting<bool>("wave-safety-margin");
        buf.orbWindow = static_cast<int>(cbfSetting<int64_t>("orb-align-ticks"));
        // v2.58: last, so its overrides stick (wave margin used to be read again after it)
        buf.lowLatency = cbfSetting<bool>("low-latency");
        if (buf.lowLatency) {
            buf.budgetMs = std::min(buf.budgetMs, 3.0);
            buf.robustSaves = false;
            buf.waveMargin = false;
        }
        // v2.71 performance mode: for PCs that drop frames on clicks. Shorter searches, no
        // extra robustness runs, orbs clicked only the normal way (no late-click retries), and
        // the debug runs (drift check, live path view) off.
        buf.perfMode = cbfSetting<bool>("performance-mode");
        if (buf.perfMode) {
            buf.budgetMs = std::min(buf.budgetMs, 4.0);
            buf.robustSaves = false;
            buf.orbTiming = false;
            buf.driftCheck = false;
        }
        buf.userBudget = buf.budgetMs;

        // v3.6.x profile: one Maximum input delay for every mode, or off at 0. v3.7.2: the stage
        // shown is the one matching it (the menu's stage buttons set Maximum input delay)
        {
            int64_t d = cbfprofile::delayTicks();
            buf.stage = d > 0 ? STAGE_CUSTOM : STAGE_COUNT - 1;
            for (int i = 0; i < STAGE_PRESETS; ++i) {
                if (STAGES[i].ticksAll == d) {
                    buf.stage = i;
                    break;
                }
            }
        }
        buf.perMode = false;
        buf.modeOff = 0;
        applyStage();
    }

    // v2.76 auto budget: the budget setting is used as it is, and only cut (to 4 ms) while
    // the game is already dropping frames. v2.75 also capped every click at 45% of a frame:
    // at 240+ fps that was 2 ms, too short for a long cube jump's search (Penumbral's first
    // jump: only +1..+5 delays were ever tried, so most clicks got no save).
    void clickBudget() {
        double budget = buf.userBudget;
        if (buf.autoBudget) {
            auto* director = CCDirector::get();
            double interval = director->getAnimationInterval() * 1000.0;
            double frame = director->getDeltaTime() * 1000.0;
            // v2.77: at most about one frame per click (never under 4 ms, so long cube jumps
            // still get searched): 4.2 ms at 240 fps, 7 ms at 144, the setting at 60
            if (interval > 0.0) {
                budget = std::min(budget, std::max(4.0, interval));
            }
            if (interval > 0.0 && frame > std::max(interval * 2.0, 20.0)) {
                budget = std::min(budget, 4.0);
            }
        }
        buf.budgetMs = budget;
    }

    // v2.88 per-mode frames, kept in the mod's saved values (they start from your custom stage)
    constexpr char const* MODE_NAMES[] = { "Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing" };
    constexpr int MODE_TICKS_MAX = 40;  // 10 frames

    void readModeTicks() {
        auto* mod = Mod::get();
        buf.perMode = mod->getSavedValue<bool>("per-mode-frames", false);
        int all = static_cast<int>(cbfSetting<int64_t>("custom-ticks"));
        int wave = static_cast<int>(cbfSetting<int64_t>("custom-wave-ticks"));
        int ship = static_cast<int>(cbfSetting<int64_t>("ship-max-delay"));
        for (int i = 0; i < 8; ++i) {
            int fallback = i == 4 ? wave : i == 1 ? ship : all;
            buf.modeTicks[i] = std::clamp(mod->getSavedValue<int>(fmt::format("mode-ticks-{}", i), fallback), 0, MODE_TICKS_MAX);
        }
        buf.modeOff = static_cast<uint32_t>(mod->getSavedValue<int>("mode-off", 0)) & 0xffffu;
    }

    void saveModeTicks() {
        auto* mod = Mod::get();
        mod->setSavedValue("per-mode-frames", buf.perMode);
        for (int i = 0; i < 8; ++i) {
            mod->setSavedValue(fmt::format("mode-ticks-{}", i), buf.modeTicks[i]);
        }
        mod->setSavedValue("mode-off", static_cast<int>(buf.modeOff));
    }

    // which MODE_NAMES entry a click is for (a wave in dual counts first, like the wave rules)
    int modeIndex(PlayerObject* p1, PlayerObject* p2) {
        auto of = [](PlayerObject* p) {
            return p->m_isDart ? 4 : p->m_isShip ? 1 : p->m_isBall ? 2 : p->m_isBird ? 3 : p->m_isRobot ? 5 : p->m_isSpider ? 6
                : p->m_isSwing ? 7 : 0;
        };
        int m = of(p1);
        if (p2 && of(p2) == 4) {
            m = 4;
        }
        return m;
    }

    void applyStage() {
        auto const& s = STAGES[buf.stage];
        buf.enabled = s.enabled;
        // v3.6.x: every stage runs on Maximum input delay (wave capped at 16 ticks)
        buf.ticksAll = static_cast<int>(cbfSetting<int64_t>("custom-ticks"));
        buf.ticksWave = static_cast<int>(cbfSetting<int64_t>("custom-wave-ticks"));
    }

    // v2.14: a run outside practice where auto-release can press for you is marked on screen.
    // v2.46 watermark: whenever the buffer is on (any stage but OFF) the level shows it, and
    // can't be turned off, so runs made with the mod are recognisable.
    void refreshWatermark() {
        if (!buf.watermark) {
            return;
        }
        // hidden in practice mode (practice runs can't be submitted, and on phones it sat on the
        // checkpoint buttons); always shown in normal mode while the buffer is on
        // v3.7.2: hidden, like v3.6.x (no corner labels during gameplay)
        buf.watermark->setVisible(false);
    }

    void refreshAutoTag() {
        if (!buf.autoTag) {
            return;
        }
        auto* layer = GameManager::get()->m_playLayer;
        (void)layer;
        buf.autoTag->setVisible(false);  // v3.7.2: hidden, like v3.6.x
    }

    size_t memorySpots();

