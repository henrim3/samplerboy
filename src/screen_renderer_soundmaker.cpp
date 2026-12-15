#include "chop_grid_layout.h"
#include "screen_renderer_pages.h"
#include <algorithm>
#include <iterator>

namespace {
void draw_grid_waveform( SDL_Renderer * renderer, const SDL_FRect & tile,
                         const ComboWaveformThumbnail * waveform,
                         bool playing ) {
  const float left = tile.x + 2;
  const float width = std::max( 1.0f, tile.w - 4 );
  const float center = tile.y + 13;
  draw_color( renderer, ThemeColor::SurfaceDark );
  SDL_RenderLine( renderer, left, center, left + width, center );
  if ( !waveform )
    return;
  draw_color( renderer,
              playing ? ThemeColor::Background : ThemeColor::Highlight );
  const size_t bin_count = std::min(
    waveform->size(), static_cast<size_t>( std::max( 1.0f, width ) ) );
  for ( size_t bin = 0; bin < bin_count; ++bin ) {
    const size_t peak_index =
      bin_count == 1 ? 0 : bin * ( waveform->size() - 1 ) / ( bin_count - 1 );
    const float x = left + ( static_cast<float>( bin ) + 0.5f ) * width /
                             static_cast<float>( bin_count );
    const float amplitude =
      std::clamp( ( *waveform )[peak_index], 0.0f, 1.0f ) * 3.5f;
    SDL_RenderLine( renderer, x, center - amplitude, x, center + amplitude );
  }
}

void draw_grid_playhead( SDL_Renderer * renderer, const SDL_FRect & tile,
                         size_t start, size_t end, size_t position ) {
  if ( end <= start || position < start || position >= end )
    return;
  const float progress =
    static_cast<float>( position - start ) / static_cast<float>( end - start );
  const float x = tile.x + 2 + progress * std::max( 1.0f, tile.w - 4 );
  draw_color( renderer, ThemeColor::Text );
  SDL_RenderLine( renderer, x, tile.y + 9, x, tile.y + 17 );
}
} // namespace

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
    draw_color( renderer, ThemeColor::Surface );
    SDL_RenderFillRect( renderer, &box );
    draw_color( renderer, ThemeColor::Text );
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
              : chop_page
                ? ( state.chop_split_selected ? "Split Chop  " : "Chop  " ) +
                    state.soundmaker_name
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
      group_status += sampler && sampler->chop_count() ? "  Y: Chop Grid"
                      : state.group_edit               ? "  Y: Single"
                                                       : "  Y: Group";
    line( 16, group_status );
  }
  if ( sound.frames() ) {
    draw_waveform_body( renderer, navigation, sound, display_view, sampler,
                        state, peaks, chop_preview );
    if ( state.cherry_pick ) {
      draw_color( renderer, ThemeColor::Text );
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
                       ? ( state.cherry_menu_item == 0
                             ? "X: Preview  L/R: Select  U/D: Coarse"
                           : state.cherry_menu_item == 2
                             ? "X: Play  L/R: Fine  U/D: Coarse"
                           : state.cherry_menu_item == 4
                             ? "L/R: Change  A/B: Done"
                             : "L/R: Fine  U/D: Coarse  A/B: Done" )
                     : state.cherry_menu_item == 3
                       ? "A: Delete  Up/Down: Select  B: Back"
                     : state.cherry_menu_item == 0
                       ? "X: Preview  A: Edit  B: Back"
                     : state.cherry_menu_item == 2
                       ? "X: Play  A: Edit  B: Back"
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
        line( 178, "R2+L/R: Select  R2+A: Undo mark" );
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
    draw_waveform_playheads( renderer, display_view, state );
    draw_color( renderer, ThemeColor::Text );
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
                           ( state.chop_split_selected
                               ? ( state.chop_markers.empty()
                                     ? "Start split boundaries"
                                     : "Edit split boundaries" )
                             : state.chop_markers.empty() &&
                                 !( sampler && sampler->chop_count() > 1 )
                               ? "Start Lazy chop"
                               : "Edit Lazy chops" ) );
              if ( state.chop_markers.empty() ) {
                if ( state.show_controls )
                  line( 178, "A: Mark boundaries as you listen" );
              } else
                line( 178, std::string( state.menu_item == 2 ? "> " : "  " ) +
                             ( state.chop_split_selected ? "Replace chop"
                                                         : "Apply chops" ) );
            } else {
              line( 162, std::string( state.menu_item == 1 ? cursor : "  " ) +
                           "Regions: " + std::to_string( state.chop_count ) );
              line( 178, std::string( state.menu_item == 2 ? "> " : "  " ) +
                           ( state.chop_split_selected ? "Replace chop"
                                                       : "Apply chops" ) );
            }
            if ( state.chop_mode == ChopMode::Lazy )
              line( 194,
                    state.chop_markers.empty()
                      ? ( state.chop_split_selected
                            ? "Selected chop " +
                                std::to_string( sampler->chop_index() ) + "/" +
                                std::to_string( sampler->chop_count() )
                          : sampler->chop_count()
                            ? std::to_string( sampler->chop_count() ) +
                                " current chops"
                            : "Mark as you listen" )
                      : "Draft: " +
                          std::to_string( state.chop_split_selected
                                            ? state.chop_markers.size()
                                            : state.chop_markers.size() + 1 ) +
                          ( state.chop_split_selected
                              ? " replacement chops; not applied"
                              : " chops; not applied" ) );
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
          draw_color( renderer, ThemeColor::Muted );
        auto row = [&]( int index, const std::string & value ) {
          line( 134 + index * 8,
                std::string( state.item == index
                               ? ( state.editing ? "* " : "> " )
                               : "  " ) +
                  value );
        };
        const bool editing_chop = sampler && sampler->chop_index() != 0;
        auto has_local_override =
          [&]( SoundState::ChopParameters::Override setting ) {
            return editing_chop &&
                   sampler->chop_index() <= sampler->chop_parameters().size() &&
                   sampler->chop_parameters()[sampler->chop_index() - 1]
                     .has_override( setting );
          };
        auto label = [&]( const std::string & name,
                          SoundState::ChopParameters::Override setting ) {
          return name + ( has_local_override( setting ) ? "*" : "" ) + ": ";
        };
        row( 0, "Start: " + std::to_string( sound.start() ) +
                  ( range_locked ? " (single only)" : "" ) );
        row( 1, "End: " + std::to_string( sound.end() ) +
                  ( range_locked ? " (single only)" : "" ) );
        row( 2, label( "Loop point",
                       SoundState::ChopParameters::LoopPointOverride ) +
                  std::to_string( sound.loop_point() ) );
        const char * loop_name =
          sound.loop_mode() == LoopMode::Forward    ? "Forward"
          : sound.loop_mode() == LoopMode::PingPong ? "Ping pong"
                                                    : "Off";
        row( 3, label( "Loop", SoundState::ChopParameters::LoopModeOverride ) +
                  loop_name );
        if ( range_locked )
          draw_color( renderer, ThemeColor::Text );
        row( 4,
             label( "Mode", SoundState::ChopParameters::GatedOverride ) +
               ( state.selected_chop_settings && state.selected_chop_gate_mixed
                   ? "Mixed"
                 : state.selected_chop_settings
                   ? state.selected_chop_gated ? "Gated" : "One shot"
                 : sound.gated() ? "Gated"
                                 : "One shot" ) );
        const std::string pitch_label =
          state.selected_chop_settings || editing_chop ? "Pitch offset: "
                                                       : "Pitch: ";
        const int pitch_value =
          editing_chop ? sound.pitch() - sampler->main_pitch() : sound.pitch();
        row( 5,
             pitch_label +
               ( state.selected_chop_settings && state.selected_chop_pitch_mixed
                   ? std::string( "Mixed" )
                   : std::to_string( state.selected_chop_settings
                                       ? state.selected_chop_pitch
                                       : pitch_value ) +
                       " semitones" ) );
        row( 6, label( "Attack", SoundState::ChopParameters::AttackOverride ) +
                  ( state.selected_chop_settings &&
                        state.selected_chop_attack_mixed
                      ? std::string( "Mixed" )
                      : std::to_string( state.selected_chop_settings
                                          ? state.selected_chop_attack_ms
                                          : state.attack_ms ) +
                          " ms" ) );
        row(
          7,
          label( "Release", SoundState::ChopParameters::ReleaseOverride ) +
            ( state.selected_chop_settings && state.selected_chop_release_mixed
                ? std::string( "Mixed" )
                : std::to_string( state.selected_chop_settings
                                    ? state.selected_chop_release_ms
                                    : state.release_ms ) +
                    " ms" ) );
        row( 8,
             label( "Gain", SoundState::ChopParameters::GainOverride ) +
               ( state.selected_chop_settings && state.selected_chop_gain_mixed
                   ? std::string( "Mixed" )
                   : std::to_string( state.selected_chop_settings
                                       ? state.selected_chop_gain_db
                                       : state.gain_db ) +
                       " dB" ) );
        const int tone =
          state.selected_chop_settings ? state.selected_chop_tone : state.tone;
        const std::string tone_value =
          state.selected_chop_settings && state.selected_chop_tone_mixed
            ? "Mixed"
          : tone < 0 ? "Low-pass " + std::to_string( -tone ) + "%"
          : tone > 0 ? "High-pass " + std::to_string( tone ) + "%"
                     : "Off";
        row( 9, label( "Tone", SoundState::ChopParameters::ToneOverride ) +
                  tone_value +
                  ( state.selected_chop_settings
                      ? " (" + std::to_string( state.selected_chop_count ) +
                          " chops)"
                      : "" ) );
        row( 10,
             label( "Reverse", SoundState::ChopParameters::ReverseOverride ) +
               ( sound.reverse() ? "On" : "Off" ) );
        const int pan =
          state.selected_chop_settings ? state.selected_chop_pan : state.pan;
        const std::string pan_value =
          state.selected_chop_settings && state.selected_chop_pan_mixed
            ? "Mixed"
          : pan < 0 ? "L " + std::to_string( -pan )
          : pan > 0 ? "R " + std::to_string( pan )
                    : "Center";
        row(
          11,
          label( "Pan", SoundState::ChopParameters::PanOverride ) + pan_value +
            ( state.selected_chop_settings
                ? " (" + std::to_string( state.selected_chop_count ) + " chops)"
                : "" ) );
        if ( state.show_controls )
          line(
            230,
            state.editing && state.item == 2   ? "A/B: Done  L/R: Move point"
            : state.editing && state.item == 3 ? "A/B: Done  L/R: Change loop"
            : state.editing && state.item >= 6 && state.item <= 9 ||
                state.editing && state.item == 11
              ? "A/B: Done  L/R: Fine  U/D: Coarse"
            : state.editing && state.item == 10 ? "A/B: Done  L/R: Toggle"
            : state.multisampler && !state.multisampler_main
              ? "A: Edit  X: Play  Y: Grid"
            : editing_chop ? "*: Local  A: Edit  X: Play"
            : sampler ? sampler->chop_count() ? "A: Edit  X: Play  Y: Chop Grid"
                                              : "A: Edit  X: Play  Y: Group"
                      : "A: Edit  X: Play/Pause" );
      }
    }
  } else {
    line( 120, chop_page ? "Load a Sampler in File Explorer"
                         : "Load audio in File Explorer" );
  }
  SDL_RenderDebugText( renderer, 284, 220,
                       state.sequence.playing
                         ? state.play_indicator_visible ? "PLAY" : "    "
                         : "STOP" );
}

void draw_chop_grid_screen( SDL_Renderer * renderer,
                            const SamplerSoundmaker & sampler,
                            const ScreenState & state,
                            const GridWaveforms & waveforms,
                            ChopGridMode mode ) {
  const bool combo_picker = mode == ChopGridMode::ComboPicker;
  const bool selection_mode = mode == ChopGridMode::Selection;
  const size_t count = sampler.chop_count();
  const size_t gap = chop_grid_gap;
  const size_t columns = chop_grid_column_count( count );
  const size_t cell_width = columns > 8 ? chop_grid_cell_size : 36;
  const size_t cell_height = chop_grid_cell_size;
  const size_t total_rows = ( count + columns - 1 ) / columns;
  const size_t grid_width = columns * ( cell_width + gap ) - gap;
  const size_t grid_height =
    total_rows ? total_rows * ( cell_height + gap ) - gap : 0;
  const size_t left = ( 320 - grid_width ) / 2;
  const size_t top = 38 + ( 168 - grid_height ) / 2;
  const size_t cursor =
    selection_mode ? sampler.chop_display_index( state.chop_selection_index )
                   : state.chop_grid_cursor;
  SDL_RenderDebugText( renderer, 4, 4,
                       ( std::string( selection_mode ? "Select Chops  "
                                      : combo_picker ? "Choose Chop  "
                                                     : "Chop Grid  " ) +
                         state.soundmaker_name )
                         .c_str() );
  SDL_RenderDebugText( renderer, 4, 18,
                       ( selection_mode
                           ? std::to_string( state.selected_chop_count ) + "/" +
                               std::to_string( count ) + " selected"
                           : std::to_string( count ) + " chops" )
                         .c_str() );

  const auto & positions = state.sequence.sample_positions;
  for ( size_t row = 0; row < total_rows; ++row ) {
    for ( size_t column = 0; column < columns; ++column ) {
      const size_t index = row * columns + column;
      if ( index >= count )
        break;
      const size_t chop_index = sampler.chop_at_display_index( index );
      const auto & region = sampler.chops()[chop_index];
      const bool selected = selection_mode &&
                            chop_index < state.chop_selection.size() &&
                            state.chop_selection[chop_index];
      const bool playing = std::any_of(
        positions.begin(), positions.end(), [&]( size_t position ) {
          return position >= region.first && position < region.second;
        } );
      SDL_FRect tile{
        static_cast<float>( left + column * ( cell_width + gap ) ),
        static_cast<float>( top + row * ( cell_height + gap ) ),
        static_cast<float>( cell_width ), static_cast<float>( cell_height ) };
      if ( selection_mode && selected && !playing )
        draw_color( renderer, ThemeColor::SelectionMuted );
      else if ( playing )
        draw_color( renderer, ThemeColor::AccentStrong );
      else
        draw_color( renderer, ThemeColor::SurfaceAlt );
      SDL_RenderFillRect( renderer, &tile );
      if ( cursor == index )
        draw_contrasting_cursor( renderer, tile );
      draw_color( renderer,
                  playing ? ThemeColor::Background : ThemeColor::Text );
      const std::string label = std::to_string( chop_index + 1 );
      SDL_RenderDebugText( renderer, tile.x + 1, tile.y + 1, label.c_str() );
      draw_grid_waveform( renderer, tile,
                          chop_index < waveforms.size() ? waveforms[chop_index]
                                                        : nullptr,
                          playing );
      for ( const size_t position : positions )
        draw_grid_playhead( renderer, tile, region.first, region.second,
                            position );
    }
  }
  if ( state.show_controls ) {
    if ( selection_mode ) {
      SDL_RenderDebugText( renderer, 4, 216,
                           "D-pad: Move  A: Toggle  X: Audition" );
      SDL_RenderDebugText( renderer, 4, 230,
                           "Y: All/Clear  Select: Options  B: Keep" );
    } else if ( combo_picker ) {
      SDL_RenderDebugText( renderer, 4, 216, "D-pad: Select  X: Audition" );
      SDL_RenderDebugText( renderer, 4, 230, "A: Choose  B: Cancel" );
    } else {
      SDL_RenderDebugText( renderer, 4, 216,
                           "D-pad: Select  A: Chop  X: Play" );
      SDL_RenderDebugText( renderer, 4, 230, "Y: Main Page" );
    }
  }
  if ( !selection_mode )
    SDL_RenderDebugText( renderer, 284, 220,
                         state.sequence.playing
                           ? state.play_indicator_visible ? "PLAY" : "    "
                           : "STOP" );
}

void draw_combo_pads_screen( SDL_Renderer * renderer,
                             const SamplerSoundmaker & sampler,
                             const ScreenState & state, bool editing_map,
                             const ComboPadWaveforms & waveforms ) {
  static constexpr const char * directions[] = { "U", "R", "D", "L" };
  static constexpr const char * buttons[] = { "A", "B", "X", "Y" };
  constexpr int cell_width = 73;
  constexpr int cell_height = 36;
  constexpr int gap = 4;
  constexpr int left = 8;
  constexpr int top = 42;
  const auto & positions = state.sequence.sample_positions;
  SDL_RenderDebugText(
    renderer, 4, 4,
    ( std::string( editing_map ? "Pad Map  " : "Combo Pads  " ) +
      std::to_string( state.combo_set + 1 ) + "/2  B" +
      std::to_string( state.combo_bank + 1 ) + "  " + state.soundmaker_name )
      .c_str() );
  if ( editing_map ) {
    std::string selected = "Pad ";
    selected += directions[state.combo_map_cursor / 4];
    selected += "+";
    selected += buttons[state.combo_map_cursor % 4];
    const int chop = state.combo_map_editing
                       ? state.combo_map_value
                       : state.combo_chops[state.combo_map_cursor];
    selected += state.combo_map_editing ? "  Choose: " : "  Chop: ";
    selected += chop < 0 ? "Empty" : std::to_string( chop + 1 );
    SDL_RenderDebugText( renderer, 4, 18, selected.c_str() );
  } else {
    const size_t first_chop =
      state.combo_set * sampler_combo_banks_per_set * sampler_combo_pad_count +
      state.combo_bank * sampler_combo_pad_count + 1;
    SDL_RenderDebugText(
      renderer, 4, 18,
      ( "Chops " + std::to_string( first_chop ) + "-" +
        std::to_string( first_chop + sampler_combo_pad_count - 1 ) )
        .c_str() );
  }

  for ( size_t pad = 0; pad < sampler_combo_pad_count; ++pad ) {
    const size_t row = pad / 4;
    const size_t column = pad % 4;
    const int chop = state.combo_map_editing && state.combo_map_cursor == pad
                       ? state.combo_map_value
                       : state.combo_chops[pad];
    bool playing = false;
    size_t playhead_position = 0;
    if ( chop >= 0 && static_cast<size_t>( chop ) < sampler.chop_count() ) {
      const auto & region = sampler.chops()[static_cast<size_t>( chop )];
      for ( const size_t position : positions )
        if ( position >= region.first && position < region.second ) {
          playing = true;
          playhead_position = position;
          break;
        }
    }
    SDL_FRect tile{ static_cast<float>( left + static_cast<int>( column ) *
                                                 ( cell_width + gap ) ),
                    static_cast<float>( top + static_cast<int>( row ) *
                                                ( cell_height + gap ) ),
                    static_cast<float>( cell_width ),
                    static_cast<float>( cell_height ) };
    draw_color( renderer,
                playing ? ThemeColor::AccentStrong : ThemeColor::SurfaceAlt );
    SDL_RenderFillRect( renderer, &tile );
    if ( editing_map && state.combo_map_cursor == pad )
      draw_contrasting_cursor( renderer, tile );
    if ( state.combo_pad_trigger_flash[pad] ) {
      draw_color( renderer, ThemeColor::Highlight );
      SDL_RenderRect( renderer, &tile );
    }
    draw_color( renderer, playing ? ThemeColor::Background : ThemeColor::Text );
    const std::string combo =
      std::string( directions[row] ) + "+" + buttons[column];
    SDL_RenderDebugText( renderer, tile.x + 3, tile.y + 3, combo.c_str() );
    const float waveform_center = tile.y + 18;
    const float waveform_width = tile.w - 8;
    draw_color( renderer, ThemeColor::SurfaceDark );
    SDL_RenderLine( renderer, tile.x + 4, waveform_center, tile.x + tile.w - 4,
                    waveform_center );
    if ( waveforms[pad] ) {
      draw_color( renderer,
                  playing ? ThemeColor::Background : ThemeColor::Highlight );
      for ( size_t bin = 0; bin < waveforms[pad]->size(); ++bin ) {
        const float x = tile.x + 4 +
                        ( static_cast<float>( bin ) + 0.5f ) * waveform_width /
                          static_cast<float>( waveforms[pad]->size() );
        const float amplitude =
          std::clamp( ( *waveforms[pad] )[bin], 0.0f, 1.0f ) * 5.0f;
        SDL_RenderLine( renderer, x, waveform_center - amplitude, x,
                        waveform_center + amplitude );
      }
    }
    if ( playing ) {
      const auto & region = sampler.chops()[static_cast<size_t>( chop )];
      const size_t length = region.second - region.first;
      if ( length ) {
        const float progress =
          static_cast<float>( playhead_position - region.first ) /
          static_cast<float>( length );
        const float x = tile.x + 4 + progress * waveform_width;
        draw_color( renderer, ThemeColor::Text );
        SDL_RenderLine( renderer, x, waveform_center - 7, x,
                        waveform_center + 7 );
      }
    }
    const std::string source =
      chop < 0 ? "Empty" : "Chop " + std::to_string( chop + 1 );
    draw_color( renderer,
                playing ? ThemeColor::Background : ThemeColor::Highlight );
    SDL_RenderDebugText( renderer, tile.x + 3, tile.y + 27, source.c_str() );
  }
  SDL_RenderDebugText( renderer, 284, 220,
                       state.sequence.playing
                         ? state.play_indicator_visible ? "PLAY" : "    "
                         : "STOP" );
}

void draw_multisampler_grid_screen( SDL_Renderer * renderer,
                                    const ScreenState & state,
                                    const MultiSamplerSoundmaker & multisampler,
                                    const GridWaveforms & waveforms ) {
  const size_t count = state.multisampler_names.size();
  constexpr size_t cell_width = 36;
  constexpr size_t cell_height = chop_grid_cell_size;
  const size_t gap = chop_grid_gap;
  const size_t rows =
    ( count + multisampler_grid_columns - 1 ) / multisampler_grid_columns;
  const size_t grid_width =
    multisampler_grid_columns * ( cell_width + gap ) - gap;
  const size_t grid_height = rows ? rows * ( cell_height + gap ) - gap : 0;
  const size_t left = ( 320 - grid_width ) / 2;
  const size_t top = 38 + ( 168 - grid_height ) / 2;
  SDL_RenderDebugText(
    renderer, 4, 4, ( "Multisampler Grid  " + state.soundmaker_name ).c_str() );
  SDL_RenderDebugText(
    renderer, 4, 18,
    ( std::to_string( count ) + " pads  " +
      ( count ? state.multisampler_names[state.multisampler_grid_cursor]
              : std::string{} ) )
      .c_str() );

  for ( size_t index = 0; index < count; ++index ) {
    const size_t row = index / multisampler_grid_columns;
    const size_t column = index % multisampler_grid_columns;
    const bool playing = index < state.multisampler_playing.size() &&
                         state.multisampler_playing[index];
    SDL_FRect tile{ static_cast<float>( left + column * ( cell_width + gap ) ),
                    static_cast<float>( top + row * ( cell_height + gap ) ),
                    static_cast<float>( cell_width ),
                    static_cast<float>( cell_height ) };
    draw_color( renderer,
                playing ? ThemeColor::AccentStrong : ThemeColor::SurfaceAlt );
    SDL_RenderFillRect( renderer, &tile );
    if ( state.multisampler_grid_cursor == index )
      draw_contrasting_cursor( renderer, tile );
    draw_color( renderer, playing ? ThemeColor::Background : ThemeColor::Text );
    const std::string label = std::to_string( index + 1 );
    SDL_RenderDebugText( renderer, tile.x + 1, tile.y + 1, label.c_str() );
    const auto * pad = multisampler.pad( index );
    draw_grid_waveform( renderer, tile,
                        index < waveforms.size() ? waveforms[index] : nullptr,
                        playing );
    if ( playing && pad && index < state.multisampler_play_positions.size() )
      draw_grid_playhead( renderer, tile, pad->sound.start(), pad->sound.end(),
                          state.multisampler_play_positions[index] );
  }
  if ( state.show_controls ) {
    SDL_RenderDebugText( renderer, 4, 216, "D-pad: Select  A: Open  X: Play" );
    SDL_RenderDebugText( renderer, 4, 230, "Y: Main Page" );
  }
  SDL_RenderDebugText( renderer, 284, 220,
                       state.sequence.playing
                         ? state.play_indicator_visible ? "PLAY" : "    "
                         : "STOP" );
}
