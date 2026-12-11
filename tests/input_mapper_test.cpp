#include "input_mapper.h"
#include <cassert>

static void expect_held_zoom_repeat( SDL_Keycode key, int repeat_code,
                                     bool zoom_in ) {
  InputMapper mapper;
  SDL_Event r2{};
  r2.type = SDL_EVENT_KEY_DOWN;
  r2.key.keysym.sym = SDLK_O;
  assert( mapper.map( r2 ).r2 );

  SDL_Event zoom{};
  zoom.type = SDL_EVENT_KEY_DOWN;
  zoom.key.keysym.sym = key;
  const std::uint64_t repeat_start = SDL_GetTicks();
  const InputState pressed = mapper.map( zoom );
  assert( pressed.r2 );
  assert( zoom_in ? pressed.zoom_in : pressed.zoom_out );

  size_t count = 0;
  const auto early = mapper.repeats( repeat_start + 349, count );
  (void)early;
  assert( count == 0 );
  const auto repeated = mapper.repeats( repeat_start + 1000, count );
  assert( count == 1 && repeated[0].user.code == repeat_code );
  const InputState held = mapper.map( repeated[0] );
  assert( held.r2 );
  assert( zoom_in ? held.zoom_in : held.zoom_out );
}

static void expect_gamepad_zoom_repeat( int repeat_code, bool zoom_in ) {
  InputMapper mapper;
  SDL_Event r2{};
  r2.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
  r2.caxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
  r2.caxis.value = 20000;
  assert( mapper.map( r2 ).r2 );

  SDL_Event zoom{};
  if ( zoom_in ) {
    zoom.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    zoom.caxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
    zoom.caxis.value = 20000;
  } else {
    zoom.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    zoom.cbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
  }
  const std::uint64_t repeat_start = SDL_GetTicks();
  const InputState pressed = mapper.map( zoom );
  assert( pressed.r2 );
  assert( zoom_in ? pressed.zoom_in : pressed.zoom_out );

  size_t count = 0;
  const auto repeated = mapper.repeats( repeat_start + 1000, count );
  assert( count == 1 && repeated[0].user.code == repeat_code );
  const InputState held = mapper.map( repeated[0] );
  assert( held.r2 );
  assert( zoom_in ? held.zoom_in : held.zoom_out );
}

int main() {
  assert( SDL_Init( 0 ) == 0 );
  InputMapper keyboard_record_chord;
  SDL_Event chord{};
  chord.type = SDL_EVENT_KEY_DOWN;
  chord.key.keysym.sym = SDLK_O;
  assert( keyboard_record_chord.map( chord ).r2 );
  chord.key.keysym.sym = SDLK_PERIOD;
  const InputState keyboard_start = keyboard_record_chord.map( chord );
  assert( keyboard_start.start && keyboard_start.r2 );

  InputMapper gamepad_record_chord;
  chord = {};
  chord.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
  chord.caxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
  chord.caxis.value = 20000;
  assert( gamepad_record_chord.map( chord ).r2 );
  chord = {};
  chord.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  chord.cbutton.button = SDL_GAMEPAD_BUTTON_START;
  const InputState gamepad_start = gamepad_record_chord.map( chord );
  assert( gamepad_start.start && gamepad_start.r2 );

  InputMapper trigger_mapper;
  SDL_Event trigger{};
  trigger.type = SDL_EVENT_KEY_DOWN;
  trigger.key.keysym.sym = SDLK_L;
  assert( trigger_mapper.map( trigger ).trigger );
  trigger.type = SDL_EVENT_KEY_UP;
  const InputState trigger_release = trigger_mapper.map( trigger );
  assert( trigger_release.trigger_up && trigger_release.released );

  InputMapper gamepad_trigger_mapper;
  trigger = {};
  trigger.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  trigger.cbutton.button = SDL_GAMEPAD_BUTTON_WEST;
  assert( gamepad_trigger_mapper.map( trigger ).trigger );
  trigger.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
  const InputState gamepad_trigger_release =
    gamepad_trigger_mapper.map( trigger );
  assert( gamepad_trigger_release.trigger_up &&
          gamepad_trigger_release.released );

  expect_held_zoom_repeat( SDLK_U, 1004, false );
  expect_held_zoom_repeat( SDLK_I, 1005, true );
  expect_gamepad_zoom_repeat( 1004, false );
  expect_gamepad_zoom_repeat( 1005, true );
  SDL_Quit();
}
