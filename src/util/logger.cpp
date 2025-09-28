// Logger.cpp
#include "util/logger.h"

Logger::Logger(const std::string &name) {
  logger_ = spdlog::stdout_color_mt(name);
  Initialize();
}

std::shared_ptr<spdlog::logger> Logger::GetLogger() { return logger_; }

std::string Logger::GetName() { return logger_->name(); }

void Logger::Initialize() {
  spdlog::set_level(spdlog::level::debug);
  spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
}

void PrintAsciiPreview(const std::vector<uint8_t> &data, size_t length, const std::string &label) {
  std::string preview;
  size_t count = std::min(length, data.size());

  for (size_t i = 0; i < count; ++i) {
    char c = static_cast<char>(data[i]);
    preview += std::isprint(c) ? c : '.';
  }

  spdlog::debug("[{}] ASCII Preview ({} bytes): {}", label, count, preview);
}

void PrintHexDump(const std::vector<uint8_t> &data, size_t length, const std::string &label) {
  std::ostringstream oss;
  size_t count = std::min(length, data.size());

  for (size_t i = 0; i < count; ++i) {
    oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(data[i]);
    if (i % 16 == 15 || i == count - 1) {
      oss << "\n";
    } else {
      oss << " ";
    }
  }

  spdlog::debug("[{}] HEX Dump ({} bytes):\n{}", label, count, oss.str());
}
