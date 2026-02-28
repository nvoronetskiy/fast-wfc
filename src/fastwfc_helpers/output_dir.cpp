#include "output_dir.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace fastwfc_helpers {

namespace fs = std::filesystem;

std::string make_output_dir() {
  fs::path base;
#ifdef REPO_ROOT
  base = fs::path(REPO_ROOT);
#else
  base = fs::current_path();
  // Walk up to find repo root (has CMakeLists.txt)
  for (fs::path p = base; !p.empty(); p = p.parent_path()) {
    if (fs::exists(p / "CMakeLists.txt")) {
      base = p;
      break;
    }
  }
#endif

  auto now = std::chrono::system_clock::now();
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  std::tm tm;
#if defined(_WIN32) || defined(_WIN64)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  std::ostringstream oss;
  oss << std::put_time(&tm, "%Y%m%d_%H%M%S");
  fs::path out = base / "_output" / oss.str();
  fs::create_directories(out);
  std::string abs = fs::absolute(out).string();
  std::printf("Output: %s\n", abs.c_str());
  return abs;
}

} // namespace fastwfc_helpers
