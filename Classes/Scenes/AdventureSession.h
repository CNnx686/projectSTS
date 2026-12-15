#pragma once

#include "adventure/RunState.h"
#include "adapters/MockGameData.h"

#include <memory>

struct AdventureSession {
    AdventureSession() : data(sts::makeMock()), run(*data) {}

    std::shared_ptr<sts::GameData> data;
    sts::RunState run;
};
