#include "CharacterSelectScene.h"

#include "MapScene.h"
#include "MenuUI.h"

#include <algorithm>
#include <exception>
#include <random>
#include <vector>

using namespace cocos2d;

namespace {

std::string characterStrategy(const sts::Character& character)
{
    if (character.chainChance > 0.0 && character.maxChain > 0)
    {
        const int percent = static_cast<int>(character.chainChance * 100.0 + 0.5);
        return u8"技能连锁 " + std::to_string(percent) + u8"% · 最多追加 "
            + std::to_string(character.maxChain) + u8" 次";
    }
    return character.text;
}

void addExample(Node& panel, const sts::Character& character, const sts::GameData& data,
    const Color4F& accent)
{
    std::vector<sts::CardId> examples;
    for (const auto& id : character.deck)
    {
        if (std::find(examples.begin(), examples.end(), id) == examples.end())
        {
            examples.push_back(id);
            if (examples.size() == 3)
            {
                break;
            }
        }
    }
    const auto count = examples.size();
    if (count == 0)
    {
        return;
    }

    MenuUI::addLabel(panel, u8"起始牌组示例（不同卡牌）", 17.f, {242.f, 106.f});
    auto route = DrawNode::create();
    route->drawSegment({87.f, 78.f}, {397.f, 78.f}, 1.5f, accent);
    panel.addChild(route);

    for (std::size_t index = 0; index < count; ++index)
    {
        const float x = 242.f + (static_cast<float>(index) -
            (static_cast<float>(count) - 1.f) / 2.f) * 155.f;
        route->drawSolidCircle({x, 78.f}, 5.f, 0.f, 18, accent);

        const auto card = data.card(examples[index]);
        const auto titleText = card
            ? card->name + u8" · " + std::to_string(card->cost) + u8" 费"
            : std::string(u8"卡牌资料不可用");
        auto title = MenuUI::addLabel(panel, titleText, 16.f, {x, 56.f});
        title->setDimensions(148.f, 23.f);
        title->setOverflow(Label::Overflow::SHRINK);
        title->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);

        auto description = MenuUI::addLabel(panel, card ? card->text : std::string{},
            13.f, {x, 31.f});
        description->setDimensions(148.f, 31.f);
        description->setOverflow(Label::Overflow::SHRINK);
        description->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    }
}

} // namespace

bool CharacterSelectScene::init()
{
    if (!Scene::init())
    {
        return false;
    }

    try
    {
        session_ = std::make_shared<AdventureSession>();
    }
    catch (const std::exception& error)
    {
        MenuUI::addBackground(*this);
        const auto center = MenuUI::center();
        MenuUI::addLabel(*this, u8"无法加载游戏内容", 34.f, center + Vec2(0.f, 90.f));
        auto details = MenuUI::addLabel(*this, error.what(), 15.f, center + Vec2(0.f, 20.f));
        details->setDimensions(980.f, 90.f);
        details->setOverflow(Label::Overflow::SHRINK);
        details->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(0.f, -100.f));
        back->addClickEventListener([](Ref*) { Director::getInstance()->popScene(); });
        return true;
    }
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
        const auto accent = index % 2 == 0 ? Color4F(0.98f, 0.77f, 0.50f, 1.f) :
            Color4F(0.54f, 0.86f, 0.81f, 1.f);
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 518.f;
        auto button = MenuUI::addButton(*this, "", center + Vec2(x, 15.f));
        button->setContentSize({484.f, 372.f});
        button->addClickEventListener([this, index](Ref*) { select(index); });

        auto heading = MenuUI::addLabel(*button, character.name, 28.f, {242.f, 301.f});
        heading->setTextColor(Color4B(accent));
        auto strategy = MenuUI::addLabel(*button, characterStrategy(character), 22.f, {242.f, 253.f});
        strategy->setDimensions(450.f, 31.f);
        strategy->setOverflow(Label::Overflow::SHRINK);
        strategy->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        MenuUI::addLabel(*button, u8"生命 " + std::to_string(character.maxHp) + u8"　起始牌组 "
            + std::to_string(character.deck.size()) + u8" 张", 19.f, {242.f, 209.f});

        std::string relics = u8"初始遗物";
        if (character.relics.empty())
        {
            relics += u8" · 无";
        }
        for (const auto& id : character.relics)
        {
            relics += u8" · " + session_->data->relicName(id).value_or(id);
        }
        auto relicLabel = MenuUI::addLabel(*button, relics, 18.f, {242.f, 166.f});
        relicLabel->setDimensions(450.f, 28.f);
        relicLabel->setOverflow(Label::Overflow::SHRINK);
        addExample(*button, character, *session_->data, accent);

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
    try
    {
        const auto seed = static_cast<std::uint32_t>(std::random_device{}());
        const auto started = session_->run.startRun(selected_, seed);
        if (started.code != sts::Error::Ok)
        {
            starting_ = false;
            start_->setEnabled(true);
            feedback_->setString(started.message);
            return;
        }

        // Build the destination before deleting the previous continue slot.
        // If scene creation fails, the old save remains available to recover.
        auto map = MapScene::createScene(session_);
        if (!map)
        {
            starting_ = false;
            start_->setEnabled(true);
            feedback_->setString(u8"无法打开地图，上一局存档仍保留。");
            return;
        }

        // A new run replaces the single continue slot. Clear the previous run
        // only after the destination scene is ready, so an early defeat cannot
        // resurrect its save.
        const auto cleared = AdventureSession::saveSlot().clearSlot();
        if (cleared != sts::SaveStatus::Ok)
        {
            starting_ = false;
            start_->setEnabled(true);
            feedback_->setString(u8"无法清理上一局存档，请检查存档文件后重试。");
            return;
        }
        Director::getInstance()->replaceScene(map);
    }
    catch (const std::exception& error)
    {
        starting_ = false;
        start_->setEnabled(true);
        feedback_->setString(std::string(u8"开局失败：") + error.what());
    }
    catch (...)
    {
        starting_ = false;
        start_->setEnabled(true);
        feedback_->setString(u8"开局失败，请重试或检查游戏资源。");
    }
}
