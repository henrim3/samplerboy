#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

enum class Effect : int {
  None,
  Limiter,
  Compressor,
  Equalizer,
  Sidechain,
  Drive,
  Clipper,
  Maximizer,
  Reverb
};

inline constexpr size_t effect_count =
  static_cast<size_t>( Effect::Reverb ) + 1;

struct CompressorSettings {
  int threshold_db = -18;
  int ratio_tenths = 40;
  int attack_ms = 10;
  int release_ms = 100;
  int post_gain_db = 0;
};

enum class EqBandType : int { Peak, Cut, Pass };

struct EqualizerSettings {
  int low_db = 0, mid_db = 0, high_db = 0;
  int low_hz = 120, mid_hz = 1000, high_hz = 8000;
  EqBandType low_type = EqBandType::Pass, mid_type = EqBandType::Pass,
             high_type = EqBandType::Pass;
};

struct SidechainSettings {
  size_t source_track = 0;
  int threshold_db = -18;
  int ratio_tenths = 40;
  int attack_ms = 10;
  int release_ms = 100;
};

struct DriveSettings {
  int drive = 50;
  int mix = 100;
  int post_gain_db = 0;
};

struct ClipperSettings {
  int ceiling_db = -1;
  int post_gain_db = 0;
};

struct MaximizerSettings {
  int threshold_db = -20;
  int ceiling_db = -5;
  int release_ms = 316;
  bool soft_knee = false;
  int makeup_gain_db = 0;
};

struct ReverbSettings {
  int mix = 25;
  int decay = 60;
  int size = 50;
  int tone = 50;
};

struct MixerLevels {
  float track_left = 0, track_right = 0, master_left = 0, master_right = 0;
};

using AudioSpectrum = std::array<float, 32>;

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
  int pan() const {
    return _pan.load();
  }
  void set_pan( int pan );
  void set_track_db( int db );
  void set_master_db( int db );
  bool muted() const {
    return _muted.load();
  }
  void set_muted( bool muted ) {
    _muted.store( muted );
  }
  bool solo() const {
    return _solo.load();
  }
  void set_solo( bool solo ) {
    _solo.store( solo );
  }
  Effect effect( size_t slot ) const {
    return _effects.at( slot );
  }
  void set_effect( size_t slot, Effect effect ) {
    _effects.at( slot ) = effect;
    _effect_enabled.at( slot ).store( true );
  }
  const std::array<Effect, 4> & effects() const {
    return _effects;
  }
  void set_effects( const std::array<Effect, 4> & effects ) {
    _effects = effects;
    for ( auto & enabled : _effect_enabled )
      enabled.store( true );
  }
  bool effect_enabled( size_t slot ) const {
    return _effect_enabled.at( slot ).load();
  }
  void set_effect_enabled( size_t slot, bool enabled ) {
    _effect_enabled.at( slot ).store( enabled );
  }
  void swap_effects( size_t first, size_t second );
  int pre_gain_db( size_t slot ) const {
    return _pre_gain_db.at( slot ).load();
  }
  void set_pre_gain_db( size_t slot, int db );
  CompressorSettings compressor_settings( size_t slot ) const;
  void set_compressor_settings( size_t slot,
                                const CompressorSettings & settings );
  EqualizerSettings equalizer_settings( size_t slot ) const;
  void set_equalizer_settings( size_t slot,
                               const EqualizerSettings & settings );
  SidechainSettings sidechain_settings( size_t slot ) const;
  void set_sidechain_settings( size_t slot,
                               const SidechainSettings & settings );
  DriveSettings drive_settings( size_t slot ) const;
  void set_drive_settings( size_t slot, const DriveSettings & settings );
  ClipperSettings clipper_settings( size_t slot ) const;
  void set_clipper_settings( size_t slot, const ClipperSettings & settings );
  MaximizerSettings maximizer_settings( size_t slot ) const;
  void set_maximizer_settings( size_t slot,
                               const MaximizerSettings & settings );
  ReverbSettings reverb_settings( size_t slot ) const;
  void set_reverb_settings( size_t slot, const ReverbSettings & settings );
  EffectMeters take_effect_meters( size_t slot );
  void process( float * stereo, size_t frames,
                const float * const * sidechains = nullptr,
                bool audible = true );
  MixerLevels take_levels();
  void set_spectrum_slot( size_t slot ) {
    _spectrum_slot.store( static_cast<int>( slot ), std::memory_order_relaxed );
  }
  AudioSpectrum spectrum() const;

private:
  struct ReverbState {
    std::array<std::array<std::array<std::array<float, 1024>, 4>, 2>, 4>
      buffer{};
    std::array<std::array<std::array<size_t, 4>, 2>, 4> index{};
    std::array<std::array<std::array<float, 4>, 2>, 4> damping{};
  };
  std::atomic<int> _track_db{ 0 }, _master_db{ 0 }, _pan{ 0 };
  std::atomic<bool> _muted{ false }, _solo{ false };
  std::atomic<int> _track_gain{ 1000000 }, _master_gain{ 1000000 };
  std::atomic<int> _track_left{ 0 }, _track_right{ 0 }, _master_left{ 0 },
    _master_right{ 0 };
  std::array<Effect, 4> _effects{};
  std::array<std::atomic<bool>, 4> _effect_enabled{ true, true, true, true };
  std::array<std::atomic<int>, 4> _pre_gain_db{};
  std::array<std::atomic<int>, 4> _pre_gain{ 1000000, 1000000, 1000000,
                                             1000000 };
  std::array<std::atomic<int>, 4> _threshold_db{}, _ratio_tenths{},
    _attack_ms{}, _release_ms{}, _post_gain_db{};
  std::array<std::atomic<int>, 4> _attack_coefficient{}, _release_coefficient{},
    _post_gain{ 1000000, 1000000, 1000000, 1000000 };
  std::array<float, 4> _compressor_envelope{};
  std::array<std::atomic<int>, 4> _maximizer_threshold_db{ -20, -20, -20, -20 },
    _maximizer_ceiling_db{ -5, -5, -5, -5 },
    _maximizer_ceiling{ 562341, 562341, 562341, 562341 },
    _maximizer_release_ms{ 316, 316, 316, 316 },
    _maximizer_release_coefficient{ 935700, 935700, 935700, 935700 },
    _maximizer_soft_knee{}, _maximizer_makeup_gain_db{},
    _maximizer_makeup_gain{ 1000000, 1000000, 1000000, 1000000 };
  std::array<float, 4> _maximizer_envelope{};
  std::unique_ptr<ReverbState> _reverb_state;
  std::array<std::atomic<int>, 4> _reverb_mix{ 25, 25, 25, 25 },
    _reverb_decay{ 60, 60, 60, 60 }, _reverb_size{ 50, 50, 50, 50 },
    _reverb_tone{ 50, 50, 50, 50 };
  std::array<std::atomic<int>, 4> _sidechain_source{},
    _sidechain_threshold_db{}, _sidechain_ratio_tenths{},
    _sidechain_attack_ms{}, _sidechain_release_ms{},
    _sidechain_attack_coefficient{}, _sidechain_release_coefficient{};
  std::array<float, 4> _sidechain_envelope{};
  std::array<std::atomic<int>, 4> _drive{}, _drive_mix{}, _drive_post_gain_db{},
    _drive_post_gain{ 1000000, 1000000, 1000000, 1000000 };
  std::array<std::atomic<int>, 4> _clipper_ceiling_db{ -1, -1, -1, -1 },
    _clipper_ceiling{ 891251, 891251, 891251, 891251 }, _clipper_post_gain_db{},
    _clipper_post_gain{ 1000000, 1000000, 1000000, 1000000 };
  struct EqCoefficients {
    std::array<std::atomic<int>, 5> value{ 1000000, 0, 0, 0, 0 };
  };
  struct EqState {
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  };
  std::array<std::array<std::array<std::atomic<int>, 3>, 3>, 4> _eq_settings{};
  std::array<std::array<EqCoefficients, 3>, 4> _eq_coefficients{};
  std::array<std::array<std::array<EqState, 3>, 4>, 2> _eq_state{};
  std::array<std::atomic<int>, 4> _effect_input{}, _effect_reduction{},
    _effect_output{};
  std::array<std::atomic<int>, 2048> _spectrum_samples{};
  std::atomic<std::uint64_t> _spectrum_write_index{ 0 };
  std::atomic<int> _spectrum_slot{ 0 };
};
