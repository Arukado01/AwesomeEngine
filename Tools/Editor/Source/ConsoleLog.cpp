#include "Editor/ConsoleLog.h"

#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <iterator>
#include <utility>

namespace AeEditor {
  namespace {
    char LowerAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

    const char *LevelTag(LogLevel level) {
      switch (level) {
      case LogLevel::Debug:
        return "debug";
      case LogLevel::Info:
        return "info";
      case LogLevel::Warning:
        return "warning";
      case LogLevel::Error:
        return "error";
      }
      return "info";
    }

    LogLevel FromSpdlog(spdlog::level::level_enum level) {
      if (level >= spdlog::level::err) {
        return LogLevel::Error; // err y critical
      }
      if (level == spdlog::level::warn) {
        return LogLevel::Warning;
      }
      return level == spdlog::level::info ? LogLevel::Info : LogLevel::Debug;
    }
  } // namespace

  bool Matches(const LogEntry &entry, const ConsoleFilter &filter) {
    if (entry.level < filter.minimum) {
      return false;
    }
    if (filter.text.empty()) {
      return true;
    }
    const auto found = std::search(entry.text.begin(), entry.text.end(), filter.text.begin(), filter.text.end(),
                                   [](char a, char b) { return LowerAscii(a) == LowerAscii(b); });
    return found != entry.text.end();
  }

  std::string FormatLine(const LogEntry &entry) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(entry.time);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    char prefix[32];
    std::snprintf(prefix, sizeof(prefix), "%02d:%02d:%02d [%s] ", local.tm_hour, local.tm_min, local.tm_sec, LevelTag(entry.level));
    return prefix + entry.text;
  }

  ConsoleLog::ConsoleLog(std::size_t capacity) : capacity_(std::max<std::size_t>(capacity, 1)) {}

  void ConsoleLog::Add(LogLevel level, std::string text) {
    const std::scoped_lock lock(mutex_);
    if (entries_.size() == capacity_) {
      entries_.pop_front();
    }
    entries_.push_back({nextSequence_++, level, std::chrono::system_clock::now(), std::move(text)});
  }

  void ConsoleLog::Clear() {
    const std::scoped_lock lock(mutex_);
    entries_.clear();
  }

  std::size_t ConsoleLog::Size() const {
    const std::scoped_lock lock(mutex_);
    return entries_.size();
  }

  std::vector<LogEntry> ConsoleLog::Filtered(const ConsoleFilter &filter) const {
    const std::scoped_lock lock(mutex_);
    std::vector<LogEntry> result;
    std::ranges::copy_if(entries_, std::back_inserter(result), [&filter](const LogEntry &entry) { return Matches(entry, filter); });
    return result;
  }

  std::uint64_t ConsoleLog::LastSequence() const {
    const std::scoped_lock lock(mutex_);
    return nextSequence_ - 1;
  }

  // Receptor de spdlog: cada mensaje del registro pasa también a la consola. El cerrojo de la base serializa las llamadas.
  struct ConsoleCapture::Sink final : spdlog::sinks::base_sink<std::mutex> {
    std::shared_ptr<ConsoleLog> log; // compartido: sigue siendo válido aunque un registro conserve el receptor

    explicit Sink(std::shared_ptr<ConsoleLog> target) : log(std::move(target)) {}

    void sink_it_(const spdlog::details::log_msg &message) override {
      log->Add(FromSpdlog(message.level), std::string(message.payload.data(), message.payload.size()));
    }

    void flush_() override {}
  };

  ConsoleCapture::ConsoleCapture(std::shared_ptr<ConsoleLog> log) : sink_(std::make_shared<Sink>(std::move(log))) {
    spdlog::default_logger()->sinks().push_back(sink_);
  }

  ConsoleCapture::~ConsoleCapture() {
    auto &sinks = spdlog::default_logger()->sinks();
    std::erase(sinks, std::static_pointer_cast<spdlog::sinks::sink>(sink_));
  }
} // namespace AeEditor
