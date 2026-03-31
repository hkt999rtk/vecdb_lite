#pragma once

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace vecdb_lite::posixfs {

inline bool is_separator(char ch) {
  return ch == '/';
}

inline std::string join(std::string_view lhs, std::string_view rhs) {
  if (lhs.empty()) {
    return std::string(rhs);
  }
  if (rhs.empty()) {
    return std::string(lhs);
  }
  if (is_separator(lhs.back())) {
    return std::string(lhs) + std::string(rhs);
  }
  return std::string(lhs) + "/" + std::string(rhs);
}

inline std::string parent_path(std::string_view path) {
  if (path.empty()) {
    return ".";
  }
  const auto pos = path.find_last_of('/');
  if (pos == std::string_view::npos) {
    return ".";
  }
  if (pos == 0) {
    return "/";
  }
  return std::string(path.substr(0, pos));
}

inline bool exists(const std::string& path) {
  struct stat st {};
  return ::stat(path.c_str(), &st) == 0;
}

inline bool is_directory(const std::string& path) {
  struct stat st {};
  return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

inline void create_directories(const std::string& path) {
  if (path.empty() || path == "." || path == "/") {
    return;
  }

  std::string current;
  if (path.front() == '/') {
    current = "/";
  }

  std::size_t pos = 0;
  while (pos < path.size()) {
    const auto next = path.find('/', pos);
    const auto component = path.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
    pos = next == std::string::npos ? path.size() : next + 1;
    if (component.empty()) {
      continue;
    }
    current = current == "/" ? "/" + component : join(current, component);
    if (::mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) {
      throw std::runtime_error("mkdir failed for " + current + ": " + std::strerror(errno));
    }
  }
}

inline std::int64_t last_write_time_ms(const std::string& path) {
  struct stat st {};
  if (::stat(path.c_str(), &st) != 0) {
    throw std::runtime_error("stat failed for " + path + ": " + std::strerror(errno));
  }
#if defined(__APPLE__)
  return static_cast<std::int64_t>(st.st_mtimespec.tv_sec) * 1000LL +
         static_cast<std::int64_t>(st.st_mtimespec.tv_nsec / 1000000LL);
#else
  return static_cast<std::int64_t>(st.st_mtim.tv_sec) * 1000LL +
         static_cast<std::int64_t>(st.st_mtim.tv_nsec / 1000000LL);
#endif
}

inline void remove_file(const std::string& path) {
  if (::unlink(path.c_str()) != 0 && errno != ENOENT) {
    throw std::runtime_error("unlink failed for " + path + ": " + std::strerror(errno));
  }
}

inline void remove_all(const std::string& path) {
  struct stat st {};
  if (::lstat(path.c_str(), &st) != 0) {
    if (errno == ENOENT) {
      return;
    }
    throw std::runtime_error("lstat failed for " + path + ": " + std::strerror(errno));
  }

  if (S_ISDIR(st.st_mode)) {
    DIR* dir = ::opendir(path.c_str());
    if (dir == nullptr) {
      throw std::runtime_error("opendir failed for " + path + ": " + std::strerror(errno));
    }
    while (dirent* entry = ::readdir(dir)) {
      const std::string name = entry->d_name;
      if (name == "." || name == "..") {
        continue;
      }
      remove_all(join(path, name));
    }
    ::closedir(dir);
    if (::rmdir(path.c_str()) != 0) {
      throw std::runtime_error("rmdir failed for " + path + ": " + std::strerror(errno));
    }
    return;
  }

  if (::unlink(path.c_str()) != 0) {
    throw std::runtime_error("unlink failed for " + path + ": " + std::strerror(errno));
  }
}

inline std::string temp_directory() {
  if (const char* tmpdir = std::getenv("TMPDIR"); tmpdir != nullptr && *tmpdir != '\0') {
    return std::string(tmpdir);
  }
  return "/tmp";
}

inline std::string make_temp_directory(std::string_view prefix) {
  std::string pattern = join(temp_directory(), std::string(prefix) + ".XXXXXX");
  std::string buffer = pattern;
  char* created = ::mkdtemp(buffer.data());
  if (created == nullptr) {
    throw std::runtime_error("mkdtemp failed: " + std::string(std::strerror(errno)));
  }
  return std::string(created);
}

}  // namespace vecdb_lite::posixfs

