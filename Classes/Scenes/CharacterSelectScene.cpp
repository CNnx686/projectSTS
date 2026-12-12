#include "CharacterSelectScene.h"

#include "MapScene.h"
#include "MenuUI.h"

#include <algorithm>
#include <array>
#include <random>

using namespace cocos2d;

namespace {

struct Matchup {
    const char* strategy;
    std::array<const char*, 3> cards;
    std::array<const char*, 3> moves;
};

constexpr Matchup hayek{u8"先铺垫，再放重击", {"battle_spirit", "break_guard", "heavy_slash"},
    {u8"加 1 点力量", u8"施加 1 层脆弱", u8"用掉首攻翻倍"}};
constexpr Matchup lainly{u8"低费试探，靠技能连锁", {"light_strike", "spark", nullptr},
    {u8"先打伤害，留能量", u8"打出技能牌", u8"60% 概率再结算"}};

std::string relicName(const std::string& id)
{
    if (id == "veteran_gloves") return u8"老练手套";
    if (id == "star_poker") return u8"星空扑克牌";
    return id;
}

void addExample(Node& panel, const sts::Character& character, const sts::GameData& data,
    const Matchup& matchup, const Color4F& accent)
{
    std::array<std::string, 3> titles;
    for (std::size_t index = 0; index < titles.size(); ++index)
    {
        const auto id = matchup.cards[index];
        if (!id)
        {
            titles[index] = u8"自动判定连锁";
            continue;
        }
        const auto card = data.card(id);
        if (!card || std::find(character.deck.begin(), character.deck.end(), id) == character.deck.end())
        {
            return;
        }
        titles[index] = card->name + u8" · " + std::to_string(card->cost) + u8" 费";
    }

    MenuUI::addLabel(panel, u8"首回合示例 · 若抽到这些牌", 17.f, {242.f, 106.f});
    auto route = DrawNode::create();
    route->drawSegment({87.f, 78.f}, {397.f, 78.f}, 1.5f, accent);
    panel.addChild(route);
    for (std::size_t index = 0; index < titles.size(); ++index)
    {
        const auto x = 87.f + 155.f * static_cast<float>(index);
        route->drawSolidCircle({x, 78.f}, 5.f, 0.f, 18, accent);
        MenuUI::addLabel(panel, titles[index], 16.f, {x, 56.f});
        MenuUI::addLabel(panel, matchup.moves[index], 15.f, {x, 31.f});
    }
}

} // namespace

bool CharacterSelectScene::init()
{
    if (!Scene::init())
    {
        return false;
    }

    session_ = std::make_shared<AdventureSession>();
    const auto director = Director::getInstance();
    const auto visible = director->getVisibleSize();
    auto background = LayerColor::create(Color4B(17, 24, 33, 255), visible.width, visible.height);
    background->setPosition(director->getVisibleOrigin());
    addChild(background);

    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, u8"选择角色", 40.f, center + Vec2(0.f, 275.f));
    MenuUI::addLabel(*this, u8"比较起手打法，选定后确认开局。", 18.f, center + Vec2(0.f, 227.f));

    const auto roster = session_->data->characters();
    const float count = static_cast<float>(roster.size());
    for (std::size_t index = 0; index < roster.size(); ++index)
    {
        const auto& character = roster[index];
        const auto* matchup = character.id == "hayek" ? &hayek : character.id == "lainly" ? &lainly : nullptr;
        const auto accent = character.id == "hayek" ? Color4F(0.98f, 0.77f, 0.50f, 1.f) :
            Color4F(0.54f, 0.86f, 0.81f, 1.f);
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 518.f;
        auto button = MenuUI::addButton(*this, "", center + Vec2(x, 15.f));
        button->setContentSize({484.f, 372.f});
        button->addClickEventListener([this, index](Ref*) { select(index); });

        auto heading = MenuUI::addLabel(*button, character.name, 28.f, {242.f, 301.f});
        heading->setTextColor(Color4B(accent));
        MenuUI::addLabel(*button, matchup ? matchup->strategy : character.text, 22.f, {242.f, 253.f});
        MenuUI::addLabel(*button, u8"生命 " + std::to_string(character.maxHp) + u8"　起始牌组 "
            + std::to_string(character.deck.size()) + u8" 张", 19.f, {242.f, 209.f});

        std::string relics = u8"初始遗物";
        if (character.relics.empty())
        {
            relics += u8" · 无";
        }
        for (const auto& id : character.relics)
        {
            relics += u8" · " + relicName(id);
        }
        MenuUI::addLabel(*button, relics, 18.f, {242.f, 166.f});
        if (matchup)
        {
            addExample(*button, character, *session_->data, *matchup, accent);
        }

        auto frame = DrawNode::create();
        frame->drawRect({3.f, 3.f}, {481.f, 369.f}, Color4F(1.f, 0.95f, 0.81f, 1.f));
        frame->drawRect({5.f, 5.f}, {479.f, 367.f}, Color4F(1.f, 0.95f, 0.81f, 1.f));
        frame->setVisible(false);
        button->addChild(frame);
        auto badge = MenuUI::addLabel(*button, u8"可选择", 16.f, {410.f, 338.f});
        choices_.push_back({character.id, character.name, frame, badge});
    }

    feedback_ = MenuUI::addLabel(*this, roster.empty() ? u8"暂无可选角色。" : u8"请先选一位角色。",
        18.f, center + Vec2(0.f, -213.f));
    start_ = MenuUI::addButton(*this, u8"确认开局", center + Vec2(0.f, -275.f));
    start_->setEnabled(false);
    start_->addClickEventListener([this](Ref*) { startRun(); });

    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(-408.f, -275.f));
    back->setContentSize({220.f, 52.f});
    back->addClickEventListener([](Ref*) { Director::getInstance()->popScene(); });

    auto keys = EventListenerKeyboard::create();
    keys->onKeyPressed = [this](EventKeyboard::KeyCode key, Event*) {
        using Key = EventKeyboard::KeyCode;
        if (choices_.empty() || starting_)
        {
            return;
        }
        if (key == Key::KEY_LEFT_ARROW || key == Key::KEY_RIGHT_ARROW)
        {
            const auto current = std::find_if(choices_.begin(), choices_.end(),
                [this](const Choice& choice) { return choice.id == selected_; });
            const auto index = static_cast<std::size_t>(current - choices_.begin());
            const auto count = choices_.size();
            select(index == count ? (key == Key::KEY_LEFT_ARROW ? count - 1 : 0) :
                (index + (key == Key::KEY_LEFT_ARROW ? count - 1 : 1)) % count);
        }
        else if (key == Key::KEY_ENTER)
        {
            startRun();
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
    return true;
}

void CharacterSelectScene::select(std::size_t index)
{
    if (starting_ || index >= choices_.size())
    {
        return;
    }

    const auto& selected = choices_[index];
    selected_ = selected.id;
    for (auto& choice : choices_)
    {
        const auto checked = choice.id == selected_;
        choice.frame->setVisible(checked);
        choice.badge->setString(checked ? u8"✓ 已选中" : u8"可选择");
    }
    start_->setTitleText(u8"确认开局 · " + selected.name);
    start_->setEnabled(true);
    feedback_->setString(u8"已选 " + selected.name + u8"，确认后进入地图。");
}

void CharacterSelectScene::startRun()
{
    if (starting_ || selected_.empty() || !isRunning())
    {
        return;
    }

    starting_ = true;
    start_->setEnabled(false);
    const auto seed = static_cast<std::uint32_t>(std::random_device{}());
    const auto started = session_->run.startRun(selected_, seed);
    if (started.code == sts::Error::Ok)
    {
        if (auto map = MapScene::createScene(session_))
        {
            Director::getInstance()->replaceScene(map);
            return;
        }
    }

    starting_ = false;
    start_->setEnabled(true);
    feedback_->setString(started.code == sts::Error::Ok ? u8"无法打开地图。" : started.message);
}
