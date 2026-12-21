#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace TestSupport {
  // PID para que dos pruebas no compartan carpeta.
  inline long long ProcessId() {
#ifdef _WIN32
    return static_cast<long long>(_getpid());
#else
    return static_cast<long long>(getpid());
#endif
  }

  // Carpeta temporal de trabajo que se borra al salir.
  class TempWorkspace {
  private:
    std::filesystem::path original_; // directorio de trabajo que había antes del test
    std::filesystem::path root_; // sandbox desechable de este test

  public:
    explicit TempWorkspace(const std::string &prefix) : original_(std::filesystem::current_path()) {
      static std::uint64_t counter = 0; // desempata dos sandboxes del mismo proceso
      const std::filesystem::path base = std::filesystem::temp_directory_path();
      do {
        root_ = base / (prefix + "_" + std::to_string(ProcessId()) + "_" + std::to_string(++counter)); // ruta única bajo %TEMP%
      } while (!std::filesystem::create_directory(root_)); // si ya existe se prueba otro nombre
      std::filesystem::create_directories(root_ / "Content"); // imita la raíz que espera el motor
      std::filesystem::current_path(root_); // el proceso trabaja dentro del sandbox
    }

    ~TempWorkspace() {
      std::error_code ec; // un destructor no debe lanzar
      std::filesystem::current_path(original_, ec); // restaura el directorio original
      std::filesystem::remove_all(root_, ec); // borra todo el sandbox
    }

    TempWorkspace(const TempWorkspace &) = delete; // dos copias serían dos dueños del mismo sandbox
    TempWorkspace &operator=(const TempWorkspace &) = delete;

    const std::filesystem::path &Root() const { return root_; } // sandbox completo
    std::filesystem::path Content() const { return root_ / "Content"; } // carpeta que leen los gestores
  };
} // namespace TestSupport
