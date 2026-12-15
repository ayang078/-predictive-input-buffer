// part: menu.inc - The macro picker and the themed BufferMenu popup (menu key).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).

// v2.88 menu: a draggable window in a space theme (night-sky gradient, nebula, twinkling
// stars, the odd shooting star) with a tab for each category: Buffer, Prediction, Modes,
// Custom (each game mode's own frames) and Tools. Opens with the menu key in a level or the
// heart button on the main menu.
// v3.0 menu: a sidebar (CBF logo, Log / Stage / Modes / Tools, theme picker, platform), a header
// with the stage chip, a footer with the settings gear. Settings and Tuning are pages of their own
// with a Done button. Everything is drawn in code (CCDrawNode), so it looks the same everywhere.
// alpha.31: Choose Macro: the macros of this level on every site, the player picks one
class MacroPicker : public geode::Popup {
    int m_level = 0;
    std::vector<MacroChoice> m_list;
    CCLabelBMFont* m_status = nullptr;
    geode::ScrollLayer* m_scroll = nullptr;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

    static constexpr float PW = 400.f, PH = 260.f;

public:
    ~MacroPicker() override { *m_alive = false; }

    static MacroPicker* create() {
        auto* ret = new MacroPicker();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool init() {
        if (!Popup::init(PW, PH, "GJ_square01.png")) {
            return false;
        }
        this->setTitle("Choose Macro");
        auto* pl = GameManager::get()->m_playLayer;
        if (!pl || !pl->m_level) {
            return false;
        }
        m_level = pl->m_level->m_levelID.value();
        std::string name = pl->m_level->m_levelName;
        std::string print = levelFingerprint(pl->m_level);
        int tps = static_cast<int>(settingTps());
        m_status = CCLabelBMFont::create("Looking on the global brain, Hyperbolus, MacroDash and Astral...", "chatFont.fnt");
        m_status->setScale(0.7f);
        m_status->setPosition({ PW / 2.f, PH / 2.f });
        m_mainLayer->addChild(m_status);
        auto alive = m_alive;
        int level = m_level;
        std::thread([alive, level, name, print, tps, this] {
            auto list = listMacroChoices(level, name, print, tps);
            queueInMainThread([alive, list, this] {
                if (*alive) {
                    showList(list);
                }
            });
        }).detach();
        return true;
    }

    void showList(std::vector<MacroChoice> const& list) {
        m_list = list;
        if (m_list.empty()) {
            m_status->setString("No site has a macro of this level.");
            return;
        }
        m_status->setVisible(false);
        float vw = PW - 30.f, vh = PH - 60.f, rowH = 34.f;
        m_scroll = geode::ScrollLayer::create({ vw, vh });
        m_scroll->setPosition({ 15.f, 15.f });
        m_mainLayer->addChild(m_scroll);
        float total = std::max(vh, rowH * m_list.size());
        m_scroll->m_contentLayer->setContentSize({ vw, total });
        auto* menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        menu->setContentSize({ vw, total });
        m_scroll->m_contentLayer->addChild(menu);
        for (size_t i = 0; i < m_list.size(); ++i) {
            auto const& c = m_list[i];
            float y = total - rowH * (i + 0.5f);
            std::string top = fmt::format("[{}] {}", c.o.source, c.o.file);
            std::string sub;
            if (c.brain) {
                sub = fmt::format("{} inputs, replayed to the end {} time{}, failed {}", c.inputs, c.replays, c.replays == 1 ? "" : "s", c.fails);
            }
            else {
                if (!c.o.author.empty()) sub += "by " + c.o.author;
                if (c.tps > 0) sub += fmt::format("{}{} TPS", sub.empty() ? "" : "  ", c.tps);
                if (c.o.gameVersion > 0.0) sub += fmt::format("{}GD {:.4g}", sub.empty() ? "" : "  ", c.o.gameVersion);
                if (c.o.downloads > 0) sub += fmt::format("{}{} downloads", sub.empty() ? "" : "  ", c.o.downloads);
                if (c.o.approved) sub += "  approved";
                if (!c.o.notes.empty()) sub += "  \"" + c.o.notes.substr(0, 40) + "\"";
            }
            auto* t = CCLabelBMFont::create(top.c_str(), "bigFont.fnt");
            t->setAnchorPoint({ 0.f, 0.5f });
            t->setPosition({ 4.f, y + 6.f });
            t->limitLabelWidth(vw - 80.f, 0.4f, 0.1f);
            menu->addChild(t);
            auto* s = CCLabelBMFont::create(sub.c_str(), "chatFont.fnt");
            s->setAnchorPoint({ 0.f, 0.5f });
            s->setPosition({ 4.f, y - 8.f });
            s->limitLabelWidth(vw - 80.f, 0.55f, 0.1f);
            s->setColor({ 200, 200, 220 });
            menu->addChild(s);
            auto* spr = ButtonSprite::create("Use", "goldFont.fnt", "GJ_button_01.png", 0.6f);
            auto* b = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MacroPicker::onUse));
            b->setTag(static_cast<int>(i));
            b->setPosition({ vw - 30.f, y });
            menu->addChild(b);
        }
        m_scroll->scrollToTop();
    }

    void onUse(CCObject* sender) {
        int i = static_cast<CCNode*>(sender)->getTag();
        if (i < 0 || i >= static_cast<int>(m_list.size())) {
            return;
        }
        useMacroChoice(m_level, m_list[i]);
        this->onClose(nullptr);
    }
};

// The compact menu uses the existing assistance settings and killswitch.
namespace {
    void toggleAssistance();
    bool assistanceOn() { return !buf.killed && cbfprofile::delayTicks() > 0; }
}

class BufferMenu : public geode::Popup {
    enum class Page { Buffer, Timing, Tools, Playback };
    static inline BufferMenu* s_open = nullptr;
    // v4.14 look: one dark panel, a header with the version and an ON / OFF chip, a master switch,
    // the other switches as real sliders in two columns, and a footer bar. Every row is the same
    // height and every gap the same size (the v4.9.1 rows were 1.5 units apart and ran into the
    // buttons under them).
    static constexpr float Width = 400.f, Height = 280.f;
    static constexpr float Pad = 14.f, Gap = 10.f;
    static constexpr float RowH = 28.f, RowPitch = 34.f;
    static constexpr std::array TimingLabels { "0.5f", "1f", "2f", "4f", "6f", "8f", "10f", "12f", "Off" };
    static constexpr int64_t timingTicks(size_t i) {
        return i + 1 == TimingLabels.size() ? 0 : STAGES[i].ticksAll;
    }
    struct Switch {
        char const* label;
        char const* key;  // nullptr = Assistance (the killswitch)
    };
    static constexpr std::array<Switch, 9> Switches { {
        { "Assistance", nullptr }, { "Plan ahead", "plan-ahead" }, { "Rescue", "rescue-inputs" },
        { "Wide clicks", "wide-window" }, { "Fly guard", "ship-release-help" }, { "Ship assist", "ship-assist" },
        { "Wave rescue", "wave-rescue" }, { "Macro guide", "macro-guide" }, { "Full log", "full-log" },
    } };

    Page m_page = Page::Buffer;
    CCNode* m_pageNode = nullptr;
    CCMenu* m_controls = nullptr;
    std::array<CCNode*, Switches.size()> m_tracks {};
    std::array<CCNode*, Switches.size()> m_knobs {};
    std::array<CCNode*, TimingLabels.size()> m_chips {};
    CCLabelBMFont* m_delayStatus = nullptr;
    CCNode* m_headPill = nullptr;
    CCLabelBMFont* m_headPillText = nullptr;

    static inline ccColor3B const ColorPanel { 17, 19, 28 };
    static inline ccColor3B const ColorEdge { 58, 63, 92 };
    static inline ccColor3B const ColorCard { 30, 33, 48 };
    static inline ccColor3B const ColorButton { 44, 48, 72 };
    static inline ccColor3B const ColorAccent { 99, 102, 241 };
    static inline ccColor3B const ColorOn { 64, 185, 110 };
    static inline ccColor3B const ColorOff { 72, 76, 100 };
    static inline ccColor3B const ColorDanger { 205, 72, 82 };
    static inline ccColor3B const ColorMuted { 150, 156, 186 };

    // a rounded panel in any color (scaled so small ones keep round corners)
    static CCNode* rounded(CCSize size, ccColor3B color, GLubyte opacity = 255) {
        auto* sprite = CCScale9Sprite::create("square02b_001.png");
        if (!sprite) {
            sprite = CCScale9Sprite::create("GJ_square07.png");
        }
        if (!sprite) {
            return nullptr;
        }
        float scale = std::clamp(size.height / 60.f, 0.1f, 1.f);
        sprite->setContentSize({ size.width / scale, size.height / scale });
        sprite->setScale(scale);
        sprite->setColor(color);
        sprite->setOpacity(opacity);
        auto* holder = CCNode::create();
        holder->setContentSize(size);
        holder->setAnchorPoint({ 0.5f, 0.5f });
        sprite->setPosition({ size.width / 2.f, size.height / 2.f });
        holder->addChild(sprite);
        return holder;
    }

    static void tint(CCNode* panel, ccColor3B color) {
        if (!panel) return;
        if (auto* children = panel->getChildren(); children && children->count() > 0) {
            if (auto* sprite = typeinfo_cast<CCScale9Sprite*>(children->objectAtIndex(0))) {
                sprite->setColor(color);
            }
        }
    }

    CCLabelBMFont* text(CCNode* parent, std::string const& value, CCPoint at, float scale, float maxWidth, CCPoint anchor,
                        ccColor3B color = { 255, 255, 255 }) {
        auto* label = CCLabelBMFont::create(value.c_str(), "bigFont.fnt");
        label->setAnchorPoint(anchor);
        label->limitLabelWidth(maxWidth, scale, 0.12f);
        label->setPosition(at);
        label->setColor(color);
        parent->addChild(label);
        return label;
    }

    void header(std::string const& title, std::string const& sub, bool statusPill) {
        text(m_pageNode, title, { 40.f, Height - 20.f }, 0.5f, statusPill ? 250.f : 320.f, { 0.f, 0.5f });
        text(m_pageNode, sub, { 40.f, Height - 37.f }, 0.27f, statusPill ? 250.f : 320.f, { 0.f, 0.5f }, ColorMuted);
        if (auto* line = rounded({ Width - 2.f * Pad, 2.f }, ColorEdge)) {
            line->setPosition({ Width / 2.f, Height - 50.f });
            m_pageNode->addChild(line);
        }
        m_headPill = nullptr;
        m_headPillText = nullptr;
        if (statusPill && (m_headPill = rounded({ 54.f, 22.f }, ColorOff))) {
            m_headPill->setPosition({ Width - Pad - 27.f, Height - 26.f });
            m_pageNode->addChild(m_headPill);
            m_headPillText = text(m_headPill, "OFF", { 27.f, 11.f }, 0.4f, 46.f, { 0.5f, 0.5f });
        }
    }

    // a flat button; accent = the main action of a page
    template <class Callback>
    CCLabelBMFont* button(std::string const& title, CCPoint at, CCSize size, Callback callback, bool accent = false) {
        CCNode* face = rounded(size, accent ? ColorAccent : ColorButton);
        if (!face) return nullptr;
        auto* label = text(face, title, { size.width / 2.f, size.height / 2.f }, 0.4f, size.width - 14.f, { 0.5f, 0.5f });
        auto* item = CCMenuItemExt::createSpriteExtra(face, [callback](CCMenuItemSpriteExtra*) { callback(); });
        item->setPosition(at);
        m_controls->addChild(item);
        return label;
    }

    // a card with a label (and an optional second line) and a slider switch on the right; the
    // whole card toggles
    void switchRow(size_t index, CCPoint at, CCSize size, std::string const& sub = "") {
        auto const& sw = Switches[index];
        CCNode* face = rounded(size, ColorCard);
        if (!face) return;
        float labelW = size.width - 62.f;
        if (sub.empty()) {
            text(face, sw.label, { 12.f, size.height / 2.f }, 0.38f, labelW, { 0.f, 0.5f });
        }
        else {
            text(face, sw.label, { 12.f, size.height / 2.f + 6.f }, 0.45f, labelW, { 0.f, 0.5f });
            text(face, sub, { 12.f, size.height / 2.f - 8.f }, 0.25f, labelW, { 0.f, 0.5f }, ColorMuted);
        }
        if (auto* track = rounded({ 34.f, 18.f }, ColorOff)) {
            track->setPosition({ size.width - 12.f - 17.f, size.height / 2.f });
            face->addChild(track);
            m_tracks[index] = track;
            if (auto* knob = rounded({ 14.f, 14.f }, { 245, 246, 252 })) {
                knob->setPosition({ 9.f, 9.f });
                track->addChild(knob);
                m_knobs[index] = knob;
            }
        }
        char const* key = sw.key;
        auto* item = CCMenuItemExt::createSpriteExtra(face, [key](CCMenuItemSpriteExtra*) {
            if (!key) {
                toggleAssistance();
            }
            else {
                auto* mod = Mod::get();
                mod->setSettingValue<bool>(key, !mod->getSettingValue<bool>(key));
            }
            refreshStates();
        });
        item->setPosition(at);
        m_controls->addChild(item);
    }

    void footer(std::vector<std::pair<std::string, std::function<void()>>> const& items) {
        if (items.empty()) return;
        float n = static_cast<float>(items.size());
        float w = (Width - 2.f * Pad - (n - 1.f) * 8.f) / n;
        for (size_t i = 0; i < items.size(); ++i) {
            auto cb = items[i].second;
            button(items[i].first, { Pad + w / 2.f + static_cast<float>(i) * (w + 8.f), 24.f }, { w, 26.f }, [cb] { cb(); }, i == 0);
        }
    }

    void beginPage(Page page) {
        m_page = page;
        m_tracks.fill(nullptr);
        m_knobs.fill(nullptr);
        m_chips.fill(nullptr);
        m_delayStatus = nullptr;
        if (m_pageNode) m_pageNode->removeFromParent();
        m_pageNode = CCNode::create();
        m_mainLayer->addChild(m_pageNode);
        m_controls = CCMenu::create();
        m_controls->setPosition({ 0.f, 0.f });
        m_pageNode->addChild(m_controls);
    }

    // grid cell centers: two columns, rows down from the top of the body
    static CCPoint cell(int column, int row, float top) {
        float w = (Width - 2.f * Pad - Gap) / 2.f;
        return { Pad + w / 2.f + static_cast<float>(column) * (w + Gap), top - static_cast<float>(row) * RowPitch };
    }
    static CCSize cellSize() {
        return { (Width - 2.f * Pad - Gap) / 2.f, RowH };
    }

    void render(Page page) {
        beginPage(page);
        std::string version = Mod::get()->getVersion().toVString();
        auto* layer = GameManager::get()->m_playLayer;
        float bodyTop = Height - 74.f;

        if (page == Page::Buffer) {
            header("Click Before Frames", version + "  -  the menu key opens and closes this anywhere", true);
            auto delay = cbfprofile::delayTicks();
            std::string sub = delay == 0 ? std::string("timing set to Off") : fmt::format("holds a click back up to {:g}f", delay * TICK);
            switchRow(0, { Width / 2.f, bodyTop }, { Width - 2.f * Pad, 36.f }, sub);
            for (size_t i = 1; i < Switches.size(); ++i) {
                int k = static_cast<int>(i) - 1;
                switchRow(i, cell(k % 2, k / 2, bodyTop - 42.f), cellSize());
            }
            footer({ { "Timing", [this] { render(Page::Timing); } }, { "Tools", [this] { render(Page::Tools); } },
                     { "Settings", [] { geode::openSettingsPopup(Mod::get()); } } });
        }
        else if (page == Page::Timing) {
            header("Timing", "How long a click can be held back (1f = 4 physics ticks, wave at most 4f)", false);
            m_delayStatus = text(m_pageNode, "Max delay", { Width / 2.f, bodyTop + 4.f }, 0.45f, Width - 2.f * Pad, { 0.5f, 0.5f });
            float w = (Width - 2.f * Pad - 2.f * 8.f) / 3.f;
            for (size_t i = 0; i < TimingLabels.size(); ++i) {
                auto ticks = timingTicks(i);
                float column = static_cast<float>(i % 3), row = static_cast<float>(i / 3);
                CCNode* face = rounded({ w, RowH }, ColorButton);
                if (!face) continue;
                text(face, TimingLabels[i], { w / 2.f, RowH / 2.f }, 0.42f, w - 12.f, { 0.5f, 0.5f });
                auto* item = CCMenuItemExt::createSpriteExtra(face, [i, ticks](CCMenuItemSpriteExtra*) {
                    if (cbfprofile::delayTicks() != ticks) {
                        buf.stage = ticks == 0 ? STAGE_COUNT - 1 : static_cast<int>(i);
                        cycleStage(0);
                    }
                    refreshStates();
                });
                item->setPosition({ Pad + w / 2.f + column * (w + 8.f), bodyTop - 34.f - row * RowPitch });
                m_controls->addChild(item);
                m_chips[i] = face;
            }
            footer({ { "Back", [this] { render(Page::Buffer); } }, { "Fine ticks & keys", [] { geode::openSettingsPopup(Mod::get()); } } });
        }
        else if (page == Page::Tools) {
            header("Tools", "Logs, statistics and the guide macro", false);
            auto sz = cellSize();
            button("Copy log", cell(0, 0, bodyTop), sz, [] { exportConsole(); });
            button("Statistics", cell(1, 0, bodyTop), sz, [] { FLAlertLayer::create("Statistics", statsText(), "OK")->show(); });
            button("Logs folder", cell(0, 1, bodyTop), sz, [] {  // v4.7: the full logs are in logs/full
                std::error_code ec;
                auto dir = saveDir() / "logs";
                std::filesystem::create_directories(dir / "full", ec);
                if (!ec) file::openFolder(toAsp(dir));
            });
            button("Pick guide macro", cell(1, 1, bodyTop), sz, [] { geode::openSettingsPopup(Mod::get()); });
            button(Mod::get()->getSavedValue<bool>("pause-button", false) ? "Pause icon: on" : "Pause icon: off", cell(0, 2, bodyTop), sz,
                [this] {
                    auto* mod = Mod::get();
                    mod->setSavedValue("pause-button", !mod->getSavedValue<bool>("pause-button", false));
                    render(Page::Tools);
                });
            button("Playback", cell(1, 2, bodyTop), sz, [this] {
                account::refresh();
                render(Page::Playback);
            });
            if (layer) {
                button(buf.panelOpen ? "Hide log" : "Show log", cell(0, 3, bodyTop), sz, [this] {
                    buf.panelOpen = !buf.panelOpen;
                    refreshPanel();
                    render(Page::Tools);
                });
                button("Run check", cell(1, 3, bodyTop), sz, [] {
                    benchPending = true;
                    FLAlertLayer::create("Run check", "Restart from the beginning to check your recorded run. See Statistics for the result.", "OK")->show();
                });
            }
            text(m_pageNode, "Macro guide: " + guideStatus(), { Width / 2.f, 50.f }, 0.3f, Width - 2.f * Pad, { 0.5f, 0.5f }, ColorMuted);
            footer({ { "Back", [this] { render(Page::Buffer); } } });
        }
        else {
            header("Playback", "Autoplay with your own macros", false);
            float full = Width - 2.f * Pad;
            if (!account::isLinked()) {
                if (account::linking) {
                    text(m_pageNode, "Waiting for Discord...", { Width / 2.f, bodyTop }, 0.42f, full, { 0.5f, 0.5f });
                }
                else {
                    button("Link with Discord", { Width / 2.f, bodyTop }, { full, RowH }, [this] {
                        account::startLink();
                        render(Page::Playback);
                    }, true);
                }
                text(m_pageNode, account::status, { Width / 2.f, bodyTop - RowPitch }, 0.32f, full, { 0.5f, 0.5f }, ColorMuted);
            }
            else if (layer && !layer->m_isPlatformer) {
                button(autoplay.active ? "Stop autoplay" : "Start autoplay", { Width / 2.f, bodyTop }, { full, RowH }, [this] {
                    if (autoplay.active) stopAutoplay("");
                    else {
                        std::string why;
                        if (!startAutoplay(&why)) FLAlertLayer::create("Autoplay", why, "OK")->show();
                    }
                    render(Page::Playback);
                }, true);
                auto sz = cellSize();
                button("Choose macro", cell(0, 1, bodyTop), sz, [] {
                    if (auto* picker = MacroPicker::create()) picker->show();
                });
                button(Mod::get()->getSavedValue<bool>("autoplay-takeover", false) ? "Take over: on" : "Take over: off", cell(1, 1, bodyTop), sz,
                    [this] {
                        bool value = !Mod::get()->getSavedValue<bool>("autoplay-takeover", false);
                        Mod::get()->setSavedValue("autoplay-takeover", value);
                        if (autoplay.active) {
                            autoplay.takeOver = value;
                            if (autoplay.tag) autoplay.tag->setString(value ? "AUTOPLAY - TAKE OVER" : "AUTOPLAY");
                        }
                        render(Page::Playback);
                    });
            }
            else {
                text(m_pageNode, "Open a classic level to use autoplay.", { Width / 2.f, bodyTop }, 0.4f, full, { 0.5f, 0.5f });
            }
            button("Macros folder", { Width / 2.f, bodyTop - 2.f * RowPitch }, { full, RowH }, [] {
                std::error_code ec;
                std::filesystem::create_directories(macroDir(), ec);
                if (!ec) file::openFolder(toAsp(macroDir()));
            });
            footer({ { "Back", [this] { render(Page::Tools); } } });
        }
        refreshStates();
        handleTouchPriority(this);
    }

    void update(float) override {
        if (m_page == Page::Playback && account::dirty) {
            account::dirty = false;
            render(Page::Playback);
        }
    }

    bool init() {
        if (!Popup::init(Width, Height, "GJ_square01.png")) return false;
        // a 1.5 unit edge around a dark panel
        if (auto* edge = rounded({ Width, Height }, ColorEdge)) {
            if (m_bgSprite) m_bgSprite->setVisible(false);
            edge->setPosition({ Width / 2.f, Height / 2.f });
            m_mainLayer->addChild(edge, -3);
            if (auto* bg = rounded({ Width - 3.f, Height - 3.f }, ColorPanel)) {
                bg->setPosition({ Width / 2.f, Height / 2.f });
                m_mainLayer->addChild(bg, -2);
            }
        }
        s_open = this;
        render(Page::Buffer);
        scheduleUpdate();
        return true;
    }

    static bool switchValue(size_t i) {
        auto const* key = Switches[i].key;
        if (!key) return assistanceOn();
        auto* mod = Mod::get();
        return mod->hasSetting(key) && mod->getSettingValue<bool>(key);
    }

public:
    ~BufferMenu() override {
        if (s_open == this) s_open = nullptr;
    }

    static void refreshStates() {
        if (!s_open) return;
        if (s_open->m_page == Page::Timing) {
            auto delay = cbfprofile::delayTicks();
            for (size_t i = 0; i < s_open->m_chips.size(); ++i) {
                tint(s_open->m_chips[i], timingTicks(i) == delay ? ColorAccent : ColorButton);
            }
            if (auto* status = s_open->m_delayStatus) {
                auto value = delay == 0 ? std::string("Assistance off") :
                    fmt::format("{}: {:g}f ({} ticks)", buf.killed ? "Off, delay set to" : "Max delay", delay * TICK, delay);
                status->setString(value.c_str());
                status->limitLabelWidth(Width - 2.f * Pad, 0.45f, 0.12f);
            }
            return;
        }
        if (s_open->m_page != Page::Buffer) return;
        for (size_t i = 0; i < Switches.size(); ++i) {
            bool on = switchValue(i);
            tint(s_open->m_tracks[i], on ? ColorOn : ColorOff);
            if (auto* knob = s_open->m_knobs[i]) {
                knob->setPosition({ on ? 25.f : 9.f, 9.f });
            }
        }
        if (s_open->m_headPillText) {
            bool on = assistanceOn();
            s_open->m_headPillText->setString(on ? "ON" : "OFF");
            tint(s_open->m_headPill, on ? ColorOn : ColorDanger);
        }
    }

    static void open() {
        if (s_open && s_open->getParent()) {
            s_open->keyBackClicked();
            return;
        }
        auto* popup = new BufferMenu();
        if (!popup->init()) { delete popup; return; }
        popup->autorelease();
        popup->show();
    }
};

