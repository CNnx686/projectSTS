#pragma once

#include "adventure/RunState.h"
#include "adapters/MockGameData.h"
#include "cocos2d.h"

#include <memory>

struct AdventureSession {
    AdventureSession() : data(sts::makeMock()), run(*data) {}

    static sts::SaveManager saveSlot()
    {
        return sts::SaveManager(std::filesystem::u8path(cocos2d::FileUtils::getInstance()->getWritablePath())
            / "save_slot1.json");
    }

    bool saveCheckpoint()
    {
        pending = run.checkpoint();
        return pending && retrySave();
    }

    bool retrySave()
    {
        if (pending && saveSlot().save(*pending) != sts::SaveStatus::Ok)
        {
            return false;
        }
        pending.reset();
        return true;
    }

    bool savePending() const { return pending.has_value(); }

    std::shared_ptr<sts::GameData> data;
    sts::RunState run;

private:
    std::optional<sts::RunSnapshot> pending;
};
