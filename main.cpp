#include <Geode/Geode.hpp>
#include <Geode/modify/FLAlertLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

static bool s_choosing = false;
static bool s_repause = false;
static Ref<GJGameLevel> s_origin;
constexpr size_t MAX_LEVELS = 10;

// ---------- Saved list: "local|id|rev|name" ----------
struct Entry { bool local; int id; int rev; std::string name; };

static std::vector<std::string> rawList() {
    return Mod::get()->getSavedValue<std::vector<std::string>>("levels");
}
static void saveList(std::vector<std::string> const& list) {
    Mod::get()->setSavedValue("levels", list);
}
static Entry parse(std::string const& s) {
    auto parts = utils::string::split(s, "|");
    if (parts.size() < 4) return { false, 0, 0, "?" };
    return {
        parts[0] == "1",
        utils::numFromString<int>(parts[1]).unwrapOr(0),
        utils::numFromString<int>(parts[2]).unwrapOr(0),
        parts[3]
    };
}
static std::string pack(GJGameLevel* level) {
    bool local = level->m_levelType == GJLevelType::Editor;
    return fmt::format("{}|{}|{}|{}", local ? 1 : 0, level->m_levelID.value(),
        level->m_levelRev, std::string(level->m_levelName));
}

static void notify(char const* text) {
    Notification::create(text)->show();
}

// Leaves the level that is currently being played
static void leaveLevel() {
    if (auto play = PlayLayer::get()) play->onQuit();
}

static void openEntry(Entry const& e) {
    CCScene* scene = nullptr;
    if (e.local) {
        for (auto level : CCArrayExt<GJGameLevel*>(LocalLevelManager::sharedState()->m_localLevels)) {
            if (std::string(level->m_levelName) == e.name && level->m_levelRev == e.rev) {
                leaveLevel();
                scene = EditLevelLayer::scene(level);
                break;
            }
        }
        if (!scene) return notify("Level not found. Was it renamed or deleted?");
    } else {
        leaveLevel();
        auto search = GJSearchObject::create(SearchType::Search, std::to_string(e.id));
        scene = LevelBrowserLayer::scene(search);
    }
    CCDirector::get()->replaceScene(CCTransitionFade::create(.5f, scene));
}

static void startChoosing(bool myLevels) {
    auto play = PlayLayer::get();
    if (!play) return;
    s_origin = play->m_level;
    s_choosing = true;
    leaveLevel();
    CCScene* scene = myLevels
        ? LevelBrowserLayer::scene(GJSearchObject::create(SearchType::MyLevels))
        : LevelSearchLayer::scene(0);
    CCDirector::get()->replaceScene(CCTransitionFade::create(.5f, scene));
    notify("Choose a level (go to the main menu to cancel)");
}

// ---------- The PLUS popup ----------
class ShelfPopup : public Popup {
protected:
    CCNode* m_rows = nullptr;

    bool init() {
        if (!Popup::init(340.f, 280.f)) return false;
        this->setTitle("PLUS");
        // the + goes top left, so the close button moves to the top right
        m_closeBtn->setPosition({ 340.f, 280.f });

        auto plus = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("+"),
            [this](CCMenuItemSpriteExtra*) {
                if (rawList().size() >= MAX_LEVELS) return notify("Max 10 levels");
                createQuickPopup("Add level", "Where is the level?", "My Levels", "Online",
                    [](FLAlertLayer*, bool online) { startChoosing(!online); });
            });
        m_buttonMenu->addChildAtPosition(plus, Anchor::TopLeft, { 28.f, -24.f });

        this->refresh();
        return true;
    }

    void refresh() {
        if (m_rows) m_rows->removeFromParent();
        m_rows = CCNode::create();
        m_mainLayer->addChild(m_rows);
        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        m_rows->addChild(menu);

        auto list = rawList();
        if (list.empty()) {
            auto label = CCLabelBMFont::create("Press + to add a level", "bigFont.fnt");
            label->setScale(.45f);
            label->setPosition({ 170.f, 130.f });
            m_rows->addChild(label);
        }
        for (size_t i = 0; i < list.size(); i++) {
            float y = 230.f - i * 22.f;
            auto e = parse(list[i]);

            auto name = CCLabelBMFont::create(e.name.c_str(), "bigFont.fnt");
            name->limitLabelWidth(230.f, .5f, .1f);
            auto open = CCMenuItemExt::createSpriteExtra(name,
                [e](CCMenuItemSpriteExtra*) { openEntry(e); });
            open->setPosition({ 150.f, y });
            menu->addChild(open);

            auto x = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
            x->setScale(.6f);
            auto del = CCMenuItemExt::createSpriteExtra(x,
                [this, i](CCMenuItemSpriteExtra*) {
                    createQuickPopup("Delete", "Remove this level from the list?", "No", "Yes",
                        [self = Ref(this), i](FLAlertLayer*, bool yes) {
                            auto list = rawList();
                            if (!yes || i >= list.size()) return;
                            list.erase(list.begin() + i);
                            saveList(list);
                            self->refresh();
                        });
                });
            del->setPosition({ 305.f, y });
            menu->addChild(del);
        }
        handleTouchPriority(this);
    }

public:
    static ShelfPopup* create() {
        auto ret = new ShelfPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ---------- Pause menu button ----------
class $modify(ShelfPause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        auto sprite = ButtonSprite::create("PLUS");
        sprite->setScale(.6f);
        auto btn = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ShelfPause::onShelf));
        btn->setPosition({ win.width - 45.f, 25.f });
        menu->addChild(btn);
        this->addChild(menu, 10);
    }
    void onShelf(CCObject*) {
        ShelfPopup::create()->show();
    }
};

// ---------- Return to the pause menu after choosing ----------
class $modify(ShelfPlay, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        if (s_repause) {
            s_repause = false;
            this->scheduleOnce(schedule_selector(ShelfPlay::openPause), .7f);
        }
    }
    void openPause(float) {
        this->pauseGame(false);
    }
};

// ---------- "View" becomes "Choose" ----------
static void relabel(CCNode* node) {
    if (auto label = typeinfo_cast<CCLabelBMFont*>(node)) {
        if (std::string_view(label->getString()) == "View") {
            label->setString("Choose");
            label->limitLabelWidth(45.f, .8f, .1f);
        }
    }
    for (auto child : CCArrayExt<CCNode*>(node->getChildren())) relabel(child);
}

class $modify(ShelfCell, LevelCell) {
    void loadFromLevel(GJGameLevel* level) {
        LevelCell::loadFromLevel(level);
        if (s_choosing) relabel(this);
    }
    void onClick(CCObject* sender) {
        if (!s_choosing) return LevelCell::onClick(sender);
        Ref<GJGameLevel> level = m_level;
        createQuickPopup("Choose",
            fmt::format("Are you sure you want <cy>{}</c>?", std::string(level->m_levelName)),
            "No", "Yes",
            [level](FLAlertLayer*, bool yes) {
                if (!yes || !s_choosing) return;
                auto list = rawList();
                if (list.size() < MAX_LEVELS) {
                    list.push_back(pack(level));
                    saveList(list);
                }
                s_choosing = false;
                if (!s_origin) return;
                s_repause = true;
                CCDirector::get()->replaceScene(CCTransitionFade::create(.5f,
                    PlayLayer::scene(s_origin, false, false)));
            });
    }
};

class $modify(MenuLayer) {
    bool init() {
        s_choosing = false;
        s_repause = false;
        return MenuLayer::init();
    }
};

// ---------- Space bar on the high object warning ----------
// Only popups that appear because Play was pressed get marked,
// so Space can never confirm things like "Delete level".
static std::vector<CCNode*> sceneChildren() {
    std::vector<CCNode*> out;
    auto scene = CCDirector::get()->getRunningScene();
    for (auto child : CCArrayExt<CCNode*>(scene->getChildren())) out.push_back(child);
    return out;
}
static void markNewAlerts(std::vector<CCNode*> const& before) {
    for (auto node : sceneChildren()) {
        if (std::find(before.begin(), before.end(), node) != before.end()) continue;
        if (auto alert = typeinfo_cast<FLAlertLayer*>(node)) {
            if (alert->m_button2) alert->setID("play-warning"_spr);
        }
    }
}

class $modify(LevelInfoLayer) {
    void onPlay(CCObject* sender) {
        auto before = sceneChildren();
        LevelInfoLayer::onPlay(sender);
        markNewAlerts(before);
    }
};
class $modify(EditLevelLayer) {
    void onPlay(CCObject* sender) {
        auto before = sceneChildren();
        EditLevelLayer::onPlay(sender);
        markNewAlerts(before);
    }
};
class $modify(FLAlertLayer) {
    void keyDown(enumKeyCodes key, double timestamp) {
        if (key == KEY_Space && this->getID() == "play-warning"_spr) {
            this->setID("");
            return this->onBtn2(m_button2);
        }
        FLAlertLayer::keyDown(key, timestamp);
    }
};
