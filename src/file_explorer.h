#pragma once
#include <filesystem>
#include <string>
#include <vector>

class FileExplorer {
public:
  explicit FileExplorer( const std::filesystem::path & path );
  void move( int direction );
  void open();
  void back();
  void refresh() {
    load( _path );
  }
  const std::filesystem::path & path() const {
    return _path;
  }
  const std::vector<std::filesystem::directory_entry> & entries() const {
    return _entries;
  }
  size_t selected() const {
    return _selected;
  }
  const std::string & message() const {
    return _message;
  }

private:
  void load( const std::filesystem::path & path );
  std::filesystem::path _path;
  std::vector<std::filesystem::directory_entry> _entries;
  size_t _selected = 0;
  std::string _message;
};
