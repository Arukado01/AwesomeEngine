#include "RoomServer/System.h"

#include <atomic>
#include <chrono>
#include <cstdio>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#else
#include <cerrno>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#if __has_include(<sys/random.h>)
#include <sys/random.h>
#define AE_ROOMS_GETRANDOM 1
#endif
#endif

namespace AeRooms::System {
  namespace {
    std::atomic<bool> stopRequested{false}; // atómico sin bloqueos: se puede tocar desde una señal

#if defined(_WIN32)
    BOOL WINAPI OnConsole(DWORD event) {
      if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT || event == CTRL_CLOSE_EVENT || event == CTRL_SHUTDOWN_EVENT) {
        stopRequested = true;
        return TRUE;
      }
      return FALSE;
    }
#else
    void OnSignal(int) { stopRequested = true; }
#endif
  } // namespace

  bool RandomBytes(void *buffer, std::size_t size) {
#if defined(_WIN32)
    return BCryptGenRandom(nullptr, static_cast<PUCHAR>(buffer), static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
#else
    auto *bytes = static_cast<unsigned char *>(buffer);
    std::size_t done = 0;
#if defined(AE_ROOMS_GETRANDOM)
    while (done < size) {
      const ssize_t got = getrandom(bytes + done, size - done, 0);
      if (got < 0) {
        if (errno == EINTR) {
          continue;
        }
        break;
      }
      done += static_cast<std::size_t>(got);
    }
    if (done == size) {
      return true;
    }
#endif
    // Sin getrandom (glibc viejo): el mismo generador por su archivo.
    std::FILE *source = std::fopen("/dev/urandom", "rb");
    if (source == nullptr) {
      return false;
    }
    done += std::fread(bytes + done, 1, size - done, source);
    std::fclose(source);
    return done == size;
#endif
  }

  double MonotonicSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  std::int64_t UnixSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  }

  Usage ProcessUsage() {
    Usage usage;
#if defined(_WIN32)
    FILETIME created, exited, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
      const auto ticks = [](const FILETIME &time) { return (static_cast<std::uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime; };
      usage.cpuSeconds = static_cast<double>(ticks(kernel) + ticks(user)) / 1e7; // en unidades de 100 ns
    }
    PROCESS_MEMORY_COUNTERS counters;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters)) {
      usage.residentBytes = counters.WorkingSetSize;
    }
#else
    rusage self;
    if (getrusage(RUSAGE_SELF, &self) == 0) {
      usage.cpuSeconds = static_cast<double>(self.ru_utime.tv_sec + self.ru_stime.tv_sec) + static_cast<double>(self.ru_utime.tv_usec + self.ru_stime.tv_usec) / 1e6;
    }
    if (std::FILE *statm = std::fopen("/proc/self/statm", "r")) {
      unsigned long total = 0, resident = 0;
      if (std::fscanf(statm, "%lu %lu", &total, &resident) == 2) {
        usage.residentBytes = static_cast<std::uint64_t>(resident) * static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE));
      }
      std::fclose(statm);
    }
#endif
    return usage;
  }

  void WatchStopSignals() {
#if defined(_WIN32)
    SetConsoleCtrlHandler(OnConsole, TRUE);
#else
    struct sigaction action;
    action.sa_handler = OnSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    std::signal(SIGPIPE, SIG_IGN);
#endif
  }

  bool StopRequested() { return stopRequested.load(); }

  void PrepareConsole() {
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
#endif
  }
} // namespace AeRooms::System
