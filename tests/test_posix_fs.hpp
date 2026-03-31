#pragma once

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/posix_fs.hpp"

inline std::string join_path(std::string_view lhs, std::string_view rhs) {
  return vecdb_lite::posixfs::join(lhs, rhs);
}

inline std::string make_temp_dir(std::string_view prefix) {
  return vecdb_lite::posixfs::make_temp_directory(prefix);
}

inline void remove_tree(const std::string& path) {
  vecdb_lite::posixfs::remove_all(path);
}

inline bool file_exists(const std::string& path) {
  return vecdb_lite::posixfs::exists(path);
}

inline void remove_file_if_exists(const std::string& path) {
  vecdb_lite::posixfs::remove_file(path);
}
