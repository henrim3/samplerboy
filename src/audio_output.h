#pragma once
#include "audio_soundmaker.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <string>

SDL_AudioStream * open_audio_output( AudioSoundmaker & sound );
bool load_sound( const std::filesystem::path & path, AudioSoundmaker & sound,
                 SDL_AudioStream * stream, std::string & message );
