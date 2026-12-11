#pragma once

#include "sdl2_compat.h"

enum class Page {
  Startup,
  Soundmaker,
  ChopGrid,
  MultiSamplerGrid,
  Chop,
  ChopSelection,
  TimeStretch,
  Sequencer,
  EffectsMixer,
  TrackEffects,
  EffectSelector,
  Limiter,
  Compressor,
  Equalizer,
  Sidechain,
  Drive,
  Clipper,
  Maximizer,
  Reverb,
  FileExplorer,
  Bounce
};

const char * page_title( Page page );

class Navigation {
public:
  void handle( const SDL_Event & event );
  Page page() const {
    return _page;
  }
  const char * title() const;
  void show_soundmaker() {
    _page = Page::Soundmaker;
  }
  void show( Page page ) {
    _page = page;
  }
  bool modifier() const {
    return _keyboard_r1 || _gamepad_r1;
  }

private:
  Page _page = Page::Soundmaker;
  bool _keyboard_r1 = false;
  bool _gamepad_r1 = false;
};
