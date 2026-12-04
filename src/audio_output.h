#pragma once
#include "audio_soundmaker.h"
#include "project.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <string>

SDL_AudioStream * open_audio_output( AudioSoundmaker & sound );
bool load_sound( const std::filesystem::path & path, AudioSoundmaker & sound,
                 SDL_AudioStream * stream, std::string & message );
bool load_project_sound( const Project & project, AudioSoundmaker & sound,
                         SDL_AudioStream * stream, std::string & message );
bool copy_sound( const AudioSoundmaker & source, AudioSoundmaker & target,
                 SDL_AudioStream * stream, std::string & message );
