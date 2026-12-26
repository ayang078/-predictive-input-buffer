// part: keybinds.inc - Keybinds, the killswitch, the update check, and the main menu hook.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
// v2.81: Geode keybinds (mod settings or Geode's keybinds popup; work without F keys too).
namespace {
    void refreshAssistanceDisplay() {
        if (auto* layer = GameManager::get()->m_playLayer; layer && layer == buf.owner) {
            assist::OffDot::sync(layer, assistanceOn());
        }
        BufferMenu::refreshStates();
    }

    // v3.7.5 killswitch: all assistance off (your input goes straight to the game) or back on.
    // Remembered until you press it again.
    void toggleKill() {
        buf.killed = !buf.killed;
        Mod::get()->setSavedValue<bool>("killed", buf.killed);
        auto* layer = GameManager::get()->m_playLayer;
        if (buf.killed) {
            bool physical = wide::st.physical;
            lateForget();
            resetPending();
            wideForget();
            if (layer && buf.appliedInput != physical) {
                buf.isPlayer1 = true;
                sendButton(layer, physical);  // the game gets exactly what you're holding
            }
            buf.realInput = buf.appliedInput = physical;
        }
        say("killswitch: assistance {}", buf.killed ? "OFF" : "ON");
        refreshAssistanceDisplay();
    }

    void toggleAssistance() {
        if (cbfprofile::delayTicks() > 0) {
            toggleKill();
            return;
        }
        auto* mod = Mod::get();
        auto delay = std::clamp<int64_t>(mod->getSavedValue<int64_t>("last-delay", 16), 1, 48);
        mod->setSettingValue<int64_t>("delay-ticks", delay);
        if (buf.killed) toggleKill();
    }

    void setupAssistanceMenuSettings() {
        static int64_t lastDelay = cbfprofile::delayTicks();
        listenForSettingChanges<int64_t>("delay-ticks", [](int64_t value) {
            auto delay = std::clamp<int64_t>(value, 0, 48);
            if (delay == lastDelay) return;
            if (delay == 0 && lastDelay > 0) {
                Mod::get()->setSavedValue<int64_t>("last-delay", lastDelay);
                if (!buf.killed) {
                    // Once disabled, the physics step no longer drains either queue.
                    bool physical = buf.isPlayer1 && (wide::st.engaged || wide::st.shipBlocked)
                        ? wide::st.physical : buf.realInput;
                    lateForget();
                    resetPending();
                    wideForget();
                    if (auto* layer = GameManager::get()->m_playLayer; layer && layer == buf.owner &&
                        !autoplay.active && layer->m_player1 && !layer->m_player1->m_isDead &&
                        buf.appliedInput != physical) {
                        sendButton(layer, physical);
                    }
                    buf.realInput = physical;
                }
            }
            lastDelay = delay;
            readSettings();
            refreshAssistanceDisplay();
        });
        for (auto* key : { "rescue-inputs", "plan-ahead", "macro-guide", "ship-assist", "route-preview", "full-log" }) {
            listenForSettingChanges<bool>(key, [](bool) {
                readSettings();
                if (auto* layer = GameManager::get()->m_playLayer; layer && layer == buf.owner) {
                    guideLoad(layer, false);  // v4.2: the guide (un)loads with its switch
                }
                refreshAssistanceDisplay();
            });
        }
        listenForSettingChanges<asp::fs::Path>("macro-guide-file", [](asp::fs::Path) {
            if (auto* layer = GameManager::get()->m_playLayer; layer && layer == buf.owner) {
                guideLoad(layer, true);  // v4.2: a new guide macro picked
            }
        });
        for (auto* key : { "lookahead-ticks" }) {
            listenForSettingChanges<int64_t>(key, [](int64_t) { readSettings(); });
        }
    }

    void keyAction(int action) {
        if (action == 6) {
            toggleAssistance();
            return;
        }
        if (action == 7) {  // v4.22
            auto* mod = Mod::get();
            bool on = !mod->getSettingValue<bool>("rescue-inputs");
            mod->setSettingValue<bool>("rescue-inputs", on);
            say("late clicks switched {}", on ? "ON" : "OFF");
            Notification::create(on ? "Late clicks ON" : "Late clicks OFF", NotificationIcon::None, 0.8f)->show();
            BufferMenu::refreshStates();
            return;
        }
        auto* layer = GameManager::get()->m_playLayer;
        if (action == 8) {  // v4.26: "something felt off just now"
            if (!layer || !fullLog.open) {
                return;
            }
            float pct = layer->getCurrentPercent();
            ++troubleAt(pct).marks;
            auto* p = layer->m_player1;
            fullWrite(fmt::format("[{:>6}] ======== MARK #{} at {:.2f}% (x {:.0f}, {}): you pressed the mark key, look at the inputs above", logClock,
                ++marks, pct, p ? p->getPositionX() : 0.f, p ? modeName(p) : "no player"));
            Notification::create(fmt::format("Marked {:.1f}%", pct), NotificationIcon::None, 0.6f)->show();
            return;
        }
        if (action == 1) {
            // v4.8: the menu key works anywhere in the game (it was only in a level or on the main menu)
            auto* scene = CCDirector::get()->getRunningScene();
            if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) {
                return;  // between two screens
            }
            if (layer && !layer->m_isPaused && !layer->m_hasCompletedLevel) {
                layer->pauseGame(true);
            }
            BufferMenu::open();
            return;
        }
        if (!layer) {
            return;
        }
        switch (action) {
            case 0:
                cycleStage();
                break;
            case 2:
                exportConsole();
                break;
            case 3:
                buf.panelOpen = !buf.panelOpen;
                refreshPanel();
                break;
            case 4:
                buf.showPath = !buf.showPath;
                if (buf.pathNode) {
                    buf.pathNode->clear();
                }
                say("path view {}", buf.showPath ? "on" : "off");
                break;
            case 5:
                memory.clear();
                pending.active = false;
                memoryDirty = true;
                saveMemory();
                say("memory for this level cleared");
                break;
        }
    }

    void setupKeybinds() {
        // v4.15: only the keys that are still settings (the four compatibility keys are gone)
        std::pair<char const*, int> binds[] = { { "bind-menu", 1 }, { "bind-export", 2 }, { "bind-toggle", 6 }, { "bind-rescue", 7 }, { "bind-mark", 8 } };
        for (auto [key, action] : binds) {
            listenForKeybindSettingPresses(key, [action](Keybind const&, bool down, bool repeat, double) {
                if (down && !repeat) {
                    keyAction(action);
                }
                return false;
            });
        }
    }

    // v2.81 update check: once per game start, reads the version in the public repo's mod.json
    // (in the background) and says so on the main menu if a newer one is out.
    constexpr char const* REPO_URL = "https://github.com/raresdalas1009/-predictive-input-buffer";
    std::string latestVersion;
    bool updateChecked = false;
    bool updateShown = false;

    // v2.91 auto update: "Update now" downloads the .geode from the latest GitHub release and
    // puts it in place of this one; the new version loads on the next start. The file is only
    // installed if it really is this mod and a newer version than the one running.
    constexpr bool INSTALL_UPDATES = true;
    constexpr char const* RELEASE_API = "https://api.github.com/repos/raresdalas1009/-predictive-input-buffer/releases/latest";
    bool updating = false;
    std::string latestAssetUrl;  // v2.98: the .geode of the release the popup is about
    std::string latestNotes;     // test 90: what's new, from the CBF site
    bool updateAnywhere = false; // test 90: a check from the window shows its popup wherever you are

    // v2.98: the newest GitHub release and its .geode download (empty url if it has none)
    std::string releaseAsset(matjson::Value const& release) {
        auto assets = release["assets"];
        if (assets.isArray()) {
            for (auto const& asset : assets) {
                auto name = asset["name"].asString().unwrapOr("");
                if (name.size() > 6 && name.ends_with(".geode")) {
                    return asset["browser_download_url"].asString().unwrapOr("");
                }
            }
        }
        return "";
    }

    Result<VersionInfo> packageVersion(ByteVector const& data) {
        GEODE_UNWRAP_INTO(auto unzip, file::Unzip::create(ByteSpan(data)));
        GEODE_UNWRAP_INTO(auto bytes, unzip.extract("mod.json"));
        auto json = matjson::parse(std::string_view(reinterpret_cast<char const*>(bytes.data()), bytes.size()));
        if (json.isErr()) {
            return Err("the download has no readable mod.json");
        }
        auto info = json.unwrap();
        if (info["id"].asString().unwrapOr("") != Mod::get()->getID()) {
            return Err("the download is a different mod");
        }
        GEODE_UNWRAP_INTO(auto version, info["version"].asString());
        return VersionInfo::parse(version);
    }

    void updateDone(bool ok, std::string message) {
        updating = false;
        say("update: {}", message);
        if (!ok) {
            createQuickPopup("Update failed", message + "\nYou can still get it from the GitHub page.", "OK", "Open page",
                [](FLAlertLayer*, bool open) {
                    if (open) {
                        web::openLinkInBrowser(std::string(REPO_URL));
                    }
                });
            return;
        }
        createQuickPopup("Updated!", message + "\nRestart the game to use it.", "Later", "Restart", [](FLAlertLayer*, bool restart) {
            if (restart) {
                game::restart(true);
            }
        });
    }

    void installUpdate() {
        // Self-update is off in the v6 port: it would replace this build with the
        // original author's release for an older Geode / GD version.
        say("update: self-update is off in this build");
        return;
        if (updating) {
            return;
        }
        updating = true;
        say("update: downloading...");
        std::thread([url = latestAssetUrl]() mutable {
            auto fail = [](std::string why) {
                queueInMainThread([why] { updateDone(false, why); });
            };
            if (url.empty()) {
                auto res = web::WebRequest()
                    .timeout(asp::Duration::fromSecs(15))
                    .userAgent("ClickBeforeFrames")
                    .header("Accept", "application/vnd.github+json")
                    .getSync(RELEASE_API);
                if (!res.ok()) {
                    return fail(fmt::format("Couldn't reach GitHub (error {}).", res.code()));
                }
                auto json = res.json();
                if (json.isErr()) {
                    return fail("GitHub sent something unexpected.");
                }
                url = releaseAsset(json.unwrap());
            }
            if (url.empty()) {
                return fail("The latest release has no .geode file yet.");
            }
            auto file = web::WebRequest()
                .timeout(asp::Duration::fromSecs(120))
                .userAgent("ClickBeforeFrames")
                .followRedirects(true)
                .getSync(url);
            if (!file.ok()) {
                return fail(fmt::format("The download failed (error {}).", file.code()));
            }
            auto data = std::move(file).data();
            auto version = packageVersion(data);
            if (version.isErr()) {
                return fail("The downloaded file isn't a valid Click Before Frames build.");
            }
            auto newVersion = version.unwrap();
            if (!(newVersion > Mod::get()->getVersion())) {
                return fail(fmt::format("The newest download is {} and you already have {}: it isn't published yet.",
                    newVersion.toVString(), Mod::get()->getVersion().toVString()));
            }
            auto written = file::writeBinarySafe(Mod::get()->getPackagePath(), ByteSpan(data));
            if (written.isErr()) {
                return fail("Couldn't write the new file into the mods folder.");
            }
            std::string done = fmt::format("Installed {}.", newVersion.toVString());
            queueInMainThread([done] { updateDone(true, done); });
        }).detach();
    }

    void showUpdatePopup() {
        if (updateShown || latestVersion.empty() || !CCScene::get()) {
            return;
        }
        updateShown = true;
        say("update: {} is out (you have {})", latestVersion, Mod::get()->getVersion().toVString());
        createQuickPopup("Click Before Frames", fmt::format("<cp>{}</c> is out! You have {}.{}", latestVersion,
            Mod::get()->getVersion().toVString(), latestNotes.empty() ? std::string() : "\n\n" + latestNotes), "Later", INSTALL_UPDATES ? "Update now" : "Open page", [](FLAlertLayer*, bool yes) {
                if (!yes) {
                    return;
                }
                if (INSTALL_UPDATES) {
                    installUpdate();
                }
                else {
                    web::openLinkInBrowser(std::string(REPO_URL));
                }
            });
    }

    void checkForUpdate();

    // test 90: the window's Updates button
    bool updateAvailable() {
        return !latestVersion.empty() && !latestAssetUrl.empty();
    }

    std::string updateButtonText() {
        if (updating) {
            return "Updating...";
        }
        if (!account::isLinked()) {
            return "Updates: Link Account";
        }
        return updateAvailable() ? "Update to " + latestVersion : std::string("Check for Updates");
    }

    void manualUpdate() {
        if (updating) {
            return;
        }
        if (!account::isLinked()) {
            say("update: link this game to your Discord first (Account tab)");
            return;
        }
        if (updateAvailable()) {
            installUpdate();
            return;
        }
        updateAnywhere = true;
        updateChecked = false;
        updateShown = false;
        say("update: checking...");
        checkForUpdate();
    }

    void checkForUpdate() {
        return;  // self-update is off in the v6 port (see installUpdate)
        if (updateChecked || (!updateAnywhere && !cbfSetting<bool>("check-updates"))) {
            return;
        }
        if (!account::isLinked()) {
            return;  // test 92: updates are for linked games
        }
        updateChecked = true;
        // v2.98: the check reads the newest GitHub release, the same file "Update now" installs
        // (it used to read the code's version, which could be ahead of the newest release: the
        // popup said "v2.97 is out" and the install then found only v2.95)
        std::thread([] {
            // test 90: the version uploaded on the CBF site's admin page comes first (GitHub otherwise)
            if (!std::string_view(online::URL).empty()) {
                auto site = web::WebRequest().timeout(asp::Duration::fromSecs(10)).userAgent("ClickBeforeFrames")
                    .getSync(std::string(online::URL) + "/api/latest");
                if (site.ok()) {
                    if (auto j = site.json(); j.isOk()) {
                        auto v = j.unwrap();
                        auto ver = VersionInfo::parse(v["version"].asString().unwrapOr(""));
                        if (ver.isOk() && ver.unwrap() > Mod::get()->getVersion()) {
                            std::string name = ver.unwrap().toVString();
                            std::string url = std::string(online::URL) + "/download/latest";
                            std::string notes = v["notes"].asString().unwrapOr("");
                            queueInMainThread([name, url, notes] {
                                latestVersion = name;
                                latestAssetUrl = url;
                                latestNotes = notes;
                                say("update: {} is on the CBF site{}", name, notes.empty() ? "" : ": " + notes);
                                auto* scene = CCScene::get();
                                if (updateAnywhere || (scene && scene->getChildByID("MenuLayer"))) {
                                    showUpdatePopup();
                                }
                            });
                            return;
                        }
                        if (ver.isOk()) {
                            if (updateAnywhere) {
                                queueInMainThread([] { say("update: you have the newest version ({})", Mod::get()->getVersion().toVString()); });
                            }
                            return;  // the site has nothing newer: that's the newest
                        }
                    }
                }
            }
            auto res = web::WebRequest()
                .timeout(asp::Duration::fromSecs(10))
                .userAgent("ClickBeforeFrames")
                .header("Accept", "application/vnd.github+json")
                .getSync(RELEASE_API);
            if (!res.ok()) {
                return;
            }
            auto json = res.json();
            if (json.isErr()) {
                return;
            }
            auto release = json.unwrap();
            std::string url = releaseAsset(release);
            if (url.empty()) {
                return;
            }
            auto latest = VersionInfo::parse(release["tag_name"].asString().unwrapOr(""));
            if (latest.isErr()) {
                latest = VersionInfo::parse(release["name"].asString().unwrapOr(""));
            }
            if (latest.isErr()) {
                // a release named something else: the version inside its .geode decides
                auto file = web::WebRequest()
                    .timeout(asp::Duration::fromSecs(60))
                    .userAgent("ClickBeforeFrames")
                    .followRedirects(true)
                    .getSync(url);
                if (!file.ok()) {
                    return;
                }
                auto data = std::move(file).data();
                latest = packageVersion(data);
            }
            if (latest.isErr() || !(latest.unwrap() > Mod::get()->getVersion())) {
                return;
            }
            std::string name = latest.unwrap().toVString();
            queueInMainThread([name, url] {
                latestVersion = name;
                latestAssetUrl = url;
                auto* scene = CCScene::get();
                if (scene && scene->getChildByID("MenuLayer")) {
                    showUpdatePopup();
                }
            });
        }).detach();
    }
}

$on_mod(Loaded) {
    CBF_STEP("loaded: keybinds");
    buf.killed = Mod::get()->getSavedValue<bool>("killed", false);  // v3.7.5 killswitch
    setupAssistanceMenuSettings();
    setupKeybinds();
    online::start();
    account::refresh();  // test 92: is this game linked (autoplay and updates need it)
    CBF_STEP("loaded: keybinds done");
    // v2.99.3: shows in the log whether the game reaches its first frame (iOS start crash hunt)
    queueInMainThread([] { CBF_STEP("first frame"); });
}

// the main menu: a heart button that opens the menu (with the other buttons at the bottom),
// and the update check
class $modify(BufMenuLayer, MenuLayer) {
    bool init() {
        CBF_STEP("main menu: game's menu");
        if (!MenuLayer::init()) {
            return false;
        }
        // v4.9.1: no menu button on the main menu any more (the menu key opens the menu anywhere)
        CBF_STEP("main menu: update check");
        checkForUpdate();
        CBF_STEP("main menu: done");
        if (!latestVersion.empty() && !updateShown) {
            queueInMainThread([] { showUpdatePopup(); });
        }
        return true;
    }

};

