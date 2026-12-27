#include "GameAudio.h"

#include "audio/include/AudioEngine.h"
#include "base/CCDirector.h"
#include "base/CCScheduler.h"
#include "platform/CCFileUtils.h"

#include <algorithm>

#include <map>

namespace {
using cocos2d::experimental::AudioEngine;

struct Voice {
    std::string key;
    float level;
    float target;
    bool loop;
};

int masterVolume = 100;
std::map<int, Voice> voices;
bool scheduled = false;
bool stopped = false;

float master() {
    return masterVolume * .01f;
}

void mix(float dt) {
    // The mixer lives across scene replacement. Never stop an outgoing scene's
    // one-shots just because its nodes have been freed.
    for (auto it = voices.begin(); it != voices.end();) {
        auto& voice = it->second;
        if (voice.level != voice.target) {
            const float step = dt * (voice.loop ? .54f : 4.f);
            voice.level += std::clamp(voice.target - voice.level, -step, step);
            AudioEngine::setVolume(it->first, master() * voice.level);
        }
        if (voice.level == 0 && voice.target == 0) {
            const int id = it->first;
            it = voices.erase(it);
            AudioEngine::stop(id);
        } else {
            ++it;
        }
    }
}

void start(const std::string& key, bool loop, float level) {
    if (stopped || key.empty() || key.find_first_not_of("abcdefghijklmnopqrstuvwxyz_") != std::string::npos)
        return;
    const auto path = key == "score" ? std::string("audio/menu-loop.mp3") : "audio/cues/" + key + ".mp3";
    if (!cocos2d::FileUtils::getInstance()->isFileExist(path))
        return;
    const float initial = loop ? 0.f : level;
    const int id = AudioEngine::play2d(path, loop, master() * initial);
    if (id == AudioEngine::INVALID_AUDIO_ID)
        return;
    if (!scheduled) {
        cocos2d::Director::getInstance()->getScheduler()->schedule(mix, &voices, 0.f, false,
                                                                   "projectsts-audio");
        scheduled = true;
    }
    voices[id] = {key, initial, level, loop};
    AudioEngine::setFinishCallback(id, [](int ended, const std::string&) { voices.erase(ended); });
}
} // namespace

int GameAudio::volumePercent() {
    return masterVolume;
}

void GameAudio::setVolumePercent(int percent) {
    masterVolume = std::clamp(percent, 0, 100);
    for (const auto& v : voices)
        AudioEngine::setVolume(v.first, master() * v.second.level);
}

void GameAudio::environment(const std::string& key) {
    bool found = false;
    bool score = false;
    for (auto& item : voices) {
        auto& voice = item.second;
        if (!voice.loop)
            continue;
        if (voice.key == key) {
            voice.target = .67f;
            found = true;
        } else if (voice.key == "score" && key == "menu") {
            voice.target = .33f;
            score = true;
        } else {
            voice.target = 0;
        }
    }
    if (!found && !key.empty())
        start(key, true, .67f);
    if (!score && key == "menu")
        start("score", true, .33f);
}

void GameAudio::cue(const std::string& key, float level) {
    if (masterVolume == 0 || level <= 0.f)
        return;
    int count = 0;
    Voice* oldest = nullptr;
    for (auto& item : voices) {
        auto& v = item.second;
        if (v.loop || v.target == 0)
            continue;
        ++count;
        if (!oldest)
            oldest = &v;
        if ((v.key == key && (key == "ui_press" || key == "ui_deny")) ||
            ((key == "run_victory" || key == "defeat") && (v.key == "run_victory" || v.key == "defeat")))
            v.target = 0;
    }
    if (count >= 8 && oldest)
        oldest->target = 0;
    start(key, false, std::min(level, 1.f));
}

void GameAudio::playMenuMusic() {
    environment("menu");
}

void GameAudio::playMenuEffect() {
    cue("ui_press", .72f);
}

void GameAudio::pause() {
    AudioEngine::pauseAll();
}

void GameAudio::resume() {
    AudioEngine::resumeAll();
}

void GameAudio::shutdown() {
    if (stopped)
        return;
    stopped = true;
    if (scheduled)
        cocos2d::Director::getInstance()->getScheduler()->unschedule("projectsts-audio", &voices);
    voices.clear();
    AudioEngine::stopAll();
    AudioEngine::end();
}
