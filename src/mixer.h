#pragma once
#include <array>
#include <atomic>
#include <cstddef>

enum class Effect : int { None, Limiter, Compressor };

struct CompressorSettings {
  int threshold_db = -18;
  int ratio_tenths = 40;
  int attack_ms = 10;
  int release_ms = 100;
  int post_gain_db = 0;
};

struct MixerLevels {
  float track_left = 0, track_right = 0, master_left = 0, master_right = 0;
};

struct EffectMeters {
  float input = 0, reduction_db = 0, output = 0;
};

class Mixer {
public:
  Mixer();
  int track_db() const {
    return _track_db.load();
  }
  int master_db() const {
    return _master_db.load();
  }
  void set_track_db( int db );
  void set_master_db( int db );
  Effect effect( size_t slot ) const {
    return _effects.at( slot );
  }
  void set_effect( size_t slot, Effect effect ) {
    _effects.at( slot ) = effect;
  }
  const std::array<Effect, 4> & effects() const {
    return _effects;
  }
  void set_effects( const std::array<Effect, 4> & effects ) {
    _effects = effects;
  }
  int pre_gain_db( size_t slot ) const {
    return _pre_gain_db.at( slot ).load();
  }
  void set_pre_gain_db( size_t slot, int db );
  CompressorSettings compressor_settings( size_t slot ) const;
  void set_compressor_settings( size_t slot,
                                const CompressorSettings & settings );
  EffectMeters take_effect_meters( size_t slot );
  void process( float * stereo, size_t frames );
  MixerLevels take_levels();

private:
  std::atomic<int> _track_db{ 0 }, _master_db{ 0 };
  std::atomic<int> _track_gain{ 1000000 }, _master_gain{ 1000000 };
  std::atomic<int> _track_left{ 0 }, _track_right{ 0 }, _master_left{ 0 },
    _master_right{ 0 };
  std::array<Effect, 4> _effects{};
  std::array<std::atomic<int>, 4> _pre_gain_db{};
  std::array<std::atomic<int>, 4> _pre_gain{ 1000000, 1000000, 1000000,
                                             1000000 };
  std::array<std::atomic<int>, 4> _threshold_db{}, _ratio_tenths{},
    _attack_ms{}, _release_ms{}, _post_gain_db{};
  std::array<std::atomic<int>, 4> _attack_coefficient{}, _release_coefficient{},
    _post_gain{ 1000000, 1000000, 1000000, 1000000 };
  std::array<float, 4> _compressor_envelope{};
  std::array<std::atomic<int>, 4> _effect_input{}, _effect_reduction{},
    _effect_output{};
};
