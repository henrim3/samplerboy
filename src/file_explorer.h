#pragma once
#include <filesystem>
#include <string>
#include <vector>

enum class FileSort { Alphabetical, Created, Updated, Random };

class FileExplorer {
public:
  explicit FileExplorer( const std::filesystem::path & path );
  void move( int direction );
  bool select( const std::filesystem::path & path );
  void open();
  void back();
  bool delete_selected_file();
  void change_directory( const std::filesystem::path & path ) {
    load( path );
  }
  bool add_favorite();
  bool remove_favorite();
  bool can_move_favorite( int direction ) const;
  bool move_favorite( int direction );
  bool cycle_tab( int direction );
  bool is_favorite() const;
  size_t tab_index() const {
    return _tab_index + 1;
  }
  size_t tab_count() const {
    return _favorites.size() + 1;
  }
  size_t favorite_count() const {
    return _favorites.size();
  }
  void set_sort( FileSort sort, bool descending );
  FileSort sort() const {
    return _sort;
  }
  bool descending() const {
    return _descending;
  }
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
  void sort_entries();
  std::filesystem::path _path;
  std::filesystem::path _regular_path;
  std::vector<std::filesystem::directory_entry> _entries;
  std::vector<std::filesystem::path> _favorites;
  size_t _tab_index = 0;
  size_t _selected = 0;
  FileSort _sort = FileSort::Alphabetical;
  bool _descending = false;
  std::string _message;
};
