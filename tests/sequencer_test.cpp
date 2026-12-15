#include "adjustment_ramp.h"
#include "controls.h"
#include "sampler_soundmaker.h"
#include "sequence_onion.h"
#include "sequencer_controls.h"
#include <algorithm>
#include <cassert>

int main() {
  assert( quantize_record_start( 10, 8, 512 ) == 8 );
  assert( quantize_record_start( 12, 8, 512 ) == 16 );
  assert( quantize_record_start( 127, 8, 128 ) == 127 );
  assert( quantize_record_start( 50, 0, 0 ) == 0 );
  assert( quantize_record_length( 9, 22, 512, 8, 8 ) == 16 );
  assert( quantize_record_length( 10, 10, 512, 8, 8 ) == 8 );
  assert( quantize_record_length( 120, 4, 128, 120, 8 ) == 8 );
  assert( quantize_record_length( 120, 4, 128, 112, 8 ) == 16 );
  assert( quantize_record_length( 0, 4, 128, 128, 8 ) == 0 );

  Tracks count_in_tracks;
  auto count_in_maker = std::make_unique<Soundmaker>();
  count_in_maker->audio.adjust_tempo( 32 );
  count_in_maker->audio.set_samples( std::vector<float>( 64, 1.0f ) );
  count_in_maker->audio.set_sample_rate( 4000 );
  count_in_maker->audio.press();
  assert( count_in_maker->audio.place_event( 0, 0 ) );
  count_in_tracks.add_soundmaker( std::move( count_in_maker ) );
  count_in_tracks.set_metronome_mode( MetronomeMode::Off );
  count_in_tracks.start_transport_count_in();
  auto & forced_click_sound = count_in_tracks.soundmakers.front()->sound();
  std::vector<float> count_in_audio( 8000 * 2 );
  assert( !forced_click_sound.transport_playing() &&
          forced_click_sound.play_step() == 0 );
  forced_click_sound.render( count_in_audio.data(), 4000, 4000 );
  assert( !forced_click_sound.transport_playing() &&
          forced_click_sound.play_step() == 0 &&
          forced_click_sound.count_in_remaining() > 0 );
  forced_click_sound.render( count_in_audio.data() + 8000, 4000, 4000 );
  const float loudest_count_in =
    *std::max_element( count_in_audio.begin(), count_in_audio.end() );
  assert( loudest_count_in > 0.0f && loudest_count_in < 0.5f );
  assert( forced_click_sound.count_in_remaining() == 0 );
  assert( !forced_click_sound.transport_playing() &&
          forced_click_sound.play_step() == 0 );
  count_in_tracks.set_metronome_mode( MetronomeMode::Off );
  count_in_tracks.toggle_transport();
  float first_recorded_step[2];
  forced_click_sound.render( first_recorded_step, 1, 4000 );
  assert( first_recorded_step[0] > 0.5f );

  Tracks onion_tracks;
  auto selected_chromatic = std::make_unique<Soundmaker>();
  selected_chromatic->is_chromatic = true;
  selected_chromatic->chromatic.make_chromatic();
  selected_chromatic->sound().place_event( 12, 20 );
  onion_tracks.soundmakers.push_back( std::move( selected_chromatic ) );

  auto matching_chromatic = std::make_unique<Soundmaker>();
  matching_chromatic->is_chromatic = true;
  matching_chromatic->chromatic.make_chromatic();
  matching_chromatic->sound().place_event( 12, 16 );
  matching_chromatic->sound().resize_event( 12, 16, 24 );
  matching_chromatic->sound().place_event( 13, 64 );
  onion_tracks.soundmakers.push_back( std::move( matching_chromatic ) );

  auto other_multisampler = std::make_unique<Soundmaker>();
  other_multisampler->is_multisampler = true;
  other_multisampler->multisampler.add_pad( { 0.5f }, 1, "pad" );
  other_multisampler->sound().place_event( 0, 16 );
  onion_tracks.soundmakers.push_back( std::move( other_multisampler ) );

  const auto onion_events = sequence_onion_events( onion_tracks, 0 );
  assert( onion_events.size() == 2 );
  assert( onion_events[0].row == 12 && onion_events[0].start == 16 &&
          onion_events[0].length == 24 );
  assert( onion_events[1].row == 13 && onion_events[1].start == 64 );

  int menu_item = 0;
  bool menu_editing = false;
  select_menu_item( menu_item, menu_editing, 2, false, true, false );
  assert( menu_item == 1 && !menu_editing );
  select_menu_item( menu_item, menu_editing, 2, false, false, true );
  assert( menu_item == 1 && menu_editing );
  select_menu_item( menu_item, menu_editing, 2, true, true, false );
  assert( menu_item == 1 && menu_editing );
  select_menu_item( menu_item, menu_editing, 2, false, false, true );
  assert( menu_item == 1 && !menu_editing );
  select_menu_item( menu_item, menu_editing, 2, true, false, false );
  assert( menu_item == 0 && !menu_editing );
  select_menu_item( menu_item, menu_editing, 1, false, true, false );
  select_menu_item( menu_item, menu_editing, 1, false, true, false );
  assert( menu_item == 1 && !menu_editing );
  select_menu_item( menu_item, menu_editing, 1, false, false, true );
  select_menu_item( menu_item, menu_editing, 1, true, false, false );
  assert( menu_item == 1 && menu_editing );

  AudioSoundmaker mode;
  assert( mode.tempo() == 88 );
  mode.adjust_tempo( 32 );
  mode.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  mode.set_sample_rate( 64 );
  mode.set_polyphonic( false );
  assert( mode.place_event( 0, 0 ) );
  float mode_out[10];
  mode.toggle_transport();
  mode.render( mode_out, 5 );
  assert( mode_out[0] == 1 && mode_out[2] == 2 && mode_out[4] == 3 &&
          mode_out[6] == 4 && mode_out[8] == 0 );
  mode.toggle_transport();
  mode.toggle_gate();
  mode.toggle_transport();
  mode.render( mode_out, 3 );
  assert( mode_out[0] == 1 && mode_out[2] == 0 && mode_out[4] == 0 );
  mode.toggle_transport();
  mode.toggle_gate();
  assert( mode.place_event( 0, 2 ) );
  mode.toggle_transport();
  mode.render( mode_out, 4 );
  assert( mode_out[0] == 1 && mode_out[2] == 2 && mode_out[4] == 1 &&
          mode_out[6] == 2 );
  SamplerSoundmaker modes_sampler;
  modes_sampler.adjust_tempo( 32 );
  modes_sampler.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  modes_sampler.chop( 2 );
  modes_sampler.set_sample_rate( 64 );
  assert( modes_sampler.place_event( 1, 0 ) );
  modes_sampler.toggle_transport();
  modes_sampler.render( mode_out, 3 );
  assert( mode_out[0] == 3 && mode_out[2] == 4 && mode_out[4] == 0 );
  modes_sampler.toggle_transport();
  modes_sampler.toggle_gate();
  modes_sampler.toggle_transport();
  modes_sampler.render( mode_out, 2 );
  assert( mode_out[0] == 3 && mode_out[2] == 0 );
  AudioSoundmaker wrapping;
  wrapping.adjust_tempo( 32 );
  wrapping.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  wrapping.set_sample_rate( 64 );
  wrapping.adjust_sequence_bars( -3 );
  assert( wrapping.place_event( 0, 127 ) );
  wrapping.toggle_transport();
  float wrap_out[260];
  wrapping.render( wrap_out, 130 );
  assert( wrap_out[254] == 1 && wrap_out[256] == 2 && wrap_out[258] == 3 );
  AudioSoundmaker loop;
  loop.adjust_tempo( 32 );
  loop.set_samples( std::vector<float>( 300, 1.0f ) );
  loop.set_sample_rate( 64 );
  loop.toggle_gate();
  loop.adjust_sequence_bars( -3 );
  assert( loop.sequence_bars() == 1 );
  assert( loop.place_event( 0, 127 ) );
  loop.resize_event( 0, 127, 4 );
  loop.toggle_transport();
  float rendered[260];
  loop.render( rendered, 130 );
  assert( rendered[252] == 0 && rendered[254] == 1 && rendered[256] == 0 &&
          rendered[258] == 0 );
  assert( loop.play_step() == 2 && loop.event_length( 0, 127 ) == 4 );
  loop.adjust_sequence_bars( 99 );
  assert( loop.sequence_bars() == 100 );
  assert( loop.place_event( 0, 200 ) );
  float more[280];
  loop.render( more, 140 );
  assert( loop.play_step() == 142 );
  loop.adjust_sequence_bars( -99 );
  assert( loop.sequence_bars() == 1 && loop.play_step() == 0 &&
          loop.event_length( 0, 200 ) == 1 );
  assert( move_sequence_column( 0, 1, 4 ) == 4 );
  assert( move_sequence_column( 5, -1, 4 ) == 4 );
  assert( move_sequence_column( 5, 1, 4 ) == 8 );
  assert( move_sequence_column( AudioSoundmaker::sequence_length - 4, 5, 4 ) ==
          AudioSoundmaker::sequence_length - 4 );
  assert( move_sequence_column( 0, -2, 4 ) == 0 );
  AudioSoundmaker snapped;
  assert( place_snapped_event( snapped, 0, 4, 4 ) );
  assert( snapped.event_length( 0, 4 ) == 4 );
  assert( resize_snapped_event( snapped, 0, 4, 12, 4 ) == 12 );
  assert( snapped.event_length( 0, 4 ) == 12 );
  assert( !place_snapped_event( snapped, 0, 8, 4 ) );
  assert( !snapped.event_length( 0, 4 ) );
  assert( snapped.place_event( 0, 10 ) );
  assert( !place_snapped_event( snapped, 0, 8, 4 ) );
  assert( !snapped.event_length( 0, 8 ) && snapped.event_length( 0, 10 ) == 1 );
  assert( place_snapped_event( snapped, 0, 0, 4 ) );
  assert( resize_snapped_event( snapped, 0, 0, 12, 4 ) == 4 );
  assert( snapped.event_length( 0, 0 ) == 8 );
  AudioSoundmaker sequence_tools;
  assert( sequence_tools.place_event( 0, 2 ) );
  sequence_tools.resize_event( 0, 2, 4 );
  assert( sequence_tools.double_sequence_length() );
  assert( sequence_tools.sequence_bars() == 8 );
  assert( sequence_tools.event_length( 0, 2 ) == 4 );
  assert( sequence_tools.event_length( 0, 514 ) == 4 );
  assert( sequence_tools.half_sequence_length() );
  assert( sequence_tools.sequence_bars() == 4 );
  assert( sequence_tools.event_length( 0, 2 ) == 4 );
  assert( !sequence_tools.event_length( 0, 514 ) );
  assert( sequence_tools.duplicate_sequence() );
  assert( sequence_tools.sequence_count() == 2 &&
          sequence_tools.sequence_index() == 1 );
  assert( sequence_tools.place_event( 0, 8 ) );
  assert( !sequence_tools.append_sequence_to( 1 ) );
  assert( sequence_tools.append_sequence_to( 0 ) );
  assert( sequence_tools.sequence_index() == 0 &&
          sequence_tools.sequence_bars() == 8 );
  assert( sequence_tools.event_length( 0, 2 ) == 4 );
  assert( sequence_tools.event_length( 0, 514 ) == 4 );
  assert( sequence_tools.event_length( 0, 520 ) == 1 );
  assert( sequence_tools.change_sequence( 1 ) );
  assert( sequence_tools.event_length( 0, 2 ) == 4 );
  assert( sequence_tools.event_length( 0, 8 ) == 1 );
  assert( !sequence_tools.event_length( 0, 514 ) );
  AudioSoundmaker append_collision;
  assert( append_collision.create_sequence() );
  assert(
    append_collision.place_event( 0, AudioSoundmaker::ticks_per_bar * 4 ) );
  assert( append_collision.change_sequence( -1 ) );
  assert( append_collision.place_event( 0, 0 ) );
  assert( !append_collision.append_sequence_to( 1 ) );
  assert( append_collision.sequence_index() == 0 &&
          append_collision.sequence_bars() == 4 );
  assert( append_collision.change_sequence( 1 ) );
  assert( append_collision.event_length( 0, AudioSoundmaker::ticks_per_bar *
                                              4 ) == 1 );
  AudioSoundmaker half_length;
  assert( half_length.place_event( 0, 8 ) );
  half_length.resize_event( 0, 8, 4 );
  assert( half_length.place_event( 0, 254 ) );
  half_length.resize_event( 0, 254, 4 );
  assert( half_length.place_event( 0, 300 ) );
  assert( half_length.half_sequence_length() );
  assert( half_length.sequence_bars() == 2 );
  assert( half_length.event_length( 0, 8 ) == 4 );
  assert( half_length.event_length( 0, 254 ) == 2 );
  assert( !half_length.event_length( 0, 300 ) );
  AudioSoundmaker one_bar;
  one_bar.adjust_sequence_bars( -3 );
  assert( !one_bar.half_sequence_length() );
  assert( one_bar.sequence_bars() == 1 );
  SamplerSoundmaker rows;
  rows.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  rows.chop( 4 );
  size_t row = 0, dragged_row = 0;
  AdjustmentRamp repeat;
  repeat.press( 1, false, 100 );
  move_sequence_rows( rows, row, repeat.initial(), false, dragged_row, 0 );
  assert( row == 1 && repeat.poll( 399 ) == 0 );
  move_sequence_rows( rows, row, repeat.poll( 400 ), false, dragged_row, 0 );
  assert( row == 2 );
  repeat.release();
  assert( repeat.poll( 500 ) == 0 );
  assert( rows.place_event( row, 0 ) );
  dragged_row = row;
  move_sequence_rows( rows, row, -2, true, dragged_row, 0 );
  assert( row == 0 && dragged_row == 0 && rows.event_length( 0, 0 ) == 1 );
  SamplerSoundmaker sound;
  sound.adjust_tempo( 32 );
  sound.set_samples( { 1, 1, 2, 2, 3, 3, 4, 4 } );
  sound.chop( 2 );
  sound.set_sample_rate( 64 ); // One grid tick per frame at 120 BPM.
  assert( sound.place_event( 0, 0 ) );
  sound.resize_event( 0, 0, 2 );
  assert( sound.place_event( 1, 2 ) );
  sound.resize_event( 1, 2, 2 );
  sound.resize_event( 0, 0, 3 );
  assert( !sound.move_event( 0, 0, 1 ) );
  assert( sound.event_length( 0, 0 ) == 3 );
  sound.resize_event( 0, 0, 2 );
  assert( sound.move_event( 1, 2, 0 ) );
  assert( sound.event_length( 0, 2 ) == 2 && !sound.event_length( 1, 2 ) );
  assert( sound.move_event( 0, 2, 1 ) );
  sound.toggle_transport();
  float output[10];
  sound.render( output, 5 );
  assert( output[0] == 1 && output[2] == 2 && output[4] == 3 &&
          output[6] == 4 && output[8] == 0 );
  assert( sound.play_step() == 5 );
  sound.toggle_transport();
  sound.toggle_transport();
  sound.render( output, 1 );
  assert( output[0] == 1 );
  sound.chop( 2 );
  assert( !sound.event_length( 0, 0 ) && !sound.event_length( 1, 2 ) );
  sound.toggle_transport();
  sound.adjust_pitch( -12 );
  sound.select_chop( 1 );
  assert( sound.pitch() == -12 );
  sound.adjust_pitch( 12 );
  sound.press();
  sound.render( output, 2 );
  assert( output[0] == 1 && output[2] == 2 );

  AudioSoundmaker translation;
  assert( translation.place_event( 0, 0 ) );
  translation.resize_event( 0, 0, 2 );
  std::vector<std::pair<size_t, size_t>> selection{ { 0, 0 } };
  assert( translate_sequence_events( translation, selection, 0, 4 ) );
  assert(( selection[0] == std::pair<size_t, size_t>{ 0, 4 } ));
  assert( translation.event_length( 0, 4 ) == 2 &&
          !translation.event_length( 0, 0 ) );
  assert( translation.place_event( 0, 7 ) );
  translation.resize_event( 0, 7, 2 );
  const auto marquee_selection =
    sequence_events_in_region( translation, 0, 0, 4, 7 );
  assert( marquee_selection.size() == 1 && marquee_selection[0].first == 0 &&
          marquee_selection[0].second == 4 );
  const auto partial_selection =
    sequence_events_in_region( translation, 0, 0, 5, 8 );
  assert( partial_selection.size() == 2 && partial_selection[0].second == 4 &&
          partial_selection[1].second == 7 );
  assert( !translate_sequence_events( translation, selection, 0, 2 ) );
  assert( translation.event_length( 0, 4 ) == 2 );

  AudioSoundmaker marquee_sound;
  assert( marquee_sound.place_event( 0, 4 ) );
  assert( marquee_sound.place_event( 0, 8 ) );
  assert( marquee_sound.place_event( 0, 12 ) );
  const auto left_bounds = sequence_marquee_bounds( 2, 8, 0, 4, 4 );
  assert( left_bounds.first_row == 0 && left_bounds.last_row == 2 &&
          left_bounds.first_column == 4 && left_bounds.end_column == 12 );
  const auto left_selection = sequence_events_in_region(
    marquee_sound, 0, 0, left_bounds.first_column, left_bounds.end_column );
  assert( left_selection.size() == 2 && left_selection[0].second == 4 &&
          left_selection[1].second == 8 );
  const auto vertical_bounds = sequence_marquee_bounds( 2, 8, 0, 8, 4 );
  assert( vertical_bounds.first_column == 8 &&
          vertical_bounds.end_column == 12 );
  const auto right_bounds = sequence_marquee_bounds( 0, 4, 2, 8, 4 );
  assert( right_bounds.first_column == 4 && right_bounds.end_column == 8 );
  const auto edge_bounds =
    sequence_marquee_bounds( 0, AudioSoundmaker::sequence_length - 1, 0, 0, 4 );
  assert( edge_bounds.end_column == AudioSoundmaker::sequence_length );

  AudioSoundmaker audio;
  audio.adjust_tempo( 32 );
  audio.set_samples( { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } );
  audio.set_sample_rate( 80 ); // 1.25 frames per grid tick.
  audio.toggle_gate();
  assert( audio.place_event( 0, 0 ) );
  audio.resize_event( 0, 0, 2 );
  assert( audio.place_event( 0, 3 ) );
  audio.resize_event( 0, 0, 10 );
  assert( audio.event_length( 0, 0 ) == 3 );
  assert( !audio.place_event( 0, 1 ) && !audio.event_length( 0, 0 ) );
  assert( audio.place_event( 0, 0 ) );
  audio.resize_event( 0, 0, 2 );
  audio.toggle_transport();
  float first[4], second[6];
  audio.render( first, 2 );
  audio.render( second, 3 );
  assert( first[0] == 1 && first[2] == 1 );
  assert( second[0] == 1 && second[2] == 0 && second[4] == 1 );
  audio.set_samples( { 2, 2 } );
  assert( !audio.transport_playing() && !audio.event_length( 0, 0 ) );
  return 0;
}
