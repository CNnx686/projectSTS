#pragma once

#include "cocos2d.h"

#include <functional>
#include <string>
#include <vector>

class ResultScene : public cocos2d::Scene {
public:
    struct Summary {
        bool won;
        std::string character;
        int node;
        std::size_t wins;
        std::size_t deckSize;
        std::vector<std::string> relics;
        std::string characterId;
    };
    using ReturnToMenu = std::function<std::string()>;
    static ResultScene* createScene(const Summary& summary, ReturnToMenu onReturn);

private:
    bool init(const Summary& summary, ReturnToMenu onReturn);
};
