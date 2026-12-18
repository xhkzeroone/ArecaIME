#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace areca {

// Icon có trong theme của người dùng hoặc của hệ thống, theo các thư mục mà
// app cài đặt và gói cài đặt ghi icon vào.
inline bool iconExists(const std::string &name) {
  std::vector<std::filesystem::path> roots;
  if (const char *dataHome = std::getenv("XDG_DATA_HOME");
      dataHome && *dataHome) {
    roots.emplace_back(dataHome);
  } else if (const char *home = std::getenv("HOME"); home && *home) {
    roots.emplace_back(std::filesystem::path(home) / ".local/share");
  }
  const char *dataDirs = std::getenv("XDG_DATA_DIRS");
  std::string_view dirs =
      dataDirs && *dataDirs ? dataDirs : "/usr/local/share:/usr/share";
  while (!dirs.empty()) {
    const auto end = dirs.find(':');
    const auto dir = dirs.substr(0, end);
    if (!dir.empty()) {
      roots.emplace_back(std::string(dir));
    }
    dirs = end == std::string_view::npos ? std::string_view{}
                                         : dirs.substr(end + 1);
  }
  const std::vector<std::string> relatives = {
      "icons/" + name + ".png",
      "icons/hicolor/256x256/apps/" + name + ".png",
      "icons/hicolor/scalable/apps/" + name + ".svg",
      "icons/hicolor/scalable/apps/" + name + ".png",
  };
  std::error_code error;
  for (const auto &root : roots) {
    for (const auto &relative : relatives) {
      if (std::filesystem::is_regular_file(root / relative, error)) {
        return true;
      }
    }
  }
  return false;
}

} // namespace areca
