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
    static constexpr float Width = 300.f, Height = 310.f;
    static constexpr float Top = Height - 246.f;  // v4.2: pages keep their layout from the top (v4.9.1: room for the header)
    static constexpr std::array TimingLabels { "0.5f", "1f", "2f", "4f", "6f", "8f", "10f", "12f", "Off" };

    static constexpr int64_t timingTicks(size_t i) {
        return i + 1 == TimingLabels.size() ? 0 : STAGES[i].ticksAll;
    }
    Page m_page = Page::Buffer;
    CCNode* m_pageNode = nullptr;
    CCMenu* m_controls = nullptr;
    std::array<CCLabelBMFont*, 7> m_states{};
    std::array<CCLabelBMFont*, TimingLabels.size()> m_presets{};
    CCLabelBMFont* m_delayStatus = nullptr;
    // v4.9.1 look: the ON / OFF pills and side bars of the switches, the timing chips, the header pill
    std::array<CCNode*, 7> m_pills{};
    std::array<CCNode*, 7> m_bars{};
    std::array<CCNode*, TimingLabels.size()> m_chips{};
    CCNode* m_headPill = nullptr;
    CCLabelBMFont* m_headPillText = nullptr;

    static inline ccColor3B const ColorOn { 72, 190, 110 };
    static inline ccColor3B const ColorOff { 82, 86, 104 };
    static inline ccColor3B const ColorRow { 36, 40, 66 };
    static inline ccColor3B const ColorPlain { 50, 56, 94 };
    static inline ccColor3B const ColorNav { 88, 101, 242 };
    static inline ccColor3B const ColorMuted { 165, 170, 200 };

    // a rounded panel in any color (scaled so small ones keep round corners)
    static CCNode* rounded(CCSize size, ccColor3B color, GLubyte opacity = 255) {
        auto* sprite = CCScale9Sprite::create("square02b_001.png");
        if (!sprite) {
            sprite = CCScale9Sprite::create("GJ_square07.png");
        }
        if (!sprite) {
            return nullptr;
        }
        float scale = std::min(1.f, size.height / 60.f);
        sprite->setContentSize({ size.width / scale, size.height / scale });
        sprite->setScale(scale);
        sprite->setColor(color);
        sprite->setOpacity(opacity);
        auto* holder = CCNode::create();
        holder->setContentSize(size);
        holder->setAnchorPoint({ 0.5f, 0.5f });
        sprite->setPosition({ size.width / 2.f, size.height / 2.f });
        holder->addChild(sprite);
        holder->setTag(1);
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

    void header(std::string const& title, std::string const& sub, bool statusPill) {
        auto* name = CCLabelBMFont::create(title.c_str(), "goldFont.fnt");
        name->limitLabelWidth(statusPill ? 190.f : 230.f, 0.72f, 0.2f);
        name->setAnchorPoint({ 0.f, 0.5f });
        name->setPosition({ 44.f, Height - 20.f });
        m_pageNode->addChild(name);
        auto* line = text(m_pageNode, sub, { 44.f, Height - 39.f }, 0.3f, statusPill ? 180.f : 225.f, { 0.f, 0.5f });
        line->setColor(ColorMuted);
        m_headPill = nullptr;
        m_headPillText = nullptr;
        if (statusPill) {
            if ((m_headPill = rounded({ 52.f, 22.f }, ColorOff))) {
                m_headPill->setPosition({ Width - 42.f, Height - 28.f });
                m_pageNode->addChild(m_headPill);
                m_headPillText = text(m_headPill, "OFF", { 26.f, 11.f }, 0.42f, 44.f, { 0.5f, 0.5f });
            }
        }
    }

    CCLabelBMFont* text(CCNode* parent, std::string const& value, CCPoint at,
                        float scale, float maxWidth, CCPoint anchor) {
        auto* label = CCLabelBMFont::create(value.c_str(), "bigFont.fnt");
        label->setAnchorPoint(anchor);
        label->limitLabelWidth(maxWidth, scale, 0.18f);
        label->setPosition(at);
        parent->addChild(label);
        return label;
    }

    // v4.9.1: switches are dark rows with a colored side bar and an ON / OFF pill; page buttons
    // are blue; the rest are plain
    enum class Look { Plain, Nav, Chip };

    template <class Callback>
    CCLabelBMFont* button(char const* title, CCPoint at, float width, Callback callback, int stateIndex = -1, Look look = Look::Plain) {
        constexpr float h = 29.f;
        bool nav = look == Look::Nav || (look == Look::Plain && (std::string_view(title) == "Back" || std::string_view(title) == "Timing" ||
                                                                 std::string_view(title) == "Tools" || std::string_view(title) == "Playback"));
        ccColor3B color = stateIndex >= 0 ? ColorRow : nav ? ColorNav : ColorPlain;
        CCNode* face = rounded({ width, h }, color);
        if (!face) {
            auto* fallback = CCScale9Sprite::create("GJ_square07.png");
            fallback->setContentSize({ width, h });
            fallback->setOpacity(180);
            face = fallback;
        }
        CCLabelBMFont* label;
        if (stateIndex >= 0) {
            if (auto* bar = rounded({ 4.f, h - 10.f }, ColorOff)) {
                bar->setPosition({ 8.f, h / 2.f });
                face->addChild(bar);
                m_bars[stateIndex] = bar;
            }
            label = text(face, title, { 17.f, h / 2.f }, 0.44f, width - 80.f, { 0.f, 0.5f });
            if (auto* pill = rounded({ 46.f, 19.f }, ColorOff)) {
                pill->setPosition({ width - 30.f, h / 2.f });
                face->addChild(pill);
                m_pills[stateIndex] = pill;
                m_states[stateIndex] = text(pill, "OFF", { 23.f, 9.5f }, 0.38f, 40.f, { 0.5f, 0.5f });
            }
            else {
                m_states[stateIndex] = text(face, "OFF", { width - 12.f, h / 2.f }, 0.43f, 45.f, { 1.f, 0.5f });
            }
        }
        else {
            label = text(face, title, { width / 2.f, h / 2.f }, 0.44f, width - 12.f, { 0.5f, 0.5f });
        }
        auto* item = CCMenuItemExt::createSpriteExtra(face, [callback](CCMenuItemSpriteExtra*) { callback(); });
        item->setPosition(at);
        m_controls->addChild(item);
        return label;
    }

    void render(Page page) {
        m_page = page;
        m_states.fill(nullptr);
        m_presets.fill(nullptr);
        m_pills.fill(nullptr);
        m_bars.fill(nullptr);
        m_chips.fill(nullptr);
        m_delayStatus = nullptr;
        if (m_pageNode) m_pageNode->removeFromParent();
        m_pageNode = CCNode::create();
        m_mainLayer->addChild(m_pageNode);
        m_controls = CCMenu::create();
        m_controls->setPosition({ 0.f, 0.f });
        m_pageNode->addChild(m_controls);

        constexpr float left = 83.f, right = Width - left, half = 127.f, full = 261.f;
        std::string version = Mod::get()->getVersion().toVString();
        if (page == Page::Buffer) {
            header("Click Before Frames", version + "  |  menu key opens and closes this anywhere", true);
            button("Assistance", { Width / 2, 179 + Top }, full, [] { toggleAssistance(); }, 0);
            struct Option { char const* label; char const* key; };
            static constexpr Option options[] = {
                { "Wide early clicks", "wide-window" }, { "Rescue inputs", "rescue-inputs" },
                { "Straight-fly guard", "ship-release-help" }, { "Plan ahead", "plan-ahead" },
                { "Macro guide", "macro-guide" }, { "Wave wall rescue", "wave-rescue" }
            };
            // v4.10: six switches, 30.5 apart (was five, 34 apart)
            for (int i = 0; i < 6; ++i) {
                auto key = options[i].key;
                button(options[i].label, { Width / 2, 145.f + Top - 30.5f * i }, full, [key] {
                    auto* mod = Mod::get();
                    mod->setSettingValue<bool>(key, !mod->getSettingValue<bool>(key));
                }, i + 1);
            }
            button("Timing", { left, 25 }, half, [this] { render(Page::Timing); });
            button("Tools", { right, 25 }, half, [this] { render(Page::Tools); });
            refreshStates();
            handleTouchPriority(this);
            return;
        }
        if (page == Page::Timing) {
            header("Timing", "How long a click can be held back", false);
            m_delayStatus = text(m_pageNode, "Active delay", { Width / 2, 188 + Top }, 0.53f, full, { 0.5f, 0.5f });
            text(m_pageNode, "1f = 4 physics ticks. Wave caps at 4f.", { Width / 2, 166 + Top }, 0.38f, full, { 0.5f, 0.5f });
            for (size_t i = 0; i < m_presets.size(); ++i) {
                auto ticks = timingTicks(i);
                auto* label = TimingLabels[i];
                float column = static_cast<float>(i % 4), row = static_cast<float>(i / 4);
                m_presets[i] = button(label, { 51.f + 66.f * column, 138.f + Top - 35.f * row }, 61.f, [i, ticks] {
                    if (cbfprofile::delayTicks() == ticks) return;
                    buf.stage = ticks == 0 ? STAGE_COUNT - 1 : static_cast<int>(i);
                    cycleStage(0);
                }, -1, Look::Chip);
                if (m_presets[i]) {
                    m_chips[i] = m_presets[i]->getParent();  // the chip's face
                }
            }
            button("Back", { left, 30 }, half, [this] { render(Page::Buffer); });
            button("Fine ticks & keys", { right, 30 }, half, [] { geode::openSettingsPopup(Mod::get()); });
            refreshStates();
            handleTouchPriority(this);
            return;
        }

        auto* layer = GameManager::get()->m_playLayer;
        if (page == Page::Tools) {
            header("Tools", "Logs, statistics, the guide macro", false);
            button("Copy log", { left, 170 + Top }, half, [] { exportConsole(); });
            button("Statistics", { right, 170 + Top }, half, [] {
                FLAlertLayer::create("Statistics", statsText(), "OK")->show();
            });
            if (layer) {
                button(buf.panelOpen ? "Hide log" : "Show log", { left, 126 + Top }, half, [this] {
                    buf.panelOpen = !buf.panelOpen;
                    refreshPanel();
                    render(Page::Tools);
                });
                button("Run check", { right, 126 + Top }, half, [] {
                    benchPending = true;
                    FLAlertLayer::create("Run check", "Restart from the beginning to check your recorded run. See Statistics for the result.", "OK")->show();
                });
            }
            button(Mod::get()->getSavedValue<bool>("pause-button", false) ? "Pause icon: On" : "Pause icon: Off",
                   { left, 80 + Top }, half, [this] {
                auto* mod = Mod::get();
                mod->setSavedValue("pause-button", !mod->getSavedValue<bool>("pause-button", false));
                render(Page::Tools);
            });
            button("Playback", { right, 80 + Top }, half, [this] {
                account::refresh();
                render(Page::Playback);
            });
            // v4.2 macro guide: which macro it uses, and where to pick one
            button("Pick guide macro", { left, 98 }, half, [] { geode::openSettingsPopup(Mod::get()); });
            button("Logs folder", { right, 98 }, half, [] {  // v4.7: the full logs are in logs/full
                std::error_code ec;
                auto dir = saveDir() / "logs";
                std::filesystem::create_directories(dir / "full", ec);
                if (!ec) file::openFolder(toAsp(dir));
            });
            text(m_pageNode, "Macro guide: " + guideStatus(), { Width / 2, 66 }, 0.36f, full, { 0.5f, 0.5f });
        }
        else {
            header("Playback", "Autoplay with your own macros", false);
            if (!account::isLinked()) {
                if (account::linking) {
                    text(m_pageNode, "Waiting for Discord...", { Width / 2, 174 + Top }, 0.47f, full, { 0.5f, 0.5f });
                }
                else {
                    button("Link with Discord", { Width / 2, 174 + Top }, full, [this] {
                        account::startLink();
                        render(Page::Playback);
                    });
                }
                text(m_pageNode, account::status, { Width / 2, 133 + Top }, 0.42f, full, { 0.5f, 0.5f });
            }
            else if (layer && !layer->m_isPlatformer) {
                button(autoplay.active ? "Stop autoplay" : "Start autoplay", { Width / 2, 174 + Top }, full, [this] {
                    if (autoplay.active) stopAutoplay("");
                    else {
                        std::string why;
                        if (!startAutoplay(&why)) FLAlertLayer::create("Autoplay", why, "OK")->show();
                    }
                    render(Page::Playback);
                });
                button("Choose macro", { left, 132 + Top }, half, [] {
                    if (auto* picker = MacroPicker::create()) picker->show();
                });
                button(Mod::get()->getSavedValue<bool>("autoplay-takeover", false) ? "Take over: On" : "Take over: Off",
                       { right, 132 + Top }, half, [this] {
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
                text(m_pageNode, "Open a classic level to use autoplay.", { Width / 2, 163 + Top }, 0.45f, full, { 0.5f, 0.5f });
            }
            button("Macros folder", { Width / 2, 80 + Top }, full, [] {
                std::error_code ec;
                std::filesystem::create_directories(macroDir(), ec);
                if (!ec) file::openFolder(toAsp(macroDir()));
            });
        }
        button("Back", { Width / 2, 30 }, half, [this] {
            render(m_page == Page::Tools ? Page::Buffer : Page::Tools);
        });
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
        // v4.9.1 look: a dark panel with a colored header band and a thin colored frame
        if (auto* bg = rounded({ Width, Height }, { 18, 20, 34 }, 250)) {
            if (m_bgSprite) m_bgSprite->setVisible(false);
            bg->setPosition({ Width / 2.f, Height / 2.f });
            m_mainLayer->addChild(bg, -3);
            if (auto* band = rounded({ Width - 14.f, 44.f }, { 84, 70, 188 }, 120)) {
                band->setPosition({ Width / 2.f, Height - 29.f });
                m_mainLayer->addChild(band, -2);
            }
            if (auto* frame = CCScale9Sprite::create("GJ_square07.png")) {
                frame->setContentSize({ Width, Height });
                frame->setColor({ 120, 132, 255 });
                frame->setOpacity(150);
                frame->setPosition({ Width / 2.f, Height / 2.f });
                m_mainLayer->addChild(frame, -1);
            }
        }
        s_open = this;
        render(Page::Buffer);
        scheduleUpdate();
        return true;
    }

public:
    ~BufferMenu() override {
        if (s_open == this) s_open = nullptr;
    }

    static void refreshStates() {
        if (!s_open) return;
        if (s_open->m_page == Page::Timing) {
            auto delay = cbfprofile::delayTicks();
            for (size_t i = 0; i < s_open->m_presets.size(); ++i) {
                auto ticks = timingTicks(i);
                if (auto* preset = s_open->m_presets[i]) {
                    preset->setColor(ccColor3B{ 255, 255, 255 });
                }
                tint(s_open->m_chips[i], ticks == delay ? ColorOn : ColorPlain);
            }
            if (auto* status = s_open->m_delayStatus) {
                auto value = delay == 0 ? std::string("Assistance off") :
                    fmt::format("{}: {:g}f ({} ticks)", buf.killed ? "Off, delay set to" : "Max delay", delay * TICK, delay);
                status->setString(value.c_str());
                status->limitLabelWidth(261.f, 0.53f, 0.18f);
            }
            return;
        }
        if (s_open->m_page != Page::Buffer) return;
        bool values[] = { assistanceOn(), buf.wideEnabled, buf.autoNormalRuns, buf.shipGuard, buf.planAhead, buf.guideOn, buf.waveRescue };
        for (int i = 0; i < 7; ++i) {
            if (auto* state = s_open->m_states[i]) {
                state->setString(values[i] ? "ON" : "OFF");
                state->setColor(s_open->m_pills[i] ? ccColor3B{ 255, 255, 255 }
                                : values[i] ? ccColor3B{ 157, 231, 161 } : ccColor3B{ 205, 205, 205 });
            }
            tint(s_open->m_pills[i], values[i] ? ColorOn : ColorOff);
            tint(s_open->m_bars[i], values[i] ? ColorOn : ColorOff);
        }
        if (s_open->m_headPillText) {
            s_open->m_headPillText->setString(values[0] ? "ON" : "OFF");
            tint(s_open->m_headPill, values[0] ? ColorOn : ccColor3B{ 200, 70, 80 });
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

