#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

class NameKeyboard {
public:
  size_t row = 1, column = 0;
  bool uppercase = false;

  static size_t column_count( size_t row ) {
    return row_lengths[row];
  }

  void reset() {
    row = 1;
    column = 0;
    uppercase = false;
  }

  void move( bool left, bool right, bool up, bool down ) {
    if ( up && row )
      --row;
    if ( down && row + 1 < row_lengths.size() )
      ++row;
    column = std::min( column, row_lengths[row] - 1 );
    if ( left && column )
      --column;
    if ( right && column + 1 < row_lengths[row] )
      ++column;
  }

  static std::string label( size_t row, size_t column, bool uppercase ) {
    if ( row == 4 ) {
      if ( column == 0 && uppercase )
        return "SHIFT*";
      static constexpr std::array<std::string_view, 5> actions{
        "Shift", "Space", "_", "-", "Del" };
      return std::string( actions[column] );
    }
    char key = rows[row][column];
    if ( row && row < 4 && uppercase && key >= 'a' && key <= 'z' )
      key -= 'a' - 'A';
    return std::string( 1, key );
  }

  void activate( std::string & value ) {
    if ( row == 4 ) {
      if ( column == 0 )
        uppercase = !uppercase;
      else if ( column == 1 )
        append( value, ' ' );
      else if ( column == 2 )
        append( value, '_' );
      else if ( column == 3 )
        append( value, '-' );
      else if ( !value.empty() )
        value.pop_back();
    } else if ( value.size() < 32 ) {
      value += label( row, column, uppercase );
    }
  }

private:
  inline static constexpr std::array<std::string_view, 4> rows{
    "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" };
  inline static constexpr std::array<size_t, 5> row_lengths{ 10, 10, 9, 7, 5 };

  static void append( std::string & value, char key ) {
    if ( value.size() < 32 )
      value += key;
  }
};
