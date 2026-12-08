#include "file_explorer.h"
#include <cassert>
#include <filesystem>
#include <fstream>

int main() {
  namespace fs = std::filesystem;
  auto root = fs::temp_directory_path() / "samplerboy_explorer_test";
  fs::remove_all( root );
  fs::create_directories( root / "folder" );
  std::ofstream( root / "sample.wav" ) << "sample";
  std::ofstream( root / fs::u8path( u8"\u8a66\u9a13.wav" ) ) << "sample";
  FileExplorer explorer( root );
  assert( explorer.entries().size() == 3 );
  explorer.move( 100 );
  assert( explorer.selected() == 2 );
  explorer.move( -100 );
  assert( explorer.selected() == 0 );
  explorer.set_sort( FileSort::Alphabetical, true );
  assert( explorer.entries()[0].path().filename() == "folder" );
  assert( explorer.entries()[2].path().filename() == "sample.wav" );
  explorer.set_sort( FileSort::Updated, false );
  assert( explorer.entries()[0].path().filename() == "folder" );
  explorer.set_sort( FileSort::Created, true );
  assert( explorer.entries()[0].path().filename() == "folder" );
  explorer.set_sort( FileSort::Random, false );
  auto first = explorer.entries()[1].path();
  auto second = explorer.entries()[2].path();
  explorer.set_sort( FileSort::Random, true );
  assert( explorer.entries()[1].path() == second );
  assert( explorer.entries()[2].path() == first );
  explorer.set_sort( FileSort::Alphabetical, false );
  explorer.open();
  assert( explorer.path() == root / "folder" );
  explorer.back();
  explorer.move( 1 );
  explorer.open();
  assert( explorer.message().find( "sample.wav" ) != std::string::npos );
  explorer.move( 1 );
  explorer.open();
  assert( explorer.message().find( u8"\u8a66\u9a13.wav" ) !=
          std::string::npos );
  explorer.move( -1 );
  fs::remove( root / "sample.wav" );
  explorer.open();
  assert( explorer.message() == "Cannot read file" );
  std::ofstream( root / "folder" / "remove-me.tmp" ) << "sample";
  FileExplorer deleter( root / "folder" );
  assert( deleter.delete_selected_file() );
  assert( deleter.message() == "File deleted" );
  assert( deleter.entries().empty() );
  assert( !fs::exists( root / "folder" / "remove-me.tmp" ) );
  assert( !deleter.delete_selected_file() );
  FileExplorer folder_guard( root );
  assert( !folder_guard.delete_selected_file() );
  assert( folder_guard.message() == "Selected entry is not a file" );
  assert( fs::is_directory( root / "folder" ) );

  fs::create_directories( root / "favorite-a" );
  fs::create_directories( root / "favorite-b" );
  fs::create_directories( root / "favorite-c" );
  const auto original_directory = fs::current_path();
  fs::current_path( root );
  FileExplorer favorites( root / "favorite-a" );
  assert( favorites.add_favorite() );
  favorites.change_directory( root / "favorite-b" );
  assert( favorites.add_favorite() );
  favorites.change_directory( root / "favorite-c" );
  assert( favorites.add_favorite() );
  assert( !favorites.can_move_favorite( 1 ) );
  assert( favorites.can_move_favorite( -1 ) );
  assert( favorites.move_favorite( -1 ) );

  FileExplorer reordered( root / "favorite-a" );
  assert( reordered.cycle_tab( 1 ) );
  assert( fs::equivalent( reordered.path(), root / "favorite-a" ) );
  assert( reordered.cycle_tab( 1 ) );
  assert( fs::equivalent( reordered.path(), root / "favorite-c" ) );
  assert( reordered.can_move_favorite( 1 ) );
  assert( reordered.move_favorite( 1 ) );
  assert( fs::equivalent( reordered.path(), root / "favorite-c" ) );
  assert( reordered.tab_index() == 4 );
  assert( !reordered.can_move_favorite( 1 ) );

  FileExplorer persisted( root / "favorite-a" );
  assert( persisted.cycle_tab( 1 ) );
  assert( persisted.cycle_tab( 1 ) );
  assert( fs::equivalent( persisted.path(), root / "favorite-b" ) );
  assert( persisted.cycle_tab( 1 ) );
  assert( fs::equivalent( persisted.path(), root / "favorite-c" ) );
  fs::current_path( original_directory );
  fs::remove_all( root );
}
