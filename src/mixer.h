#pragma once
#include <atomic>
#include <cstddef>

struct MixerLevels {
  float track_left = 0, track_right = 0, master_left = 0, master_right = 0;
};

class Mixer {
public:
  int track_db() const {
    return _track_db.load();
  }
  int master_db() const {
    return _master_db.load();
  }
  void set_track_db( int db );
  void set_master_db( int db );
  void process( float * stereo, size_t frames );
  MixerLevels take_levels();

private:
  std::atomic<int> _track_db{ 0 }, _master_db{ 0 };
  std::atomic<int> _track_gain{ 1000000 }, _master_gain{ 1000000 };
  std::atomic<int> _track_left{ 0 }, _track_right{ 0 }, _master_left{ 0 },
    _master_right{ 0 };
};
