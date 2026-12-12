#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

class ChopMarkerEditor {
public:
  const std::vector<size_t> & markers() const {
    return _markers;
  }
  std::vector<size_t> & markers() {
    return _markers;
  }
  size_t selected() const {
    return _selected;
  }
  size_t next_after( size_t frame, size_t end ) const {
    const auto next =
      std::upper_bound( _markers.begin(), _markers.end(), frame );
    return next == _markers.end() ? end : *next;
  }
  void clear() {
    _markers.clear();
    _selected = 0;
  }
  void select_end() {
    _selected = _markers.size();
  }
  void select_start() {
    _selected = 0;
  }
  void select( size_t index ) {
    _selected = index;
  }
  void set_markers( std::vector<size_t> markers ) {
    _markers = std::move( markers );
    _selected = 0;
  }
  bool erase_selected();
  bool mark( size_t start, size_t end, size_t & cursor );

private:
  std::vector<size_t> _markers;
  size_t _selected = 0;
};
