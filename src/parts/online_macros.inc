// part: online_macros.inc - Online macros (Hyperbolus).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // ===== test 69: online macros from Hyperbolus (hyperbolus.net, used with its owner's OK) =====
    // With no macro of your own for the level, the level's page on Hyperbolus is read once: its GDR
    // macros (the archive lists 12 a page), approved ones first, then the most downloaded, skipping
    // ones whose notes say they need noclip. The first that reads as a GDR macro for this level is
    // saved in the macros folder (so it's there next time, and you can delete it) and replayed from
    // the next attempt. Off with the "Online Macros" setting.
    std::set<int> onlineMacroTried;

    // alpha.30: Click Before Frames' Astral converter (web/astral-converter)
    constexpr char const* ASTRAL_CONVERTER = "https://cbf-astral.j6m7hh99sg.workers.dev";

    struct OnlineMacro {
        std::string file, url, author, notes;
        std::string source = "Hyperbolus";  // alpha.29: or MacroDash; alpha.30: or Astral
        double gameVersion = 0.0;  // alpha.30: as the site says (Astral's converted files don't carry it)
        bool approved = false;
        int downloads = 0;
    };

    std::string lower(std::string s) {
        for (auto& c : s) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return s;
    }

    // the page's data: <script data-page="app" type="application/json">{...}</script>
    std::optional<matjson::Value> hyperbolusPage(std::string const& url) {
        auto res = web::WebRequest().timeout(asp::Duration::fromSecs(20)).userAgent("ClickBeforeFrames").getSync(url);
        if (!res.ok()) {
            return std::nullopt;
        }
        auto html = res.string().unwrapOr("");
        std::string_view open = R"(<script data-page="app" type="application/json">)";
        auto a = html.find(open);
        if (a == std::string::npos) {
            return std::nullopt;
        }
        a += open.size();
        auto b = html.find("</script>", a);
        if (b == std::string::npos) {
            return std::nullopt;
        }
        auto parsed = matjson::parse(std::string_view(html).substr(a, b - a));
        if (parsed.isErr()) {
            return std::nullopt;
        }
        return parsed.unwrap();
    }

    void fetchOnlineMacro(int levelId) {
        if (levelId <= 0 || !cbfSetting<bool>("online-macros") || onlineMacroTried.contains(levelId)) {
            return;
        }
        onlineMacroTried.insert(levelId);
        say("autoplay: looking for a macro of this level on Hyperbolus, MacroDash and Astral...");
        std::filesystem::path dir = macroDir();
        std::string levelName;
        if (auto* pl = GameManager::get()->m_playLayer; pl && pl->m_level && pl->m_level->m_levelID.value() == levelId) {
            levelName = pl->m_level->m_levelName;
        }
        // alpha.18: your TPS (the setting); a macro at another one is played at its own (Macro Plays At Its TPS)
        double tps = static_cast<double>(std::max<int64_t>(240, cbfSetting<int64_t>("tps")));
        bool autoTps = cbfSetting<bool>("macro-auto-tps");
        std::string bad = "|" + Mod::get()->getSavedValue<std::string>(fmt::format("macro-bad2-{}", levelId), "") + "|";  // alpha.6: a new list (macros dropped before for another TPS are tried again)
        std::thread([levelId, dir, tps, bad, autoTps, levelName] {
            auto tell = [](std::string msg) { queueInMainThread([msg] { say("{}", msg); }); };
            std::vector<OnlineMacro> list;
            int last = 1;
            for (int page = 1; page <= std::min(last, 8); ++page) {
                // test 71: Hyperbolus's own API (the level page's data before)
                std::optional<matjson::Value> data;
                auto api = web::WebRequest().timeout(asp::Duration::fromSecs(20)).userAgent("ClickBeforeFrames")
                    .getSync(fmt::format("https://hyperbolus.net/api/macros?level_id={}&format=gdr&page={}", levelId, page));
                if (api.ok()) {
                    if (auto j = api.json(); j.isOk()) {
                        auto wrapped = matjson::Value::object();
                        wrapped["props"] = matjson::Value::object();
                        wrapped["props"]["replays"] = j.unwrap();
                        data = wrapped;
                    }
                }
                if (!data) {
                    data = hyperbolusPage(fmt::format("https://hyperbolus.net/level/{}/replays?page={}", levelId, page));
                }
                if (!data) {
                    if (page == 1) {
                        tell("autoplay: Hyperbolus has no macros of this level (or couldn't be reached)");
                    }
                    break;
                }
                auto& replays = (*data)["props"]["replays"];
                last = static_cast<int>(replays["last_page"].asInt().unwrapOr(1));
                if (!replays["data"].isArray()) {
                    break;
                }
                for (auto const& r : replays["data"]) {
                    if (r["format"].asString().unwrapOr("") != "gdr" || !r["files"].isArray() || r["files"].size() == 0) {
                        continue;
                    }
                    auto const& f = r["files"][0];
                    OnlineMacro o;
                    o.file = f["filename"].asString().unwrapOr("");
                    o.url = f["url"].asString().unwrapOr("");
                    o.downloads = static_cast<int>(f["downloads"].asInt().unwrapOr(0));
                    o.author = r["author"].isObject() ? r["author"]["name"].asString().unwrapOr("") : "";
                    o.notes = r["notes"].isString() ? r["notes"].asString().unwrapOr("") : "";
                    o.approved = !r["approved_at"].isNull();
                    auto name = lower(o.file);
                    bool gdrFile = name.ends_with(".gdr") || name.ends_with(".gdr.json") || name.ends_with(".json");
                    auto notes = lower(o.notes);
                    bool noclip = notes.find("noclip") != std::string::npos && notes.find("no noclip") == std::string::npos &&
                        notes.find("no need noclip") == std::string::npos && notes.find("without noclip") == std::string::npos &&
                        notes.find("no need for noclip") == std::string::npos;
                    if (gdrFile && !noclip && o.url.rfind("https://hyperbolus.net/", 0) == 0) {
                        list.push_back(std::move(o));
                    }
                }
            }
            // alpha.29: MacroDash (a collection of hard demons' macros on GitHub), by the level's name; the
            // file's own level id is checked when it's read
            if (!levelName.empty()) {
                auto norm = [](std::string const& v) {
                    std::string out;
                    for (unsigned char c : v) {
                        if (std::isalnum(c)) {
                            out += static_cast<char>(std::tolower(c));
                        }
                    }
                    return out;
                };
                std::string want = norm(levelName);
                std::string base = "https://raw.githubusercontent.com/downupstudio/macrodash/main/";
                auto idx = web::WebRequest().timeout(asp::Duration::fromSecs(15)).userAgent("ClickBeforeFrames").getSync(base + "macros-data.js");
                if (idx.ok() && !want.empty()) {
                    std::string js = idx.string().unwrapOr("");
                    auto field = [](std::string const& chunk, std::string const& key) -> std::string {
                        auto k = chunk.find(key + ":");
                        if (k == std::string::npos) {
                            return "";
                        }
                        auto q1 = chunk.find('"', k);
                        auto q2 = q1 == std::string::npos ? q1 : chunk.find('"', q1 + 1);
                        return q2 == std::string::npos ? "" : chunk.substr(q1 + 1, q2 - q1 - 1);
                    };
                    for (size_t at = js.find("title:"); at != std::string::npos;) {
                        size_t next = js.find("title:", at + 6);
                        std::string chunk = js.substr(at, next == std::string::npos ? std::string::npos : next - at);
                        std::string title = field(chunk, "title"), path = field(chunk, "gdr");
                        if (norm(title) == want && path.rfind("macros/", 0) == 0 && path.find("..") == std::string::npos) {
                            OnlineMacro o;
                            o.source = "MacroDash";
                            o.file = path.substr(7);
                            o.url = base + path;
                            list.push_back(std::move(o));
                        }
                        at = next;
                    }
                }
            }
            // alpha.30: Astral's macro database (its own .ast format: converted to GDR by Click Before
            // Frames' converter, with Astral's own converter, used with the Astral developer's permission)
            if (!levelName.empty()) {
                std::string q;
                for (unsigned char c : levelName) {
                    if (std::isalnum(c) || c == '-' || c == '_' || c == '.') {
                        q += static_cast<char>(c);
                    }
                    else {
                        q += fmt::format("%{:02X}", c);
                    }
                }
                auto res = web::WebRequest().timeout(asp::Duration::fromSecs(15)).userAgent("ClickBeforeFrames")
                    .getSync(fmt::format("https://astral-api.gwddos.workers.dev/api/macros?page=1&limit=50&search={}", q));
                if (res.ok()) {
                    if (auto j = res.json(); j.isOk() && j.unwrap()["macros"].isArray()) {
                        for (auto const& it : j.unwrap()["macros"]) {
                            std::string id = it["level_id"].isString() ? it["level_id"].asString().unwrapOr("") : std::to_string(it["level_id"].asInt().unwrapOr(0));
                            std::string fileName = it["file_name"].asString().unwrapOr("");
                            if (id != std::to_string(levelId) || fileName.empty() || !fileName.ends_with(".ast")) {
                                continue;
                            }
                            bool okName = fileName.size() < 120 && fileName.find("..") == std::string::npos &&
                                std::all_of(fileName.begin(), fileName.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '.' || c == '-'; });
                            if (!okName) {
                                continue;
                            }
                            OnlineMacro o;
                            o.source = "Astral";
                            o.file = fileName;
                            o.url = std::string(ASTRAL_CONVERTER) + "/convert?file=" + fileName;
                            o.author = it["macro_author"].isString() ? it["macro_author"].asString().unwrapOr("") : "";
                            o.notes = it["description"].isString() ? it["description"].asString().unwrapOr("") : "";
                            o.downloads = it["downloads"].isNumber() ? static_cast<int>(it["downloads"].asInt().unwrapOr(0)) : 0;
                            o.gameVersion = std::atof(it["game_version"].asString().unwrapOr("0").c_str());
                            list.push_back(std::move(o));
                        }
                    }
                }
            }
            if (list.empty()) {
                return tell("autoplay: Hyperbolus, MacroDash and Astral have no macro of this level it can use");
            }
            std::stable_sort(list.begin(), list.end(), [](OnlineMacro const& a, OnlineMacro const& b) {
                if (a.approved != b.approved) {
                    return a.approved;
                }
                return a.downloads > b.downloads;
            });
            // test 77: up to 8 are downloaded and read; the one made at your TPS on the newest GD
            // (2.207+ first: macros from older 2.2 versions can go wrong in 2.2081), then approved, then
            // the most downloaded. Ones that failed you before are skipped.
            struct Pick {
                OnlineMacro o;
                Macro m;
                std::vector<uint8_t> data;
            };
            std::vector<Pick> picks;
            int skippedBad = 0;
            std::map<int, int> otherTps;  // test 86: macros made at another TPS (which, how many)
            bool anyLdm = false;
            for (size_t i = 0; i < list.size() && i < 8; ++i) {
                auto const& o = list[i];
                if (bad.find("|" + o.url + "|") != std::string::npos) {
                    ++skippedBad;
                    continue;
                }
                auto file = web::WebRequest().timeout(asp::Duration::fromSecs(60)).userAgent("ClickBeforeFrames").followRedirects(true).getSync(o.url);
                if (!file.ok()) {
                    continue;
                }
                auto bytes = std::move(file).data();
                std::vector<uint8_t> data(bytes.begin(), bytes.end());
                std::string why;
                auto m = parseMacro(data, o.file, why);
                if (m && o.source == "Astral") {
                    // its converted file has a placeholder level id and GD version: the site's are used
                    m->levelId = levelId;
                    if (o.gameVersion > 0.0) {
                        m->gameVersion = o.gameVersion;
                    }
                    m->author = o.author;
                    m->bot = "Astral";
                }
                if (m && (m->levelId == 0 || m->levelId == levelId) && std::abs(m->fps - tps) > 0.5 && m->fixes.size() < 100 &&
                    !(autoTps && m->fps >= 239.5 && m->fps <= 1000.5)) {
                    ++otherTps[static_cast<int>(std::lround(m->fps))];
                    continue;
                }
                if (!m || (m->levelId != 0 && m->levelId != levelId)) {
                    continue;
                }
                picks.push_back({ o, std::move(*m), std::move(data) });
            }
            if (!picks.empty()) {
                // test 88: 2.206+ first (2.2069 left out 2.206 macros, which work: Thinking Space II;
                // Silent Acropolis's only working one), then ones with the bot's position records
                std::stable_sort(picks.begin(), picks.end(), [tps](Pick const& a, Pick const& b) {
                    // v3.1.1: one made at your TPS first (another TPS plays by position: less exact)
                    bool ta = std::abs(a.m.fps - tps) <= 0.5, tb = std::abs(b.m.fps - tps) <= 0.5;
                    if (ta != tb) {
                        return ta;
                    }
                    bool na = a.m.gameVersion >= 2.2055, nb = b.m.gameVersion >= 2.2055;
                    if (na != nb) {
                        return na;
                    }
                    bool fa = a.m.fixes.size() > 100, fb = b.m.fixes.size() > 100;
                    if (fa != fb) {
                        return fa;
                    }
                    if (a.o.approved != b.o.approved) {
                        return a.o.approved;
                    }
                    return a.o.downloads > b.o.downloads;
                });
                auto& best = picks.front();
                bool json = !best.data.empty() && best.data[0] == '{';
                auto path = dir / fmt::format("{}{}", levelId, json ? ".gdr.json" : ".gdr");
                std::error_code ec;
                std::filesystem::create_directories(dir, ec);
                std::filesystem::remove(dir / fmt::format("{}.gdr", levelId), ec);
                std::filesystem::remove(dir / fmt::format("{}.gdr.json", levelId), ec);
                (void)file::writeBinarySafe(toAsp(path), ByteSpan(best.data));
                if (best.m.author.empty()) {
                    best.m.author = best.o.author;
                }
                std::string credit = fmt::format("{} by {} ({}, GD {:.4f})", best.o.file, best.o.author.empty() ? best.m.author : best.o.author,
                    best.o.source, best.m.gameVersion);
                std::string source = best.o.source;
                std::string url = best.o.url;
                size_t usable = picks.size();
                Macro got = std::move(best.m);
                queueInMainThread([got, credit, levelId, url, usable, source] {
                    Mod::get()->setSavedValue(fmt::format("macro-src-{}", levelId), url + "\n" + credit);
                    auto* layer = GameManager::get()->m_playLayer;
                    say("autoplay: downloaded {} from {} ({} macro{} found fit your TPS)", credit, source, usable, usable == 1 ? "" : "s");
                    if (!autoplay.active || !layer || !layer->m_level || layer->m_level->m_levelID.value() != levelId) {
                        return;
                    }
                    if (applyMacro(got, credit)) {
                        autoplay.macroUrl = url;
                    }
                });
                return;
            }
            if (!otherTps.empty()) {
                // test 86: say which TPS to set (Grief's only macro is made at 360)
                std::string which;
                for (auto const& [t, n] : otherTps) {
                    which += fmt::format("{}{} at {} TPS", which.empty() ? "" : ", ", n, t);
                }
                return tell(fmt::format("autoplay: Hyperbolus has macros of this level made at another TPS ({}); you play at {:.0f}. "
                    "Set the mod's TPS setting to {} and start autoplay again to use one", which, tps, otherTps.rbegin()->first));
            }
            if (skippedBad > 0) {
                queueInMainThread([levelId] { macroRestoreBest(levelId); });  // v3.1.1
                return tell(fmt::format("autoplay: no other Hyperbolus macro of this level to try ({} failed here before)", skippedBad));
            }
            tell("autoplay: none of the Hyperbolus macros of this level could be used (made at another TPS, or GDR2, which isn't supported yet)");
        }).detach();
    }

    // alpha.31: every macro of a level the sites have, for the player to pick one (Choose Macro). Only
    // what the lists say is fetched here; the file itself is downloaded when one is picked
    struct MacroChoice {
        OnlineMacro o;
        int tps = 0;          // as the site says (0: not known before it's downloaded)
        bool brain = false;   // the global brain's best run
        int replays = 0, fails = 0, inputs = 0;
    };

    std::vector<MacroChoice> listMacroChoices(int levelId, std::string const& levelName, std::string const& print, int myTps) {
        std::vector<MacroChoice> out;
        auto get = [](std::string const& url) {
            return web::WebRequest().timeout(asp::Duration::fromSecs(15)).userAgent("ClickBeforeFrames").followRedirects(true).getSync(url);
        };
        // the global brain
        if (!std::string_view(online::URL).empty() && !print.empty()) {
            auto r = get(fmt::format("{}/api/runs?level={}&hash={}&tps={}", online::URL, levelId, print, myTps));
            if (r.ok()) {
                if (auto j = r.json(); j.isOk() && j.unwrap()["found"].asBool().unwrapOr(false)) {
                    auto v = j.unwrap();
                    MacroChoice c;
                    c.brain = true;
                    c.o.source = "Global brain";
                    c.o.file = "best shared run";
                    c.tps = myTps;
                    c.replays = static_cast<int>(v["replays"].asInt().unwrapOr(0));
                    c.fails = static_cast<int>(v["fails"].asInt().unwrapOr(0));
                    c.inputs = v["inputs"].isArray() ? static_cast<int>(v["inputs"].size()) : 0;
                    out.push_back(std::move(c));
                }
            }
        }
        // Hyperbolus
        for (int page = 1; page <= 3; ++page) {
            auto r = get(fmt::format("https://hyperbolus.net/api/macros?level_id={}&format=gdr&page={}", levelId, page));
            if (!r.ok()) {
                break;
            }
            auto j = r.json();
            if (!j.isOk() || !j.unwrap()["data"].isArray()) {
                break;
            }
            auto v = j.unwrap();
            for (auto const& it : v["data"]) {
                if (!it["files"].isArray() || it["files"].size() == 0) {
                    continue;
                }
                auto const& f = it["files"][0];
                MacroChoice c;
                c.o.file = f["filename"].asString().unwrapOr("");
                c.o.url = f["url"].asString().unwrapOr("");
                c.o.downloads = static_cast<int>(f["downloads"].asInt().unwrapOr(0));
                c.o.author = it["author"].isObject() ? it["author"]["name"].asString().unwrapOr("") : "";
                c.o.notes = it["notes"].isString() ? it["notes"].asString().unwrapOr("") : "";
                c.o.approved = !it["approved_at"].isNull();
                auto name = lower(c.o.file);
                if ((name.ends_with(".gdr") || name.ends_with(".json")) && c.o.url.rfind("https://hyperbolus.net/", 0) == 0) {
                    out.push_back(std::move(c));
                }
            }
            if (page >= static_cast<int>(v["last_page"].asInt().unwrapOr(1))) {
                break;
            }
        }
        auto norm = [](std::string const& v) {
            std::string r;
            for (unsigned char ch : v) {
                if (std::isalnum(ch)) {
                    r += static_cast<char>(std::tolower(ch));
                }
            }
            return r;
        };
        // MacroDash
        if (!levelName.empty()) {
            std::string base = "https://raw.githubusercontent.com/downupstudio/macrodash/main/";
            auto r = get(base + "macros-data.js");
            if (r.ok()) {
                std::string js = r.string().unwrapOr("");
                auto field = [](std::string const& chunk, std::string const& key) -> std::string {
                    auto k = chunk.find(key + ":");
                    if (k == std::string::npos) {
                        return "";
                    }
                    auto q1 = chunk.find('"', k);
                    auto q2 = q1 == std::string::npos ? q1 : chunk.find('"', q1 + 1);
                    return q2 == std::string::npos ? "" : chunk.substr(q1 + 1, q2 - q1 - 1);
                };
                for (size_t at = js.find("title:"); at != std::string::npos;) {
                    size_t next = js.find("title:", at + 6);
                    std::string chunk = js.substr(at, next == std::string::npos ? std::string::npos : next - at);
                    std::string path = field(chunk, "gdr");
                    if (norm(field(chunk, "title")) == norm(levelName) && path.rfind("macros/", 0) == 0 && path.find("..") == std::string::npos) {
                        MacroChoice c;
                        c.o.source = "MacroDash";
                        c.o.file = path.substr(7);
                        c.o.url = base + path;
                        out.push_back(std::move(c));
                    }
                    at = next;
                }
            }
        }
        // Astral
        if (!levelName.empty()) {
            std::string q;
            for (unsigned char ch : levelName) {
                q += (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.') ? std::string(1, static_cast<char>(ch)) : fmt::format("%{:02X}", ch);
            }
            auto r = get(fmt::format("https://astral-api.gwddos.workers.dev/api/macros?page=1&limit=50&search={}", q));
            if (r.ok()) {
                if (auto j = r.json(); j.isOk() && j.unwrap()["macros"].isArray()) {
                    for (auto const& it : j.unwrap()["macros"]) {
                        std::string id = it["level_id"].isString() ? it["level_id"].asString().unwrapOr("") : std::to_string(it["level_id"].asInt().unwrapOr(0));
                        std::string fileName = it["file_name"].asString().unwrapOr("");
                        bool okName = !fileName.empty() && fileName.ends_with(".ast") && fileName.size() < 120 && fileName.find("..") == std::string::npos &&
                            std::all_of(fileName.begin(), fileName.end(), [](unsigned char ch) { return std::isalnum(ch) || ch == '_' || ch == '.' || ch == '-'; });
                        if (id != std::to_string(levelId) || !okName) {
                            continue;
                        }
                        MacroChoice c;
                        c.o.source = "Astral";
                        c.o.file = it["macro_name"].isString() ? it["macro_name"].asString().unwrapOr(fileName) : fileName;
                        c.o.url = std::string(ASTRAL_CONVERTER) + "/convert?file=" + fileName;
                        c.o.author = it["macro_author"].isString() ? it["macro_author"].asString().unwrapOr("") : "";
                        c.o.notes = it["description"].isString() ? it["description"].asString().unwrapOr("") : "";
                        c.o.gameVersion = std::atof(it["game_version"].isString() ? it["game_version"].asString().unwrapOr("0").c_str() : "0");
                        c.tps = it["tps"].isNumber() ? static_cast<int>(it["tps"].asInt().unwrapOr(0)) : 0;
                        out.push_back(std::move(c));
                    }
                }
            }
        }
        return out;
    }

    // alpha.31: the player picked one: it's downloaded, kept as this level's macro (autoplay doesn't
    // swap it for another or for the brain's run), and played from the next attempt
    void useMacroChoice(int levelId, MacroChoice const& c) {
        if (c.brain) {
            Mod::get()->setSavedValue(fmt::format("macro-pick-{}", levelId), std::string("brain"));
            say("autoplay: you picked the global brain's run for this level");
            auto* layer = GameManager::get()->m_playLayer;
            if (autoplay.active && layer && layer->m_level && layer->m_level->m_levelID.value() == levelId) {
                autoplay.brainSkip.clear();
                Mod::get()->setSavedValue(fmt::format("brain-skip-{}", levelId), std::string());
                brainFetch(levelId, levelFingerprint(layer->m_level));
            }
            return;
        }
        say("autoplay: downloading {} from {}...", c.o.file, c.o.source);
        std::filesystem::path dir = macroDir();
        OnlineMacro o = c.o;
        std::thread([levelId, o, dir] {
            auto file = web::WebRequest().timeout(asp::Duration::fromSecs(60)).userAgent("ClickBeforeFrames").followRedirects(true).getSync(o.url);
            if (!file.ok()) {
                queueInMainThread([o] { say("autoplay: couldn't download {} from {}", o.file, o.source); });
                return;
            }
            auto bytes = std::move(file).data();
            std::vector<uint8_t> data(bytes.begin(), bytes.end());
            std::string why;
            auto m = parseMacro(data, o.file, why);
            if (m && o.source == "Astral") {
                m->levelId = levelId;
                if (o.gameVersion > 0.0) {
                    m->gameVersion = o.gameVersion;
                }
                m->author = o.author;
                m->bot = "Astral";
            }
            if (!m || (m->levelId != 0 && m->levelId != levelId)) {
                queueInMainThread([o, why] { say("autoplay: {} couldn't be read{}", o.file, why.empty() ? "" : ": " + why); });
                return;
            }
            bool json = !data.empty() && data[0] == '{';
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            std::filesystem::remove(dir / fmt::format("{}.gdr", levelId), ec);
            std::filesystem::remove(dir / fmt::format("{}.gdr.json", levelId), ec);
            (void)file::writeBinarySafe(toAsp(dir / fmt::format("{}{}", levelId, json ? ".gdr.json" : ".gdr")), ByteSpan(data));
            std::string credit = fmt::format("{} by {} ({}, GD {:.4f})", o.file, o.author.empty() ? m->author : o.author, o.source, m->gameVersion);
            Macro got = std::move(*m);
            queueInMainThread([got, credit, levelId, o] {
                Mod::get()->setSavedValue(fmt::format("macro-src-{}", levelId), o.url + "\n" + credit);
                Mod::get()->setSavedValue(fmt::format("macro-pick-{}", levelId), o.source);
                Mod::get()->setSavedValue(fmt::format("macro-final-{}", levelId), true);
                Mod::get()->setSavedValue(fmt::format("macro-shift-{}", levelId), std::string());
                say("autoplay: you picked {}: it's this level's macro from now on (Forget Macro goes back to automatic)", credit);
                auto* layer = GameManager::get()->m_playLayer;
                if (!autoplay.active || !layer || !layer->m_level || layer->m_level->m_levelID.value() != levelId) {
                    return;
                }
                autoplay.macroIsBrain = false;
                if (applyMacro(got, credit)) {
                    autoplay.macroUrl = o.url;
                    autoplay.needRestart = true;
                }
            });
        }).detach();
    }

    // test 90: the run of this level finished the most times by other games' autoplay
    // v3.2: forceTps: the brain's run at another TPS (it's played at that TPS, Macro Plays At Its TPS)
    void brainFetch(int levelId, std::string print, int forceTps) {
        int tps = forceTps > 0 ? forceTps : static_cast<int>(settingTps());
        say("autoplay: asking the global brain for a run of this level...");
        std::string skip;
        for (auto const& k : autoplay.brainSkip) {
            skip += (skip.empty() ? "" : ",") + k;
        }
        bool autoTps = cbfSetting<bool>("macro-auto-tps");
        std::thread([levelId, print, tps, skip, forceTps, autoTps] {
            auto res = web::WebRequest().timeout(asp::Duration::fromSecs(15)).userAgent("ClickBeforeFrames")
                .getSync(fmt::format("{}/api/runs?level={}&hash={}&tps={}{}", online::URL, levelId, print, tps, skip.empty() ? "" : "&skip=" + skip));
            std::optional<Macro> got;
            int confirms = 0, replays = 0, fails = 0;
            std::string key;
            int tried = 0;
            int otherTps = 0;
            std::string why;
            if (res.ok()) {
                if (auto j = res.json(); j.isOk()) {
                    auto v = j.unwrap();
                    // v3.0.2: why there's no run for you (another TPS, another version of the level)
                    if (v.contains("others") && v["others"].isObject()) {
                        auto o = v["others"];
                        std::string tpsList;
                        if (o.contains("tps") && o["tps"].isArray()) {
                            for (auto const& t : o["tps"]) {
                                int tt = static_cast<int>(t.asInt().unwrapOr(0));
                                if (tt > 0 && tt != tps) {
                                    tpsList += fmt::format("{}{}", tpsList.empty() ? "" : ", ", tt);
                                    if (!otherTps && tt >= 240 && tt <= 1000) {
                                        otherTps = tt;
                                    }
                                }
                            }
                        }
                        int otherVersions = o.contains("versions") ? static_cast<int>(o["versions"].asInt().unwrapOr(0)) : 0;
                        tried = o.contains("tried") ? static_cast<int>(o["tried"].asInt().unwrapOr(0)) : 0;
                        if (!tpsList.empty()) {
                            why = fmt::format(" (it has runs of this level at {} TPS; you play at {})", tpsList, tps);
                        }
                        else if (otherVersions > 0) {
                            why = " (it has runs only for another version of this level: it was updated, or your copy is older)";
                        }
                    }
                    if (v["found"].asBool().unwrapOr(false) && v["inputs"].isArray()) {
                        Macro m;
                        m.file = "global brain run";
                        m.bot = "Click Before Frames";
                        m.fps = tps;
                        m.levelId = levelId;
                        confirms = static_cast<int>(v["confirms"].asInt().unwrapOr(1));
                        replays = static_cast<int>(v["replays"].asInt().unwrapOr(0));
                        fails = static_cast<int>(v["fails"].asInt().unwrapOr(0));
                        key = v["key"].asString().unwrapOr("");
                        for (auto const& in : v["inputs"]) {
                            if (in.isArray() && in.size() == 2) {
                                int f = static_cast<int>(in[0].asInt().unwrapOr(0));
                                m.inputs.push_back({ f, in[1].asInt().unwrapOr(0) != 0 });
                                m.lastFrame = std::max(m.lastFrame, f);
                            }
                        }
                        // v3.1.1: its position records (runs shared from alpha.17 on)
                        if (v.contains("fixes") && v["fixes"].isArray()) {
                            for (auto const& a : v["fixes"]) {
                                if (!a.isArray() || (a.size() != 4 && a.size() != 6)) {
                                    continue;
                                }
                                MacroFix fx;
                                fx.frame = static_cast<int>(a[0].asInt().unwrapOr(-1));
                                fx.x = static_cast<float>(a[1].asDouble().unwrapOr(0.0));
                                fx.y = static_cast<float>(a[2].asDouble().unwrapOr(0.0));
                                fx.r = static_cast<float>(a[3].asDouble().unwrapOr(0.0));
                                if (a.size() == 6) {
                                    fx.p2 = true;
                                    fx.x2 = fx.x;
                                    fx.y2 = static_cast<float>(a[4].asDouble().unwrapOr(0.0));
                                    fx.r2 = static_cast<float>(a[5].asDouble().unwrapOr(0.0));
                                }
                                m.fixes.push_back({ fx.frame, fx.x });
                                m.fixFull.push_back(fx);
                            }
                            std::sort(m.fixes.begin(), m.fixes.end());
                            std::stable_sort(m.fixFull.begin(), m.fixFull.end(), [](MacroFix const& a, MacroFix const& b) { return a.frame < b.frame; });
                        }
                        if (!m.inputs.empty()) {
                            got = std::move(m);
                        }
                    }
                }
            }
            queueInMainThread([got, confirms, replays, fails, key, tried, levelId, why, otherTps, forceTps, autoTps, print] {
                auto* layer = GameManager::get()->m_playLayer;
                bool here = autoplay.active && layer && layer->m_level && layer->m_level->m_levelID.value() == levelId;
                // v3.2: the brain has this level only at another TPS: that run, played at its TPS
                if (!got && tried == 0 && otherTps > 0 && forceTps == 0 && autoTps && here) {
                    say("autoplay: the global brain has this level at {} TPS: autoplay plays it at {} TPS", otherTps, otherTps);
                    brainFetch(levelId, print, otherTps);
                    return;
                }
                if (!got) {
                    if (tried > 0) {
                        say("autoplay: the global brain has no other run of this level ({} failed here)", tried);
                    }
                    else {
                        say("autoplay: the global brain has no run of this level for you yet{}", why);
                    }
                    if (here) {
                        loadLocalMacro(layer);  // v3.0.2: then your macros, then Hyperbolus
                    }
                    return;
                }
                if (here && !autoplay.fromMacro.empty() && !autoplay.macroIsBrain) {
                    say("autoplay: the global brain's run comes first: {} isn't used", autoplay.fromMacro);
                }
                if (!here) {
                    return;
                }
                // v3.1.1: the run others replayed to the end most comes first
                auto credit = replays > 0 ? fmt::format("global brain run (replayed to the end {} time{}{})", replays, replays == 1 ? "" : "s",
                                                        fails ? fmt::format(", failed {}", fails) : "")
                                          : fmt::format("global brain run (not replayed by anyone yet{})", fails ? fmt::format(", failed {}", fails) : "");
                if (applyMacro(*got, credit)) {
                    // recorded by the same counter it's played by: no shift first
                    autoplay.macroIsBrain = true;
                    autoplay.brainKey = key;
                    autoplay.brainReported = false;
                    if (!autoplay.macroTuned) {
                        autoplay.macroTrials = { { 0, false }, { 1, false }, { -1, false } };
                        autoplay.macroTrialReach.assign(3, -1);
                        autoplay.macroAutoOffset = 0;
                    }
                }
            });
        }).detach();
    }

    void loadAutoplaySaved(PlayLayer* layer);
    void loadAutoplay(PlayLayer* layer) {
        loadAutoplaySaved(layer);
        loadMacro(layer);
    }

    void loadAutoplaySaved(PlayLayer* layer) {
        autoplayKey(layer);
        if (autoplay.saveKey.empty()) {
            return;
        }
        std::ifstream in(autoplayFile());
        std::string magic;
        int version = 0, rate = 0;
        size_t hash = 0;
        if (!(in >> magic >> version >> hash >> rate) || magic != "cbf-autoplay" || version != 1) {
            return;
        }
        if (hash != autoplay.levelHash || rate != st(240)) {
            say("autoplay: the level (or the TPS) changed since it was learned, it learns it again");
            return;
        }
        int until = 0, whole = 0;
        if (!(in >> until >> whole)) {
            return;
        }
        std::string kind;
        while (in >> kind) {
            if (kind == "f") {
                int t = 0, down = 0;
                if (in >> t >> down) {
                    autoplay.known.push_back({ t, down != 0 });
                }
            }
            else if (kind == "d") {
                float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
                // test 60: test 59's big marks (what killed you, grown) are left out when loaded
                if ((in >> x >> y >> w >> h) && w <= 30.f && h <= 30.f) {
                    buf.autoDangers.push_back(CCRect(x, y, w, h));
                }
            }
            else if (kind == "p") {
                float x = 0.f, y = 0.f;
                if (in >> x >> y) {
                    autoplay.knownTrail.push_back({ x, y });
                }
            }
        }
        autoplay.knownUntil = until;
        autoplay.knowsWholeLevel = whole != 0;
        say("autoplay: loaded what it learned here ({} inputs, {}){}", autoplay.known.size(),
            autoplay.knowsWholeLevel ? "the whole level" : fmt::format("{:.1f} s of the level", until / static_cast<double>(st(240))),
            ", it follows the trail from the next attempt");
    }

    void routeReset();
    void makeSnaps(PlayLayer* layer);
    void dropSnaps(bool release);
    void buildObjIndex(PlayLayer* layer);
    void routeCountersReset();

    void endGenerating(char const* result) {
        if (!autoplay.generating) {
            return;
        }
        autoplay.generating = false;
        autoplay.genEnded = std::chrono::steady_clock::now();
        if (autoplay.genCover) {
            autoplay.genCover->removeFromParent();
            autoplay.genCover = nullptr;
            autoplay.genText = nullptr;
        }
        FMODAudioEngine::sharedEngine()->resumeAllAudio();
        double secs = std::chrono::duration<double>(autoplay.genEnded - autoplay.genStart).count();
        say("autoplay path: {} ({} attempts, {:.0f} s, best {:.1f}%)", result, autoplay.genAttempts, secs, autoplay.genBest);
    }

    void beginGenerating(PlayLayer* layer) {
        auto win = CCDirector::get()->getWinSize();
        autoplay.generating = true;
        autoplay.genAttempts = 0;
        autoplay.genBest = 0.f;
        autoplay.genStart = std::chrono::steady_clock::now();
        autoplay.genCover = CCLayerColor::create({ 8, 10, 16, 255 });
        autoplay.genCover->setID("autoplay-making-path"_spr);
        auto* title = CCLabelBMFont::create("Making the path...", "bigFont.fnt");
        title->setScale(0.7f);
        title->setPosition({ win.width / 2.f, win.height / 2.f + 22.f });
        autoplay.genCover->addChild(title);
        autoplay.genText = CCLabelBMFont::create("0%", "goldFont.fnt");
        autoplay.genText->setScale(0.75f);
        autoplay.genText->setPosition({ win.width / 2.f, win.height / 2.f - 12.f });
        autoplay.genCover->addChild(autoplay.genText);
        auto* hint = CCLabelBMFont::create("Autoplay plays the level hidden until it reaches the end. Pause to stop.", "chatFont.fnt");
        hint->setScale(0.6f);
        hint->setOpacity(170);
        hint->setPosition({ win.width / 2.f, win.height / 2.f - 42.f });
        autoplay.genCover->addChild(hint);
        layer->addChild(autoplay.genCover, 999);
        say("autoplay is making the path: it plays the level hidden until the end");
    }

    void updateGenText(PlayLayer* layer) {
        autoplay.genBest = std::max(autoplay.genBest, layer->getCurrentPercent());
        if (autoplay.genText) {
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - autoplay.genStart).count();
            autoplay.genText->setString(fmt::format("{:.0f}%  -  {} attempts  -  {:.0f}s", autoplay.genBest, autoplay.genAttempts, secs).c_str());
        }
    }

    // test 78: while a macro plays, Click Between Frames is switched off (its "Disable CBF") and so is
    // its Physics Bypass, which changes physics even with CBF disabled: macros are made without them,
    // and a different press or step drifts the macro off. Your settings come back when autoplay stops
    // (or at the next start if the game closed first).
    bool cbfOverridden = false;

    void cbfRestore() {
        auto saved = Mod::get()->getSavedValue<std::string>("cbf-restore", "");
        if (saved.size() != 2) {
            cbfOverridden = false;
            return;
        }
        if (auto* cbf = Loader::get()->getLoadedMod("syzzi.click_between_frames")) {
            if (cbf->hasSetting("soft-toggle")) {
                cbf->setSettingValue<bool>("soft-toggle", saved[0] == '1');
            }
            if (cbf->hasSetting("physics-bypass")) {
                cbf->setSettingValue<bool>("physics-bypass", saved[1] == '1');
            }
            say("Click Between Frames: your settings are back (disabled {}, physics bypass {})", saved[0] == '1' ? "on" : "off",
                saved[1] == '1' ? "on" : "off");
        }
        Mod::get()->setSavedValue("cbf-restore", std::string());
        cbfOverridden = false;
    }

    void cbfOffForMacro() {
        auto* cbf = Loader::get()->getLoadedMod("syzzi.click_between_frames");
        if (!cbf || cbfOverridden || !cbf->hasSetting("soft-toggle")) {
            return;
        }
        bool soft = cbf->getSettingValue<bool>("soft-toggle");
        bool bypass = cbf->hasSetting("physics-bypass") && cbf->getSettingValue<bool>("physics-bypass");
        if (soft && !bypass) {
            return;  // already off
        }
        Mod::get()->setSavedValue("cbf-restore", std::string(soft ? "1" : "0") + (bypass ? "1" : "0"));
        cbfOverridden = true;
        cbf->setSettingValue<bool>("soft-toggle", true);
        if (bypass) {
            cbf->setSettingValue<bool>("physics-bypass", false);
        }
        say("Click Between Frames: switched off while the macro plays{} (back when autoplay stops)", bypass ? ", and its Physics Bypass" : "");
    }

    void stopAutoplay(char const* why) {
        tpsOverride = 0;
        if (cbfOverridden) {
            cbfRestore();
        }
        if (!autoplay.active) {
            return;
        }
        auto* layer = GameManager::get()->m_playLayer;
        if (layer && layer == autoplay.layer) {
            endGenerating("stopped");
            if (autoplay.tag) {
                autoplay.tag->removeFromParent();
            }
            if (autoplay.trailNode) {
                autoplay.trailNode->removeFromParent();
            }
            if (buf.appliedInput) {
                // autoplay pressed on the players directly, so it lets go the same way
                buf.appliedInput = false;
                layer->m_player1->releaseButton(PlayerButton::Jump);
                if (layer->m_player2) {
                    layer->m_player2->releaseButton(PlayerButton::Jump);
                }
            }
        }
        say("autoplay off{} ({} inputs)", why, autoplay.inputs);
        routeReset();
        buf.objIndex.clear();
        autoplay = {};
        buf.autoDangers.clear();
        onlineMacroTried.clear();  // test 86: looked up again next start (after changing TPS, say)
    }

    // a level that was left without quitting: its label went with it, so it's only forgotten
    void forgetAutoplay() {
        routeReset();
        dropSnaps(false);  // the level they belonged to is gone
        buf.objIndex.clear();
        autoplay = {};
        buf.autoDangers.clear();
    }

    bool startAutoplay(std::string* why) {
        auto* layer = GameManager::get()->m_playLayer;
        if (!layer) {
            *why = "Open a level first.";
            return false;
        }
        if (layer->m_isPlatformer) {
            *why = "Autoplay doesn't do platformer levels.";
            return false;
        }
        if (!account::isLinked()) {
            *why = "Autoplay needs this game linked to your Discord on the Click Before Frames site: open the menu, go to Account and press Link with Discord.";
            return false;
        }
        // test 85: 2-player levels are allowed: a macro plays both players (test 84); without one,
        // autoplay plays player 1 only
        if (layer->m_level && layer->m_level->m_twoPlayerMode) {
            say("autoplay: a 2-player level: a macro plays both players; without one, autoplay plays player 1 only");
        }
        if (!buf.ghost1 || buf.owner != layer) {
            *why = "The level isn't ready yet, try again in a moment.";
            return false;
        }
        // the game itself saves nothing (progress, completion, stars) in test mode
        layer->m_isTestMode = true;
        autoplay = {};
        buf.autoDangers.clear();
        autoplay.active = true;
        autoplay.layer = layer;
        // started mid-run: this attempt's ticks don't count from the level start, so it isn't learned
        autoplay.userTouched = true;
        resetPending();
        auto win = CCDirector::get()->getWinSize();
        autoplay.takeOver = Mod::get()->getSavedValue<bool>("autoplay-takeover", false);
        // the label stays the whole time autoplay is on (also while you play with Take Over),
        // so a recording always shows the run wasn't played by hand
        autoplay.tag = CCLabelBMFont::create(autoplay.takeOver ? "AUTOPLAY - TAKE OVER" : "AUTOPLAY", "bigFont.fnt");
        // v3.0.1: the label always shows (viewers have to be able to tell it isn't a real run), but
        // it can be small, in the bottom corner, for showcases
        if (cbfSetting<std::string>("autoplay-label") == "Small") {
            autoplay.tag->setScale(0.32f);
            autoplay.tag->setColor({ 255, 255, 255 });
            autoplay.tag->setOpacity(150);
            autoplay.tag->setAnchorPoint({ 1.f, 0.f });
            autoplay.tag->setPosition({ win.width - 6.f, 4.f });
        }
        else {
            autoplay.tag->setScale(0.45f);
            autoplay.tag->setColor({ 255, 215, 90 });
            autoplay.tag->setOpacity(220);
            autoplay.tag->setPosition({ win.width / 2.f, win.height - 26.f });
        }
        autoplay.tag->setID("autoplay-label"_spr);
        layer->addChild(autoplay.tag, 1000);
        say("autoplay on: the level is in test mode, nothing is saved as progress");
        autoplay.trailNode = CCDrawNode::create();
        autoplay.trailNode->setID("autoplay-trail"_spr);
        autoplay.trailNode->setVisible(cbfSetting<bool>("autoplay-trail"));  // v3.0.1: hidden for showcases
        (layer->m_aboveShaderObjectLayer ? layer->m_aboveShaderObjectLayer : layer->m_objectLayer)->addChild(autoplay.trailNode, 9998);
        loadAutoplay(layer);
        drawTrail();
        // v3.0 test 27: no "making the path" screen any more: the route is planned while it plays
        makeSnaps(layer);
        buildObjIndex(layer);
        routeReset();
        routeCountersReset();
        say("autoplay: the route is planned up to 10 s ahead while it plays ({} level objects indexed)", [] {
            size_t n = 0;
            for (auto const& [k, v] : buf.objIndex) {
                n += v.size();
            }
            return n;
        }());
        return true;
    }

    // v3.0 test 5: autoplay plans a whole route (every press and release for the next half second)
    // instead of deciding one click at a time, and sticks to it. One-click-at-a-time chose any
    // corridor that survived a moment, so in levels with several paths it went into dead ends
    // and flipped the button almost every tick.
    struct PlanCtx {
        PlayLayer* layer;
        PlayerObject* p1;
        PlayerObject* p2;
        bool dual;
        int horizon;
        bool held0;     // the button now
        bool holdMode;  // wave / ship: holding is a real choice; other modes default to let go
        int at = 0;     // attempt tick now
        std::set<int> const* banned = nullptr;  // attempt ticks where a flip already led to a crash
    };

    // the ghost runs the plan; orbs are only clicked by the plan itself (v3.0 test 8: "assume
    // orbs" made the ghost click every orb on its own, so plans counted on orb clicks the real
    // autoplay never made)
    int simulatePlan(PlanCtx const& c, std::vector<int> const& rel) {
        SimEnd end;
        bool orbClick = buf.orbClick, orbAfter = buf.orbAfterFirst, portals = buf.portalPredict;
        buf.orbClick = false;
        buf.orbAfterFirst = false;
        buf.portalPredict = true;  // v3.0 test 14: stopping at a portal looked "safe" to the planner
        buf.orbTouches.clear();
        buf.plan = &rel;
        buf.skipPress = true;
        int survived = simulate(c.layer, c.p1, c.p2, c.dual, 0, true, c.horizon, -1, c.horizon, &end);
        buf.skipPress = false;
        buf.plan = nullptr;
        buf.orbClick = orbClick;
        buf.orbAfterFirst = orbAfter;
        buf.portalPredict = portals;
        ++autoplay.sims;
        return survived;
    }

    // depth-limited search: flips go in right before the ghost would die, latest first (late and
    // few flips is how a player plays); returns ticks survived, `best` gets the longest plan seen
    bool planOutOfTime() {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - autoplay.searchStart).count() > autoplay.searchCap;
    }

    int planSearch(PlanCtx const& c, std::vector<int>& rel, int depth, int budget, std::vector<int>& best, int& bestLen) {
        if (planOutOfTime()) {
            autoplay.sims = budget;  // stop here, carry on next frame
            return -1;
        }
        int survived = simulatePlan(c, rel);
        if (survived > bestLen || (survived == bestLen && rel.size() < best.size())) {
            bestLen = survived;
            best = rel;
        }
        if (survived >= c.horizon || depth == 0 || autoplay.sims >= budget) {
            return survived;
        }
        int last = rel.empty() ? -1 : rel.back();
        // orbs touched before the crash: try a tap right on them first (a press while touching it)
        std::vector<int> orbTicks;
        for (auto const& [r, t] : buf.orbTouches) {
            if (t > last && t <= survived && orbTicks.size() < 2) {
                orbTicks.push_back(t);
            }
        }
        for (int ot : orbTicks) {
            if (c.banned && c.banned->count(c.at + ot)) {
                continue;
            }
            bool heldThen = c.held0 != (rel.size() % 2 == 1);
            size_t before = rel.size();
            if (heldThen) {
                rel.push_back(ot);  // let go, then press again on the orb
                rel.push_back(ot + 1);
            }
            else {
                rel.push_back(ot);
            }
            if (!c.holdMode) {
                rel.push_back(rel.back() + st(4));  // and let go again: a tap
            }
            int r = planSearch(c, rel, depth - 1, budget, best, bestLen);
            rel.resize(before);
            if (r >= c.horizon || autoplay.sims >= budget) {
                return r;
            }
        }
        // v3.0 test 11: how long before the crash to flip. A cube jump lasts ~100 ticks, so
        // clearing a spike often means pressing 30-60 ticks before reaching it (test 10 only tried
        // up to 30, so it never found that jump). Flying modes need finer, closer steps.
        static constexpr int GROUND_BACKS[] = { 2, 5, 9, 14, 20, 27, 35, 45, 56, 70, 85, 100 };
        static constexpr int FLY_BACKS[] = { 1, 2, 4, 6, 9, 13, 18, 24 };
        std::vector<int> backs;
        if (c.holdMode) {
            backs.assign(std::begin(FLY_BACKS), std::end(FLY_BACKS));
        }
        else {
            backs.assign(std::begin(GROUND_BACKS), std::end(GROUND_BACKS));
        }
        // v3.0 test 19: then earlier and earlier, all the way back to the last flip. The way past a
        // spike can be a jump long before it (onto another path); test 18 showed the ghost hitting
        // the same spike as you, with no press ever tried more than 100 ticks before it.
        {
            int stepBack = c.holdMode ? 6 : 12;
            for (int b = backs.back() + stepBack; st(b) <= survived - last; b += stepBack) {
                backs.push_back(b);
            }
        }
        for (int back : backs) {
            int t = survived - st(back);
            if (t <= last) {
                if (back == backs.front()) {
                    t = last + 1;  // at least try the very next tick
                }
                else {
                    break;
                }
            }
            if (t < 0 || t > survived || (c.banned && c.banned->count(c.at + t))) {
                continue;
            }
            // v3.0 test 16: outside wave / ship a press is tried three ways: a short tap, a longer
            // tap, and holding (let go later by the next step). Test 9-15 only tried a 3-tick tap,
            // which does nothing when pressed just before landing (the game jumps on landing only
            // while you still hold) and can't chain a jump right after landing.
            bool heldAt = c.held0 != (rel.size() % 2 == 1);
            int variants[] = { st(3), st(10), -1 };
            int nVariants = (!c.holdMode && !heldAt) ? 3 : 1;
            int r = -1;
            for (int v = 0; v < nVariants; ++v) {
                size_t before = rel.size();
                rel.push_back(t);
                if (nVariants > 1 && variants[v] > 0) {
                    rel.push_back(t + variants[v]);
                }
                r = planSearch(c, rel, depth - 1, budget, best, bestLen);
                rel.resize(before);
                if (r >= c.horizon || autoplay.sims >= budget) {
                    return r;
                }
            }
            if (t == last + 1) {
                break;
            }
        }
        return survived;
    }

    // v3.0 test 20: the plans one step on from `plan` (absolute flip ticks), which lasted `survived`
    // ticks from now and touched `orbs`: a tap on an orb it touched, then a press or release near
    // the crash and further and further back (a short tap, a long tap or a hold outside wave / ship)
    void enqueueChildren(PlanCtx const& c, std::vector<int> const& plan, int survived, std::vector<std::pair<void*, int>> const& orbs) {
        int lastRel = plan.empty() ? -1 : plan.back() - tickCount;
        auto push = [&](std::vector<int> child) {
            if (autoplay.seen.insert(child).second) {
                autoplay.queue.push_back({ survived, std::move(child) });
                std::push_heap(autoplay.queue.begin(), autoplay.queue.end());
            }
        };
        auto banned = [&](int rel) {
            return c.banned && c.banned->count(c.at + rel);
        };
        bool heldAt = c.held0 != (plan.size() % 2 == 1);
        for (auto const& [r, t] : orbs) {
            if (t > lastRel && t <= survived && !banned(t)) {
                std::vector<int> child = plan;
                if (heldAt) {
                    child.push_back(tickCount + t);
                    child.push_back(tickCount + t + 1);
                }
                else {
                    child.push_back(tickCount + t);
                }
                if (!c.holdMode) {
                    child.push_back(child.back() + st(4));
                }
                push(std::move(child));
            }
        }
        // v3.0 test 21: every 3 ticks (2 in wave / ship) from the crash all the way back. Test 20 had
        // gaps of 10-15 ticks, so a jump that only works in a window of a few ticks was stepped over
        std::vector<int> backs;
        int stepBack = c.holdMode ? 2 : 3;
        for (int b = 1; st(b) <= survived - lastRel; b += stepBack) {
            backs.push_back(b);
        }
        for (int back : backs) {
            int t = std::max(survived - st(back), lastRel + 1);
            if (t < 0 || t > survived || banned(t)) {
                continue;
            }
            if (!c.holdMode && !heldAt) {
                for (int len : { st(3), st(10), -1 }) {
                    std::vector<int> child = plan;
                    child.push_back(tickCount + t);
                    if (len > 0) {
                        child.push_back(tickCount + t + len);
                    }
                    push(std::move(child));
                }
            }
            else {
                std::vector<int> child = plan;
                child.push_back(tickCount + t);
                push(std::move(child));
            }
            if (t == lastRel + 1) {
                break;
            }
        }
        if (autoplay.queue.size() > 20000) {
            std::sort_heap(autoplay.queue.begin(), autoplay.queue.end());
            autoplay.queue.erase(autoplay.queue.begin(), autoplay.queue.end() - 10000);
            std::make_heap(autoplay.queue.begin(), autoplay.queue.end());
        }
    }

    // v3.0 test 21: a plan got further than the one it came from: try its last press a tick or two
    // earlier and later too (exact timings), ahead of everything else in the queue
    void enqueueNeighbours(PlanCtx const& c, std::vector<int> const& plan, int score, int pressIndex) {
        for (int d : { -2, -1, 1, 2 }) {
            std::vector<int> child = plan;
            for (size_t i = pressIndex; i < child.size(); ++i) {
                child[i] += st(d);
            }
            int prev = pressIndex > 0 ? child[pressIndex - 1] : tickCount - 1;
            if (child[pressIndex] <= prev || child[pressIndex] < tickCount) {
                continue;
            }
            if (c.banned && c.banned->count(c.at + child[pressIndex] - tickCount)) {
                continue;  // test 26: a press that already failed there
            }
            if (autoplay.seen.insert(child).second) {
                autoplay.queue.push_back({ score, std::move(child) });
                std::push_heap(autoplay.queue.begin(), autoplay.queue.end());
            }
        }
    }

    void clearQueue() {
        autoplay.queue.clear();
        autoplay.seen.clear();
        autoplay.queueBase = -1;
    }

    // v3.0 test 12: autoplay presses on the player itself, like the ghost does, instead of through
    // the game's button handling. Click Between Frames moves clicks that go through there to a
    // sub-frame moment taken from the real clock, so the same plan landed a little differently
    // every attempt: replays drifted and the ghost's predictions missed.
    void autoplayButton(PlayLayer* layer, bool down) {
        buf.appliedInput = down;
        bool dual = layer->m_gameState.m_isDualMode && layer->m_player2;
        for (auto* p : { layer->m_player1, dual ? layer->m_player2 : nullptr }) {
            if (!p) {
                continue;
            }
            if (down) {
                p->pushButton(PlayerButton::Jump);
            }
            else {
                p->releaseButton(PlayerButton::Jump);
            }
        }
    }

