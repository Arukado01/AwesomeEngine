#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace AeEditor {
  enum class LogLevel { Debug, Info, Warning, Error };

  struct LogEntry {
    std::uint64_t sequence = 0; // orden de llegada, nunca se repite
    LogLevel level = LogLevel::Info;
    std::chrono::system_clock::time_point time;
    std::string text;
  };

  // Qué mensajes muestra la consola.
  struct ConsoleFilter {
    LogLevel minimum = LogLevel::Debug; // nivel más bajo que se muestra
    std::string text; // texto buscado sin distinguir mayúsculas, vacío todos
  };

  bool Matches(const LogEntry &entry, const ConsoleFilter &filter);
  std::string FormatLine(const LogEntry &entry); // "12:34:56 [warning] texto", tal como se ve y copia

  // Últimos mensajes del editor y del motor, seguro entre hilos.
  class ConsoleLog {
  private:
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
    std::size_t capacity_; // al llenarse se descartan los más antiguos
    std::uint64_t nextSequence_ = 1;

  public:
    explicit ConsoleLog(std::size_t capacity = 2000);

    void Add(LogLevel level, std::string text);
    void Clear();

    std::size_t Size() const;
    std::vector<LogEntry> Filtered(const ConsoleFilter &filter) const; // copia de los que pasan el filtro, en orden
    std::uint64_t LastSequence() const; // 0 sin mensajes, sirve para ver si llegó algo
  };

  // Lleva el registro del motor a la consola mientras viva.
  class ConsoleCapture {
  private:
    struct Sink;
    std::shared_ptr<Sink> sink_;

  public:
    explicit ConsoleCapture(std::shared_ptr<ConsoleLog> log);
    ~ConsoleCapture();

    ConsoleCapture(const ConsoleCapture &) = delete; // dos copias retirarían dos veces el mismo receptor
    ConsoleCapture &operator=(const ConsoleCapture &) = delete;
  };
} // namespace AeEditor
