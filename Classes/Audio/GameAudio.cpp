#include "GameAudio.h"

#include "audio/include/AudioEngine.h"

#include <algorithm>
#include <unordered_set>

namespace {

using cocos2d::experimental::AudioEngine;

int masterVolume = 100;
int musicId = AudioEngine::INVALID_AUDIO_ID;
std::unordered_set<int> effectIds;

float gain() {
    return static_cast<float>(masterVolume) / 100.0f;
}

} // namespace

int GameAudio::volumePercent() {
    return masterVolume;
}

void GameAudio::setVolumePercent(int percent) {
    masterVolume = std::clamp(percent, 0, 100);
    if (musicId != AudioEngine::INVALID_AUDIO_ID) {
        AudioEngine::setVolume(musicId, gain());
    }

    for (const int id : effectIds) {
        AudioEngine::setVolume(id, gain());
    }
}

void GameAudio::playMenuMusic() {
    if (musicId == AudioEngine::INVALID_AUDIO_ID) {
        musicId = AudioEngine::play2d("audio/menu-loop.mp3", true, gain());
    }
}

void GameAudio::playMenuEffect() {
    const int id = AudioEngine::play2d("audio/menu-select.mp3", false, gain());
    if (id == AudioEngine::INVALID_AUDIO_ID) {
        return;
    }

    effectIds.insert(id);
    AudioEngine::setFinishCallback(id,
                                   [](int finishedId, const std::string&) { effectIds.erase(finishedId); });
}

void GameAudio::pause() {
    AudioEngine::pauseAll();
}

void GameAudio::resume() {
    AudioEngine::resumeAll();
}

void GameAudio::shutdown() {
    AudioEngine::stopAll();
    AudioEngine::end();
    musicId = AudioEngine::INVALID_AUDIO_ID;
    effectIds.clear();
}
