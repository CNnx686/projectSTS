#include "CharacterSelectScene.h"

#include "MapScene.h"
#include "MenuUI.h"

#include <algorithm>
#include <random>
#include <sstream>
#include <vector>

using namespace cocos2d;

namespace {

Label* panelLabel(Node& panel, const std::string& text, float size, Vec2 position, Size bounds) {
    auto label = MenuUI::addLabel(panel, text, size, position);
    label->setDimensions(bounds.width, bounds.height);
    label->setOverflow(Label::Overflow::SHRINK);
    label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    return label;
}

std::string characterStrategy(const sts::Character& character) {
    if (character.chainChance > 0.0 && character.maxChain > 0) {
        std::ostringstream percent;
        percent << character.chainChance * 100.0;
        const auto value = character.chainChance < 1.0 && percent.str() == "100" ? "<100" : percent.str();
        return u8"技能自动判定连锁\n" + value + u8"% 概率再结算，最多追加 " +
               std::to_string(character.maxChain) + u8" 次";
    }
    return character.id == "lainly" ? u8"技能无连锁，按单次效果安排出牌"
                                    : u8"先用技能铺垫，把首次攻击留给高伤害牌";
}

void addExample(Node& panel, const sts::Character& character, const sts::GameData& data,
                const Color4F& accent) {
    const bool warrior = character.id == "hayek";
    const std::vector<sts::CardId> order =
        warrior ? std::vector<sts::CardId>{"battle_spirit", "break_guard", "heavy_slash"}
                : std::vector<sts::CardId>{"light_strike", "spark"};
    std::vector<sts::Card> examples;
    long long energy = character.energy;
    for (const auto& id : order) {
        if (std::find(character.deck.begin(), character.deck.end(), id) == character.deck.end()) {
            continue;
        }
        if (const auto card = data.card(id)) {
            examples.push_back(*card);
            energy -= card->cost;
        }
    }
    const bool sequence = examples.size() == order.size() && energy >= 0;
    if (!sequence) {
        // A partial or unaffordable combo is only a sample, never a hand prediction.
        examples.clear();
        for (const auto& id : character.deck) {
            if (std::any_of(examples.begin(), examples.end(),
                            [&id](const sts::Card& card) { return card.id == id; })) {
                continue;
            }
            if (const auto card = data.card(id)) {
                examples.push_back(*card);
                if (examples.size() == 3)
                    break;
            }
        }
    }

    const auto caption = !sequence ? u8"起始牌组示例 · 按实际手牌出牌"
                                   : (warrior ? u8"首回合若抽到这三张，建议从左到右出牌"
                                              : u8"首回合若抽到这两张，建议从左到右出牌");
    panelLabel(panel, examples.empty() ? u8"暂无可用的起始牌资料" : caption, 18.f, {242.f, 113.f},
               {450.f, 28.f})
        ->setTextColor(Color4B(accent));
    for (std::size_t index = 0; index < examples.size(); ++index) {
        const float x =
            242.f + (static_cast<float>(index) - (static_cast<float>(examples.size()) - 1.f) / 2.f) * 155.f;
        const auto& card = examples[index];
        panelLabel(panel, card.name, 21.f, {x, 70.f}, {128.f, 36.f});
        panelLabel(panel, std::to_string(card.cost) + u8" 费", 17.f, {x, 33.f}, {128.f, 26.f});
        if (sequence && index > 0) {
            MenuUI::addLabel(panel, u8"→", 22.f, {x - 77.5f, 68.f})->setTextColor(Color4B(accent));
        }
    }
}

} // namespace

bool CharacterSelectScene::init() {
    if (!Scene::init()) {
        return false;
    }

    try {
        data_ = sts::makeBattleGameData();
        if (!data_)
            throw std::runtime_error("Missing character catalog");
    } catch (const std::exception& error) {
        MenuUI::showContentError(*this, u8"无法加载游戏内容", error.what());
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

    const auto roster = data_->characters();
    const float count = static_cast<float>(roster.size());
    for (std::size_t index = 0; index < roster.size(); ++index) {
        const auto& character = roster[index];
        const auto accent =
            index % 2 == 0 ? Color4F(0.98f, 0.77f, 0.50f, 1.f) : Color4F(0.54f, 0.86f, 0.81f, 1.f);
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 518.f;
        auto button = MenuUI::addButton(*this, "", center + Vec2(x, 15.f));
        button->setContentSize({484.f, 372.f});
        button->addClickEventListener([this, index](Ref*) { select(index); });

        panelLabel(*button, character.name, 28.f, {242.f, 301.f}, {450.f, 39.f})
            ->setTextColor(Color4B(accent));
        panelLabel(*button, characterStrategy(character), 19.f, {242.f, 248.f}, {450.f, 58.f});
        panelLabel(*button,
                   u8"生命 " + std::to_string(character.maxHp) + u8"　起始牌组 " +
                       std::to_string(character.deck.size()) + u8" 张",
                   19.f, {242.f, 200.f}, {450.f, 29.f});

        std::string relics = u8"初始遗物";
        if (character.relics.empty()) {
            relics += u8" · 无";
        }
        for (const auto& id : character.relics) {
            relics += u8" · " + data_->relicName(id).value_or(id);
        }
        panelLabel(*button, relics, 18.f, {242.f, 163.f}, {450.f, 28.f});
        addExample(*button, character, *data_, accent);

        auto frame = DrawNode::create();
        frame->drawRect({3.f, 3.f}, {481.f, 369.f}, Color4F(1.f, 0.95f, 0.81f, 1.f));
        frame->drawRect({5.f, 5.f}, {479.f, 367.f}, Color4F(1.f, 0.95f, 0.81f, 1.f));
        frame->setVisible(false);
        button->addChild(frame);
        auto badge = MenuUI::addLabel(*button, u8"可选择", 16.f, {410.f, 338.f});
        choices_.push_back({character.id, character.name, frame, badge});
    }

    feedback_ = panelLabel(*this, roster.empty() ? u8"暂无可选角色。" : u8"请先选一位角色。", 18.f,
                           center + Vec2(0.f, -213.f), {980.f, 38.f});
    start_ = MenuUI::addButton(*this, u8"确认开局", center + Vec2(0.f, -275.f));
    start_->setEnabled(false);
    start_->addClickEventListener([this](Ref*) { startRun(); });

    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(-408.f, -275.f));
    back->setContentSize({220.f, 52.f});
    back->addClickEventListener([this](Ref*) {
        if (!starting_ && Director::getInstance()->getRunningScene() == this) {
            starting_ = true;
            Director::getInstance()->popScene();
        }
    });

    auto keys = EventListenerKeyboard::create();
    keys->onKeyPressed = [this](EventKeyboard::KeyCode key, Event*) {
        using Key = EventKeyboard::KeyCode;
        if (choices_.empty() || starting_) {
            return;
        }
        if (key == Key::KEY_LEFT_ARROW || key == Key::KEY_RIGHT_ARROW) {
            const auto current = std::find_if(choices_.begin(), choices_.end(), [this](const Choice& choice) {
                return choice.id == selected_;
            });
            const auto index = static_cast<std::size_t>(current - choices_.begin());
            const auto count = choices_.size();
            select(index == count ? (key == Key::KEY_LEFT_ARROW ? count - 1 : 0)
                                  : (index + (key == Key::KEY_LEFT_ARROW ? count - 1 : 1)) % count);
        } else if (key == Key::KEY_ENTER) {
            startRun();
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
    return true;
}

void CharacterSelectScene::select(std::size_t index) {
    if (starting_ || index >= choices_.size()) {
        return;
    }

    const auto& selected = choices_[index];
    selected_ = selected.id;
    for (auto& choice : choices_) {
        const auto checked = choice.id == selected_;
        choice.frame->setVisible(checked);
        choice.badge->setString(checked ? u8"✓ 已选中" : u8"可选择");
    }
    start_->setTitleText(u8"确认开局 · " + selected.name);
    start_->setEnabled(true);
    feedback_->setString(u8"已选 " + selected.name + u8"，确认后进入地图。");
}

void CharacterSelectScene::startRun() {
    if (starting_ || selected_.empty() || !isRunning() ||
        Director::getInstance()->getRunningScene() != this) {
        return;
    }

    starting_ = true;
    start_->setEnabled(false);
    const auto fail = [this](const std::string& message) {
        starting_ = false;
        start_->setEnabled(true);
        feedback_->setString(message);
    };

    MapScene* map = nullptr;
    try {
        // Use the exact catalog shown above, with no pending save or previous slot owner.
        auto candidate = std::make_shared<AdventureSession>(data_);
        const auto started =
            candidate->run.startRun(selected_, static_cast<std::uint32_t>(std::random_device{}()));
        if (started.code != sts::Error::Ok) {
            fail(started.message.empty() ? u8"开局失败，请重试。" : started.message);
            return;
        }
        map = MapScene::createScene(candidate);
        if (!map) {
            fail(u8"无法打开地图，原存档未更改。请重试。");
            return;
        }

        // Clear only once the destination exists, before the first possible defeat.
        if (AdventureSession::saveSlot().clearSlot() != sts::SaveStatus::Ok) {
            fail(u8"无法清理上一局存档，请检查文件占用或权限后重试。");
            return;
        }
    } catch (...) {
        fail(u8"开局失败，请检查游戏资源后重试。");
        return;
    }
    Director::getInstance()->replaceScene(map);
}
