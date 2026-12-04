#pragma once
#include "audio_soundmaker.h"
#include <filesystem>
#include <string>

struct Project {
  std::filesystem::path sample;
  bool sampler = false;
  SoundState sound;
  bool embedded = true;
  int sample_rate = 48000;
  std::vector<float> audio;
  int track_db = 0, master_db = 0;
};

bool save_project( const std::filesystem::path & path, const Project & project,
                   std::string & error );
bool read_project( const std::filesystem::path & path, Project & project,
                   std::string & error );
bool valid_project_name( const std::string & name );
std::string new_project_name( const std::filesystem::path & directory );
