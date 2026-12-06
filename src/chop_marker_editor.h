#pragma once

#include <cstddef>
#include <vector>

class ChopMarkerEditor {
public:
  const std::vector<size_t> & markers() const {
    return _markers;
  }
  size_t selected() const {
    return _selected;
  }
  void clear() {
    _markers.clear();
    _selected = 0;
  }
  void select_end() {
    _selected = _markers.size();
  }
  bool erase_selected();
  bool move_selection( bool right, size_t & cursor );
  bool mark( size_t start, size_t end, size_t & cursor );

private:
  std::vector<size_t> _markers;
  size_t _selected = 0;
};
