#include "BattleLogView.h"

#include "Scenes/MenuUI.h"

#include <algorithm>
#include <map>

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

bool canExpand(const sts::BattleEvent& event)
{
    return event.kind == sts::EventKind::Damage && !event.detail.empty();
}

std::string titleFor(const sts::BattleEvent& event, bool opened)
{
    if (!canExpand(event)) return event.text;
    return (opened ? u8"− " : u8"+ ") + event.text;
}

} // namespace

// Only count newly appended rows. Retained rows already own their nodes,
// and toggling a detail outside an append uses the ordinary label path.
struct BattleLogView::RowTitles {
    struct Entry {
        unsigned count = 0;
        Texture2D* texture = nullptr;
    };
    std::map<std::pair<sts::EventKind, std::string>, Entry> entries;

    Node* create(sts::EventKind kind, const std::string& text)
    {
        const auto color = eventColor(kind);
        const auto found = entries.find({kind, text});
        if (text.empty() || found == entries.end() || found->second.count < 2)
            return rowLabel(text, color, 17);

        // Each button keeps its own event callback. Only pixels are shared.
        auto& texture = found->second.texture;
        if (!texture)
        {
            FontDefinition font;
            font._fontName = MenuUI::font;
            font._fontSize = 17;
            font._dimensions = Size(width - 4.f * margin, 0.f);
            font._alignment = TextHAlignment::LEFT;
            font._vertAlignment = TextVAlignment::TOP;
            font._fontFillColor = Color3B(color);
            font._fontAlpha = color.a;
            auto pixels = new Texture2D();
            pixels->autorelease();
            if (!pixels->initWithString(text.c_str(), font)) return rowLabel(text, color, 17);
            texture = pixels;
        }
        auto sprite = Sprite::createWithTexture(texture);
        sprite->setAnchorPoint({0.f, 1.f});
        sprite->setName(text);
        return sprite;
    }
};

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
    if (!replace && events.empty()) return;

    if (replace || events_.empty() || events.size() >= maxEvents)
    {
        // Also remove the placeholder when the first batch arrives.
        unschedule("battle-log-detail");
        expanded_.reset();
        log_->removeAllChildren();
        rows_.clear();
        events_.clear();
    }
    const auto count = std::min(events.size(), maxEvents);
    if (events_.size() + count > maxEvents)
    {
        const auto drop = events_.size() + count - maxEvents;
        for (std::size_t i = 0; i < drop; ++i)
        {
            rows_[i].node->removeFromParent();
            if (rows_[i].detail) rows_[i].detail->removeFromParent();
            if (expanded_ == events_[i].sequence) expanded_.reset();
        }
        rows_.erase(rows_.begin(), rows_.begin() + drop);
        events_.erase(events_.begin(), events_.begin() + drop);
    }
    events_.insert(events_.end(), events.end() - count, events.end());
    rebuild();
}

void BattleLogView::toggleDetail(std::uint64_t sequence)
{
    scheduleOnce([this, sequence](float) {
        // A large incoming batch may have evicted the clicked row before this tick.
        if (std::none_of(events_.begin(), events_.end(),
            [sequence](const auto& event) { return event.sequence == sequence; })) return;
        expanded_ = expanded_ == sequence ? std::nullopt : std::optional<std::uint64_t>{sequence};
        rebuild(sequence);
    }, 0.f, "battle-log-detail");
}

BattleLogView::Row BattleLogView::createRow(const sts::BattleEvent& event, bool opened, RowTitles& titles)
{
    auto label = titles.create(event.kind, titleFor(event, opened));
    Row row;
    row.node = label;
    row.height = std::max(23.f, label->getContentSize().height + 5.f);
    if (canExpand(event))
    {
        auto button = ui::Widget::create();
        button->setAnchorPoint({0.f, 1.f});
        button->setContentSize({width - 2.f * margin, row.height});
        button->setTouchEnabled(true);
        label->setPosition({0.f, row.height});
        button->addChild(label);
        button->addClickEventListener([this, sequence = event.sequence](Ref*) { toggleDetail(sequence); });
        row.node = button;
    }
    log_->addChild(row.node);
    if (opened)
    {
        row.detail = rowLabel(event.detail, Color4B(229, 222, 205, 255), 14);
        row.detailHeight = row.detail->getContentSize().height + 10.f;
        log_->addChild(row.detail);
    }
    return row;
}

void BattleLogView::rebuild(std::optional<std::uint64_t> keepVisible)
{
    if (events_.empty())
    {
        auto label = rowLabel(u8"暂无战斗记录。", Color4B::WHITE, 15);
        log_->setInnerContainerSize({width, height});
        label->setPosition({margin, height - margin});
        log_->addChild(label);
        log_->jumpToBottom();
        return;
    }

    RowTitles titles;
    for (std::size_t i = rows_.size(); i < events_.size(); ++i)
    {
        const auto& event = events_[i];
        ++titles.entries[{event.kind, titleFor(event, expanded_ == event.sequence)}].count;
    }
    float offset = margin;
    float keepBottom = height;
    for (std::size_t i = 0; i < events_.size(); ++i)
    {
        const auto& event = events_[i];
        const bool opened = expanded_ == event.sequence;
        if (i == rows_.size())
            rows_.push_back(createRow(event, opened, titles));
        else if (opened != (rows_[i].detail != nullptr))
        {
            rows_[i].node->removeFromParent();
            if (rows_[i].detail) rows_[i].detail->removeFromParent();
            rows_[i] = createRow(event, opened, titles);
        }
        offset += rows_[i].height + rows_[i].detailHeight;
        if (keepVisible == event.sequence) keepBottom = offset + margin;
    }

    const auto innerHeight = std::max(height, offset + margin);
    log_->setInnerContainerSize({width, innerHeight});
    offset = margin;
    for (const auto& row : rows_)
    {
        row.node->setPosition({margin, innerHeight - offset});
        offset += row.height;
        if (row.detail)
        {
            row.detail->setPosition({margin, innerHeight - offset});
            offset += row.detailHeight;
        }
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
