#pragma once

#include "GameData.h"
#include <memory>

namespace sts {

struct MockCase {
    int energy = 1, block = 0, persistentBlock = 0;
    Intent intent{IntentKind::Attack, 3, 2, 0, 0, {}};
    bool playerTurn = true;
    bool deadTarget = false;
    bool presentationHand = false;
};

class MockGameData : public GameData {
public:
    // Apply to the current active battle and subsequent starts. Toggling
    // presentationHand rebuilds the piles; changing only shields etc. does not.
    virtual void setCase(const MockCase&) = 0;
    // Fail the next valid new start with BadResult before consuming its seed/ID.
    virtual void failNextBegin() = 0;
    virtual Result simulateWin() = 0;
};

std::unique_ptr<MockGameData> makeMock(bool excludeStrikeForLainly = true);

} // namespace sts
