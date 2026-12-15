#pragma once

#include "sdl2_compat.h"
#include <array>

enum class Page {
  Startup,
  Soundmaker,
  ChopGrid,
  ComboPads,
  ComboMap,
  ComboChopPicker,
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
  Bounce,
  PhoneSample
};

const char * page_title( Page page );

inline constexpr std::array<Page, 22> global_pages{
  Page::Soundmaker,     Page::ChopGrid,      Page::MultiSamplerGrid,
  Page::Chop,           Page::ChopSelection, Page::TimeStretch,
  Page::Sequencer,      Page::EffectsMixer,  Page::TrackEffects,
  Page::EffectSelector, Page::Limiter,       Page::Compressor,
  Page::Equalizer,      Page::Sidechain,     Page::Drive,
  Page::Clipper,        Page::Maximizer,     Page::Reverb,
  Page::FileExplorer,   Page::Bounce,        Page::PhoneSample,
  Page::Startup };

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
