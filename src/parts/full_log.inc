// part: full_log.inc - Exported reports and the automatic full log (inputs, forecast checks, death causes, summary).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v2.29 F8: copy the console to the clipboard (and save it to console-export.txt in the
    // mod's save folder), with the version, level, physics rate and settings on top, so it
    // can be pasted somewhere in one go.
    std::string logHeader(PlayLayer* layer, char const* kind);
    void writeExport(PlayLayer* layer, std::string const& text, bool automatic);

    void exportConsole(bool automatic = false) {
        auto* layer = GameManager::get()->m_playLayer;
        std::string text = logHeader(layer, "console export");
        for (auto const& line : exportLines) {
            text += line;
            text += '\n';
        }
        writeExport(layer, text, automatic);
    }

    std::string logHeader(PlayLayer* layer, char const* kind) {
        auto* mod = Mod::get();
        std::string text;
        text += fmt::format("Click Before Frames {} {}\n", mod->getVersion().toVString(), kind);
        if (layer && layer->m_level) {
            text += fmt::format("Level: {} (id {}){}\n", std::string(layer->m_level->m_levelName), layer->m_level->m_levelID.value(),
                layer->m_isPracticeMode ? ", practice" : "");
        }
        float dt = buf.tickLength > 0.001f ? buf.tickLength : TICK;
        text += fmt::format("{} | physics ~{:.0f} steps/s\n", stageText(), 60.f / dt);
        if (auto* director = CCDirector::get()) {
            // v4.9: game speed (a speedhack changes this) and frame rate
            text += fmt::format("game speed {:.2f}x | fps cap {:.0f} | {}\n", director->getScheduler()->getTimeScale(),
                director->getAnimationInterval() > 0.0 ? 1.0 / director->getAnimationInterval() : 0.0,
                layer && layer->m_isPracticeMode ? "practice" : "normal mode");
        }
        text += fmt::format("budget {:g} ms | smart {} | full state {} | robust {} | late crash {} | practice only {}\n", buf.budgetMs,
            buf.smart, buf.fullState, buf.robustSaves, buf.lateCrash, buf.practiceOnly);
        text += fmt::format("orbs: align {} (ground {}, {}t) timing {} assume {} both {} | memory {} ({} spots)\n", buf.orbAlign,
            buf.orbAlignGround, buf.orbWindow, buf.orbTiming, buf.assumeOrbs, buf.tryBothOrbs, buf.learn, memorySpots());
        text += fmt::format("wave: v4.6 {} margin {} horizon {} spam gap {} | robot smart {} | spider smart {} | ship {} (max {}t)\n",
            buf.waveV46, buf.waveMargin, buf.waveHorizon, buf.spamGap, buf.robotSmart, buf.spiderSmart, buf.shipBuffer, buf.shipMaxDelay);
        // v3.7.7: the assists you can switch, and whether Wide can work in this level
        // v4.15: Wide clicks and the straight-fly guard switches are gone (neither did anything)
        text += fmt::format("late clicks {} | killswitch {}\n", buf.lateClicks ? "on" : "off", buf.killed ? "OFF (all assistance off)" : "ready");
        text += fmt::format("plan ahead {} | route preview {} | macro guide: {}\n", buf.planAhead ? "on" : "off",
            buf.routePreview ? "on (test, changes no inputs)" : "off", guideStatus());  // v4.2
        text += fmt::format("movers: avoid {} predict {}\n",
            buf.avoidMovers, buf.predictMovers);
        text += fmt::format("debug: drift check {} | path view {} | perf log {} | death log {} | ignore touching {}\n", buf.driftCheck,
            buf.showPath, buf.perfLog, buf.deathLog, buf.ignoreTouching);
        text += fmt::format("explain inputs {} | low latency {} | cbf sync {}{}\n", buf.explain, buf.lowLatency, buf.cbfSync,
            Loader::get()->isModLoaded("syzzi.click_between_frames") ? " (CBF loaded)" : "");
        // test 78: CBF's own settings (Physics Bypass changes physics even with CBF disabled)
        if (auto* cbf = Loader::get()->getLoadedMod("syzzi.click_between_frames")) {
            auto b = [&](char const* k) -> std::string {
                return cbf->hasSetting(k) ? (cbf->getSettingValue<bool>(k) ? "on" : "off") : "?";
            };
            text += fmt::format("CBF: disabled {} | click on steps {} | physics bypass {} | precision fix {}\n", b("soft-toggle"),
                b("click-on-steps"), b("physics-bypass"), b("precision-fix"));
        }
        // v2.39: CBF Extrapolate only changes what's drawn (a hidden player run ahead to "now"),
        // never the real player's physics, so predictions aren't affected by it.
        if (Loader::get()->isModLoaded("square3ang.cbfextrapolate")) {
            text += "CBF Extrapolate loaded (visual only)\n";
        }
        text += "----\n";
        return text;
    }

    void writeExport(PlayLayer* layer, std::string const& text, bool automatic) {
        bool copied = geode::utils::clipboard::write(text);
        std::error_code ec;
        std::filesystem::create_directories(saveDir(), ec);
        std::ofstream(saveDir() / "console-export.txt", std::ios::trunc) << text;
        // v4.3: every export also goes to the logs folder with the level and time in its name (the
        // last 30 are kept), so an older one can still be found
        {
            auto dir = saveDir() / "logs";
            std::filesystem::create_directories(dir, ec);
            std::string name = layer && layer->m_level ? std::string(layer->m_level->m_levelName) : std::string("menu");
            for (auto& c : name) {
                if (!std::isalnum(static_cast<unsigned char>(c))) {
                    c = '_';
                }
            }
            std::time_t t = std::time(nullptr);
            char when[32] = {};
            if (auto* tm = std::localtime(&t)) {
                std::strftime(when, sizeof(when), "%Y-%m-%d_%H-%M-%S", tm);
            }
            std::ofstream(dir / fmt::format("{}_{}.txt", name.substr(0, 40), when), std::ios::trunc) << text;
            std::vector<std::filesystem::path> files;
            for (auto const& e : std::filesystem::directory_iterator(dir, ec)) {
                if (e.is_regular_file()) {
                    files.push_back(e.path());
                }
            }
            if (files.size() > 30) {
                std::sort(files.begin(), files.end(), [](auto const& a, auto const& b) {
                    std::error_code e1, e2;
                    return std::filesystem::last_write_time(a, e1) < std::filesystem::last_write_time(b, e2);
                });
                for (size_t i = 0; i + 30 < files.size(); ++i) {
                    std::filesystem::remove(files[i], ec);
                }
            }
        }
        if (!automatic) {
            say("console {} ({} lines) + saved to console-export.txt", copied ? "copied to clipboard" : "NOT copied", exportLines.size());
        }
    }

    std::string safeName(PlayLayer* layer) {
        std::string name = layer && layer->m_level ? std::string(layer->m_level->m_levelName) : std::string("menu");
        for (auto& c : name) {
            if (!std::isalnum(static_cast<unsigned char>(c))) {
                c = '_';
            }
        }
        return name.substr(0, 40);
    }

    std::string routePreviewSummary();  // v4.15 (route_preview.inc)
    std::string killerStory(PlayerObject* player, GameObject* o);  // v4.27 (tracks.inc)
    std::string killerLooks(GameObject* o);                         // v4.29

    // v4.26: the spots that gave you trouble, so nobody has to remember a percentage: the ones you marked
    // first, then where you died most
    void troubleSummary() {
        std::vector<std::pair<int, Trouble const*>> spots;
        for (auto const& [at, t] : trouble) {
            if (t.marks > 0 || t.deaths >= 3 || t.most >= 15.f) {
                spots.emplace_back(at, &t);
            }
        }
        std::stable_sort(spots.begin(), spots.end(), [](auto const& a, auto const& b) {
            return std::pair(a.second->marks, a.second->deaths) > std::pair(b.second->marks, b.second->deaths);
        });
        fullWrite(fmt::format("trouble spots ({}):", spots.size()));
        for (size_t i = 0; i < spots.size() && i < 20; ++i) {
            auto const& t = *spots[i].second;
            std::string cause;
            int most = 0;
            for (auto const& [name, n] : t.causes) {
                if (n > most) {
                    most = n;
                    cause = name;
                }
            }
            fullWrite(fmt::format("  {:.1f}%: {}{} deaths{}, {} clicks held, {} put back, {} late clicks moved you{}", spots[i].first / 2.f,
                t.marks > 0 ? fmt::format("MARKED x{}, ", t.marks) : std::string(), t.deaths,
                most > 0 ? fmt::format(" (mostly {} x{})", cause, most) : std::string(), t.held, t.back, t.moved,
                t.moved > 0 ? fmt::format(" (up to {:.0f} units)", t.most) : std::string()));
        }
    }

    void fullClose(char const* why) {
        if (!fullLog.open) {
            return;
        }
        if (why) {
            fullWrite(fmt::format("---- summary ({})", why));
            double avg = fullLog.inputs > 0 ? fullLog.msSum / fullLog.inputs : 0.0;
            fullWrite(fmt::format("inputs {}: {} held back, {} passed | SAVED lines {}, no save lines {} | over 3 ms {}, cut off {} | "
                                  "avg {:.2f} ms, max {:.2f} ms",
                fullLog.inputs, fullLog.held, fullLog.inputs - fullLog.held, fullLog.saves, fullLog.noSaves, fullLog.slow,
                fullLog.timeouts, avg, fullLog.msMax));
            fullWrite(fmt::format("attempts {}, deaths {}, completed {}", fullLog.attempts, fullLog.deaths, fullLog.completes));
            if (buf.lateClicks || fullLog.lateFixed > 0) {  // v4.23
                fullWrite(fmt::format("late clicks: {} counted earlier, {} couldn't be fixed, {} deaths within 60t of a fixed one",
                    fullLog.lateFixed, fullLog.lateNot, fullLog.lateDeaths));
            }
            fullWrite(fmt::format("frames over 25 ms: {}", wall.slowFrames));
            if (auto preview = routePreviewSummary(); !preview.empty()) {
                fullWrite(preview);  // v4.15
            }
            std::vector<std::pair<int, int>> spots(fullLog.deathPct.begin(), fullLog.deathPct.end());
            std::sort(spots.begin(), spots.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
            std::string list;
            for (size_t i = 0; i < spots.size() && i < 12; ++i) {
                list += fmt::format("{}{}% x{}", list.empty() ? "" : ", ", spots[i].first, spots[i].second);
            }
            fullWrite("deaths by %: " + (list.empty() ? std::string("none") : list));
            troubleSummary();  // v4.26
            fullWrite(fmt::format("player clock: {:.3f} ms a tick | {} objects remembered, up to {} of them placed in one click's forecasts",
                playClock.step * 1000.0, trackCount, trackedMost));  // v4.27
            if (killSpotHits + wokeHits > 0) {
                fullWrite(fmt::format("obstacles: {} forecasts stopped by something a trigger ahead switches on, {} by something that killed you there before ({} remembered)",
                    wokeHits, killSpotHits, killSpots.size()));  // v4.29
            }
            // v4.9: what caused them, and where
            for (auto const& [cause, count] : fullLog.causes) {
                std::vector<std::pair<int, int>> where(fullLog.causePct[cause].begin(), fullLog.causePct[cause].end());
                std::sort(where.begin(), where.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
                std::string at;
                for (size_t i = 0; i < where.size() && i < 8; ++i) {
                    at += fmt::format("{}{}% x{}", at.empty() ? "" : ", ", where[i].first, where[i].second);
                }
                fullWrite(fmt::format("  {}: {} ({})", cause, count, at));
            }
            fullWrite(fmt::format("forecast checks: {} inputs compared with what really happened, {} were more than 8 units off",
                fullLog.checks, fullLog.checksOff));
            // v4.10: how close they were (whether a tighter trust check than 8 units would hold up)
            for (int m = 0; m < 2; ++m) {
                auto const& h = fullLog.errHist[m];
                if (h[0] + h[1] + h[2] + h[3] > 0) {
                    fullWrite(fmt::format("  largest error per check, {}: up to 2 units {}, 2-4 {}, 4-8 {}, over 8 {}",
                        m ? "wave / ship" : "other modes", h[0], h[1], h[2], h[3]));
                }
            }
        }
        fullFlush();
        fullLog.out.reset();  // v4.22: closed by the log's thread after its last write
        fullLog.open = false;
    }

    void fullOpen(PlayLayer* layer) {
        fullClose("level replaced");
        if (!buf.fullLogOn || !layer || !layer->m_level) {
            return;
        }
        std::error_code ec;
        auto dir = saveDir() / "logs" / "full";
        std::filesystem::create_directories(dir, ec);
        if (ec) {
            return;
        }
        std::vector<std::filesystem::path> files;
        for (auto const& e : std::filesystem::directory_iterator(dir, ec)) {
            if (e.is_regular_file()) {
                files.push_back(e.path());
            }
        }
        if (files.size() >= 40) {
            std::sort(files.begin(), files.end(), [](auto const& a, auto const& b) {
                std::error_code e1, e2;
                return std::filesystem::last_write_time(a, e1) < std::filesystem::last_write_time(b, e2);
            });
            for (size_t i = 0; i + 39 < files.size(); ++i) {
                std::filesystem::remove(files[i], ec);
            }
        }
        std::time_t t = std::time(nullptr);
        char when[32] = {};
        if (auto* tm = std::localtime(&t)) {
            std::strftime(when, sizeof(when), "%Y-%m-%d_%H-%M-%S", tm);
        }
        // reset everything but the stream
        fullLog.bytes = 0;
        fullLog.sinceFlush = 0;
        fullLog.inputs = fullLog.held = fullLog.saves = fullLog.noSaves = fullLog.slow = fullLog.timeouts = 0;
        fullLog.deaths = fullLog.attempts = fullLog.completes = 0;
        fullLog.msSum = fullLog.msMax = 0.0;
        fullLog.deathPct.clear();
        trouble.clear();  // v4.26
        marks = 0;
        fullLog.causes.clear();
        fullLog.causePct.clear();
        fullLog.checks = fullLog.checksOff = 0;
        fullLog.waveRescues = fullLog.waveRescueDeaths = 0;
        fullLog.lateFixed = fullLog.lateNot = fullLog.lateDeaths = 0;
        wall.slowFrames = 0;
        std::fill(&fullLog.errHist[0][0], &fullLog.errHist[0][0] + 8, 0);
        fullLog.lastMatterClock = -1;
        fullLog.lastKind = fullLog.lastNo = fullLog.checkNo = 0;
        fullLog.attemptInputs = fullLog.attemptHeld = 0;
        fullLog.lastInputClock = -1;
        fullLog.lastInput.clear();
        fullLog.out = std::make_shared<std::ofstream>(dir / fmt::format("{}_{}.txt", safeName(layer), when), std::ios::trunc);
        if (!*fullLog.out) {
            return;
        }
        fullLog.open = true;
        auto header = logHeader(layer, "full log");
        if (!header.empty() && header.back() == '\n') {
            header.pop_back();
        }
        fullWrite(header);
    }

    char const* modeName(PlayerObject* p) {
        return !p ? "none" : p->m_isDart ? "wave" : p->m_isShip ? "ship" : p->m_isBird ? "ufo" : p->m_isBall ? "ball"
            : p->m_isRobot ? "robot" : p->m_isSpider ? "spider" : p->m_isSwing ? "swing" : "cube";
    }

    char const* speedName(PlayerObject* p) {
        float v = p->m_playerSpeed;
        return v < 0.8f ? "0.5x" : v < 1.0f ? "1x" : v < 1.2f ? "2x" : v < 1.45f ? "3x" : "4x";
    }

    // v4.9: the running forecast check ends (your next input, or a death). A forecast that was
    // more than 8 units off gets its own line (with a death the death line says it instead).
    std::string checkText() {
        if (!logCheck.recorded || fullLog.checkNo <= 0) {
            return {};
        }
        if (logCheck.offAt >= 0) {
            // v4.13: and how the forecast and you differed there (portal / size / gravity / robot
            // drift: which one it is shows here)
            static const char* modeName[] = { "cube", "wave", "ship", "UFO", "ball", "robot", "spider", "swing" };
            auto state = [&](const std::array<float, 3>& n, CCPoint at) {
                int mode = std::clamp(static_cast<int>(n[1]), 0, 7);
                int flags = static_cast<int>(n[2]);
                return fmt::format("y {:.0f} vy {:.2f} {}{}{}", at.y, n[0], modeName[mode], flags & 2 ? " mini" : "",
                    flags & 1 ? " upside down" : "");
            };
            std::string where;
            if (logCheck.offAt < static_cast<int>(logCheck.notes.size())) {
                where = fmt::format(" | there: you {} (x {:.0f}) / forecast {} (x {:.0f})", state(logCheck.offYou, logCheck.offYouPos),
                    logCheck.offYouPos.x, state(logCheck.offGhost, logCheck.offGhostPos), logCheck.offGhostPos.x);
                if (logCheck.offYou[1] != logCheck.offGhost[1] || logCheck.offYou[2] != logCheck.offGhost[2]) {
                    where += " (mode/size/gravity differ)";
                }
                // v4.24: Kyouki 9.3%: 9 of 23 robot presses on one blue orb flipped back within 8 ticks in the
                // forecast and not in the game. What it touched there says why.
                int shown = 0;
                for (auto const& t : logCheck.touch) {
                    if (t[0] <= logCheck.offAt && shown++ < 5) {
                        where += fmt::format("{} t{} obj {}{} at {},{}", shown == 1 ? " | the forecast used:" : ",", t[0], std::abs(t[1]),
                            t[1] < 0 ? " (P2)" : "", t[2], t[3]);
                    }
                }
                // v4.30: and what you really used (Kyouki 72.7%, dual: one gravity pad, and the two disagree)
                shown = 0;
                for (int who = 0; who < 2; ++who) {
                    for (auto const& [o, tick] : buf.realUsedAt[who]) {
                        int ago = tickCount - tick;
                        if (o && ago >= 0 && ago <= st(60) && shown++ < 5) {
                            where += fmt::format("{} obj {}{} at {:.0f},{:.0f} {}t ago", shown == 1 ? " | you used:" : ",", o->m_objectID,
                                who ? " (P2)" : "", o->m_positionX, o->m_positionY, ago);
                        }
                    }
                }
            }
            return fmt::format("forecast was off: {:.0f} units at t{} (matched for {}t before){}", logCheck.maxErr, logCheck.offAt,
                logCheck.offAt, where);
        }
        if (logCheck.compared > 0) {
            if (logCheck.teleportAt >= 0) {  // v4.15
                return fmt::format("forecast matched for {}t (within {:.1f} units), then a teleport it didn't predict moved you {:.0f} units",
                    logCheck.compared, logCheck.maxErr, logCheck.teleportDist);
            }
            if (logCheck.heldAt >= 0) {  // v4.18
                return fmt::format("forecast matched for {}t (within {:.1f} units), then you were still holding after its tap and "
                                   "moved apart (a held cube re-jumps when it lands): not counted against the forecast",
                    logCheck.compared, logCheck.maxErr);
            }
            return fmt::format("forecast matched for {}t (within {:.1f} units)", logCheck.compared, logCheck.maxErr);
        }
        return {};
    }

    void fullCheckFinish(bool silent) {
        if (logCheck.recorded && fullLog.checkNo > 0 && logCheck.compared > 0) {  // v4.11: only ones with a recorded path
            ++fullLog.checks;
            {
                float e = logCheck.maxErr;
                ++fullLog.errHist[logCheck.steered ? 1 : 0][e <= 2.f ? 0 : e <= 4.f ? 1 : e <= 8.f ? 2 : 3];
            }
            if (logCheck.offAt >= 0) {
                ++fullLog.checksOff;
                if (!silent) {
                    fullWrite(fmt::format("[{:>6}] check: input #{}'s {}", logClock, fullLog.checkNo, checkText()));
                }
            }
        }
        logCheck = {};
        fullLog.checkNo = 0;
    }

    void fullInput(PlayLayer* layer, bool down, bool isPlayer1, bool held, int shift, double ms, bool checked) {
        if (!fullLog.open || !layer || !layer->m_player1) {
            return;
        }
        auto* p = (!isPlayer1 && layer->m_player2 && layer->m_gameState.m_isDualMode) ? layer->m_player2 : layer->m_player1;
        ++fullLog.inputs;
        ++fullLog.attemptInputs;
        if (held) {
            ++fullLog.held;
            ++fullLog.attemptHeld;
        }
        if (checked) {
            fullLog.msSum += ms;
            fullLog.msMax = std::max(fullLog.msMax, ms);
        }
        bool judged = checked && buf.lastBase >= -1;
        if (checked && lateAfter >= 0) {  // v4.23: made after you hit something: the cause is judged from the one before
            fullWrite(fmt::format("[{:>6}] input #{}: {}{} at {:.2f}% (x {:.0f}, y {:.0f}, {}) -> came {}t after you crashed", logClock,
                fullLog.inputs, down ? "press" : "release", isPlayer1 ? "" : " (P2)", layer->getCurrentPercent(), p->getPositionX(),
                p->getPositionY(), modeName(p), lateAfter));
            fullLog.lastInputClock = logClock;
            fullLog.lastInput = fmt::format("{} ({}t after the crash)", down ? "press" : "release", lateAfter);
            return;
        }
        std::string what = !checked ? std::string("passed (assistance off)")
                         : held      ? (shift > 0 ? fmt::format("held back {}t ({:g}f)", shift, shift * TICK) : std::string("held back"))
                                     : std::string(judged ? "passed" : "passed (not judged)");
        std::string asIs;
        if (judged) {
            if (buf.lastBase >= buf.lastHorizon && buf.lastNeedBy > 0) {
                asIs = fmt::format(" | as you did it: safe if your next input comes within {}t", buf.lastNeedBy);
            }
            else if (buf.lastBase >= buf.lastHorizon) {
                asIs = fmt::format(" | as you did it: safe ({}t)", buf.lastHorizon);
            }
            else if (buf.lastBaseCut) {
                asIs = fmt::format(" | as you did it: alive at {}t, out of time before the end", std::max(0, buf.lastBase));  // v4.13
            }
            else {
                asIs = fmt::format(" | as you did it: crash in {}t", std::max(0, buf.lastBase));
                if (buf.killerSeen && buf.killerType >= 0) {
                    asIs += fmt::format(" (obj {} type {})", buf.killerId, buf.killerType);
                }
            }
        }
        // what the forecast of what was done says (v4.9): until when it vouches for you
        if (logPending.recorded) {
            static char const* whyName[] = { "whole look-ahead", "until it lands", "until your next orb", "until a portal" };
            if (logPending.safeWhy >= 0 && logPending.safeWhy <= 3) {
                asIs += fmt::format(" | forecast: fine {} (t{})", whyName[logPending.safeWhy], logPending.safeAt);
            }
            else if (logPending.safeWhy == -3) {
                asIs += fmt::format(" | forecast: alive at t{}, not followed further", logPending.safeAt);  // v4.13
            }
            else {
                asIs += fmt::format(" | forecast: crashes at t{} without another input", logPending.safeAt);
            }
        }
        std::string cost = checked ? fmt::format(" | {:.2f} ms, {} forecasts, {} ticks", ms, buf.simRuns, buf.simTicks) : std::string();
        if (checked && buf.movingMax > 0) {
            cost += fmt::format(", {} moving{}", buf.movingMax, buf.movedAdded > 0 ? fmt::format(" (+{} added)", buf.movedAdded) : std::string());
        }
        if (checked && buf.searchCut) {
            cost += ", ran out of time";
        }
        if (checked && buf.horizonCut > 0) {
            cost += fmt::format(", look-ahead {}t", buf.horizonCut);
        }
        fullWrite(fmt::format("[{:>6}] input #{}: {}{} at {:.2f}% (x {:.0f}, y {:.0f}, {}{}{}{}, speed {}, vy {:.1f}) -> {}{}{}", logClock,
            fullLog.inputs, down ? "press" : "release", isPlayer1 ? "" : " (P2)", layer->getCurrentPercent(), p->getPositionX(),
            p->getPositionY(), modeName(p), p->m_vehicleSize < 0.9f ? " mini" : "", p->m_isOnGround ? ", on ground" : "",
            p->m_isUpsideDown ? ", upside down" : "", speedName(p), p->m_yVelocity, what, asIs, cost));

        // v4.9: an input that changes anything (a press, or one the buffer judged) ends the last
        // one's forecast check and starts its own; an unjudged release (a cube letting go) doesn't
        // v4.10: a wave / ship / robot release always changes the path (a release that only followed
        // its held press used to leave the press's held-button forecast running: "38 units off")
        bool holdMode = p->m_isDart || p->m_isShip || p->m_isRobot;
        bool matters = down || judged || logPending.recorded || holdMode;
        if (matters) {
            fullCheckFinish(false);
            bool recorded = logPending.recorded;
            if (logPending.recorded) {
                logCheck = std::move(logPending);
                logPending = {};
                fullLog.checkNo = fullLog.inputs;
            }
            fullLog.lastNo = fullLog.inputs;
            fullLog.lastKind = !checked ? 1 : held && (judged || recorded) ? 4 : !judged ? 1 : buf.lastBase >= buf.lastHorizon ? 2 : 3;
            fullLog.lastCrash = judged && buf.lastBase < buf.lastHorizon && !buf.lastBaseCut ? std::max(0, buf.lastBase) : -1;
            fullLog.lastCut = buf.searchCut || buf.simAborted || buf.lastBaseCut;
            fullLog.lastLeftAlone = checked && buf.leftAlone;  // v4.16
            fullLog.lastNeedBy = checked ? buf.lastNeedBy : -1;  // counted from your click
            fullLog.lastMatterClock = logClock;
            fullLog.lastHorizonT = checked && judged ? buf.lastHorizon + (held ? shift : 0) : 0;
        }
        fullLog.lastInputClock = logClock;
        fullLog.lastInput = fmt::format("{} {}", down ? "press" : "release", what);
    }

    // v4.9: what most likely caused a death, from the last input that mattered and its forecast
    std::string deathCause(int gap, std::string const& check, int* kindOut) {
        int k = fullLog.lastKind;
        if (fullLog.lastInputClock < 0 || k == 0) {
            *kindOut = 0;
            return "NO INPUT: you hadn't clicked this attempt";
        }
        if (k == 1) {
            *kindOut = 1;
            return "UNASSISTED: the input wasn't judged (assistance off, a mode it leaves alone, or a release that only followed its press)";
        }
        if (k == 3) {
            if (fullLog.lastLeftAlone) {  // v4.16: no timing was searched, so "too late" would be a guess
                *kindOut = 3;
                return fmt::format("LEFT ALONE: as you did it crashes in {}t; this spot's forecast went wrong earlier this session, so "
                                   "no other timing was tried",
                    std::max(0, fullLog.lastCrash));
            }
            if (fullLog.lastCut) {
                *kindOut = 2;
                if (fullLog.lastCrash < 0) {  // v4.13
                    return std::string("OUT OF TIME: the forecast of what you did ran out of time before its end, so no save was searched");
                }
                return fmt::format("OUT OF TIME: as you did it crashes in {}t, and the search ran out of time", fullLog.lastCrash);
            }
            if (fullLog.lastCrash <= st(12)) {
                *kindOut = 3;
                return fmt::format("TOO LATE: your click came {}t before the crash; no later timing dodges it", fullLog.lastCrash);
            }
            *kindOut = 4;
            return fmt::format("NO TIMING WORKED: as you did it crashes in {}t, and so does every timing the buffer can wait for",
                fullLog.lastCrash);
        }
        // safe as you did it (2) or held back (4)
        char const* after = k == 4 ? " (after a save)" : "";
        if (fullLog.lastNeedBy > 0 && gap >= fullLog.lastNeedBy) {
            *kindOut = 5;
            return fmt::format("NEXT INPUT LATE{}: it needed your next input within {}t", after, fullLog.lastNeedBy);
        }
        bool checkedRun = fullLog.checkNo == fullLog.lastNo && fullLog.checkNo > 0;
        if (checkedRun && logCheck.safeWhy >= 1 && logCheck.safeWhy <= 3 && gap > logCheck.safeAt + st(4)) {
            static char const* whyName[] = { "", "landed", "reached your next orb", "reached a portal" };
            *kindOut = 5;
            return fmt::format("NEXT INPUT LATE{}: the forecast {} at t{} and your next input was needed after that", after,
                whyName[logCheck.safeWhy], logCheck.safeAt);
        }
        // v4.10: the forecast only vouches for its look-ahead; a death well after it, with no input
        // since, is a later obstacle you didn't click for (these were "FORECAST WRONG ... 119t after")
        int lookAhead = checkedRun && (logCheck.safeWhy == 0 || logCheck.safeWhy == -3) ? logCheck.safeAt : fullLog.lastHorizonT;
        if (lookAhead > 0 && gap > lookAhead) {  // (v4.29: from the first tick past it)
            *kindOut = 5;
            return fmt::format("NEXT INPUT LATE{}: the forecast looks {}t ahead and you died {}t after the click with no input since",
                after, lookAhead, gap);
        }
        // v4.10: a wave / ship / ufo forecast assumes you turn again; without that it crashes at
        // safeAt. A death there or after it is your next input coming too late, not a wrong forecast.
        if (checkedRun && logCheck.safeWhy == -1 && gap + st(1) >= logCheck.safeAt) {
            *kindOut = 5;
            return fmt::format("NEXT INPUT LATE{}: without another input its forecast crashes at t{}, and you died at t{}", after,
                logCheck.safeAt, gap);
        }
        // v4.18: it matched until you held on past its tap (a held cube re-jumps when it lands)
        if (checkedRun && logCheck.heldAt >= 0 && gap >= logCheck.heldAt) {
            *kindOut = 5;
            return fmt::format("YOUR HOLD{}: the forecast matched you for {}t, then you were still holding after its tap (a held cube "
                               "re-jumps when it lands) and the run went elsewhere; you died {}t after the click",
                after, logCheck.heldAt, gap);
        }
        *kindOut = 6;
        if (checkedRun && logCheck.offAt >= 0) {
            return fmt::format("FORECAST WRONG{}: {}", after, check);
        }
        if (checkedRun && logCheck.safeWhy == -1) {
            return fmt::format("FORECAST WRONG{}: you died at t{}, before the t{} crash its forecast had (and it matched within {:.1f} units)",
                after, gap, logCheck.safeAt, logCheck.maxErr);
        }
        return fmt::format("FORECAST WRONG{}: it said you'd be fine{}, you died {}t after the click", after,
            checkedRun ? fmt::format(" until t{}", logCheck.safeAt) : std::string(), gap);
    }

    void fullDeath(PlayLayer* layer, PlayerObject* player, GameObject* object) {
        if (!fullLog.open || !layer || !player) {
            return;
        }
        ++fullLog.deaths;
        float pct = layer->getCurrentPercent();
        ++fullLog.deathPct[static_cast<int>(pct)];
        std::string by = object ? fmt::format("obj {} (type {}) at dx {:.1f} dy {:.1f}", object->m_objectID, static_cast<int>(object->m_objectType),
                                      object->getPositionX() - player->getPositionX(), object->getPositionY() - player->getPositionY())
                                : std::string("no object (crushed / out of bounds)");
        std::string story = killerStory(player, object) + killerLooks(object);  // v4.27, v4.29
        int gap = fullLog.lastInputClock >= 0 ? std::max(0, logClock - lateLag - fullLog.lastInputClock) : -1;
        std::string last = gap >= 0 ? fmt::format("last input {}t before: {}", gap, fullLog.lastInput) : std::string("no input yet");
        // v4.10: the cause is judged from the last input that changed anything (input #N); an
        // unjudged cube release after it doesn't restart the count
        int gapM = fullLog.lastMatterClock >= 0 ? std::max(0, logClock - lateLag - fullLog.lastMatterClock) : gap;
        if (gapM != gap && gapM >= 0 && fullLog.lastNo > 0) {
            last += fmt::format(" (judged from input #{}, {}t before)", fullLog.lastNo, gapM);
        }
        std::string check = checkText();
        int kind = 0;
        std::string cause = deathCause(gapM >= 0 ? gapM : 0, check, &kind);
        if (logClock >= buf.waveRescueClock && logClock - buf.waveRescueClock <= st(30)) {
            ++fullLog.waveRescueDeaths;
            last += fmt::format(" | {}t after a WAVE RESCUE", logClock - buf.waveRescueClock);
        }
        if (lateWatch.active && logClock - lateWatch.tick <= st(60)) {  // v4.22
            ++fullLog.lateDeaths;
            last += fmt::format(" | {}t after a LATE CLICK", logClock - lateWatch.tick);
        }
        fullCheckFinish(true);
        std::string key = cause.substr(0, cause.find_first_of(":("));
        while (!key.empty() && key.back() == ' ') {
            key.pop_back();
        }
        ++fullLog.causes[key];
        ++fullLog.causePct[key][static_cast<int>(pct)];
        auto& spot = troubleAt(pct);  // v4.26
        ++spot.deaths;
        ++spot.causes[key];
        fullWrite(fmt::format("[{:>6}] DEATH #{} at {:.2f}% (x {:.0f}, y {:.0f}, {}{}, speed {}) by {}{} | cause: {} | {}{} | this attempt: {} inputs, {} held back",
            logClock, fullLog.deaths, pct, player->getPositionX(), player->getPositionY(), modeName(player),
            player == layer->m_player2 ? ", P2" : "", speedName(player), by, story, cause, last,
            check.empty() || kind == 6 ? std::string() : " | " + check, fullLog.attemptInputs, fullLog.attemptHeld));
        fullLog.lastKind = 0;
        fullFlush();  // v4.14: you just died, nothing is being clicked
    }

    void fullAttempt(PlayLayer* layer) {
        if (!fullLog.open || !layer) {
            return;
        }
        ++fullLog.attempts;
        if (fullLog.attempts == 1 && layer->m_level) {
            // v4.8: here, not when the file opens (the level isn't built yet then: "0 objects, length 0")
            fullWrite(fmt::format("level id {}, {} objects, length {:.0f}", layer->m_level->m_levelID.value(),
                layer->m_objects ? layer->m_objects->count() : 0, layer->m_levelLength));
        }
        fullLog.attemptInputs = fullLog.attemptHeld = 0;
        fullLog.lastInputClock = -1;
        fullLog.lastMatterClock = -1;
        fullLog.lastKind = 0;
        logCheck = {};
        fullLog.checkNo = 0;
        float speed = CCDirector::get()->getScheduler()->getTimeScale();  // v4.19
        fullWrite(fmt::format("[{:>6}] --- attempt {}{} from {:.2f}%{} | {}", logClock, fullLog.attempts,
            layer->m_isPracticeMode ? " (practice)" : "", layer->getCurrentPercent(),
            std::abs(speed - 1.f) > 0.004f ? fmt::format(" at {:.2f}x speed", speed) : std::string(), stageText()));
    }

    std::string stageText() {
        if (!buf.enabled) {
            return "Buffer: OFF";
        }
        if (buf.perMode) {
            return fmt::format("Buffer: per mode{}", buf.train ? " [training]" : "");
        }
        return fmt::format("Buffer{}: {:g}f / wave {:g}f{}", STAGES[buf.stage].custom ? " (custom)" : "", buf.ticksAll * TICK,
            buf.ticksWave * TICK, buf.train ? " [training]" : "");
    }

