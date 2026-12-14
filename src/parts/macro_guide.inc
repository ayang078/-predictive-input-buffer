// part: macro_guide.inc - The v4.2 macro guide.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // ===== v4.2 macro guide =====
    // With Macro guide on, a GDR macro of the level (the file picked in the settings, or
    // <level id>.gdr / .gdr.json in the Macros folder) shows the buffer where the bot clicked. When
    // the bot's next press (or wave release) comes up to the max delay after yours, your click is
    // moved onto the bot's tick (or one next to it) if the forecast says that timing makes it.
    // A click that's late against the bot, or a timing the forecast doesn't trust, is left to the
    // buffer as usual. Timing comes from the level time, which checkpoints restore; where the
    // macro has the bot's positions, a guide that doesn't line up with you is not used.
    struct Guide {
        int levelId = -1;
        std::string key;      // what was loaded (level + file)
        std::string name;     // the file's name
        bool xd = false;      // xdBot numbers its frames from 1
        double fps = 240.0;
        std::vector<std::pair<int, bool>> inputs;  // (frame, down), in order
        std::vector<std::pair<int, float>> fixes;  // (frame, player 1 x) where the bot recorded it
        int skipNoted = -1;   // attempt tick a "doesn't line up" line was last logged
    } guideState;

    std::string guideStatus() {
        auto const& g = guideState;
        if (!buf.guideOn) {
            return "off";
        }
        if (g.inputs.empty()) {
            return g.name.empty() ? std::string("no macro for this level") : g.name;
        }
        return fmt::format("{} ({} clicks)", g.name, g.inputs.size());
    }

    void guideLoad(PlayLayer* layer, bool force) {
        auto& g = guideState;
        if (!layer || !layer->m_level) {
            return;
        }
        int lid = layer->m_level->m_levelID.value();
        std::filesystem::path picked;
        if (Mod::get()->hasSetting("macro-guide-file")) {
            picked = toStd(Mod::get()->getSettingValue<asp::fs::Path>("macro-guide-file"));
        }
        std::string key = fmt::format("{}|{}|{}", lid, picked.string(), buf.guideOn);
        if (!force && key == g.key) {
            return;
        }
        g = Guide {};
        g.key = key;
        g.levelId = lid;
        if (!buf.guideOn) {
            return;
        }
        std::vector<std::filesystem::path> tries;
        std::error_code ec;
        if (!picked.empty() && std::filesystem::is_regular_file(picked, ec)) {
            tries.push_back(picked);
        }
        if (lid > 0) {
            for (auto ext : { ".gdr", ".gdr.json", ".json" }) {
                auto f = macroDir() / fmt::format("{}{}", lid, ext);
                if (std::filesystem::is_regular_file(f, ec)) {
                    tries.push_back(f);
                }
            }
        }
        for (auto const& f : tries) {
            std::string why;
            auto m = readMacro(f, why);
            if (!m) {
                say("macro guide: {} can't be used ({})", f.filename().string(), why);
                g.name = f.filename().string() + " (can't be read)";
                continue;
            }
            if (m->levelId > 0 && lid > 0 && m->levelId != lid) {
                say("macro guide: {} is for level {}, not this one ({})", f.filename().string(), m->levelId, lid);
                g.name = f.filename().string() + " (another level)";
                continue;
            }
            bool twoPlayer = layer->m_level->m_twoPlayerMode;
            std::vector<std::pair<int, bool>> all = m->inputs;
            if (!twoPlayer) {
                all.insert(all.end(), m->inputs2.begin(), m->inputs2.end());  // both lists are your clicks here
            }
            std::stable_sort(all.begin(), all.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
            all.erase(std::unique(all.begin(), all.end()), all.end());
            std::string bot = m->bot;
            std::transform(bot.begin(), bot.end(), bot.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            g.xd = bot.find("xdbot") != std::string::npos;
            g.fps = m->fps;
            g.inputs = std::move(all);
            g.fixes = m->fixes;
            g.name = f.filename().string();
            int presses = 0;
            for (auto const& in : g.inputs) {
                presses += in.second ? 1 : 0;
            }
            say("macro guide: {} ({} presses, {:g} fps{}{})", g.name, presses, g.fps, m->bot.empty() ? "" : ", " + m->bot,
                g.fixes.empty() ? "" : ", with positions");
            return;
        }
        if (tries.empty()) {
            say("macro guide: no macro for this level (pick one in the settings, or put {}.gdr in the Macros folder)", lid);
        }
    }

    double physicsTps();

    // ticks from now to the bot's next `down` input when it's up to maxDelay away (0 = the bot's
    // input is now or you're a little late against it), or -1 (no guidance here)
    int guideDelay(PlayLayer* layer, PlayerObject* p1, bool down, int maxDelay) {
        auto& g = guideState;
        if (!buf.guideOn || g.inputs.empty() || !layer || !p1 || layer->m_startPosObject || layer->m_isPlatformer ||
            !(g.fps > 1.0)) {
            return -1;
        }
        double tps = physicsTps();
        double done = layer->m_gameState.m_levelTime * tps;  // steps played since the level's start
        double perFrame = tps / g.fps;
        double nowFrame = done / perFrame + (g.xd ? 1.0 : 0.0);
        // where the bot was at this time, if the macro says (else no check)
        if (!g.fixes.empty()) {
            auto it = std::lower_bound(g.fixes.begin(), g.fixes.end(), std::pair<int, float> { static_cast<int>(nowFrame), -1e9f });
            if (it != g.fixes.end() && it != g.fixes.begin()) {
                auto a = *(it - 1), b = *it;
                if (b.first - a.first > 0 && b.first - a.first <= static_cast<int>(g.fps)) {
                    float t = static_cast<float>((nowFrame - a.first) / (b.first - a.first));
                    float botX = a.second + (b.second - a.second) * std::clamp(t, 0.f, 1.f);
                    float perTick = std::abs(b.second - a.second) / static_cast<float>((b.first - a.first) * perFrame);
                    if (std::abs(p1->getPositionX() - botX) > std::max(8.f, perTick * 4.f)) {
                        if (tickCount - g.skipNoted > st(240)) {
                            g.skipNoted = tickCount;
                            say("macro guide: you're {:.0f} units from where the bot was at this time, not used here",
                                p1->getPositionX() - botX);
                        }
                        return -1;
                    }
                }
            }
        }
        int late = st(4);  // a bot input this close behind you is the one you're doing, just late
        int bestK = INT_MIN;
        int lo = static_cast<int>(nowFrame - (late + 2) / perFrame) - 1;
        auto it = std::lower_bound(g.inputs.begin(), g.inputs.end(), std::pair<int, bool> { lo, false });
        for (; it != g.inputs.end(); ++it) {
            double k = (it->first - nowFrame) * perFrame;
            if (k > maxDelay + 0.5) {
                break;
            }
            if (it->second != down || k < -late - 0.5) {
                continue;
            }
            int ki = static_cast<int>(std::lround(k));
            if (bestK == INT_MIN || std::abs(ki) < std::abs(bestK)) {
                bestK = ki;
            }
            if (ki >= 0) {
                break;  // the first one ahead; anything later is further
            }
        }
        if (bestK == INT_MIN) {
            return -1;
        }
        return std::max(0, bestK);
    }

    void fetchOnlineMacro(int levelId);
    bool applyMacro(Macro const& m, std::string const& credit);

    // the macro for this level: a file named after the level id (76962930.gdr), or any file whose
    // level id inside matches
    void loadLocalMacro(PlayLayer* layer);
    void macroRestoreBest(int lid);
    // v3.0.2: a run in the global brain comes first, over a macro you have (yours or a downloaded one):
    // the brain is asked, and only without a run there does autoplay look in your Macros Folder, then
    // on Hyperbolus
    void loadMacro(PlayLayer* layer) {
        tpsOverride = 0;
        autoplay.fromMacro.clear();
        autoplay.macroIsBrain = false;
        autoplay.macroUrl.clear();
        autoplay.macro.clear();
        autoplay.macroUntil = autoplay.macroEnd = 0;
        autoplay.macroLogged = false;
        if (!layer->m_level) {
            return;
        }
        int id = layer->m_level->m_levelID.value();
        if (autoplay.brainSkipLevel != id) {
            // alpha.20: the brain runs that failed in this game before, kept between sessions
            autoplay.brainSkip.clear();
            autoplay.brainSkipLevel = id;
            auto saved = Mod::get()->getSavedValue<std::string>(fmt::format("brain-skip-{}", id), "");
            for (size_t a = 0; a < saved.size();) {
                size_t b = saved.find(',', a);
                if (b == std::string::npos) {
                    b = saved.size();
                }
                if (b - a == 64) {
                    autoplay.brainSkip.push_back(saved.substr(a, 64));
                }
                a = b + 1;
            }
            if (autoplay.brainSkip.size() > 20) {
                autoplay.brainSkip.erase(autoplay.brainSkip.begin(), autoplay.brainSkip.end() - 20);
            }
        }
        autoplay.brainKey.clear();
        autoplay.brainReported = false;
        // alpha.31: a macro the player picked (not the brain's run): straight to it
        // v3.2: a level the global brain has a run of always plays that run, even over a macro you
        // picked (Choose Macro); your pick is played when the brain has none, or its run fails here
        auto pick = Mod::get()->getSavedValue<std::string>(fmt::format("macro-pick-{}", id), "");
        if (!pick.empty() && pick != "brain" && (std::string_view(online::URL).empty() || !cbfSetting<bool>("global-brain"))) {
            loadLocalMacro(layer);
            return;
        }
        if (id > 0 && !layer->m_level->m_twoPlayerMode && !std::string_view(online::URL).empty() &&
            cbfSetting<bool>("global-brain")) {
            brainFetch(id, levelFingerprint(layer->m_level));  // without a run there: loadLocalMacro
            return;
        }
        loadLocalMacro(layer);
    }

    void loadLocalMacro(PlayLayer* layer) {
        if (!layer->m_level) {
            return;
        }
        int id = layer->m_level->m_levelID.value();
        std::error_code ec;
        std::filesystem::create_directories(macroDir(), ec);
        std::optional<Macro> found;
        std::string why;
        for (auto const& e : std::filesystem::directory_iterator(macroDir(), ec)) {
            auto name = e.path().filename().string();
            if (name.find(".best.") != std::string::npos) {
                continue;  // v3.1.1: the best one kept aside while others are tried
            }
            bool named = id > 0 && name.rfind(std::to_string(id) + ".", 0) == 0;
            auto ext = e.path().extension().string();
            if (!e.is_regular_file() || (ext != ".gdr" && ext != ".json")) {
                continue;
            }
            std::string err;
            auto m = readMacro(e.path(), err);
            if (!m) {
                if (named) {
                    why = fmt::format("{}: {}", name, err);
                }
                continue;
            }
            if (named || (id > 0 && m->levelId == id)) {
                found = std::move(m);
                break;
            }
        }
        if (!found) {
            if (!why.empty()) {
                say("autoplay: couldn't use the macro {}", why);
            }
            fetchOnlineMacro(id);  // (the brain was asked first)
            return;
        }
        // test 77: one downloaded from Hyperbolus keeps its credit
        std::string credit;
        auto src = Mod::get()->getSavedValue<std::string>(fmt::format("macro-src-{}", id), "");
        std::string url;
        if (auto nl = src.find('\n'); nl != std::string::npos && found->file.rfind(std::to_string(id) + ".", 0) == 0) {
            credit = src.substr(nl + 1);
            url = src.substr(0, nl);
        }
        if (applyMacro(*found, credit)) {
            autoplay.macroUrl = url;
        }
    }

    void cbfOffForMacro();
    // test 87: your Physics TPS setting (240 = the normal game)
    double settingTps() {
        if (tpsOverride > 0) {
            return tpsOverride;
        }
        return static_cast<double>(std::max<int64_t>(240, cbfSetting<int64_t>("tps")));
    }

    // v3.1.1: the steps a second the game really runs (the TPS setting doesn't change it on 2.2081:
    // Grief's 360 TPS macro was played at 240 by time and died at once)
    double physicsTps() {
        if (tpsOverride > 0) {
            return tpsOverride;
        }
        return std::round(st(240) / 10.0) * 10.0;
    }

    // test 84: which of the file's two click lists goes to player 1 in a 2-player level
    void macroSetSwap(bool swap) {
        autoplay.macroSwap = swap;
        if (!autoplay.macroTwoPlayer) {
            return;
        }
        autoplay.macro = swap ? autoplay.macroB : autoplay.macroA;
        autoplay.macroP2 = swap ? autoplay.macroA : autoplay.macroB;
        autoplay.macroX = swap ? autoplay.macroXB : autoplay.macroXA;
        autoplay.macroX2 = swap ? autoplay.macroXA : autoplay.macroXB;
        autoplay.macroSyncedFor = -1;
    }

    bool applyMacro(Macro const& m, std::string const& credit) {
        // test 71: like Nova, only a macro made at your TPS by time; v3.1.1: one made at another TPS with
        // the bot's position records is played by x instead (each input where the bot pressed it)
        // alpha.18: made at another TPS (240 to 1000): autoplay plays at that TPS while it plays the macro
        tpsOverride = 0;
        bool autoTps = cbfSetting<bool>("macro-auto-tps") && m.fps >= 239.5 && m.fps <= 1000.5;
        double baseTps = static_cast<double>(std::max<int64_t>(240, cbfSetting<int64_t>("tps")));
        if (autoTps && std::abs(m.fps - baseTps) > 0.5) {
            tpsOverride = static_cast<int>(std::lround(m.fps));
            autoplay.needRestart = true;  // the attempt starts again at that TPS
            say("autoplay: the macro was made at {} TPS: autoplay plays at {} TPS while it plays it (setting: Macro Plays At Its TPS)", tpsOverride, tpsOverride);
        }
        bool otherTps = std::abs(m.fps - physicsTps()) > 0.5;
        if (otherTps && m.fixes.size() < 100) {
            say("autoplay: the macro {} was made at {:.0f} TPS, the game runs {:.0f}, and it has no position records to play it by: it can't be used",
                m.file, m.fps, physicsTps());
            return false;
        }
        auto* plNow = GameManager::get()->m_playLayer;
        double k = otherTps ? 1.0 : physicsTps() / m.fps;
        autoplay.macroForceX = otherTps;
        {
            std::string b = m.bot;
            std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            autoplay.macroXd = !otherTps && b.find("xdbot") != std::string::npos && cbfSetting<bool>("macro-xdbot-mode");
        }
        autoplay.xdFixIdx = 0;
        autoplay.xdLastFrame = -1;
        autoplay.xdFrameSteps = 1;
        autoplay.xdFrameTry = 0;
        autoplay.xdFrameReach.assign(3, -1);
        if (autoplay.macroXd) {
            // the FPS it was made at, from the file name ("60fps", "60 fps")
            std::string n = m.file + " " + credit;
            std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            for (size_t at = n.find("fps"); at != std::string::npos; at = n.find("fps", at + 3)) {
                size_t e = at;
                while (e > 0 && n[e - 1] == ' ') {
                    --e;
                }
                size_t b = e;
                while (b > 0 && std::isdigit(static_cast<unsigned char>(n[b - 1]))) {
                    --b;
                }
                if (b < e) {
                    int fps = std::atoi(n.substr(b, e - b).c_str());
                    if (fps >= 30 && fps < 240) {
                        autoplay.xdFrameSteps = std::max(1, static_cast<int>(std::lround(240.0 / fps)));
                        autoplay.xdFrameSteps = 1;  // alpha.28: only noted
                        say("autoplay: the macro says it was made at {} FPS", fps);
                    }
                    break;
                }
            }
        }
        autoplay.macroAheadTry = 0;
        autoplay.macroAheadReach.assign(5, -1);
        autoplay.macroNudges.clear();
        if (otherTps) {
            say("autoplay: the macro was made at {:.0f} TPS and the game runs {:.0f}: it's played by position (where the bot pressed), not by time",
                m.fps, physicsTps());
        }
        // test 70: outside 2-player levels the "player 2" clicks are yours too: the button is down
        // while either is
        auto* pl = GameManager::get()->m_playLayer;
        bool twoPlayer = pl && pl->m_level && pl->m_level->m_twoPlayerMode;
        std::vector<std::tuple<int, bool, bool>> all;  // frame, down, which
        for (auto const& [f, d] : m.inputs) {
            all.push_back({ f, d, false });
        }
        if (!twoPlayer) {
            for (auto const& [f, d] : m.inputs2) {
                all.push_back({ f, d, true });
            }
        }
        std::stable_sort(all.begin(), all.end(), [](auto const& a, auto const& b) { return std::get<0>(a) < std::get<0>(b); });
        // test 80: each press or release counts as it comes, from either side (test 70 held while
        // either side held: a "player 1" release inside a "player 2" hold, which the game lets go on,
        // was skipped: Zodiac's robot at 9.6% held from step 5984 to 6039 instead of 5984-6011, 6031-6039)
        std::vector<std::pair<int, bool>> merged;
        for (auto const& [f, d, which] : all) {
            (void)which;
            merged.push_back({ f, d });
        }
        auto toTicks = [k](std::vector<std::pair<int, bool>> const& in) {
            std::vector<std::pair<int, bool>> out;
            int lastTick = -1;
            bool held = false;
            for (auto const& [frame, down] : in) {
                if (down == held) {
                    continue;  // a repeat of the same state changes nothing
                }
                int t = static_cast<int>(std::llround(frame * k));
                // two changes on one tick (a 1-tick tap): the second goes on the next tick
                t = std::max(t, lastTick + 1);
                out.push_back({ t, down });
                lastTick = t;
                held = down;
            }
            return out;
        };
        std::vector<std::pair<int, bool>> ticks = toTicks(merged);
        autoplay.macroTwoPlayer = twoPlayer;
        autoplay.macroA.clear();
        autoplay.macroB.clear();
        autoplay.macroP2.clear();
        autoplay.macroSwap = false;
        if (twoPlayer) {
            // test 84: player 1's and player 2's clicks each to their own player
            autoplay.macroA = toTicks(m.inputs);
            autoplay.macroB = toTicks(m.inputs2);
            ticks = autoplay.macroA;
            autoplay.macroP2 = autoplay.macroB;
        }
        int until = static_cast<int>(std::llround(m.lastFrame * k)) + st(60);
        if (until <= autoplay.knownUntil) {
            say("autoplay: the macro {} is shorter than what it already learned here, it keeps its own", m.file);
            return false;
        }
        // test 70: the macro is kept apart from what autoplay learns (test 69 put it in its memory,
        // and the first death replaced it with autoplay's own attempt). It's played by the game's step
        // counter, the way bots play it, from the start of an attempt
        autoplay.macro = ticks;
        // test 71: each input's x, from the bot's position records (for playing from a start position)
        auto xsOf = [&](std::vector<std::pair<int, bool>> const& list) {
            std::vector<float> xs;
            if (m.fixes.size() >= 2) {
                for (auto const& [t, d] : list) {
                    double f = t / k;
                    auto it = std::lower_bound(m.fixes.begin(), m.fixes.end(), std::pair<int, float> { static_cast<int>(f), -1e9f });
                    if (it == m.fixes.end()) {
                        it = std::prev(m.fixes.end());
                    }
                    xs.push_back(it->second);
                }
            }
            return xs;
        };
        autoplay.macroX = xsOf(ticks);
        autoplay.macroXA = twoPlayer ? xsOf(autoplay.macroA) : autoplay.macroX;
        autoplay.macroXB = twoPlayer ? xsOf(autoplay.macroB) : std::vector<float> {};
        autoplay.macroX2 = autoplay.macroXB;
        autoplay.fixPtr = 0;
        autoplay.macroByX = autoplay.macroForceX || (plNow && plNow->m_startPosObject && !autoplay.macroX.empty());
        autoplay.macroFixes.clear();
        for (auto f : m.fixFull) {
            f.frame = static_cast<int>(std::llround(f.frame * k));
            autoplay.macroFixes.push_back(f);
        }
        if (!autoplay.macroFixes.empty()) {
            say("autoplay: the macro has {} position records: you're kept on its path (setting: Macro Position Fixes)", autoplay.macroFixes.size());
        }
        autoplay.macroSyncedFor = -1;
        autoplay.macroUntil = until;
        autoplay.macroEnd = until;
        autoplay.macroIdx = 0;
        autoplay.macroArmed = autoplay.attemptTick <= 1;
        // alpha.20: a macro that arrives during an attempt starts it again from the beginning (it ran
        // from partway before: an attempt that didn't count, and a death you watched for nothing)
        if (plNow && autoplay.active && !plNow->m_startPosObject && autoplay.attemptTick > st(60)) {
            autoplay.needRestart = true;
        }
        autoplay.macroDeaths.clear();
        autoplay.macroGaps.clear();
        autoplay.macroInGap = false;
        autoplay.macroTry = 0;
        autoplay.macroTuned = false;
        // test 83: +1 first; test 84: in 2-player levels each shift also with the players swapped
        autoplay.macroTrials.clear();
        for (int sh : { 1, 0, -1, 2, -2 }) {
            autoplay.macroTrials.push_back({ sh, false });
            if (twoPlayer) {
                autoplay.macroTrials.push_back({ sh, true });
            }
        }
        if (twoPlayer) {
            autoplay.macroTrials.resize(6);  // +1, +1 swapped, 0, 0 swapped, -1, -1 swapped
        }
        if (autoplay.macroXd) {
            // alpha.26: xdBot's own frame count: no shift to find
            autoplay.macroTuned = true;
            autoplay.macroTrials = { { 0, false } };
            say("autoplay: an xdBot macro: it's played exactly the way xdBot plays it (setting: Play xdBot Macros Like xdBot)");
        }
        if (autoplay.macroForceX) {
            // alpha.7: played by position no shift matters, only which player is which. The player
            // with the most clicks goes first (Grief: the file's "player 2" has 1359, "player 1" 18,
            // the wave at the start is the visible player's)
            bool guess = twoPlayer && m.inputs.size() * 4 < m.inputs2.size();
            autoplay.macroTrials.clear();
            if (twoPlayer) {
                autoplay.macroTrials = { { 0, guess }, { 0, !guess } };
            }
            else {
                autoplay.macroTuned = true;
                autoplay.macroTrials = { { 0, false } };
            }
        }
        autoplay.macroTrialReach.assign(autoplay.macroTrials.size(), -1);
        autoplay.macroAutoOffset = autoplay.macroTrials[0].first;
        if (autoplay.macroTrials[0].second) {
            macroSetSwap(true);
            say("autoplay: the file's player 2 has most of the clicks ({} to {}): it's played as player 1 first", m.inputs2.size(), m.inputs.size());
        }
        autoplay.macroIdx2 = 0;
        autoplay.held2 = false;
        autoplay.known.clear();
        autoplay.knownUntil = 0;
        autoplay.knownTrail.clear();
        autoplay.knowsWholeLevel = false;
        autoplay.fromMacro = credit.empty() ? m.file : credit;
        cbfOffForMacro();
        // test 81: the shift found for this macro before
        if (plNow && plNow->m_level) {
            auto saved = Mod::get()->getSavedValue<std::string>(fmt::format("macro-shift-{}", plNow->m_level->m_levelID.value()), "");
            auto bar = saved.find('|');
            // alpha.18: found for the same way of playing it ('t': by time; none: by position)
            bool sameMode = bar != std::string::npos && (saved.substr(0, bar).find('t') != std::string::npos) == !autoplay.macroForceX;
            if (bar != std::string::npos && sameMode && saved.substr(bar + 1) == autoplay.fromMacro) {
                auto head = saved.substr(0, bar);
                autoplay.macroAutoOffset = std::atoi(head.c_str());
                autoplay.macroTuned = true;
                // alpha.12: either way (alpha.11 left the first guess's swap on when the saved one had none:
                // Grief's best, unswapped to 36%, came back swapped)
                macroSetSwap(head.find('s') != std::string::npos);
                say("autoplay: plays it shifted {:+d} step(s){}, as found before", autoplay.macroAutoOffset, autoplay.macroSwap ? ", players swapped" : "");
            }
        }
        // alpha.23: Low Detail Mode changes some levels' gameplay (a high-detail trigger that hides a
        // spike is gone in LDM): a macro only works with it set the way the macro was made (Heliopolis:
        // made with it off, played with it on, dead at 7.1% every time, on the bot's exact path)
        autoplay.macroLdmMismatch = false;
        if (plNow && plNow->m_level) {
            say("autoplay: Low Detail Mode: the level {} it, yours is {}, the macro's {}", plNow->m_level->m_lowDetailMode ? "has" : "doesn't have",
                plNow->m_level->m_lowDetailModeToggled ? "on" : "off", m.ldm ? "on" : "off");
        }
        if (plNow && plNow->m_level && plNow->m_level->m_lowDetailMode) {
            bool mine = plNow->m_level->m_lowDetailModeToggled;
            if (mine != m.ldm) {
                autoplay.macroLdmMismatch = true;
                say("autoplay: WARNING: this macro was made with Low Detail Mode {} and you have it {}: it dies where the two differ. Turn LDM {} for this level (the level's page, before you play) and enter it again",
                    m.ldm ? "ON" : "OFF", mine ? "ON" : "OFF", m.ldm ? "on" : "off");
            }
        }
        else if (m.ldm) {
            say("autoplay: this macro was made with Low Detail Mode on: turn it on for this level if it dies where the two differ");
        }
        say("autoplay: plays the macro {}{}{} ({} inputs, {:.1f} s{})", m.file, m.author.empty() ? "" : " by " + m.author,
            m.bot.empty() ? "" : " (" + m.bot + ")", ticks.size(), until / static_cast<double>(st(240)),
            std::abs(m.fps - st(240)) > 0.5 ? fmt::format(", made at {:.0f} TPS, you're at {}", m.fps, st(240)) : "");
        return true;
    }

