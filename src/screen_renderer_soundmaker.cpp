#include "screen_renderer_pages.h"
#include <algorithm>
#include <iterator>

void draw_soundmaker_screens( SDL_Renderer * renderer, Navigation & navigation,
                              AudioSoundmaker & sound,
                              WaveformView & display_view,
                              SamplerSoundmaker * sampler,
                              const ScreenState & state,
                              const std::vector<float> & peaks,
                              const std::vector<SampleRegion> & chop_preview ) {
  auto line = [&]( float y, const std::string & text ) {
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  auto menu_box = [&]( float y, float height ) {
    SDL_FRect box{ 0, y, 320, height };
    SDL_SetRenderDrawColor( renderer, 50, 60, 75, 255 );
    SDL_RenderFillRect( renderer, &box );
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
  };
  auto chop_selection_lines = [&] {
    std::vector<std::string> lines;
    if ( !sampler || state.chop_selection.empty() )
      return lines;
    if ( state.selected_chop_count == sampler->chop_count() )
      return std::vector<std::string>{ "All chops selected (" +
                                       std::to_string( sampler->chop_count() ) +
                                       ")" };
    if ( !state.selected_chop_count )
      return std::vector<std::string>{ "Selected: none" };
    std::string current = "Selected: ";
    for ( size_t i = 0; i < state.chop_selection.size(); ++i ) {
      if ( !state.chop_selection[i] )
        continue;
      const std::string number = std::to_string( i + 1 );
      const std::string token =
        current == "Selected: " ? number : ", " + number;
      if ( current.size() + token.size() > 39 ) {
        lines.push_back( std::move( current ) );
        current = number;
      } else {
        current += token;
      }
    }
    if ( !current.empty() )
      lines.push_back( std::move( current ) );
    return lines;
  };

  const bool chop_page = navigation.page() == Page::Chop;
  const bool chop_selection_page = navigation.page() == Page::ChopSelection;
  const bool stretch_page = navigation.page() == Page::TimeStretch;
  line( 4,
        state.has_soundmaker
          ? ( stretch_page
                ? ( state.batch_chop_stretch
                      ? "Batch Time Stretch  " + state.soundmaker_name
                      : std::string( "Time Stretch" ) +
                          ( sampler && sampler->chop_index()
                              ? sampler->main_stretch_active() ? " (Main)  "
                                                               : " (Chop)  "
                              : "  " ) +
                          state.soundmaker_name )
              : chop_selection_page ? "Select Chops  " + state.soundmaker_name
              : chop_page           ? "Chop  " + state.soundmaker_name
              : sampler && sampler->chop_index()
                ? state.soundmaker_name + " (" +
                    std::to_string( sampler->chop_index() ) + "/" +
                    std::to_string( sampler->chop_count() ) + ")"
              : state.multisampler
                ? state.soundmaker_name + " (" +
                    std::to_string( state.sample_index ) + "/" +
                    std::to_string( state.sample_count ) + ")"
                : state.soundmaker_name )
          : ( stretch_page ? "Time Stretch  No soundmaker"
              : chop_page  ? "Chop  No sampler"
                           : "No soundmaker" ) );
  if ( sampler && !chop_page ) {
    std::string group_status =
      state.group_edit
        ? "GROUP EDIT " + std::to_string( state.sampler_group_size )
        : ( state.sampler_group
              ? "Group " + std::to_string( state.sampler_group ) + " (" +
                  std::to_string( state.sampler_group_size ) + ")"
              : "Unassigned" );
    if ( state.show_controls )
      group_status += state.group_edit ? "  Y: Single" : "  Y: Group";
    line( 16, group_status );
  }
  if ( sound.frames() ) {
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
        size_t end = std::min( region.second,
                               display_view.begin() + display_view.length() );
        if ( begin >= end )
          continue;
        float x = 4.0f + 311.0f *
                           static_cast<float>( begin - display_view.begin() ) /
                           static_cast<float>( display_view.length() );
        float right =
          4.0f + 311.0f * static_cast<float>( end - display_view.begin() ) /
                   static_cast<float>( display_view.length() );
        SDL_SetRenderDrawColor( renderer,
                                index == state.cherry_selected ? 255 : 90,
                                index == state.cherry_selected ? 190 : 180, 55,
                                index == state.cherry_selected ? 90 : 45 );
        SDL_FRect tint{ x, wave_top - 2, right - x,
                        wave_bottom - wave_top + 4 };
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
          float x =
            4.0f + 311.0f * static_cast<float>( begin - display_view.begin() ) /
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
    if ( state.lazy_chop_edit || ( navigation.page() == Page::Chop &&
                                   state.chop_mode == ChopMode::Lazy &&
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
                       std::min( chop.second, display_view.begin() +
                                                display_view.length() ) -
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
          float x =
            4.0f + 311.0f * static_cast<float>( frame - display_view.begin() ) /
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
              4.0f + 311.0f *
                       static_cast<float>( frame - display_view.begin() ) /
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
      if ( state.cherry_menu ) {
        menu_box( 96, 136 );
        line( 102, "Cherry Pick" );
        const bool has_regions = !state.cherry_regions.empty();
        const auto & region = has_regions
                                ? state.cherry_regions[state.cherry_selected]
                                : std::pair<size_t, size_t>{ 0, 0 };
        const std::string labels[] = {
          "Region: " + ( has_regions
                           ? std::to_string( state.cherry_selected + 1 ) + "/" +
                               std::to_string( state.cherry_regions.size() )
                           : std::string( "0/0" ) ),
          "Start: " + ( has_regions ? std::to_string( region.first ) : "-" ),
          "End: " + ( has_regions ? std::to_string( region.second ) : "-" ),
          "Delete region",
          std::string( "Output: " ) +
            ( state.cherry_create_chops
                ? ( state.cherry_chops_available ? "Current Sampler"
                                                 : "Needs Main Sampler" )
                : "Grouped Samplers" ),
          !has_regions ? "No regions to create"
          : state.cherry_create_chops
            ? ( state.cherry_chops_available ? "Apply Chops"
                                             : "Chops need Sampler" )
            : "Create Samplers",
          "Exit Cherry Pick" };
        for ( size_t row = 0; row < std::size( labels ); ++row )
          line( 120.0f + row * 14,
                std::string( row == state.cherry_menu_item
                               ? ( state.cherry_menu_editing ? "* " : "> " )
                               : "  " ) +
                  labels[row] );
        if ( state.show_controls )
          line( 218, state.cherry_menu_editing
                       ? ( state.cherry_menu_item == 4
                             ? "L/R: Change  A/B: Done"
                             : "L/R: Fine  U/D: Coarse  A/B: Done" )
                     : state.cherry_menu_item == 3
                       ? "A: Delete  Up/Down: Select  B: Back"
                       : "Up/Down: Select  A: Edit  B: Back" );
      } else {
        line( 126, "CHERRY PICK  " +
                     std::to_string( state.cherry_regions.size() ) +
                     " regions" );
      }
      if ( !state.cherry_menu && state.show_controls ) {
        line( 146, state.cherry_pending ? "START SET  A: End  B: Stop"
                                        : "A: Mark  X: Play/Pause" );
        line( 162, "L/R: Seek  Up/Down: Fast seek" );
        line( 178, "R2+L/R: Select" );
        line( 194, "Select: Region menu" );
        line( 210, "B: Stop  Select: Menu" );
      }
      if ( state.cherry_exit ) {
        menu_box( 78, 52 );
        line( 88, "Exit Cherry Pick?" );
        if ( state.show_controls )
          line( 106, "A: Exit   B: Continue" );
      }
    }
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
    SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
    if ( !state.cherry_pick ) {
      if ( chop_selection_page ) {
        const size_t index = state.chop_selection_index;
        line( 146, "Chop: " + std::to_string( index + 1 ) + "/" +
                     std::to_string( sampler ? sampler->chop_count() : 0 ) +
                     ( index < state.chop_selection.size() &&
                           state.chop_selection[index]
                         ? "  Selected"
                         : "  Not selected" ) );
        const auto selected_lines = chop_selection_lines();
        for ( size_t row = 0;
              row < std::min<size_t>( 3, selected_lines.size() ); ++row )
          line( 162 + row * 16, selected_lines[row] );
        if ( selected_lines.size() > 3 )
          line( 194, selected_lines[2].substr( 0, 35 ) + " ..." );
        if ( state.show_controls ) {
          line( 204, "A: Toggle  Y: All/Clear  Select: Options" );
          line( 220, "L/R: Chop  B: Keep selection" );
        }
      } else if ( stretch_page ) {
        const char * modes[] = { "Off", "Percentage", "Beats" };
        const char * algorithms[] = { "Varispeed", "WSOLA", "OLA" };
        line( 126, state.sample_filename.empty() ? "Embedded audio"
                                                 : state.sample_filename );
        const char * cursor = state.menu_editing ? "* " : "> ";
        const StretchMode stretch_mode = state.batch_chop_stretch
                                           ? state.batch_stretch_mode
                                           : sound.stretch_mode();
        const auto mode_value = state.batch_mode_mixed             ? "Mixed"
                                : stretch_mode == StretchMode::Off ? modes[0]
                                : stretch_mode == StretchMode::Percent
                                  ? modes[1]
                                  : modes[2];
        const int algorithm_value = static_cast<int>(
          state.batch_chop_stretch ? state.batch_stretch_algorithm
                                   : sound.stretch_algorithm() );
        const int percent_value = state.batch_chop_stretch
                                    ? state.batch_stretch_percent
                                    : sound.stretch_percent();
        const int beats_value = state.batch_chop_stretch
                                  ? state.batch_stretch_beats
                                  : sound.stretch_beats();
        const char * stretch_type = stretch_mode == StretchMode::Off ? modes[0]
                                    : stretch_mode == StretchMode::Percent
                                      ? modes[1]
                                      : modes[2];
        line( 146, std::string( state.menu_item == 0 ? cursor : "  " ) +
                     "Mode: " +
                     ( state.batch_chop_stretch ? mode_value : stretch_type ) );
        line( 162,
              std::string( state.menu_item == 1 ? cursor : "  " ) +
                "Algorithm: " +
                ( state.batch_algorithm_mixed ? "Mixed"
                                              : algorithms[algorithm_value] ) );
        if ( stretch_mode == StretchMode::Beats ) {
          line( 178, std::string( state.menu_item == 2 ? cursor : "  " ) +
                       "Bars: " +
                       ( state.batch_beats_mixed
                           ? "Mixed"
                           : std::to_string( beats_value / 4 ) ) );
          line( 194, std::string( state.menu_item == 3 ? cursor : "  " ) +
                       "Beats: " +
                       ( state.batch_beats_mixed
                           ? "Mixed"
                           : std::to_string( beats_value % 4 ) ) );
        } else {
          line( 178, std::string( state.menu_item == 2 ? cursor : "  " ) +
                       "Duration: " +
                       ( state.batch_percent_mixed ? "Mixed"
                         : stretch_mode == StretchMode::Percent
                           ? std::to_string( percent_value ) + "%"
                           : "Off" ) );
        }
        if ( state.batch_chop_stretch ) {
          const int apply_item = stretch_mode == StretchMode::Beats ? 4 : 3;
          line( 210,
                std::string( state.menu_item == apply_item ? cursor : "  " ) +
                  "Apply to " + std::to_string( state.selected_chop_count ) +
                  " chops" );
        }
        if ( state.show_controls ) {
          if ( !state.batch_chop_stretch )
            line( 204, "X: Preview  B: Soundmaker" );
          line( 220, state.batch_chop_stretch
                       ? ( state.menu_editing ? "A: Done  Arrows: Adjust"
                                              : "A: Edit/Apply  B: Cancel" )
                     : state.menu_editing
                       ? ( stretch_mode == StretchMode::Beats
                             ? "A: Done  Arrows: Adjust"
                             : "A: Done  L/R: Fine  Up/Down: Coarse" )
                       : "A: Edit  Up/Down: Select" );
        }
      } else if ( chop_page ) {
        line( 126, state.sample_filename.empty() ? "Embedded audio"
                                                 : state.sample_filename );
        if ( sampler ) {
          const char * modes[] = { "Lazy", "Equal", "Transient" };
          if ( state.lazy_chop_edit ) {
            const bool selected =
              state.chop_marker_selected < state.chop_markers.size();
            if ( state.lazy_chop_menu ) {
              menu_box( 96, 62 );
              line( 102, "Lazy Chop" );
              line(
                118,
                std::string( state.lazy_chop_menu_item == 0
                               ? ( state.lazy_chop_menu_editing ? "* " : "> " )
                               : "  " ) +
                  "Chop: " + std::to_string( state.chop_marker_selected + 1 ) +
                  "/" + std::to_string( state.chop_markers.size() ) );
              line( 134, std::string(
                           state.lazy_chop_menu_item == 1
                             ? ( state.lazy_chop_menu_editing ? "* " : "> " )
                             : "  " ) +
                           "Start: " + std::to_string( state.chop_cursor ) );
              if ( state.show_controls )
                line( 150, state.lazy_chop_menu_editing
                             ? "L/R: Fine  U/D: Coarse  A/B: Done"
                             : "Up/Down: Select  A: Edit  B: Back" );
            } else {
              line( 146, "Lazy chops: " +
                           std::to_string( state.chop_markers.size() ) );
              line( 162, selected
                           ? "Selected chop " +
                               std::to_string( state.chop_marker_selected + 1 )
                           : "New chop " + std::to_string(
                                             state.chop_markers.size() + 1 ) );
              if ( state.show_controls )
                line( 178, "A: Add  Select: Choose Chop/Start" );
            }
          } else {
            const char * cursor = state.menu_editing ? "* " : "> ";
            line( 146,
                  std::string( state.menu_item == 0 ? cursor : "  " ) +
                    "Method: " + modes[static_cast<int>( state.chop_mode )] );
            if ( state.chop_mode == ChopMode::Lazy ) {
              line( 162, std::string( state.menu_item == 1 ? "> " : "  " ) +
                           ( state.chop_markers.empty() &&
                                 !( sampler && sampler->chop_count() > 1 )
                               ? "Start Lazy chop"
                               : "Edit Lazy chops" ) );
              if ( state.chop_markers.empty() ) {
                if ( state.show_controls )
                  line( 178, "A: Mark boundaries as you listen" );
              } else
                line( 178, std::string( state.menu_item == 2 ? "> " : "  " ) +
                             "Apply chops" );
            } else {
              line( 162, std::string( state.menu_item == 1 ? cursor : "  " ) +
                           "Regions: " + std::to_string( state.chop_count ) );
              line( 178, std::string( state.menu_item == 2 ? "> " : "  " ) +
                           "Apply chops" );
            }
            if ( state.chop_mode == ChopMode::Lazy )
              line( 194, state.chop_markers.empty()
                           ? ( sampler->chop_count()
                                 ? std::to_string( sampler->chop_count() ) +
                                     " current chops"
                                 : "Mark as you listen" )
                           : "Draft: " +
                               std::to_string( state.chop_markers.size() + 1 ) +
                               " chops; not applied" );
            else
              line( 194,
                    chop_preview.empty()
                      ? "Preview: no valid regions"
                      : "Preview: " + std::to_string( chop_preview.size() ) +
                          " chops on waveform" );
          }
        } else
          line( 146, "Chop requires a Sampler" );
        if ( state.show_controls ) {
          if ( state.lazy_chop_edit ) {
            if ( state.lazy_chop_menu ) {
              if ( state.show_controls )
                line( 220, "Select: Close" );
            } else if ( state.show_controls ) {
              line( 204, "X: Play  L/R: Seek  L1/L2: Zoom" );
              line( 220, "Up/Dn Fast  R2+X Del  B Done" );
            }
          } else {
            line( 204, "Select: Options  X: Preview" );
            line( 220, state.menu_editing ? "A/B: Done  Left/Right: Change"
                       : state.chop_mode == ChopMode::Lazy
                         ? state.menu_item == 2
                             ? "Up/Down: Select  A: Apply  B: Back"
                             : "Up/Down: Select  A: Edit  B: Back"
                       : state.menu_item == 2
                         ? "Up/Down: Select  A: Apply"
                         : "Up/Down: Select  A: Edit  B: Back" );
          }
        }
      } else {
        const bool range_locked = state.group_edit && sampler;
        line( 122, state.sample_filename.empty() ? "Embedded audio"
                                                 : state.sample_filename );
        if ( range_locked )
          SDL_SetRenderDrawColor( renderer, 125, 130, 140, 255 );
        auto row = [&]( int index, const std::string & value ) {
          line( 134 + index * 12,
                std::string( state.item == index
                               ? ( state.editing ? "* " : "> " )
                               : "  " ) +
                  value );
        };
        row( 0, "Start: " + std::to_string( sound.start() ) +
                  ( range_locked ? " (single only)" : "" ) );
        row( 1, "End: " + std::to_string( sound.end() ) +
                  ( range_locked ? " (single only)" : "" ) );
        if ( range_locked )
          SDL_SetRenderDrawColor( renderer, 255, 255, 255, 255 );
        row( 2,
             std::string( "Mode: " ) +
               ( state.selected_chop_settings && state.selected_chop_gate_mixed
                   ? "Mixed"
                 : state.selected_chop_settings
                   ? state.selected_chop_gated ? "Gated" : "One shot"
                 : sound.gated() ? "Gated"
                                 : "One shot" ) );
        const bool editing_chop = sampler && sampler->chop_index() != 0;
        const std::string pitch_label =
          state.selected_chop_settings || editing_chop ? "Pitch offset: "
          : sampler && sampler->chop_count()           ? "Pitch (all chops): "
                                                       : "Pitch: ";
        const int pitch_value =
          editing_chop ? sound.pitch() - sampler->main_pitch() : sound.pitch();
        row( 3,
             pitch_label +
               ( state.selected_chop_settings && state.selected_chop_pitch_mixed
                   ? std::string( "Mixed" )
                   : std::to_string( state.selected_chop_settings
                                       ? state.selected_chop_pitch
                                       : pitch_value ) +
                       " semitones" ) );
        row( 4, "Attack: " +
                  ( state.selected_chop_settings &&
                        state.selected_chop_attack_mixed
                      ? std::string( "Mixed" )
                      : std::to_string( state.selected_chop_settings
                                          ? state.selected_chop_attack_ms
                                          : state.attack_ms ) +
                          " ms" ) );
        row( 5, "Release: " +
                  ( state.selected_chop_settings &&
                        state.selected_chop_release_mixed
                      ? std::string( "Mixed" )
                      : std::to_string( state.selected_chop_settings
                                          ? state.selected_chop_release_ms
                                          : state.release_ms ) +
                          " ms" ) );
        row( 6, "Gain: " + ( state.selected_chop_settings &&
                                 state.selected_chop_gain_mixed
                               ? std::string( "Mixed" )
                               : std::to_string( state.selected_chop_settings
                                                   ? state.selected_chop_gain_db
                                                   : state.gain_db ) +
                                   " dB" ) );
        if ( sampler && sampler->chop_index() == 0 &&
             state.selected_chop_count ) {
          const auto selected_lines = chop_selection_lines();
          if ( !selected_lines.empty() )
            line( 216, selected_lines.front() +
                         ( selected_lines.size() > 1 ? " ..." : "" ) );
        }
        if ( state.show_controls )
          line( 230, state.editing && ( state.item == 4 || state.item == 5 ||
                                        state.item == 6 )
                       ? "A/B: Done  L/R: Fine  U/D: Coarse"
                     : sampler ? "A: Edit  X: Play  Y: Group"
                               : "A: Edit  X: Play/Pause" );
      }
    }
  } else {
    line( 120, chop_page ? "Load a Sampler in File Explorer"
                         : "Load audio in File Explorer" );
  }
  SDL_RenderDebugText( renderer, 284, 220,
                       state.sequence.playing ? "PLAY" : "STOP" );
}
