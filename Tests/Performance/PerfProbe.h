#pragma once

// Utilidades comunes de las sondas, solo en Windows.
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

namespace PerfProbe {
  using Clock = std::chrono::steady_clock;

  inline double Milli(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }
  inline double Micro(Clock::duration time) { return std::chrono::duration<double, std::micro>(time).count(); }

  // Percentil por rango más cercano.
  inline double Percentile(std::vector<double> values, double fraction) {
    if (values.empty()) {
      return 0;
    }
    std::ranges::sort(values);
    return values[static_cast<std::size_t>(fraction * static_cast<double>(values.size() - 1) + 0.5)];
  }

  inline double Highest(const std::vector<double> &values) { return values.empty() ? 0 : *std::ranges::max_element(values); }

  // Mediana de enteros, con par la media central.
  inline double Median(std::vector<std::size_t> values) {
    if (values.empty()) {
      return 0;
    }
    std::ranges::sort(values);
    const std::size_t half = values.size() / 2;
    return values.size() % 2 ? static_cast<double>(values[half]) : (static_cast<double>(values[half - 1]) + static_cast<double>(values[half])) / 2.0;
  }

  inline IO_COUNTERS Io() {
    IO_COUNTERS counters{};
    GetProcessIoCounters(GetCurrentProcess(), &counters);
    return counters;
  }

  inline std::size_t PrivateBytes() {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory), sizeof(memory));
    return memory.PrivateUsage;
  }

  inline unsigned long Handles() {
    DWORD count = 0;
    GetProcessHandleCount(GetCurrentProcess(), &count);
    return count;
  }

  inline double Megabytes(std::size_t bytes) { return static_cast<double>(bytes) / (1024.0 * 1024.0); }

  // FILETIME de CPU en milisegundos.
  inline double CpuMilli(const FILETIME &time) {
    return static_cast<double>((static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime) / 10000.0;
  }

  // CPU en ms de los demás hilos del proceso.
  inline double OtherThreadsMilli() {
    FILETIME created{}, ended{}, kernel{}, user{}, threadKernel{}, threadUser{};
    GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user);
    GetThreadTimes(GetCurrentThread(), &created, &ended, &threadKernel, &threadUser);
    return CpuMilli(kernel) + CpuMilli(user) - CpuMilli(threadKernel) - CpuMilli(threadUser);
  }

  // Traza de una corrida en perf.csv y un resumen.
  class Trace {
  public:
    explicit Trace(const std::filesystem::path &folder) {
      std::filesystem::create_directories(folder);
      csv_ = std::fopen((folder / "perf.csv").string().c_str(), "w");
      summary_ = std::fopen((folder / "probe-summary.txt").string().c_str(), "w");
      if (csv_) {
        std::fprintf(csv_, "escenario,magnitud,n,p50,p95,max\n");
      }
    }
    ~Trace() {
      for (std::FILE *file : {csv_, summary_}) {
        if (file) {
          std::fclose(file);
        }
      }
    }
    Trace(const Trace &) = delete;
    Trace &operator=(const Trace &) = delete;

    bool Ok() const { return csv_ && summary_; }

    // Línea del resumen con formato comprobado.
#if defined(__MINGW_PRINTF_FORMAT)
    __attribute__((format(__MINGW_PRINTF_FORMAT, 2, 3))) // en MinGW, el formato C99 con %zu y %lld
#elif defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    void Line(const char *format, ...) {
      char line[2048];
      va_list arguments;
      va_start(arguments, format);
      std::vsnprintf(line, sizeof(line), format, arguments);
      va_end(arguments);
      std::printf("%s\n", line);
      if (summary_) {
        std::fprintf(summary_, "%s\n", line);
      }
    }

    // Un coste por cuadro con p50, p95 y máximo.
    void Add(const std::string &scenario, const std::string &metric, const std::vector<double> &values) {
      if (csv_) {
        std::fprintf(csv_, "%s,%s,%zu,%.4f,%.4f,%.4f\n", scenario.c_str(), metric.c_str(), values.size(), Percentile(values, 0.5), Percentile(values, 0.95),
                     Highest(values));
      }
    }

    // Un valor único con sus tres resúmenes iguales.
    void Add(const std::string &scenario, const std::string &metric, double value) {
      if (csv_) {
        std::fprintf(csv_, "%s,%s,1,%.4f,%.4f,%.4f\n", scenario.c_str(), metric.c_str(), value, value, value);
      }
    }

  private:
    std::FILE *csv_ = nullptr;
    std::FILE *summary_ = nullptr;
  };
} // namespace PerfProbe
