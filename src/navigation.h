#pragma once

#include <SDL3/SDL.h>

enum class Page { Soundmaker, Sequencer, EffectsMixer };

class Navigation {
public:
  void handle( const SDL_Event & event );
  Page page() const {
    return _page;
  }
  const char * title() const;

private:
  Page _page = Page::Soundmaker;
  bool _keyboard_r1 = false;
  bool _gamepad_r1 = false;
};
