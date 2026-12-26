#pragma once

#include "cocos2d.h"

#include <string>

namespace ArtManifest {

enum class Category { Character, Enemy, Icon, CardFrame, Background };

// Relative to the FileUtils resource root. Unregistered pairs return an empty path.
std::string pathFor(Category category, const std::string& id);

struct Artwork
{
    cocos2d::Node* node;     // Autoreleased, centered, fixed to the requested bounds.
    cocos2d::Sprite* sprite; // Owned by node. Null when node displays a placeholder.
};

// Call on the Cocos thread with positive bounds. Keep labels and bars separate.
Artwork create(Category category, const std::string& id, const cocos2d::Size& bounds);

} // namespace ArtManifest
