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
  FileExplorer explorer( root );
  assert( explorer.entries().size() == 2 );
  explorer.open();
  assert( explorer.path() == root / "folder" );
  explorer.back();
  explorer.move( 1 );
  explorer.open();
  assert( explorer.message().find( "sample.wav" ) != std::string::npos );
  fs::remove( root / "sample.wav" );
  explorer.open();
  assert( explorer.message() == "Cannot read file" );
  fs::remove_all( root );
}
