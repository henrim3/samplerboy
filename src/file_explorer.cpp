#include "file_explorer.h"
#include <algorithm>
#include <fstream>

FileExplorer::FileExplorer( const std::filesystem::path & path ) {
  load( path );
}

void FileExplorer::load( const std::filesystem::path & path ) {
  std::error_code error;
  std::filesystem::directory_iterator it( path, error ), end;
  if ( error ) {
    _message = "Cannot open directory: " + error.message();
    return;
  }
  std::vector<std::filesystem::directory_entry> entries;
  while ( it != end ) {
    entries.push_back( *it );
    it.increment( error );
    if ( error ) {
      _message = "Cannot read directory: " + error.message();
      return;
    }
  }
  std::sort(
    entries.begin(), entries.end(), []( const auto & a, const auto & b ) {
      std::error_code ea, eb;
      bool da = a.is_directory( ea ), db = b.is_directory( eb );
      return da != db
               ? da
               : a.path().filename().native() < b.path().filename().native();
    } );
  _path = path;
  _entries = std::move( entries );
  _selected = 0;
  _message.clear();
}
void FileExplorer::move( int direction ) {
  if ( direction < 0 && _selected > 0 )
    --_selected;
  if ( direction > 0 && _selected + 1 < _entries.size() )
    ++_selected;
}
void FileExplorer::open() {
  if ( _entries.empty() )
    return;
  const auto path = _entries[_selected].path();
  std::error_code error;
  if ( _entries[_selected].is_directory( error ) ) {
    load( path );
    return;
  }
  if ( error || !std::ifstream( path, std::ios::binary ) ) {
    _message = "Cannot read file";
    return;
  }
  _message = "Selected: " + path.filename().u8string();
}
void FileExplorer::back() {
  const auto parent = _path.parent_path();
  if ( !parent.empty() && parent != _path )
    load( parent );
}
