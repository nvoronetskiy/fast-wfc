#pragma once

#include <chrono>
#include <fstream>
#include <sstream>

/** Append one NDJSON line to debug log. No-op if file cannot be opened. */
inline void debug_log(const char *location, const char *message, const char *hypothesis_id,
                     const std::string &data_json) {
  // #region agent log
  std::ofstream f("debug-70e1f2.log", std::ios::app);
  if (!f) return;
  auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch())
                .count();
  f << "{\"sessionId\":\"70e1f2\",\"location\":\"" << location << "\",\"message\":\"" << message
    << "\",\"hypothesisId\":\"" << hypothesis_id << "\",\"data\":" << data_json
    << ",\"timestamp\":" << ts << "}\n";
  // #endregion
}
