#include "screen_renderer_pages.h"
#include <algorithm>
#include <iterator>

void draw_waveform_body( SDL_Renderer * renderer, Navigation & navigation,
                         AudioSoundmaker & sound, WaveformView & display_view,
                         SamplerSoundmaker * sampler, const ScreenState & state,
                         const std::vector<float> & peaks,
                         const std::vector<SampleRegion> & chop_preview ) {
  const bool chop_page = navigation.page() == Page::Chop;
  const bool chop_selection_page = navigation.page() == Page::ChopSelection;
  const float wave_top = 20;
  const float wave_bottom = 114;
  const float wave_center = ( wave_top + wave_bottom ) / 2;
  const float wave_amplitude = 45;
  for ( size_t x = 0; x < peaks.size(); ++x ) {
    float peak = std::min( peaks[x], 1.0f );
    SDL_RenderLine( renderer, static_cast<float>( x + 4 ),
                    wave_center - peak * wave_amplitude,
                    static_cast<float>( x + 4 ),
                    wave_center + peak * wave_amplitude );
  }
  if ( !state.cherry_pick && !chop_page ) {
    const size_t visible_begin = display_view.begin();
    const size_t visible_end = visible_begin + display_view.length();
    const size_t selected_begin =
      std::clamp( sound.start(), visible_begin, visible_end );
    const size_t selected_end =
      std::clamp( sound.end(), visible_begin, visible_end );
    auto x_for_frame = [&]( size_t frame ) {
      return 4.0f + 311.0f * static_cast<float>( frame - visible_begin ) /
                      static_cast<float>( display_view.length() );
    };
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    SDL_SetRenderDrawColor( renderer, 0, 0, 0, 145 );
    if ( selected_begin > visible_begin ) {
      SDL_FRect dim{ 4, wave_top - 2, x_for_frame( selected_begin ) - 4,
                     wave_bottom - wave_top + 4 };
      SDL_RenderFillRect( renderer, &dim );
    }
    if ( selected_end < visible_end ) {
      SDL_FRect dim{ x_for_frame( selected_end ), wave_top - 2,
                     315 - x_for_frame( selected_end ),
                     wave_bottom - wave_top + 4 };
      SDL_RenderFillRect( renderer, &dim );
    }
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
  }
  if ( state.cherry_pick ) {
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    for ( size_t index = 0; index < state.cherry_regions.size(); ++index ) {
      const auto & region = state.cherry_regions[index];
      size_t begin = std::max( region.first, display_view.begin() );
      size_t end =
        std::min( region.second, display_view.begin() + display_view.length() );
      if ( begin >= end )
        continue;
      float x = 4.0f + 311.0f *
                         static_cast<float>( begin - display_view.begin() ) /
                         static_cast<float>( display_view.length() );
      float right = 4.0f + 311.0f *
                             static_cast<float>( end - display_view.begin() ) /
                             static_cast<float>( display_view.length() );
      SDL_SetRenderDrawColor( renderer,
                              index == state.cherry_selected ? 255 : 90,
                              index == state.cherry_selected ? 190 : 180, 55,
                              index == state.cherry_selected ? 90 : 45 );
      SDL_FRect tint{ x, wave_top - 2, right - x, wave_bottom - wave_top + 4 };
      SDL_RenderFillRect( renderer, &tint );
    }
    if ( state.cherry_pending ) {
      const size_t begin =
        std::max( std::min( state.cherry_start, state.cherry_position ),
                  display_view.begin() );
      const size_t end =
        std::min( std::max( state.cherry_start, state.cherry_position ),
                  display_view.begin() + display_view.length() );
      if ( begin < end ) {
        float x = 4.0f + 311.0f *
                           static_cast<float>( begin - display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        float right =
          4.0f + 311.0f * static_cast<float>( end - display_view.begin() ) /
                   static_cast<float>( display_view.length() );
        SDL_SetRenderDrawColor( renderer, 70, 245, 125, 85 );
        SDL_FRect tint{ x, wave_top - 2, right - x,
                        wave_bottom - wave_top + 4 };
        SDL_RenderFillRect( renderer, &tint );
      }
    }
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
  }
  if ( state.lazy_chop_edit ||
       ( navigation.page() == Page::Chop && state.chop_mode == ChopMode::Lazy &&
         !state.chop_markers.empty() ) ) {
    for ( size_t index = 0; index < state.chop_markers.size(); ++index ) {
      const size_t frame = state.chop_markers[index];
      if ( frame < display_view.begin() ||
           frame > display_view.begin() + display_view.length() )
        continue;
      const float x =
        4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
                 static_cast<float>( display_view.length() );
      SDL_SetRenderDrawColor(
        renderer, 255, index == state.chop_marker_selected ? 245 : 205,
        index == state.chop_marker_selected ? 120 : 55, 255 );
      SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
      SDL_RenderDebugText( renderer, std::min( x, 307.0f ), wave_top,
                           std::to_string( index + 1 ).c_str() );
    }
  } else if ( sampler && sampler->chop_index() == 0 ) {
    SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
    const auto & chops =
      navigation.page() == Page::Chop && state.chop_mode != ChopMode::Lazy
        ? chop_preview
        : sampler->chops();
    const bool show_selection =
      chop_selection_page || ( navigation.page() == Page::Soundmaker &&
                               state.selected_chop_count > 0 );
    if ( show_selection )
      SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    for ( size_t index = 0; index < chops.size(); ++index ) {
      const auto & chop = chops[index];
      const bool selected =
        index < state.chop_selection.size() && state.chop_selection[index];
      const bool current = index == state.chop_selection_index;
      if ( show_selection &&
           ( chop_selection_page ? selected || current : selected ) ) {
        const float left =
          4.0f +
          311.0f *
            static_cast<float>( std::max( chop.first, display_view.begin() ) -
                                display_view.begin() ) /
            static_cast<float>( display_view.length() );
        const float right =
          4.0f + 311.0f *
                   static_cast<float>(
                     std::min( chop.second,
                               display_view.begin() + display_view.length() ) -
                     display_view.begin() ) /
                   static_cast<float>( display_view.length() );
        SDL_SetRenderDrawColor( renderer, selected ? 60 : 255,
                                selected ? 180 : 190, selected ? 255 : 70,
                                current && chop_selection_page ? 110
                                : selected                     ? 50
                                                               : 110 );
        SDL_FRect tint{ left, wave_top - 2, right - left,
                        wave_bottom - wave_top + 4 };
        SDL_RenderFillRect( renderer, &tint );
        SDL_SetRenderDrawColor( renderer, 255, 210, 70, 255 );
      }
      for ( size_t frame : { chop.first, chop.second } ) {
        if ( frame < display_view.begin() ||
             frame > display_view.begin() + display_view.length() )
          continue;
        float x = 4.0f + 311.0f *
                           static_cast<float>( frame - display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
      }
    }
    if ( show_selection )
      SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
  }
  auto marker = [&]( size_t frame, bool start ) {
    if ( frame < display_view.begin() ||
         frame > display_view.begin() + display_view.length() )
      return;
    float x = 4.0f + 311.0f *
                       static_cast<float>( frame - display_view.begin() ) /
                       static_cast<float>( display_view.length() );
    SDL_SetRenderDrawColor( renderer, start ? 80 : 255, start ? 240 : 120,
                            start ? 120 : 100, 255 );
    SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
    SDL_RenderDebugText(
      renderer, start ? std::min( x, 307.0f ) : std::max( 4.0f, x - 8.0f ),
      start ? wave_top : wave_bottom - 8, start ? "S" : "E" );
  };
  marker( sound.start(), true );
  marker( sound.end(), false );
  if ( state.cherry_pick ) {
    for ( size_t index = 0; index < state.cherry_regions.size(); ++index ) {
      const auto & region = state.cherry_regions[index];
      SDL_SetRenderDrawColor(
        renderer, index == state.cherry_selected ? 255 : 220,
        index == state.cherry_selected ? 230 : 160, 60, 255 );
      for ( size_t frame : { region.first, region.second } )
        if ( frame >= display_view.begin() &&
             frame <= display_view.begin() + display_view.length() ) {
          float x =
            4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
                     static_cast<float>( display_view.length() );
          SDL_RenderLine( renderer, x, wave_top - 2, x, wave_bottom + 2 );
        }
    }
    if ( state.cherry_pending ) {
      SDL_SetRenderDrawColor( renderer, 80, 240, 120, 255 );
      if ( state.cherry_start >= display_view.begin() &&
           state.cherry_start <=
             display_view.begin() + display_view.length() ) {
        float x = 4.0f + 311.0f *
                           static_cast<float>( state.cherry_start -
                                               display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        SDL_RenderLine( renderer, x, wave_top - 2, x, wave_bottom + 2 );
        SDL_RenderDebugText( renderer, std::min( x, 294.0f ), wave_top,
                             "START" );
      }
    }
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
  }
}

void draw_waveform_playheads( SDL_Renderer * renderer,
                              const WaveformView & display_view,
                              const ScreenState & state ) {
  const float wave_top = 20;
  const float wave_bottom = 114;
  if ( state.sequence.sample_playing || state.cherry_pick ||
       state.lazy_chop_edit ) {
    constexpr SDL_Color colors[] = {
      { 100, 200, 255, 255 }, { 255, 170, 80, 255 },  { 220, 120, 255, 255 },
      { 100, 240, 160, 255 }, { 255, 110, 130, 255 }, { 100, 230, 230, 255 },
      { 255, 230, 100, 255 }, { 190, 190, 255, 255 } };
    auto draw_playhead = [&]( size_t frame, size_t index ) {
      if ( frame < display_view.begin() ||
           frame > display_view.begin() + display_view.length() )
        return;
      const float x =
        4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
                 static_cast<float>( display_view.length() );
      const auto & color = colors[index % std::size( colors )];
      SDL_SetRenderDrawColor( renderer, color.r, color.g, color.b, color.a );
      SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
    };
    if ( state.sequence.sample_playing && !state.cherry_pick &&
         !state.lazy_chop_edit ) {
      for ( size_t index = 0; index < state.sequence.sample_positions.size();
            ++index )
        draw_playhead( state.sequence.sample_positions[index], index );
    } else {
      draw_playhead( state.sequence.sample_position, 0 );
    }
  }
}
