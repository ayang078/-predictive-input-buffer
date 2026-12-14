// part: online.inc - Online counter, the CBF site account (Discord link).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v2.4 wave auto-release (practice mode only): while you hold in wave, check every
    // tick whether holding crashes within the next `autoWindow` ticks. If it does and
    // letting go now clearly survives longer, let go for you. Your own release later is
    // swallowed, and your next press works as normal.
    // v3.0 autoplay, for level showcases: the hidden ghost looks ahead every physics tick and
    // the mod presses / lets go only when keeping the button as it is would crash sooner than
    // switching. The level is put in test mode, so the game saves nothing it plays; your own
    // clicks are ignored while it runs, and AUTOPLAY stays on screen.
// test 66: online players. Every 90 s (setting "Show Online Players") the game sends the CBF server
// an anonymous random id, its platform and the mod's version, nothing else; the server answers with
// how many are online and offline, shown in the window's footer. The server's code is in web/.
namespace online {
    // the worker's address once it's deployed (web/README.md); empty = nothing is sent
    constexpr char const* URL = "https://clickbeforeframes.j6m7hh99sg.workers.dev";
    std::atomic<int> nowOnline { -1 };
    std::atomic<int> nowOffline { -1 };
    bool started = false;

    std::string id() {
        auto saved = Mod::get()->getSavedValue<std::string>("online-id", "");
        if (saved.size() == 32) {
            return saved;
        }
        std::random_device rd;
        std::string made;
        for (int i = 0; i < 32; ++i) {
            made += "0123456789abcdef"[rd() % 16];
        }
        Mod::get()->setSavedValue("online-id", made);
        return made;
    }

    char const* platform() {
#if defined(GEODE_IS_WINDOWS)
        return "Windows";
#elif defined(GEODE_IS_ANDROID)
        return "Android";
#elif defined(GEODE_IS_IOS)
        return "iOS";
#elif defined(GEODE_IS_MACOS)
        return "macOS";
#else
        return "Other";
#endif
    }

    void start() {
        if (started || std::string_view(URL).empty()) {
            return;
        }
        // v3.0.2: test builds (a version like v3.0.2-alpha.1) aren't counted on the site
        if (Mod::get()->getVersion().toVString().find('-') != std::string::npos) {
            return;
        }
        started = true;
        std::string body = fmt::format(R"({{"id":"{}","platform":"{}","version":"{}"}})", id(), platform(),
            Mod::get()->getVersion().toVString());
        std::thread([body] {
            while (true) {
                if (cbfSetting<bool>("online-players")) {
                    auto res = web::WebRequest()
                        .timeout(asp::Duration::fromSecs(10))
                        .userAgent("ClickBeforeFrames")
                        .header("Content-Type", "application/json")
                        .bodyString(body)
                        .postSync(std::string(URL) + "/api/ping");
                    if (res.ok()) {
                        if (auto json = res.json(); json.isOk()) {
                            nowOnline = static_cast<int>(json.unwrap()["online"].asInt().unwrapOr(-1));
                            nowOffline = static_cast<int>(json.unwrap()["offline"].asInt().unwrapOr(-1));
                        }
                    }
                }
                else {
                    nowOnline = nowOffline = -1;
                }
                std::this_thread::sleep_for(std::chrono::seconds(90));
            }
        }).detach();
    }

    std::string text() {
        int on = nowOnline, off = nowOffline;
        if (on < 0) {
            return "";
        }
        return fmt::format("{} online  ·  {} offline", on, off);
    }
}

    // ===== test 91: your account (a game linked to your Discord on the CBF site) =====
    namespace account {
        struct Stats {
            bool loaded = false;
            bool linked = false;
            std::string name;
            int games = 0, levelsBeaten = 0, finishes = 0, runsShared = 0, othersUsed = 0;
            std::vector<std::string> recent;
        };
        Stats stats;
        bool dirty = false;      // the window shows it again
        bool linking = false;
        std::string code;        // the code the browser shows while linking
        std::string status;

        // test 92: autoplay and updates need this game linked to Discord on the CBF site (checked with
        // the site at start; the last answer is kept for when it can't be reached)
        bool isLinked() {
            if (stats.loaded) {
                return stats.linked;
            }
            return !Mod::get()->getSavedValue<std::string>("account-name", "").empty();
        }

        void refresh() {
            if (std::string_view(online::URL).empty()) {
                return;
            }
            std::string url = fmt::format("{}/api/account?id={}", online::URL, online::id());
            std::thread([url] {
                auto res = web::WebRequest().timeout(asp::Duration::fromSecs(15)).userAgent("ClickBeforeFrames").getSync(url);
                Stats st;
                if (res.ok()) {
                    if (auto j = res.json(); j.isOk()) {
                        auto v = j.unwrap();
                        st.loaded = true;
                        st.linked = v["linked"].asBool().unwrapOr(false);
                        st.name = v["name"].asString().unwrapOr("");
                        st.games = static_cast<int>(v["games"].asInt().unwrapOr(1));
                        st.levelsBeaten = static_cast<int>(v["levelsBeaten"].asInt().unwrapOr(0));
                        st.finishes = static_cast<int>(v["finishes"].asInt().unwrapOr(0));
                        st.runsShared = static_cast<int>(v["runsShared"].asInt().unwrapOr(0));
                        st.othersUsed = static_cast<int>(v["othersFinishedWithYours"].asInt().unwrapOr(0));
                        if (v["recent"].isArray()) {
                            for (auto const& r : v["recent"]) {
                                st.recent.push_back(r["name"].asString().unwrapOr("?"));
                            }
                        }
                    }
                }
                queueInMainThread([st] {
                    if (st.loaded) {
                        stats = st;
                        Mod::get()->setSavedValue("account-name", st.linked ? st.name : std::string());
                    }
                    else {
                        status = "Couldn't reach the CBF site.";
                    }
                    dirty = true;
                });
            }).detach();
        }

        // the game gets a code, the browser opens the site's link page, and the game asks every 3 s
        // whether you pressed Link there (for 10 minutes)
        void startLink() {
            if (linking || std::string_view(online::URL).empty()) {
                return;
            }
            linking = true;
            status = "Opening the CBF site...";
            dirty = true;
            std::string body = fmt::format(R"({{"id":"{}"}})", online::id());
            std::thread([body] {
                auto res = web::WebRequest().timeout(asp::Duration::fromSecs(15)).userAgent("ClickBeforeFrames").header("Content-Type", "application/json")
                    .bodyString(body).postSync(std::string(online::URL) + "/api/link/start");
                std::string c, url;
                if (res.ok()) {
                    if (auto j = res.json(); j.isOk()) {
                        c = j.unwrap()["code"].asString().unwrapOr("");
                        url = j.unwrap()["url"].asString().unwrapOr("");
                    }
                }
                if (c.empty()) {
                    queueInMainThread([] {
                        linking = false;
                        status = "Couldn't reach the CBF site.";
                        dirty = true;
                    });
                    return;
                }
                queueInMainThread([c, url] {
                    code = c;
                    status = fmt::format("Log in with Discord in the browser and press Link (code {}).", c);
                    dirty = true;
                    web::openLinkInBrowser(url);
                });
                for (int i = 0; i < 200; ++i) {
                    std::this_thread::sleep_for(std::chrono::seconds(3));
                    auto p = web::WebRequest().timeout(asp::Duration::fromSecs(10)).userAgent("ClickBeforeFrames")
                        .getSync(fmt::format("{}/api/link/poll?code={}", online::URL, c));
                    if (!p.ok()) {
                        continue;
                    }
                    auto j = p.json();
                    if (j.isErr()) {
                        continue;
                    }
                    auto v = j.unwrap();
                    if (v["linked"].asBool().unwrapOr(false)) {
                        std::string name = v["name"].asString().unwrapOr("");
                        queueInMainThread([name] {
                            linking = false;
                            code.clear();
                            status = "Linked to " + name + ".";
                            say("account: this game is linked to {} on the CBF site", name);
                            refresh();
                        });
                        return;
                    }
                    if (v["expired"].asBool().unwrapOr(false)) {
                        break;
                    }
                }
                queueInMainThread([] {
                    linking = false;
                    code.clear();
                    status = "The code ran out. Press Link with Discord again.";
                    dirty = true;
                });
            }).detach();
        }
    }

    // test 91: the CBF icon, sized to a game button
    CCSprite* cbfIcon(float size) {
        auto* s = CCSprite::create("cbf-icon.png"_spr);
        if (s && s->getContentSize().width > 0.f) {
            s->setScale(size / s->getContentSize().width);
        }
        return s;
    }

    void manualUpdate();
    std::string updateButtonText();
    bool updateAvailable();
    std::string levelFingerprint(GJGameLevel* level);
    void brainFetch(int levelId, std::string print, int forceTps = 0);

    int macroOffsetSetting = 0;  // test 93: read once an attempt
    bool macroFixesSetting = true;

    // test 89: a bot's position record for one frame (player 1, and player 2 if it has one)
    struct MacroFix {
        int frame = 0;
        float x = 0.f, y = 0.f, r = 0.f;
        bool p2 = false;
        float x2 = 0.f, y2 = 0.f, r2 = 0.f;
    };

    struct Autoplay {
        bool active = false;
        PlayLayer* layer = nullptr;
        int inputs = 0;
        int userUntil = -1;   // Take Over: your last click; the bot waits until this tick
        bool takeOver = false;
        std::vector<int> plan;  // absolute ticks at which to flip the button
        int verifyAt = -1;      // next tick to check the plan still works
        int sims = 0;           // planner budget used for one search
        // v3.0 test 7: a time budget per frame (the "budget" setting), so planning never drops
        // the frame rate; what doesn't fit goes on next frame while the current plan is followed
        unsigned frame = 0;
        double frameMs = 0.0;
        std::chrono::steady_clock::time_point searchStart {};
        double searchCap = 0.0;
        // v3.0 test 8: it learns the level (normal mode). Each attempt's inputs are kept; after a
        // death the ones up to a bit before it are replayed exactly next attempt, and the search
        // only runs past them. Dying at the same spot again and again forgets further back.
        int attemptTick = 0;
        // v3.0 test 10: inputs are kept as states (tick, pressed) and every attempt starts let go,
        // so a replay is the same each time (flips replayed from a held start came out inverted)
        std::vector<std::pair<int, bool>> attemptFlips;
        std::vector<std::pair<int, bool>> known;
        int planSafeUntil = -1;  // attempt tick until which the current plan was expected to survive
        int knownUntil = 0;
        size_t replayIdx = 0;
        bool userTouched = false;
        int lastDeath = -1;
        int sameDeaths = 0;
        bool diedThisAttempt = false;  // noclip (Mega Hack) calls "death" every tick: count one
        int reports = 0;               // v3.0 test 15: search reports logged this attempt
        // v3.0 test 17: flips (attempt ticks) that led to a crash, never tried there again (kept
        // across attempts), and searches in a row that couldn't make the plan last longer
        std::set<int> banned;
        int stuck = 0;
        std::string killer;  // v3.0 test 18: what kills the ghost in the current plan
        // v3.0 test 20: plans still to try (absolute flip ticks, longest-lasting parent first),
        // kept from frame to frame so the search goes on where it stopped instead of trying the
        // same first few plans every frame
        struct QItem {
            int score;
            std::vector<int> plan;
            bool operator<(QItem const& o) const {
                return score != o.score ? score < o.score : plan.size() > o.plan.size();
            }
        };
        std::vector<QItem> queue;
        std::set<std::vector<int>> seen;
        int queueBase = -1;  // tick the queue was built at (cleared when a flip happens)
        // v3.0 test 24: the trail. Where you were every 4 ticks of this attempt, and of the part
        // it knows; drawn in the level, saved with the inputs so it's known from the first attempt
        std::vector<CCPoint> attemptTrail;
        std::vector<CCPoint> knownTrail;
        bool knowsWholeLevel = false;
        std::string fromMacro;  // test 67: the macro file autoplay replays (empty = its own memory)
        std::vector<std::pair<int, bool>> macro;  // test 70: its inputs, by step
        int macroUntil = 0;  // played up to here (less after it keeps dying at one spot)
        int macroEnd = 0;
        size_t macroIdx = 0;
        bool macroArmed = false;  // (test 70; test 71: not used)
        std::vector<float> macroX;  // test 71: where each input is (from the macro's position records), for start positions
        int attemptNo = 0;
        int macroSyncedFor = -1;
        bool macroMidStart = false;  // alpha.9: this attempt's macro began partway in (it was downloaded mid-attempt)
        float macroLastPx = -1.f;  // alpha.10: x a step ago (how far a step goes)
        int macroAheadTry = 0;  // alpha.11 (unused since alpha.13)
        std::vector<int> macroAheadReach;
        // alpha.13: spots a position-played macro keeps dying at (x) -> which nudge it's on there, and
        // the nudges done this attempt
        std::map<int, int> macroNudges;
        std::set<int> macroNudged;
        bool macroByX = false;
        bool macroForceX = false;
        // alpha.26: an xdBot macro is played exactly as xdBot plays it: its frame is the level time x TPS
        // + 1, its inputs and position records go in after the game's commands, once a frame
        bool macroXd = false;
        // alpha.27: physics steps per game frame while an xdBot macro plays (1: 240 FPS; 4: 60 FPS).
        // Some things (moving objects) only update on a frame's last step, so a macro made at 60 FPS
        // only lines up when the game runs at 60 FPS too (Green Bullet "60fps": a moving spike was
        // 36 units off with you exactly on the bot's path)
        int xdFrameSteps = 1;
        int xdFrameTry = 0;
        std::vector<int> xdFrameReach;
        size_t xdFixIdx = 0;
        int xdLastFrame = -1;  // v3.1.1: made at another TPS: played by x from its position records
        std::vector<float> macroXA, macroXB, macroX2;  // each list's x (A/B as in the file; X2: player 2's)
        size_t fixPtr = 0;
        bool macroLogged = false;
        std::vector<int> macroDeaths;
        std::vector<std::pair<int, int>> macroGaps;  // test 75: stretches autoplay plays itself, the macro the rest
        bool macroInGap = false;
        // test 90: the global brain: this attempt's button changes by the game's step (to share a finished
        // run), the level's fingerprint, and whether the macro is a shared run
        std::vector<std::pair<int, bool>> runFlips;
        std::vector<MacroFix> runFixes;  // v3.1.1: where the player was (every 3 steps and at each click), shared with the run
        std::string levelPrint;
        bool macroIsBrain = false;
        bool macroLdmMismatch = false;  // alpha.23: the macro's LDM isn't yours
        // v3.1.1: the brain run being played (its key on the site), and the ones that failed here
        std::string brainKey;
        std::vector<std::string> brainSkip;
        int brainSkipLevel = 0;
        bool brainReported = false;
        std::string macroUrl;  // v3.1.1: the Hyperbolus download the macro came from (empty: yours / the brain)
        std::vector<MacroFix> macroFixes;  // test 89: frames converted to steps
        int macroFixCount = 0;
        int macroFixSkipped = 0;  // v3.1.1: fixes left out (they'd have put you inside something)
        float macroFixMax = 0.f;
        int macroStepNow = 0;  // test 82: the macro's step as the game's step started (processCommands)
        // test 79: which step the macro's frame 0 is (bots differ by a step): tried in turn, the best kept
        int macroTry = 0;       // index into MACRO_OFFSETS while trying
        bool macroTuned = false;
        int macroAutoOffset = 0;
        std::array<int, 5> macroReach { -1, -1, -1, -1, -1 };  // (test 79; test 84: macroTrialReach)
        // test 84: 2-player levels: each player's clicks on their own (macro = player 1's, macroP2 = player 2's)
        bool macroTwoPlayer = false;
        bool macroSwap = false;  // the file's "player 1" / "player 2" the other way round (iCreate)
        std::vector<std::pair<int, bool>> macroA, macroB, macroP2;
        size_t macroIdx2 = 0;
        bool held2 = false;
        std::vector<std::pair<int, bool>> macroTrials;  // (shift, swapped) tried in turn
        std::vector<int> macroTrialReach;
        std::vector<int> deathTicks;  // where this session's attempts ended (learning backs off at repeats)
        // v3.0 test 51: the attempt that got furthest; the next one replays it to just before its end
        int bestReached = -1;
        std::vector<std::pair<int, bool>> bestFlips;
        std::vector<CCPoint> bestTrail;
        float startX = -2.f;  // the start position the learning is for
        std::string saveKey;
        size_t levelHash = 0;
        CCDrawNode* trailNode = nullptr;
        // v3.0 test 25: making the path. On start the level is played hidden, many times faster
        // than normal and with time to think at every jump, until it reaches the end; then the
        // whole trail is known and the run you see follows it from the start.
        bool generating = false;
        bool needRestart = false;
        int genAttempts = 0;
        float genBest = 0.f;
        std::chrono::steady_clock::time_point genStart {};
        std::chrono::steady_clock::time_point genEnded {};
        CCLayerColor* genCover = nullptr;
        CCLabelBMFont* genText = nullptr;
        CCLabelBMFont* tag = nullptr;
    };
    Autoplay autoplay;

    // v3.0 test 24: what autoplay learned on a level is saved, so it plays the known part right
    // from the first attempt next time. A level that changed (new version) starts fresh.
    int trailEvery() {
        return st(4);
    }

    std::filesystem::path autoplayFile() {
        return saveDir() / "autoplay" / (autoplay.saveKey + ".txt");
    }

    void autoplayKey(PlayLayer* layer) {
        auto* level = layer->m_level;
        autoplay.saveKey.clear();
        autoplay.levelHash = 0;
        if (!level) {
            return;
        }
        int id = level->m_levelID.value();
        if (id > 0) {
            autoplay.saveKey = fmt::format("level_{}", id);
        }
        else {
            std::string name = level->m_levelName;
            for (auto& ch : name) {
                if (!std::isalnum(static_cast<unsigned char>(ch))) {
                    ch = '_';
                }
            }
            autoplay.saveKey = "local_" + name;
        }
        // v3.0 test 26: a start position is a different run: its own save
        if (layer->m_startPosObject) {
            autoplay.saveKey += fmt::format("_start{}", static_cast<int>(layer->m_startPosObject->getPositionX()));
        }
        autoplay.levelHash = std::hash<std::string> {}(std::string(level->m_levelString)) ^ static_cast<size_t>(level->m_levelVersion);
    }

    void saveAutoplay() {
        if (autoplay.saveKey.empty() || (autoplay.knownUntil <= 0 && buf.autoDangers.empty())) {
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(autoplayFile().parent_path(), ec);
        std::ofstream out(autoplayFile(), std::ios::trunc);
        out << "cbf-autoplay 1 " << autoplay.levelHash << ' ' << st(240) << '\n';
        out << autoplay.knownUntil << ' ' << (autoplay.knowsWholeLevel ? 1 : 0) << '\n';
        for (auto const& [t, down] : autoplay.known) {
            out << "f " << t << ' ' << (down ? 1 : 0) << '\n';
        }
        for (auto const& pt : autoplay.knownTrail) {
            out << "p " << pt.x << ' ' << pt.y << '\n';
        }
        for (auto const& d : buf.autoDangers) {
            out << "d " << d.origin.x << ' ' << d.origin.y << ' ' << d.size.width << ' ' << d.size.height << '\n';
        }
    }

    void drawTrail() {
        auto* d = autoplay.trailNode;
        if (!d) {
            return;
        }
        d->clear();
        auto const& pts = autoplay.knownTrail;
        ccColor4F line { 0.35f, 1.f, 0.65f, 1.f };
        for (size_t i = 1; i < pts.size(); ++i) {
            // a teleport portal jumps far in one step: no line across it
            if (std::abs(pts[i].x - pts[i - 1].x) < 150.f && std::abs(pts[i].y - pts[i - 1].y) < 150.f) {
                d->drawSegment(pts[i - 1], pts[i], 1.2f, line);
            }
        }
        // the presses on the trail, as dots
        int every = std::max(1, trailEvery());
        for (auto const& [t, down] : autoplay.known) {
            size_t i = static_cast<size_t>(t / every);
            if (down && i < pts.size()) {
                d->drawDot(pts[i], 3.f, { 1.f, 0.85f, 0.3f, 1.f });
            }
        }
    }

