#pragma once

#include "sdl2_compat.h"
#include <array>
#include <cstddef>
#include <cstdint>

struct InputState {
  bool keydown = false, buttondown = false;
  bool up = false, down = false, left = false, right = false;
  bool confirm = false, confirm_held = false, confirm_up = false;
  bool back = false, trigger = false, trigger_up = false;
  bool repeat_up = false, repeat_down = false, repeat_left = false,
       repeat_right = false;
  bool y = false, y_held = false, y_up = false;
  bool combo_down = false, combo_up = false;
  int combo_direction = -1, combo_face = -1;
  bool combo_bank_down = false;
  int combo_bank = -1;
  bool cancel_save = false, start = false, select = false, select_up = false;
  bool zoom_in = false, zoom_out = false, released = false;
  bool focus_lost = false, gamepad_removed = false, r2 = false;
  std::uint64_t id = 0;
};

class InputMapper {
public:
  InputState map( const SDL_Event & event );
  std::array<SDL_Event, 6> repeats( std::uint64_t now, size_t & count );
  bool r2_held() const {
    return _keyboard_r2 || _gamepad_r2;
  }

private:
  bool _keyboard_r2 = false, _gamepad_r2 = false;
  bool _keyboard_confirm = false, _gamepad_confirm = false;
  bool _keyboard_y = false, _gamepad_y = false;
  bool _keyboard_zoom_in = false, _keyboard_zoom_out = false;
  bool _gamepad_zoom_in = false, _gamepad_zoom_out = false;
  std::array<bool, 4> _key_directions{}, _gamepad_directions{};
  std::array<std::uint64_t, 6> _next_repeat{};
};
