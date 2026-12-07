#include "name_keyboard.h"
#include <cassert>
#include <string>

int main() {
  NameKeyboard keyboard;
  std::string name;
  assert( keyboard.row == 1 && keyboard.column == 0 );
  assert( NameKeyboard::label( 1, 0, false ) == "q" );
  keyboard.activate( name );
  assert( name == "q" );

  keyboard.move( false, false, false, true );
  keyboard.move( false, false, false, true );
  keyboard.move( false, false, false, true );
  keyboard.activate( name );
  assert( keyboard.uppercase );
  assert( NameKeyboard::label( 1, 0, true ) == "Q" );
  keyboard.move( false, false, true, false );
  keyboard.move( false, false, true, false );
  keyboard.move( false, false, true, false );
  keyboard.activate( name );
  assert( name == "qQ" );

  keyboard.move( false, false, false, true );
  keyboard.move( false, false, false, true );
  keyboard.move( false, false, false, true );
  keyboard.move( false, true, false, false );
  keyboard.activate( name );
  keyboard.move( false, true, false, false );
  keyboard.activate( name );
  keyboard.move( false, true, false, false );
  keyboard.activate( name );
  assert( name == "qQ _-" );
  keyboard.move( false, true, false, false );
  keyboard.activate( name );
  assert( name == "qQ _" );

  name.assign( 32, 'x' );
  keyboard.move( false, false, true, false );
  keyboard.move( false, false, true, false );
  keyboard.move( false, false, true, false );
  keyboard.activate( name );
  assert( name.size() == 32 );
  return 0;
}
