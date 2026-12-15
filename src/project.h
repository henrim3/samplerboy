#pragma once
#include "audio_soundmaker.h"
#include "mixer.h"
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct Project {
  std::filesystem::path sample;
  bool sampler = false;
  SoundState sound;
  bool multisampler = false;
  bool chromatic = false;
  bool embedded = true;
  int sample_rate = 48000;
  std::vector<float> audio;
  std::shared_ptr<const std::vector<float>> shared_audio;
  int track_db = 0, master_db = 0;
  int master_pan = 0;
  bool multi = false;
  size_t selected = 0, route = 0, group = 0;
  std::vector<int> track_gains;
  std::vector<int> track_pans;
  std::vector<bool> track_mutes, track_solos;
  bool master_muted = false;
  std::vector<std::array<int, 4>> track_effects;
  std::vector<std::array<bool, 4>> track_effect_enabled;
  std::vector<std::array<int, 4>> track_pre_gain;
  std::vector<std::array<CompressorSettings, 4>> track_compressor;
  std::vector<std::array<EqualizerSettings, 4>> track_equalizer;
  std::vector<std::array<SidechainSettings, 4>> track_sidechain;
  std::vector<std::array<DriveSettings, 4>> track_drive;
  std::vector<std::array<ClipperSettings, 4>> track_clipper;
  std::vector<std::array<MaximizerSettings, 4>> track_maximizer;
  std::vector<std::array<ReverbSettings, 4>> track_reverb;
  std::array<int, 4> master_effects{};
  std::array<bool, 4> master_effect_enabled{ true, true, true, true };
  std::array<int, 4> master_pre_gain{};
  std::array<CompressorSettings, 4> master_compressor{};
  std::array<EqualizerSettings, 4> master_equalizer{};
  std::array<SidechainSettings, 4> master_sidechain{};
  std::array<DriveSettings, 4> master_drive{};
  std::array<ClipperSettings, 4> master_clipper{};
  std::array<MaximizerSettings, 4> master_maximizer{};
  std::array<ReverbSettings, 4> master_reverb{};
  std::vector<Project> soundmakers;
  std::vector<Project> pads;
  std::string name;
  std::string filename;
  struct Preferences {
    int soundmaker_audition = 0, sequencer_audition = 0, preview_audition = 0,
        snap_index = 2;
    bool follow_playhead = false;
    int combo_audition = 0;
  } preferences;

  const std::vector<float> & audio_samples() const {
    return shared_audio ? *shared_audio : audio;
  }
};

bool save_project( const std::filesystem::path & path, const Project & project,
                   std::string & error );
bool read_project( const std::filesystem::path & path, Project & project,
                   std::string & error );
bool valid_project_name( const std::string & name );
std::string new_project_name( const std::filesystem::path & directory );
