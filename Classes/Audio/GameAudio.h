#pragma once

#include <string>

namespace GameAudio {
int volumePercent();
void setVolumePercent(int percent);
void playMenuMusic();
void playMenuEffect();
void environment(const std::string& key);
void cue(const std::string& key, float level = .82f);
void pause();
void resume();
void shutdown();
} // namespace GameAudio
