#include "file_explorer.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <random>

namespace {
std::filesystem::path favorites_file() {
  return std::filesystem::current_path() / ".samplerboy_favorites";
}

std::filesystem::path normalized( const std::filesystem::path & path ) {
  std::error_code error;
  auto absolute = std::filesystem::weakly_canonical( path, error );
  return error ? path.lexically_normal() : absolute;
}
} // namespace

FileExplorer::FileExplorer( const std::filesystem::path & path ) {
  std::ifstream favorites( favorites_file() );
  std::string saved;
  while ( favorites >> std::quoted( saved ) ) {
    std::error_code error;
    auto directory = std::filesystem::u8path( saved );
    if ( std::filesystem::is_directory( directory, error ) )
      _favorites.push_back( normalized( directory ) );
  }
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
  _path = path;
  if ( _tab_index == 0 )
    _regular_path = path;
  _entries = std::move( entries );
  _selected = 0;
  sort_entries();
  _message.clear();
}
void FileExplorer::set_sort( FileSort sort, bool descending ) {
  if ( sort == _sort && descending == _descending )
    return;
  const auto selected_path =
    _entries.empty() ? std::filesystem::path() : _entries[_selected].path();
  const bool reverse_random = sort == FileSort::Random && _sort == sort;
  _sort = sort;
  _descending = descending;
  if ( reverse_random ) {
    auto middle = std::partition_point( _entries.begin(), _entries.end(),
                                        []( const auto & entry ) {
                                          std::error_code error;
                                          return entry.is_directory( error );
                                        } );
    std::reverse( _entries.begin(), middle );
    std::reverse( middle, _entries.end() );
  } else
    sort_entries();
  auto it =
    std::find_if( _entries.begin(), _entries.end(), [&]( const auto & entry ) {
      return entry.path() == selected_path;
    } );
  _selected =
    it == _entries.end() ? 0 : static_cast<size_t>( it - _entries.begin() );
}

void FileExplorer::sort_entries() {
  struct Item {
    std::filesystem::directory_entry entry;
    bool directory;
    std::filesystem::file_time_type time{};
  };
  std::vector<Item> items;
  for ( const auto & entry : _entries ) {
    std::error_code error;
    bool directory = entry.is_directory( error );
    auto time = std::filesystem::file_time_type{};
    if ( _sort == FileSort::Created || _sort == FileSort::Updated )
      time = entry.last_write_time( error );
    items.push_back(
      { entry, directory, error ? std::filesystem::file_time_type{} : time } );
  }
  if ( _sort == FileSort::Random ) {
    std::mt19937 rng( std::random_device{}() );
    std::shuffle( items.begin(), items.end(), rng );
    std::stable_partition( items.begin(), items.end(),
                           []( const auto & item ) { return item.directory; } );
  } else {
    std::sort( items.begin(), items.end(),
               [&]( const auto & a, const auto & b ) {
                 if ( a.directory != b.directory )
                   return a.directory;
                 if ( _sort != FileSort::Alphabetical && a.time != b.time ) {
                   if ( a.time == std::filesystem::file_time_type{} ||
                        b.time == std::filesystem::file_time_type{} )
                     return a.time != std::filesystem::file_time_type{};
                   return _descending ? a.time > b.time : a.time < b.time;
                 }
                 return _descending ? a.entry.path().filename().native() >
                                        b.entry.path().filename().native()
                                    : a.entry.path().filename().native() <
                                        b.entry.path().filename().native();
               } );
  }
  for ( size_t i = 0; i < items.size(); ++i )
    _entries[i] = std::move( items[i].entry );
}
void FileExplorer::move( int direction ) {
  if ( direction < 0 )
    _selected -= std::min(
      _selected, static_cast<size_t>( -static_cast<long long>( direction ) ) );
  else if ( direction > 0 && !_entries.empty() )
    _selected += std::min( _entries.size() - 1 - _selected,
                           static_cast<size_t>( direction ) );
}
bool FileExplorer::select( const std::filesystem::path & path ) {
  auto it =
    std::find_if( _entries.begin(), _entries.end(),
                  [&]( const auto & entry ) { return entry.path() == path; } );
  if ( it == _entries.end() )
    return false;
  _selected = static_cast<size_t>( it - _entries.begin() );
  return true;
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

bool FileExplorer::delete_selected_file() {
  if ( _entries.empty() ) {
    _message = "No file selected";
    return false;
  }
  std::error_code error;
  const auto & entry = _entries[_selected];
  if ( !entry.is_regular_file( error ) || error ) {
    _message = "Selected entry is not a file";
    return false;
  }
  if ( !std::filesystem::remove( entry.path(), error ) ) {
    _message = error ? "Cannot delete file: " + error.message()
                     : "File no longer exists";
    return false;
  }
  load( _path );
  _message = "File deleted";
  return true;
}

bool FileExplorer::add_favorite() {
  const auto directory = normalized( _path );
  if ( std::find( _favorites.begin(), _favorites.end(), directory ) !=
       _favorites.end() ) {
    _message = "Already a favorite";
    return false;
  }
  _favorites.push_back( directory );
  std::ofstream favorites( favorites_file(), std::ios::trunc );
  for ( const auto & favorite : _favorites )
    favorites << std::quoted( favorite.u8string() ) << '\n';
  _message = favorites ? "Added favorite" : "Favorite added; save failed";
  return true;
}

bool FileExplorer::remove_favorite() {
  const auto directory = normalized( _path );
  auto favorite = std::find( _favorites.begin(), _favorites.end(), directory );
  if ( favorite == _favorites.end() ) {
    _message = "Not a favorite";
    return false;
  }
  const size_t index = static_cast<size_t>( favorite - _favorites.begin() );
  const bool removing_active_tab = _tab_index == index + 1;
  _favorites.erase( favorite );
  if ( removing_active_tab ) {
    _regular_path = _path;
    _tab_index = 0;
  } else if ( _tab_index > index + 1 )
    --_tab_index;
  std::ofstream favorites( favorites_file(), std::ios::trunc );
  for ( const auto & path : _favorites )
    favorites << std::quoted( path.u8string() ) << '\n';
  _message = favorites ? "Removed favorite" : "Favorite removed; save failed";
  return true;
}

bool FileExplorer::can_move_favorite( int direction ) const {
  const auto favorite =
    std::find( _favorites.begin(), _favorites.end(), normalized( _path ) );
  if ( favorite == _favorites.end() )
    return false;
  return direction < 0 ? favorite != _favorites.begin()
                       : direction > 0 && favorite + 1 != _favorites.end();
}

bool FileExplorer::move_favorite( int direction ) {
  if ( !can_move_favorite( direction ) )
    return false;
  const auto directory = normalized( _path );
  auto favorite = std::find( _favorites.begin(), _favorites.end(), directory );
  const size_t old_index = static_cast<size_t>( favorite - _favorites.begin() );
  const bool active_favorite_tab = _tab_index &&
                                   _tab_index <= _favorites.size() &&
                                   _favorites[_tab_index - 1] == directory;
  const size_t new_index = static_cast<size_t>(
    static_cast<long long>( old_index ) + ( direction < 0 ? -1 : 1 ) );
  std::iter_swap( favorite, _favorites.begin() + new_index );
  if ( active_favorite_tab )
    _tab_index = new_index + 1;
  std::ofstream favorites( favorites_file(), std::ios::trunc );
  for ( const auto & path : _favorites )
    favorites << std::quoted( path.u8string() ) << '\n';
  _message =
    favorites ? "Favorite order changed" : "Favorite moved; save failed";
  return true;
}

bool FileExplorer::is_favorite() const {
  const auto directory = normalized( _path );
  return std::find( _favorites.begin(), _favorites.end(), directory ) !=
         _favorites.end();
}

bool FileExplorer::cycle_tab( int direction ) {
  if ( _favorites.empty() || direction == 0 )
    return false;
  const size_t count = tab_count();
  _tab_index = direction > 0 ? ( _tab_index + 1 ) % count
                             : ( _tab_index + count - 1 ) % count;
  const auto & path =
    _tab_index == 0 ? _regular_path : _favorites[_tab_index - 1];
  load( path );
  return _path == path;
}
