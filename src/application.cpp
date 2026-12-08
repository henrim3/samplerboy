#include "application.h"
#include "sample_seeking.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <future>
#include <vector>

static void copy_effects( const Mixer & source, Mixer & target ) {
  for ( size_t slot = 0; slot < 4; ++slot ) {
    target.set_effect( slot, source.effect( slot ) );
    target.set_effect_enabled( slot, source.effect_enabled( slot ) );
    target.set_pre_gain_db( slot, source.pre_gain_db( slot ) );
    target.set_compressor_settings( slot, source.compressor_settings( slot ) );
    target.set_equalizer_settings( slot, source.equalizer_settings( slot ) );
    target.set_sidechain_settings( slot, source.sidechain_settings( slot ) );
    target.set_drive_settings( slot, source.drive_settings( slot ) );
    target.set_clipper_settings( slot, source.clipper_settings( slot ) );
  }
}

static bool render_bounce( AudioSoundmaker & source, Mixer & track,
                           Mixer & master, bool with_effects,
                           std::vector<float> & samples ) {
  constexpr int output_rate = 48000;
  constexpr size_t block_frames = 512;
  constexpr size_t max_frames = ( size_t{ 1 } << 27 );
  constexpr size_t effect_tail_frames = output_rate * 2;
  float block[block_frames * 2];
  size_t frames = 0, tail = 0;
  source.stop();
  source.set_gate( false );
  source.press();
  while ( source.sample_playing() ||
          ( with_effects && tail < effect_tail_frames ) ) {
    if ( frames >= max_frames )
      return false;
    const size_t count = std::min( block_frames, max_frames - frames );
    source.render( block, count, output_rate );
    if ( !source.sample_playing() && with_effects )
      tail += count;
    if ( with_effects ) {
      track.process( block, count );
      master.process( block, count );
    }
    samples.insert( samples.end(), block, block + count * 2 );
    frames += count;
  }
  return !samples.empty();
}

int Application::run() {
  SDL_SetMainReady();
  if ( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO ) != 0 ) {
    SDL_Log( "SDL initialization failed: %s", SDL_GetError() );
    return 1;
  }
#ifdef __linux__
  constexpr Uint32 window_flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
#else
  constexpr Uint32 window_flags = 0;
#endif
  if ( !SDL_CreateWindowAndRenderer( "Samplerboy", 640, 480, window_flags,
                                     &window, &renderer ) ) {
    SDL_Log( "Window creation failed: %s", SDL_GetError() );
    SDL_Quit();
    return 1;
  }
  stream = open_audio_output( tracks );
  preview_stream = open_audio_output( preview_output );
  message = stream ? "" : std::string( "Audio unavailable: " ) + SDL_GetError();
  if ( stream )
    SDL_PauseAudioDevice( stream, 0 );
  if ( preview_stream )
    SDL_PauseAudioDevice( preview_stream, 0 );
  navigation.show( Page::Startup );
  project_name =
    new_project_name( std::filesystem::current_path() / "projects" );
  bool effect_reorder_chord = false;
  auto new_project = [&] {
    lock();
    tracks.soundmakers.clear();
    tracks.tracks.clear();
    tracks.add_track();
    tracks.selected = 0;
    tracks.master.set_master_db( 0 );
    tracks.master.set_muted( false );
    tracks.master.set_solo( false );
    tracks.master.set_effects( {} );
    for ( size_t slot = 0; slot < 4; ++slot ) {
      tracks.master.set_pre_gain_db( slot, 0 );
      tracks.master.set_compressor_settings( slot, {} );
      tracks.master.set_drive_settings( slot, {} );
      tracks.master.set_clipper_settings( slot, {} );
    }
    unlock();
    has_soundmaker = sampler = multi_sampler = false;
    replace_sample_pending = false;
    project_name =
      new_project_name( std::filesystem::current_path() / "projects" );
    save_error.clear();
    popup = editing = cherry_pick = cherry_pending = cherry_exit = false;
    lazy_chop_edit = false;
    lazy_chop_menu = lazy_chop_menu_editing = false;
    lazy_chop_menu_item = 0;
    chop_markers.clear();
    cherry_menu = cherry_menu_editing = false;
    chop_edit = group_edit = gated_audition = audition_held = false;
    event_drag = false;
    sequence_marquee = false;
    sequence_move_held = false;
    sequence_selection.clear();
    sequence_clipboard.clear();
    ramp.release();
    cherry_seek_ramp.release();
    row_ramp.release();
    column_ramp.release();
    held_input = cherry_seek_input = 0;
    row_input = column_input = 0;
    boundary_preview_input = 0;
    menu = Menu::None;
    chop_selection.clear();
    batch_chop_stretch = false;
    menu_item = item = mixer_item = chop_count = previous_chop_count = 0;
    mixer_control = 0;
    mixer_editing = false;
    sequence_row = sequence_column = 0;
    zoom_steps = AudioSoundmaker::ticks_per_bar;
    snap_index = 2;
    grid_snap_index = 2;
    view.reset( 0 );
    screens.reset();
    navigation.show( Page::Soundmaker );
    message = "New project";
  };
  auto each_sampler_in_group = [&]( size_t group, auto apply ) {
    if ( !group )
      return;
    for ( auto & maker : tracks.soundmakers )
      if ( maker->is_sampler && maker->group == group )
        apply( *maker );
  };
  auto adjust_range = [&]( Soundmaker & maker, bool start, int delta ) {
    if ( group_edit && maker.is_sampler )
      return;
    if ( start )
      maker.edit_sound().adjust_start( delta );
    else
      maker.edit_sound().adjust_end( delta );
  };
  auto has_selected_chops = [&]( const Soundmaker & maker ) {
    return maker.is_sampler && maker.sampler.chop_index() == 0 &&
           std::find( chop_selection.begin(), chop_selection.end(), true ) !=
             chop_selection.end();
  };
  auto each_selected_chop = [&]( Soundmaker & maker, auto apply ) {
    if ( !has_selected_chops( maker ) )
      return;
    for ( size_t i = 0; i < chop_selection.size() &&
                        i < maker.sampler.chop_parameters().size();
          ++i )
      if ( chop_selection[i] )
        apply( i );
  };
  auto adjust_pitch = [&]( Soundmaker & maker, int delta ) {
    if ( has_selected_chops( maker ) ) {
      const auto & params = maker.sampler.chop_parameters();
      const auto first =
        std::find( chop_selection.begin(), chop_selection.end(), true );
      const size_t first_index =
        static_cast<size_t>( first - chop_selection.begin() );
      const int pitch =
        std::clamp( params[first_index].pitch + delta, -24, 24 );
      each_selected_chop( maker, [&]( size_t index ) {
        maker.sampler.set_chop_pitch( index, pitch );
      } );
      return;
    }
    maker.edit_sound().adjust_pitch( delta );
    if ( group_edit && maker.is_sampler && maker.group ) {
      const int pitch = maker.edit_sound().pitch();
      each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
        member.edit_sound().adjust_pitch( pitch - member.edit_sound().pitch() );
      } );
    }
  };
  auto adjust_gain = [&]( Soundmaker & maker, AudioSoundmaker & target,
                          int delta ) {
    if ( has_selected_chops( maker ) ) {
      const auto & params = maker.sampler.chop_parameters();
      const auto first =
        std::find( chop_selection.begin(), chop_selection.end(), true );
      const size_t index =
        static_cast<size_t>( first - chop_selection.begin() );
      const int gain = std::clamp( params[index].gain_db + delta, -60, 12 );
      each_selected_chop( maker, [&]( size_t chop ) {
        maker.sampler.set_chop_gain_db( chop, gain );
      } );
      return;
    }
    target.set_gain_db( target.gain_db() + delta );
    if ( group_edit && maker.is_sampler && maker.group ) {
      const int gain = target.gain_db();
      each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
        member.edit_sound().set_gain_db( gain );
      } );
    }
  };
  auto normalized_gain = []( const AudioSoundmaker & target, size_t start,
                             size_t end ) {
    const auto & samples = target.samples();
    end = std::min( end, samples.size() / 2 );
    start = std::min( start, end );
    float peak = 0;
    for ( size_t frame = start; frame < end; ++frame )
      peak = std::max( peak, std::max( std::abs( samples[2 * frame] ),
                                       std::abs( samples[2 * frame + 1] ) ) );
    return peak > 0
             ? static_cast<int>( std::lround( -20 * std::log10( peak ) ) )
             : -1000;
  };
  auto normalize_gain = [&]( AudioSoundmaker & target, size_t start,
                             size_t end ) {
    const int gain = normalized_gain( target, start, end );
    if ( gain == -1000 )
      return false;
    target.set_gain_db( gain );
    return true;
  };
  auto adjust_stretch_type = []( AudioSoundmaker & sound, int delta ) {
    const StretchMode current = sound.stretch_mode();
    const int type = current == StretchMode::Off       ? 0
                     : current == StretchMode::Percent ? 1
                                                       : 2;
    const int next = std::clamp( type + ( delta > 0 ? 1 : -1 ), 0, 2 );
    if ( next == 0 )
      sound.set_stretch_mode( StretchMode::Off );
    else if ( next == 1 )
      sound.set_stretch_mode( StretchMode::Percent );
    else if ( type != 2 )
      sound.set_stretch_mode( StretchMode::Beats );
  };
  auto adjust_stretch_bars = []( AudioSoundmaker & sound, int delta ) {
    const int beats = sound.stretch_beats();
    const int bars = beats / 4;
    const int remainder = beats % 4;
    const int next_bars = std::clamp( bars + ( delta > 0 ? 1 : -1 ), 0, 4 );
    sound.set_stretch_beats( std::clamp( next_bars * 4 + remainder, 1, 16 ) );
  };
  auto adjust_stretch_beats = []( AudioSoundmaker & sound, int delta ) {
    const int beats = sound.stretch_beats();
    const int bars = beats / 4;
    const int remainder = beats % 4;
    const int next_remainder =
      std::clamp( remainder + ( delta > 0 ? 1 : -1 ), 0, 3 );
    sound.set_stretch_beats( std::clamp( bars * 4 + next_remainder, 1, 16 ) );
  };
  auto adjust_stretch_percent = []( AudioSoundmaker & sound, int delta ) {
    if ( sound.stretch_mode() == StretchMode::Percent )
      sound.adjust_stretch_percent( delta );
  };
  auto toggle_gate = [&]( Soundmaker & maker ) {
    if ( maker.is_multisampler || maker.is_chromatic ) {
      maker.sound().toggle_gate();
      const bool gated = maker.sound().gated();
      for ( auto & pad : maker.row_sampler().pads() )
        pad.sound.set_gate( gated );
      return;
    }
    if ( has_selected_chops( maker ) ) {
      const auto & params = maker.sampler.chop_parameters();
      const auto first =
        std::find( chop_selection.begin(), chop_selection.end(), true );
      const size_t first_index =
        static_cast<size_t>( first - chop_selection.begin() );
      const bool gated = !params[first_index].gated;
      each_selected_chop( maker, [&]( size_t index ) {
        maker.sampler.set_chop_gate( index, gated );
      } );
      return;
    }
    maker.edit_sound().toggle_gate();
    if ( group_edit && maker.is_sampler && maker.group ) {
      const bool gated = maker.edit_sound().gated();
      each_sampler_in_group( maker.group, [&]( Soundmaker & member ) {
        member.edit_sound().set_gate( gated );
      } );
    }
  };
  auto adjust_envelope = [&]( Soundmaker & maker, AudioSoundmaker & target,
                              bool attack, int delta ) {
    if ( has_selected_chops( maker ) ) {
      const auto & params = maker.sampler.chop_parameters();
      const auto first =
        std::find( chop_selection.begin(), chop_selection.end(), true );
      const size_t first_index =
        static_cast<size_t>( first - chop_selection.begin() );
      const int current =
        attack ? params[first_index].attack_ms : params[first_index].release_ms;
      const int value = std::clamp( current + delta, 0, 5000 );
      each_selected_chop( maker, [&]( size_t index ) {
        if ( attack )
          maker.sampler.set_chop_attack_ms( index, value );
        else
          maker.sampler.set_chop_release_ms( index, value );
      } );
    } else if ( attack )
      target.set_attack_ms( target.attack_ms() + delta );
    else
      target.set_release_ms( target.release_ms() + delta );
  };
  auto audition_boundary = [&]( AudioSoundmaker & target, bool start ) {
    const size_t begin = target.start(), end = target.end();
    const size_t length = std::max<size_t>( 1, target.sample_rate() / 10 );
    size_t preview_start = begin;
    if ( begin < end ) {
      if ( !start )
        preview_start = end > length ? std::max( begin, end - length ) : begin;
      lock();
      preview_sample( target, preview_start,
                      start ? std::min( end, begin + length ) : end );
      unlock();
    }
    return preview_start;
  };
  auto adjust_region_boundary =
    [&]( AudioSoundmaker & target, SampleRegion & region,
         const SampleRegion & parent, bool start, int delta ) {
      size_t & boundary = start ? region.first : region.second;
      const size_t low = start ? parent.first : region.first + 1;
      const size_t high = start ? region.second - 1 : parent.second;
      boundary = static_cast<size_t>( std::clamp<long long>(
        static_cast<long long>( boundary ) + view.scale( delta ), low, high ) );
      cherry_cursor = boundary;
      target.set_cherry_regions( cherry_regions );
      const size_t length = std::max<size_t>( 1, target.sample_rate() / 10 );
      lock();
      preview_sample( target,
                      start
                        ? region.first
                        : ( region.second > length
                              ? std::max( region.first, region.second - length )
                              : region.first ),
                      start ? std::min( region.second, region.first + length )
                            : region.second );
      unlock();
      return boundary;
    };
  auto adjust_chop_count = [&]( int delta ) {
    auto & sampler_sound = tracks.soundmakers.empty()
                             ? empty_soundmaker.sampler
                             : tracks.soundmakers[tracks.selected]->sampler;
    chop_count =
      std::clamp( chop_count + delta, 1,
                  static_cast<int>( std::min<size_t>(
                    64, std::max<size_t>( 1, sampler_sound.end() -
                                               sampler_sound.start() ) ) ) );
  };
  auto adjust_chop_mode = [&]( int delta ) {
    const int mode = static_cast<int>( chop_mode );
    chop_mode = static_cast<ChopMode>( ( mode + ( delta > 0 ? 1 : 2 ) ) % 3 );
    if ( chop_mode == ChopMode::Lazy && menu_item > 1 )
      menu_item = 1;
  };
  auto begin_lazy_chop = [&]( SamplerSoundmaker & target ) {
    if ( target.chop_index() || target.end() - target.start() < 2 ) {
      message = "Select a main range with room for a chop";
      return;
    }
    lazy_chop_edit = true;
    lazy_chop_menu = lazy_chop_menu_editing = false;
    lazy_chop_menu_item = 0;
    if ( chop_markers.markers().empty() ) {
      std::vector<size_t> starts;
      for ( const auto & chop : target.chops() )
        starts.push_back( chop.first );
      if ( starts.empty() )
        starts.push_back( target.start() );
      chop_markers.set_markers( std::move( starts ) );
    }
    chop_markers.select_start();
    cherry_cursor = chop_markers.markers()[chop_markers.selected()];
    cherry_seek_cursor = cherry_cursor;
    cherry_seek_input = 0;
    cherry_seek_ramp.release();
    lock();
    target.stop();
    target.seek( cherry_cursor );
    unlock();
    message = "Edit chop starts";
  };
  auto finish_lazy_chop = [&]( SamplerSoundmaker & target ) {
    lazy_chop_edit = false;
    cherry_seek_ramp.release();
    cherry_seek_input = 0;
    if ( chop_markers.markers().empty() ) {
      lock();
      target.stop();
      target.seek( cherry_cursor );
      unlock();
      message = "No markers to apply";
      return;
    }
    std::vector<SampleRegion> regions;
    const auto & starts = chop_markers.markers();
    for ( size_t i = 0; i < starts.size(); ++i )
      regions.emplace_back( starts[i], i + 1 < starts.size() ? starts[i + 1]
                                                             : target.end() );
    if ( regions.empty() ) {
      message = "Invalid chop markers";
      return;
    }
    lock();
    target.stop();
    target.seek( cherry_cursor );
    unlock();
    message = std::to_string( regions.size() ) + " chops ready to apply";
  };
  auto apply_lazy_chop = [&]( SamplerSoundmaker & target ) {
    std::vector<SampleRegion> regions;
    const auto & starts = chop_markers.markers();
    for ( size_t i = 0; i < starts.size(); ++i )
      regions.emplace_back( starts[i], i + 1 < starts.size() ? starts[i + 1]
                                                             : target.end() );
    if ( regions.empty() ) {
      message = "Mark at least one boundary first";
      return;
    }
    lock();
    target.stop();
    target.set_chops( std::move( regions ) );
    unlock();
    chop_selection.clear();
    chop_count = static_cast<int>( target.chop_count() );
    chop_markers.clear();
    menu_item = 1;
    message = "Applied " + std::to_string( chop_count ) + " Lazy chops";
  };
  auto mark_lazy_chop = [&]( SamplerSoundmaker & target ) {
    chop_markers.select_end();
    if ( chop_markers.mark( target.start(), target.end(), cherry_cursor ) )
      message = "Added chop marker";
    else
      message = "Cannot add chop marker here";
  };
  auto adjust_lazy_chop_menu = [&]( SamplerSoundmaker & target, int delta ) {
    auto & starts = chop_markers.markers();
    if ( starts.empty() )
      return;
    if ( lazy_chop_menu_item == 0 ) {
      const size_t selected = static_cast<size_t>( std::clamp<long long>(
        static_cast<long long>( chop_markers.selected() ) + delta, 0,
        static_cast<long long>( starts.size() - 1 ) ) );
      chop_markers.select( selected );
      cherry_cursor = starts[selected];
      cherry_seek_cursor = cherry_cursor;
    } else {
      const size_t selected = chop_markers.selected();
      const size_t low = selected ? starts[selected - 1] + 1 : target.start();
      const size_t high = selected + 1 < starts.size()
                            ? starts[selected + 1] - 1
                            : target.end() - 1;
      starts[selected] = static_cast<size_t>( std::clamp<long long>(
        static_cast<long long>( starts[selected] ) + view.scale( delta ),
        static_cast<long long>( low ), static_cast<long long>( high ) ) );
      cherry_cursor = starts[selected];
      cherry_seek_cursor = cherry_cursor;
      const size_t end =
        selected + 1 < starts.size() ? starts[selected + 1] : target.end();
      const size_t preview_end = std::min(
        end, cherry_cursor + std::max<size_t>( 1, target.sample_rate() / 10 ) );
      lock();
      target.preview( cherry_cursor, preview_end );
      unlock();
      boundary_preview_cursor = cherry_cursor;
      boundary_preview_input = held_input;
    }
  };
  auto begin_batch_stretch = [&]( SamplerSoundmaker & target ) {
    if ( chop_selection.size() != target.chop_count() )
      chop_selection.assign( target.chop_count(), false );
    const size_t selected_count = static_cast<size_t>(
      std::count( chop_selection.begin(), chop_selection.end(), true ) );
    if ( !selected_count )
      return false;
    lock();
    const auto state = target.state();
    unlock();
    size_t first = 0;
    while ( first < chop_selection.size() && !chop_selection[first] )
      ++first;
    const auto & params = state.chop_parameters[first];
    batch_stretch_mode = params.stretch_mode;
    batch_stretch_algorithm = params.stretch_algorithm;
    batch_stretch_percent = params.stretch_percent;
    batch_stretch_beats = params.stretch_beats;
    batch_mode_mixed = batch_algorithm_mixed = false;
    batch_percent_mixed = batch_beats_mixed = false;
    for ( size_t i = first + 1; i < chop_selection.size(); ++i ) {
      if ( !chop_selection[i] )
        continue;
      const auto & other = state.chop_parameters[i];
      batch_mode_mixed |= other.stretch_mode != batch_stretch_mode;
      batch_algorithm_mixed |=
        other.stretch_algorithm != batch_stretch_algorithm;
      batch_percent_mixed |= other.stretch_percent != batch_stretch_percent;
      batch_beats_mixed |= other.stretch_beats != batch_stretch_beats;
    }
    batch_original_state = state;
    batch_chop_stretch = true;
    menu_item = 0;
    menu_editing = false;
    navigation.show( Page::TimeStretch );
    view.fit( target.start(), target.end() );
    return true;
  };
  while ( running ) {
    size_t repeat_count = 0;
    auto repeat_events = input_mapper.repeats( SDL_GetTicks(), repeat_count );
    for ( size_t i = 0; i < repeat_count; ++i )
      SDL_PushEvent( &repeat_events[i] );
    SDL_Event event;
    while ( SDL_PollEvent( &event ) ) {
      Soundmaker & current = tracks.soundmakers.empty()
                               ? empty_soundmaker
                               : *tracks.soundmakers[tracks.selected];
      auto & audio_sound = current.audio;
      auto & sampler_sound = current.sampler;
      auto & timeline = current.sound();
      auto & mixer = *tracks.tracks[0];
      AudioSoundmaker & sound = timeline;
      AudioSoundmaker & edit_sound = current.edit_sound();
      if ( event.type == SDL_EVENT_QUIT )
        running = false;
      if ( event.type == SDL_EVENT_GAMEPAD_ADDED ) {
        if ( auto * gamepad = SDL_OpenGamepad( event.cdevice.which ) )
          gamepads.push_back( gamepad );
      }
      const InputState controls = input_mapper.map( event );
      const bool keydown = controls.keydown, buttondown = controls.buttondown;
      const std::uint64_t input = controls.id;
      const bool up = controls.up, down = controls.down, left = controls.left,
                 right = controls.right, confirm = controls.confirm,
                 confirm_up = controls.confirm_up, back = controls.back,
                 trigger = controls.trigger, cancel_save = controls.cancel_save,
                 y = controls.y, start = controls.start,
                 select = controls.select, select_up = controls.select_up,
                 zoom_in = controls.zoom_in, zoom_out = controls.zoom_out,
                 r2 = controls.r2;
      const bool repeat_up = controls.repeat_up;
      const bool repeat_down = controls.repeat_down;
      const bool repeat_left = controls.repeat_left;
      const bool repeat_right = controls.repeat_right;
      const bool y_held = controls.y_held, y_up = controls.y_up;
      if ( y_up && navigation.page() != Page::TrackEffects )
        effect_reorder_chord = false;
      if ( ( input && input == held_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        ramp.release();
        held_input = 0;
      }
      if ( boundary_preview_input &&
           ( ( input && input == boundary_preview_input &&
               ( event.type == SDL_EVENT_KEY_UP ||
                 event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
             sdl_window_focus_lost( event ) ||
             event.type == SDL_EVENT_GAMEPAD_REMOVED ) ) {
        boundary_preview_input = 0;
        lock();
        edit_sound.seek( boundary_preview_cursor );
        unlock();
      }
      if ( ( input && input == row_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        row_ramp.release();
        row_input = 0;
      }
      if ( ( input && input == column_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        column_ramp.release();
        column_input = 0;
      }
      if ( ( input && input == cherry_seek_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        cherry_seek_ramp.release();
        cherry_seek_input = 0;
        if ( cherry_pick || lazy_chop_edit ) {
          lock();
          sound.seek( cherry_cursor );
          unlock();
        }
      }
      if ( ( input && input == explorer_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        explorer_ramp.release();
        explorer_input = 0;
      }
      if ( ( input && input == preview_seek_input &&
             ( event.type == SDL_EVENT_KEY_UP ||
               event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ) ) ||
           sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        preview_seek_ramp.release();
        preview_seek_input = 0;
      }
      if ( confirm_up || sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED ) {
        if ( event_drag )
          ramp.release();
        event_drag = false;
        sequence_move_held = false;
      }
      if ( select && navigation.page() != Page::Startup && !lazy_chop_edit &&
           navigation.page() != Page::TimeStretch && !select_control.held() ) {
        select_control.press( SDL_GetTicks() );
        ramp.release();
        held_input = 0;
      }
      if ( select_up && navigation.page() == Page::ChopSelection &&
           !lazy_chop_edit ) {
        select_control.release( SDL_GetTicks(), menu );
        menu_item = 0;
        menu_editing = false;
      } else if ( select_up && navigation.page() != Page::Startup &&
                  !lazy_chop_edit && navigation.page() != Page::TimeStretch &&
                  select_control.release( SDL_GetTicks(), menu ) ) {
        if ( chop_edit )
          chop_count = previous_chop_count;
        chop_edit = false;
        menu_editing = false;
        menu_item = 0;
      }
      if ( select_up && cherry_pick ) {
        menu = Menu::None;
        cherry_menu = true;
        cherry_menu_editing = false;
        cherry_menu_item = 0;
      } else if ( select_up && lazy_chop_edit ) {
        lazy_chop_menu = !lazy_chop_menu;
        lazy_chop_menu_editing = false;
        lazy_chop_menu_item = 0;
        ramp.release();
        held_input = 0;
        if ( lazy_chop_menu &&
             chop_markers.selected() >= chop_markers.markers().size() )
          chop_markers.select( chop_markers.markers().size() - 1 );
        if ( lazy_chop_menu ) {
          cherry_cursor = chop_markers.markers()[chop_markers.selected()];
          cherry_seek_cursor = cherry_cursor;
          cherry_seek_ramp.release();
          cherry_seek_input = 0;
        }
      }
      if ( sdl_window_focus_lost( event ) ||
           event.type == SDL_EVENT_GAMEPAD_REMOVED )
        select_control.cancel();
      if ( start ) {
        lock();
        tracks.toggle_transport();
        unlock();
      }
      const bool release = controls.released;
      if ( release ) {
        if ( audition_held && gated_audition ) {
          lock();
          sound.stop_audition();
          unlock();
        }
        audition_held = false;
        if ( preview_stream && ( navigation.page() != Page::FileExplorer ||
                                 sdl_window_focus_lost( event ) ||
                                 event.type == SDL_EVENT_GAMEPAD_REMOVED ) ) {
          SDL_LockAudioDevice( preview_stream );
          preview_sound.stop();
          SDL_UnlockAudioDevice( preview_stream );
          preview_full_playback = false;
        }
        lock();
        if ( sdl_window_focus_lost( event ) ||
             event.type == SDL_EVENT_GAMEPAD_REMOVED ||
             ( navigation.page() != Page::Soundmaker && !lazy_chop_edit ) )
          for ( auto & maker : tracks.soundmakers )
            maker->sound().release();
        unlock();
      }
      if ( !cherry_pick && !lazy_chop_edit && r2 &&
           ( up || down || repeat_up || repeat_down ) && menu == Menu::None &&
           !popup && !select_control.held() ) {
        lock();
        bool changed = tracks.select_soundmaker( down || repeat_down ? 1 : -1 );
        unlock();
        if ( changed ) {
          chop_selection.clear();
          auto & selected = *tracks.soundmakers[tracks.selected];
          if ( !selected.is_sampler || selected.group != current.group )
            group_edit = false;
          sampler = selected.is_sampler;
          multi_sampler = selected.is_multisampler || selected.is_chromatic;
          multisampler_page = 0;
          multisampler_item = 0;
          editing = event_drag = false;
          item = 0;
          sequence_row = 0;
          sequence_marquee = false;
          sequence_move_held = false;
          sequence_selection.clear();
          sequence_clipboard.clear();
          view.reset( selected.edit_sound().frames() );
          if ( sampler )
            view.fit( selected.edit_sound().start(),
                      selected.edit_sound().end() );
          if ( multi_sampler )
            view.fit( selected.edit_sound().start(),
                      selected.edit_sound().end() );
          screens.reset();
        }
        continue;
      }
      if ( !popup && !editing && menu == Menu::None && !select_control.held() &&
           !lazy_chop_edit )
        navigation.handle( event );
      else if ( event.type == SDL_EVENT_KEY_UP ||
                event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                sdl_window_focus_lost( event ) ||
                event.type == SDL_EVENT_GAMEPAD_REMOVED )
        navigation.handle( event );
      if ( navigation.page() != Page::Soundmaker )
        group_edit = false;
      if ( cancel_save && navigation.page() == Page::Soundmaker &&
           menu == Menu::None && !cherry_pick && !lazy_chop_edit &&
           has_soundmaker ) {
        if ( current.is_sampler &&
             tracks.sampler_group_size( current.group ) > 1 ) {
          group_edit = !group_edit;
          message =
            group_edit ? "Editing sampler group" : "Editing one sampler";
        } else {
          group_edit = false;
          message = "Assign this sampler to a group first";
        }
        if ( group_edit && item < 2 ) {
          editing = false;
          ramp.release();
          held_input = 0;
        }
      }
      if ( navigation.modifier() )
        continue;
      if ( navigation.page() == Page::FileExplorer && r2 &&
           ( left || right || repeat_left || repeat_right ) &&
           menu == Menu::None && !popup && !select_control.held() ) {
        if ( explorer.cycle_tab( right || repeat_right ? 1 : -1 ) )
          message.clear();
        else
          message = explorer.favorite_count() ? explorer.message()
                                              : "No favorite locations";
        explorer_ramp.release();
        explorer_input = 0;
        continue;
      }
      if ( navigation.page() == Page::Sequencer && has_soundmaker && r2 &&
           ( left || right || repeat_left || repeat_right ) &&
           menu == Menu::None && !select_control.held() ) {
        lock();
        const bool changed =
          timeline.change_sequence( right || repeat_right ? 1 : -1 );
        unlock();
        if ( changed ) {
          event_drag = false;
          sequence_marquee = false;
          sequence_move_held = false;
          sequence_selection.clear();
          sequence_row = sequence_column = 0;
          ramp.release();
          held_input = 0;
          continue;
        }
      }
      if ( menu != Menu::None ) {
        explorer_ramp.release();
        explorer_input = 0;
        row_ramp.release();
        row_input = 0;
        event_drag = false;
        if ( menu == Menu::RenameSoundmaker ) {
          if ( left || right || up || down || repeat_left || repeat_right ||
               repeat_up || repeat_down || confirm || back )
            save_error.clear();
          if ( cancel_save ) {
            menu = Menu::Page;
            menu_item = 0;
          } else if ( back && !save_name.empty() )
            save_name.pop_back();
          else if ( back ) {
            menu = Menu::Page;
            menu_item = 0;
          } else if ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down )
            name_keyboard.move( left || repeat_left, right || repeat_right,
                                up || repeat_up, down || repeat_down );
          else if ( confirm )
            name_keyboard.activate( save_name );
          else if ( trigger ) {
            if ( save_name.empty() )
              save_error = "Name cannot be empty";
            else {
              current.name = save_name;
              message = "Renamed to " + current.name;
              menu = Menu::Page;
              menu_item = 0;
            }
          }
          continue;
        }
        if ( menu == Menu::SaveProject ) {
          if ( left || right || up || down || repeat_left || repeat_right ||
               repeat_up || repeat_down || confirm || back )
            save_error.clear();
          if ( cancel_save ) {
            menu = quit_after_save ? Menu::QuitProject : Menu::Global;
            menu_item = quit_after_save ? 0 : 1;
            quit_after_save = false;
          } else if ( back && !save_name.empty() )
            save_name.pop_back();
          else if ( back ) {
            menu = quit_after_save ? Menu::QuitProject : Menu::Global;
            menu_item = quit_after_save ? 0 : 1;
            quit_after_save = false;
          } else if ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down )
            name_keyboard.move( left || repeat_left, right || repeat_right,
                                up || repeat_up, down || repeat_down );
          else if ( confirm )
            name_keyboard.activate( save_name );
          else if ( trigger ) {
            if ( !valid_project_name( save_name ) )
              save_error = "Invalid project name";
            else {
              Project project;
              project.multi = true;
              project.selected = tracks.selected;
              project.master_db = tracks.master.master_db();
              project.master_muted = tracks.master.muted();
              for ( const auto & bus : tracks.tracks ) {
                project.track_gains.push_back( bus->track_db() );
                project.track_mutes.push_back( bus->muted() );
                project.track_solos.push_back( bus->solo() );
                std::array<int, 4> effects{};
                for ( size_t slot = 0; slot < effects.size(); ++slot )
                  effects[slot] = static_cast<int>( bus->effect( slot ) );
                project.track_effects.push_back( effects );
                std::array<bool, 4> effect_enabled{};
                for ( size_t slot = 0; slot < effect_enabled.size(); ++slot )
                  effect_enabled[slot] = bus->effect_enabled( slot );
                project.track_effect_enabled.push_back( effect_enabled );
                std::array<int, 4> pre_gain{};
                for ( size_t slot = 0; slot < pre_gain.size(); ++slot )
                  pre_gain[slot] = bus->pre_gain_db( slot );
                project.track_pre_gain.push_back( pre_gain );
                std::array<CompressorSettings, 4> compressor{};
                for ( size_t slot = 0; slot < compressor.size(); ++slot )
                  compressor[slot] = bus->compressor_settings( slot );
                project.track_compressor.push_back( compressor );
                std::array<EqualizerSettings, 4> equalizer{};
                for ( size_t slot = 0; slot < equalizer.size(); ++slot )
                  equalizer[slot] = bus->equalizer_settings( slot );
                project.track_equalizer.push_back( equalizer );
                std::array<SidechainSettings, 4> sidechain{};
                for ( size_t slot = 0; slot < sidechain.size(); ++slot )
                  sidechain[slot] = bus->sidechain_settings( slot );
                project.track_sidechain.push_back( sidechain );
                std::array<DriveSettings, 4> drive{};
                for ( size_t slot = 0; slot < drive.size(); ++slot )
                  drive[slot] = bus->drive_settings( slot );
                project.track_drive.push_back( drive );
                std::array<ClipperSettings, 4> clipper{};
                for ( size_t slot = 0; slot < clipper.size(); ++slot )
                  clipper[slot] = bus->clipper_settings( slot );
                project.track_clipper.push_back( clipper );
              }
              for ( size_t slot = 0; slot < project.master_effects.size();
                    ++slot )
                project.master_effects[slot] =
                  static_cast<int>( tracks.master.effect( slot ) );
              for ( size_t slot = 0; slot < project.master_effects.size();
                    ++slot )
                project.master_effect_enabled[slot] =
                  tracks.master.effect_enabled( slot );
              for ( size_t slot = 0; slot < project.master_pre_gain.size();
                    ++slot )
                project.master_pre_gain[slot] =
                  tracks.master.pre_gain_db( slot );
              for ( size_t slot = 0; slot < project.master_compressor.size();
                    ++slot )
                project.master_compressor[slot] =
                  tracks.master.compressor_settings( slot );
              for ( size_t slot = 0; slot < project.master_equalizer.size();
                    ++slot )
                project.master_equalizer[slot] =
                  tracks.master.equalizer_settings( slot );
              for ( size_t slot = 0; slot < project.master_sidechain.size();
                    ++slot )
                project.master_sidechain[slot] =
                  tracks.master.sidechain_settings( slot );
              for ( size_t slot = 0; slot < project.master_drive.size();
                    ++slot )
                project.master_drive[slot] =
                  tracks.master.drive_settings( slot );
              for ( size_t slot = 0; slot < project.master_clipper.size();
                    ++slot )
                project.master_clipper[slot] =
                  tracks.master.clipper_settings( slot );
              lock();
              for ( const auto & maker : tracks.soundmakers ) {
                Project saved;
                saved.sampler = maker->is_sampler;
                saved.multisampler =
                  maker->is_multisampler || maker->is_chromatic;
                saved.chromatic = maker->is_chromatic;
                saved.route = maker->track;
                saved.group = maker->group;
                saved.name = maker->name;
                saved.filename = maker->filename;
                saved.sound = maker->sound().state();
                saved.sample_rate = maker->sound().sample_rate();
                saved.audio = maker->sound().samples();
                if ( maker->is_multisampler && !maker->is_chromatic )
                  for ( const auto & pad : maker->multisampler.pads() ) {
                    Project saved_pad;
                    saved_pad.name = pad.name;
                    saved_pad.sound = pad.sound.state();
                    saved_pad.sample_rate = pad.sound.sample_rate();
                    saved_pad.audio = pad.sound.samples();
                    saved.pads.push_back( std::move( saved_pad ) );
                  }
                project.soundmakers.push_back( std::move( saved ) );
              }
              unlock();
              auto path = std::filesystem::current_path() / "projects" /
                          ( save_name + ".samplerboy" );
              if ( save_project( path, project, save_error ) ) {
                project_name = save_name;
                message = "Saved " + path.filename().string();
                explorer.refresh();
                save_error = "Project saved";
                if ( quit_after_save ) {
                  quit_after_save = false;
                  running = false;
                }
              }
            }
          }
          continue;
        }
        if ( menu == Menu::ConfirmDelete ) {
          if ( back ) {
            menu = Menu::Page;
            delete_target = DeleteTarget::None;
            delete_prompt.clear();
          } else if ( confirm ) {
            if ( delete_target == DeleteTarget::Track ) {
              lock();
              const bool deleted = tracks.delete_track( delete_index );
              unlock();
              if ( deleted ) {
                if ( mixer_item >= static_cast<int>( delete_index ) )
                  mixer_item = std::max( 0, mixer_item - 1 );
                message = "Track deleted";
              } else
                message = "At least one track is required";
            } else if ( delete_target == DeleteTarget::Soundmaker ) {
              lock();
              const bool deleted = tracks.delete_selected_soundmaker();
              has_soundmaker = !tracks.soundmakers.empty();
              if ( has_soundmaker ) {
                sampler = tracks.soundmakers[tracks.selected]->is_sampler;
                multi_sampler =
                  tracks.soundmakers[tracks.selected]->is_multisampler ||
                  tracks.soundmakers[tracks.selected]->is_chromatic;
                view.reset(
                  tracks.soundmakers[tracks.selected]->edit_sound().frames() );
                if ( sampler )
                  view.fit(
                    tracks.soundmakers[tracks.selected]->edit_sound().start(),
                    tracks.soundmakers[tracks.selected]->edit_sound().end() );
                if ( multi_sampler )
                  view.fit(
                    tracks.soundmakers[tracks.selected]->edit_sound().start(),
                    tracks.soundmakers[tracks.selected]->edit_sound().end() );
              } else {
                sampler = false;
                multi_sampler = false;
                view.reset( 0 );
              }
              unlock();
              item = 0;
              sequence_row = sequence_column = 0;
              group_edit = false;
              editing = chop_edit = audition_held = event_drag = false;
              message = deleted ? "Soundmaker deleted" : "No soundmaker";
            } else if ( delete_target == DeleteTarget::Sequence ) {
              lock();
              const bool deleted = timeline.delete_sequence();
              sequence_row =
                std::min( sequence_row, timeline.sequence_rows() - 1 );
              unlock();
              sequence_column = 0;
              event_drag = false;
              message = deleted ? "Sequence deleted"
                                : "At least one sequence is required";
            } else if ( delete_target == DeleteTarget::Sample ) {
              lock();
              const bool deleted =
                tracks.soundmakers[tracks.selected]->multisampler.delete_pad(
                  delete_index );
              if ( deleted ) {
                auto & multi =
                  tracks.soundmakers[tracks.selected]->multisampler;
                multisampler_page = static_cast<int>( multi.active_pad() ) + 1;
                multisampler_item = 0;
                auto * pad = multi.pad( multi.active_pad() );
                view.reset( pad->sound.frames() );
                view.fit( pad->sound.start(), pad->sound.end() );
              }
              unlock();
              message = deleted ? "Sample deleted"
                                : "A multisampler must keep one sample";
            } else if ( delete_target == DeleteTarget::Chops ) {
              lock();
              tracks.soundmakers[tracks.selected]->sampler.clear_chops();
              unlock();
              chop_selection.clear();
              chop_count = 1;
              view.fit( sampler_sound.start(), sampler_sound.end() );
              chop_markers.clear();
              message = "Chops deleted";
            } else if ( delete_target == DeleteTarget::Chop ) {
              lock();
              const bool deleted =
                tracks.soundmakers[tracks.selected]->sampler.delete_chop(
                  delete_index );
              unlock();
              if ( deleted ) {
                chop_selection.clear();
                chop_count = std::max<int>(
                  1, static_cast<int>( sampler_sound.chop_count() ) );
                view.fit( sampler_sound.start(), sampler_sound.end() );
                chop_markers.clear();
              }
              message = deleted ? "Chop deleted" : "Chop not found";
            } else if ( delete_target == DeleteTarget::File ) {
              explorer.delete_selected_file();
              message = explorer.message();
            }
            const bool close_menu =
              delete_target == DeleteTarget::Soundmaker && !has_soundmaker;
            delete_target = DeleteTarget::None;
            delete_prompt.clear();
            menu = close_menu ? Menu::None : Menu::Page;
            menu_editing = false;
            menu_item = 0;
          }
          continue;
        }
        if ( back && chop_edit ) {
          chop_count = previous_chop_count;
          chop_edit = false;
          menu_editing = false;
          ramp.release();
        } else if ( back && menu_editing ) {
          menu_editing = false;
        } else if ( back ) {
          menu_editing = false;
          if ( menu == Menu::Settings ) {
            menu = Menu::Global;
            menu_item = 0;
          } else
            menu = Menu::None;
        } else if ( menu == Menu::Global ) {
          if ( menu_item > 4 )
            menu_item = 0;
          if ( ( up || repeat_up ) && menu_item > 0 )
            --menu_item;
          if ( ( down || repeat_down ) && menu_item < 4 )
            ++menu_item;
          if ( confirm ) {
            if ( menu_item == 1 ) {
              menu = Menu::SaveProject;
              quit_after_save = false;
              save_name = project_name;
              save_error.clear();
              name_keyboard.reset();
            } else if ( menu_item == 0 ) {
              menu = Menu::Settings;
              menu_item = 0;
            } else if ( menu_item == 2 ) {
              new_project();
            } else if ( menu_item == 3 ) {
              menu = Menu::QuitProject;
              menu_item = 0;
            } else if ( menu_item == 4 ) {
              menu = Menu::None;
              menu_item = 0;
              menu_editing = false;
              navigation.show( Page::Startup );
            }
          }
        } else if ( menu == Menu::QuitProject ) {
          if ( back ) {
            menu = Menu::Global;
            menu_item = 3;
          } else {
            if ( ( up || repeat_up ) && menu_item > 0 )
              --menu_item;
            if ( ( down || repeat_down ) && menu_item < 2 )
              ++menu_item;
            if ( confirm ) {
              if ( menu_item == 0 ) {
                menu = Menu::SaveProject;
                quit_after_save = true;
                save_name = project_name;
                save_error.clear();
                name_keyboard.reset();
              } else if ( menu_item == 1 )
                running = false;
              else {
                menu = Menu::Global;
                menu_item = 3;
              }
            }
          }
        } else if ( menu == Menu::Settings ) {
          select_menu_item( menu_item, menu_editing, 0, up || repeat_up,
                            down || repeat_down, confirm );
          if ( menu_editing && ( left || right ) )
            settings.show_controls = !settings.show_controls;
        } else if ( navigation.page() == Page::ChopSelection ) {
          menu_item = std::min( menu_item, 2 );
          if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
            --menu_item;
          else if ( !menu_editing && ( down || repeat_down ) && menu_item < 2 )
            ++menu_item;
          else if ( confirm ) {
            if ( menu_item == 0 )
              std::fill( chop_selection.begin(), chop_selection.end(), true );
            else if ( menu_item == 1 )
              std::fill( chop_selection.begin(), chop_selection.end(), false );
            menu = Menu::None;
            menu_item = 0;
            menu_editing = false;
          }
        } else if ( navigation.page() == Page::FileExplorer ) {
          std::error_code entry_error;
          const bool selected_file =
            !explorer.entries().empty() &&
            explorer.entries()[explorer.selected()].is_regular_file(
              entry_error ) &&
            !entry_error;
          const int delete_item = selected_file ? 3 : -1;
          int next_item = selected_file ? 4 : 3;
          const int move_up_item =
            explorer.can_move_favorite( -1 ) ? next_item++ : -1;
          const int move_down_item =
            explorer.can_move_favorite( 1 ) ? next_item++ : -1;
          menu_item = std::min( menu_item, next_item - 1 );
          if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
            --menu_item;
          if ( !menu_editing && ( down || repeat_down ) &&
               menu_item < next_item - 1 )
            ++menu_item;
          if ( confirm && menu_item == 2 ) {
            if ( !menu_editing ) {
              if ( explorer.is_favorite() )
                explorer.remove_favorite();
              else
                explorer.add_favorite();
              message = explorer.message();
              menu = Menu::None;
              menu_item = 0;
            }
          } else if ( confirm && menu_item == delete_item && selected_file ) {
            const auto path = explorer.entries()[explorer.selected()].path();
            delete_target = DeleteTarget::File;
            delete_prompt = "Delete " + path.filename().u8string() + "?";
            menu = Menu::ConfirmDelete;
            menu_editing = false;
          } else if ( confirm && menu_item == move_up_item ) {
            explorer.move_favorite( -1 );
            message = explorer.message();
            menu = Menu::None;
            menu_item = 0;
          } else if ( confirm && menu_item == move_down_item ) {
            explorer.move_favorite( 1 );
            message = explorer.message();
            menu = Menu::None;
            menu_item = 0;
          } else {
            if ( confirm )
              menu_editing = !menu_editing;
            if ( menu_editing &&
                 ( ( menu_item == 0 &&
                     ( left || right || repeat_left || repeat_right ) ) ||
                   ( menu_item == 1 && ( left || right ) ) ) ) {
              if ( menu_item == 0 ) {
                int sort = static_cast<int>( explorer.sort() );
                sort = ( sort + ( left || repeat_left ? 3 : 1 ) ) % 4;
                explorer.set_sort( static_cast<FileSort>( sort ),
                                   explorer.descending() );
              } else
                explorer.set_sort( explorer.sort(), !explorer.descending() );
            }
          }
        } else if ( navigation.page() == Page::Sequencer ) {
          if ( menu_item >= 5 ) {
            if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
              --menu_item;
            if ( !menu_editing && ( down || repeat_down ) && menu_item < 12 )
              ++menu_item;
            if ( confirm && !menu_editing && menu_item == 5 &&
                 has_soundmaker ) {
              menu = Menu::None;
              if ( export_sequence_wav( tracks, project_name,
                                        std::filesystem::current_path() /
                                          "exports",
                                        stream, message ) )
                popup = true;
            } else if ( confirm && !menu_editing && menu_item == 6 &&
                        has_soundmaker ) {
              bounce_sequence = true;
              bounce_row = 0;
              menu_editing = false;
              menu = Menu::None;
              navigation.show( Page::Bounce );
            } else if ( confirm && !menu_editing && menu_item == 7 &&
                        has_soundmaker ) {
              lock();
              timeline.create_sequence();
              unlock();
              sequence_row = sequence_column = 0;
              event_drag = false;
              sequence_selection.clear();
            } else if ( confirm && !menu_editing && menu_item == 8 &&
                        has_soundmaker ) {
              if ( timeline.sequence_count() > 1 ) {
                delete_target = DeleteTarget::Sequence;
                delete_index = timeline.sequence_index();
                delete_prompt =
                  "Delete sequence " + std::to_string( delete_index + 1 ) + "?";
                menu = Menu::ConfirmDelete;
              } else
                message = "At least one sequence is required";
            } else if ( confirm && !menu_editing && has_soundmaker &&
                        menu_item == 12 ) {
              if ( timeline.sequence_count() < 2 ) {
                message = "Create another sequence first";
              } else {
                sequence_append_target =
                  ( timeline.sequence_index() + 1 ) % timeline.sequence_count();
                menu_editing = true;
              }
            } else if ( confirm && menu_editing && has_soundmaker &&
                        menu_item == 12 ) {
              lock();
              const bool changed =
                timeline.append_sequence_to( sequence_append_target );
              const size_t destination = sequence_append_target;
              unlock();
              menu_editing = false;
              message = changed ? "Appended to sequence " +
                                    std::to_string( destination + 1 )
                                : "Cannot append to that sequence";
              if ( changed ) {
                sequence_row = sequence_column = 0;
                event_drag = false;
                sequence_selection.clear();
              }
            } else if ( confirm && !menu_editing && has_soundmaker &&
                        menu_item >= 9 && menu_item <= 11 ) {
              lock();
              const bool changed =
                menu_item == 9    ? timeline.double_sequence_length()
                : menu_item == 10 ? timeline.half_sequence_length()
                                  : timeline.duplicate_sequence();
              unlock();
              message = changed
                          ? ( menu_item == 9    ? "Sequence doubled"
                              : menu_item == 10 ? "Sequence halved"
                                                : "Sequence duplicated" )
                          : ( menu_item == 9    ? "Cannot double sequence"
                              : menu_item == 10 ? "Cannot halve sequence"
                                                : "Maximum 64 sequences" );
              if ( changed ) {
                sequence_row = sequence_column = 0;
                event_drag = false;
                sequence_selection.clear();
              }
            }
          } else
            select_menu_item( menu_item, menu_editing, 7, up || repeat_up,
                              down || repeat_down, confirm );
          if ( menu_editing && ( left || right || up || down ) &&
               ( menu_item == 0 || menu_item == 2 ) ) {
            const int direction = ( right || up ) ? 1 : -1;
            const bool coarse = up || down;
            ramp.press( direction, coarse, SDL_GetTicks() );
            held_input = input;
            lock();
            if ( menu_item == 0 )
              tracks.adjust_tempo( ramp.initial() );
            else
              tracks.adjust_sequence_bars( ramp.initial() );
            unlock();
          } else if ( menu_editing &&
                      ( left || right || repeat_left || repeat_right ) &&
                      menu_item == 1 ) {
            if ( ( right || repeat_right ) &&
                 snap_index + 1 < snap_options.size() )
              ++snap_index;
            if ( ( left || repeat_left ) && snap_index > 0 )
              --snap_index;
            if ( snap_index != 0 )
              grid_snap_index = snap_index;
            sequence_column = sequence_column / snap_options[snap_index].ticks *
                              snap_options[snap_index].ticks;
          } else if ( menu_editing && ( left || right ) && menu_item == 3 ) {
            gated_audition = !gated_audition;
          } else if ( menu_editing && ( left || right ) && menu_item == 4 ) {
            follow_playhead = !follow_playhead;
          } else if ( menu_editing &&
                      ( left || right || repeat_left || repeat_right ) &&
                      menu_item == 12 && timeline.sequence_count() > 1 ) {
            const size_t count = timeline.sequence_count();
            size_t relative =
              ( sequence_append_target + count - timeline.sequence_index() ) %
              count;
            relative = right || repeat_right
                         ? relative % ( count - 1 ) + 1
                         : ( relative <= 1 ? count - 1 : relative - 1 );
            sequence_append_target =
              ( timeline.sequence_index() + relative ) % count;
          }
        } else if ( navigation.page() == Page::EffectsMixer ) {
          if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
            --menu_item;
          if ( !menu_editing && ( down || repeat_down ) && menu_item < 1 )
            ++menu_item;
          if ( confirm && menu_item == 0 ) {
            lock();
            const bool added = tracks.add_track();
            unlock();
            message =
              added ? "Added track " + std::to_string( tracks.tracks.size() )
                    : "Maximum 64 tracks";
          } else if ( confirm && menu_item == 1 ) {
            if ( mixer_item >= static_cast<int>( tracks.tracks.size() ) )
              message = "Select a track first";
            else if ( tracks.tracks.size() == 1 )
              message = "At least one track is required";
            else {
              delete_target = DeleteTarget::Track;
              delete_index = static_cast<size_t>( mixer_item );
              delete_prompt =
                "Delete track " + std::to_string( delete_index + 1 ) + "?";
              menu = Menu::ConfirmDelete;
            }
          }
        } else if ( navigation.page() == Page::Chop && has_soundmaker &&
                    sampler ) {
          const int last_item =
            chop_mode == ChopMode::Lazy && chop_markers.markers().empty() ? 1
                                                                          : 2;
          if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
            --menu_item;
          if ( !menu_editing && ( down || repeat_down ) &&
               menu_item < last_item )
            ++menu_item;
          if ( confirm && menu_item == 0 ) {
            menu_editing = !menu_editing;
            chop_edit = false;
          } else if ( confirm && menu_item == 1 ) {
            if ( chop_mode == ChopMode::Lazy ) {
              begin_lazy_chop( sampler_sound );
              if ( lazy_chop_edit )
                menu = Menu::None;
              menu_editing = false;
            } else {
              if ( !menu_editing )
                previous_chop_count = chop_count;
              menu_editing = !menu_editing;
              chop_edit = menu_editing;
            }
          } else if ( confirm && menu_item == 2 &&
                      !( chop_mode == ChopMode::Lazy &&
                         chop_markers.markers().empty() ) ) {
            if ( chop_mode == ChopMode::Lazy )
              apply_lazy_chop( sampler_sound );
            else {
              auto regions = sampler_sound.chop_regions(
                static_cast<size_t>( chop_count ), chop_mode );
              if ( regions.empty() )
                message = "Select the main range first";
              else {
                lock();
                sampler_sound.set_chops( std::move( regions ) );
                unlock();
                chop_selection.clear();
                chop_count = static_cast<int>( sampler_sound.chop_count() );
                chop_markers.clear();
                message =
                  std::string( "Applied: " ) +
                  ( chop_mode == ChopMode::Equal ? "Equal" : "Transient" );
              }
            }
            menu = Menu::None;
            menu_editing = chop_edit = false;
          } else if ( menu_editing && menu_item == 0 &&
                      ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            adjust_chop_mode( ramp.initial() );
          } else if ( chop_edit && ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            adjust_chop_count( ramp.initial() );
          }
        } else if ( navigation.page() == Page::Soundmaker && has_soundmaker ) {
          {
            const bool main_sampler =
              sampler && sampler_sound.chop_index() == 0;
            const int menu_shift =
              main_sampler && sampler_sound.chop_count() ? 1 : 0;
            const int track_item = menu_shift;
            const int group_item = 1 + menu_shift;
            const int chop_item = 2 + menu_shift;
            const int link_item = ( main_sampler ? 3 : 2 ) + menu_shift;
            const int poly_item = multi_sampler ? 1
                                  : sampler     ? link_item + 1
                                                : 1;
            const int sample_rate_item = sampler ? poly_item + 1 : -1;
            const int add_sample_item = multi_sampler ? 2 : 1;
            const int duplicate_sample_item =
              multi_sampler && !current.is_chromatic ? 3 : -1;
            const int delete_sample_item =
              multi_sampler && !current.is_chromatic ? 4 : -1;
            const int replace_sample_item =
              multi_sampler ? ( current.is_chromatic ? 2 : 5 ) : -1;
            const int stretch_page_item =
              multi_sampler ? ( current.is_chromatic ? 3 : 6 )
                            : poly_item + 1 + ( sampler ? 1 : 0 );
            const int normalize_item = multi_sampler
                                         ? ( current.is_chromatic ? 4 : 7 )
                                         : stretch_page_item + 1;
            const int select_chops_item = menu_shift ? 0 : -1;
            const int cherry_item = multi_sampler ? -1 : normalize_item + 1;
            const int extract_chop_item =
              sampler && !main_sampler ? cherry_item + 1 : -1;
            const int duplicate_chop_item =
              sampler && !main_sampler ? cherry_item + 2 : -1;
            const int delete_chop_item =
              sampler && !main_sampler ? cherry_item + 3 : -1;
            const int delete_all_chops_item =
              sampler && sampler_sound.chop_count()
                ? cherry_item + 1 + ( extract_chop_item >= 0 ) +
                    ( duplicate_chop_item >= 0 ) + ( delete_chop_item >= 0 )
                : -1;
            const int bounce_item =
              multi_sampler
                ? ( current.is_chromatic ? 5 : 8 )
                : cherry_item + 1 + ( extract_chop_item >= 0 ) +
                    ( duplicate_chop_item >= 0 ) + ( delete_chop_item >= 0 ) +
                    ( delete_all_chops_item >= 0 );
            const int rename_item = bounce_item + 1;
            const int delete_item = rename_item + 1;
            const int last_item = delete_item;
            if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 )
              --menu_item;
            if ( !menu_editing && ( down || repeat_down ) &&
                 menu_item < last_item )
              ++menu_item;
            if ( confirm &&
                 ( menu_item == track_item ||
                   ( sampler && menu_item == group_item ) ||
                   ( sampler && !group_edit && menu_item == link_item ) ||
                   ( menu_item == poly_item ) ||
                   ( sampler && menu_item == sample_rate_item ) ) )
              menu_editing = !menu_editing;
            if ( menu_item == track_item && menu_editing &&
                 ( left || right || repeat_left || repeat_right ) ) {
              lock();
              current.track =
                ( current.track + tracks.tracks.size() +
                  ( right || repeat_right ? 1 : tracks.tracks.size() - 1 ) ) %
                tracks.tracks.size();
              if ( group_edit )
                each_sampler_in_group(
                  current.group,
                  [&]( Soundmaker & maker ) { maker.track = current.track; } );
              unlock();
            }
            if ( sampler && menu_item == group_item && menu_editing &&
                 ( left || right || repeat_left || repeat_right ) ) {
              const size_t next_group = tracks.next_sampler_group();
              if ( right || repeat_right )
                current.group =
                  current.group >= next_group ? 0 : current.group + 1;
              else
                current.group = current.group ? current.group - 1 : next_group;
              group_edit = false;
            }
            if ( confirm && !menu_editing && main_sampler &&
                 menu_item == chop_item ) {
              if ( group_edit )
                message = "Turn off group edit to chop";
              else {
                menu = Menu::None;
                menu_item = 0;
                navigation.show( Page::Chop );
              }
            } else if ( confirm && !menu_editing && multi_sampler &&
                        !current.is_chromatic &&
                        menu_item == add_sample_item ) {
              menu = Menu::None;
              startup_file_browser = false;
              navigation.show( Page::FileExplorer );
            } else if ( confirm && !menu_editing &&
                        menu_item == duplicate_sample_item ) {
              lock();
              const bool duplicated = current.multisampler.duplicate_pad(
                current.multisampler.active_pad() );
              if ( duplicated ) {
                const auto * pad =
                  current.multisampler.pad( current.multisampler.active_pad() );
                view.fit( pad->sound.start(), pad->sound.end() );
              }
              unlock();
              message = duplicated ? "Sample duplicated"
                                   : "Cannot duplicate sample (64 maximum)";
            } else if ( confirm && !menu_editing &&
                        menu_item == delete_sample_item ) {
              if ( current.multisampler.pads().size() <= 1 ) {
                message = "A multisampler must keep one sample";
              } else {
                delete_target = DeleteTarget::Sample;
                delete_index = current.multisampler.active_pad();
                const auto * pad = current.multisampler.pad( delete_index );
                delete_prompt = "Delete sample " + pad->name + "?";
                menu = Menu::ConfirmDelete;
              }
            } else if ( confirm && !menu_editing && multi_sampler &&
                        menu_item == replace_sample_item ) {
              menu = Menu::None;
              replace_sample_pending = true;
              startup_file_browser = false;
              navigation.show( Page::FileExplorer );
            } else if ( confirm && !menu_editing &&
                        menu_item == stretch_page_item ) {
              menu = Menu::None;
              menu_item = 0;
              menu_editing = false;
              if ( main_sampler && begin_batch_stretch( sampler_sound ) ) {
                message = "Time Stretch selected chops";
              } else {
                batch_chop_stretch = false;
                navigation.show( Page::TimeStretch );
                view.fit( edit_sound.start(), edit_sound.end() );
              }
            } else if ( confirm && !menu_editing &&
                        menu_item == normalize_item ) {
              lock();
              bool normalized = false;
              if ( multi_sampler ) {
                auto & pads = current.row_sampler().pads();
                if ( current.is_multisampler && multisampler_page == 0 ) {
                  for ( auto & pad : pads )
                    normalized |= normalize_gain( pad.sound, pad.sound.start(),
                                                  pad.sound.end() );
                } else if ( auto * pad = current.row_sampler().pad(
                              current.row_sampler().active_pad() ) ) {
                  normalized = normalize_gain( pad->sound, pad->sound.start(),
                                               pad->sound.end() );
                }
              } else if ( has_selected_chops( current ) ) {
                each_selected_chop( current, [&]( size_t index ) {
                  const auto region = sampler_sound.chops()[index];
                  const int gain = normalized_gain( sampler_sound, region.first,
                                                    region.second );
                  if ( gain != -1000 ) {
                    sampler_sound.set_chop_gain_db( index, gain );
                    normalized = true;
                  }
                } );
              } else {
                normalized = normalize_gain( edit_sound, edit_sound.start(),
                                             edit_sound.end() );
              }
              unlock();
              message = normalized ? "Normalized" : "No audio to normalize";
            } else if ( confirm && !menu_editing &&
                        menu_item == select_chops_item ) {
              if ( chop_selection.size() != sampler_sound.chop_count() )
                chop_selection.assign( sampler_sound.chop_count(), false );
              chop_selection_index = std::min( chop_selection_index,
                                               sampler_sound.chop_count() - 1 );
              batch_chop_stretch = false;
              menu = Menu::None;
              navigation.show( Page::ChopSelection );
              view.fit( sampler_sound.start(), sampler_sound.end() );
            } else if ( confirm && !menu_editing && menu_item == cherry_item ) {
              cherry_pick = true;
              group_edit = false;
              cherry_pending = cherry_exit = false;
              cherry_regions = sound.cherry_regions();
              cherry_selected = 0;
              cherry_cursor = 0;
              cherry_play_start = 0;
              menu = Menu::None;
              view.reset( sound.frames() );
              lock();
              sound.seek( 0 );
              unlock();
            } else if ( confirm && !menu_editing &&
                        menu_item == extract_chop_item ) {
              lock();
              auto extracted = sampler_sound.extract_current_range();
              unlock();
              if ( !extracted.frames() ) {
                message = "Chop has no audio to extract";
              } else {
                auto added = std::make_unique<Soundmaker>();
                added->is_sampler = true;
                added->track = current.track;
                added->filename = current.filename;
                added->sampler = std::move( extracted );
                lock();
                tracks.add_soundmaker( std::move( added ) );
                size_t instance = 1;
                for ( const auto & maker : tracks.soundmakers )
                  if ( maker->is_sampler &&
                       maker.get() !=
                         tracks.soundmakers[tracks.selected].get() )
                    ++instance;
                tracks.soundmakers[tracks.selected]->name =
                  "Sampler " + std::to_string( instance );
                unlock();
                sampler = true;
                multi_sampler = false;
                item = 0;
                view.reset(
                  tracks.soundmakers[tracks.selected]->sampler.frames() );
                view.fit( 0,
                          tracks.soundmakers[tracks.selected]->sampler.end() );
                menu = Menu::None;
                message = "Extracted chop to new Sampler";
              }
            } else if ( confirm && !menu_editing &&
                        menu_item == duplicate_chop_item ) {
              lock();
              auto duplicate = sampler_sound.state();
              const size_t source = sampler_sound.chop_index() - 1;
              if ( duplicate.chops.size() >= 64 ) {
                message = "Sampler holds up to 64 chops";
              } else {
                duplicate.chops.push_back( duplicate.chops[source] );
                duplicate.chop_parameters.push_back(
                  duplicate.chop_parameters[source] );
                sampler_sound.apply_state( duplicate );
                for ( size_t i = 0; i < sampler_sound.chop_count(); ++i )
                  sampler_sound.select_chop( 1 );
                chop_count = static_cast<int>( sampler_sound.chop_count() );
                chop_selection.clear();
                view.fit( sampler_sound.start(), sampler_sound.end() );
                message = "Chop duplicated";
              }
              unlock();
            } else if ( confirm && !menu_editing &&
                        menu_item == delete_chop_item ) {
              delete_target = DeleteTarget::Chop;
              delete_index = sampler_sound.chop_index() - 1;
              delete_prompt =
                "Delete chop " + std::to_string( delete_index + 1 ) + "?";
              menu = Menu::ConfirmDelete;
            } else if ( confirm && !menu_editing &&
                        menu_item == delete_all_chops_item ) {
              delete_target = DeleteTarget::Chops;
              delete_prompt = "Delete all chops?";
              menu = Menu::ConfirmDelete;
            } else if ( confirm && !menu_editing && menu_item == bounce_item ) {
              bounce_sequence = false;
              bounce_row = 0;
              navigation.show( Page::Bounce );
              menu = Menu::None;
            } else if ( confirm && !menu_editing && menu_item == rename_item ) {
              save_name = current.name;
              save_error.clear();
              name_keyboard.reset();
              menu = Menu::RenameSoundmaker;
            } else if ( confirm && !menu_editing && menu_item == delete_item ) {
              delete_target = DeleteTarget::Soundmaker;
              delete_index = tracks.selected;
              delete_prompt =
                "Delete " +
                ( current.name.empty() ? "soundmaker" : current.name ) + "?";
              menu = Menu::ConfirmDelete;
            }
            if ( menu_editing && sampler && !group_edit &&
                 menu_item == link_item && ( left || right ) ) {
              lock();
              sampler_sound.toggle_chop_link();
              unlock();
            }
            if ( menu_editing && menu_item == poly_item && ( left || right ) ) {
              lock();
              if ( current.is_multisampler && multisampler_page != 0 ) {
                if ( auto * pad = current.multisampler.pad(
                       current.multisampler.active_pad() ) )
                  pad->sound.set_polyphonic( !pad->sound.polyphonic() );
              } else if ( current.is_chromatic ) {
                const bool polyphonic = !current.chromatic.polyphonic();
                current.chromatic.set_polyphonic( polyphonic );
                for ( auto & pad : current.chromatic.pads() )
                  pad.sound.set_polyphonic( polyphonic );
              } else if ( has_selected_chops( current ) ) {
                const auto & params = sampler_sound.chop_parameters();
                const auto first = std::find( chop_selection.begin(),
                                              chop_selection.end(), true );
                const size_t first_index =
                  static_cast<size_t>( first - chop_selection.begin() );
                const bool polyphonic = !params[first_index].polyphonic;
                each_selected_chop( current, [&]( size_t index ) {
                  sampler_sound.set_chop_polyphonic( index, polyphonic );
                } );
              } else
                sound.set_polyphonic( !sound.polyphonic() );
              unlock();
            }
            if ( menu_editing && sampler && menu_item == sample_rate_item &&
                 ( left || right || repeat_left || repeat_right ) ) {
              constexpr int rates[] = { 24000, 12000, 8000, 6000, 4000, 2000 };
              std::vector<int> choices{ 0 };
              for ( int rate : rates )
                if ( rate < sampler_sound.sample_rate() )
                  choices.push_back( rate );
              auto selected =
                std::find( choices.begin(), choices.end(),
                           sampler_sound.sample_rate_reduction() );
              int index = selected == choices.end()
                            ? 0
                            : static_cast<int>( selected - choices.begin() );
              index = std::clamp( index + ( right || repeat_right ? 1 : -1 ), 0,
                                  static_cast<int>( choices.size() ) - 1 );
              lock();
              sampler_sound.set_sample_rate_reduction( choices[index] );
              unlock();
            }
          }
        }
        continue;
      }
      if ( select || select_up || select_control.held() )
        continue;
      if ( navigation.page() == Page::Sequencer ) {
        if ( back && sequence_marquee && menu == Menu::None && !popup ) {
          sequence_selection.clear();
          sequence_row = marquee_row;
          sequence_column = marquee_column;
          sequence_marquee = false;
          sequence_move_held = false;
        }
        if ( y && menu == Menu::None && !popup && !select_control.held() &&
             !r2 ) {
          if ( sequence_marquee ) {
            const size_t first_row = std::min( marquee_row, sequence_row );
            const size_t last_row = std::max( marquee_row, sequence_row );
            const size_t first_col =
              std::min( marquee_column, sequence_column );
            const size_t last_col = std::max( marquee_column, sequence_column );
            lock();
            sequence_selection = sequence_events_in_region(
              sound, first_row, last_row, first_col, last_col );
            sequence_clipboard.clear();
            if ( !sequence_selection.empty() ) {
              size_t min_row = sound.sequence_rows(),
                     min_col = AudioSoundmaker::sequence_length;
              for ( const auto [row, col] : sequence_selection ) {
                min_row = std::min( min_row, row );
                min_col = std::min( min_col, col );
              }
              for ( const auto [row, col] : sequence_selection )
                sequence_clipboard.push_back(
                  { row - min_row, col - min_col,
                    sound.event_length( row, col ) } );
            }
            unlock();
            sequence_selection.clear();
            sequence_row = marquee_row;
            sequence_column = marquee_column;
            sequence_marquee = false;
            sequence_move_held = false;
          } else {
            sequence_marquee = true;
            marquee_row = sequence_row;
            marquee_column = sequence_column;
            sequence_selection.clear();
            sequence_move_held = false;
            event_drag = false;
          }
        }
        if ( trigger && r2 && menu == Menu::None && !popup &&
             !select_control.held() ) {
          if ( snap_index == 0 )
            snap_index = grid_snap_index;
          else {
            grid_snap_index = snap_index;
            snap_index = 0;
          }
        }
        lock();
        sequence_row = std::min( sequence_row, sound.sequence_rows() - 1 );
        if ( confirm && ( sequence_marquee || !sequence_selection.empty() ) )
          sequence_move_held = true;
        const bool deleting_marquee = trigger && sequence_marquee && !r2;
        if ( deleting_marquee ) {
          for ( const auto [row, col] : sequence_selection )
            sound.remove_event( row, col );
          sequence_selection.clear();
          sequence_row = marquee_row;
          sequence_column = marquee_column;
          sequence_marquee = false;
          sequence_move_held = false;
        }
        if ( trigger && has_soundmaker && !audition_held && !r2 &&
             !sequence_marquee && !deleting_marquee &&
             sequence_selection.empty() ) {
          sound.audition( sequence_row, gated_audition );
          audition_held = true;
        }
        if ( up || down ) {
          row_ramp.press( down ? 1 : -1, false, SDL_GetTicks() );
          row_input = input;
          const int delta = row_ramp.initial();
          if ( sequence_move_held && !sequence_selection.empty() ) {
            const int direction = delta > 0 ? 1 : -1;
            for ( int i = 0; i < std::abs( delta ); ++i ) {
              if ( !translate_sequence_events( sound, sequence_selection,
                                               direction, 0 ) )
                break;
              sequence_row = static_cast<size_t>(
                std::clamp( static_cast<int>( sequence_row ) + direction, 0,
                            static_cast<int>( sound.sequence_rows() ) - 1 ) );
              if ( sequence_marquee )
                marquee_row = static_cast<size_t>(
                  std::clamp( static_cast<int>( marquee_row ) + direction, 0,
                              static_cast<int>( sound.sequence_rows() ) - 1 ) );
            }
          } else
            move_sequence_rows( sound, sequence_row, delta, event_drag,
                                drag_row, drag_start );
        }
        const size_t snap = snap_options[snap_index].ticks;
        if ( left || right ) {
          column_ramp.press( right ? 1 : -1, false, SDL_GetTicks() );
          column_input = input;
          const int delta = column_ramp.initial();
          if ( sequence_move_held && !sequence_selection.empty() ) {
            const int direction = delta > 0 ? 1 : -1;
            for ( int i = 0; i < std::abs( delta ); ++i ) {
              const size_t step =
                move_sequence_column( sequence_column, direction, snap );
              const int shift =
                static_cast<int>( step ) - static_cast<int>( sequence_column );
              if ( !translate_sequence_events( sound, sequence_selection, 0,
                                               shift ) )
                break;
              sequence_column = step;
              if ( sequence_marquee )
                marquee_column = static_cast<size_t>( std::clamp(
                  static_cast<int>( marquee_column ) + shift, 0,
                  static_cast<int>( AudioSoundmaker::sequence_length ) - 1 ) );
            }
          } else
            sequence_column =
              std::max( event_drag ? drag_start : size_t( 0 ),
                        move_sequence_column( sequence_column, delta, snap ) );
        }
        if ( event_drag && ( left || right ) )
          sequence_column = resize_snapped_event( sound, drag_row, drag_start,
                                                  sequence_column, snap );
        if ( confirm && has_soundmaker && !sequence_marquee &&
             sequence_selection.empty() ) {
          event_drag =
            place_snapped_event( sound, sequence_row, sequence_column, snap );
          drag_row = sequence_row;
          drag_start = sequence_column;
        }
        if ( y && r2 && menu == Menu::None && !popup &&
             !select_control.held() && !sequence_marquee &&
             !sequence_clipboard.empty() ) {
          for ( const auto & event : sequence_clipboard ) {
            const size_t row = sequence_row + event[0],
                         col = sequence_column + event[1];
            if ( row >= sound.sequence_rows() ||
                 col + event[2] > AudioSoundmaker::sequence_length )
              continue;
            bool clear = true;
            for ( size_t t = col; t < col + event[2]; ++t )
              if ( sound.event_length( row, t ) )
                clear = false;
            if ( clear && sound.place_event( row, col ) )
              sound.resize_event( row, col, event[2] );
          }
        }
        if ( r2 && zoom_out )
          sequence_row_height = std::max<size_t>( sequence_row_height - 2, 10 );
        else if ( r2 && zoom_in )
          sequence_row_height = std::min<size_t>( sequence_row_height + 2, 28 );
        else if ( zoom_out )
          zoom_steps = sequence_zoom( zoom_steps, false,
                                      sound.sequence_bars() *
                                        AudioSoundmaker::ticks_per_bar );
        else if ( zoom_in )
          zoom_steps = sequence_zoom( zoom_steps, true,
                                      sound.sequence_bars() *
                                        AudioSoundmaker::ticks_per_bar );
        if ( sequence_marquee ) {
          const size_t first_row = std::min( marquee_row, sequence_row );
          const size_t last_row = std::max( marquee_row, sequence_row );
          const size_t first_col = std::min( marquee_column, sequence_column );
          const size_t last_col = std::max( marquee_column, sequence_column );
          sequence_selection = sequence_events_in_region(
            sound, first_row, last_row, first_col, last_col );
        }
        unlock();
      } else if ( navigation.page() == Page::TrackEffects ) {
        if ( y_up ) {
          if ( !effect_reorder_chord ) {
            lock();
            Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                            ? *tracks.tracks[mixer_item]
                            : tracks.master;
            const size_t slot = static_cast<size_t>( effect_slot );
            bus.set_effect_enabled( slot, !bus.effect_enabled( slot ) );
            unlock();
          }
          effect_reorder_chord = false;
        } else if ( y_held && ( up || down || repeat_up || repeat_down ) ) {
          effect_reorder_chord = true;
          const int next_slot = effect_slot + ( up || repeat_up ? -1 : 1 );
          if ( next_slot >= 0 && next_slot < 4 ) {
            lock();
            Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                            ? *tracks.tracks[mixer_item]
                            : tracks.master;
            bus.swap_effects( static_cast<size_t>( effect_slot ),
                              static_cast<size_t>( next_slot ) );
            unlock();
            effect_slot = next_slot;
          }
        } else if ( back )
          navigation.show( Page::EffectsMixer );
        else if ( up || repeat_up )
          effect_slot = ( effect_slot + 3 ) % 4;
        else if ( down || repeat_down )
          effect_slot = ( effect_slot + 1 ) % 4;
        else if ( trigger ) {
          lock();
          const Effect effect =
            ( mixer_item < static_cast<int>( tracks.tracks.size() )
                ? tracks.tracks[mixer_item]->effect(
                    static_cast<size_t>( effect_slot ) )
                : tracks.master.effect( static_cast<size_t>( effect_slot ) ) );
          unlock();
          if ( effect == Effect::Limiter ) {
            limiter_editing = false;
            navigation.show( Page::Limiter );
          } else if ( effect == Effect::Compressor ) {
            compressor_parameter = 0;
            compressor_editing = false;
            navigation.show( Page::Compressor );
          } else if ( effect == Effect::Equalizer ) {
            equalizer_band = 0;
            equalizer_editing = false;
            navigation.show( Page::Equalizer );
          } else if ( effect == Effect::Sidechain ) {
            sidechain_parameter = 0;
            sidechain_editing = false;
            navigation.show( Page::Sidechain );
          } else if ( effect == Effect::Drive ) {
            drive_parameter = 0;
            drive_editing = false;
            navigation.show( Page::Drive );
          } else if ( effect == Effect::Clipper ) {
            clipper_parameter = 0;
            clipper_editing = false;
            navigation.show( Page::Clipper );
          }
        } else if ( confirm ) {
          lock();
          const Effect current_effect =
            mixer_item < static_cast<int>( tracks.tracks.size() )
              ? tracks.tracks[mixer_item]->effect(
                  static_cast<size_t>( effect_slot ) )
              : tracks.master.effect( static_cast<size_t>( effect_slot ) );
          unlock();
          effect_option = current_effect == Effect::None
                            ? static_cast<int>( Effect::Limiter )
                            : static_cast<int>( current_effect );
          navigation.show( Page::EffectSelector );
        }
      } else if ( navigation.page() == Page::EffectSelector ) {
        if ( back )
          navigation.show( Page::TrackEffects );
        else if ( up || down || repeat_up || repeat_down )
          effect_option = ( effect_option + ( up || repeat_up ? 6 : 1 ) ) % 7;
        else if ( confirm ) {
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          bus.set_effect( static_cast<size_t>( effect_slot ),
                          static_cast<Effect>( effect_option ) );
          unlock();
          navigation.show( Page::TrackEffects );
          message = effect_option == static_cast<int>( Effect::Limiter )
                      ? "Limiter added"
                    : effect_option == static_cast<int>( Effect::Compressor )
                      ? "Compressor added"
                    : effect_option == static_cast<int>( Effect::Equalizer )
                      ? "Equalizer added"
                    : effect_option == static_cast<int>( Effect::Sidechain )
                      ? "Sidechain added"
                    : effect_option == static_cast<int>( Effect::Drive )
                      ? "Drive added"
                    : effect_option == static_cast<int>( Effect::Clipper )
                      ? "Clipper added"
                      : "Effect removed";
        }
      } else if ( navigation.page() == Page::Limiter ) {
        if ( back ) {
          if ( limiter_editing )
            limiter_editing = false;
          else
            navigation.show( Page::TrackEffects );
        } else if ( confirm ) {
          limiter_editing = !limiter_editing;
        } else if ( limiter_editing &&
                    ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) ) {
          const int delta = ( right || repeat_right ? 1
                              : left || repeat_left ? -1
                                                    : 0 ) +
                            ( up || repeat_up       ? 5
                              : down || repeat_down ? -5
                                                    : 0 );
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          bus.set_pre_gain_db(
            static_cast<size_t>( effect_slot ),
            bus.pre_gain_db( static_cast<size_t>( effect_slot ) ) + delta );
          unlock();
        }
      } else if ( navigation.page() == Page::Compressor ) {
        if ( back ) {
          if ( compressor_editing )
            compressor_editing = false;
          else
            navigation.show( Page::TrackEffects );
        } else if ( ( up || repeat_up ) && !compressor_editing ) {
          compressor_parameter = ( compressor_parameter + 5 ) % 6;
        } else if ( ( down || repeat_down ) && !compressor_editing ) {
          compressor_parameter = ( compressor_parameter + 1 ) % 6;
        } else if ( confirm ) {
          compressor_editing = !compressor_editing;
        } else if ( compressor_editing &&
                    ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) ) {
          const int fine = right || repeat_right ? 1
                           : left || repeat_left ? -1
                                                 : 0;
          const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          auto settings =
            bus.compressor_settings( static_cast<size_t>( effect_slot ) );
          switch ( compressor_parameter ) {
            case 0:
              bus.set_pre_gain_db(
                static_cast<size_t>( effect_slot ),
                bus.pre_gain_db( static_cast<size_t>( effect_slot ) ) + fine +
                  coarse * 5 );
              break;
            case 1:
              settings.threshold_db += fine + coarse * 5;
              break;
            case 2:
              settings.ratio_tenths += fine + coarse * 10;
              break;
            case 3:
              settings.attack_ms += fine + coarse * 10;
              break;
            case 4:
              settings.release_ms += fine + coarse * 10;
              break;
            case 5:
              settings.post_gain_db += fine + coarse * 5;
              break;
          }
          bus.set_compressor_settings( static_cast<size_t>( effect_slot ),
                                       settings );
          unlock();
        }
      } else if ( navigation.page() == Page::Sidechain ) {
        if ( back ) {
          if ( sidechain_editing )
            sidechain_editing = false;
          else
            navigation.show( Page::TrackEffects );
        } else if ( !sidechain_editing &&
                    ( up || down || repeat_up || repeat_down ) ) {
          sidechain_parameter =
            ( sidechain_parameter + ( up || repeat_up ? 4 : 1 ) ) % 5;
        } else if ( confirm ) {
          sidechain_editing = !sidechain_editing;
        } else if ( sidechain_editing &&
                    ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) ) {
          const int fine = right || repeat_right ? 1
                           : left || repeat_left ? -1
                                                 : 0;
          const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          auto settings =
            bus.sidechain_settings( static_cast<size_t>( effect_slot ) );
          if ( sidechain_parameter == 0 ) {
            const int count = static_cast<int>( tracks.tracks.size() );
            const int source = static_cast<int>( settings.source_track );
            settings.source_track = static_cast<size_t>(
              ( source + fine + coarse * 5 + count * 100 ) % count );
          } else if ( sidechain_parameter == 1 )
            settings.threshold_db += fine + coarse * 5;
          else if ( sidechain_parameter == 2 )
            settings.ratio_tenths += fine + coarse * 10;
          else if ( sidechain_parameter == 3 )
            settings.attack_ms += fine + coarse * 10;
          else
            settings.release_ms += fine + coarse * 10;
          bus.set_sidechain_settings( static_cast<size_t>( effect_slot ),
                                      settings );
          unlock();
        }
      } else if ( navigation.page() == Page::Drive ) {
        if ( back ) {
          if ( drive_editing )
            drive_editing = false;
          else
            navigation.show( Page::TrackEffects );
        } else if ( !drive_editing &&
                    ( up || down || repeat_up || repeat_down ) ) {
          drive_parameter =
            ( drive_parameter + ( up || repeat_up ? 2 : 1 ) ) % 3;
        } else if ( confirm ) {
          drive_editing = !drive_editing;
        } else if ( drive_editing &&
                    ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) ) {
          const int fine = right || repeat_right ? 1
                           : left || repeat_left ? -1
                                                 : 0;
          const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          auto settings =
            bus.drive_settings( static_cast<size_t>( effect_slot ) );
          if ( drive_parameter == 0 )
            settings.drive += fine + coarse * 10;
          else if ( drive_parameter == 1 )
            settings.mix += fine + coarse * 10;
          else
            settings.post_gain_db += fine + coarse * 5;
          bus.set_drive_settings( static_cast<size_t>( effect_slot ),
                                  settings );
          unlock();
        }
      } else if ( navigation.page() == Page::Clipper ) {
        if ( back ) {
          if ( clipper_editing )
            clipper_editing = false;
          else
            navigation.show( Page::TrackEffects );
        } else if ( !clipper_editing &&
                    ( up || down || repeat_up || repeat_down ) ) {
          clipper_parameter =
            ( clipper_parameter + ( up || repeat_up ? 2 : 1 ) ) % 3;
        } else if ( confirm ) {
          clipper_editing = !clipper_editing;
        } else if ( clipper_editing &&
                    ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) ) {
          const int fine = right || repeat_right ? 1
                           : left || repeat_left ? -1
                                                 : 0;
          const int coarse = up || repeat_up ? 1 : down || repeat_down ? -1 : 0;
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          if ( clipper_parameter == 0 )
            bus.set_pre_gain_db(
              static_cast<size_t>( effect_slot ),
              bus.pre_gain_db( static_cast<size_t>( effect_slot ) ) + fine +
                coarse * 5 );
          else {
            auto settings =
              bus.clipper_settings( static_cast<size_t>( effect_slot ) );
            if ( clipper_parameter == 1 )
              settings.ceiling_db += fine + coarse * 5;
            else
              settings.post_gain_db += fine + coarse * 5;
            bus.set_clipper_settings( static_cast<size_t>( effect_slot ),
                                      settings );
          }
          unlock();
        }
      } else if ( navigation.page() == Page::Equalizer ) {
        if ( back ) {
          if ( equalizer_editing )
            equalizer_editing = false;
          else
            navigation.show( Page::TrackEffects );
        } else if ( confirm ) {
          equalizer_editing = !equalizer_editing;
        } else if ( !equalizer_editing &&
                    ( up || down || repeat_up || repeat_down ) ) {
          equalizer_band = ( equalizer_band + ( up || repeat_up ? 2 : 1 ) ) % 3;
        } else if ( equalizer_editing &&
                    ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) ) {
          lock();
          Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                          ? *tracks.tracks[mixer_item]
                          : tracks.master;
          auto settings =
            bus.equalizer_settings( static_cast<size_t>( effect_slot ) );
          int * values[]{ &settings.low_db, &settings.mid_db,
                          &settings.high_db };
          int * frequencies[]{ &settings.low_hz, &settings.mid_hz,
                               &settings.high_hz };
          *values[equalizer_band] += right || repeat_right ? 1
                                     : left || repeat_left ? -1
                                                           : 0;
          const int frequency = *frequencies[equalizer_band];
          *frequencies[equalizer_band] =
            std::clamp( frequency + ( up || repeat_up       ? 1
                                      : down || repeat_down ? -1
                                                            : 0 ) *
                                      std::max( 1, frequency / 20 ),
                        20, 20000 );
          bus.set_equalizer_settings( static_cast<size_t>( effect_slot ),
                                      settings );
          unlock();
        }
      } else if ( navigation.page() == Page::EffectsMixer ) {
        if ( mixer_editing ) {
          if ( back || confirm )
            mixer_editing = false;
          else if ( left || right || repeat_left || repeat_right || up ||
                    down || repeat_up || repeat_down ) {
            const int delta = ( right || repeat_right ? 1
                                : left || repeat_left ? -1
                                : up || repeat_up     ? 10
                                : down || repeat_down ? -10
                                                      : 0 );
            lock();
            if ( mixer_item < static_cast<int>( tracks.tracks.size() ) ) {
              auto & bus = *tracks.tracks[mixer_item];
              bus.set_track_db( bus.track_db() + delta );
            } else
              tracks.master.set_master_db( tracks.master.master_db() + delta );
            unlock();
          }
        } else {
          if ( left || repeat_left )
            mixer_item = std::max( 0, mixer_item - 1 );
          if ( right || repeat_right )
            mixer_item = std::min( static_cast<int>( tracks.tracks.size() ),
                                   mixer_item + 1 );
          if ( up || repeat_up )
            mixer_control = std::max( 0, mixer_control - 1 );
          else if ( down || repeat_down )
            mixer_control = std::min( 2, mixer_control + 1 );
          if ( confirm ) {
            lock();
            Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                            ? *tracks.tracks[mixer_item]
                            : tracks.master;
            if ( mixer_control == 0 )
              mixer_editing = true;
            else if ( mixer_control == 1 )
              bus.set_muted( !bus.muted() );
            else if ( mixer_item < static_cast<int>( tracks.tracks.size() ) )
              bus.set_solo( !bus.solo() );
            unlock();
          }
        }
        if ( trigger && !mixer_editing ) {
          effect_slot = 0;
          navigation.show( Page::TrackEffects );
        }
      } else if ( navigation.page() == Page::Startup ) {
        if ( up || repeat_up )
          startup_item = ( startup_item + 2 ) % 3;
        else if ( down || repeat_down )
          startup_item = ( startup_item + 1 ) % 3;
        if ( confirm ) {
          if ( startup_item == 0 )
            new_project();
          else if ( startup_item == 1 ) {
            const auto projects = std::filesystem::current_path() / "projects";
            std::error_code error;
            std::filesystem::create_directories( projects, error );
            if ( error )
              message = "Cannot open projects: " + error.message();
            else {
              explorer.set_sort( FileSort::Updated, true );
              explorer.change_directory( projects );
              startup_file_browser = true;
              navigation.show( Page::FileExplorer );
              message.clear();
            }
          } else
            running = false;
        }
      } else if ( navigation.page() == Page::FileExplorer ) {
        event_drag = false;
        if ( popup ) {
          const bool can_append = multi_sampler && !current.is_chromatic &&
                                  !startup_file_browser &&
                                  !replace_sample_pending;
          if ( back )
            popup = false;
          if ( up || down || repeat_up || repeat_down )
            load_option = ( load_option + ( down || repeat_down ? 1 : 2 ) ) %
                          ( replace_sample_pending ? 1
                            : can_append           ? 4
                                                   : 3 );
          if ( confirm ) {
            const auto path = explorer.entries()[explorer.selected()].path();
            if ( replace_sample_pending ) {
              AudioSoundmaker source;
              if ( load_sound( path, source, 0, message ) ) {
                const size_t frames = source.frames();
                lock();
                if ( current.is_chromatic ) {
                  auto & chromatic = current.chromatic;
                  const size_t active_pad = chromatic.active_pad();
                  auto state = chromatic.state();
                  state.start = std::min( state.start, frames );
                  state.end = std::min( state.end, frames );
                  state.start = std::min( state.start, state.end );
                  chromatic.set_samples( source.take_samples() );
                  chromatic.set_sample_rate( source.sample_rate() );
                  chromatic.apply_state( state );
                  chromatic.make_chromatic();
                  chromatic.select_pad(
                    static_cast<int>( active_pad ) -
                    static_cast<int>( chromatic.active_pad() ) );
                } else if ( auto * pad = current.multisampler.pad(
                              current.multisampler.active_pad() ) ) {
                  pad->sound.set_samples( source.take_samples() );
                  pad->sound.set_sample_rate( source.sample_rate() );
                  pad->name = path.stem().u8string();
                }
                current.filename = path.filename().u8string();
                unlock();
                view.reset( frames );
                view.fit( current.edit_sound().start(),
                          current.edit_sound().end() );
                screens.reset();
                message = path.filename().u8string();
                replace_sample_pending = false;
                popup = false;
                navigation.show_soundmaker();
              }
            } else {
              const bool append = can_append && load_option == 0;
              const int new_multi_option = can_append ? 1 : 0;
              const int new_chromatic_option = new_multi_option + 1;
              const int new_sampler_option = new_chromatic_option + 1;
              const bool create_multisampler = load_option == new_multi_option;
              const bool create_chromatic = load_option == new_chromatic_option;
              if ( append || create_multisampler || create_chromatic ) {
                AudioSoundmaker source;
                if ( load_sound( path, source, 0, message ) ) {
                  size_t frames = source.frames();
                  lock();
                  if ( append ) {
                    auto & multisampler = current.row_sampler();
                    if ( multisampler.add_pad( source.take_samples(),
                                               source.sample_rate(),
                                               path.stem().u8string() ) )
                      multisampler.select_pad( 1 );
                    else
                      message = "Multisampler holds up to 64 samples";
                  } else if ( create_chromatic ) {
                    auto added = std::make_unique<Soundmaker>();
                    added->is_chromatic = true;
                    added->chromatic.set_samples( source.take_samples() );
                    added->chromatic.set_sample_rate( source.sample_rate() );
                    added->chromatic.make_chromatic();
                    sequence_row = added->chromatic.active_pad();
                    tracks.add_soundmaker( std::move( added ) );
                    size_t instance = 1;
                    for ( size_t i = 0; i < tracks.soundmakers.size(); ++i )
                      if ( i != tracks.selected &&
                           tracks.soundmakers[i]->is_chromatic )
                        ++instance;
                    tracks.soundmakers[tracks.selected]->name =
                      "Chromatic " + std::to_string( instance );
                    tracks.soundmakers[tracks.selected]->filename =
                      path.filename().u8string();
                    multi_sampler = true;
                  } else {
                    auto added = std::make_unique<Soundmaker>();
                    added->is_multisampler = true;
                    added->multisampler.add_pad( source.take_samples(),
                                                 source.sample_rate(),
                                                 path.stem().u8string() );
                    tracks.add_soundmaker( std::move( added ) );
                    size_t instance = 1;
                    for ( size_t i = 0; i < tracks.soundmakers.size(); ++i )
                      if ( i != tracks.selected &&
                           tracks.soundmakers[i]->is_multisampler )
                        ++instance;
                    tracks.soundmakers[tracks.selected]->name =
                      "Multisampler " + std::to_string( instance );
                    tracks.soundmakers[tracks.selected]->filename =
                      path.filename().u8string();
                    multi_sampler = true;
                    multisampler_page = 0;
                    multisampler_item = 0;
                  }
                  unlock();
                  has_soundmaker = true;
                  sampler = false;
                  item = 0;
                  view.reset( frames );
                  auto & selected_sound =
                    tracks.soundmakers[tracks.selected]->edit_sound();
                  view.fit( selected_sound.start(), selected_sound.end() );
                  message = path.filename().u8string();
                  screens.reset();
                  popup = false;
                  editing = false;
                  startup_file_browser = false;
                  navigation.show_soundmaker();
                }
              } else if ( load_option == new_sampler_option ) {
                auto added = std::make_unique<Soundmaker>();
                added->is_sampler = true;
                if ( load_sound( path, added->sound(), 0, message ) ) {
                  size_t frames = added->sound().frames();
                  lock();
                  tracks.add_soundmaker( std::move( added ) );
                  size_t instance = 1;
                  for ( const auto & maker : tracks.soundmakers )
                    if ( maker->is_sampler &&
                         maker.get() !=
                           tracks.soundmakers[tracks.selected].get() )
                      ++instance;
                  tracks.soundmakers[tracks.selected]->name =
                    "Sampler " + std::to_string( instance );
                  tracks.soundmakers[tracks.selected]->filename =
                    path.filename().u8string();
                  unlock();
                  has_soundmaker = true;
                  sampler = true;
                  multi_sampler = false;
                  chop_count = 2;
                  item = 0;
                  view.reset( frames );
                  message = path.filename().u8string();
                  screens.reset();
                  popup = false;
                  editing = false;
                  startup_file_browser = false;
                  navigation.show_soundmaker();
                }
              }
            }
          }
        } else {
          if ( trigger && !explorer.entries().empty() ) {
            const auto & entry = explorer.entries()[explorer.selected()];
            std::error_code error;
            if ( entry.is_regular_file( error ) ) {
              if ( !preview_stream )
                message = "Audio output unavailable";
              else if ( entry.path() != preview_path ) {
                if ( load_sound( entry.path(), preview_sound, preview_stream,
                                 message ) ) {
                  preview_path = entry.path();
                  preview_view.reset( preview_sound.frames() );
                  preview_seek_cursor = 0;
                  preview_seek_ramp.release();
                  preview_seek_input = 0;
                  SDL_LockAudioDevice( preview_stream );
                  preview_sound.press();
                  SDL_UnlockAudioDevice( preview_stream );
                  preview_full_playback = true;
                }
              } else {
                SDL_LockAudioDevice( preview_stream );
                if ( preview_full_playback && preview_sound.sample_playing() ) {
                  preview_seek_cursor = preview_sound.play_position();
                  preview_sound.toggle_preview();
                  preview_full_playback = false;
                } else if ( preview_sound.play_position() >=
                            preview_sound.frames() ) {
                  preview_sound.seek( 0 );
                  preview_seek_cursor = 0;
                  preview_sound.press();
                  preview_full_playback = true;
                } else {
                  preview_seek_cursor =
                    std::min( preview_seek_cursor, preview_sound.frames() );
                  preview_sound.preview( preview_seek_cursor,
                                         preview_sound.frames() );
                  preview_full_playback = true;
                }
                SDL_UnlockAudioDevice( preview_stream );
              }
            }
          }
          const bool preview_selected =
            !explorer.entries().empty() &&
            explorer.entries()[explorer.selected()].path() == preview_path;
          if ( preview_selected && ( left || right ) ) {
            const int direction = right ? 1 : -1;
            const bool new_seek = preview_seek_input != input;
            preview_seek_ramp.press( direction, false, SDL_GetTicks() );
            preview_seek_input = input;
            const int amount = preview_seek_ramp.initial();
            const size_t step =
              std::max<size_t>( 1, preview_view.length() / 312 );
            SDL_LockAudioDevice( preview_stream );
            const bool continue_full_playback =
              preview_full_playback && preview_sound.sample_playing();
            if ( preview_full_playback && !continue_full_playback ) {
              preview_seek_cursor = preview_sound.play_position();
              preview_full_playback = false;
            } else if ( new_seek && continue_full_playback )
              preview_seek_cursor = preview_sound.play_position();
            preview_seek_cursor =
              seek_sample( preview_sound, preview_seek_cursor, amount, step, 0,
                           preview_sound.frames(), continue_full_playback );
            SDL_UnlockAudioDevice( preview_stream );
          }
          if ( preview_selected && ( zoom_in || zoom_out ) ) {
            SDL_LockAudioDevice( preview_stream );
            preview_view.zoom( zoom_in, preview_sound.play_position() );
            SDL_UnlockAudioDevice( preview_stream );
          }
          if ( up || down ) {
            explorer_ramp.press( down ? 1 : -1, false, SDL_GetTicks() );
            explorer_input = input;
            explorer.move( explorer_ramp.initial() );
          }
          if ( back )
            explorer.back();
          if ( confirm && !explorer.entries().empty() ) {
            auto entry = explorer.entries()[explorer.selected()];
            std::error_code error;
            if ( entry.is_directory( error ) ) {
              explorer.open();
              message.clear();
            } else {
              auto ext = entry.path().extension().string();
              std::transform( ext.begin(), ext.end(), ext.begin(),
                              []( unsigned char c ) {
                                return static_cast<char>( std::tolower( c ) );
                              } );
              if ( ext == ".samplerboy" ) {
                Project project;
                auto path = entry.path();
                std::string project_error;
                screens.draw_loading( renderer, path.filename().u8string() );
                auto loading = std::async( std::launch::async, [&] {
                  return read_project( path, project, project_error );
                } );
                while ( loading.wait_for( std::chrono::milliseconds( 16 ) ) !=
                        std::future_status::ready )
                  screens.draw_loading( renderer, path.filename().u8string() );
                bool ok = loading.get();
                message = std::move( project_error );
                if ( ok && !project.sample.empty() &&
                     project.sample.is_relative() )
                  project.sample = path.parent_path() / project.sample;
                std::vector<std::unique_ptr<Soundmaker>> restored;
                if ( ok ) {
                  if ( project.multi ) {
                    for ( auto & saved : project.soundmakers ) {
                      auto maker = std::make_unique<Soundmaker>();
                      maker->is_sampler = saved.sampler;
                      maker->is_multisampler =
                        saved.multisampler && !saved.chromatic;
                      maker->is_chromatic = saved.chromatic;
                      maker->track = saved.route;
                      maker->group = saved.group;
                      maker->name = saved.name;
                      maker->filename = saved.filename;
                      if ( saved.multisampler && !saved.chromatic )
                        for ( const auto & saved_pad : saved.pads ) {
                          AudioSoundmaker pad_sound;
                          if ( !load_project_sound( saved_pad, pad_sound, 0,
                                                    message ) ||
                               !maker->multisampler.add_pad(
                                 pad_sound.take_samples(),
                                 pad_sound.sample_rate(), saved_pad.name ) ) {
                            ok = false;
                            break;
                          }
                          auto * pad = maker->multisampler.pad(
                            maker->multisampler.pads().size() - 1 );
                          if ( !pad->sound.apply_state( saved_pad.sound ) ) {
                            ok = false;
                            break;
                          }
                        }
                      if ( !ok )
                        break;
                      if ( !load_project_sound( saved, maker->sound(), 0,
                                                message ) ) {
                        ok = false;
                        break;
                      }
                      restored.push_back( std::move( maker ) );
                    }
                  } else {
                    auto maker = std::make_unique<Soundmaker>();
                    maker->is_sampler = project.sampler;
                    maker->filename = project.sample.filename().u8string();
                    if ( load_project_sound( project, maker->sound(), 0,
                                             message ) )
                      restored.push_back( std::move( maker ) );
                    else
                      ok = false;
                  }
                }
                if ( ok ) {
                  lock();
                  tracks.tracks.clear();
                  const size_t track_count =
                    project.multi ? project.track_gains.size() : 1;
                  for ( size_t i = 0; i < track_count; ++i )
                    tracks.add_track();
                  tracks.master.set_effects( {} );
                  for ( size_t slot = 0; slot < 4; ++slot ) {
                    tracks.master.set_pre_gain_db( slot, 0 );
                    tracks.master.set_compressor_settings( slot, {} );
                    tracks.master.set_equalizer_settings( slot, {} );
                    tracks.master.set_sidechain_settings( slot, {} );
                    tracks.master.set_drive_settings( slot, {} );
                  }
                  mixer_item =
                    std::min( mixer_item, static_cast<int>( track_count ) );
                  tracks.soundmakers.clear();
                  for ( auto & maker : restored )
                    tracks.soundmakers.push_back( std::move( maker ) );
                  tracks.selected = project.multi ? project.selected : 0;
                  for ( size_t i = 0; i < tracks.soundmakers.size(); ++i ) {
                    size_t instance = 1;
                    for ( size_t prior = 0; prior < i; ++prior )
                      if ( tracks.soundmakers[prior]->is_sampler ==
                             tracks.soundmakers[i]->is_sampler &&
                           tracks.soundmakers[prior]->is_multisampler ==
                             tracks.soundmakers[i]->is_multisampler &&
                           tracks.soundmakers[prior]->is_chromatic ==
                             tracks.soundmakers[i]->is_chromatic )
                        ++instance;
                    if ( tracks.soundmakers[i]->name.empty() )
                      tracks.soundmakers[i]->name =
                        std::string(
                          tracks.soundmakers[i]->is_chromatic ? "Chromatic "
                          : tracks.soundmakers[i]->is_multisampler
                            ? "Multisampler "
                          : tracks.soundmakers[i]->is_sampler ? "Sampler "
                                                              : "Audio " ) +
                        std::to_string( instance );
                  }
                  unlock();
                  lock();
                  for ( size_t i = 0; i < tracks.tracks.size(); ++i )
                    tracks.tracks[i]->set_track_db(
                      project.multi && i < project.track_gains.size()
                        ? project.track_gains[i]
                        : ( i == 0 ? project.track_db : 0 ) );
                  for ( size_t i = 0; i < tracks.tracks.size(); ++i ) {
                    tracks.tracks[i]->set_muted( i <
                                                   project.track_mutes.size() &&
                                                 project.track_mutes[i] );
                    tracks.tracks[i]->set_solo( i <
                                                  project.track_solos.size() &&
                                                project.track_solos[i] );
                  }
                  for ( auto & bus : tracks.tracks ) {
                    bus->set_effects( {} );
                    for ( size_t slot = 0; slot < 4; ++slot ) {
                      bus->set_pre_gain_db( slot, 0 );
                      bus->set_compressor_settings( slot, {} );
                      bus->set_equalizer_settings( slot, {} );
                      bus->set_sidechain_settings( slot, {} );
                      bus->set_drive_settings( slot, {} );
                      bus->set_clipper_settings( slot, {} );
                    }
                  }
                  if ( project.multi ) {
                    for ( size_t i = 0; i < tracks.tracks.size(); ++i ) {
                      std::array<Effect, 4> effects{};
                      if ( i < project.track_effects.size() )
                        for ( size_t slot = 0; slot < effects.size(); ++slot )
                          effects[slot] = static_cast<Effect>(
                            project.track_effects[i][slot] );
                      tracks.tracks[i]->set_effects( effects );
                      if ( i < project.track_effect_enabled.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_effect_enabled(
                            slot, project.track_effect_enabled[i][slot] );
                      if ( i < project.track_pre_gain.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_pre_gain_db(
                            slot, project.track_pre_gain[i][slot] );
                      if ( i < project.track_compressor.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_compressor_settings(
                            slot, project.track_compressor[i][slot] );
                      if ( i < project.track_equalizer.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_equalizer_settings(
                            slot, project.track_equalizer[i][slot] );
                      if ( i < project.track_sidechain.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_sidechain_settings(
                            slot, project.track_sidechain[i][slot] );
                      if ( i < project.track_drive.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_drive_settings(
                            slot, project.track_drive[i][slot] );
                      if ( i < project.track_clipper.size() )
                        for ( size_t slot = 0; slot < 4; ++slot )
                          tracks.tracks[i]->set_clipper_settings(
                            slot, project.track_clipper[i][slot] );
                    }
                    std::array<Effect, 4> effects{};
                    for ( size_t slot = 0; slot < effects.size(); ++slot )
                      effects[slot] =
                        static_cast<Effect>( project.master_effects[slot] );
                    tracks.master.set_effects( effects );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_effect_enabled(
                        slot, project.master_effect_enabled[slot] );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_pre_gain_db(
                        slot, project.master_pre_gain[slot] );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_compressor_settings(
                        slot, project.master_compressor[slot] );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_equalizer_settings(
                        slot, project.master_equalizer[slot] );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_sidechain_settings(
                        slot, project.master_sidechain[slot] );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_drive_settings(
                        slot, project.master_drive[slot] );
                    for ( size_t slot = 0; slot < 4; ++slot )
                      tracks.master.set_clipper_settings(
                        slot, project.master_clipper[slot] );
                  }
                  tracks.master.set_master_db( project.master_db );
                  tracks.master.set_muted( project.master_muted );
                  tracks.master.set_solo( false );
                  unlock();
                  has_soundmaker = !tracks.soundmakers.empty();
                  sampler = has_soundmaker &&
                            tracks.soundmakers[tracks.selected]->is_sampler;
                  multi_sampler =
                    has_soundmaker &&
                    ( tracks.soundmakers[tracks.selected]->is_multisampler ||
                      tracks.soundmakers[tracks.selected]->is_chromatic );
                  project_name = path.stem().u8string();
                  if ( has_soundmaker )
                    chop_count =
                      sampler && tracks.soundmakers[tracks.selected]
                                   ->sampler.chop_count()
                        ? static_cast<int>( tracks.soundmakers[tracks.selected]
                                              ->sampler.chop_count() )
                        : 2;
                  item = 0;
                  editing = false;
                  event_drag = false;
                  view.reset( has_soundmaker
                                ? tracks.soundmakers[tracks.selected]
                                    ->edit_sound()
                                    .frames()
                                : 0 );
                  if ( ( sampler || multi_sampler ) && has_soundmaker )
                    view.fit(
                      tracks.soundmakers[tracks.selected]->edit_sound().start(),
                      tracks.soundmakers[tracks.selected]->edit_sound().end() );
                  screens.reset();
                  startup_file_browser = false;
                  replace_sample_pending = false;
                  navigation.show_soundmaker();
                }
              } else if ( ext == ".wav" || ext == ".mp3" || ext == ".mp4" ||
                          ext == ".m4a" || ext == ".webm" ) {
                if ( startup_file_browser )
                  message = "Choose a .samplerboy project";
                else {
                  popup = true;
                  load_option = 0;
                  message.clear();
                }
              } else
                message =
                  "Unsupported file (WAV, MP3, MP4, M4A, WebM, or project)";
            }
          }
        }
      } else if ( navigation.page() == Page::Chop ) {
        event_drag = false;
        if ( has_soundmaker && sampler ) {
          if ( lazy_chop_edit ) {
            if ( lazy_chop_menu ) {
              if ( trigger && sound.frames() ) {
                lock();
                if ( sound.sample_playing() )
                  sound.toggle_preview();
                else {
                  cherry_play_start = cherry_cursor;
                  sound.preview( cherry_cursor, sound.end() );
                }
                unlock();
              } else if ( back ) {
                if ( lazy_chop_menu_editing )
                  lazy_chop_menu_editing = false;
                else
                  lazy_chop_menu = false;
                ramp.release();
              } else if ( lazy_chop_menu_editing &&
                          ( left || right || up || down ) ) {
                ramp.press( ( right || up ) ? 1 : -1, up || down,
                            SDL_GetTicks() );
                held_input = input;
                adjust_lazy_chop_menu( sampler_sound, ramp.initial() );
              } else if ( confirm ) {
                lazy_chop_menu_editing = !lazy_chop_menu_editing;
                ramp.release();
              } else if ( !lazy_chop_menu_editing && ( up || repeat_up ) ) {
                lazy_chop_menu_item =
                  lazy_chop_menu_item ? lazy_chop_menu_item - 1 : 0;
              } else if ( !lazy_chop_menu_editing && ( down || repeat_down ) ) {
                lazy_chop_menu_item =
                  std::min<size_t>( 1, lazy_chop_menu_item + 1 );
              }
            } else if ( back ) {
              finish_lazy_chop( sampler_sound );
            } else if ( r2 && trigger && chop_markers.markers().size() > 1 &&
                        chop_markers.erase_selected() ) {
              message = "Removed chop boundary";
            } else if ( trigger && sound.frames() ) {
              lock();
              if ( sound.sample_playing() )
                sound.toggle_preview();
              else {
                cherry_cursor =
                  std::clamp( cherry_cursor, sound.start(), sound.end() );
                cherry_play_start = cherry_cursor;
                sound.preview( cherry_cursor, sound.end() );
              }
              unlock();
            } else if ( confirm ) {
              lock();
              cherry_cursor =
                sound.sample_playing() ? sound.play_position() : cherry_cursor;
              unlock();
              mark_lazy_chop( sampler_sound );
            } else if ( ( left || right || up || down ) && !r2 ) {
              const int direction = ( right || up ) ? 1 : -1;
              cherry_seek_ramp.press( direction, up || down, SDL_GetTicks() );
              cherry_seek_input = input;
              const int amount = cherry_seek_ramp.initial();
              const size_t step = std::max<size_t>( 1, view.length() / 312 );
              lock();
              cherry_cursor = seek_sample( sound, cherry_cursor, amount, step,
                                           sound.start(), sound.end() );
              unlock();
              cherry_seek_cursor = cherry_cursor;
            }
          } else {
            const int last_item =
              chop_mode == ChopMode::Lazy && chop_markers.markers().empty() ? 1
                                                                            : 2;
            if ( back ) {
              if ( menu_editing ) {
                menu_editing = chop_edit = false;
                ramp.release();
              } else {
                navigation.show( Page::Soundmaker );
                menu_item = 0;
                chop_markers.clear();
              }
            } else if ( !menu_editing && ( up || repeat_up ) &&
                        menu_item > 0 ) {
              --menu_item;
            } else if ( !menu_editing && ( down || repeat_down ) &&
                        menu_item < last_item ) {
              ++menu_item;
            } else if ( confirm && menu_item == 0 ) {
              menu_editing = !menu_editing;
              ramp.release();
            } else if ( confirm && menu_item == 1 &&
                        chop_mode == ChopMode::Lazy ) {
              begin_lazy_chop( sampler_sound );
            } else if ( confirm && menu_item == 1 ) {
              if ( !menu_editing )
                previous_chop_count = chop_count;
              menu_editing = !menu_editing;
              chop_edit = menu_editing;
              ramp.release();
            } else if ( confirm && menu_item == 2 &&
                        !( chop_mode == ChopMode::Lazy &&
                           chop_markers.markers().empty() ) ) {
              if ( chop_mode == ChopMode::Lazy )
                apply_lazy_chop( sampler_sound );
              else {
                auto regions = sampler_sound.chop_regions(
                  static_cast<size_t>( chop_count ), chop_mode );
                if ( regions.empty() )
                  message = "Select the main range first";
                else {
                  lock();
                  sampler_sound.set_chops( std::move( regions ) );
                  unlock();
                  chop_selection.clear();
                  chop_count = static_cast<int>( sampler_sound.chop_count() );
                  chop_markers.clear();
                  message =
                    std::string( "Applied: " ) +
                    ( chop_mode == ChopMode::Equal ? "Equal" : "Transient" );
                }
              }
            } else if ( menu_editing && menu_item == 0 &&
                        ( left || right || up || down ) ) {
              ramp.press( ( right || up ) ? 1 : -1, up || down,
                          SDL_GetTicks() );
              held_input = input;
              adjust_chop_mode( ramp.initial() );
            } else if ( chop_edit && ( left || right || up || down ) ) {
              ramp.press( ( right || up ) ? 1 : -1, up || down,
                          SDL_GetTicks() );
              held_input = input;
              adjust_chop_count( ramp.initial() );
            }
          }
        }
        if ( trigger && has_soundmaker && !lazy_chop_edit ) {
          lock();
          edit_sound.toggle_playback();
          unlock();
        }
        if ( has_soundmaker && ( zoom_in || zoom_out ) )
          view.zoom( zoom_in, lazy_chop_edit ? cherry_cursor : sound.start() );
      } else if ( navigation.page() == Page::ChopSelection ) {
        if ( back ) {
          batch_chop_stretch = false;
          navigation.show( Page::Soundmaker );
          message = "Chop selection kept";
        } else if ( ( left || repeat_left ) && chop_selection_index > 0 ) {
          --chop_selection_index;
        } else if ( ( right || repeat_right ) &&
                    chop_selection_index + 1 < chop_selection.size() ) {
          ++chop_selection_index;
        } else if ( confirm && chop_selection_index < chop_selection.size() ) {
          chop_selection[chop_selection_index] =
            !chop_selection[chop_selection_index];
        } else if ( y ) {
          const bool select_all =
            std::find( chop_selection.begin(), chop_selection.end(), false ) !=
            chop_selection.end();
          std::fill( chop_selection.begin(), chop_selection.end(), select_all );
        }
      } else if ( navigation.page() == Page::TimeStretch ) {
        event_drag = false;
        if ( back && menu_editing ) {
          menu_editing = false;
          ramp.release();
          held_input = 0;
        } else if ( back ) {
          if ( batch_chop_stretch ) {
            lock();
            sampler_sound.apply_state( batch_original_state );
            unlock();
            batch_chop_stretch = false;
            navigation.show( Page::Soundmaker );
          } else {
            navigation.show( Page::Soundmaker );
          }
          menu_item = 0;
          menu_editing = false;
          ramp.release();
          held_input = 0;
        } else if ( batch_chop_stretch && !menu_editing &&
                    menu_item ==
                      ( batch_stretch_mode == StretchMode::Beats ? 4 : 3 ) &&
                    confirm ) {
          batch_chop_stretch = false;
          navigation.show( Page::Soundmaker );
          menu_item = 0;
          message = "Applied to selected chops";
        } else if ( confirm ) {
          menu_editing = !menu_editing;
          ramp.release();
          held_input = 0;
        } else if ( !menu_editing && ( up || repeat_up ) && menu_item > 0 ) {
          --menu_item;
        } else if ( !menu_editing && ( down || repeat_down ) &&
                    menu_item <
                      ( batch_chop_stretch
                          ? ( batch_stretch_mode == StretchMode::Beats ? 4 : 3 )
                          : ( edit_sound.stretch_mode() == StretchMode::Beats
                                ? 3
                                : 2 ) ) ) {
          ++menu_item;
        } else if ( menu_editing && menu_item == 0 &&
                    ( left || right || up || down ) ) {
          ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
          held_input = input;
          const int delta = ( right || up ) ? 1 : -1;
          lock();
          if ( batch_chop_stretch ) {
            const int type = batch_stretch_mode == StretchMode::Off       ? 0
                             : batch_stretch_mode == StretchMode::Percent ? 1
                                                                          : 2;
            const int next = std::clamp( type + delta, 0, 2 );
            batch_stretch_mode = next == 0   ? StretchMode::Off
                                 : next == 1 ? StretchMode::Percent
                                             : StretchMode::Beats;
            if ( type == 2 && next != 2 && menu_item == 4 )
              menu_item = 3;
            else if ( type != 2 && next == 2 && menu_item == 3 )
              menu_item = 4;
            batch_mode_mixed = false;
            for ( size_t i = 0; i < chop_selection.size(); ++i )
              if ( chop_selection[i] )
                sampler_sound.set_chop_stretch(
                  i, batch_stretch_mode, batch_stretch_algorithm,
                  batch_stretch_percent, batch_stretch_beats, true, false,
                  false, false );
          } else {
            adjust_stretch_type( edit_sound, delta );
          }
          unlock();
        } else if ( menu_editing && menu_item == 1 &&
                    ( left || right || up || down ) && input != held_input ) {
          held_input = input;
          lock();
          if ( batch_chop_stretch ) {
            batch_stretch_algorithm = static_cast<StretchAlgorithm>(
              ( static_cast<int>( batch_stretch_algorithm ) + 1 ) % 3 );
            batch_algorithm_mixed = false;
            for ( size_t i = 0; i < chop_selection.size(); ++i )
              if ( chop_selection[i] )
                sampler_sound.set_chop_stretch(
                  i, batch_stretch_mode, batch_stretch_algorithm,
                  batch_stretch_percent, batch_stretch_beats, false, true,
                  false, false );
          } else {
            edit_sound.set_stretch_algorithm( static_cast<StretchAlgorithm>(
              ( static_cast<int>( edit_sound.stretch_algorithm() ) + 1 ) %
              3 ) );
          }
          unlock();
        } else if ( menu_editing && ( menu_item == 2 || menu_item == 3 ) &&
                    ( left || right || up || down ) ) {
          ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
          held_input = input;
          const int delta = up ? 10 : down ? -10 : right ? 1 : -1;
          lock();
          if ( batch_chop_stretch ) {
            if ( menu_item == 3 && batch_stretch_mode == StretchMode::Beats ) {
              const int bars = batch_stretch_beats / 4;
              const int remainder = batch_stretch_beats % 4;
              const int next = std::clamp( remainder + delta, 0, 3 );
              batch_stretch_beats = std::clamp( bars * 4 + next, 1, 16 );
              batch_beats_mixed = false;
            } else if ( batch_stretch_mode == StretchMode::Beats ) {
              const int bars = batch_stretch_beats / 4;
              const int remainder = batch_stretch_beats % 4;
              const int next = std::clamp( bars + delta, 0, 4 );
              batch_stretch_beats = std::clamp( next * 4 + remainder, 1, 16 );
              batch_beats_mixed = false;
            } else {
              batch_stretch_percent =
                std::clamp( batch_stretch_percent + ( up     ? 10
                                                      : down ? -10
                                                             : delta ),
                            25, 400 );
              batch_percent_mixed = false;
            }
            for ( size_t i = 0; i < chop_selection.size(); ++i )
              if ( chop_selection[i] )
                sampler_sound.set_chop_stretch(
                  i, batch_stretch_mode, batch_stretch_algorithm,
                  batch_stretch_percent, batch_stretch_beats, false, false,
                  menu_item == 2 && batch_stretch_mode != StretchMode::Beats,
                  ( menu_item == 3 &&
                    batch_stretch_mode == StretchMode::Beats ) ||
                    ( menu_item == 2 &&
                      batch_stretch_mode == StretchMode::Beats ) );
          } else if ( menu_item == 3 )
            adjust_stretch_beats( edit_sound, delta );
          else if ( edit_sound.stretch_mode() == StretchMode::Beats )
            adjust_stretch_bars( edit_sound, delta );
          else
            adjust_stretch_percent( edit_sound, delta );
          unlock();
        } else if ( trigger && !batch_chop_stretch ) {
          lock();
          edit_sound.toggle_playback();
          unlock();
        }
      } else if ( navigation.page() == Page::Soundmaker &&
                  current.is_multisampler && multisampler_page == 0 &&
                  has_soundmaker ) {
        auto & multi = current.row_sampler();
        const int last_item = static_cast<int>( multi.pads().size() );
        multisampler_item = std::clamp( multisampler_item, 0, last_item );
        if ( r2 && ( left || right || repeat_left || repeat_right ) &&
             !multi.pads().empty() ) {
          multisampler_page =
            right || repeat_right ? 1 : static_cast<int>( multi.pads().size() );
          lock();
          multi.select_pad( multisampler_page - 1 -
                            static_cast<int>( multi.active_pad() ) );
          unlock();
          multisampler_item = 0;
          multisampler_pitch_editing = false;
          auto & selected_pad = current.edit_sound();
          view.reset( selected_pad.frames() );
          view.fit( selected_pad.start(), selected_pad.end() );
        } else if ( multisampler_pitch_editing ) {
          if ( back || confirm ) {
            multisampler_pitch_editing = false;
            ramp.release();
            held_input = 0;
          } else if ( left || right || up || down || repeat_left ||
                      repeat_right || repeat_up || repeat_down ) {
            ramp.press( ( right || repeat_right || up || repeat_up ) ? 1 : -1,
                        up || down || repeat_up || repeat_down,
                        SDL_GetTicks() );
            held_input = input;
            multisampler_pitch =
              std::clamp( multisampler_pitch + ramp.initial(), -24, 24 );
            lock();
            for ( auto & pad : multi.pads() )
              pad.sound.adjust_pitch( multisampler_pitch - pad.sound.pitch() );
            unlock();
          }
        } else if ( back ) {
          multisampler_page = static_cast<int>( multi.active_pad() ) + 1;
          multisampler_item = 0;
        } else if ( y_held && ( up || down || repeat_up || repeat_down ) &&
                    multisampler_item > 0 ) {
          const int direction = up || repeat_up ? -1 : 1;
          const int pad = multisampler_item - 1;
          const int other = pad + direction;
          if ( other >= 0 && other < static_cast<int>( multi.pads().size() ) ) {
            lock();
            multi.swap_pads( static_cast<size_t>( pad ),
                             static_cast<size_t>( other ) );
            unlock();
            multisampler_item += direction;
          }
        } else if ( up || repeat_up ) {
          multisampler_item = std::max( 0, multisampler_item - 1 );
        } else if ( down || repeat_down ) {
          multisampler_item = std::min( last_item, multisampler_item + 1 );
        } else if ( confirm && multisampler_item == 0 &&
                    !multi.pads().empty() ) {
          multisampler_pitch = multi.pads().front().sound.pitch();
          multisampler_pitch_editing = true;
        } else if ( confirm && multisampler_item > 0 ) {
          lock();
          multi.select_pad( multisampler_item -
                            static_cast<int>( multi.active_pad() ) - 1 );
          unlock();
          multisampler_page = multisampler_item;
          multisampler_item = 0;
          auto & selected_pad = current.edit_sound();
          view.reset( selected_pad.frames() );
          view.fit( selected_pad.start(), selected_pad.end() );
        } else if ( trigger && multisampler_item > 0 ) {
          lock();
          multi.audition( static_cast<size_t>( multisampler_item - 1 ), false );
          unlock();
        }
      } else if ( navigation.page() == Page::Soundmaker ) {
        event_drag = false;
        if ( cherry_pick ) {
          if ( cherry_exit ) {
            if ( confirm ) {
              cherry_pick = cherry_exit = cherry_pending = false;
              cherry_menu = cherry_menu_editing = false;
              lock();
              sound.seek( sound.play_position() );
              unlock();
            } else if ( back ) {
              cherry_exit = false;
              cherry_menu = true;
            }
            continue;
          }
          if ( cherry_menu ) {
            constexpr size_t delete_item = 3;
            constexpr size_t output_item = 4;
            constexpr size_t create_item = 5;
            constexpr size_t exit_item = 6;
            if ( back ) {
              if ( cherry_menu_editing )
                cherry_menu_editing = false;
              else
                cherry_menu = false;
              ramp.release();
              held_input = 0;
            } else if ( cherry_menu_editing &&
                        cherry_menu_item == output_item && ( left || right ) ) {
              cherry_create_chops = right;
            } else if ( cherry_menu_editing && cherry_menu_item < delete_item &&
                        cherry_regions.size() &&
                        ( left || right || up || down ) ) {
              ramp.press( ( right || up ) ? 1 : -1, up || down,
                          SDL_GetTicks() );
              held_input = input;
              if ( cherry_menu_item == 0 )
                cherry_selected = static_cast<size_t>( std::clamp<long long>(
                  static_cast<long long>( cherry_selected ) + ramp.initial(), 0,
                  static_cast<long long>( cherry_regions.size() - 1 ) ) );
              else {
                auto & region = cherry_regions[cherry_selected];
                adjust_region_boundary( sound, region, { 0, sound.frames() },
                                        cherry_menu_item == 1, ramp.initial() );
              }
            } else if ( confirm ) {
              if ( cherry_menu_item == create_item &&
                   !cherry_regions.empty() ) {
                std::vector<std::unique_ptr<Soundmaker>> created;
                if ( cherry_create_chops && cherry_regions.size() > 64 ) {
                  message = "Chops are limited to 64";
                  continue;
                }
                if ( cherry_create_chops ) {
                  if ( !current.is_sampler ) {
                    message = "Select a Sampler to apply chops";
                    continue;
                  }
                  if ( current.sampler.chop_index() ) {
                    message = "Return to the main range to apply chops";
                    continue;
                  }
                  lock();
                  current.sampler.set_chops( cherry_regions );
                  unlock();
                  chop_selection.clear();
                  cherry_pick = cherry_menu = cherry_menu_editing = false;
                  group_edit = false;
                  item = 0;
                  view.reset( current.sound().frames() );
                  view.fit( current.sound().start(), current.sound().end() );
                  screens.reset();
                  continue;
                } else {
                  size_t sampler_number = 1;
                  for ( const auto & existing : tracks.soundmakers )
                    if ( existing->is_sampler )
                      ++sampler_number;
                  const size_t sampler_group = tracks.next_sampler_group();
                  for ( const auto & region : cherry_regions ) {
                    auto maker = std::make_unique<Soundmaker>();
                    maker->is_sampler = true;
                    maker->track = current.track;
                    maker->group = sampler_group;
                    maker->name =
                      "Sampler " + std::to_string( sampler_number++ );
                    maker->filename = current.filename;
                    maker->sampler.share_samples( sound );
                    maker->sampler.set_sample_rate( sound.sample_rate() );
                    SoundState state = maker->sampler.state();
                    state.start = region.first;
                    state.end = region.second;
                    if ( !maker->sampler.apply_state( state ) ) {
                      created.clear();
                      break;
                    }
                    created.push_back( std::move( maker ) );
                  }
                }
                if ( !created.empty() ) {
                  lock();
                  for ( auto & maker : created )
                    tracks.add_soundmaker( std::move( maker ) );
                  unlock();
                  cherry_pick = cherry_menu = cherry_menu_editing = false;
                  sampler = has_soundmaker = true;
                  group_edit = false;
                  item = 0;
                  auto & selected = *tracks.soundmakers[tracks.selected];
                  view.reset( selected.sound().frames() );
                  view.fit( selected.sound().start(), selected.sound().end() );
                  screens.reset();
                } else
                  message = "No regions to create";
              } else if ( cherry_menu_item == create_item ) {
                message = "No regions to create";
              } else if ( cherry_menu_item == delete_item &&
                          !cherry_regions.empty() ) {
                cherry_regions.erase( cherry_regions.begin() +
                                      cherry_selected );
                cherry_selected =
                  cherry_regions.empty()
                    ? 0
                    : std::min( cherry_selected, cherry_regions.size() - 1 );
                sound.set_cherry_regions( cherry_regions );
              } else if ( cherry_menu_item == exit_item ) {
                cherry_menu = false;
                cherry_exit = true;
              } else if ( ( cherry_menu_item < delete_item ||
                            cherry_menu_item == output_item ) &&
                          !cherry_regions.empty() ) {
                cherry_menu_editing = !cherry_menu_editing;
                ramp.release();
                held_input = 0;
              }
            } else if ( !cherry_menu_editing && ( up || repeat_up ) &&
                        cherry_menu_item > 0 )
              --cherry_menu_item;
            else if ( !cherry_menu_editing && ( down || repeat_down ) &&
                      cherry_menu_item < exit_item )
              ++cherry_menu_item;
            if ( ( zoom_in || zoom_out ) && sound.frames() ) {
              const size_t anchor =
                cherry_regions.empty()
                  ? cherry_cursor
                  : cherry_regions[cherry_selected].first +
                      ( cherry_regions[cherry_selected].second -
                        cherry_regions[cherry_selected].first ) /
                        2;
              view.zoom( zoom_in, anchor );
            }
            continue;
          }
          if ( back ) {
            lock();
            sound.seek( cherry_play_start );
            unlock();
            cherry_cursor = cherry_play_start;
          } else if ( confirm && sound.frames() ) {
            size_t position;
            lock();
            position = cherry_cursor;
            unlock();
            if ( !cherry_pending ) {
              cherry_start = position;
              cherry_pending = true;
            } else {
              if ( position > cherry_start ) {
                cherry_regions.emplace_back( cherry_start, position );
                std::sort( cherry_regions.begin(), cherry_regions.end() );
                cherry_selected = static_cast<size_t>(
                  std::lower_bound(
                    cherry_regions.begin(), cherry_regions.end(),
                    std::pair<size_t, size_t>{ cherry_start, position } ) -
                  cherry_regions.begin() );
              }
              cherry_pending = false;
              sound.set_cherry_regions( cherry_regions );
            }
          }
          if ( trigger && sound.frames() ) {
            lock();
            if ( sound.sample_playing() )
              sound.toggle_preview();
            else {
              cherry_play_start = cherry_cursor;
              sound.preview( cherry_cursor, sound.frames() );
            }
            unlock();
          }
          if ( r2 && ( left || right || repeat_left || repeat_right ) &&
               !cherry_regions.empty() ) {
            cherry_selected =
              right || repeat_right
                ? std::min( cherry_selected + 1, cherry_regions.size() - 1 )
                : ( cherry_selected ? cherry_selected - 1 : 0 );
            lock();
            sound.preview( cherry_regions[cherry_selected].first,
                           cherry_regions[cherry_selected].second );
            unlock();
            cherry_cursor = cherry_regions[cherry_selected].first;
            cherry_play_start = cherry_cursor;
          } else if ( ( left || right || up || down ) && !r2 ) {
            int direction = ( right || up ) ? 1 : -1;
            cherry_seek_ramp.press( direction, up || down, SDL_GetTicks() );
            cherry_seek_input = input;
            int amount = cherry_seek_ramp.initial();
            size_t position;
            lock();
            position = cherry_cursor;
            unlock();
            const size_t step = std::max<size_t>( 1, view.length() / 312 );
            lock();
            cherry_cursor =
              seek_sample( sound, position, amount, step, 0, sound.frames() );
            unlock();
            cherry_seek_cursor = cherry_cursor;
          }
          if ( ( zoom_in || zoom_out ) && sound.frames() )
            view.zoom( zoom_in, cherry_cursor );
          continue;
        }
        int last_item = 6;
        if ( ( sampler || multi_sampler ) && r2 ) {
          if ( left || right || repeat_left || repeat_right ) {
            lock();
            size_t previous = multi_sampler ? current.row_sampler().active_pad()
                                            : sampler_sound.chop_index();
            const int direction = right || repeat_right ? 1 : -1;
            if ( multi_sampler && current.is_multisampler ) {
              const int pad_count =
                static_cast<int>( current.row_sampler().pads().size() );
              const int last_page = std::max( 1, pad_count );
              if ( multisampler_page == 0 )
                multisampler_page = direction > 0 ? 1 : last_page;
              else if ( direction < 0 && multisampler_page == 1 )
                multisampler_page = 0;
              else if ( direction > 0 && multisampler_page == last_page )
                multisampler_page = 0;
              else
                multisampler_page += direction;
              if ( multisampler_page )
                current.row_sampler().select_pad(
                  multisampler_page - 1 -
                  static_cast<int>( current.row_sampler().active_pad() ) );
              multisampler_item = 0;
            } else if ( multi_sampler )
              current.row_sampler().select_pad( direction );
            else
              sampler_sound.select_chop( right || repeat_right ? 1 : -1 );
            size_t selected = multi_sampler ? current.row_sampler().active_pad()
                                            : sampler_sound.chop_index();
            unlock();
            editing = false;
            ramp.release();
            held_input = 0;
            if ( previous != selected || current.is_multisampler ) {
              auto & selected_sound = current.edit_sound();
              view.reset( selected_sound.frames() );
              view.fit( selected_sound.start(), selected_sound.end() );
            }
          }
          continue;
        }
        if ( edit_sound.frames() && item < 2 && ( zoom_in || zoom_out ) )
          view.zoom( zoom_in,
                     item == 1 ? edit_sound.end() : edit_sound.start() );
        if ( trigger && edit_sound.frames() ) {
          lock();
          edit_sound.toggle_playback();
          unlock();
        }
        if ( !editing && !edit_sound.frames() ) {
          item = 0;
        } else if ( edit_sound.frames() ) {
          if ( confirm ) {
            if ( group_edit && item < 2 ) {
              message = "Turn off group edit to change Start/End";
              editing = false;
            } else
              editing = !editing;
            ramp.release();
            held_input = 0;
          } else if ( back ) {
            editing = false;
            ramp.release();
            held_input = 0;
          } else if ( !editing ) {
            if ( ( up || repeat_up ) && item > 0 )
              --item;
            if ( ( down || repeat_down ) && item < last_item )
              ++item;
          } else if ( item < 2 && ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            lock();
            if ( item == 0 )
              adjust_range( current, true, view.scale( ramp.initial() ) );
            if ( item == 1 )
              adjust_range( current, false, view.scale( ramp.initial() ) );
            unlock();
            boundary_preview_cursor =
              audition_boundary( edit_sound, item == 0 );
            boundary_preview_input = input;
          } else if ( item == 2 && ( left || right ) ) {
            lock();
            toggle_gate( current );
            unlock();
          } else if ( item == 3 && ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            lock();
            adjust_pitch( current, ramp.initial() );
            unlock();
          } else if ( ( item == 4 || item == 5 ) &&
                      ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            lock();
            AudioSoundmaker * target = &edit_sound;
            if ( multi_sampler )
              if ( auto * pad = current.row_sampler().pad(
                     current.row_sampler().active_pad() ) )
                target = &pad->sound;
            const int delta = ramp.initial();
            adjust_envelope( current, *target, item == 4, delta );
            unlock();
          } else if ( item == 6 && ( left || right || up || down ) ) {
            ramp.press( ( right || up ) ? 1 : -1, up || down, SDL_GetTicks() );
            held_input = input;
            lock();
            AudioSoundmaker * target = &edit_sound;
            if ( multi_sampler )
              if ( auto * pad = current.row_sampler().pad(
                     current.row_sampler().active_pad() ) )
                target = &pad->sound;
            adjust_gain( current, *target, ramp.initial() );
            unlock();
          }
        }
      } else if ( navigation.page() == Page::Bounce && has_soundmaker ) {
        if ( !menu_editing && ( up || repeat_up ) && bounce_row > 0 )
          --bounce_row;
        if ( !menu_editing && ( down || repeat_down ) && bounce_row < 2 )
          ++bounce_row;
        if ( confirm && bounce_row < 2 )
          menu_editing = !menu_editing;
        if ( menu_editing &&
             ( left || right || repeat_left || repeat_right ) ) {
          if ( bounce_row == 0 )
            bounce_target =
              ( bounce_target + ( right || repeat_right ? 1 : 2 ) ) % 3;
          else
            bounce_effects = !bounce_effects;
        }
        if ( back && menu_editing ) {
          menu_editing = false;
        } else if ( back ) {
          menu_editing = false;
          const Page previous_page =
            bounce_sequence ? Page::Sequencer : Page::Soundmaker;
          bounce_sequence = false;
          navigation.show( previous_page );
        } else if ( confirm && bounce_row == 2 ) {
          size_t route = 0;
          std::vector<float> samples;
          bool rendered = false;
          if ( bounce_sequence ) {
            lock();
            route = tracks.soundmakers[tracks.selected]->track;
            unlock();
            rendered =
              render_sequence_bounce( tracks, bounce_effects, samples, stream );
          } else {
            auto & source_maker = *tracks.soundmakers[tracks.selected];
            AudioSoundmaker source;
            Mixer source_track, source_master;
            lock();
            route = source_maker.track;
            const auto & source_sound = source_maker.edit_sound();
            source.share_samples( source_sound );
            source.set_sample_rate( source_sound.sample_rate() );
            auto source_state = source_sound.AudioSoundmaker::state();
            source_state.events = {};
            source_state.sequences.clear();
            source_state.active_sequence = 0;
            source_state.chops.clear();
            source_state.chop_parameters.clear();
            source_state.cherry_regions.clear();
            source.apply_state( source_state );
            if ( bounce_effects ) {
              copy_effects( *tracks.tracks[route], source_track );
              copy_effects( tracks.master, source_master );
            }
            unlock();
            rendered = render_bounce( source, source_track, source_master,
                                      bounce_effects, samples );
          }
          if ( !rendered ) {
            message = "Bounce exceeds the 1 GiB sample limit";
          } else {
            auto added = std::make_unique<Soundmaker>();
            added->name = "Bounce";
            added->track = route;
            if ( bounce_target == 0 ) {
              added->is_sampler = true;
              added->sampler.set_samples( std::move( samples ) );
              added->sampler.set_sample_rate( 48000 );
            } else if ( bounce_target == 1 ) {
              added->is_multisampler = true;
              added->multisampler.add_pad( std::move( samples ), 48000,
                                           "Bounce" );
            } else {
              added->is_chromatic = true;
              added->chromatic.set_samples( std::move( samples ) );
              added->chromatic.set_sample_rate( 48000 );
              added->chromatic.make_chromatic();
            }
            lock();
            tracks.add_soundmaker( std::move( added ) );
            unlock();
            sampler = bounce_target == 0;
            multi_sampler = bounce_target != 0;
            item = 0;
            const auto & new_sound =
              tracks.soundmakers[tracks.selected]->edit_sound();
            view.reset( new_sound.frames() );
            view.fit( 0, new_sound.end() );
            message = std::string( bounce_sequence ? "Bounced sequence to "
                                                   : "Bounced to " ) +
                      ( bounce_target == 0   ? "Sampler"
                        : bounce_target == 1 ? "Multisampler"
                                             : "Chromatic" );
            navigation.show_soundmaker();
          }
          menu_editing = false;
          bounce_sequence = false;
        }
        continue;
      }
    }
    Soundmaker & current = tracks.soundmakers.empty()
                             ? empty_soundmaker
                             : *tracks.soundmakers[tracks.selected];
    auto & audio_sound = current.audio;
    auto & sampler_sound = current.sampler;
    auto & mixer = *tracks.tracks[0];
    AudioSoundmaker & sound = current.sound();
    AudioSoundmaker & edit_sound = current.edit_sound();
    const bool preview_seek_selected =
      !explorer.entries().empty() &&
      explorer.entries()[explorer.selected()].path() == preview_path;
    if ( navigation.page() == Page::FileExplorer && !popup &&
         menu == Menu::None && !select_control.held() &&
         !navigation.modifier() ) {
      int delta = explorer_ramp.poll( SDL_GetTicks() );
      if ( delta )
        explorer.move( delta );
    } else {
      explorer_ramp.release();
      explorer_input = 0;
    }
    if ( navigation.page() == Page::FileExplorer && preview_seek_selected &&
         !popup && menu == Menu::None && !select_control.held() &&
         !navigation.modifier() && preview_seek_input ) {
      int delta = preview_seek_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        const size_t step = std::max<size_t>( 1, preview_view.length() / 312 );
        SDL_LockAudioDevice( preview_stream );
        const bool continue_full_playback =
          preview_full_playback && preview_sound.sample_playing();
        if ( preview_full_playback && !continue_full_playback ) {
          preview_seek_cursor = preview_sound.play_position();
          preview_full_playback = false;
        }
        preview_seek_cursor =
          seek_sample( preview_sound, preview_seek_cursor, delta, step, 0,
                       preview_sound.frames(), continue_full_playback );
        SDL_UnlockAudioDevice( preview_stream );
      }
    }
    if ( ( cherry_pick || lazy_chop_edit ) && !input_mapper.r2_held() ) {
      int delta = cherry_seek_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        const size_t step = std::max<size_t>( 1, view.length() / 312 );
        const size_t low = lazy_chop_edit ? sound.start() : 0;
        const size_t high = lazy_chop_edit ? sound.end() : sound.frames();
        lock();
        cherry_cursor =
          seek_sample( sound, cherry_seek_cursor, delta, step, low, high );
        unlock();
        cherry_seek_cursor = cherry_cursor;
      }
    }
    if ( !cherry_pick && !lazy_chop_edit &&
         navigation.page() != Page::TimeStretch &&
         navigation.page() != Page::Startup &&
         select_control.update( SDL_GetTicks(), menu ) ) {
      if ( chop_edit )
        chop_count = previous_chop_count;
      chop_edit = false;
      menu_editing = false;
      menu_item = 0;
    }
    if ( navigation.page() == Page::Sequencer && menu == Menu::None &&
         !select_control.held() && !navigation.modifier() ) {
      int delta = row_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( sequence_move_held && !sequence_selection.empty() ) {
          const int direction = delta > 0 ? 1 : -1;
          for ( int i = 0; i < std::abs( delta ); ++i ) {
            if ( !translate_sequence_events( sound, sequence_selection,
                                             direction, 0 ) )
              break;
            sequence_row = static_cast<size_t>(
              std::clamp( static_cast<int>( sequence_row ) + direction, 0,
                          static_cast<int>( sound.sequence_rows() ) - 1 ) );
            if ( sequence_marquee )
              marquee_row = static_cast<size_t>(
                std::clamp( static_cast<int>( marquee_row ) + direction, 0,
                            static_cast<int>( sound.sequence_rows() ) - 1 ) );
          }
        } else
          move_sequence_rows( sound, sequence_row, delta, event_drag, drag_row,
                              drag_start );
        unlock();
      }
    } else {
      row_ramp.release();
      row_input = 0;
    }
    if ( navigation.page() == Page::Sequencer && menu == Menu::None &&
         !select_control.held() && !navigation.modifier() ) {
      int delta = column_ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        const size_t snap = snap_options[snap_index].ticks;
        if ( sequence_move_held && !sequence_selection.empty() ) {
          const int direction = delta > 0 ? 1 : -1;
          for ( int i = 0; i < std::abs( delta ); ++i ) {
            const size_t step =
              move_sequence_column( sequence_column, direction, snap );
            const int shift =
              static_cast<int>( step ) - static_cast<int>( sequence_column );
            if ( !translate_sequence_events( sound, sequence_selection, 0,
                                             shift ) )
              break;
            sequence_column = step;
            if ( sequence_marquee )
              marquee_column = static_cast<size_t>( std::clamp(
                static_cast<int>( marquee_column ) + shift, 0,
                static_cast<int>( AudioSoundmaker::sequence_length ) - 1 ) );
          }
        } else {
          sequence_column =
            std::max( event_drag ? drag_start : size_t( 0 ),
                      move_sequence_column( sequence_column, delta, snap ) );
          if ( event_drag )
            sequence_column = resize_snapped_event( sound, drag_row, drag_start,
                                                    sequence_column, snap );
        }
        unlock();
      }
    } else {
      column_ramp.release();
      column_input = 0;
    }
    if ( navigation.page() == Page::Sequencer && menu == Menu::Page &&
         menu_editing && ( menu_item == 0 || menu_item == 2 ) ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( menu_item == 0 )
          tracks.adjust_tempo( delta );
        else
          tracks.adjust_sequence_bars( delta );
        unlock();
      }
    }
    if ( chop_edit && ( menu == Menu::Page || menu == Menu::None ) &&
         navigation.page() == Page::Chop ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta )
        adjust_chop_count( delta );
    }
    if ( menu_editing && menu_item == 0 &&
         ( menu == Menu::Page || menu == Menu::None ) &&
         navigation.page() == Page::Chop ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta )
        adjust_chop_mode( delta );
    }
    if ( navigation.page() == Page::TimeStretch && batch_chop_stretch &&
         menu_editing &&
         ( menu_item == 0 || menu_item == 2 || menu_item == 3 ) ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( menu_item == 0 ) {
          const int type = batch_stretch_mode == StretchMode::Off       ? 0
                           : batch_stretch_mode == StretchMode::Percent ? 1
                                                                        : 2;
          const int next = std::clamp( type + delta, 0, 2 );
          batch_stretch_mode = next == 0   ? StretchMode::Off
                               : next == 1 ? StretchMode::Percent
                                           : StretchMode::Beats;
          batch_mode_mixed = false;
          for ( size_t i = 0; i < chop_selection.size(); ++i )
            if ( chop_selection[i] )
              sampler_sound.set_chop_stretch(
                i, batch_stretch_mode, batch_stretch_algorithm,
                batch_stretch_percent, batch_stretch_beats, true, false, false,
                false );
        } else if ( batch_stretch_mode == StretchMode::Beats ) {
          int beats = batch_stretch_beats;
          if ( menu_item == 2 )
            beats += delta * 4;
          else
            beats += delta;
          batch_stretch_beats = std::clamp( beats, 1, 16 );
          batch_beats_mixed = false;
          for ( size_t i = 0; i < chop_selection.size(); ++i )
            if ( chop_selection[i] )
              sampler_sound.set_chop_stretch(
                i, batch_stretch_mode, batch_stretch_algorithm,
                batch_stretch_percent, batch_stretch_beats, false, false, false,
                true );
        } else {
          batch_stretch_percent =
            std::clamp( batch_stretch_percent + delta, 25, 400 );
          batch_percent_mixed = false;
          for ( size_t i = 0; i < chop_selection.size(); ++i )
            if ( chop_selection[i] )
              sampler_sound.set_chop_stretch(
                i, batch_stretch_mode, batch_stretch_algorithm,
                batch_stretch_percent, batch_stretch_beats, false, false, true,
                false );
        }
        unlock();
      }
    } else if ( navigation.page() == Page::TimeStretch && menu_editing &&
                ( menu_item == 0 || menu_item == 2 || menu_item == 3 ) ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( menu_item == 0 )
          adjust_stretch_type( edit_sound, delta );
        else if ( menu_item == 3 )
          adjust_stretch_beats( edit_sound, delta );
        else if ( edit_sound.stretch_mode() == StretchMode::Beats )
          adjust_stretch_bars( edit_sound, delta );
        else
          adjust_stretch_percent( edit_sound, delta );
        unlock();
      }
    }
    if ( navigation.page() == Page::Soundmaker && editing &&
         ( item == 4 || item == 5 ) ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        AudioSoundmaker * target = &edit_sound;
        if ( multi_sampler )
          if ( auto * pad = current.row_sampler().pad(
                 current.row_sampler().active_pad() ) )
            target = &pad->sound;
        adjust_envelope( current, *target, item == 4, delta );
        unlock();
      }
    }
    if ( navigation.page() == Page::Soundmaker && editing && item == 6 ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        AudioSoundmaker * target = &edit_sound;
        if ( multi_sampler )
          if ( auto * pad = current.row_sampler().pad(
                 current.row_sampler().active_pad() ) )
            target = &pad->sound;
        adjust_gain( current, *target, delta );
        unlock();
      }
    }
    if ( event_drag && navigation.page() == Page::Sequencer &&
         menu == Menu::None ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        size_t target = std::max(
          drag_start, move_sequence_column( sequence_column, delta,
                                            snap_options[snap_index].ticks ) );
        lock();
        sequence_column = resize_snapped_event(
          sound, drag_row, drag_start, target, snap_options[snap_index].ticks );
        unlock();
      }
    }
    if ( lazy_chop_edit && lazy_chop_menu && lazy_chop_menu_editing ) {
      const int delta = ramp.poll( SDL_GetTicks() );
      if ( delta )
        adjust_lazy_chop_menu( sampler_sound, delta );
    }
    if ( cherry_pick && cherry_menu && cherry_menu_editing &&
         cherry_menu_item < 3 && cherry_regions.size() ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        if ( cherry_menu_item == 0 )
          cherry_selected = static_cast<size_t>( std::clamp<long long>(
            static_cast<long long>( cherry_selected ) + delta, 0,
            static_cast<long long>( cherry_regions.size() - 1 ) ) );
        else {
          auto & region = cherry_regions[cherry_selected];
          adjust_region_boundary( sound, region, { 0, sound.frames() },
                                  cherry_menu_item == 1, delta );
        }
      }
    }
    if ( editing && ( !group_edit || item >= 2 ) && ( item < 2 || item == 3 ) &&
         navigation.page() == Page::Soundmaker ) {
      int delta = ramp.poll( SDL_GetTicks() );
      if ( delta ) {
        lock();
        if ( item == 0 )
          adjust_range( current, true, view.scale( delta ) );
        else if ( item == 1 )
          adjust_range( current, false, view.scale( delta ) );
        else
          adjust_pitch( current, delta );
        unlock();
        if ( item < 2 ) {
          boundary_preview_cursor = audition_boundary( edit_sound, item == 0 );
          boundary_preview_input = held_input;
        }
      }
    }
    SequenceView sequence{};
    if ( navigation.page() == Page::Soundmaker ||
         navigation.page() == Page::TimeStretch ||
         ( navigation.page() == Page::Chop && lazy_chop_edit ) ) {
      lock();
      sequence.playing = sound.transport_playing();
      sequence.sample_playing = edit_sound.sample_playing();
      sequence.sample_position = edit_sound.play_position();
      sequence.sample_positions = edit_sound.play_positions();
      unlock();
      if ( cherry_pick || lazy_chop_edit ) {
        if ( cherry_seek_input || ( cherry_pick && cherry_menu ) ||
             ( lazy_chop_edit && lazy_chop_menu &&
               ( !sequence.sample_playing || boundary_preview_input ) ) ) {
          sequence.sample_position = cherry_cursor;
          sequence.sample_positions = { sequence.sample_position };
        } else
          cherry_cursor = sequence.sample_position;
      }
      if ( boundary_preview_input &&
           ( navigation.page() == Page::Soundmaker ||
             ( navigation.page() == Page::Chop && lazy_chop_edit ) ) ) {
        sequence.sample_position = boundary_preview_cursor;
        sequence.sample_positions = { sequence.sample_position };
        sequence.sample_playing = true;
      }
      if ( ( cherry_pick || lazy_chop_edit ) &&
           !( cherry_pick && cherry_menu ) )
        view.anchor( sequence.sample_position, 25 );
    }
    if ( navigation.page() == Page::Sequencer ) {
      lock();
      sequence.playing = sound.transport_playing();
      sequence.gated_audition = gated_audition;
      sequence.follow_playhead = follow_playhead;
      sequence.play_step = sound.play_step();
      sequence.tempo = sound.tempo();
      sequence.bars = sound.sequence_bars();
      sequence.index = sound.sequence_index();
      sequence.count = sound.sequence_count();
      sequence.append_target = sequence_append_target;
      sequence.rows = has_soundmaker ? sound.sequence_rows() : 0;
      sequence.selected_events = sequence_selection;
      sequence.marquee = sequence_marquee;
      sequence.marquee_row = marquee_row;
      sequence.marquee_column = marquee_column;
      if ( has_soundmaker )
        sequence.onion_events =
          sequence_onion_events( tracks, tracks.selected );
      if ( sequence.rows )
        sequence_row = std::min( sequence_row, sequence.rows - 1 );
      for ( size_t row = 0; row < sequence.rows; ++row )
        sequence.steps[row] = sound.sequence_events( row );
      if ( multi_sampler )
        for ( size_t row = 0; row < sequence.rows; ++row )
          if ( const auto * pad = current.row_sampler().pad( row ) )
            sequence.row_names[row] = pad->name.substr( 0, 4 );
      unlock();
      zoom_steps = std::min( zoom_steps, static_cast<size_t>( sequence.bars ) *
                                           AudioSoundmaker::ticks_per_bar );
    }
    MixerLevels mixer_levels = mixer.take_levels();
    auto master_levels = tracks.master.take_levels();
    mixer_levels.master_left = master_levels.master_left;
    mixer_levels.master_right = master_levels.master_right;
    ScreenState screen_state{ item,
                              chop_count,
                              menu_item,
                              startup_item,
                              chop_mode,
                              editing,
                              popup,
                              has_soundmaker,
                              chop_edit,
                              menu_editing,
                              settings.show_controls,
                              sequence_row,
                              sequence_column,
                              zoom_steps,
                              snap_index,
                              menu,
                              sequence,
                              save_name,
                              save_error,
                              name_keyboard.row,
                              name_keyboard.column,
                              name_keyboard.uppercase,
                              mixer_item,
                              mixer.track_db(),
                              tracks.master.master_db(),
                              effect_slot,
                              effect_option,
                              mixer_levels };
    screen_state.delete_prompt = delete_prompt;
    screen_state.sequence_row_height = sequence_row_height;
    screen_state.mixer_control = mixer_control;
    screen_state.mixer_editing = mixer_editing;
    for ( auto & bus : tracks.tracks ) {
      screen_state.track_gains.push_back( bus->track_db() );
      screen_state.track_mutes.push_back( bus->muted() );
      screen_state.track_solos.push_back( bus->solo() );
      screen_state.track_effects.push_back( bus->effects() );
      std::array<bool, 4> effect_enabled{};
      for ( size_t slot = 0; slot < effect_enabled.size(); ++slot )
        effect_enabled[slot] = bus->effect_enabled( slot );
      screen_state.track_effect_enabled.push_back( effect_enabled );
      screen_state.track_levels.push_back(
        bus.get() == &mixer ? mixer_levels : bus->take_levels() );
    }
    screen_state.master_muted = tracks.master.muted();
    screen_state.master_effects = tracks.master.effects();
    for ( size_t slot = 0; slot < screen_state.master_effect_enabled.size();
          ++slot )
      screen_state.master_effect_enabled[slot] =
        tracks.master.effect_enabled( slot );
    screen_state.limiter_editing = limiter_editing;
    if ( navigation.page() == Page::Limiter ) {
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      screen_state.limiter_pre_gain =
        bus.pre_gain_db( static_cast<size_t>( effect_slot ) );
      screen_state.limiter_meters =
        bus.take_effect_meters( static_cast<size_t>( effect_slot ) );
    } else if ( navigation.page() == Page::Compressor ) {
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      screen_state.limiter_pre_gain =
        bus.pre_gain_db( static_cast<size_t>( effect_slot ) );
      screen_state.compressor_settings =
        bus.compressor_settings( static_cast<size_t>( effect_slot ) );
      screen_state.compressor_parameter = compressor_parameter;
      screen_state.compressor_editing = compressor_editing;
      screen_state.compressor_meters =
        bus.take_effect_meters( static_cast<size_t>( effect_slot ) );
    } else if ( navigation.page() == Page::Equalizer ) {
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      screen_state.equalizer_settings =
        bus.equalizer_settings( static_cast<size_t>( effect_slot ) );
      bus.set_spectrum_slot( static_cast<size_t>( effect_slot ) );
      screen_state.spectrum = bus.spectrum();
      screen_state.equalizer_band = equalizer_band;
      screen_state.equalizer_editing = equalizer_editing;
    } else if ( navigation.page() == Page::Sidechain ) {
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      screen_state.sidechain_settings =
        bus.sidechain_settings( static_cast<size_t>( effect_slot ) );
      screen_state.sidechain_parameter = sidechain_parameter;
      screen_state.sidechain_editing = sidechain_editing;
      screen_state.compressor_meters =
        bus.take_effect_meters( static_cast<size_t>( effect_slot ) );
    } else if ( navigation.page() == Page::Drive ) {
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      screen_state.drive_settings =
        bus.drive_settings( static_cast<size_t>( effect_slot ) );
      screen_state.drive_parameter = drive_parameter;
      screen_state.drive_editing = drive_editing;
    } else if ( navigation.page() == Page::Clipper ) {
      Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                      ? *tracks.tracks[mixer_item]
                      : tracks.master;
      screen_state.limiter_pre_gain =
        bus.pre_gain_db( static_cast<size_t>( effect_slot ) );
      screen_state.clipper_settings =
        bus.clipper_settings( static_cast<size_t>( effect_slot ) );
      screen_state.clipper_parameter = clipper_parameter;
      screen_state.clipper_editing = clipper_editing;
      screen_state.clipper_meters =
        bus.take_effect_meters( static_cast<size_t>( effect_slot ) );
    }
    screen_state.selected_soundmaker = tracks.selected;
    screen_state.soundmaker_count = tracks.soundmakers.size();
    screen_state.routed_track = current.track;
    screen_state.multisampler = multi_sampler;
    screen_state.multisampler_page = multisampler_page;
    screen_state.multisampler_main =
      current.is_multisampler && multisampler_page == 0;
    screen_state.multisampler_item = multisampler_item;
    screen_state.multisampler_pitch = multisampler_pitch;
    screen_state.multisampler_pitch_editing = multisampler_pitch_editing;
    screen_state.multisampler_polyphonic = current.multisampler.polyphonic();
    if ( multi_sampler ) {
      const auto & multi = current.row_sampler();
      bool first_pitch = true;
      for ( const auto & pad : multi.pads() ) {
        screen_state.multisampler_names.push_back( pad.name );
        screen_state.multisampler_pitches.push_back( pad.sound.pitch() );
        screen_state.multisampler_playing.push_back(
          pad.sound.sample_playing() );
        if ( first_pitch ) {
          screen_state.multisampler_pitch = pad.sound.pitch();
          first_pitch = false;
        } else if ( screen_state.multisampler_pitch != pad.sound.pitch() )
          screen_state.multisampler_pitch_mixed = true;
      }
    }
    screen_state.chromatic = current.is_chromatic;
    if ( multi_sampler ) {
      if ( const auto * pad =
             current.row_sampler().pad( current.row_sampler().active_pad() ) ) {
        screen_state.attack_ms = pad->sound.attack_ms();
        screen_state.release_ms = pad->sound.release_ms();
        screen_state.sample_polyphonic = pad->sound.polyphonic();
        screen_state.gain_db = pad->sound.gain_db();
      }
    } else {
      screen_state.attack_ms = edit_sound.attack_ms();
      screen_state.release_ms = edit_sound.release_ms();
      screen_state.gain_db = edit_sound.gain_db();
    }
    screen_state.load_append_available =
      popup && multi_sampler && !startup_file_browser;
    screen_state.load_replace_available = popup && replace_sample_pending;
    screen_state.load_option = load_option;
    screen_state.soundmaker_name = current.name;
    if ( multi_sampler )
      if ( const auto * pad =
             current.row_sampler().pad( current.row_sampler().active_pad() ) ) {
        screen_state.sample_filename = pad->name;
        screen_state.sample_index = current.row_sampler().active_pad() + 1;
        screen_state.sample_count = current.row_sampler().pads().size();
      }
    if ( screen_state.sample_filename.empty() )
      screen_state.sample_filename = current.filename;
    screen_state.cherry_pick = cherry_pick;
    screen_state.cherry_pending = cherry_pending;
    screen_state.cherry_exit = cherry_exit;
    screen_state.cherry_menu = cherry_menu;
    screen_state.cherry_menu_editing = cherry_menu_editing;
    screen_state.cherry_create_chops = cherry_create_chops;
    screen_state.cherry_chops_available =
      sampler && sampler_sound.chop_index() == 0;
    screen_state.cherry_menu_item = cherry_menu_item;
    screen_state.cherry_start = cherry_start;
    screen_state.cherry_position = sequence.sample_position;
    screen_state.cherry_selected = cherry_selected;
    screen_state.sampler_group = current.group;
    screen_state.sampler_group_size =
      tracks.sampler_group_size( current.group );
    screen_state.group_edit = group_edit;
    screen_state.chop_selection_page = navigation.page() == Page::ChopSelection;
    screen_state.chop_selection = chop_selection;
    screen_state.chop_selection_index = chop_selection_index;
    screen_state.selected_chop_count = static_cast<size_t>(
      std::count( chop_selection.begin(), chop_selection.end(), true ) );
    screen_state.selected_chop_settings = sampler &&
                                          sampler_sound.chop_index() == 0 &&
                                          screen_state.selected_chop_count != 0;
    if ( screen_state.selected_chop_settings ) {
      bool first = true;
      const auto & params = sampler_sound.chop_parameters();
      for ( size_t i = 0; i < chop_selection.size() && i < params.size();
            ++i ) {
        if ( !chop_selection[i] )
          continue;
        const auto & value = params[i];
        if ( first ) {
          screen_state.selected_chop_gated = value.gated;
          screen_state.selected_chop_polyphonic = value.polyphonic;
          screen_state.selected_chop_pitch = value.pitch;
          screen_state.selected_chop_attack_ms = value.attack_ms;
          screen_state.selected_chop_release_ms = value.release_ms;
          screen_state.selected_chop_gain_db = value.gain_db;
          first = false;
          continue;
        }
        screen_state.selected_chop_gate_mixed |=
          screen_state.selected_chop_gated != value.gated;
        screen_state.selected_chop_poly_mixed |=
          screen_state.selected_chop_polyphonic != value.polyphonic;
        screen_state.selected_chop_pitch_mixed |=
          screen_state.selected_chop_pitch != value.pitch;
        screen_state.selected_chop_attack_mixed |=
          screen_state.selected_chop_attack_ms != value.attack_ms;
        screen_state.selected_chop_release_mixed |=
          screen_state.selected_chop_release_ms != value.release_ms;
        screen_state.selected_chop_gain_mixed |=
          screen_state.selected_chop_gain_db != value.gain_db;
      }
    }
    screen_state.batch_chop_stretch = batch_chop_stretch;
    screen_state.batch_stretch_mode = batch_stretch_mode;
    screen_state.batch_stretch_algorithm = batch_stretch_algorithm;
    screen_state.batch_stretch_percent = batch_stretch_percent;
    screen_state.batch_stretch_beats = batch_stretch_beats;
    screen_state.batch_mode_mixed = batch_mode_mixed;
    screen_state.batch_algorithm_mixed = batch_algorithm_mixed;
    screen_state.batch_percent_mixed = batch_percent_mixed;
    screen_state.batch_beats_mixed = batch_beats_mixed;
    screen_state.lazy_chop_edit = lazy_chop_edit;
    screen_state.lazy_chop_menu = lazy_chop_menu;
    screen_state.lazy_chop_menu_editing = lazy_chop_menu_editing;
    screen_state.lazy_chop_menu_item = lazy_chop_menu_item;
    screen_state.bounce_target = bounce_target;
    screen_state.bounce_effects = bounce_effects;
    screen_state.bounce_item = bounce_row;
    screen_state.bounce_sequence = bounce_sequence;
    screen_state.chop_markers = chop_markers.markers();
    screen_state.chop_marker_selected = chop_markers.selected();
    screen_state.chop_cursor = cherry_cursor;
    if ( cherry_pick )
      screen_state.cherry_regions = cherry_regions;
    const bool file_preview_selected =
      navigation.page() == Page::FileExplorer && !explorer.entries().empty() &&
      explorer.entries()[explorer.selected()].path() == preview_path;
    size_t preview_position = 0;
    bool preview_playing = false;
    if ( preview_stream ) {
      SDL_LockAudioDevice( preview_stream );
      const size_t audio_position = preview_sound.play_position();
      preview_playing = preview_sound.sample_playing();
      if ( preview_full_playback && !preview_playing ) {
        preview_seek_cursor = audio_position;
        preview_full_playback = false;
      }
      preview_position = preview_full_playback && preview_playing
                           ? audio_position
                           : preview_seek_cursor;
      SDL_UnlockAudioDevice( preview_stream );
    }
    screens.draw( renderer, navigation, explorer, edit_sound, preview_sound,
                  file_preview_selected, preview_path.u8string(),
                  preview_position, preview_playing, preview_view, view,
                  message, sampler ? &sampler_sound : nullptr, screen_state );
    SDL_Delay( 16 );
  }
  if ( stream )
    SDL_CloseAudioDevice( stream );
  if ( preview_stream )
    SDL_CloseAudioDevice( preview_stream );
  for ( auto * gamepad : gamepads )
    SDL_CloseGamepad( gamepad );
  SDL_DestroyRenderer( renderer );
  SDL_DestroyWindow( window );
  SDL_Quit();
  return 0;
}
