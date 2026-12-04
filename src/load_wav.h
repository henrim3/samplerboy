#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <string>
#include <vector>

bool load_wav( const std::filesystem::path & path, std::vector<float> & samples,
               SDL_AudioSpec & format, std::string & error );
