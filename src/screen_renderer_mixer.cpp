#include "effect_catalog.h"
#include "screen_renderer_pages.h"
#include <algorithm>
#include <cmath>
#include <complex>

static float meter_db( float level ) {
  return level > 0 ? std::max( -60.0f, 20.0f * std::log10( level ) ) : -60.0f;
}

static float equalizer_response_db( const EqualizerSettings & settings,
                                    double frequency ) {
  const int gains[]{ settings.low_db, settings.mid_db, settings.high_db };
  const int centers[]{ settings.low_hz, settings.mid_hz, settings.high_hz };
  double response = 0;
  for ( int band = 0; band < 3; ++band ) {
    const auto type = band == 0   ? settings.low_type
                      : band == 1 ? settings.mid_type
                                  : settings.high_type;
    if ( type == EqBandType::Pass )
      continue;
    if ( type == EqBandType::Cut ) {
      const double ratio = frequency / centers[band];
      const double power = band == 0
                             ? 1.0 / ( 1.0 + std::pow( 1.0 / ratio, 4 ) )
                             : 1.0 / ( 1.0 + std::pow( ratio, 4 ) );
      response += 10.0 * std::log10( power );
      continue;
    }
    const double a = std::pow( 10.0, gains[band] / 40.0 );
    const double omega = 2.0 * 3.141592653589793 * centers[band] / 48000.0;
    const double alpha = std::sin( omega ) / ( band == 1 ? 2.4 : 1.6 );
    const double a0 = 1.0 + alpha / a;
    const double b0 = ( 1.0 + alpha * a ) / a0;
    const double b1 = -2.0 * std::cos( omega ) / a0;
    const double b2 = ( 1.0 - alpha * a ) / a0;
    const double a1 = b1;
    const double a2 = ( 1.0 - alpha / a ) / a0;
    const double phase = 2.0 * 3.141592653589793 * frequency / 48000.0;
    const std::complex<double> z{ std::cos( phase ), -std::sin( phase ) };
    const auto z2 = z * z;
    const auto numerator = b0 + b1 * z + b2 * z2;
    const auto denominator = 1.0 + a1 * z + a2 * z2;
    response += 20.0 * std::log10( std::abs( numerator / denominator ) );
  }
  return static_cast<float>( response );
}

void draw_mixer_screens( SDL_Renderer * renderer, Navigation & navigation,
                         const ScreenState & state,
                         const MixerLevels & meter_levels,
                         const EffectMeters & effect_meter ) {
  const auto & limiter_editor =
    effect_editor_state( state.effect_editors, Effect::Limiter );
  const auto & compressor_editor =
    effect_editor_state( state.effect_editors, Effect::Compressor );
  const auto & equalizer_editor =
    effect_editor_state( state.effect_editors, Effect::Equalizer );
  const auto & sidechain_editor =
    effect_editor_state( state.effect_editors, Effect::Sidechain );
  const auto & drive_editor =
    effect_editor_state( state.effect_editors, Effect::Drive );
  const auto & clipper_editor =
    effect_editor_state( state.effect_editors, Effect::Clipper );
  const auto & maximizer_editor =
    effect_editor_state( state.effect_editors, Effect::Maximizer );
  const auto & reverb_editor =
    effect_editor_state( state.effect_editors, Effect::Reverb );
  auto line = [&]( float y, const std::string & text ) {
    draw_color( renderer, ThemeColor::Text );
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  if ( navigation.page() == Page::EffectsMixer ) {
    draw_color( renderer, ThemeColor::Text );
    line( 4,
          state.has_soundmaker ? "Mixer: " + state.soundmaker_name : "Mixer" );
    auto draw_meter = [&]( float x, float value ) {
      float db = value > 0 ? 20.0f * std::log10( value ) : -60.0f;
      float level = std::clamp( ( db + 60.0f ) / 60.0f, 0.0f, 1.0f );
      SDL_FRect background{ x, 55, 16, 120 };
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_RenderFillRect( renderer, &background );
      for ( int segment = 0; segment < 20; ++segment ) {
        if ( level * 20 <= segment )
          break;
        draw_color( renderer, segment >= 18   ? ThemeColor::PeakStrong
                              : segment >= 15 ? ThemeColor::PeakSoft
                                              : ThemeColor::SuccessMuted );
        SDL_FRect block{ x + 2, 169.0f - segment * 6, 12, 4 };
        SDL_RenderFillRect( renderer, &block );
      }
    };
    constexpr size_t visible_tracks = 9;
    const size_t first_track =
      state.mixer_item >= static_cast<int>( state.track_gains.size() )
        ? ( state.track_gains.size() > visible_tracks
              ? state.track_gains.size() - visible_tracks
              : 0 )
        : ( static_cast<size_t>( state.mixer_item ) >= visible_tracks
              ? static_cast<size_t>( state.mixer_item ) - visible_tracks + 1
              : 0 );
    const size_t last_track =
      std::min( state.track_gains.size(), first_track + visible_tracks );
    for ( size_t i = first_track; i < last_track; ++i ) {
      float x = 4.0f + static_cast<float>( i - first_track ) * 61;
      std::string label =
        std::string( state.mixer_item == static_cast<int>( i ) ? ">" : " " ) +
        "T" + std::to_string( i + 1 );
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, x, 24, label.c_str() );
      draw_color( renderer, state.track_solos[i] ? ThemeColor::SuccessMuted
                                                 : ThemeColor::TextMuted );
      SDL_RenderDebugText( renderer, x + 20, 24, "S" );
      draw_color( renderer, state.track_mutes[i] ? ThemeColor::WarningMuted
                                                 : ThemeColor::TextMuted );
      SDL_RenderDebugText( renderer, x + 30, 24, "M" );
      if ( state.has_soundmaker && state.routed_track == i ) {
        draw_color( renderer, ThemeColor::Text );
        SDL_RenderDebugText( renderer, x, 38, "ROUTE" );
      }
      draw_meter( x, state.track_levels[i].track_left );
      draw_meter( x + 19, state.track_levels[i].track_right );
    }
    float master_x = 4.0f + static_cast<float>( last_track - first_track ) * 61;
    draw_color( renderer, ThemeColor::Text );
    SDL_RenderDebugText(
      renderer, master_x, 24,
      state.mixer_item == static_cast<int>( state.track_gains.size() ) ? ">M"
                                                                       : " M" );
    draw_meter( master_x, meter_levels.master_left );
    draw_meter( master_x + 19, meter_levels.master_right );
    const bool master =
      state.mixer_item >= static_cast<int>( state.track_gains.size() );
    const int gain =
      master ? state.master_db
             : state.track_gains[static_cast<size_t>( state.mixer_item )];
    const int pan =
      master ? state.master_pan
             : state.track_pans[static_cast<size_t>( state.mixer_item )];
    const bool muted =
      master ? state.master_muted
             : state.track_mutes[static_cast<size_t>( state.mixer_item )];
    const bool solo =
      !master && state.track_solos[static_cast<size_t>( state.mixer_item )];
    const std::string marker = state.mixer_editing ? "* " : "> ";
    line( 184, std::string( state.mixer_parameter == 0 ? marker : "  " ) +
                 "Gain: " + std::to_string( gain ) + " dB" );
    const std::string pan_value = pan < 0   ? "L " + std::to_string( -pan )
                                  : pan > 0 ? "R " + std::to_string( pan )
                                            : "Center";
    line( 198, std::string( state.mixer_parameter == 1 ? marker : "  " ) +
                 "Pan: " + pan_value );
    line( 212, "  Mute: " + std::string( muted ? "On" : "Off" ) + "  Solo: " +
                 ( master ? "N/A"
                   : solo ? "On"
                          : "Off" ) );
    if ( state.show_controls )
      line( 228, state.mixer_editing
                   ? state.mixer_parameter == 0
                       ? "L/R: 1 dB  U/D: 10 dB  A/B: Done"
                       : "L/R: 1  U/D: 10  A/B: Done"
                   : "U/D: Gain/Pan  A: Edit  R2: Solo/Mute" );
  } else if ( navigation.page() == Page::TrackEffects ) {
    const bool master =
      state.mixer_item >= static_cast<int>( state.track_gains.size() );
    line( 4, master ? "Master Effects"
                    : "Track " + std::to_string( state.mixer_item + 1 ) +
                        " Effects" );
    const auto & effects =
      master ? state.master_effects
             : state.track_effects[static_cast<size_t>( state.mixer_item )];
    const auto & enabled =
      master
        ? state.master_effect_enabled
        : state.track_effect_enabled[static_cast<size_t>( state.mixer_item )];
    for ( size_t slot = 0; slot < effects.size(); ++slot ) {
      const char * name = effects[slot] == Effect::None
                            ? "Empty"
                            : effect_descriptor( effects[slot] ).name;
      line(
        68.0f + slot * 28,
        std::string( state.effect_slot == static_cast<int>( slot ) ? "> "
                                                                   : "  " ) +
          "Slot " + std::to_string( slot + 1 ) + ": " + name +
          ( effects[slot] != Effect::None && !enabled[slot] ? " (Off)" : "" ) );
    }
    if ( state.show_controls )
      line( 220, "Y+U/D: Move  Y: On/Off  A: Choose  X: Open" );
  } else if ( navigation.page() == Page::EffectSelector ) {
    line( 4, "Choose effect" );
    for ( size_t i = 0; i < effect_catalog.size(); ++i )
      line( 80.0f + i * 17,
            std::string( state.effect_option == static_cast<int>( i ) ? "> "
                                                                      : "  " ) +
              effect_catalog[i].name );
    if ( state.show_controls )
      line( 220, "Up/Down: Choose  A: Add  B: Back" );
  } else if ( navigation.page() == Page::Limiter ) {
    line( 4, "Limiter" );
    line( 32, std::string( limiter_editor.editing ? "* " : "> " ) +
                "Pre-gain: " + std::to_string( state.limiter_pre_gain ) +
                " dB" );
    auto meter = [&]( float x, const char * label, float value, float max_value,
                      const std::string & reading ) {
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_FRect background{ x, 82, 64, 104 };
      SDL_RenderFillRect( renderer, &background );
      const float height = std::clamp( value / max_value, 0.0f, 1.0f ) * 100;
      draw_color( renderer, ThemeColor::Success );
      SDL_FRect fill{ x + 3, 183 - height, 58, height };
      SDL_RenderFillRect( renderer, &fill );
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, x, 66, label );
      SDL_RenderDebugText( renderer, x, 194, reading.c_str() );
    };
    const float input_db = meter_db( effect_meter.input );
    const float output_db = meter_db( effect_meter.output );
    meter( 20, "INPUT", std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ), 1.0f,
           std::to_string( static_cast<int>( input_db ) ) + " dB" );
    meter( 128, "REDUCTION", effect_meter.reduction_db, 24.0f,
           std::to_string( static_cast<int>( effect_meter.reduction_db ) ) +
             " dB" );
    meter( 236, "OUTPUT", std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ),
           1.0f, std::to_string( static_cast<int>( output_db ) ) + " dB" );
    if ( state.show_controls )
      line( 220, limiter_editor.editing
                   ? "L/R: 1 dB  U/D: 5 dB  A: Done  B: Back"
                   : "A: Edit pre-gain  B: Effects" );
  } else if ( navigation.page() == Page::Compressor ) {
    line( 4, "Compressor" );
    const std::array<std::string, 6> parameters{
      "Pre-gain: " + std::to_string( state.limiter_pre_gain ) + " dB",
      "Threshold: " + std::to_string( state.compressor_settings.threshold_db ) +
        " dB",
      "Ratio: " +
        std::to_string( state.compressor_settings.ratio_tenths / 10 ) + "." +
        std::to_string( state.compressor_settings.ratio_tenths % 10 ) + ":1",
      "Attack: " + std::to_string( state.compressor_settings.attack_ms ) +
        " ms",
      "Release: " + std::to_string( state.compressor_settings.release_ms ) +
        " ms",
      "Post-gain: " + std::to_string( state.compressor_settings.post_gain_db ) +
        " dB" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 28.0f + i * 14,
            std::string( compressor_editor.parameter == static_cast<int>( i )
                           ? ( compressor_editor.editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    const float input_db = meter_db( effect_meter.input );
    const float output_db = meter_db( effect_meter.output );
    const std::array<std::string, 3> labels{ "INPUT", "REDUCTION", "OUTPUT" };
    const std::array<float, 3> meter_values{
      std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ),
      std::clamp( effect_meter.reduction_db / 24.0f, 0.0f, 1.0f ),
      std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ) };
    const std::array<int, 3> meter_db{
      static_cast<int>( input_db ),
      static_cast<int>( effect_meter.reduction_db ),
      static_cast<int>( output_db ) };
    for ( size_t i = 0; i < labels.size(); ++i ) {
      const float y = 122.0f + i * 24;
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      draw_color( renderer, ThemeColor::Success );
      SDL_FRect fill{ 86, y, 150 * meter_values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      if ( i == 0 ) {
        const float threshold_x =
          86 +
          std::clamp( ( state.compressor_settings.threshold_db + 60 ) / 66.0f,
                      0.0f, 1.0f ) *
            150;
        draw_color( renderer, ThemeColor::Warning );
        SDL_RenderLine( renderer, threshold_x, y - 2, threshold_x, y + 12 );
      }
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( meter_db[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, compressor_editor.editing
                   ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Equalizer ) {
    static AudioSpectrum displayed_spectrum{};
    line( 4, "3-Band Equalizer" );
    const int values[]{ state.equalizer_settings.low_db,
                        state.equalizer_settings.mid_db,
                        state.equalizer_settings.high_db };
    const int frequencies[]{ state.equalizer_settings.low_hz,
                             state.equalizer_settings.mid_hz,
                             state.equalizer_settings.high_hz };
    const EqBandType types[]{ state.equalizer_settings.low_type,
                              state.equalizer_settings.mid_type,
                              state.equalizer_settings.high_type };
    const char * labels[]{ "LOW", "MID", "HIGH" };
    constexpr float graph_left = 30, graph_right = 306;
    constexpr float graph_top = 26, graph_bottom = 80;
    auto frequency_x = [=]( double frequency ) {
      return graph_left + static_cast<float>( std::log( frequency / 20.0 ) /
                                              std::log( 20000.0 / 20.0 ) ) *
                            ( graph_right - graph_left );
    };
    SDL_FRect graph{ graph_left, graph_top, graph_right - graph_left,
                     graph_bottom - graph_top };
    draw_color( renderer, ThemeColor::TextMuted );
    SDL_RenderDebugText( renderer, graph_left, graph_top - 9, "LIVE SPECTRUM" );
    draw_color( renderer, ThemeColor::BackgroundRaised );
    SDL_RenderFillRect( renderer, &graph );
    for ( int db : { -12, 0, 12 } ) {
      const float y =
        graph_bottom - ( db + 18 ) * ( graph_bottom - graph_top ) / 36.0f;
      draw_color( renderer,
                  db == 0 ? ThemeColor::MeterZero : ThemeColor::MeterOther );
      SDL_RenderLine( renderer, graph_left, y, graph_right, y );
    }
    draw_color( renderer, ThemeColor::Text );
    SDL_RenderDebugText( renderer, 1, graph_top - 2, "+18" );
    SDL_RenderDebugText( renderer, 1, graph_bottom - 7, "-18" );
    for ( int frequency : { 20, 1000, 20000 } ) {
      const float x = frequency_x( frequency );
      draw_color( renderer, ThemeColor::GridStrong );
      SDL_RenderLine( renderer, x, graph_top, x, graph_bottom );
      draw_color( renderer, ThemeColor::TextMuted );
      const std::string label = frequency >= 1000
                                  ? std::to_string( frequency / 1000 ) + "k"
                                  : std::to_string( frequency );
      SDL_RenderDebugText( renderer, x - label.size() * 3, graph_bottom + 1,
                           label.c_str() );
    }
    for ( size_t band = 0; band < state.spectrum.size(); ++band ) {
      displayed_spectrum[band] =
        std::max( state.spectrum[band], displayed_spectrum[band] * 0.88f );
      const float width = ( graph_right - graph_left ) / state.spectrum.size();
      const float height =
        displayed_spectrum[band] * ( graph_bottom - graph_top - 2 );
      SDL_FRect bar{ graph_left + band * width + 1, graph_bottom - height,
                     std::max( 1.0f, width - 2 ), height };
      draw_color( renderer, ThemeColor::AccentStrong );
      SDL_RenderFillRect( renderer, &bar );
    }
    draw_color( renderer, ThemeColor::Accent );
    float previous_x = graph_left;
    float previous_y =
      graph_bottom -
      ( std::clamp( equalizer_response_db( state.equalizer_settings, 20 ),
                    -18.0f, 18.0f ) +
        18 ) *
        ( graph_bottom - graph_top ) / 36.0f;
    for ( int point = 1; point <= 96; ++point ) {
      const float x = graph_left + ( graph_right - graph_left ) * point / 96.0f;
      const double frequency = 20.0 * std::pow( 1000.0, point / 96.0 );
      const float y =
        graph_bottom - ( std::clamp( equalizer_response_db(
                                       state.equalizer_settings, frequency ),
                                     -18.0f, 18.0f ) +
                         18 ) *
                         ( graph_bottom - graph_top ) / 36.0f;
      SDL_RenderLine( renderer, previous_x, previous_y, x, y );
      previous_x = x;
      previous_y = y;
    }
    const float band_centers[]{ 55, 160, 265 };
    for ( int band = 0; band < 3; ++band ) {
      const float center = band_centers[band];
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, center - 20, 94,
                           ( std::string( values[band] > 0 ? "+" : "" ) +
                             std::to_string( values[band] ) + " dB" )
                             .c_str() );
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_FRect background{ center - 4, 108, 8, 54 };
      SDL_RenderFillRect( renderer, &background );
      draw_color( renderer, ThemeColor::Muted );
      SDL_RenderLine( renderer, center - 12, 135, center + 12, 135 );
      draw_color( renderer, values[band] < 0 ? ThemeColor::EqNegative
                                             : ThemeColor::EqPositive );
      const float height = std::abs( values[band] ) * 2;
      SDL_FRect fill{ center - 4, values[band] < 0 ? 135.0f : 135.0f - height,
                      8, height };
      SDL_RenderFillRect( renderer, &fill );
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText(
        renderer, center - 20, 170,
        ( std::string( equalizer_editor.parameter == band
                         ? ( equalizer_editor.editing ? "* " : "> " )
                         : "  " ) +
          labels[band] )
          .c_str() );
      const int hz = frequencies[band];
      const std::string frequency =
        hz < 1000 ? std::to_string( hz ) + "Hz"
                  : std::to_string( hz / 1000 ) + "." +
                      std::to_string( hz % 1000 / 100 ) + "k";
      const std::string type = types[band] == EqBandType::Cut
                                 ? ( band == 0 ? "HP" : "LP" )
                               : types[band] == EqBandType::Pass ? "Pass"
                                                                 : "Peak";
      SDL_RenderDebugText( renderer, center - 28, 188,
                           ( frequency + " " + type ).c_str() );
      const float x = frequency_x( frequencies[band] );
      draw_color( renderer, ThemeColor::Accent );
      SDL_RenderLine( renderer, x, graph_bottom - 1, x, graph_bottom + 2 );
    }
    if ( state.show_controls )
      line( 220, equalizer_editor.editing
                   ? "U/D Gain L/R Freq X Type A Done B Back"
                   : "U/D: Band  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Sidechain ) {
    line( 4, "Sidechain" );
    const std::array<std::string, 5> parameters{
      "Input track: T" +
        std::to_string( state.sidechain_settings.source_track + 1 ),
      "Threshold: " + std::to_string( state.sidechain_settings.threshold_db ) +
        " dB",
      "Ratio: " + std::to_string( state.sidechain_settings.ratio_tenths / 10 ) +
        "." + std::to_string( state.sidechain_settings.ratio_tenths % 10 ) +
        ":1",
      "Attack: " + std::to_string( state.sidechain_settings.attack_ms ) + " ms",
      "Release: " + std::to_string( state.sidechain_settings.release_ms ) +
        " ms" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 22.0f + i * 16,
            std::string( sidechain_editor.parameter == static_cast<int>( i )
                           ? ( sidechain_editor.editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    const float input_db = meter_db( effect_meter.input );
    const float output_db = meter_db( effect_meter.output );
    const std::array<std::string, 3> labels{ "INPUT", "REDUCTION", "OUTPUT" };
    const std::array<float, 3> values{
      std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ),
      std::clamp( effect_meter.reduction_db / 24.0f, 0.0f, 1.0f ),
      std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ) };
    const std::array<int, 3> readings{
      static_cast<int>( input_db ),
      static_cast<int>( effect_meter.reduction_db ),
      static_cast<int>( output_db ) };
    for ( size_t i = 0; i < labels.size(); ++i ) {
      const float y = 112.0f + i * 27;
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      draw_color( renderer, ThemeColor::Success );
      SDL_FRect fill{ 86, y, 150 * values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      if ( i == 0 ) {
        const float threshold_x =
          86 +
          std::clamp( ( state.sidechain_settings.threshold_db + 60 ) / 66.0f,
                      0.0f, 1.0f ) *
            150;
        draw_color( renderer, ThemeColor::Warning );
        SDL_RenderLine( renderer, threshold_x, y - 2, threshold_x, y + 12 );
      }
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( readings[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, sidechain_editor.editing
                   ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Drive ) {
    line( 4, "Drive" );
    const std::array<std::string, 3> parameters{
      "Drive: " + std::to_string( state.drive_settings.drive ) + "%",
      "Mix: " + std::to_string( state.drive_settings.mix ) + "%",
      "Post gain: " + std::to_string( state.drive_settings.post_gain_db ) +
        " dB" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 38.0f + i * 24,
            std::string( drive_editor.parameter == static_cast<int>( i )
                           ? ( drive_editor.editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    if ( state.show_controls )
      line( 220, drive_editor.editing
                   ? "L/R: Fine  U/D: Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Clipper ) {
    line( 4, "Clipper" );
    const std::array<std::string, 3> parameters{
      "Input gain: " + std::to_string( state.limiter_pre_gain ) + " dB",
      "Ceiling: " + std::to_string( state.clipper_settings.ceiling_db ) +
        " dBFS",
      "Output gain: " + std::to_string( state.clipper_settings.post_gain_db ) +
        " dB" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 28.0f + i * 17,
            std::string( clipper_editor.parameter == static_cast<int>( i )
                           ? ( clipper_editor.editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    const float input_db = meter_db( effect_meter.input );
    const float output_db = meter_db( effect_meter.output );
    const std::array<std::string, 3> labels{ "INPUT", "CLIP", "OUTPUT" };
    const std::array<float, 3> values{
      std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ),
      std::clamp( effect_meter.reduction_db / 24.0f, 0.0f, 1.0f ),
      std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ) };
    const std::array<int, 3> readings{
      static_cast<int>( input_db ),
      static_cast<int>( effect_meter.reduction_db ),
      static_cast<int>( output_db ) };
    for ( size_t i = 0; i < labels.size(); ++i ) {
      const float y = 100.0f + i * 27;
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      draw_color( renderer, ThemeColor::Success );
      SDL_FRect fill{ 86, y, 150 * values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( readings[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, clipper_editor.editing
                   ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Maximizer ) {
    line( 4, "Maximizer" );
    const std::array<std::string, 5> parameters{
      "Threshold: " + std::to_string( state.maximizer_settings.threshold_db ) +
        " dB",
      "Ceiling: " + std::to_string( state.maximizer_settings.ceiling_db ) +
        " dBFS",
      std::string( "Knee: " ) +
        ( state.maximizer_settings.soft_knee ? "Soft" : "Hard" ),
      "Make-up: " + std::to_string( state.maximizer_settings.makeup_gain_db ) +
        " dB",
      "Release: " + std::to_string( state.maximizer_settings.release_ms ) +
        " ms" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 28.0f + i * 17,
            std::string( maximizer_editor.parameter == static_cast<int>( i )
                           ? ( maximizer_editor.editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    const float input_db = meter_db( effect_meter.input );
    const float output_db = meter_db( effect_meter.output );
    const std::array<std::string, 3> labels{ "INPUT", "REDUCTION", "OUTPUT" };
    const std::array<float, 3> values{
      std::clamp( ( input_db + 60 ) / 66, 0.0f, 1.0f ),
      std::clamp( effect_meter.reduction_db / 40.0f, 0.0f, 1.0f ),
      std::clamp( ( output_db + 60 ) / 66, 0.0f, 1.0f ) };
    const std::array<int, 3> readings{
      static_cast<int>( input_db ),
      static_cast<int>( effect_meter.reduction_db ),
      static_cast<int>( output_db ) };
    for ( size_t i = 0; i < labels.size(); ++i ) {
      const float y = 112.0f + i * 27;
      draw_color( renderer, ThemeColor::SurfaceDark );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      draw_color( renderer, ThemeColor::Success );
      SDL_FRect fill{ 86, y, 150 * values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      draw_color( renderer, ThemeColor::Text );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( readings[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, maximizer_editor.editing
                   ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Reverb ) {
    line( 4, "Reverb" );
    const std::array<std::string, 4> parameters{
      "Mix: " + std::to_string( state.reverb_settings.mix ) + "%",
      "Decay: " + std::to_string( state.reverb_settings.decay ) + "%",
      "Size: " + std::to_string( state.reverb_settings.size ) + "%",
      "Tone: " + std::to_string( state.reverb_settings.tone ) + "%" };
    for ( size_t i = 0; i < parameters.size(); ++i )
      line( 38.0f + i * 24,
            std::string( reverb_editor.parameter == static_cast<int>( i )
                           ? ( reverb_editor.editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    if ( state.show_controls )
      line( 220, reverb_editor.editing ? "L/R: 1  U/D: 10  A/B: Done"
                                       : "U/D: Select  A: Edit  B: Back" );
  }
}
