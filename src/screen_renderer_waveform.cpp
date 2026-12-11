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
    draw_color( renderer, ThemeColor::Background, 145 );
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
      draw_color( renderer,
                  index == state.cherry_selected ? ThemeColor::SelectionTint
                                                 : ThemeColor::SelectionMuted,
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
        draw_color( renderer, ThemeColor::Success, 85 );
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
      draw_color( renderer, index == state.chop_marker_selected
                              ? ThemeColor::Warning
                              : ThemeColor::WarningMuted );
      SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
      SDL_RenderDebugText( renderer, std::min( x, 307.0f ), wave_top,
                           std::to_string( index + 1 ).c_str() );
    }
  } else if ( sampler && ( sampler->chop_index() == 0 ||
                           ( navigation.page() == Page::Chop &&
                             state.chop_split_selected ) ) ) {
    draw_color( renderer, ThemeColor::Warning );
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
        draw_color( renderer,
                    selected ? ThemeColor::Selection
                             : ThemeColor::SelectionMuted,
                    current && chop_selection_page ? 110
                    : selected                     ? 50
                                                   : 110 );
        SDL_FRect tint{ left, wave_top - 2, right - left,
                        wave_bottom - wave_top + 4 };
        SDL_RenderFillRect( renderer, &tint );
        draw_color( renderer, ThemeColor::Warning );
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
    draw_color( renderer,
                start ? ThemeColor::Success : ThemeColor::AccentStrong );
    SDL_RenderLine( renderer, x, wave_top, x, wave_bottom );
    SDL_RenderDebugText(
      renderer, start ? std::min( x, 307.0f ) : std::max( 4.0f, x - 8.0f ),
      start ? wave_top : wave_bottom - 8, start ? "S" : "E" );
  };
  if ( !state.cherry_pick ) {
    marker( sound.start(), true );
    marker( sound.end(), false );
  }
  if ( state.cherry_pick ) {
    for ( size_t index = 0; index < state.cherry_regions.size(); ++index ) {
      const auto & region = state.cherry_regions[index];
      for ( size_t boundary = 0; boundary < 2; ++boundary ) {
        const size_t frame = boundary == 0 ? region.first : region.second;
        if ( frame >= display_view.begin() &&
             frame <= display_view.begin() + display_view.length() ) {
          float x =
            4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
                     static_cast<float>( display_view.length() );
          const bool start = boundary == 0;
          const bool selected = index == state.cherry_selected;
          draw_color( renderer, selected ? start ? ThemeColor::Success
                                                 : ThemeColor::AccentStrong
                                         : ThemeColor::WarningMuted );
          SDL_RenderLine( renderer, x, wave_top - 2, x, wave_bottom + 2 );
          if ( selected ) {
            draw_color( renderer, ThemeColor::Text );
            SDL_RenderDebugText( renderer,
                                 start ? std::min( x, 307.0f )
                                       : std::max( 4.0f, x - 8.0f ),
                                 wave_top, start ? "S" : "E" );
          }
        }
      }
    }
    if ( state.cherry_pending ) {
      draw_color( renderer, ThemeColor::SuccessMuted );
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
    draw_color( renderer, ThemeColor::Text );
  }
}

void draw_waveform_playheads( SDL_Renderer * renderer,
                              const WaveformView & display_view,
                              const ScreenState & state ) {
  const float wave_top = 20;
  const float wave_bottom = 114;
  if ( state.boundary_preview )
    return;
  if ( state.sequence.sample_playing || state.cherry_pick ||
       state.lazy_chop_edit ) {
    constexpr ThemeColor colors[] = {
      ThemeColor::TrackA,       ThemeColor::TrackE,     ThemeColor::TrackF,
      ThemeColor::TrackG,       ThemeColor::TrackH,     ThemeColor::TrackB,
      ThemeColor::WarningMuted, ThemeColor::AccentMuted };
    auto draw_playhead = [&]( size_t frame, size_t index ) {
      if ( frame < display_view.begin() ||
           frame > display_view.begin() + display_view.length() )
        return;
      const float x =
        4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
                 static_cast<float>( display_view.length() );
      draw_color( renderer, colors[index % std::size( colors )] );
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
