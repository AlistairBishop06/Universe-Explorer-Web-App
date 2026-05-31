#pragma once

#include <iostream>
#include <string_view>

namespace oc {

enum class LogLevel {
  Info,
  Warning,
  Error
};

inline const char* logLevelName(LogLevel level) {
  switch (level) {
  case LogLevel::Info:
    return "info";
  case LogLevel::Warning:
    return "warning";
  case LogLevel::Error:
    return "error";
  }
  return "unknown";
}

inline void log(LogLevel level, std::string_view message) {
  std::cout << "[observable-cosmos][" << logLevelName(level) << "] " << message << '\n';
}

inline void logInfo(std::string_view message) {
  log(LogLevel::Info, message);
}

inline void logWarning(std::string_view message) {
  log(LogLevel::Warning, message);
}

inline void logError(std::string_view message) {
  log(LogLevel::Error, message);
}

} // namespace oc

