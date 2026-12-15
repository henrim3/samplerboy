#include "application.h"
#include <filesystem>

void Application::reset_project() {
  autosave_dirty = false;
  ++autosave_revision;
  autosave_clear_pending = true;
  if ( !autosave_job.valid() )
    clear_autosave();

  lock();
  soundmaker_gated_target = nullptr;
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
    tracks.master.set_maximizer_settings( slot, {} );
  }
  unlock();
  has_soundmaker = sampler = multi_sampler = false;
  replace_sample_pending = false;
  project_name =
    new_project_name( std::filesystem::current_path() / "projects" );
  save_error.clear();
  popup = editing = cherry_pick = cherry_pending = cherry_exit = false;
  cherry_marker_undo_valid = false;
  lazy_chop_edit = false;
  lazy_chop_menu = lazy_chop_menu_editing = false;
  lazy_chop_menu_item = 0;
  chop_markers.clear();
  cherry_menu = cherry_menu_editing = false;
  chop_edit = group_edit = gated_audition = audition_held = false;
  sequencer_one_shot = false;
  soundmaker_one_shot = soundmaker_gated = false;
  combo_audition = 0;
  preview_one_shot = preview_gated = false;
  follow_playhead = false;
  chop_split_selected = false;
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
  mixer_editing = false;
  sequence_row = sequence_column = 0;
  zoom_steps = 4 * AudioSoundmaker::ticks_per_bar;
  snap_index = 2;
  grid_snap_index = 2;
  view.reset( 0 );
  screens.reset();
  navigation.show( Page::Soundmaker );
  message = "New project";
}

void Application::handle_startup_input( const InputState & controls ) {
  const bool up = controls.up, down = controls.down, confirm = controls.confirm,
             repeat_up = controls.repeat_up, repeat_down = controls.repeat_down;
  const bool has_autosave = startup_autosave_available;
  const int option_count = has_autosave ? 4 : 3;

  if ( up || repeat_up )
    startup_item = ( startup_item + option_count - 1 ) % option_count;
  else if ( down || repeat_down )
    startup_item = ( startup_item + 1 ) % option_count;
  if ( confirm ) {
    if ( startup_item == 0 )
      reset_project();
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
    } else if ( has_autosave && startup_item == 2 ) {
      explorer.set_sort( FileSort::Updated, true );
      explorer.change_directory( autosave_path().parent_path() );
      startup_file_browser = true;
      if ( !explorer.select( autosave_path() ) )
        message = "Autosave not found";
      else
        message = "Press A to recover autosave";
      navigation.show( Page::FileExplorer );
    } else
      running = false;
  }
}
