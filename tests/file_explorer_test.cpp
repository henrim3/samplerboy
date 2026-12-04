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
  fs::remove_all( root );
}
