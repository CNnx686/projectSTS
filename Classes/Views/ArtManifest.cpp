#include "ArtManifest.h"

#include <algorithm>
#include <cstring>
#include <unordered_set>

using namespace cocos2d;

namespace ArtManifest {
namespace {

struct Entry {
    Category category;
    const char* id;
    const char* path;
};

constexpr Entry entries[] = {
    {Category::Character, "hayek", "art/ai/characters/hayek.png"},
    {Category::Character, "lainly", "art/ai/characters/lainly.png"},
    {Category::Enemy, "slime", "art/ai/enemies/slime.png"},
    {Category::Enemy, "skeleton_mage", "art/ai/enemies/skeleton_mage.png"},
    {Category::Enemy, "rock_beast", "art/ai/enemies/rock_beast.png"},
    {Category::Enemy, "gatekeeper", "art/ai/enemies/gatekeeper.png"},
    {Category::Icon, "energy", "art/ai/icons/energy.png"},
    {Category::Icon, "draw_pile", "art/ai/icons/draw_pile.png"},
    {Category::Icon, "discard_pile", "art/ai/icons/discard_pile.png"},
    {Category::Icon, "exhaust_pile", "art/ai/icons/exhaust_pile.png"},
    {Category::Icon, "attack", "art/ai/icons/attack.png"},
    {Category::Icon, "defend", "art/ai/icons/defend.png"},
    {Category::Icon, "buff", "art/ai/icons/buff.png"},
    {Category::Icon, "debuff", "art/ai/icons/debuff.png"},
    {Category::Icon, "poison", "art/ai/icons/poison.png"},
    {Category::Icon, "vulnerable", "art/ai/icons/vulnerable.png"},
    {Category::Icon, "stun", "art/ai/icons/stun.png"},
    {Category::Icon, "burrow", "art/ai/icons/burrow.png"},
    {Category::Icon, "strength", "art/ai/icons/strength.png"},
    {Category::Icon, "weak", "art/ai/icons/weak.png"},
    {Category::Icon, "corrosion", "art/ai/icons/corrosion.png"},
    {Category::Icon, "unknown", "art/ai/icons/unknown.png"},
    {Category::CardFrame, "card_frame_attack", "art/ai/icons/card_frame_attack.png"},
    {Category::CardFrame, "card_frame_skill", "art/ai/icons/card_frame_skill.png"},
    {Category::CardFrame, "card_frame_power", "art/ai/icons/card_frame_power.png"},
    {Category::Background, "battle", "art/ai/backgrounds/battle.png"},
    {Category::Background, "ambience", "art/ai/backgrounds/ambience.png"},
};

Texture2D* loadTexture(const std::string& path) {
    auto files = FileUtils::getInstance();
    const auto fullPath = files->fullPathForFilename(path);
    // FileUtils can keep the old path even after the file has disappeared.
    if (fullPath.empty() || !files->isFileExist(fullPath))
        return nullptr;

    auto cache = Director::getInstance()->getTextureCache();
    if (auto texture = cache->getTextureForKey(fullPath))
        return texture;

    // Keep short or unrelated files out of the SDK's other format decoders.
    const auto bytes = files->getDataFromFile(fullPath);
    constexpr unsigned char png[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (bytes.getSize() < 33 || std::memcmp(bytes.getBytes(), png, sizeof(png)) != 0) {
        return nullptr;
    }

    Image image;
    if (!image.initWithImageData(bytes.getBytes(), bytes.getSize()) || !image.getData()) {
        return nullptr;
    }
    return cache->addImage(&image, fullPath);
}

Sprite* loadSprite(const std::string& path) {
    // Only registered paths can enter this set. Retry failed assets on next launch.
    static std::unordered_set<std::string> failed;
    if (path.empty() || failed.count(path))
        return nullptr;

    auto texture = loadTexture(path);
    if (texture && texture->getName() && texture->getPixelsWide() > 0 && texture->getPixelsHigh() > 0) {
        if (auto sprite = Sprite::createWithTexture(texture))
            return sprite;
    }
    failed.insert(path);
    return nullptr;
}

void addPlaceholder(Node& node, Category category) {
    const auto size = node.getContentSize();
    auto frame = DrawNode::create();
    const Vec2 corner(size.width, size.height);
    if (category != Category::CardFrame) {
        frame->drawSolidRect(Vec2::ZERO, corner, Color4F(0.10f, 0.16f, 0.19f, 0.92f));
    }
    frame->drawRect(Vec2::ZERO, corner, Color4F(0.86f, 0.68f, 0.43f, 1.f));
    node.addChild(frame);

    // Leave the middle of a card or background clear for foreground UI.
    if (category == Category::CardFrame || category == Category::Background)
        return;
    const auto fontSize = (std::min)(size.width, size.height) * 0.55f;
    if (auto mark = Label::createWithSystemFont("?", "Arial", fontSize)) {
        mark->setPosition(corner * 0.5f);
        mark->setTextColor(Color4B(249, 215, 158, 255));
        node.addChild(mark);
    }
}

} // namespace

std::string pathFor(Category category, const std::string& id) {
    for (const auto& entry : entries) {
        if (entry.category == category && entry.id == id)
            return entry.path;
    }
    return {};
}

Artwork create(Category category, const std::string& id, const Size& bounds) {
    auto node = Node::create();
    node->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    node->setContentSize(bounds);
    auto sprite = loadSprite(pathFor(category, id));
    if (sprite) {
        const auto size = sprite->getContentSize();
        sprite->setScale((std::min)(bounds.width / size.width, bounds.height / size.height));
        const bool standing = category == Category::Character || category == Category::Enemy;
        sprite->setAnchorPoint(standing ? Vec2::ANCHOR_MIDDLE_BOTTOM : Vec2::ANCHOR_MIDDLE);
        sprite->setPosition(bounds.width * 0.5f, standing ? 0.f : bounds.height * 0.5f);
        node->addChild(sprite);
    } else {
        addPlaceholder(*node, category);
    }
    return {node, sprite};
}

} // namespace ArtManifest
