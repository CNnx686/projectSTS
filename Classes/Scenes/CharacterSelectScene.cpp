#include "CharacterSelectScene.h"

#include "MapScene.h"
#include "MenuUI.h"

#include <random>

using namespace cocos2d;

bool CharacterSelectScene::init()
{
    if (!Scene::init())
    {
        return false;
    }

    session_ = std::make_shared<AdventureSession>();
    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, u8"选择角色", 42.f, center + Vec2(0.f, 244.f));

    const auto roster = session_->data->characters();
    const float count = static_cast<float>(roster.size());
    for (std::size_t index = 0; index < roster.size(); ++index)
    {
        const auto& character = roster[index];
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 356.f;
        auto button = MenuUI::addButton(*this, character.name, center + Vec2(x, 132.f));
        button->addClickEventListener([this, id = character.id, name = character.name](Ref*) {
            selected_ = id;
            start_->setEnabled(true);
            feedback_->setString(u8"已选择：" + name);
        });

        const auto summary = u8"生命 " + std::to_string(character.maxHp) + u8"　初始牌组 "
            + std::to_string(character.deck.size()) + u8" 张";
        MenuUI::addLabel(*this, summary, 18.f, center + Vec2(x, 77.f));

        auto traits = MenuUI::addLabel(*this, character.text, 18.f, center + Vec2(x, -7.f));
        traits->setDimensions(304.f, 102.f);
        traits->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        traits->setOverflow(Label::Overflow::SHRINK);
    }

    feedback_ = MenuUI::addLabel(*this, roster.empty() ? u8"暂无可选角色。" : u8"请选择一个角色。",
        18.f, center + Vec2(0.f, -89.f));
    start_ = MenuUI::addButton(*this, u8"确认开局", center + Vec2(0.f, -153.f));
    start_->setEnabled(false);
    start_->addClickEventListener([this](Ref*) { startRun(); });
    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(0.f, -220.f));
    back->addClickEventListener([](Ref*) { Director::getInstance()->popScene(); });
    return true;
}

void CharacterSelectScene::startRun()
{
    if (selected_.empty())
    {
        return;
    }

    start_->setEnabled(false);
    // Different runs receive different seeds, and the backend owns all sampling.
    const auto seed = static_cast<std::uint32_t>(std::random_device{}());
    const auto started = session_->run.startRun(selected_, seed);
    if (started.code != sts::Error::Ok)
    {
        start_->setEnabled(true);
        feedback_->setString(started.message);
        return;
    }

    if (auto map = MapScene::createScene(session_))
    {
        Director::getInstance()->replaceScene(map);
    }
    else
    {
        start_->setEnabled(true);
        feedback_->setString(u8"无法打开地图。");
    }
}
