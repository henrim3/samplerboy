#include "screen_renderer_pages.h"
#include <algorithm>
#include <cmath>

static float meter_db( float level ) {
  return level > 0 ? std::max( -60.0f, 20.0f * std::log10( level ) ) : -60.0f;
}

void draw_mixer_screens( SDL_Renderer * renderer, Navigation & navigation,
                         const ScreenState & state,
                         const MixerLevels & meter_levels,
                         const EffectMeters & effect_meter ) {
  auto line = [&]( float y, const std::string & text ) {
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  if ( navigation.page() == Page::EffectsMixer ) {
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    line( 4,
          state.has_soundmaker ? "Mixer: " + state.soundmaker_name : "Mixer" );
    auto draw_meter = [&]( float x, float value ) {
      float db = value > 0 ? 20.0f * std::log10( value ) : -60.0f;
      float level = std::clamp( ( db + 60.0f ) / 60.0f, 0.0f, 1.0f );
      SDL_FRect background{ x, 55, 16, 120 };
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_RenderFillRect( renderer, &background );
      for ( int segment = 0; segment < 20; ++segment ) {
        if ( level * 20 <= segment )
          break;
        SDL_SetRenderDrawColor( renderer,
                                segment >= 18   ? 235
                                : segment >= 15 ? 230
                                                : 70,
                                segment >= 18   ? 80
                                : segment >= 15 ? 200
                                                : 195,
                                65, 255 );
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
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, x, 24, label.c_str() );
      if ( state.has_soundmaker && state.routed_track == i ) {
        SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
        SDL_RenderDebugText( renderer, x, 38, "ROUTE" );
      }
      draw_meter( x, state.track_levels[i].track_left );
      draw_meter( x + 19, state.track_levels[i].track_right );
    }
    float master_x = 4.0f + static_cast<float>( last_track - first_track ) * 61;
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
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
    const bool muted =
      master ? state.master_muted
             : state.track_mutes[static_cast<size_t>( state.mixer_item )];
    const bool solo =
      !master && state.track_solos[static_cast<size_t>( state.mixer_item )];
    const std::string marker = state.mixer_control == 0 ? "> " : "  ";
    line( 184, marker + "Gain: " + std::to_string( gain ) + " dB" +
                 ( state.mixer_editing ? " *" : "" ) );
    line( 198, std::string( state.mixer_control == 1 ? "> " : "  " ) +
                 "Mute: " + ( muted ? "On" : "Off" ) );
    line( 212, std::string( state.mixer_control == 2 ? "> " : "  " ) +
                 "Solo: " +
                 ( master ? "N/A"
                   : solo ? "On"
                          : "Off" ) );
    if ( state.show_controls )
      line( 228, state.mixer_editing
                   ? "L/R: 1 dB  U/D: 10 dB  A/B: Done"
                   : "U/D: Control  L/R: Bus  A: Edit  X: Effects" );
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
      const char * name = effects[slot] == Effect::Limiter      ? "Limiter"
                          : effects[slot] == Effect::Compressor ? "Compressor"
                          : effects[slot] == Effect::Equalizer  ? "3-Band EQ"
                          : effects[slot] == Effect::Sidechain  ? "Sidechain"
                          : effects[slot] == Effect::Drive      ? "Drive"
                          : effects[slot] == Effect::Clipper    ? "Clipper"
                                                                : "Empty";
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
    line( 88, std::string( state.effect_option == 0 ? "> " : "  " ) + "None" );
    line( 108,
          std::string( state.effect_option == 1 ? "> " : "  " ) + "Limiter" );
    line( 128, std::string( state.effect_option == 2 ? "> " : "  " ) +
                 "Compressor" );
    line( 148,
          std::string( state.effect_option == 3 ? "> " : "  " ) + "3-Band EQ" );
    line( 168,
          std::string( state.effect_option == 4 ? "> " : "  " ) + "Sidechain" );
    line( 188,
          std::string( state.effect_option == 5 ? "> " : "  " ) + "Drive" );
    line( 208,
          std::string( state.effect_option == 6 ? "> " : "  " ) + "Clipper" );
    if ( state.show_controls )
      line( 220, "Up/Down: Choose  A: Add  B: Back" );
  } else if ( navigation.page() == Page::Limiter ) {
    line( 4, "Limiter" );
    line( 32, std::string( state.limiter_editing ? "* " : "> " ) +
                "Pre-gain: " + std::to_string( state.limiter_pre_gain ) +
                " dB" );
    auto meter = [&]( float x, const char * label, float value, float max_value,
                      const std::string & reading ) {
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ x, 82, 64, 104 };
      SDL_RenderFillRect( renderer, &background );
      const float height = std::clamp( value / max_value, 0.0f, 1.0f ) * 100;
      SDL_SetRenderDrawColor( renderer, 80, 220, 125, 255 );
      SDL_FRect fill{ x + 3, 183 - height, 58, height };
      SDL_RenderFillRect( renderer, &fill );
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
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
      line( 220, state.limiter_editing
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
            std::string( state.compressor_parameter == static_cast<int>( i )
                           ? ( state.compressor_editing ? "* " : "> " )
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
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      SDL_SetRenderDrawColor( renderer, 80, 220, 125, 255 );
      SDL_FRect fill{ 86, y, 150 * meter_values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      if ( i == 0 ) {
        const float threshold_x =
          86 +
          std::clamp( ( state.compressor_settings.threshold_db + 60 ) / 66.0f,
                      0.0f, 1.0f ) *
            150;
        SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
        SDL_RenderLine( renderer, threshold_x, y - 2, threshold_x, y + 12 );
      }
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( meter_db[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, state.compressor_editing
                   ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  } else if ( navigation.page() == Page::Equalizer ) {
    line( 4, "3-Band Equalizer" );
    const int values[]{ state.equalizer_settings.low_db,
                        state.equalizer_settings.mid_db,
                        state.equalizer_settings.high_db };
    const int frequencies[]{ state.equalizer_settings.low_hz,
                             state.equalizer_settings.mid_hz,
                             state.equalizer_settings.high_hz };
    const char * labels[]{ "LOW", "MID", "HIGH" };
    for ( int band = 0; band < 3; ++band ) {
      const float y = 48.0f + band * 58;
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText(
        renderer, 12, y,
        ( std::string( state.equalizer_band == band
                         ? ( state.equalizer_editing ? "* " : "> " )
                         : "  " ) +
          labels[band] )
          .c_str() );
      SDL_RenderDebugText( renderer, 184, y,
                           ( std::string( values[band] > 0 ? "+" : "" ) +
                             std::to_string( values[band] ) + " dB  " +
                             std::to_string( frequencies[band] ) + " Hz" )
                             .c_str() );
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ 18, y + 14, 284, 8 };
      SDL_RenderFillRect( renderer, &background );
      SDL_SetRenderDrawColor( renderer, 100, 110, 125, 255 );
      SDL_RenderLine( renderer, 160, y + 12, 160, y + 24 );
      SDL_SetRenderDrawColor( renderer, values[band] < 0 ? 95 : 80,
                              values[band] < 0 ? 160 : 220,
                              values[band] < 0 ? 245 : 125, 255 );
      const float width = std::abs( values[band] ) * ( 142.0f / 12.0f );
      SDL_FRect fill{ values[band] < 0 ? 160 - width : 160, y + 14, width, 8 };
      SDL_RenderFillRect( renderer, &fill );
      SDL_SetRenderDrawColor( renderer, 80, 88, 100, 255 );
      SDL_FRect frequency_axis{ 18, y + 31, 284, 3 };
      SDL_RenderFillRect( renderer, &frequency_axis );
      const float position =
        std::log( frequencies[band] / 20.0f ) / std::log( 20000.0f / 20.0f );
      const float x = 18 + position * 284;
      SDL_SetRenderDrawColor( renderer, 100, 200, 255, 255 );
      SDL_RenderLine( renderer, x, y + 27, x, y + 37 );
    }
    if ( state.show_controls )
      line( 220, state.equalizer_editing
                   ? "L/R: Gain  U/D: Frequency  A: Done  B: Back"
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
            std::string( state.sidechain_parameter == static_cast<int>( i )
                           ? ( state.sidechain_editing ? "* " : "> " )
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
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      SDL_SetRenderDrawColor( renderer, 80, 220, 125, 255 );
      SDL_FRect fill{ 86, y, 150 * values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      if ( i == 0 ) {
        const float threshold_x =
          86 +
          std::clamp( ( state.sidechain_settings.threshold_db + 60 ) / 66.0f,
                      0.0f, 1.0f ) *
            150;
        SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
        SDL_RenderLine( renderer, threshold_x, y - 2, threshold_x, y + 12 );
      }
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( readings[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, state.sidechain_editing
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
            std::string( state.drive_parameter == static_cast<int>( i )
                           ? ( state.drive_editing ? "* " : "> " )
                           : "  " ) +
              parameters[i] );
    if ( state.show_controls )
      line( 220, state.drive_editing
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
            std::string( state.clipper_parameter == static_cast<int>( i )
                           ? ( state.clipper_editing ? "* " : "> " )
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
      SDL_SetRenderDrawColor( renderer, 45, 50, 58, 255 );
      SDL_FRect background{ 86, y, 150, 10 };
      SDL_RenderFillRect( renderer, &background );
      SDL_SetRenderDrawColor( renderer, 80, 220, 125, 255 );
      SDL_FRect fill{ 86, y, 150 * values[i], 10 };
      SDL_RenderFillRect( renderer, &fill );
      SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
      SDL_RenderDebugText( renderer, 4, y, labels[i].c_str() );
      SDL_RenderDebugText( renderer, 246, y,
                           ( std::to_string( readings[i] ) + " dB" ).c_str() );
    }
    if ( state.show_controls )
      line( 220, state.clipper_editing
                   ? "L/R Fine  U/D Coarse  A: Done  B: Back"
                   : "U/D: Parameter  A: Edit  B: Effects" );
  }
}
