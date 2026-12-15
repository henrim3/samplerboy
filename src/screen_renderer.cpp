#include "screen_renderer.h"
#include "effect_catalog.h"
#include "name_keyboard.h"
#include "screen_renderer_pages.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined( __linux__ )
#include <fstream>
#include <sstream>
#endif

void ScreenRenderer::PeakIndex::reset() {
  samples = nullptr;
  frames = leaf_count = 0;
  tree.clear();
}

void ScreenRenderer::PeakIndex::prepare( const std::vector<float> & audio ) {
  if ( samples == audio.data() && frames == audio.size() / 2 )
    return;
  samples = audio.data();
  frames = audio.size() / 2;
  constexpr size_t block_frames = 256;
  const size_t blocks = ( frames + block_frames - 1 ) / block_frames;
  leaf_count = 1;
  while ( leaf_count < blocks )
    leaf_count *= 2;
  tree.assign( leaf_count * 2, 0 );
  for ( size_t block = 0; block < blocks; ++block ) {
    const size_t begin = block * block_frames;
    const size_t end = std::min( frames, begin + block_frames );
    float peak = 0;
    for ( size_t frame = begin; frame < end; ++frame )
      peak = std::max( peak, std::max( std::abs( audio[2 * frame] ),
                                       std::abs( audio[2 * frame + 1] ) ) );
    tree[leaf_count + block] = peak;
  }
  for ( size_t node = leaf_count; node-- > 1; )
    tree[node] = std::max( tree[2 * node], tree[2 * node + 1] );
}

float ScreenRenderer::PeakIndex::range_max( size_t begin, size_t end ) const {
  constexpr size_t block_frames = 256;
  begin = std::min( begin, frames );
  end = std::clamp( end, begin, frames );
  auto scan = [&]( size_t first, size_t last ) {
    float peak = 0;
    for ( size_t frame = first; frame < last; ++frame )
      peak = std::max( peak, std::max( std::abs( samples[2 * frame] ),
                                       std::abs( samples[2 * frame + 1] ) ) );
    return peak;
  };
  const size_t first_block =
    begin / block_frames + ( begin % block_frames != 0 );
  const size_t last_block = end / block_frames;
  if ( first_block >= last_block )
    return scan( begin, end );

  float peak = scan( begin, first_block * block_frames );
  size_t first = first_block + leaf_count, last = last_block + leaf_count;
  while ( first < last ) {
    if ( first & 1 )
      peak = std::max( peak, tree[first++] );
    if ( last & 1 )
      peak = std::max( peak, tree[--last] );
    first /= 2;
    last /= 2;
  }
  return std::max( peak, scan( last_block * block_frames, end ) );
}

void ScreenRenderer::prepare_sampler_waveforms(
  const SamplerSoundmaker & sampler, const ScreenState & state,
  bool all_chops ) {
  const auto & samples = sampler.samples();
  SamplerThumbnailCache * cache = nullptr;
  for ( auto & candidate : _combo_sampler_caches )
    if ( candidate.sampler == &sampler ) {
      cache = &candidate;
      break;
    }
  if ( !cache ) {
    constexpr size_t combo_sampler_cache_limit = 64;
    if ( _combo_sampler_caches.size() >= combo_sampler_cache_limit ) {
      const auto oldest = std::min_element(
        _combo_sampler_caches.begin(), _combo_sampler_caches.end(),
        []( const SamplerThumbnailCache & left,
            const SamplerThumbnailCache & right ) {
          return left.last_used < right.last_used;
        } );
      _combo_sampler_caches.erase( oldest );
    }
    _combo_sampler_caches.emplace_back();
    cache = &_combo_sampler_caches.back();
    cache->sampler = &sampler;
  }
  if ( ++_combo_cache_clock == 0 )
    ++_combo_cache_clock;
  cache->last_used = _combo_cache_clock;
  if ( cache->samples != samples.data() ||
       cache->sample_generation != sampler.sample_generation() ) {
    cache->samples = samples.data();
    cache->sample_generation = sampler.sample_generation();
    cache->chops.clear();
  }
  cache->chops.resize( sampler.chop_count() );
  _combo_pad_waveforms.fill( nullptr );
  if ( all_chops )
    _chop_grid_waveforms.assign( sampler.chop_count(), nullptr );
  else
    _chop_grid_waveforms.clear();

  auto mapped_chop = [&]( size_t pad ) {
    return state.combo_map_editing && state.combo_map_cursor == pad
             ? state.combo_map_value
             : state.combo_chops[pad];
  };
  auto requested_chop = [&]( size_t index ) {
    if ( all_chops )
      return true;
    for ( size_t pad = 0; pad < sampler_combo_pad_count; ++pad )
      if ( mapped_chop( pad ) == static_cast<int>( index ) )
        return true;
    return false;
  };
  bool needs_peaks = false;
  for ( size_t index = 0; index < sampler.chop_count(); ++index ) {
    if ( !requested_chop( index ) )
      continue;
    const auto [start, end] = sampler.chops()[index];
    const auto & thumbnail = cache->chops[index];
    needs_peaks |= !thumbnail.valid ||
                   thumbnail.generation != sampler.chop_generation( index ) ||
                   thumbnail.start != start || thumbnail.end != end;
  }
  if ( needs_peaks ) {
    if ( _combo_peak_sampler != &sampler ||
         _combo_peak_samples != samples.data() ||
         _combo_peak_sample_generation != sampler.sample_generation() ) {
      _combo_peak_sampler = &sampler;
      _combo_peak_samples = samples.data();
      _combo_peak_sample_generation = sampler.sample_generation();
      _combo_peak_index.reset();
    }
    _combo_peak_index.prepare( samples );
  }

  for ( size_t index = 0; index < sampler.chop_count(); ++index ) {
    if ( !requested_chop( index ) )
      continue;

    const auto [start, end] = sampler.chops()[index];
    const size_t generation = sampler.chop_generation( index );
    auto & thumbnail = cache->chops[index];
    if ( !thumbnail.valid || thumbnail.generation != generation ||
         thumbnail.start != start || thumbnail.end != end ) {
      thumbnail.peaks.fill( 0 );
      if ( end > start ) {
        const size_t span = end - start;
        for ( size_t bin = 0; bin < thumbnail.peaks.size(); ++bin ) {
          const size_t bin_start = bin * span / thumbnail.peaks.size();
          const size_t bin_end = std::max(
            bin_start + 1, ( bin + 1 ) * span / thumbnail.peaks.size() );
          thumbnail.peaks[bin] = _combo_peak_index.range_max(
            start + bin_start, std::min( end, start + bin_end ) );
        }
      }
      thumbnail.generation = generation;
      thumbnail.start = start;
      thumbnail.end = end;
      thumbnail.valid = true;
    }
    if ( all_chops )
      _chop_grid_waveforms[index] = &thumbnail.peaks;
  }
  for ( size_t pad = 0; pad < sampler_combo_pad_count; ++pad ) {
    const int chop = mapped_chop( pad );
    if ( chop >= 0 && static_cast<size_t>( chop ) < sampler.chop_count() )
      _combo_pad_waveforms[pad] =
        &cache->chops[static_cast<size_t>( chop )].peaks;
  }
}

void ScreenRenderer::prepare_multisampler_waveforms(
  const MultiSamplerSoundmaker & multisampler ) {
  const auto & pads = multisampler.pads();
  _multisampler_waveforms.assign( pads.size(), nullptr );
  _multisampler_thumbnail_caches.resize( pads.size() );
  for ( size_t index = 0; index < pads.size(); ++index ) {
    const auto & sound = pads[index].sound;
    const auto & samples = sound.samples();
    auto & thumbnail = _multisampler_thumbnail_caches[index];
    const size_t start = std::min( sound.start(), sound.frames() );
    const size_t end = std::clamp( sound.end(), start, sound.frames() );
    if ( thumbnail.valid && thumbnail.sound == &sound &&
         thumbnail.samples == samples.data() &&
         thumbnail.sample_generation == sound.sample_generation() &&
         thumbnail.start == start && thumbnail.end == end ) {
      _multisampler_waveforms[index] = &thumbnail.peaks;
      continue;
    }

    thumbnail.peaks.fill( 0 );
    if ( end > start ) {
      const size_t span = end - start;
      constexpr size_t probes_per_bin = 8;
      for ( size_t bin = 0; bin < thumbnail.peaks.size(); ++bin ) {
        const size_t bin_start = start + bin * span / thumbnail.peaks.size();
        const size_t bin_end = std::max(
          bin_start + 1, start + ( bin + 1 ) * span / thumbnail.peaks.size() );
        const size_t length = std::min( end, bin_end ) - bin_start;
        const size_t probes = std::min( probes_per_bin, length );
        for ( size_t probe = 0; probe < probes; ++probe ) {
          const size_t frame =
            bin_start +
            ( probes == 1 ? 0 : probe * ( length - 1 ) / ( probes - 1 ) );
          thumbnail.peaks[bin] =
            std::max( thumbnail.peaks[bin],
                      std::max( std::abs( samples[2 * frame] ),
                                std::abs( samples[2 * frame + 1] ) ) );
        }
      }
    }
    thumbnail.sound = &sound;
    thumbnail.samples = samples.data();
    thumbnail.sample_generation = sound.sample_generation();
    thumbnail.start = start;
    thumbnail.end = end;
    thumbnail.valid = true;
    _multisampler_waveforms[index] = &thumbnail.peaks;
  }
}

static std::string system_usage() {
  static Uint64 last_update = 0;
  static std::uint64_t previous_total = 0, previous_idle = 0;
  static std::string cpu = "--", ram = "--";
  const Uint64 now = SDL_GetTicks();
  if ( last_update && now - last_update < 1000 )
    return "CPU " + cpu + "%  RAM " + ram + "%";
  last_update = now ? now : 1;
  std::uint64_t total = 0, idle = 0;
#ifdef _WIN32
  FILETIME idle_time, kernel_time, user_time;
  auto value = []( FILETIME time ) {
    return ( static_cast<std::uint64_t>( time.dwHighDateTime ) << 32 ) |
           time.dwLowDateTime;
  };
  if ( GetSystemTimes( &idle_time, &kernel_time, &user_time ) ) {
    idle = value( idle_time );
    total = value( kernel_time ) + value( user_time );
  }
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof( memory );
  ram = GlobalMemoryStatusEx( &memory ) ? std::to_string( memory.dwMemoryLoad )
                                        : "--";
#elif defined( __linux__ )
  std::ifstream stat( "/proc/stat" );
  std::string line, label;
  if ( std::getline( stat, line ) ) {
    std::istringstream values( line );
    std::uint64_t user, nice, system, idle_time, iowait, irq, softirq, steal;
    if ( values >> label >> user >> nice >> system >> idle_time >> iowait >>
           irq >> softirq >> steal &&
         label == "cpu" ) {
      idle = idle_time + iowait;
      total = user + nice + system + idle + irq + softirq + steal;
    }
  }
  std::ifstream meminfo( "/proc/meminfo" );
  std::uint64_t memory_total = 0, available = 0, amount;
  bool have_available = false;
  while ( std::getline( meminfo, line ) ) {
    std::istringstream values( line );
    if ( values >> label >> amount ) {
      if ( label == "MemTotal:" )
        memory_total = amount;
      else if ( label == "MemAvailable:" ) {
        available = amount;
        have_available = true;
      }
    }
  }
  ram = memory_total && have_available && available <= memory_total
          ? std::to_string( ( memory_total - available ) * 100 / memory_total )
          : "--";
#endif
  cpu = "--";
  if ( previous_total && total > previous_total && idle >= previous_idle &&
       idle - previous_idle <= total - previous_total )
    cpu = std::to_string( 100 - ( idle - previous_idle ) * 100 /
                                  ( total - previous_total ) );
  previous_total = total;
  previous_idle = idle;
  return "CPU " + cpu + "%  RAM " + ram + "%";
}

static int battery_percent() {
  static Uint64 last_update = 0;
  static int percent = -1;
  const Uint64 now = SDL_GetTicks();
  if ( !last_update || now - last_update >= 2000 ) {
    SDL_GetPowerInfo( nullptr, &percent );
    last_update = now ? now : 1;
  }
  return percent;
}

static void menu_box( SDL_Renderer * renderer, float y, float height ) {
  SDL_FRect box{ 0, y, 320, height };
  draw_color( renderer, ThemeColor::Surface );
  SDL_RenderFillRect( renderer, &box );
  draw_color( renderer, ThemeColor::Text );
}

static void settings_menu( SDL_Renderer * renderer,
                           const std::vector<std::string> & items, int selected,
                           int first, bool editing, bool show_controls,
                           bool coarse_edit = false,
                           const char * controls_hint = nullptr,
                           int visible_rows = 4, int controls_y = 164 ) {
  int index = 0;
  for ( const auto & item : items ) {
    if ( index >= first && index < first + visible_rows ) {
      const std::string text =
        std::string( index == selected ? ( editing ? "* " : "> " ) : "  " ) +
        item;
      SDL_RenderDebugText( renderer, 4, 96.0f + ( index - first ) * 16.0f,
                           text.substr( 0, 39 ).c_str() );
    }
    ++index;
  }
  if ( show_controls )
    SDL_RenderDebugText( renderer, 4, controls_y,
                         controls_hint ? controls_hint
                         : editing
                           ? ( coarse_edit ? "A/B: Done  L/R: Fine  U/D: +/-10"
                                           : "A/B: Done  Left/Right: Change" )
                           : "A: Edit  Up/Down: Select" );
}

size_t ScreenRenderer::first_menu_row( const std::string & context,
                                       size_t selected, size_t item_count,
                                       size_t visible_rows ) {
  if ( !visible_rows || !item_count )
    return 0;
  selected = std::min( selected, item_count - 1 );
  if ( context != _menu_scroll_context || item_count != _menu_scroll_count ) {
    _menu_scroll_context = context;
    _menu_scroll_count = item_count;
    _menu_scroll_first = 0;
  } else if ( selected > _menu_scroll_selected &&
              selected >= _menu_scroll_first + visible_rows ) {
    _menu_scroll_first = selected - visible_rows + 1;
  } else if ( selected < _menu_scroll_selected &&
              selected < _menu_scroll_first ) {
    _menu_scroll_first = selected;
  }
  _menu_scroll_selected = selected;
  return std::min( _menu_scroll_first,
                   item_count > visible_rows ? item_count - visible_rows : 0 );
}

size_t ScreenRenderer::first_sequence_row( const AudioSoundmaker & soundmaker,
                                           size_t selected, size_t row_count,
                                           size_t visible_rows ) {
  if ( !row_count ) {
    _sequence_scroll_soundmaker = &soundmaker;
    _sequence_scroll_first = _sequence_scroll_selected =
      _sequence_scroll_count = 0;
    return 0;
  }
  if ( !visible_rows )
    return 0;
  selected = std::min( selected, row_count - 1 );
  if ( &soundmaker != _sequence_scroll_soundmaker ||
       row_count != _sequence_scroll_count ) {
    _sequence_scroll_soundmaker = &soundmaker;
    _sequence_scroll_count = row_count;
    _sequence_scroll_first = 0;
  } else if ( selected > _sequence_scroll_selected &&
              selected >= _sequence_scroll_first + visible_rows ) {
    _sequence_scroll_first = selected - visible_rows + 1;
  } else if ( selected < _sequence_scroll_selected &&
              selected < _sequence_scroll_first ) {
    _sequence_scroll_first = selected;
  }
  _sequence_scroll_selected = selected;
  return std::min( _sequence_scroll_first,
                   row_count > visible_rows ? row_count - visible_rows : 0 );
}

void ScreenRenderer::draw_loading( SDL_Renderer * renderer,
                                   const std::string & filename ) {
  int output_width = 0, output_height = 0;
  SDL_GetRendererOutputSize( renderer, &output_width, &output_height );
  if ( output_width > 0 && output_height > 0 )
    SDL_SetRenderScale( renderer, output_width / 320.0f,
                        output_height / 240.0f );
  draw_color( renderer, ThemeColor::Background );
  SDL_RenderClear( renderer );
  draw_color( renderer, ThemeColor::Text );
  constexpr int logical_width = 320;
  constexpr int character_width = 6;
  constexpr char title[] = "Loading project";
  const auto label = filename.substr( 0, 36 );
  SDL_RenderDebugText(
    renderer, ( logical_width - ( sizeof( title ) - 1 ) * character_width ) / 2,
    94, title );
  SDL_RenderDebugText( renderer,
                       ( logical_width - label.size() * character_width ) / 2,
                       116, label.c_str() );
  SDL_FRect bar{ 40, 132, 240, 12 };
  draw_color( renderer, ThemeColor::Surface );
  SDL_RenderFillRect( renderer, &bar );
  const int step = static_cast<int>( ( SDL_GetTicks() / 8 ) % 360 );
  bar.x += step <= 180 ? step : 360 - step;
  bar.w = 60;
  draw_color( renderer, ThemeColor::Accent );
  SDL_RenderFillRect( renderer, &bar );
  SDL_SetRenderScale( renderer, 1, 1 );
  SDL_RenderPresent( renderer );
}

void ScreenRenderer::draw(
  SDL_Renderer * renderer, Navigation & navigation, FileExplorer & explorer,
  AudioSoundmaker & sound, AudioSoundmaker & preview_sound,
  bool file_preview_selected, const std::string & preview_path,
  size_t preview_position, bool preview_playing, WaveformView & preview_view,
  WaveformView & view, const std::string & message, SamplerSoundmaker * sampler,
  const MultiSamplerSoundmaker * multisampler_soundmaker,
  const ScreenState & state ) {
  const auto & [item, chop_count, menu_item, startup_item, chop_mode, editing,
                popup, has_soundmaker, chop_edit, menu_editing, show_controls,
                sequence_row, sequence_column, sequence_zoom, sequence_snap,
                menu, sequence, save_name, save_error, keyboard_row,
                keyboard_column, keyboard_uppercase, mixer_item, track_db,
                master_db, effect_slot, effect_option, effect_editors,
                mixer_levels, mixer_parameter, track_gains, track_pans,
                master_pan, track_effects, track_effect_enabled, master_effects,
                master_effect_enabled, track_levels, selected_soundmaker,
                soundmaker_count, routed_track, soundmaker_name,
                sample_filename, sample_index, sample_count, cherry_pick,
                cherry_pending, cherry_exit, cherry_menu, cherry_menu_editing,
                cherry_create_chops, cherry_chops_available, cherry_menu_item,
                cherry_start, cherry_position, cherry_selected, cherry_regions,
                sampler_group, sampler_group_size, group_edit,
                chop_selection_page, chop_selection, chop_selection_index,
                selected_chop_count, batch_chop_stretch, batch_stretch_mode,
                batch_stretch_algorithm, batch_stretch_percent,
                batch_stretch_beats, batch_mode_mixed, batch_algorithm_mixed,
                batch_percent_mixed, batch_beats_mixed, delete_prompt,
                multisampler, multisampler_page, multisampler_main,
                multisampler_names, multisampler_pitches, multisampler_playing,
                multisampler_item, multisampler_pitch,
                multisampler_pitch_editing, multisampler_pitch_mixed,
                multisampler_polyphonic, sample_polyphonic, load_option,
                load_append_available, load_replace_available, boundary_preview,
                lazy_chop_edit, chop_split_selected, lazy_chop_menu,
                lazy_chop_menu_editing, lazy_chop_menu_item, chop_markers,
                chop_marker_selected, chop_cursor, limiter_pre_gain,
                limiter_meters, compressor_settings, compressor_meters,
                equalizer_settings, spectrum, sidechain_settings,
                drive_settings, attack_ms, release_ms, gain_db, tone, pan,
                chromatic, selected_chop_settings, selected_chop_gated,
                selected_chop_gate_mixed, selected_chop_polyphonic,
                selected_chop_poly_mixed, selected_chop_pitch,
                selected_chop_attack_ms, selected_chop_release_ms,
                selected_chop_gain_db, selected_chop_tone, selected_chop_pan,
                selected_chop_pitch_mixed, selected_chop_attack_mixed,
                selected_chop_release_mixed, selected_chop_gain_mixed,
                selected_chop_tone_mixed, selected_chop_pan_mixed, track_mutes,
                track_solos, master_muted, mixer_editing, bounce_target,
                bounce_item, bounce_effects, bounce_sequence, clipper_settings,
                clipper_meters, maximizer_settings, maximizer_meters,
                sequence_row_height, autosave, startup_autosave_available,
                chop_grid_cursor, combo_chops, combo_map_cursor,
                combo_map_value, combo_map_editing, combo_set, combo_bank,
                combo_pad_trigger_flash, multisampler_grid_cursor,
                preview_one_shot, preview_gated, soundmaker_one_shot,
                soundmaker_gated, play_indicator_visible,
                sequencer_menu_section, soundmaker_menu_section,
                reverb_settings, switcher_visible, soundmaker_options,
                multisampler_play_positions, phone_connected, phone_recording,
                phone_peak, phone_frames, phone_error, combo_audition] = state;
  static_cast<void>( multisampler_play_positions );
  if ( navigation.page() == Page::Chop && sampler &&
       chop_mode != ChopMode::Lazy && !lazy_chop_edit ) {
    if ( _preview_sampler != sampler ||
         _preview_selected != selected_soundmaker ||
         _preview_start != sound.start() || _preview_end != sound.end() ||
         _preview_count != chop_count || _preview_mode != chop_mode ) {
      _chop_preview =
        sampler->chop_regions( static_cast<size_t>( chop_count ), chop_mode );
      _preview_sampler = sampler;
      _preview_selected = selected_soundmaker;
      _preview_start = sound.start();
      _preview_end = sound.end();
      _preview_count = chop_count;
      _preview_mode = chop_mode;
    }
  } else {
    _preview_sampler = nullptr;
    _chop_preview.clear();
  }
  auto decay = []( float old_value, float new_value ) {
    return std::max( new_value, old_value * 0.90f );
  };
  if ( soundmaker_count && navigation.page() != Page::FileExplorer )
    SDL_RenderDebugText( renderer, 216, 4,
                         ( std::to_string( selected_soundmaker + 1 ) + "/" +
                           std::to_string( soundmaker_count ) )
                           .c_str() );
  _meter.track_left = decay( _meter.track_left, mixer_levels.track_left );
  _meter.track_right = decay( _meter.track_right, mixer_levels.track_right );
  _meter.master_left = decay( _meter.master_left, mixer_levels.master_left );
  _meter.master_right = decay( _meter.master_right, mixer_levels.master_right );
  const auto effect_meters =
    navigation.page() == Page::Compressor ||
        navigation.page() == Page::Sidechain
      ? compressor_meters
    : navigation.page() == Page::Clipper   ? clipper_meters
    : navigation.page() == Page::Maximizer ? maximizer_meters
                                           : limiter_meters;
  _effect_meter.input = decay( _effect_meter.input, effect_meters.input );
  _effect_meter.reduction_db =
    decay( _effect_meter.reduction_db, effect_meters.reduction_db );
  _effect_meter.output = decay( _effect_meter.output, effect_meters.output );
  WaveformView display_view = view;
  if ( state.cherry_pick )
    display_view.follow( state.cherry_position );
  if ( sound.frames() && ( navigation.page() == Page::Soundmaker ||
                           navigation.page() == Page::Chop ||
                           navigation.page() == Page::ChopSelection ||
                           navigation.page() == Page::TimeStretch ) ) {
    if ( state.cherry_pick ) {
      display_view = view;
      if ( state.cherry_menu && !state.cherry_regions.empty() ) {
        const auto & region = state.cherry_regions[state.cherry_selected];
        if ( state.cherry_menu_item == 1 )
          display_view.anchor( region.first, 25 );
        else if ( state.cherry_menu_item == 2 )
          display_view.anchor( region.second, 75 );
        else
          display_view.anchor(
            region.first + ( region.second - region.first ) / 2, 50 );
      }
    } else if ( editing && item < 2 ) {
      view.anchor_visible( item == 0 ? sound.start() : sound.end(),
                           item == 0 ? 25 : 75 );
    } else if ( navigation.page() != Page::Chop &&
                state.sequence.sample_playing ) {
      if ( sound.end() - sound.start() <= view.length() )
        view.center( sound.start(), sound.end() );
      else
        view.anchor( state.sequence.sample_position, 25 );
    } else if ( navigation.page() != Page::Chop && item < 2 )
      view.follow( item == 0 ? sound.start() : sound.end() );
    if ( !state.cherry_pick )
      display_view = view;
    if ( navigation.page() == Page::TimeStretch )
      display_view.fit( sound.start(), sound.end() );
    if ( lazy_chop_edit )
      display_view.anchor( chop_cursor, 25 );
    if ( item >= 2 && !state.cherry_pick && !state.sequence.sample_playing &&
         navigation.page() != Page::Chop )
      display_view.fit( sound.start(), sound.end() );
    if ( !state.cherry_pick && state.editing && state.item >= 0 &&
         state.item < 2 )
      display_view.anchor_boundary(
        state.item == 0 ? sound.start() : sound.end(), state.item == 0 );
    const auto & samples = sound.samples();
    _peak_index.prepare( samples );
    const std::int64_t display_begin = display_view.origin();
    if ( sound.samples().data() != _peak_samples ||
         display_begin != _peak_begin ||
         display_view.length() != _peak_length ) {
      _peaks.assign( 312, 0 );
      auto source_frame = [&]( std::int64_t frame ) {
        return static_cast<size_t>( std::clamp<std::int64_t>(
          frame, 0, static_cast<std::int64_t>( sound.frames() ) ) );
      };
      for ( size_t x = 0; x < _peaks.size(); ++x ) {
        const std::int64_t begin =
          display_begin + static_cast<std::int64_t>( x * display_view.length() /
                                                     _peaks.size() );
        const std::int64_t end =
          display_begin +
          static_cast<std::int64_t>(
            std::max( ( x * display_view.length() / _peaks.size() ) + 1,
                      ( x + 1 ) * display_view.length() / _peaks.size() ) );
        const size_t a = source_frame( begin );
        const size_t b = source_frame( end );
        if ( b > a )
          _peaks[x] = _peak_index.range_max( a, b );
      }
      _peak_begin = display_begin;
      _peak_length = display_view.length();
      _peak_samples = samples.data();
    }
  }
  draw_color( renderer, ThemeColor::Background );
  SDL_RenderClear( renderer );
  draw_color( renderer, ThemeColor::Text );
  int output_width = 0, output_height = 0;
  SDL_GetRendererOutputSize( renderer, &output_width, &output_height );
  if ( output_width > 0 && output_height > 0 )
    SDL_SetRenderScale( renderer, output_width / 320.0f,
                        output_height / 240.0f );
  auto line = [&]( float y, const std::string & text ) {
    SDL_RenderDebugText( renderer, 4, y, text.substr( 0, 39 ).c_str() );
  };
  const int battery = battery_percent();
  if ( navigation.page() == Page::Startup ) {
    line( 56, "Samplerboy" );
    line( 88, std::string( startup_item == 0 ? "> " : "  " ) + "New project" );
    line( 108, std::string( startup_item == 1 ? "> " : "  " ) +
                 "Open existing project" );
    if ( state.startup_autosave_available )
      line( 128, std::string( startup_item == 2 ? "> " : "  " ) +
                   "Recover autosave" );
    line(
      state.startup_autosave_available ? 148 : 128,
      std::string( startup_item == ( state.startup_autosave_available ? 3 : 2 )
                     ? "> "
                     : "  " ) +
        "Quit" );
    if ( show_controls )
      line( 164, "Up/Down: Choose  A: Select" );
  } else if ( navigation.page() == Page::PhoneSample ) {
    line( 8, "USB Phone Sample" );
    line( 38, state.phone_connected ? "UAC2 input ready"
                                    : "UAC2 input unavailable" );
    line( 60, state.phone_recording ? "Recording" : "Ready" );
    line( 82, "Take: " + std::to_string( state.phone_frames / 48000 ) +
                " s / 120 s" );
    line( 108, "Input level" );
    const int bars =
      std::clamp( static_cast<int>( state.phone_peak * 32 ), 0, 32 );
    line( 130, std::string( bars, '|' ) + std::string( 32 - bars, '.' ) );
    if ( !state.phone_error.empty() ) {
      line( 160, state.phone_error );
      if ( state.phone_error.size() > 39 )
        line( 174, state.phone_error.substr( 39 ) );
    }
    if ( show_controls ) {
      line( 200, "A: Connect / Record / Stop" );
      line( 220, "X: Listen   Y: Create sampler   B: Back" );
    }
  } else if ( navigation.page() == Page::FileExplorer ) {
    line( 4, "File Explorer   (" + std::to_string( explorer.tab_index() ) +
               "/" + std::to_string( explorer.tab_count() ) + ")" );
    auto path = explorer.path().u8string();
    if ( path.size() > 39 )
      path = "..." + path.substr( path.size() - 36 );
    line( 16, path );
    const auto & entries = explorer.entries();
    const size_t visible = file_preview_selected ? 10 : show_controls ? 14 : 16;
    const size_t selected = explorer.selected();
    if ( selected < _file_first )
      _file_first = selected;
    else if ( selected >= _file_first + visible )
      _file_first = selected - visible + 1;
    for ( size_t i = _file_first;
          i < entries.size() && i < _file_first + visible; ++i ) {
      std::error_code error;
      auto extension = entries[i].path().extension().string();
      std::transform( extension.begin(), extension.end(), extension.begin(),
                      []( unsigned char c ) {
                        return static_cast<char>( std::tolower( c ) );
                      } );
      const bool project_file = extension == ".samplerboy";
      draw_color( renderer,
                  project_file ? ThemeColor::Highlight : ThemeColor::Text );
      line( 30.0f + static_cast<float>( i - _file_first ) * 12,
            std::string( i == explorer.selected() ? "> " : "  " ) +
              ( entries[i].is_directory( error ) ? "[D] "
                : project_file                   ? "[P] "
                                                 : "    " ) +
              entries[i].path().filename().u8string() );
      draw_color( renderer, ThemeColor::Text );
    }
    if ( entries.empty() )
      line( 30, "(empty)" );
    if ( file_preview_selected && preview_sound.frames() ) {
      if ( preview_playing )
        preview_view.anchor( preview_position, 25 );
      if ( preview_path != _file_waveform_path ||
           preview_view.begin() != _file_waveform_begin ||
           preview_view.length() != _file_waveform_length ) {
        const bool new_file = preview_path != _file_waveform_path;
        _file_waveform_path = preview_path;
        _file_waveform_begin = preview_view.begin();
        _file_waveform_length = preview_view.length();
        if ( new_file )
          _file_peak_index.reset();
        _file_peaks.assign( 312, 0 );
        const auto & samples = preview_sound.samples();
        _file_peak_index.prepare( samples );
        for ( size_t x = 0; x < _file_peaks.size(); ++x ) {
          const size_t begin = preview_view.begin() +
                               x * preview_view.length() / _file_peaks.size();
          const size_t end = std::min(
            preview_sound.frames(),
            preview_view.begin() +
              std::max( ( x * preview_view.length() / _file_peaks.size() ) + 1,
                        ( x + 1 ) * preview_view.length() /
                          _file_peaks.size() ) );
          _file_peaks[x] = _file_peak_index.range_max( begin, end );
        }
      }
      line( 148,
            std::filesystem::u8path( preview_path ).filename().u8string() );
      draw_color( renderer, ThemeColor::AccentMuted );
      for ( size_t x = 0; x < _file_peaks.size(); ++x ) {
        const float height = std::clamp( _file_peaks[x], 0.0f, 1.0f ) * 30;
        SDL_RenderLine( renderer, static_cast<float>( x + 4 ), 180 - height,
                        static_cast<float>( x + 4 ), 180 + height );
      }
      const float playhead = static_cast<float>(
        4 + 312 *
              ( std::clamp( preview_position, preview_view.begin(),
                            preview_view.begin() + preview_view.length() ) -
                preview_view.begin() ) /
              preview_view.length() );
      draw_color( renderer, ThemeColor::Highlight );
      SDL_RenderLine( renderer, playhead, 160, playhead, 200 );
      draw_color( renderer, ThemeColor::Text );
      line( 204, std::string( preview_playing ? "Playing" : "Paused" ) +
                   ( show_controls ? "  U/I: Zoom" : "" ) );
    }
    if ( popup ) {
      menu_box( renderer, 72, 92 );
      line( 80, load_replace_available ? "Replace sample with:"
                                       : "Load sample to:" );
      const char * options_with_current[] = { "Current multisampler",
                                              "New multisampler",
                                              "New chromatic", "New sampler" };
      const char * options_without_current[] = {
        "New multisampler", "New chromatic", "New sampler" };
      const int count = load_replace_available  ? 1
                        : load_append_available ? 4
                                                : 3;
      for ( int option = 0; option < count; ++option )
        line( 96.0f + option * 16,
              std::string( load_option == option ? "> " : "  " ) +
                ( load_replace_available  ? "Replace"
                  : load_append_available ? options_with_current[option]
                                          : options_without_current[option] ) );
      if ( show_controls )
        line( 152, load_replace_available
                     ? "A: Replace  B: Cancel"
                     : "Up/Down: Choose  A: Load  B: Cancel" );
    }
    line( file_preview_selected ? 216
          : show_controls       ? 202
                                : 220,
          message.empty() ? explorer.message() : message );
    if ( show_controls )
      line( 228, file_preview_selected
                   ? "X Play/Pause  L/R Seek  A Open  B Back"
                   : "R2+L/R: Tabs  A: Open  B: Back" );
  } else if ( navigation.page() == Page::ChopSelection && sampler ) {
    prepare_sampler_waveforms( *sampler, state, true );
    draw_chop_grid_screen( renderer, *sampler, state, _chop_grid_waveforms,
                           ChopGridMode::Selection );
  } else if ( navigation.page() == Page::ChopGrid && sampler ) {
    prepare_sampler_waveforms( *sampler, state, true );
    draw_chop_grid_screen( renderer, *sampler, state, _chop_grid_waveforms );
  } else if ( navigation.page() == Page::ComboChopPicker && sampler ) {
    prepare_sampler_waveforms( *sampler, state, true );
    draw_chop_grid_screen( renderer, *sampler, state, _chop_grid_waveforms,
                           ChopGridMode::ComboPicker );
  } else if ( ( navigation.page() == Page::ComboPads ||
                navigation.page() == Page::ComboMap ) &&
              sampler ) {
    prepare_sampler_waveforms( *sampler, state );
    draw_combo_pads_screen( renderer, *sampler, state,
                            navigation.page() == Page::ComboMap,
                            _combo_pad_waveforms );
  } else if ( navigation.page() == Page::MultiSamplerGrid ) {
    if ( multisampler_soundmaker ) {
      prepare_multisampler_waveforms( *multisampler_soundmaker );
      draw_multisampler_grid_screen( renderer, state, *multisampler_soundmaker,
                                     _multisampler_waveforms );
    }
  } else if ( navigation.page() == Page::Soundmaker &&
              state.multisampler_main ) {
    line( 4, "Multisampler  " + state.soundmaker_name );
    line(
      24,
      std::string( state.multisampler_item == 0
                     ? ( state.multisampler_pitch_editing ? "* " : "> " )
                     : "  " ) +
        "All pitch: " +
        ( state.multisampler_pitch_mixed && !state.multisampler_pitch_editing
            ? "Mixed"
            : ( state.multisampler_pitch > 0 ? "+" : "" ) +
                std::to_string( state.multisampler_pitch ) + " st" ) );
    size_t first = state.multisampler_item > 9
                     ? static_cast<size_t>( state.multisampler_item - 9 )
                     : 0;
    for ( size_t i = first;
          i < state.multisampler_names.size() && i < first + 10; ++i ) {
      const int row = static_cast<int>( i + 1 );
      const std::string pitch = std::to_string( state.multisampler_pitches[i] );
      line( 44 + ( i - first ) * 12,
            std::string( row == state.multisampler_item ? "> " : "  " ) +
              ( state.multisampler_playing[i] && state.play_indicator_visible
                  ? "PLAY "
                  : "     " ) +
              state.multisampler_names[i].substr( 0, 18 ) + "  " +
              ( state.multisampler_pitches[i] > 0 ? "+" : "" ) + pitch );
    }
    if ( state.show_controls ) {
      if ( state.multisampler_pitch_editing )
        line( 190, "L/R: Pitch  U/D: +/-10  A/B: Done" );
      else {
        line( 190, "R2+L/R: Pages  U/D: Select" );
        line( 206, "A: Edit/Pad  X: Play  Y: Grid" );
        line( 222, "Y+U/D: Move" );
      }
    }
  } else if ( navigation.page() == Page::Soundmaker ||
              navigation.page() == Page::Chop ||
              navigation.page() == Page::ChopSelection ||
              navigation.page() == Page::TimeStretch ) {
    draw_soundmaker_screens( renderer, navigation, sound, display_view, sampler,
                             state, _peaks, _chop_preview );
  } else if ( navigation.page() == Page::Sequencer ) {
    const float grid_bottom = state.show_controls ? 178.0f : 220.0f;
    const float row_height = static_cast<float>( state.sequence_row_height );
    const size_t visible_rows = std::min(
      static_cast<size_t>( ( grid_bottom - 30.0f ) / row_height ),
      static_cast<size_t>( ( grid_bottom - 44.0f ) / row_height ) + 1 );
    draw_sequencer_screen( renderer, state, sampler,
                           first_sequence_row( sound, state.sequence_row,
                                               state.sequence.rows,
                                               visible_rows ) );
  } else if ( navigation.page() == Page::Bounce ) {
    const char * targets[] = { "Sampler", "Multisampler", "Chromatic" };
    line( 72, bounce_sequence ? "Bounce active sequence to a new soundmaker"
                              : "Bounce current sample to a new soundmaker" );
    settings_menu(
      renderer,
      { std::string( "Destination: " ) + targets[state.bounce_target],
        std::string( "Effects: " ) + ( state.bounce_effects ? "On" : "Off" ),
        "Bounce now" },
      state.bounce_item,
      static_cast<int>( first_menu_row( "bounce", state.bounce_item, 3, 4 ) ),
      state.menu_editing, state.show_controls );
    if ( state.show_controls )
      line( 190, state.menu_editing ? "A/B: Done  Left/Right: Change"
                                    : "A: Edit/Choose  B: Back" );
  } else if ( navigation.page() == Page::EffectsMixer ||
              navigation.page() == Page::TrackEffects ||
              navigation.page() == Page::EffectSelector ||
              effect_descriptor_for_page( navigation.page() ) ) {
    draw_mixer_screens( renderer, navigation, state, _meter, _effect_meter );
  } else
    line( 110, navigation.title() );
  if ( menu != Menu::None ) {
    const bool name_keyboard_menu =
      menu == Menu::SaveProject || menu == Menu::RenameSoundmaker;
    const bool soundmaker_menu = menu == Menu::Page &&
                                 navigation.page() == Page::Soundmaker &&
                                 has_soundmaker;
    const bool sequencer_menu =
      menu == Menu::Page && navigation.page() == Page::Sequencer;
    const bool combo_menu =
      menu == Menu::Page && ( navigation.page() == Page::ComboPads ||
                              navigation.page() == Page::ComboMap );
    menu_box( renderer, 50,
              menu == Menu::Global          ? 132
              : menu == Menu::GlobalPages   ? 184
              : menu == Menu::GlobalProject ? 150
              : name_keyboard_menu          ? 190
              : soundmaker_menu             ? 190
              : sequencer_menu              ? 190
              : combo_menu                  ? 140
                                            : 150 );
    if ( menu == Menu::ConfirmDelete ) {
      line( 70, "Confirm deletion" );
      line( 100, delete_prompt );
      if ( show_controls )
        line( 150, "A: Delete   B: Cancel" );
    } else if ( menu == Menu::Global ) {
      const int volume_percent = static_cast<int>(
        std::lround( std::pow( 10.0, master_db / 20.0 ) * 100 ) );
      line( 70, "Global menu  " + system_usage() );
      line( 84, "Battery " +
                  ( battery >= 0 ? std::to_string( battery ) + "%" : "--%" ) +
                  "  Volume " + std::to_string( volume_percent ) + "%" );
      const char * items[] = { "Pages >", "Project >", "Settings >" };
      for ( int i = 0; i < 3; ++i )
        line( 100.0f + i * 16,
              std::string( menu_item == i ? "> " : "  " ) + items[i] );
    } else if ( menu == Menu::GlobalPages ) {
      line( 70, "Pages" );
      std::vector<std::string> pages;
      pages.reserve( global_pages.size() );
      for ( const auto page : global_pages )
        pages.emplace_back( page_title( page ) );
      settings_menu( renderer, pages, menu_item,
                     static_cast<int>( first_menu_row(
                       "global-pages", menu_item, pages.size(), 8 ) ),
                     false, show_controls, false, nullptr, 8, 224 );
    } else if ( menu == Menu::GlobalProject ) {
      line( 70, "Project" );
      settings_menu( renderer,
                     { "Save project", "New project", "Quit Samplerboy" },
                     menu_item, 0, false, show_controls );
    } else if ( menu == Menu::Settings ) {
      line( 70, "Settings" );
      settings_menu(
        renderer,
        { std::string( "Show controls: " ) + ( show_controls ? "On" : "Off" ),
          std::string( "Autosave: " ) + ( state.autosave ? "On" : "Off" ),
          std::string( "Theme: " ) + theme_name( active_theme_id() ) },
        menu_item, 0, menu_editing, show_controls );
    } else if ( menu == Menu::SequencerMetronome ) {
      line( 70, "Metronome" );
      const std::string mode = sequence.metronome == MetronomeMode::Off ? "Off"
                               : sequence.metronome == MetronomeMode::Rec
                                 ? "Rec"
                                 : "Play & Rec";
      settings_menu(
        renderer,
        { "Mode: " + mode,
          "Volume: " + std::to_string( sequence.metronome_volume ) + "%" },
        menu_item, 0, menu_editing, show_controls, true,
        menu_item == 0 && menu_editing ? "A/B: Done  Left/Right: Change"
                                       : nullptr );
    } else if ( name_keyboard_menu ) {
      line( 56,
            menu == Menu::SaveProject ? "Save project" : "Rename soundmaker" );
      line( 76, "Name: " + save_name );
      for ( size_t row = 0; row < 5; ++row ) {
        std::string keys( row == 2 ? "  " : row == 3 ? "    " : "" );
        for ( size_t column = 0; column < NameKeyboard::column_count( row );
              ++column ) {
          const std::string key =
            NameKeyboard::label( row, column, keyboard_uppercase );
          if ( row == keyboard_row && column == keyboard_column )
            keys += "[" + key + "]";
          else
            keys += key + " ";
          if ( column + 1 < NameKeyboard::column_count( row ) )
            keys += " ";
        }
        line( 96 + row * 16, keys );
      }
      if ( show_controls )
        line( 180, "A: Type   B: Erase   X: Apply   Y: Cancel" );
      line( 198, save_error );
    } else if ( menu == Menu::QuitProject ) {
      line( 70, "Quit Samplerboy?" );
      const char * choices[] = { "Save and quit", "Quit without saving",
                                 "Cancel" };
      for ( int i = 0; i < 3; ++i )
        line( 96.0f + i * 16.0f,
              std::string( menu_item == i ? "> " : "  " ) + choices[i] );
      if ( show_controls )
        line( 150, "A: Select   B: Back" );
    } else {
      line( 70, navigation.page() == Page::Soundmaker &&
                    state.soundmaker_menu_section != 0
                  ? state.soundmaker_menu_section == 1   ? "Routing & voices"
                    : state.soundmaker_menu_section == 2 ? "Sample tools"
                    : state.soundmaker_menu_section == 3 ? "Chop tools"
                                                         : "Soundmaker"
                  : std::string( navigation.title() ) + " menu" );
      if ( navigation.page() == Page::ChopSelection ) {
        settings_menu( renderer, { "Select all", "Clear selection", "Done" },
                       menu_item, 0, menu_editing, show_controls );
      } else if ( navigation.page() == Page::ChopGrid ||
                  navigation.page() == Page::MultiSamplerGrid ) {
        std::vector<std::string> options{ std::string( "Audition: " ) +
                                          ( state.soundmaker_gated ? "Gated"
                                            : state.soundmaker_one_shot
                                              ? "One shot"
                                              : "Play/Pause" ) };
        if ( navigation.page() == Page::ChopGrid ) {
          options.push_back( "Randomize display order" );
          if ( sampler && sampler->chop_display_order_randomized() )
            options.push_back( "Restore chop order" );
          options.push_back( "Combo pads" );
        }
        settings_menu( renderer, options, menu_item, 0, menu_editing,
                       show_controls );
      } else if ( navigation.page() == Page::ComboPads ) {
        const char * modes[] = { "Play/Pause", "One shot", "Gated" };
        settings_menu( renderer,
                       { std::string( "Audition: " ) + modes[combo_audition],
                         "Edit pad map" },
                       menu_item, 0, menu_editing, show_controls );
      } else if ( navigation.page() == Page::ComboMap ) {
        settings_menu( renderer, { "Back to Combo Pads" }, menu_item, 0,
                       menu_editing, show_controls );
      } else if ( navigation.page() == Page::PhoneSample ) {
        settings_menu( renderer, { "Reconnect input" }, menu_item, 0, false,
                       show_controls );
      } else if ( navigation.page() == Page::FileExplorer ) {
        const char * names[] = { "Alphabetical", "Created", "Updated",
                                 "Random" };
        std::error_code error;
        const bool selected_file =
          !explorer.entries().empty() &&
          explorer.entries()[explorer.selected()].is_regular_file( error ) &&
          !error;
        std::vector<std::string> options{
          std::string( "Sort: " ) + names[static_cast<int>( explorer.sort() )],
          std::string( "Direction: " ) +
            ( explorer.descending() ? "Descending" : "Ascending" ),
          explorer.is_favorite() ? "Remove current dir from favorites"
                                 : "Add current dir to favorites" };
        options.push_back( std::string( "Audition: " ) +
                           ( state.preview_gated      ? "Gated"
                             : state.preview_one_shot ? "One shot"
                                                      : "Play/Pause" ) );
        if ( selected_file )
          options.push_back( "Delete selected file" );
        if ( explorer.can_move_favorite( -1 ) )
          options.push_back( "Move favorite earlier" );
        if ( explorer.can_move_favorite( 1 ) )
          options.push_back( "Move favorite later" );
        settings_menu( renderer, options, menu_item,
                       static_cast<int>( first_menu_row(
                         "file-explorer-menu", menu_item, options.size(), 4 ) ),
                       menu_editing, show_controls );
      } else if ( navigation.page() == Page::Sequencer ) {
        const int section = state.sequencer_menu_section;
        const bool has_step_edit = sampler && sampler->chop_count();
        const int action = has_step_edit ? menu_item == 0   ? 10
                                           : menu_item == 1 ? 11
                                                            : menu_item - 2
                                         : menu_item;
        std::vector<std::string> options;
        std::string title = "Sequencer menu";
        if ( section == 0 ) {
          options = {
            "Tempo: " + std::to_string( sequence.tempo ) + " BPM",
            "Tap tempo",
            std::string( "Snap: " ) + snap_options[sequence_snap].label,
            "Length: " + std::to_string( sequence.bars ) +
              ( sequence.bars == 1 ? " bar" : " bars" ),
            std::string( "Metronome: " ) +
              ( sequence.metronome == MetronomeMode::Off   ? "Off"
                : sequence.metronome == MetronomeMode::Rec ? "Rec"
                                                           : "Play & Rec" ) +
              " >",
            "Sequences >",
            "Length actions >",
            "Export >",
            std::string( "X audition: " ) + ( sequence.gated_audition ? "Gated"
                                              : sequence.one_shot_audition
                                                ? "One shot"
                                                : "Play/Stop" ),
            std::string( "Follow playhead: " ) +
              ( sequence.follow_playhead ? "On" : "Off" ) };
          if ( has_step_edit )
            options.insert( options.begin(), "Edit step at cursor" );
          if ( has_step_edit )
            options.insert( options.begin() + 1, "Combo pads" );
        } else if ( section == 1 ) {
          title = "Sequences";
          options = { "New sequence",
                      sequence.count > 1
                        ? "Delete sequence " +
                            std::to_string( sequence.index + 1 )
                        : "Delete sequence (keep one)",
                      "Duplicate sequence",
                      menu_editing && menu_item == 3
                        ? "Append to sequence " +
                            std::to_string( sequence.append_target + 1 )
                        : "Append to sequence..." };
        } else if ( section == 2 ) {
          title = "Length actions";
          options = { "Double length (duplicate events)", "Half length" };
        } else {
          title = "Export";
          options = { "Export sequence to WAV", "Bounce to new soundmaker" };
        }
        line( 70, title );
        const std::string context =
          "sequencer-menu-" + std::to_string( section );
        settings_menu( renderer, options, menu_item,
                       static_cast<int>( first_menu_row( context, menu_item,
                                                         options.size(), 8 ) ),
                       menu_editing, show_controls, section == 0,
                       section == 0 && action == 1 ? "A: Tap  Up/Down: Select"
                       : section == 0 && action == 4
                         ? "A: Open  Up/Down: Select"
                       : section == 0 && action == 10 && has_step_edit
                         ? "A: Edit step  Up/Down: Select"
                       : section == 1 && menu_item == 3 && menu_editing
                         ? "A: Apply  Left/Right: Choose"
                         : nullptr,
                       8, 224 );
      } else if ( navigation.page() == Page::EffectsMixer ) {
        line( 96, std::string( menu_item == 0 ? "> " : "  " ) +
                    ( track_gains.size() < 64
                        ? "Add track (" + std::to_string( track_gains.size() ) +
                            "/64)"
                        : "Maximum tracks (64/64)" ) );
        line( 112, std::string( menu_item == 1 ? "> " : "  " ) +
                     ( track_gains.size() <= 1 ? "Delete track (keep one)"
                       : mixer_item < static_cast<int>( track_gains.size() )
                         ? "Delete track " + std::to_string( mixer_item + 1 )
                         : "Delete track (select one)" ) );
      } else if ( navigation.page() == Page::Soundmaker && has_soundmaker ) {
        if ( state.soundmaker_menu_section == 0 ) {
          std::vector<std::pair<int, std::string>> categories{
            { 1, "Routing & voices >" }, { 2, "Sample tools >" } };
          if ( sampler )
            categories.emplace_back( 3, "Chop tools >" );
          categories.emplace_back( 4, "Soundmaker >" );
          for ( size_t row = 0; row < categories.size(); ++row )
            line( 96.0f + row * 16,
                  std::string( menu_item == static_cast<int>( row ) ? "> "
                                                                    : "  " ) +
                    categories[row].second );
        } else if ( state.multisampler ) {
          std::vector<std::pair<int, std::string>> items{
            { 0, "Track: " + std::to_string( routed_track + 1 ) },
            { 1, std::string( state.multisampler_main ? "Across samples: "
                              : !state.chromatic      ? "Within sample: "
                                                      : "Voices: " ) +
                   ( !state.chromatic && !state.multisampler_main
                       ? state.sample_polyphonic ? "Poly" : "Mono"
                     : state.multisampler_main
                       ? state.multisampler_polyphonic ? "Poly" : "Mono"
                     : sound.polyphonic() ? "Poly"
                                          : "Mono" ) } };
          if ( !state.chromatic ) {
            items.emplace_back( 2, "Add sample" );
            items.emplace_back( 3, "Duplicate sample" );
            items.emplace_back( 4, "Delete sample" );
          }
          const int replace_item = state.chromatic ? 2 : 5;
          const int stretch_item = state.chromatic ? 3 : 6;
          const int normalize_item = state.chromatic ? 4 : 7;
          const int bounce_item = state.chromatic ? 5 : 8;
          const int rename_item = bounce_item + 1;
          const int audition_item = rename_item + 1;
          const int delete_item = audition_item + 1;
          items.emplace_back( replace_item, "Replace sample" );
          items.emplace_back( stretch_item, "Time Stretch" );
          items.emplace_back( normalize_item, state.multisampler_main
                                                ? "Normalize all samples"
                                                : "Normalize sample" );
          items.emplace_back( bounce_item, "Bounce to new soundmaker" );
          items.emplace_back( rename_item, "Rename: " + soundmaker_name );
          items.emplace_back( audition_item,
                              std::string( "Audition: " ) +
                                ( state.soundmaker_gated      ? "Gated"
                                  : state.soundmaker_one_shot ? "One shot"
                                                              : "Play/Stop" ) );
          items.emplace_back( delete_item, "Delete soundmaker" );
          const auto visible_item = [&]( int id ) {
            if ( state.soundmaker_menu_section == 1 )
              return id == 0 || id == 1 || id == audition_item;
            if ( state.soundmaker_menu_section == 2 )
              return id >= ( state.chromatic ? 2 : 2 ) && id <= normalize_item;
            return id == bounce_item || id == rename_item || id == delete_item;
          };
          items.erase( std::remove_if( items.begin(), items.end(),
                                       [&]( const auto & entry ) {
                                         return !visible_item( entry.first );
                                       } ),
                       items.end() );
          size_t selected_row = 0;
          while ( selected_row < items.size() &&
                  items[selected_row].first != menu_item )
            ++selected_row;
          constexpr size_t visible_rows = 8;
          const size_t first_row = first_menu_row(
            "soundmaker-menu", selected_row, items.size(), visible_rows );
          for ( size_t row = first_row;
                row < std::min( first_row + visible_rows, items.size() );
                ++row ) {
            const int id = items[row].first;
            const bool editable = id == 0 || id == 1 || id == audition_item;
            line( 80.0f + ( row - first_row ) * 16,
                  std::string( menu_item == id
                                 ? ( editable && menu_editing ? "* " : "> " )
                                 : "  " ) +
                    items[row].second );
          }
        } else {
          const bool main_sampler = sampler && sampler->chop_index() == 0;
          const int menu_shift = main_sampler && sampler->chop_count() ? 1 : 0;
          const int track_item = menu_shift;
          const int group_item = 1 + menu_shift;
          const int chop_item = 2 + menu_shift;
          const int link_item = ( main_sampler ? 3 : 2 ) + menu_shift;
          const int poly_item = sampler ? link_item + 1 : 1;
          const int sample_rate_item = sampler ? poly_item + 1 : -1;
          const int stretch_page_item = poly_item + 1 + ( sampler ? 1 : 0 );
          const int normalize_item = stretch_page_item + 1;
          const int select_chops_item = menu_shift ? 0 : -1;
          const int cherry_item =
            !sampler || main_sampler ? normalize_item + 1 : -1;
          const int chop_items_start =
            normalize_item + 1 + ( cherry_item >= 0 );
          const int split_chop_item =
            sampler && !main_sampler ? chop_items_start : -1;
          const int extract_chop_item =
            sampler && !main_sampler ? chop_items_start + 1 : -1;
          const int duplicate_chop_item =
            sampler && !main_sampler ? chop_items_start + 2 : -1;
          const int delete_chop_item =
            sampler && !main_sampler ? chop_items_start + 3 : -1;
          const int delete_all_chops_item =
            sampler && sampler->chop_count()
              ? chop_items_start + ( split_chop_item >= 0 ) +
                  ( extract_chop_item >= 0 ) + ( duplicate_chop_item >= 0 ) +
                  ( delete_chop_item >= 0 )
              : -1;
          const int delete_selected_chops_item =
            main_sampler && delete_all_chops_item >= 0 &&
                state.selected_chop_count
              ? delete_all_chops_item + 1
              : -1;
          const int bounce_item =
            chop_items_start + ( split_chop_item >= 0 ) +
            ( extract_chop_item >= 0 ) + ( duplicate_chop_item >= 0 ) +
            ( delete_chop_item >= 0 ) + ( delete_all_chops_item >= 0 ) +
            ( delete_selected_chops_item >= 0 );
          const int rename_item = bounce_item + 1;
          const int audition_item = rename_item + 1;
          const int delete_item = audition_item + 1;
          std::vector<std::pair<int, std::string>> items;
          if ( select_chops_item >= 0 )
            items.emplace_back(
              select_chops_item,
              state.selected_chop_count == sampler->chop_count()
                ? "Select chops (All)"
                : "Select chops (" +
                    std::to_string( state.selected_chop_count ) + ")" );
          items.emplace_back( track_item,
                              "Track: " + std::to_string( routed_track + 1 ) );
          if ( sampler ) {
            items.emplace_back(
              group_item,
              "Group: " +
                ( sampler_group ? std::to_string( sampler_group ) : "None" ) );
            if ( main_sampler )
              items.emplace_back( chop_item,
                                  group_edit ? "Chop: Single only" : "Chop" );
            items.emplace_back(
              link_item,
              group_edit
                ? "Link chops: Single only"
                : "Link chops: " +
                    std::string( sampler->chop_link() ? "On" : "Off" ) );
          }
          const bool local_polyphony =
            sampler && sampler->chop_index() &&
            sampler->chop_index() <= sampler->chop_parameters().size() &&
            !state.selected_chop_settings &&
            sampler->chop_parameters()[sampler->chop_index() - 1].has_override(
              SoundState::ChopParameters::PolyphonicOverride );
          items.emplace_back(
            poly_item,
            std::string( local_polyphony ? "Voices*: " : "Voices: " ) +
              ( state.selected_chop_settings
                  ? state.selected_chop_poly_mixed   ? "Mixed"
                    : state.selected_chop_polyphonic ? "Poly"
                                                     : "Mono"
                : sound.polyphonic() ? "Poly"
                                     : "Mono" ) );
          if ( sampler ) {
            const int rate = sampler->sample_rate_reduction();
            items.emplace_back(
              sample_rate_item,
              "Sample rate: " + ( rate ? std::to_string( rate / 1000 ) + " kHz"
                                       : "Original" ) );
          }
          items.emplace_back(
            stretch_page_item,
            state.selected_chop_count && main_sampler
              ? "Time Stretch (" + std::to_string( state.selected_chop_count ) +
                  " chops)"
              : "Time Stretch" );
          items.emplace_back( normalize_item, "Normalize" );
          items.emplace_back( cherry_item, "Cherry Pick" );
          if ( split_chop_item >= 0 )
            items.emplace_back( split_chop_item, "Split chop" );
          if ( extract_chop_item >= 0 )
            items.emplace_back( extract_chop_item, "Extract chop" );
          if ( duplicate_chop_item >= 0 )
            items.emplace_back( duplicate_chop_item, "Duplicate chop" );
          if ( delete_chop_item >= 0 )
            items.emplace_back( delete_chop_item, "Delete chop" );
          if ( delete_all_chops_item >= 0 )
            items.emplace_back( delete_all_chops_item, "Delete all chops" );
          if ( delete_selected_chops_item >= 0 )
            items.emplace_back( delete_selected_chops_item,
                                "Delete selected chops (" +
                                  std::to_string( state.selected_chop_count ) +
                                  ")" );
          items.emplace_back( bounce_item, "Bounce to new soundmaker" );
          items.emplace_back( rename_item, "Rename: " + soundmaker_name );
          items.emplace_back( audition_item,
                              std::string( "Audition: " ) +
                                ( state.soundmaker_gated      ? "Gated"
                                  : state.soundmaker_one_shot ? "One shot"
                                                              : "Play/Stop" ) );
          items.emplace_back( delete_item, "Delete soundmaker" );
          const auto visible_item = [&]( int id ) {
            if ( state.soundmaker_menu_section == 1 )
              return id == track_item || id == group_item || id == link_item ||
                     id == poly_item || id == sample_rate_item ||
                     id == audition_item;
            if ( state.soundmaker_menu_section == 2 )
              return id == stretch_page_item || id == normalize_item;
            if ( state.soundmaker_menu_section == 3 )
              return id == select_chops_item || id == chop_item ||
                     id == cherry_item || id == split_chop_item ||
                     id == extract_chop_item || id == duplicate_chop_item ||
                     id == delete_chop_item || id == delete_all_chops_item ||
                     id == delete_selected_chops_item;
            return id == bounce_item || id == rename_item || id == delete_item;
          };
          items.erase( std::remove_if( items.begin(), items.end(),
                                       [&]( const auto & entry ) {
                                         return !visible_item( entry.first );
                                       } ),
                       items.end() );
          const size_t visible_rows = 7;
          size_t selected_row = 0;
          while ( selected_row < items.size() &&
                  items[selected_row].first != menu_item )
            ++selected_row;
          const size_t first_row = first_menu_row(
            "soundmaker-menu", selected_row, items.size(), visible_rows );
          for ( size_t row = first_row;
                row < std::min( first_row + visible_rows, items.size() );
                ++row ) {
            const int id = items[row].first;
            const bool disabled =
              sampler && group_edit && ( id == chop_item || id == link_item );
            const bool editable =
              id == track_item || ( sampler && id == group_item ) ||
              ( sampler && id == link_item ) || id == poly_item ||
              id == sample_rate_item || id == audition_item;
            if ( disabled )
              draw_color( renderer, ThemeColor::Muted );
            line( 96.0f + ( row - first_row ) * 16,
                  std::string( !disabled && menu_item == id
                                 ? ( editable && menu_editing ? "* " : "> " )
                                 : "  " ) +
                    items[row].second );
            if ( disabled )
              draw_color( renderer, ThemeColor::Text );
          }
        }
      } else if ( navigation.page() == Page::Chop && has_soundmaker &&
                  sampler ) {
        const char * modes[] = { "Lazy", "Equal", "Transient" };
        std::vector<std::string> items{ std::string( "Method: " ) +
                                        modes[static_cast<int>( chop_mode )] };
        if ( chop_mode == ChopMode::Lazy ) {
          items.push_back( chop_split_selected ? ( chop_markers.empty()
                                                     ? "Start split boundaries"
                                                     : "Edit split boundaries" )
                           : chop_markers.empty() && sampler->chop_count() <= 1
                             ? "Start Lazy chop"
                             : "Edit Lazy chops" );
          if ( !chop_markers.empty() )
            items.push_back( chop_split_selected ? "Replace chop"
                                                 : "Apply chops" );
        } else {
          items.push_back( "Regions: " + std::to_string( chop_count ) );
          items.push_back( chop_split_selected ? "Replace chop"
                                               : "Apply chops" );
        }
        settings_menu( renderer, items, menu_item,
                       static_cast<int>( first_menu_row( "chop-page", menu_item,
                                                         items.size(), 4 ) ),
                       menu_editing, show_controls );
      } else
        line( 96, "No options" );
    }
    if ( show_controls && menu != Menu::SaveProject &&
         menu != Menu::RenameSoundmaker && menu != Menu::QuitProject ) {
      const bool main_sampler = sampler && sampler->chop_index() == 0;
      const int menu_shift = main_sampler && sampler->chop_count() ? 1 : 0;
      const int track_item = menu_shift;
      const int group_item = 1 + menu_shift;
      const int chop_item = 2 + menu_shift;
      const int link_item = ( main_sampler ? 3 : 2 ) + menu_shift;
      const int poly_item = state.multisampler ? 1
                            : sampler          ? link_item + 1
                                               : 1;
      const int sample_rate_item = sampler ? poly_item + 1 : -1;
      const int duplicate_sample_item =
        state.multisampler && !state.chromatic ? 3 : -1;
      const int delete_sample_item =
        state.multisampler && !state.chromatic ? 4 : -1;
      const int stretch_page_item = state.multisampler
                                      ? ( state.chromatic ? 3 : 6 )
                                      : poly_item + 1 + ( sampler ? 1 : 0 );
      const int normalize_item = state.multisampler
                                   ? ( state.chromatic ? 4 : 7 )
                                   : stretch_page_item + 1;
      const int select_chops_item = menu_shift ? 0 : -1;
      const int cherry_item =
        !state.multisampler && ( !sampler || main_sampler ) ? normalize_item + 1
                                                            : -1;
      const int chop_items_start = normalize_item + 1 + ( cherry_item >= 0 );
      const int split_chop_item =
        sampler && !main_sampler ? chop_items_start : -1;
      const int extract_chop_item =
        sampler && !main_sampler ? chop_items_start + 1 : -1;
      const int duplicate_chop_item =
        sampler && !main_sampler ? chop_items_start + 2 : -1;
      const int delete_chop_item =
        sampler && !main_sampler ? chop_items_start + 3 : -1;
      const int delete_all_chops_item =
        sampler && sampler->chop_count()
          ? chop_items_start + ( split_chop_item >= 0 ) +
              ( extract_chop_item >= 0 ) + ( duplicate_chop_item >= 0 ) +
              ( delete_chop_item >= 0 )
          : -1;
      const int delete_selected_chops_item =
        main_sampler && delete_all_chops_item >= 0 && state.selected_chop_count
          ? delete_all_chops_item + 1
          : -1;
      const int bounce_soundmaker_item =
        state.multisampler
          ? ( state.chromatic ? 5 : 8 )
          : chop_items_start + ( split_chop_item >= 0 ) +
              ( extract_chop_item >= 0 ) + ( duplicate_chop_item >= 0 ) +
              ( delete_chop_item >= 0 ) + ( delete_all_chops_item >= 0 ) +
              ( delete_selected_chops_item >= 0 );
      const int rename_soundmaker_item = bounce_soundmaker_item + 1;
      const int audition_soundmaker_item = rename_soundmaker_item + 1;
      const int delete_soundmaker_item = audition_soundmaker_item + 1;
      const bool soundmaker_edit_item =
        navigation.page() == Page::Soundmaker &&
        ( menu_item == track_item || ( sampler && menu_item == group_item ) ||
          ( sampler && !group_edit && menu_item == link_item ) ||
          ( sampler && menu_item == sample_rate_item ) ||
          menu_item == poly_item || menu_item == audition_soundmaker_item );
      line(
        soundmaker_menu               ? 220
        : menu == Menu::Global        ? 144
        : menu == Menu::GlobalPages   ? 224
        : menu == Menu::GlobalProject ? 176
                                      : 184,
        menu == Menu::ConfirmDelete   ? "A: Delete   B: Cancel"
        : menu == Menu::GlobalPages   ? "A: Open page   B: Back"
        : menu == Menu::GlobalProject ? "A: Select   B: Back"
        : menu == Menu::Global        ? "A: Open   B: Close"
        : soundmaker_menu && state.soundmaker_menu_section == 0
          ? "A: Open submenu   B: Back"
        : navigation.page() == Page::EffectsMixer  ? "A: Select   B: Back"
        : navigation.page() == Page::ChopSelection ? "A: Select   B: Back"
        : soundmaker_menu && menu_item == select_chops_item
          ? "A: Select   B: Back"
        : navigation.page() == Page::Soundmaker && menu_item == split_chop_item
          ? "A: Split   B: Back"
        : navigation.page() == Page::Soundmaker && menu_item == delete_chop_item
          ? "A: Delete   B: Back"
        : navigation.page() == Page::Soundmaker &&
            menu_item == duplicate_chop_item
          ? "A: Duplicate   B: Back"
        : navigation.page() == Page::Soundmaker &&
            menu_item == duplicate_sample_item
          ? "A: Duplicate   B: Back"
        : navigation.page() == Page::Soundmaker &&
            menu_item == delete_sample_item
          ? "A: Delete   B: Back"
        : navigation.page() == Page::Soundmaker &&
            menu_item == delete_all_chops_item
          ? "A: Delete   B: Back"
        : navigation.page() == Page::Soundmaker &&
            menu_item == delete_selected_chops_item
          ? "A: Delete   B: Back"
        : navigation.page() == Page::Chop && menu_item == 2 &&
            !( chop_mode == ChopMode::Lazy && chop_markers.empty() )
          ? "A: Apply   B: Back"
        : navigation.page() == Page::Chop
          ? ( menu_editing ? "L/R: Change  L1/L2: Zoom  A/B: Done"
                           : "A: Edit  U/D: Select  L1/L2: Zoom" )
        : navigation.page() == Page::Soundmaker &&
            menu_item == delete_soundmaker_item
          ? "A: Select   B: Back"
        : navigation.page() == Page::Soundmaker &&
            menu_item == rename_soundmaker_item
          ? "A: Rename   B: Back"
        : soundmaker_menu && menu_item == normalize_item
          ? "A: Normalize   B: Back"
        : soundmaker_menu && menu_item == bounce_soundmaker_item
          ? "A: Bounce   B: Back"
        : soundmaker_menu && sampler && sampler->chop_index() == 0 &&
            menu_item == chop_item
          ? ( group_edit ? "Group edit: Chop disabled"
                         : "A: Open Chop   B: Back" )
        : soundmaker_edit_item
          ? ( menu_editing && menu_item == sample_rate_item
                ? "A: Done  Left/Right: Change"
              : menu_editing ? "A: Done  Left/Right: Fine  Up/Down: Coarse"
                             : "A: Edit  Up/Down: Select" )
          : "B: Back" );
    }
  }
  if ( show_controls )
    line( 231, "Keys: WASD J/K/L/; U/I/O/P ,/." );
  if ( switcher_visible && !soundmaker_options.empty() ) {
    const bool sequencer = navigation.page() == Page::Sequencer;
    const size_t visible_rows =
      std::min<size_t>( 5, soundmaker_options.size() );
    const size_t last_first = soundmaker_options.size() - visible_rows;
    const size_t first = std::min(
      last_first, selected_soundmaker > 2 ? selected_soundmaker - 2 : 0 );
    const float row_start = sequencer ? 42.0f : 28.0f;
    const float controls_start =
      row_start + static_cast<float>( visible_rows ) * 16.0f + 8.0f;
    const float panel_height =
      controls_start + ( show_controls ? sequencer ? 30.0f : 14.0f : 10.0f );
    const float top = ( 240.0f - panel_height ) / 2.0f;
    SDL_FRect panel{ 24, top, 272, panel_height };
    draw_color( renderer, ThemeColor::Surface );
    SDL_RenderFillRect( renderer, &panel );
    draw_color( renderer, ThemeColor::SurfaceDark );
    SDL_RenderRect( renderer, &panel );
    auto switcher_line = [&]( float y, const std::string & text ) {
      SDL_RenderDebugText( renderer, 36, y, text.substr( 0, 39 ).c_str() );
    };
    draw_color( renderer, ThemeColor::Text );
    switcher_line( top + 9, sequencer ? "SOUNDMAKERS      PROJECT SEQUENCE"
                                      : "SOUNDMAKERS" );
    if ( sequencer )
      switcher_line( top + 24, "Project sequence  " +
                                 std::to_string( sequence.index + 1 ) + "/" +
                                 std::to_string( sequence.count ) );
    for ( size_t row = first;
          row < std::min( first + visible_rows, soundmaker_options.size() );
          ++row ) {
      const float y =
        top + row_start + static_cast<float>( row - first ) * 16.0f;
      if ( row == selected_soundmaker ) {
        SDL_FRect selected{ 32, y - 2, 256, 14 };
        draw_color( renderer, ThemeColor::Selection );
        SDL_RenderFillRect( renderer, &selected );
        draw_color( renderer, ThemeColor::BackgroundRaised );
      } else {
        draw_color( renderer, ThemeColor::Text );
      }
      switcher_line( y,
                     std::string( row == selected_soundmaker ? "> " : "  " ) +
                       soundmaker_options[row] );
    }
    if ( show_controls ) {
      draw_color( renderer, ThemeColor::TextMuted );
      switcher_line( top + controls_start, "R2+Up/Down: Soundmaker" );
      if ( sequencer )
        switcher_line( top + controls_start + 14,
                       "R2+Left/Right: Project sequence" );
    }
  }
  if ( battery >= 0 && battery <= 10 ) {
    SDL_FRect warning{ 0, 208, 320, 16 };
    draw_color( renderer, ThemeColor::Error );
    SDL_RenderFillRect( renderer, &warning );
    draw_color( renderer, ThemeColor::Text );
    line( 212,
          "LOW BATTERY " + std::to_string( battery ) + "% - Connect charger" );
  }
  SDL_SetRenderScale( renderer, 1, 1 );
  SDL_RenderPresent( renderer );
}
