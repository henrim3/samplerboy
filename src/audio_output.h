#pragma once
#include "audio_soundmaker.h"
#include "mixer.h"
#include "project.h"
#include "sdl2_compat.h"
#include "tracks.h"
#include <filesystem>
#include <string>

struct AudioOutput {
  AudioSoundmaker & sound;
  Mixer & mixer;
};
SDL_AudioDeviceID open_audio_output( AudioOutput & output );
SDL_AudioDeviceID open_audio_output( Tracks & tracks );
bool load_sound( const std::filesystem::path & path, AudioSoundmaker & sound,
                 SDL_AudioDeviceID stream, std::string & message );
bool load_project_sound( const Project & project, AudioSoundmaker & sound,
                         SDL_AudioDeviceID stream, std::string & message );
bool copy_sound( const AudioSoundmaker & source, AudioSoundmaker & target,
                 SDL_AudioDeviceID stream, std::string & message );
