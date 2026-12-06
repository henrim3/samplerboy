#include "chop_marker_editor.h"
#include <algorithm>

bool ChopMarkerEditor::erase_selected() {
  if ( _selected >= _markers.size() )
    return false;
  _markers.erase( _markers.begin() + _selected );
  select_end();
  return true;
}

bool ChopMarkerEditor::move_selection( bool right, size_t & cursor ) {
  if ( _markers.empty() )
    return false;
  if ( _selected >= _markers.size() )
    _selected = right ? 0 : _markers.size() - 1;
  else if ( right )
    _selected = ( _selected + 1 ) % _markers.size();
  else
    _selected = ( _selected + _markers.size() - 1 ) % _markers.size();
  cursor = _markers[_selected];
  return true;
}

bool ChopMarkerEditor::mark( size_t start, size_t end, size_t & cursor ) {
  const size_t low = start + 1;
  const size_t high = end - 1;
  if ( low > high )
    return false;

  size_t position = std::clamp( cursor, low, high );
  if ( _selected < _markers.size() ) {
    const size_t index = _selected;
    const size_t lower = index ? _markers[index - 1] + 1 : low;
    const size_t upper =
      index + 1 < _markers.size() ? _markers[index + 1] - 1 : high;
    _markers.erase( _markers.begin() + index );
    position = std::clamp( position, lower, upper );
    const auto at =
      std::lower_bound( _markers.begin(), _markers.end(), position );
    _markers.insert( at, position );
    select_end();
  } else if ( _markers.size() < 63 &&
              !std::binary_search( _markers.begin(), _markers.end(),
                                   position ) ) {
    const auto at =
      std::lower_bound( _markers.begin(), _markers.end(), position );
    _markers.insert( at, position );
    select_end();
    cursor = position;
    return true;
  }
  cursor = position;
  return false;
}
