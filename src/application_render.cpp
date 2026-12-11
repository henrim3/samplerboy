#include "application.h"
#include <algorithm>
#include <array>

void Application::draw_frame( SequenceView sequence ) {
  sequence.step_edit = sequence_step_edit;
  sequence.step_edit_column = sequence_step_edit_column;
  sequence.step_edit_cursor = sequence_step_edit_cursor;
  sequence.step_edit_chops = sequence_step_edit_chops;
  Soundmaker & current = tracks.soundmakers.empty()
                           ? empty_soundmaker
                           : *tracks.soundmakers[tracks.selected];
  AudioSoundmaker & edit_sound = current.edit_sound();
  SamplerSoundmaker & sampler_sound = current.sampler;
  auto & mixer = *tracks.tracks[0];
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
  screen_state.play_indicator_visible = ( SDL_GetTicks() / 500 ) % 2 == 0;
  screen_state.autosave = settings.autosave;
  screen_state.sequencer_menu_section = sequencer_menu_section;
  screen_state.soundmaker_menu_section = soundmaker_menu_section;
  screen_state.startup_autosave_available = startup_autosave_available;
  screen_state.delete_prompt = delete_prompt;
  screen_state.preview_one_shot = preview_one_shot;
  screen_state.preview_gated = preview_gated;
  screen_state.soundmaker_one_shot = soundmaker_one_shot;
  screen_state.soundmaker_gated = soundmaker_gated;
  screen_state.sequence_row_height = sequence_row_height;
  screen_state.chop_grid_cursor = chop_grid_cursor;
  if ( current.is_multisampler )
    screen_state.multisampler_grid_cursor = current.multisampler.active_pad();
  screen_state.mixer_editing = mixer_editing;
  screen_state.mixer_parameter = mixer_parameter;
  for ( auto & bus : tracks.tracks ) {
    screen_state.track_gains.push_back( bus->track_db() );
    screen_state.track_pans.push_back( bus->pan() );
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
  screen_state.master_pan = tracks.master.pan();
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
  } else if ( navigation.page() == Page::Maximizer ) {
    Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                    ? *tracks.tracks[mixer_item]
                    : tracks.master;
    screen_state.maximizer_settings =
      bus.maximizer_settings( static_cast<size_t>( effect_slot ) );
    screen_state.maximizer_parameter = maximizer_parameter;
    screen_state.maximizer_editing = maximizer_editing;
    screen_state.maximizer_meters =
      bus.take_effect_meters( static_cast<size_t>( effect_slot ) );
  } else if ( navigation.page() == Page::Reverb ) {
    Mixer & bus = mixer_item < static_cast<int>( tracks.tracks.size() )
                    ? *tracks.tracks[mixer_item]
                    : tracks.master;
    screen_state.reverb_settings =
      bus.reverb_settings( static_cast<size_t>( effect_slot ) );
    screen_state.reverb_parameter = reverb_parameter;
    screen_state.reverb_editing = reverb_editing;
  }
  screen_state.selected_soundmaker = tracks.selected;
  screen_state.soundmaker_count = tracks.soundmakers.size();
  screen_state.switcher_visible =
    switcher_active && SDL_GetTicks() - switcher_last_change < 1200 &&
    menu == Menu::None && !popup && !sequence_step_edit &&
    navigation.page() != Page::FileExplorer;
  if ( screen_state.switcher_visible )
    for ( const auto & maker : tracks.soundmakers ) {
      const char * type = maker->is_chromatic      ? "Chromatic"
                          : maker->is_multisampler ? "Multi"
                          : maker->is_sampler      ? "Sampler"
                                                   : "Audio";
      screen_state.soundmaker_options.push_back( maker->name.substr( 0, 24 ) +
                                                 " [" + type + "]" );
    }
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
      screen_state.multisampler_playing.push_back( pad.sound.sample_playing() );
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
      screen_state.tone = pad->sound.tone();
      screen_state.pan = pad->sound.pan();
    }
  } else {
    screen_state.attack_ms = edit_sound.attack_ms();
    screen_state.release_ms = edit_sound.release_ms();
    screen_state.gain_db = edit_sound.gain_db();
    screen_state.tone = edit_sound.tone();
    screen_state.pan = edit_sound.pan();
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
  screen_state.sampler_group_size = tracks.sampler_group_size( current.group );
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
    for ( size_t i = 0; i < chop_selection.size() && i < params.size(); ++i ) {
      if ( !chop_selection[i] )
        continue;
      const auto & value = params[i];
      if ( first ) {
        screen_state.selected_chop_gated = value.gated;
        screen_state.selected_chop_polyphonic = value.polyphonic;
        screen_state.selected_chop_pitch =
          value.pitch - sampler_sound.main_pitch();
        screen_state.selected_chop_attack_ms = value.attack_ms;
        screen_state.selected_chop_release_ms = value.release_ms;
        screen_state.selected_chop_gain_db = value.gain_db;
        screen_state.selected_chop_tone = value.tone;
        screen_state.selected_chop_pan = value.pan;
        first = false;
        continue;
      }
      screen_state.selected_chop_gate_mixed |=
        screen_state.selected_chop_gated != value.gated;
      screen_state.selected_chop_poly_mixed |=
        screen_state.selected_chop_polyphonic != value.polyphonic;
      screen_state.selected_chop_pitch_mixed |=
        screen_state.selected_chop_pitch !=
        value.pitch - sampler_sound.main_pitch();
      screen_state.selected_chop_attack_mixed |=
        screen_state.selected_chop_attack_ms != value.attack_ms;
      screen_state.selected_chop_release_mixed |=
        screen_state.selected_chop_release_ms != value.release_ms;
      screen_state.selected_chop_gain_mixed |=
        screen_state.selected_chop_gain_db != value.gain_db;
      screen_state.selected_chop_tone_mixed |=
        screen_state.selected_chop_tone != value.tone;
      screen_state.selected_chop_pan_mixed |=
        screen_state.selected_chop_pan != value.pan;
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
  screen_state.boundary_preview = boundary_preview_input != 0;
  screen_state.chop_split_selected = chop_split_selected;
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
                preview_position, preview_playing, preview_view, view, message,
                sampler ? &sampler_sound : nullptr, screen_state );
  SDL_Delay( 16 );
}
