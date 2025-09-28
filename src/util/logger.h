#pragma once

#include <algorithm> // for std::min
#include <cctype>    // isprint
#include <iomanip>   // for std::setw, std::setfill
#include <memory>
#include <spdlog/logger.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <sstream>
#include <string>
#include <vector>

class Logger {
public:
  explicit Logger(const std::string &name);

  std::shared_ptr<spdlog::logger> GetLogger();
  std::string GetName();

  static void Initialize();

private:
  std::shared_ptr<spdlog::logger> logger_;
  std::string name_;
};

// detail format
#define LOG_DEBUG(logger, ...) (logger)->debug("[{}:{}:{}] {}", __FILE__, __func__, __LINE__, fmt::format(__VA_ARGS__))
#define LOG_ERROR(logger, ...) (logger)->error("[{}:{}:{}] {}", __FILE__, __func__, __LINE__, fmt::format(__VA_ARGS__))
#define LOG_DEBUG_M(logger, classname, ...)                                                                            \
  (logger)->debug("[{}::{}:{}][{}] {}", classname, __func__, __LINE__, (logger)->name(), fmt::format(__VA_ARGS__))
#define LOG_ERROR_M(logger, classname, ...)                                                                            \
  (logger)->error("[{}::{}:{}][{}] {}", classname, __func__, __LINE__, (logger)->name(), fmt::format(__VA_ARGS__))

// default format
#define LOG_TRACE(logger, ...) (logger)->trace(fmt::format(__VA_ARGS__))
#define LOG_INFO(logger, ...) (logger)->info(fmt::format(__VA_ARGS__))
#define LOG_WARN(logger, ...) (logger)->warn(fmt::format(__VA_ARGS__))

void PrintAsciiPreview(const std::vector<uint8_t> &data, size_t length, const std::string &label = "");
void PrintHexDump(const std::vector<uint8_t> &data, size_t length, const std::string &label = "");
