#include "mixer.h"
#include <algorithm>
#include <cmath>
#include <complex>

static void peak( std::atomic<int> & meter, float sample ) {
  const int value =
    static_cast<int>( std::min( 2.0f, std::abs( sample ) ) * 1000000 );
  int previous = meter.load( std::memory_order_relaxed );
  while ( previous < value && !meter.compare_exchange_weak(
                                previous, value, std::memory_order_relaxed ) ) {
  }
}
static void maximum( std::atomic<int> & meter, int value ) {
  int previous = meter.load( std::memory_order_relaxed );
  while ( previous < value && !meter.compare_exchange_weak(
                                previous, value, std::memory_order_relaxed ) ) {
  }
}

Mixer::Mixer() : _reverb_state( std::make_unique<ReverbState>() ) {
  for ( size_t slot = 0; slot < 4; ++slot ) {
    set_compressor_settings( slot, {} );
    set_equalizer_settings( slot, {} );
    set_sidechain_settings( slot, {} );
  }
}

void Mixer::set_track_db( int db ) {
  db = std::clamp( db, -60, 12 );
  _track_gain.store(
    static_cast<int>( std::pow( 10.0, db / 20.0 ) * 1000000 ) );
  _track_db.store( db );
}
void Mixer::set_master_db( int db ) {
  db = std::clamp( db, -60, 12 );
  _master_gain.store(
    static_cast<int>( std::pow( 10.0, db / 20.0 ) * 1000000 ) );
  _master_db.store( db );
}
void Mixer::set_pan( int pan ) {
  _pan.store( std::clamp( pan, -100, 100 ) );
}
void Mixer::set_pre_gain_db( size_t slot, int db ) {
  db = std::clamp( db, -24, 24 );
  _pre_gain.at( slot ).store(
    static_cast<int>( std::pow( 10.0, db / 20.0 ) * 1000000 ) );
  _pre_gain_db.at( slot ).store( db );
}
void Mixer::swap_effects( size_t first, size_t second ) {
  if ( first == second )
    return;
  std::swap( _effects.at( first ), _effects.at( second ) );
  const bool first_enabled = effect_enabled( first );
  set_effect_enabled( first, effect_enabled( second ) );
  set_effect_enabled( second, first_enabled );
  const int first_pre_gain = pre_gain_db( first );
  set_pre_gain_db( first, pre_gain_db( second ) );
  set_pre_gain_db( second, first_pre_gain );
  const auto first_compressor = compressor_settings( first );
  set_compressor_settings( first, compressor_settings( second ) );
  set_compressor_settings( second, first_compressor );
  const auto first_equalizer = equalizer_settings( first );
  set_equalizer_settings( first, equalizer_settings( second ) );
  set_equalizer_settings( second, first_equalizer );
  const auto first_sidechain = sidechain_settings( first );
  set_sidechain_settings( first, sidechain_settings( second ) );
  set_sidechain_settings( second, first_sidechain );
  const auto first_drive = drive_settings( first );
  set_drive_settings( first, drive_settings( second ) );
  set_drive_settings( second, first_drive );
  const auto first_clipper = clipper_settings( first );
  set_clipper_settings( first, clipper_settings( second ) );
  set_clipper_settings( second, first_clipper );
  const auto first_maximizer = maximizer_settings( first );
  set_maximizer_settings( first, maximizer_settings( second ) );
  set_maximizer_settings( second, first_maximizer );
  const auto first_reverb = reverb_settings( first );
  set_reverb_settings( first, reverb_settings( second ) );
  set_reverb_settings( second, first_reverb );
  std::swap( _compressor_envelope[first], _compressor_envelope[second] );
  std::swap( _sidechain_envelope[first], _sidechain_envelope[second] );
  std::swap( _maximizer_envelope[first], _maximizer_envelope[second] );
  std::swap( _reverb_state->buffer[first], _reverb_state->buffer[second] );
  std::swap( _reverb_state->index[first], _reverb_state->index[second] );
  std::swap( _reverb_state->damping[first], _reverb_state->damping[second] );
  for ( size_t channel = 0; channel < 2; ++channel )
    std::swap( _eq_state[channel][first], _eq_state[channel][second] );
}
CompressorSettings Mixer::compressor_settings( size_t slot ) const {
  return { _threshold_db.at( slot ).load(), _ratio_tenths.at( slot ).load(),
           _attack_ms.at( slot ).load(), _release_ms.at( slot ).load(),
           _post_gain_db.at( slot ).load() };
}
void Mixer::set_compressor_settings( size_t slot,
                                     const CompressorSettings & settings ) {
  const int threshold = std::clamp( settings.threshold_db, -60, 0 );
  const int ratio = std::clamp( settings.ratio_tenths, 10, 200 );
  const int attack = std::clamp( settings.attack_ms, 1, 100 );
  const int release = std::clamp( settings.release_ms, 10, 1000 );
  const int post_gain = std::clamp( settings.post_gain_db, -24, 24 );
  _threshold_db.at( slot ).store( threshold );
  _ratio_tenths.at( slot ).store( ratio );
  _attack_ms.at( slot ).store( attack );
  _release_ms.at( slot ).store( release );
  _post_gain_db.at( slot ).store( post_gain );
  _attack_coefficient.at( slot ).store( static_cast<int>(
    std::exp( -1.0 / ( attack * 0.001 * 48000 ) ) * 1000000 ) );
  _release_coefficient.at( slot ).store( static_cast<int>(
    std::exp( -1.0 / ( release * 0.001 * 48000 ) ) * 1000000 ) );
  _post_gain.at( slot ).store(
    static_cast<int>( std::pow( 10.0, post_gain / 20.0 ) * 1000000 ) );
}
EffectMeters Mixer::take_effect_meters( size_t slot ) {
  return { _effect_input.at( slot ).exchange( 0 ) / 1000000.0f,
           _effect_reduction.at( slot ).exchange( 0 ) / 1000.0f,
           _effect_output.at( slot ).exchange( 0 ) / 1000000.0f };
}
EqualizerSettings Mixer::equalizer_settings( size_t slot ) const {
  auto & settings = _eq_settings.at( slot );
  return { settings[0][0].load(),
           settings[1][0].load(),
           settings[2][0].load(),
           settings[0][1].load(),
           settings[1][1].load(),
           settings[2][1].load(),
           static_cast<EqBandType>( settings[0][2].load() ),
           static_cast<EqBandType>( settings[1][2].load() ),
           static_cast<EqBandType>( settings[2][2].load() ) };
}
void Mixer::set_equalizer_settings( size_t slot,
                                    const EqualizerSettings & settings ) {
  const int values[]{ settings.low_db, settings.mid_db, settings.high_db };
  const int frequencies[]{ settings.low_hz, settings.mid_hz, settings.high_hz };
  const EqBandType types[]{ settings.low_type, settings.mid_type,
                            settings.high_type };
  for ( size_t band = 0; band < 3; ++band ) {
    const int db = std::clamp( values[band], -12, 12 );
    const int hz = std::clamp( frequencies[band], 20, 20000 );
    const auto type = types[band];
    const int type_value = static_cast<int>( type ) >= 0 &&
                               static_cast<int>( type ) <= 2 &&
                               ( band != 1 || type != EqBandType::Cut )
                             ? static_cast<int>( type )
                             : static_cast<int>( EqBandType::Peak );
    _eq_settings.at( slot )[band][0].store( db );
    _eq_settings.at( slot )[band][1].store( hz );
    _eq_settings.at( slot )[band][2].store( type_value );
    if ( type_value == static_cast<int>( EqBandType::Pass ) ) {
      const int identity[]{ 1, 0, 0, 0, 0 };
      for ( size_t i = 0; i < 5; ++i )
        _eq_coefficients.at( slot )[band].value[i].store( identity[i] *
                                                          1000000 );
      continue;
    }
    const double a = std::pow( 10.0, db / 40.0 );
    const double omega = 2.0 * 3.141592653589793 * hz / 48000.0;
    const double cosine = std::cos( omega );
    const double alpha =
      std::sin( omega ) /
      ( 2.0 * ( type_value == static_cast<int>( EqBandType::Cut ) ? 0.707
                : band == 1                                       ? 1.2
                                                                  : 0.8 ) );
    const double a0 = 1.0 + alpha;
    const bool cut = type_value == static_cast<int>( EqBandType::Cut );
    const double coefficients[]{
      cut ? ( band == 0 ? ( 1.0 + cosine ) / 2.0 : ( 1.0 - cosine ) / 2.0 ) / a0
          : ( 1.0 + alpha * a ) / ( 1.0 + alpha / a ),
      cut ? ( band == 0 ? -( 1.0 + cosine ) : 1.0 - cosine ) / a0
          : -2.0 * cosine / ( 1.0 + alpha / a ),
      cut ? ( band == 0 ? ( 1.0 + cosine ) / 2.0 : ( 1.0 - cosine ) / 2.0 ) / a0
          : ( 1.0 - alpha * a ) / ( 1.0 + alpha / a ),
      cut ? -2.0 * cosine / a0 : -2.0 * cosine / ( 1.0 + alpha / a ),
      cut ? ( 1.0 - alpha ) / a0 : ( 1.0 - alpha / a ) / ( 1.0 + alpha / a ) };
    for ( size_t i = 0; i < 5; ++i )
      _eq_coefficients.at( slot )[band].value[i].store(
        static_cast<int>( coefficients[i] * 1000000 ) );
  }
}
SidechainSettings Mixer::sidechain_settings( size_t slot ) const {
  return { static_cast<size_t>( _sidechain_source.at( slot ).load() ),
           _sidechain_threshold_db.at( slot ).load(),
           _sidechain_ratio_tenths.at( slot ).load(),
           _sidechain_attack_ms.at( slot ).load(),
           _sidechain_release_ms.at( slot ).load() };
}
DriveSettings Mixer::drive_settings( size_t slot ) const {
  return { _drive.at( slot ).load(), _drive_mix.at( slot ).load(),
           _drive_post_gain_db.at( slot ).load() };
}
void Mixer::set_drive_settings( size_t slot, const DriveSettings & settings ) {
  const int post_gain = std::clamp( settings.post_gain_db, -24, 24 );
  _drive.at( slot ).store( std::clamp( settings.drive, 0, 100 ) );
  _drive_mix.at( slot ).store( std::clamp( settings.mix, 0, 100 ) );
  _drive_post_gain_db.at( slot ).store( post_gain );
  _drive_post_gain.at( slot ).store(
    static_cast<int>( std::pow( 10.0, post_gain / 20.0 ) * 1000000 ) );
}
ClipperSettings Mixer::clipper_settings( size_t slot ) const {
  return { _clipper_ceiling_db.at( slot ).load(),
           _clipper_post_gain_db.at( slot ).load() };
}
void Mixer::set_clipper_settings( size_t slot,
                                  const ClipperSettings & settings ) {
  const int ceiling_db = std::clamp( settings.ceiling_db, -24, 0 );
  const int post_gain_db = std::clamp( settings.post_gain_db, -24, 24 );
  _clipper_ceiling_db.at( slot ).store( ceiling_db );
  _clipper_ceiling.at( slot ).store(
    static_cast<int>( std::pow( 10.0, ceiling_db / 20.0 ) * 1000000 ) );
  _clipper_post_gain_db.at( slot ).store( post_gain_db );
  _clipper_post_gain.at( slot ).store(
    static_cast<int>( std::pow( 10.0, post_gain_db / 20.0 ) * 1000000 ) );
}
MaximizerSettings Mixer::maximizer_settings( size_t slot ) const {
  return { _maximizer_threshold_db.at( slot ).load(),
           _maximizer_ceiling_db.at( slot ).load(),
           _maximizer_release_ms.at( slot ).load(),
           _maximizer_soft_knee.at( slot ).load() != 0,
           _maximizer_makeup_gain_db.at( slot ).load() };
}
ReverbSettings Mixer::reverb_settings( size_t slot ) const {
  return { _reverb_mix.at( slot ).load(), _reverb_decay.at( slot ).load(),
           _reverb_size.at( slot ).load(), _reverb_tone.at( slot ).load() };
}
void Mixer::set_reverb_settings( size_t slot,
                                 const ReverbSettings & settings ) {
  _reverb_mix.at( slot ).store( std::clamp( settings.mix, 0, 100 ) );
  _reverb_decay.at( slot ).store( std::clamp( settings.decay, 0, 100 ) );
  _reverb_size.at( slot ).store( std::clamp( settings.size, 0, 100 ) );
  _reverb_tone.at( slot ).store( std::clamp( settings.tone, 0, 100 ) );
}
void Mixer::set_maximizer_settings( size_t slot,
                                    const MaximizerSettings & settings ) {
  const int threshold = std::clamp( settings.threshold_db, -40, 0 );
  const int ceiling = std::clamp( settings.ceiling_db, -20, 0 );
  const int release = std::clamp( settings.release_ms, 10, 10000 );
  const int makeup = std::clamp( settings.makeup_gain_db, 0, 24 );
  _maximizer_threshold_db.at( slot ).store( threshold );
  _maximizer_ceiling_db.at( slot ).store( ceiling );
  _maximizer_ceiling.at( slot ).store(
    static_cast<int>( std::pow( 10.0, ceiling / 20.0 ) * 1000000 ) );
  _maximizer_release_ms.at( slot ).store( release );
  _maximizer_release_coefficient.at( slot ).store( static_cast<int>(
    std::exp( -1.0 / ( release * 0.001 * 48000 ) ) * 1000000 ) );
  _maximizer_soft_knee.at( slot ).store( settings.soft_knee ? 1 : 0 );
  _maximizer_makeup_gain_db.at( slot ).store( makeup );
  _maximizer_makeup_gain.at( slot ).store(
    static_cast<int>( std::pow( 10.0, makeup / 20.0 ) * 1000000 ) );
}
void Mixer::set_sidechain_settings( size_t slot,
                                    const SidechainSettings & settings ) {
  const int attack = std::clamp( settings.attack_ms, 1, 100 );
  const int release = std::clamp( settings.release_ms, 10, 1000 );
  _sidechain_source.at( slot ).store(
    static_cast<int>( std::min<size_t>( settings.source_track, 63 ) ) );
  _sidechain_threshold_db.at( slot ).store(
    std::clamp( settings.threshold_db, -60, 0 ) );
  _sidechain_ratio_tenths.at( slot ).store(
    std::clamp( settings.ratio_tenths, 10, 200 ) );
  _sidechain_attack_coefficient.at( slot ).store( static_cast<int>(
    std::exp( -1.0 / ( attack * 0.001 * 48000 ) ) * 1000000 ) );
  _sidechain_release_coefficient.at( slot ).store( static_cast<int>(
    std::exp( -1.0 / ( release * 0.001 * 48000 ) ) * 1000000 ) );
  _sidechain_attack_ms.at( slot ).store( attack );
  _sidechain_release_ms.at( slot ).store( release );
}
void Mixer::process( float * stereo, size_t frames,
                     const float * const * sidechains, bool audible ) {
  float track = _track_gain.load( std::memory_order_relaxed ) / 1000000.0f;
  float master = _master_gain.load( std::memory_order_relaxed ) / 1000000.0f;
  const int pan = _pan.load( std::memory_order_relaxed );
  const float left_pan = pan > 0 ? 1.0f - pan / 100.0f : 1.0f;
  const float right_pan = pan < 0 ? 1.0f + pan / 100.0f : 1.0f;
  float tl = 0, tr = 0, ml = 0, mr = 0;
  std::array<float, 4> pre_gain{}, post_gain{}, attack{}, release{};
  std::array<int, 4> threshold{}, ratio{};
  std::array<float, 4> input_peaks{}, reduction_peaks{}, output_peaks{};
  std::array<float, 4> sidechain_attack{}, sidechain_release{};
  std::array<int, 4> sidechain_threshold{}, sidechain_ratio{};
  std::array<bool, 4> effect_enabled{};
  std::array<float, 4> drive{}, drive_mix{}, drive_post_gain{}, drive_amount{},
    drive_normalization{};
  std::array<float, 4> clipper_ceiling{}, clipper_post_gain{};
  std::array<float, 4> maximizer_ceiling{}, maximizer_release{};
  std::array<float, 4> maximizer_makeup_gain{};
  std::array<int, 4> maximizer_threshold{};
  std::array<bool, 4> maximizer_soft_knee{};
  std::array<float, 4> reverb_mix{}, reverb_feedback{}, reverb_tone{};
  std::array<std::array<size_t, 4>, 4> reverb_delays{};
  constexpr size_t base_reverb_delays[]{ 521, 613, 733, 887 };
  std::uint64_t spectrum_write =
    _spectrum_write_index.load( std::memory_order_relaxed );
  const int spectrum_slot = _spectrum_slot.load( std::memory_order_relaxed );
  for ( size_t slot = 0; slot < _effects.size(); ++slot ) {
    effect_enabled[slot] =
      _effect_enabled[slot].load( std::memory_order_relaxed );
    pre_gain[slot] =
      _pre_gain[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    post_gain[slot] =
      _post_gain[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    threshold[slot] = _threshold_db[slot].load( std::memory_order_relaxed );
    ratio[slot] = _ratio_tenths[slot].load( std::memory_order_relaxed );
    attack[slot] =
      _attack_coefficient[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    release[slot] =
      _release_coefficient[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    sidechain_threshold[slot] =
      _sidechain_threshold_db[slot].load( std::memory_order_relaxed );
    sidechain_ratio[slot] =
      _sidechain_ratio_tenths[slot].load( std::memory_order_relaxed );
    sidechain_attack[slot] =
      _sidechain_attack_coefficient[slot].load( std::memory_order_relaxed ) /
      1000000.0f;
    sidechain_release[slot] =
      _sidechain_release_coefficient[slot].load( std::memory_order_relaxed ) /
      1000000.0f;
    drive[slot] = _drive[slot].load( std::memory_order_relaxed ) / 100.0f;
    drive_mix[slot] =
      _drive_mix[slot].load( std::memory_order_relaxed ) / 100.0f;
    drive_post_gain[slot] =
      _drive_post_gain[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    drive_amount[slot] = 1.0f + drive[slot] * 19.0f;
    drive_normalization[slot] = std::tanh( drive_amount[slot] );
    clipper_ceiling[slot] =
      _clipper_ceiling[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    clipper_post_gain[slot] =
      _clipper_post_gain[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    maximizer_ceiling[slot] =
      _maximizer_ceiling[slot].load( std::memory_order_relaxed ) / 1000000.0f;
    maximizer_release[slot] =
      _maximizer_release_coefficient[slot].load( std::memory_order_relaxed ) /
      1000000.0f;
    maximizer_threshold[slot] =
      _maximizer_threshold_db[slot].load( std::memory_order_relaxed );
    maximizer_soft_knee[slot] =
      _maximizer_soft_knee[slot].load( std::memory_order_relaxed ) != 0;
    maximizer_makeup_gain[slot] =
      _maximizer_makeup_gain[slot].load( std::memory_order_relaxed ) /
      1000000.0f;
    reverb_mix[slot] =
      _reverb_mix[slot].load( std::memory_order_relaxed ) / 100.0f;
    reverb_feedback[slot] =
      0.3f + _reverb_decay[slot].load( std::memory_order_relaxed ) * 0.0058f;
    const float size =
      0.55f + _reverb_size[slot].load( std::memory_order_relaxed ) * 0.006f;
    reverb_tone[slot] =
      0.15f + _reverb_tone[slot].load( std::memory_order_relaxed ) * 0.008f;
    for ( size_t line = 0; line < 4; ++line )
      reverb_delays[slot][line] =
        static_cast<size_t>( base_reverb_delays[line] * size );
  }
  std::array<std::array<std::array<float, 5>, 3>, 4> eq_coefficients{};
  for ( size_t slot = 0; slot < _effects.size(); ++slot )
    for ( size_t band = 0; band < 3; ++band )
      for ( size_t i = 0; i < 5; ++i )
        eq_coefficients[slot][band][i] =
          _eq_coefficients[slot][band].value[i].load(
            std::memory_order_relaxed ) /
          1000000.0f;
  for ( size_t i = 0; i < frames; ++i ) {
    float l = stereo[2 * i] * track * left_pan;
    float r = stereo[2 * i + 1] * track * right_pan;
    tl = std::max( tl, std::abs( l ) );
    tr = std::max( tr, std::abs( r ) );
    l *= master;
    r *= master;
    for ( size_t slot = 0; slot < _effects.size(); ++slot ) {
      if ( effect_enabled[slot] && _effects[slot] == Effect::Equalizer ) {
        float * channels[]{ &l, &r };
        for ( size_t channel = 0; channel < 2; ++channel )
          for ( size_t band = 0; band < 3; ++band ) {
            auto & state = _eq_state[channel][slot][band];
            const auto & c = eq_coefficients[slot][band];
            const float input = *channels[channel];
            const float output = c[0] * input + c[1] * state.x1 +
                                 c[2] * state.x2 - c[3] * state.y1 -
                                 c[4] * state.y2;
            state.x2 = state.x1;
            state.x1 = input;
            state.y2 = state.y1;
            state.y1 = output;
            *channels[channel] = output;
          }
      } else if ( effect_enabled[slot] && _effects[slot] == Effect::Limiter ) {
        l *= pre_gain[slot];
        r *= pre_gain[slot];
        const float input = std::max( std::abs( l ), std::abs( r ) );
        input_peaks[slot] = std::max( input_peaks[slot], input );
        if ( input > 1.0f )
          reduction_peaks[slot] =
            std::max( reduction_peaks[slot], 20.0f * std::log10( input ) );
        l = std::clamp( l, -1.0f, 1.0f );
        r = std::clamp( r, -1.0f, 1.0f );
        output_peaks[slot] = std::max(
          output_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
      } else if ( effect_enabled[slot] &&
                  ( _effects[slot] == Effect::Compressor ||
                    _effects[slot] == Effect::Sidechain ) ) {
        l *= pre_gain[slot];
        r *= pre_gain[slot];
        input_peaks[slot] = std::max(
          input_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
        const float * sidechain = sidechains ? sidechains[slot] : nullptr;
        const float detector = _effects[slot] == Effect::Sidechain && sidechain
                                 ? std::max( std::abs( sidechain[2 * i] ),
                                             std::abs( sidechain[2 * i + 1] ) )
                                 : std::max( std::abs( l ), std::abs( r ) );
        const bool sidechain_effect = _effects[slot] == Effect::Sidechain;
        const float coefficient =
          detector > ( sidechain_effect ? _sidechain_envelope[slot]
                                        : _compressor_envelope[slot] )
            ? ( sidechain_effect ? sidechain_attack[slot] : attack[slot] )
            : ( sidechain_effect ? sidechain_release[slot] : release[slot] );
        float & envelope = sidechain_effect ? _sidechain_envelope[slot]
                                            : _compressor_envelope[slot];
        envelope = coefficient * envelope + ( 1.0f - coefficient ) * detector;
        const float envelope_db =
          envelope > 0.000001f ? 20.0f * std::log10( envelope ) : -120.0f;
        const float over = std::max(
          0.0f, envelope_db - ( sidechain_effect ? sidechain_threshold[slot]
                                                 : threshold[slot] ) );
        const float reduction =
          over * ( 1.0f - ( sidechain_effect
                              ? 10.0f / std::max( sidechain_ratio[slot], 10 )
                              : 10.0f / std::max( ratio[slot], 10 ) ) );
        reduction_peaks[slot] = std::max( reduction_peaks[slot], reduction );
        const float gain = std::pow( 10.0f, -reduction / 20.0f );
        l *= gain * post_gain[slot];
        r *= gain * post_gain[slot];
        output_peaks[slot] = std::max(
          output_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
      } else if ( effect_enabled[slot] && _effects[slot] == Effect::Drive ) {
        const float wet = drive_mix[slot];
        if ( drive[slot] > 0 ) {
          l = ( ( 1.0f - wet ) * l + wet * std::tanh( l * drive_amount[slot] ) /
                                       drive_normalization[slot] );
          r = ( ( 1.0f - wet ) * r + wet * std::tanh( r * drive_amount[slot] ) /
                                       drive_normalization[slot] );
        }
        l *= drive_post_gain[slot];
        r *= drive_post_gain[slot];
      } else if ( effect_enabled[slot] && _effects[slot] == Effect::Reverb ) {
        float * channels[]{ &l, &r };
        for ( size_t channel = 0; channel < 2; ++channel ) {
          const float input = *channels[channel];
          float wet = 0;
          for ( size_t line = 0; line < 4; ++line ) {
            auto & index = _reverb_state->index[slot][channel][line];
            auto & buffer = _reverb_state->buffer[slot][channel][line];
            const size_t delay = reverb_delays[slot][line];
            if ( index >= delay )
              index %= delay;
            const float delayed = buffer[index];
            auto & damping = _reverb_state->damping[slot][channel][line];
            damping += reverb_tone[slot] * ( delayed - damping );
            buffer[index] = input + damping * reverb_feedback[slot];
            index = ( index + 1 ) % delay;
            wet += delayed;
          }
          *channels[channel] = input * ( 1.0f - reverb_mix[slot] ) +
                               wet * ( reverb_mix[slot] * 0.25f );
        }
      } else if ( effect_enabled[slot] && _effects[slot] == Effect::Clipper ) {
        l *= pre_gain[slot];
        r *= pre_gain[slot];
        const float input = std::max( std::abs( l ), std::abs( r ) );
        input_peaks[slot] = std::max( input_peaks[slot], input );
        const float ceiling = clipper_ceiling[slot];
        const float clipped = std::min( input, ceiling );
        if ( clipped > 0.0f && input > clipped )
          reduction_peaks[slot] = std::max(
            reduction_peaks[slot], 20.0f * std::log10( input / clipped ) );
        l = std::clamp( l, -ceiling, ceiling ) * clipper_post_gain[slot];
        r = std::clamp( r, -ceiling, ceiling ) * clipper_post_gain[slot];
        output_peaks[slot] = std::max(
          output_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
      } else if ( effect_enabled[slot] &&
                  _effects[slot] == Effect::Maximizer ) {
        const float input = std::max( std::abs( l ), std::abs( r ) );
        input_peaks[slot] = std::max( input_peaks[slot], input );
        const float coefficient =
          input > _maximizer_envelope[slot] ? 0.0f : maximizer_release[slot];
        _maximizer_envelope[slot] = coefficient * _maximizer_envelope[slot] +
                                    ( 1.0f - coefficient ) * input;
        const float envelope_db =
          _maximizer_envelope[slot] > 0.000001f
            ? 20.0f * std::log10( _maximizer_envelope[slot] )
            : -120.0f;
        float reduction = envelope_db - maximizer_threshold[slot];
        if ( maximizer_soft_knee[slot] ) {
          reduction = reduction <= -3.0f ? 0.0f
                      : reduction < 3.0f
                        ? ( reduction + 3.0f ) * ( reduction + 3.0f ) / 12.0f
                        : reduction;
        } else
          reduction = std::max( 0.0f, reduction );
        const float compression_gain = std::pow( 10.0f, -reduction / 20.0f );
        const float makeup_gain = maximizer_makeup_gain[slot];
        const float gain = std::min(
          compression_gain * makeup_gain,
          input > 0.0f ? maximizer_ceiling[slot] / input : makeup_gain );
        reduction_peaks[slot] = std::max(
          reduction_peaks[slot],
          std::max( 0.0f, -20.0f * std::log10( gain / makeup_gain ) ) );
        l *= gain;
        r *= gain;
        output_peaks[slot] = std::max(
          output_peaks[slot], std::max( std::abs( l ), std::abs( r ) ) );
      }
      if ( static_cast<int>( slot ) == spectrum_slot ) {
        _spectrum_samples[spectrum_write % _spectrum_samples.size()].store(
          static_cast<int>( std::clamp( ( l + r ) * 0.5f, -2.0f, 2.0f ) *
                            1000000 ),
          std::memory_order_relaxed );
        ++spectrum_write;
      }
    }
    if ( muted() || !audible )
      l = r = 0;
    stereo[2 * i] = l;
    stereo[2 * i + 1] = r;
    ml = std::max( ml, std::abs( l ) );
    mr = std::max( mr, std::abs( r ) );
  }
  peak( _track_left, tl );
  peak( _track_right, tr );
  peak( _master_left, ml );
  peak( _master_right, mr );
  _spectrum_write_index.store( spectrum_write, std::memory_order_release );
  for ( size_t slot = 0; slot < _effects.size(); ++slot )
    if ( _effects[slot] == Effect::Limiter ||
         _effects[slot] == Effect::Compressor ||
         _effects[slot] == Effect::Sidechain ||
         _effects[slot] == Effect::Clipper ||
         _effects[slot] == Effect::Maximizer ||
         _effects[slot] == Effect::Reverb ) {
      peak( _effect_input[slot], input_peaks[slot] );
      peak( _effect_output[slot], output_peaks[slot] );
      maximum( _effect_reduction[slot],
               static_cast<int>( reduction_peaks[slot] * 1000 ) );
    }
}
MixerLevels Mixer::take_levels() {
  return { _track_left.exchange( 0 ) / 1000000.0f,
           _track_right.exchange( 0 ) / 1000000.0f,
           _master_left.exchange( 0 ) / 1000000.0f,
           _master_right.exchange( 0 ) / 1000000.0f };
}

AudioSpectrum Mixer::spectrum() const {
  constexpr size_t sample_count = 2048;
  constexpr double sample_rate = 48000.0;
  constexpr double min_frequency = 45.0;
  constexpr double max_frequency = sample_rate / 2.0;
  AudioSpectrum result{};
  const std::uint64_t end =
    _spectrum_write_index.load( std::memory_order_acquire );
  if ( end < sample_count )
    return result;

  std::array<std::complex<float>, sample_count> values{};
  double window_sum = 0;
  for ( size_t i = 0; i < sample_count; ++i ) {
    const double window = 0.5 - 0.5 * std::cos( 2.0 * 3.141592653589793 * i /
                                                ( sample_count - 1 ) );
    const size_t index = ( end - sample_count + i ) % _spectrum_samples.size();
    values[i] = static_cast<float>(
      _spectrum_samples[index].load( std::memory_order_relaxed ) / 1000000.0 *
      window );
    window_sum += window;
  }

  for ( size_t i = 1, j = 0; i < sample_count; ++i ) {
    size_t bit = sample_count >> 1;
    for ( ; j & bit; bit >>= 1 )
      j ^= bit;
    j ^= bit;
    if ( i < j )
      std::swap( values[i], values[j] );
  }
  for ( size_t length = 2; length <= sample_count; length <<= 1 ) {
    const std::complex<float> step = std::polar(
      1.0f, static_cast<float>( -2.0 * 3.141592653589793 / length ) );
    for ( size_t start = 0; start < sample_count; start += length ) {
      std::complex<float> factor{ 1, 0 };
      for ( size_t i = 0; i < length / 2; ++i ) {
        const auto even = values[start + i];
        const auto odd = values[start + i + length / 2] * factor;
        values[start + i] = even + odd;
        values[start + i + length / 2] = even - odd;
        factor *= step;
      }
    }
  }

  for ( size_t band = 0; band < result.size(); ++band ) {
    const double low =
      min_frequency * std::pow( max_frequency / min_frequency,
                                static_cast<double>( band ) / result.size() );
    const double high =
      min_frequency *
      std::pow( max_frequency / min_frequency,
                static_cast<double>( band + 1 ) / result.size() );
    const size_t first =
      std::max<size_t>( 1, low * sample_count / sample_rate );
    const size_t last = std::min<size_t>(
      sample_count / 2,
      std::max<size_t>( first + 1, high * sample_count / sample_rate ) );
    float magnitude = 0;
    for ( size_t bin = first; bin < last; ++bin )
      magnitude = std::max( magnitude, std::abs( values[bin] ) * 2.0f /
                                         static_cast<float>( window_sum ) );
    const float db = magnitude > 0 ? 20.0f * std::log10( magnitude ) : -72.0f;
    result[band] = std::clamp( ( db + 72.0f ) / 72.0f, 0.0f, 1.0f );
  }
  return result;
}
