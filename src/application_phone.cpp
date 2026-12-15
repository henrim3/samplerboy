#include "application.h"
#include <memory>

void Application::update_phone_capture() {
  if ( navigation.page() != Page::PhoneSample ) {
    if ( phone_attempted && preview_stream ) {
      SDL_LockAudioDevice( preview_stream );
      preview_sound.stop();
      SDL_UnlockAudioDevice( preview_stream );
    }
    if ( phone_capture.is_open() ) {
      phone_take.stop();
      phone_capture.close();
    }
    phone_attempted = false;
    return;
  }
  if ( !phone_attempted ) {
    phone_attempted = true;
    phone_capture.open( phone_error );
  }
  if ( phone_capture.is_open() )
    phone_capture.poll( phone_take, phone_error );
}

void Application::handle_phone_input( const InputState & controls ) {
  auto stop_preview = [&] {
    if ( preview_stream ) {
      SDL_LockAudioDevice( preview_stream );
      preview_sound.stop();
      SDL_UnlockAudioDevice( preview_stream );
    }
  };
  if ( controls.back ) {
    stop_preview();
    phone_take.stop();
    phone_capture.close();
    phone_attempted = false;
    show_soundmaker_page();
  } else if ( controls.confirm ) {
    if ( !phone_capture.is_open() ) {
      phone_attempted = true;
      phone_capture.open( phone_error );
    } else if ( phone_take.recording() ) {
      phone_take.stop();
    } else {
      stop_preview();
      phone_take.start();
    }
  } else if ( controls.trigger && !phone_take.recording() &&
              phone_take.frames() ) {
    if ( !preview_stream ) {
      phone_error = "Playback unavailable";
      return;
    }
    auto samples = phone_take.samples();
    SDL_LockAudioDevice( preview_stream );
    preview_sound.set_samples( std::move( samples ) );
    preview_sound.set_sample_rate( PhoneTake::sample_rate );
    preview_sound.press();
    SDL_UnlockAudioDevice( preview_stream );
  } else if ( controls.y && !phone_take.recording() && phone_take.frames() ) {
    stop_preview();
    auto added = std::make_unique<Soundmaker>();
    added->is_sampler = true;
    added->sound().set_samples( phone_take.take() );
    added->sound().set_sample_rate( PhoneTake::sample_rate );
    const size_t frames = added->sound().frames();
    lock();
    tracks.add_soundmaker( std::move( added ) );
    size_t instance = 1;
    for ( const auto & maker : tracks.soundmakers )
      if ( maker->is_sampler &&
           maker.get() != tracks.soundmakers[tracks.selected].get() )
        ++instance;
    tracks.soundmakers[tracks.selected]->name =
      "Sampler " + std::to_string( instance );
    tracks.soundmakers[tracks.selected]->filename = "USB Phone";
    unlock();
    has_soundmaker = sampler = true;
    multi_sampler = false;
    item = 0;
    view.reset( frames );
    screens.reset();
    message = "USB phone take added";
    phone_capture.close();
    phone_attempted = false;
    show_soundmaker_page();
  }
}
