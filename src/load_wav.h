#pragma once
#include "sdl2_compat.h"
#include <filesystem>
#include <string>
#include <vector>

bool load_wav( const std::filesystem::path & path, std::vector<float> & samples,
               SDL_AudioSpec & format, std::string & error );
bool load_audio_file( const std::filesystem::path & path,
                      std::vector<float> & samples, SDL_AudioSpec & format,
                      std::string & error );
