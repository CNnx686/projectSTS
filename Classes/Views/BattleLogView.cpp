#include "BattleLogView.h"

#include "Scenes/MenuUI.h"

#include <algorithm>

using namespace cocos2d;

namespace {

constexpr float width = 276.f;
constexpr float height = 408.f;
constexpr float margin = 9.f;
constexpr std::size_t maxEvents = 200;

Color4B eventColor(sts::EventKind kind)
{
    using Kind = sts::EventKind;
    switch (kind)
    {
    case Kind::Damage: return Color4B(255, 148, 145, 255);
    case Kind::Block: return Color4B(145, 204, 255, 255);
    case Kind::Heal: return Color4B(139, 232, 181, 255);
    case Kind::ChainCast:
    case Kind::RelicTriggered:
    case Kind::PowerTriggered: return Color4B(247, 211, 143, 255);
    case Kind::StatusApplied:
    case Kind::StatusTick: return Color4B(224, 178, 252, 255);
    default: return Color4B(216, 220, 228, 255);
    }
}

Label* rowLabel(const std::string& text, const Color4B& color, int fontSize)
{
    auto label = Label::createWithSystemFont(text, MenuUI::font, static_cast<float>(fontSize),
        {width - 4.f * margin, 0.f}, TextHAlignment::LEFT, TextVAlignment::TOP);
    label->setTextColor(color);
    label->setAnchorPoint({0.f, 1.f});
    return label;
}

} // namespace

bool BattleLogView::init()
{
    if (!Node::init())
    {
        return false;
    }

    log_ = ui::ScrollView::create();
    log_->setDirection(ui::ScrollView::Direction::VERTICAL);
    log_->setContentSize({width, height});
    log_->setPosition({0.f, -height});
    log_->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    log_->setBackGroundColor(Color3B(10, 23, 28));
    log_->setBackGroundColorOpacity(213);
    addChild(log_);

    toggle_ = MenuUI::addButton(*this, u8"战斗日志 · 收起", {width - 80.f, 41.f});
    toggle_->setContentSize({160.f, 42.f});
    toggle_->setTitleFontSize(17);
    toggle_->addClickEventListener([this](Ref*) {
        const auto open = !log_->isVisible();
        log_->setVisible(open);
        toggle_->setTitleText(open ? u8"战斗日志 · 收起" : u8"战斗日志 · 展开");
        if (open)
        {
            log_->jumpToBottom();
        }
    });
    rebuild();
    return true;
}

void BattleLogView::showEvents(const std::vector<sts::BattleEvent>& events, bool replace)
{
    if (replace)
    {
        unschedule("battle-log-detail");
        events_.clear();
        expanded_.reset();
    }
    else if (events.empty())
    {
        return;
    }

    events_.insert(events_.end(), events.begin(), events.end());
    if (events_.size() > maxEvents)
    {
        events_.erase(events_.begin(), events_.end() - maxEvents);
    }
    rebuild();
}

void BattleLogView::toggleDetail(std::uint64_t sequence)
{
    scheduleOnce([this, sequence](float) {
        expanded_ = expanded_ == sequence ? std::nullopt : std::optional<std::uint64_t>{sequence};
        rebuild(sequence);
    }, 0.f, "battle-log-detail");
}

void BattleLogView::rebuild(std::optional<std::uint64_t> keepVisible)
{
    struct Row {
        Node* node;
        float offset;
    };
    std::vector<Row> rows;
    float offset = margin;
    float keepBottom = height;
    log_->removeAllChildren();

    if (events_.empty())
    {
        auto label = rowLabel(u8"暂无战斗记录。", Color4B::WHITE, 15);
        rows.push_back({label, offset});
        offset += 23.f;
    }

    for (const auto& event : events_)
    {
        const auto expandable = event.kind == sts::EventKind::Damage && !event.detail.empty();
        const auto opened = expandable && expanded_ == event.sequence;
        auto label = rowLabel((expandable ? (opened ? u8"− " : u8"+ ") : "") + event.text,
            eventColor(event.kind), 17);
        const auto rowHeight = std::max(23.f, label->getContentSize().height + 5.f);

        if (expandable)
        {
            auto button = ui::Widget::create();
            button->setAnchorPoint({0.f, 1.f});
            button->setContentSize({width - 2.f * margin, rowHeight});
            button->setTouchEnabled(true);
            label->setPosition({0.f, rowHeight});
            button->addChild(label);
            button->addClickEventListener([this, sequence = event.sequence](Ref*) { toggleDetail(sequence); });
            rows.push_back({button, offset});
        }
        else
        {
            rows.push_back({label, offset});
        }
        offset += rowHeight;

        if (opened)
        {
            auto detail = rowLabel(event.detail, Color4B(229, 222, 205, 255), 14);
            const auto detailHeight = detail->getContentSize().height + 10.f;
            rows.push_back({detail, offset});
            offset += detailHeight;
        }
        if (keepVisible == event.sequence)
        {
            keepBottom = offset + margin;
        }
    }

    const auto innerHeight = std::max(height, offset + margin);
    log_->setInnerContainerSize({width, innerHeight});
    for (const auto& row : rows)
    {
        row.node->setPosition({margin, innerHeight - row.offset});
        log_->addChild(row.node);
    }
    if (keepVisible && innerHeight > height)
    {
        const auto percent = (keepBottom - height) * 100.f / (innerHeight - height);
        log_->jumpToPercentVertical(std::clamp(percent, 0.f, 100.f));
    }
    else
    {
        log_->jumpToBottom();
    }
}
