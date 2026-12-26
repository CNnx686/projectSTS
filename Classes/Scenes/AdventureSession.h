#pragma once

#include "adventure/RunState.h"
#include "adapters/DefaultContentSource.h"
#include "cocos2d.h"

#include <memory>
#include <stdexcept>
#include <utility>

struct AdventureSession {
    AdventureSession() : AdventureSession(sts::makeBattleGameData()) {}
    explicit AdventureSession(std::shared_ptr<sts::GameData> source)
        : data(std::move(source)), run(data ? *data : throw std::invalid_argument("Missing game content")) {}

    static sts::SaveManager saveSlot()
    {
        return sts::SaveManager(std::filesystem::u8path(cocos2d::FileUtils::getInstance()->getWritablePath())
            / "save_slot1.json");
    }

    sts::SaveStatus restore(const sts::RunSnapshot& snapshot)
    {
        const auto status = run.restore(snapshot);
        if (status == sts::SaveStatus::Ok)
        {
            slotOwner = std::make_pair(snapshot.character, snapshot.mapSeed);
        }
        return status;
    }

    bool clearOwnedSave() const
    {
        if (!slotOwner)
        {
            return true;
        }
        const auto slot = saveSlot();
        const auto saved = slot.load();
        if (saved.status == sts::SaveStatus::Missing)
        {
            return true;
        }
        if (saved.status != sts::SaveStatus::Ok || !saved.snapshot)
        {
            return false;
        }
        if (*slotOwner != std::make_pair(saved.snapshot->character, saved.snapshot->mapSeed))
        {
            return true;
        }
        return slot.clearSlot() == sts::SaveStatus::Ok;
    }

    bool saveCheckpoint()
    {
        pending = run.checkpoint();
        return pending && retrySave();
    }

    bool retrySave()
    {
        if (pending)
        {
            if (saveSlot().save(*pending) != sts::SaveStatus::Ok)
            {
                return false;
            }
            slotOwner = std::make_pair(pending->character, pending->mapSeed);
            pending.reset();
        }
        return true;
    }

    bool savePending() const { return pending.has_value(); }

    std::shared_ptr<sts::GameData> data;
    sts::RunState run;

private:
    std::optional<sts::RunSnapshot> pending;
    std::optional<std::pair<std::string, std::uint32_t>> slotOwner;
};
