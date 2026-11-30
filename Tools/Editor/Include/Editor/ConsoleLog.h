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
    std::uint64_t sequence = 0; // orden de llegada; no se repite aunque se descarten mensajes antiguos
    LogLevel level = LogLevel::Info;
    std::chrono::system_clock::time_point time;
    std::string text;
  };

  // Qué mensajes muestra la consola.
  struct ConsoleFilter {
    LogLevel minimum = LogLevel::Debug; // nivel más bajo que se muestra
    std::string text; // trozo que debe aparecer, sin distinguir mayúsculas ASCII; vacío: todos
  };

  bool Matches(const LogEntry &entry, const ConsoleFilter &filter);
  std::string FormatLine(const LogEntry &entry); // "12:34:56 [warning] texto": lo que se ve y lo que se copia

  // Modelo de la Consola: los últimos mensajes del editor y del motor. Sin interfaz, y seguro desde cualquier hilo.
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
    std::vector<LogEntry> Filtered(const ConsoleFilter &filter) const; // copia de los que pasan el filtro, en orden de llegada
    std::uint64_t LastSequence() const; // 0 si nunca hubo mensajes: sirve para saber si llegó algo nuevo
  };

  // Conecta el registro del motor (spdlog, el de LOG_INFO y compañía) con la consola mientras viva este objeto.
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
