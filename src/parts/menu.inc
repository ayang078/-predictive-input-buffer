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
    enum class Page { Main, Tools };
    static inline BufferMenu* s_open = nullptr;
    // v4.23 look: one small panel (about half of the old one), its own font so texture packs don't change
    // it, everything drawn in code. The max delay is on the front page; what you set once is under Tools.
    static constexpr float Width = 224.f, Height = 240.f;
    static constexpr float Pad = 12.f, Inner = Width - 2.f * Pad;
    static constexpr float RowH = 26.f, SmallRowH = 22.f, FootH = 22.f;
    static constexpr int DelayCount = STAGE_PRESETS;  // 0.5f ... 12f

    struct Row {
        char const* label;
        char const* hint;
        std::function<bool()> get;
        std::function<void()> flip;
    };
    struct Toggle {
        CCDrawNode* node;
        std::function<bool()> get;
        float w, h;
        int shown;  // -1: not drawn yet
    };

    Page m_page = Page::Main;
    CCNode* m_pageNode = nullptr;
    CCMenu* m_controls = nullptr;
    std::vector<Toggle> m_toggles;
    CCDrawNode* m_strip = nullptr;
    std::vector<CCLabelBMFont*> m_stripText;
    CCLabelBMFont* m_delayText = nullptr;
    CCLabelBMFont* m_sub = nullptr;

    static inline ccColor3B const Panel { 21, 22, 30 };
    static inline ccColor3B const Edge { 52, 55, 74 };
    static inline ccColor3B const Card { 31, 33, 45 };
    static inline ccColor3B const Line { 43, 46, 61 };
    static inline ccColor3B const Well { 14, 15, 21 };
    static inline ccColor3B const Accent { 124, 104, 255 };
    static inline ccColor3B const Off { 62, 66, 86 };
    static inline ccColor3B const Text { 240, 242, 250 };
    static inline ccColor3B const Muted { 142, 148, 174 };

    // (CCDrawNode takes premultiplied colors)
    static ccColor4F col(ccColor3B c, float a = 1.f) {
        return { c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a };
    }

    static void box(CCDrawNode* d, float x, float y, float w, float h, float r, ccColor4F fill) {
        r = std::min({ r, w / 2.f, h / 2.f });
        std::vector<CCPoint> pts;
        CCPoint const at[] = { { x + w - r, y + h - r }, { x + r, y + h - r }, { x + r, y + r }, { x + w - r, y + r } };
        for (int c = 0; c < 4; ++c) {
            for (int i = 0; i <= 9; ++i) {
                float a = (c * 90.f + i * 10.f) * 3.14159265f / 180.f;
                CCPoint p { at[c].x + r * std::cos(a), at[c].y + r * std::sin(a) };
                if (pts.empty() || ccpDistance(pts.back(), p) > 0.02f) {
                    pts.push_back(p);
                }
            }
        }
        while (pts.size() > 3 && ccpDistance(pts.back(), pts.front()) <= 0.02f) {
            pts.pop_back();
        }
        d->drawPolygon(pts.data(), static_cast<unsigned>(pts.size()), fill, 0.f, fill);
    }

    static CCNode* boxNode(float w, float h, float r, ccColor3B color) {
        auto* d = CCDrawNode::create();
        box(d, 0.f, 0.f, w, h, r, col(color));
        auto* holder = CCNode::create();
        holder->setContentSize({ w, h });
        holder->setAnchorPoint({ 0.5f, 0.5f });
        holder->addChild(d);
        return holder;
    }

    // scale 1 = 16 units high
    static CCLabelBMFont* text(CCNode* parent, std::string const& value, CCPoint at, float scale, float maxWidth, float anchorX,
                               ccColor3B color) {
        auto* label = CCLabelBMFont::create(value.c_str(), "exo2.fnt"_spr);
        if (!label) {
            label = CCLabelBMFont::create(value.c_str(), "bigFont.fnt");
            scale *= 0.55f;
        }
        label->setAnchorPoint({ anchorX, 0.5f });
        label->limitLabelWidth(maxWidth, scale, 0.1f);
        label->setPosition(at);
        label->setColor(color);
        parent->addChild(label);
        return label;
    }

    static void drawToggle(Toggle& t, bool on) {
        if (t.shown == static_cast<int>(on)) {
            return;
        }
        t.shown = on;
        t.node->clear();
        box(t.node, 0.f, 0.f, t.w, t.h, t.h / 2.f, col(on ? Accent : Off));
        float k = t.h - 4.f;
        box(t.node, on ? t.w - k - 2.f : 2.f, 2.f, k, k, k / 2.f, col({ 250, 250, 255 }));
    }

    // a click area of its own over [x, x + w] x [y, y + h]; `face` is drawn inside it
    template <class Callback>
    void clickable(CCNode* face, float x, float y, Callback callback, float grow = 1.f) {
        auto size = face->getContentSize();
        auto* item = CCMenuItemExt::createSpriteExtra(face, [callback](CCMenuItemSpriteExtra*) { callback(); });
        item->m_scaleMultiplier = grow;
        item->setPosition({ x + size.width / 2.f, y + size.height / 2.f });
        m_controls->addChild(item);
    }

    static CCNode* blank(float w, float h) {
        auto* n = CCNode::create();
        n->setContentSize({ w, h });
        n->setAnchorPoint({ 0.5f, 0.5f });
        return n;
    }

    void addToggle(CCNode* parent, float right, float midY, float w, float h, std::function<bool()> get) {
        auto* d = CCDrawNode::create();
        d->setPosition({ right - w, midY - h / 2.f });
        parent->addChild(d);
        m_toggles.push_back({ d, std::move(get), w, h, -1 });
    }

    static Row setting(char const* label, char const* hint, char const* key) {
        return { label, hint,
            [key] {
                auto* mod = Mod::get();
                return mod->hasSetting(key) && mod->getSettingValue<bool>(key);
            },
            [key] {
                auto* mod = Mod::get();
                mod->setSettingValue<bool>(key, !mod->getSettingValue<bool>(key));
            } };
    }

    // one card with a switch per row; the whole row clicks. Returns its lower edge.
    float card(std::vector<Row> const& rows, float top, float rowH) {
        float h = rowH * static_cast<float>(rows.size());
        auto* d = CCDrawNode::create();
        box(d, Pad, top - h, Inner, h, 7.f, col(Card));
        for (size_t i = 1; i < rows.size(); ++i) {
            box(d, Pad + 10.f, top - rowH * static_cast<float>(i) - 0.25f, Inner - 20.f, 0.5f, 0.f, col(Line));
        }
        m_pageNode->addChild(d);
        for (size_t i = 0; i < rows.size(); ++i) {
            auto const& row = rows[i];
            auto* face = blank(Inner, rowH);
            float mid = rowH / 2.f;
            if (row.hint) {
                text(face, row.label, { 10.f, mid + 4.6f }, 0.58f, Inner - 54.f, 0.f, Text);
                text(face, row.hint, { 10.f, mid - 5.6f }, 0.42f, Inner - 54.f, 0.f, Muted);
            }
            else {
                text(face, row.label, { 10.f, mid }, 0.56f, Inner - 54.f, 0.f, Text);
            }
            addToggle(face, Inner - 10.f, mid, 24.f, 13.f, row.get);
            auto flip = row.flip;
            clickable(face, Pad, top - rowH * static_cast<float>(i + 1), [flip] {
                flip();
                refreshStates();
            });
        }
        return top - h;
    }

    void button(std::string const& title, float x, float y, float w, std::function<void()> cb) {
        auto* face = boxNode(w, FootH, 6.f, Card);
        text(face, title, { w / 2.f, FootH / 2.f }, 0.54f, w - 12.f, 0.5f, Text);
        clickable(face, x, y, [cb] { cb(); }, 1.05f);
    }

    void header(std::string const& title, std::string const& sub) {
        text(m_pageNode, title, { Pad + 2.f, Height - 18.f }, 0.78f, Inner - 48.f, 0.f, Text);
        m_sub = text(m_pageNode, sub, { Pad + 2.f, Height - 32.f }, 0.46f, Inner - 48.f, 0.f, Muted);
    }

    void render(Page page) {
        m_page = page;
        m_toggles.clear();
        m_stripText.clear();
        m_strip = nullptr;
        m_delayText = m_sub = nullptr;
        if (m_pageNode) m_pageNode->removeFromParent();
        m_pageNode = CCNode::create();
        m_mainLayer->addChild(m_pageNode);
        m_controls = CCMenu::create();
        m_controls->setPosition({ 0.f, 0.f });
        m_pageNode->addChild(m_controls, 1);
        float half = (Inner - 6.f) / 2.f;
        if (page == Page::Main) {
            header("Click Before Frames", "");
            auto* master = blank(44.f, 26.f);
            addToggle(master, 42.f, 13.f, 32.f, 17.f, [] { return assistanceOn(); });
            clickable(master, Width - Pad - 44.f, Height - 38.f, [] {
                toggleAssistance();
                refreshStates();
            });

            text(m_pageNode, "Max delay", { Pad + 2.f, Height - 53.f }, 0.5f, 100.f, 0.f, Muted);
            m_delayText = text(m_pageNode, "", { Width - Pad - 2.f, Height - 53.f }, 0.5f, 100.f, 1.f, Text);
            float top = Height - 61.f;
            m_strip = CCDrawNode::create();
            m_strip->setPosition({ Pad, top - 20.f });
            m_pageNode->addChild(m_strip);
            float w = Inner / static_cast<float>(DelayCount);
            for (int i = 0; i < DelayCount; ++i) {
                auto* face = blank(w, 20.f);
                m_stripText.push_back(text(face, fmt::format("{:g}", STAGES[i].ticksAll * TICK), { w / 2.f, 10.f }, 0.5f, w, 0.5f, Muted));
                clickable(face, Pad + w * static_cast<float>(i), top - 20.f, [i] {
                    if (cbfprofile::delayTicks() != STAGES[i].ticksAll) {
                        buf.stage = i;
                        cycleStage(0);
                    }
                    refreshStates();
                });
            }
            card({ setting("Plan ahead", "judges a click with your next one in mind", "plan-ahead"),
                   setting("Ship assist", "early ship clicks wait up to 1 frame", "ship-assist"),
                   setting("Late clicks", "a click up to 2 frames late still counts", "rescue-inputs"),
                   setting("Macro guide", "lines your clicks up with a macro", "macro-guide") },
                top - 29.f, RowH);
            button("Tools", Pad, Pad, half, [this] { render(Page::Tools); });
            button("Settings", Pad + half + 6.f, Pad, half, [] { geode::openSettingsPopup(Mod::get()); });
        }
        else {
            header("Tools", "Guide macro: " + guideStatus());
            auto* mod = Mod::get();
            std::vector<Row> rows { setting("Full log", nullptr, "full-log"), setting("Route preview (test)", nullptr, "route-preview"),
                { "Pause menu icon", nullptr, [mod] { return mod->getSavedValue<bool>("pause-button", false); },
                    [mod] { mod->setSavedValue("pause-button", !mod->getSavedValue<bool>("pause-button", false)); } } };
            if (GameManager::get()->m_playLayer) {
                rows.push_back({ "Show log on screen", nullptr, [] { return buf.panelOpen; }, [] {
                    buf.panelOpen = !buf.panelOpen;
                    refreshPanel();
                } });
            }
            float y = card(rows, Height - 46.f, SmallRowH) - 9.f - FootH;
            button("Copy log", Pad, y, half, [] { exportConsole(); });
            button("Logs folder", Pad + half + 6.f, y, half, [] {  // v4.7: the full logs are in logs/full
                std::error_code ec;
                auto dir = saveDir() / "logs";
                std::filesystem::create_directories(dir / "full", ec);
                if (!ec) file::openFolder(toAsp(dir));
            });
            y -= FootH + 6.f;
            button("Statistics", Pad, y, half, [] { FLAlertLayer::create("Statistics", statsText(), "OK")->show(); });
            button("Pick macro", Pad + half + 6.f, y, half, [] { geode::openSettingsPopup(Mod::get()); });
            button("Back", Pad, Pad, Inner, [this] { render(Page::Main); });
        }
        refreshStates();
        handleTouchPriority(this);
    }

    bool init() {
        if (!Popup::init(Width, Height, "GJ_square01.png")) return false;
        if (m_bgSprite) m_bgSprite->setVisible(false);
        auto* bg = CCDrawNode::create();
        for (float g : { 5.f, 3.5f, 2.f }) {
            box(bg, -g, -g - 1.5f, Width + 2.f * g, Height + 2.f * g, 12.f + g, col({ 0, 0, 0 }, 0.13f));  // soft shadow
        }
        box(bg, 0.f, 0.f, Width, Height, 12.f, col(Edge));
        box(bg, 0.8f, 0.8f, Width - 1.6f, Height - 1.6f, 11.2f, col(Panel));
        m_mainLayer->addChild(bg, -2);
        auto* x = CCNode::create();
        x->setContentSize({ 20.f, 20.f });
        x->setAnchorPoint({ 0.5f, 0.5f });
        auto* d = CCDrawNode::create();
        box(d, 0.f, 0.f, 20.f, 20.f, 10.f, col(Edge));
        box(d, 0.8f, 0.8f, 18.4f, 18.4f, 9.2f, col(Card));
        d->drawSegment({ 7.f, 7.f }, { 13.f, 13.f }, 0.9f, col(Text));
        d->drawSegment({ 7.f, 13.f }, { 13.f, 7.f }, 0.9f, col(Text));
        x->addChild(d);
        this->setCloseButtonSpr(x, 1.f);
        s_open = this;
        render(Page::Main);
        return true;
    }

public:
    ~BufferMenu() override {
        if (s_open == this) s_open = nullptr;
    }

    static void refreshStates() {
        if (!s_open) return;
        for (auto& t : s_open->m_toggles) {
            drawToggle(t, t.get());
        }
        if (s_open->m_page != Page::Main) return;
        auto delay = cbfprofile::delayTicks();
        bool on = assistanceOn();
        if (auto* strip = s_open->m_strip) {
            strip->clear();
            box(strip, 0.f, 0.f, Inner, 20.f, 7.f, col(Well));
            float w = Inner / static_cast<float>(DelayCount);
            for (int i = 0; i < DelayCount; ++i) {
                bool picked = STAGES[i].ticksAll == delay;
                if (picked) {
                    box(strip, w * static_cast<float>(i) + 2.f, 2.f, w - 4.f, 16.f, 5.f, col(on ? Accent : Off));
                }
                s_open->m_stripText[i]->setColor(picked ? Text : Muted);
            }
        }
        if (s_open->m_delayText) {
            s_open->m_delayText->setString(delay == 0 ? "off" : fmt::format("{:g} frames", delay * TICK).c_str());
        }
        if (s_open->m_sub) {
            s_open->m_sub->setString((Mod::get()->getVersion().toVString() + (on ? "  -  on" : "  -  off")).c_str());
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
